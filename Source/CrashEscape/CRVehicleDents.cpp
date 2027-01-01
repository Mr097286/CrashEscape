#include "CRGame.h"
#include "CRDentCapacity.h"
#include "CRSideTrack.h"
#include "CRDoorSkin.h"
#include "CRDentZones.h"
#include "CRBonnetResponse.h"
#include "CRVehicleUnderbody.h"
#include "CRCabin.h"
#include "CRImpactLoad.h"
#include "CRDriveProfiles.h"
#include "CRMovingFleetData.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

namespace
{
bool BumperCorner(const FBox& Bumper,const FVector& Point,double End)
{
    return CRDentZones::OnBumper(Bumper,Point,End)
        &&FMath::Abs(Point.Y-Bumper.GetCenter().Y)>Bumper.GetExtent().Y*.39;
}

// Each material supports four local displacements. Preserve the indices of
// actual hits for bumper rattle. Spare slots describe the raised lip where
// compressed sheet metal buckles, derived locally for replay and clients.
constexpr int32 DentSlots=CRDentCapacity::MaterialSlots;
// Only four displacement channels fit on one mesh. Keep four additional
// contacts for other panels, later blows and replication.
constexpr int32 DentHistory=CRDentCapacity::History;

// Five metal and glass patterns. Try an unused family before reusing one.
uint8 ChooseDentPattern(const TArray<FCRDent>& Existing,uint32 Key)
{
    uint32 UsedMetal=0,UsedGlass=0;
    for(const FCRDent& Mark:Existing)
    {
        UsedMetal|=1u<<(Mark.SurfacePattern%5);
        UsedGlass|=1u<<((Mark.SurfacePattern/5)%5);
    }
    FRandomStream Stream(int32(Key&0x7fffffffu));
    auto Choose=[&Stream](uint32 Used)
    {
        const int32 First=Stream.RandRange(0,4);
        for(int32 I=0;I<5;++I)
        {
            const int32 Candidate=(First+I)%5;
            if(!(Used&(1u<<Candidate)))return Candidate;
        }
        return First;
    };
    const int32 Fold=Choose(UsedMetal);
    const int32 Glass=Choose(UsedGlass);
    return uint8(Fold+5*Glass+25*Stream.RandRange(0,9));
}

struct FDentShape
{
    FVector Point,Push;
    float Radius,Wear;
};

#include "CRDentSpread.inl"

using CRDoor::FDoorSkin;
using CRDoor::DoorSkin;

// A box manifold may report the top corner above a wheel, even when the
// bumper spans the door. Reconstruct the patch for the dent only. The
// solver, panel damage, wheel hits, health and feedback keep the raw point.
bool ResolveDoorSkin(const ACRVehicle& Car,const CRImpactLoad::FSample& Load,FVector& P)
{
    const FDoorSkin Skin=DoorSkin(Car.Kind);
    const double Side=Load.Inward.Y<0.?1.:-1.;
    if(Skin.Width<=0.||FMath::Abs(Load.Inward.Y)<.74||FMath::Abs(Load.Inward.Z)>.4||
        Side*P.Y<Skin.Width*.53||FMath::Abs(P.X)>145.)return false;

    const ACRVehicle* Across=Load.Across;
    if(Across&&Across->HasMechanicalModel()&&Across->MechanicalParts[0]&&Across->MechanicalParts[0]->GetStaticMesh())
    {
        const auto Other=Across->GetActorTransform().GetRelativeTransform(Car.GetActorTransform());
        const FVector Axis=Other.TransformVectorNoScale(FVector::ForwardVector);
        if(FMath::Abs(Axis.Y)>.68)
        {
            const auto Zones=CRDentZones::ForVehicle(*Across,*Across->MechanicalParts[0]);
            const FBox& Face=Axis.Y*Side<0.?Zones.FrontBumper:Zones.RearBumper;
            const FVector Centre=Other.TransformPosition(Face.GetCenter());
            const FVector Patch=Centre+Axis*FMath::Clamp((Side*Skin.Width-Centre.Y)/Axis.Y,-54.,54.);
            // Oblique impacts start on a bumper corner. The centre of that
            // bumper may be beyond the door, even though its near corner
            // is on the sheet. Project only where the two actually overlap.
            const bool Leading=FMath::Abs(Axis.X)>.18&&P.X>=Skin.Rear-4.&&P.X<=Skin.Front+4.;
            const auto* Model=CRMovingFleet::Find(Across->Kind);
            const double HalfWidth=FMath::Max(Face.GetExtent().Y,Model?Model->Extent.Y*Other.GetScale3D().Y:0.);
            const bool OnSpan=Patch.X>=Skin.Rear-5.&&Patch.X<=Skin.Front+5.;
            if((!Leading&&!OnSpan)||FMath::Abs(P.X-Patch.X)>HalfWidth+30.||
               FMath::Abs(Patch.Z-Skin.Height)>Face.GetExtent().Z+60.)return false;
            P.X=FMath::Lerp(Patch.X,P.X,Leading?.66:.11);
            const double Band=Patch.Z+Face.GetExtent().Z*Other.GetScale3D().Z*.55;
            P.Z=FMath::Clamp(Band,Skin.SillZ+5.,Skin.BeltZ-6.);
        }
    }
    if(P.X<Skin.Rear-5.||P.X>Skin.Front+5.||P.Z<Skin.SillZ-2.||P.Z>Skin.BeltZ-3.)return false;
    P.Y=Side*Skin.Width;
    return true;
}

bool OnDoorSkin(const FDentShape& Shape,FDoorSkin Skin)
{
    return Skin.Width>0.&&Shape.Point.X>=Skin.Rear-5.&&Shape.Point.X<=Skin.Front+5.
        &&Shape.Point.Z>=Skin.SillZ-2.&&Shape.Point.Z<=Skin.BeltZ-3.
        &&FMath::Abs(FMath::Abs(Shape.Point.Y)-Skin.Width)<4.
        &&-Shape.Push.Y*FMath::Sign(Shape.Point.Y)>.74*Shape.Push.Size();
}


// The authoritative point and push are the only permanent damage. A broad
// door uses the remaining material channels to load the belt, twist the
// trailing edge, and crumple the sill. The hinge remains supported. All
// direction information is stored in the replicated dent, not camera state.
struct FDoorLoad
{
    double Force,Slide,Release;
};

FDoorLoad DoorLoad(const FCRDent& D,const FDoorSkin& Skin)
{
    const double Depth=D.Push.Size();
    const double Tangent=D.Push.X/FMath::Max(Depth,.01);
    const double AtLatch=Skin.Width<55.?0.:FMath::SmoothStep(.18,.65,D.Point.X/Skin.Rear);
    // A single impact is capped at .91 * 18 cm. Only accumulated crush
    // near the latch can peel the trailing edge away from the aperture.
    return {FMath::SmoothStep(4.5,13.8,Depth),
        FMath::Sign(Tangent)*FMath::SmoothStep(.052,.185,FMath::Abs(Tangent)),
        AtLatch*FMath::SmoothStep(16.39,16.98,Depth)};
}

// Side impacts use a round displacement field. On shallow doors, broadening
// it as much as on a tall panel would pull the waist in with the sill.
// Keep the signed shear but scale the additional reach to the sheet height.
double DoorSpread(const FDoorSkin& Skin)
{
    if(Skin.Width<55.)return 0.; // Exposed tubes on the open frame.
    return .16+.84*FMath::SmoothStep(49.,61.,Skin.BeltZ-Skin.SillZ);
}

void AppendDoorResponse(const FDoorSkin& Skin,const ACRVehicle& Car,int32 Index,
    FDentShape (&Shapes)[DentSlots],int32& Count)
{
    if(Count>=DentSlots)return;
    const auto& Dent=Car.Dents[Index];
    const FDoorLoad L=DoorLoad(Dent,Skin);
    if(L.Force<=.001)return;
    const double Side=FMath::Sign(Dent.Point.Y),Skew=FMath::Abs(L.Slide);
    const double Travel=Dent.Push.Size()*L.Force;
    const double Drag=L.Slide;
    const double Level=Dent.Point.Z-Skin.Height;
    // Normalise to the available sheet on each side of the impact band.
    const double High=FMath::SmoothStep(3.,FMath::Clamp((Skin.BeltZ-Skin.Height)*.39,7.,15.),Level);
    const double Low=FMath::SmoothStep(4.,FMath::Clamp((Skin.Height-Skin.SillZ)*.65,7.,16.),-Level);
    const double Span=Skin.Front-Skin.Rear;
    const double Flow=DoorSpread(Skin)*L.Force*(.36+.64*Skew)*(1.-L.Release);
    const double HingeX=Skin.Front*.71;
    // A diagonal contact draws the waist towards the leading corner. The
    // door seam still supports the ends, even on a shorter two-door car.
    const FVector Post(HingeX-Drag*(12.+.075*Span*Flow),Side*(Skin.Width-7.),
        Skin.Height+(Skin.BeltZ-Skin.Height)*(.67+.26*Drag+.29*High-.39*Low));
    // Keep the fold inside the flex band even at the long rear seam of the Mirage.
    const double EdgeX=FMath::Min(Skin.Rear+19.,FMath::Clamp(Skin.Rear+4.,-43.,-33.));
    const double Upper=FMath::Min(Skin.HandleZ,Skin.Height+20.);
    const FVector Seam(FMath::Lerp(EdgeX+5.*Drag,Skin.Rear+4.,L.Release),Side*(Skin.Width-3.),
        FMath::Lerp(FMath::Clamp(Upper+5.*Drag+7.*High-6.*Low,Skin.Height,Skin.BeltZ-2.),
            Skin.BeltZ-2.,L.Release));
    const double SillX=6.+(Car.Kind==ECRVehicleKind::Hornet?16.*(1.-Skew):0.);
    const double FootTrack=FMath::Clamp(SillX-Drag*(31.+.074*Span*Flow),Skin.Rear+8.,Skin.Front-7.);
    const FVector Foot(FMath::Lerp(FootTrack,Skin.Rear+9.,L.Release),
        Side*(Skin.Width-1.),Skin.SillZ+2.+7.*Skew+8.*High);
    auto Clear=[&](const FVector& P,double R)
    {
        for(int32 J=0;J<Car.Dents.Num();++J)
            if(J!=Index&&FVector::DistSquared(P,Car.Dents[J].Point)<FMath::Square(R*.65))return false;
        return true;
    };
    // Preserve space for the seam when there is only one channel left.
    const double PostR=FMath::Min(54.+8.*Flow,.95*FVector::Dist(Post,Dent.Point));
    if(Count<DentSlots-1&&PostR>23.&&Clear(Post,PostR))
    {
        const double Amount=FMath::Min(Travel*(.42+.035*Skew+.085*High+.12*Flow),PostR*.23);
        const FVector Inward=FVector(-.13+.37*Drag,-Side,-.31-.33*Drag).GetSafeNormal();
        Shapes[Count++]={Post,Inward*Amount,float(PostR),0.f};
    }
    const double EdgeR=FMath::Clamp(46.+.34*(Skin.BeltZ-Skin.Height-38.)+L.Release*14.-4.*Skew+7.*Flow,35.,67.);
    if(Count<DentSlots&&Clear(Seam,EdgeR))
    {
        const double Fold=FMath::Min(Travel*((Car.Kind==ECRVehicleKind::Klin?.48:.93)+.62*L.Release-.12*Flow),EdgeR*.39);
        const FVector Out=FVector(.035+.32*Drag,Side,.12-.46*L.Release).GetSafeNormal();
        Shapes[Count++]={Seam,Out*Fold,float(EdgeR),0.f};
    }
    // With a loose latch the bottom follows the handle out a few frames
    // later. Else it remains compressed against the sill after rebound.
    // The open frame has separate tubes: crushing the sill must not
    // drag the upper rail through the empty space between them.
    const double FootR=Car.Kind==ECRVehicleKind::Klin?(Skin.BeltZ-Skin.SillZ)*.56:
        FMath::Lerp(49.-6.*Skew+8.*Flow,56.,L.Release);
    if(Count<DentSlots&&Clear(Foot,FootR))
    {
        const double Depth=(Car.Kind==ECRVehicleKind::Hornet?.21:.73)+.20*Low-.25*High;
        const FVector Bend(.52*Drag,Side*FMath::Lerp(-Depth,1.08,L.Release),-.22-.21*L.Release-.22*Low);
        Shapes[Count++]={Foot,Bend*Travel,float(FootR),0.f};
    }
}

// Hinge to nose, as fractions of the local hood span. Travel and twist
// tune the visual response of the sheet only, never the collision impulse.
struct FBonnet
{
    double Crease, Spread, Travel, Twist, Surface;
};

FBonnet BonnetFor(ECRVehicleKind Kind)
{
    using K=ECRVehicleKind;
    switch(Kind)
    {
    case K::Armored:             return {.39,.56,.84,.59,.38};
    case K::Klin:                return {.27,.42,.90,.93,.47};
    case K::Muscle:              return {.32,.53,1.08,.73,.32};
    case K::Rocket:              return {.41,.55,.91,.64,.41};
    case K::Barracuda:           return {.27,.48,1.02,.92,.35};
    case K::Vector:              return {.37,.44,1.10,.88,.42};
    case K::Hornet:              return {.30,.49,1.15,.84,.49};
    case K::Ricochet:            return {.34,.62,1.08,.72,1.18};
    case K::Klyk:                return {.39,.45,.98,.90,.44};
    case K::Bizon:               return {.38,.59,.87,.61,.53};
    case K::Kometa:              return {.28,.51,1.14,.91,.43};
    case K::Virazh:              return {.33,.46,1.10,.98,.37};
    case K::Forsazh:             return {.26,.55,1.03,.82,.39};
    case K::Tesak:               return {.40,.50,.96,.75,.49};
    case K::Poloz:               return {.31,.43,1.07,1.,.34};
    case K::Baklan:              return {.36,.54,1.05,.78,.46};
    case K::BlackOrangeMuscle:   return {.29,.58,.94,.66,.42};
    case K::BlackOrangeMuscle43: return {.35,.51,1.01,.79,.42};
    case K::MirageCar:           return {.28,.46,1.12,.96,.38};
    default:                     return {.32,.51,1.,.8,.35};
    }
}

#include "CRCabinCrush.inl"

FDentShape SurfaceShape(const ACRVehicle& Car,const FCRDent& D,
    const TOptional<CRDentZones::FZones>& Zones,const FDoorSkin& Skin)
{
    const uint8 Lamp=Zones?CRDentZones::LampBit(*Zones,D):0;
    // Existing custom data is full. Store the pattern below the 1/128
    // gain step. Both fields fit exactly in a float, including lamp tags.
    const float Packed=FMath::RoundToFloat(CRDentZones::PaintData(D,Lamp)*128.f)/128.f
        +float(D.SurfacePattern)/32768.f;
    FDentShape Hit{D.Point,D.Push,CRDentZones::Radius(D),Packed};
    if(OnDoorSkin(Hit,Skin))
    {
        const auto L=DoorLoad(D,Skin);
        const double Span=FMath::Clamp(Skin.Front-Skin.Rear,68.,110.);
        const double Width=Car.Kind==ECRVehicleKind::Klin?44.:56.+.24*Span-14.*FMath::Abs(L.Slide);
        const double Reach=DoorSpread(Skin)*Span*(.062+.109*FMath::Abs(L.Slide));
        Hit.Radius=float(FMath::Lerp(42.,Width+Reach,L.Force));
        // The lower edge of the Hornet's door has less depth. Keep the
        // wide footprint and absorb the excess in the trailing seam.
        const double Travel=Car.Kind==ECRVehicleKind::Hornet?.63:Car.Kind==ECRVehicleKind::Klin?.66:1.05;
        Hit.Push*=FMath::Lerp(.78,Travel,L.Force);
        Hit.Push.Z+=L.Slide*D.Push.Size()*.36;
        if(Car.Kind!=ECRVehicleKind::Klin)
        {
            // Add shear along the fold, without pushing the Hornet's
            // low door deeper into the inner sill.
            Hit.Push.X+=L.Slide*L.Force*D.Push.Size()*.105;
            Hit.Push.Z+=L.Slide*L.Force*D.Push.Size()*.07;
        }
    }
    const double Depth=D.Push.Size();
    if(Depth<5.)
    {
        // Grazes leave their paint damage with very little panel travel.
        const double G=FMath::SmoothStep(2.,5.,Depth);
        Hit.Push*=.14+.86*G;
        Hit.Radius*=float(.73+.27*G);
    }
    else if(Zones&&NeedsWingSpread(*Zones,D))
    {
        // Spread a front quarter impact into the shoulder of the wing.
        // Keep the loaded point, hinge, grip and health untouched.
        const double Oblique=FMath::Clamp((FMath::Abs(D.Push.Y)+.44*FMath::Abs(D.Push.Z))/Depth,0.,1.);
        const double Reach=FMath::SmoothStep(6.,13.,Depth);
        Hit.Radius*=float(1.+(.085+.155*Oblique)*Reach);
        Hit.Push.X*=1.+.065*Reach;
        Hit.Push.Y*=1.-.080*Reach;
    }
    return Hit;
}

int32 BuildDentShapes(const ACRVehicle& Car,FDentShape (&Shapes)[DentSlots])
{
    const auto& Dents=Car.Dents;
    TOptional<CRDentZones::FZones> Zones;
    if(!Dents.IsEmpty()&&Car.HasMechanicalModel()&&Car.MechanicalParts[0]&&Car.MechanicalParts[0]->GetStaticMesh())
        Zones=CRDentZones::ForVehicle(Car,*Car.MechanicalParts[0]);
    const int32 Hits=FMath::Min(Dents.Num(),DentSlots);
    int32 Count=Hits;
    int32 Order[DentSlots]={};
    int32 Nose=INDEX_NONE,Hood=INDEX_NONE;
    double HoodEnergy=0.;
    const auto Skin=DoorSkin(Car.Kind);
    for(int32 I=0;I<Count;++I)
    {
        const FCRDent& D=Dents[I];
        Shapes[I]=SurfaceShape(Car,D,Zones,Skin);
        if(Zones)
        {
            if(D.Push.X<-6.&&CRDentZones::OnBumper(Zones->FrontBumper,D.Point,1.))Nose=I;
            if(D.Push.Z<-5.&&CRDentZones::OnHood(Zones->Hood,D.Point))
            {
                // Pick the most loaded fold rather than the newest small
                // mark at the other end of the panel.
                const double Axial=FMath::Clamp(-D.Push.X/-D.Push.Z,0.,.75);
                const double Energy=-D.Push.Z*(.74+.65*Axial);
                if(Energy>HoodEnergy){HoodEnergy=Energy;Hood=I;}
            }
        }
        int32 J=I;
        while(J>0&&Shapes[Order[J-1]].Push.SizeSquared()<D.Push.SizeSquared()){Order[J]=Order[J-1];--J;}
        Order[J]=I;
    }

    // Vary the position and spread of secondary folds only. Mirrored blows
    // on the same car share the same stiffness and retain opposite handedness.
    const double Stiffness=((int32(Car.Kind)*11+3)%31-15)/15.;
    // Axial shortening folds the bonnet into a low nose, a distinct raised
    // ridge and a fixed hinge. It is a visual fold, never a second damage hit.
    bool Buckled=false;
    if(Hood!=INDEX_NONE)
    {
        const auto& Box=Zones->Hood;
        const auto& Dent=Dents[Hood];
        const bool HasRail=Nose!=INDEX_NONE&&Nose!=Hood;
        const double Span=Box.GetSize().X;
        const double Side=FMath::Clamp((Dent.Point.Y-Box.GetCenter().Y)/FMath::Max(1.,Box.GetExtent().Y),-1.,1.);
        const double Reach=FMath::Clamp((Dent.Point.X-Box.Min.X)/FMath::Max(1.,Span),0.,1.);
        const double Load=HasRail?FMath::Min(-Dent.Push.Z,-Dents[Nose].Push.X*1.25):-Dent.Push.Z;
        // The front lip can still buckle when a high strike misses the
        // bumper or that bumper was already shed. Never raise a roof hit.
        const double Axial=-Dent.Push.X/FMath::Max(1.,-Dent.Push.Z);
        // Armored's sheet has 8 cm of travel versus 12 on ordinary bodies.
        // Yield at the same fraction of that travel rather than requiring
        // a depth a single hit can never reach on this model.
        const double TravelRatio=Car.Kind==ECRVehicleKind::Armored?8./12.:1.;
        if(Reach>.54&&Span>36.&&Axial>.10&&Load>5.&&
            (HasRail?Dents[Nose].Push.Size()>10.:Load>8.*TravelRatio))
        {
            const FBonnet Panel=BonnetFor(Car.Kind);
            // Read only the saved contact. A later impact must not re-roll the
            // sheet or borrow the shear from an unrelated old bumper dent.
            const double Slide=FMath::Clamp(Dent.Push.Y/(-Dent.Push.Z)*2.,-1.,1.);
            const double Edge=FMath::Abs(Side);
            const double Yield=FMath::SmoothStep(5.,16.,Load/TravelRatio);
            const double Pressure=FMath::SmoothStep(.10,.29,Axial);
            const double HalfWidth=Box.GetExtent().Y;
            struct FShape { double Back,Width,Height; };
            static constexpr FShape Ribs[]={{-.045,1.11,.94},{.055,.87,1.06},{0.,1.,1.},
                {-.018,.92,1.13},{.035,1.12,.87}};
            const FShape& Rib=Ribs[Dent.SurfacePattern%UE_ARRAY_COUNT(Ribs)];
            const double Along=FMath::Clamp(Panel.Crease+Rib.Back+.095*Edge-.075*Yield
                +.06*(Reach-.72)+.055*Slide*Side,.19,Reach-.14);
            const double Across=FMath::Clamp(Side*(.70+.17*Edge)
                +Slide*Panel.Twist*(.35-.23*Edge),-.90,.90);
            const FVector Ridge(Box.Min.X+Span*Along,Box.GetCenter().Y+HalfWidth*Across,
                Box.Max.Z-Box.GetExtent().Z*(Panel.Surface+.08*(1.-Yield)));
            const auto* Cut=Zones->HasSeparateHood?CRBonnetCuts::FindTrim(int32(Car.Kind)):CRBonnetCuts::Find(int32(Car.Kind));
            const double MetalWidth=Cut?FMath::Lerp(Cut->RearWidth,Cut->FrontWidth,Along):HalfWidth;
            // Width and the sheared shoulder are scaled to the actual
            // traced metal, including a narrow nose and a full-width coupe.
            const double Flow=Yield*(.06+.10*Edge+.06*FMath::Abs(Slide));
            const double Width=FMath::Clamp((Span*Panel.Spread+.28*MetalWidth*Yield)*Rib.Width
                *(1.+.13*Yield-.18*Edge-.10*FMath::Abs(Slide)+Flow),34.,101.);
            const double Lift=FMath::Min(20.,Load*Panel.Travel*Rib.Height*(1.12+.40*Yield-.5*Flow)
                *(1.-.18*Edge)*(.63+.37*Pressure));
            FDentShape& Lip=Shapes[Hood];
            Lip.Push.Z*=Car.Kind==ECRVehicleKind::Ricochet?.77:FMath::Clamp(Panel.Travel,.88,1.03);
            Lip.Push.X-=Load*(.09+.18*Yield)*Pressure;
            Lip.Push.Y+=Load*Pressure*Yield*(Slide*.16-Side*.19);
            Lip.Radius*=float(FMath::Clamp(.95+.36*(Panel.Spread-.5)-.14*Edge+.06*Yield,.81,1.07));
            // An upward load wedges under the latch instead of shortening
            // the sheet from the front. Pull the valley rearward and lift
            // the free edge. Blend the travel near the onset of the fold.
            const double Pry=FMath::SmoothStep(.47,.70,Axial);
            if(Pry>0.)
            {
                const double Valley=.49+.055*Edge+.30*Rib.Back;
                Lip.Point.X=FMath::Lerp(Lip.Point.X,Box.Min.X+Span*Valley,Pry);
                Lip.Radius=float(FMath::Lerp(double(Lip.Radius),FMath::Clamp(Span*.51,38.,78.),Pry));
                Lip.Push.X*=1.-Pry*.50;
            }
            if(Cut&&Pressure>.4&&Load>7.5*TravelRatio)
            {
                // CR_ImpactGlass reads this same channel only inside the
                // authored pane mask. Carry strain as far as the cowl, with
                // enough headroom to reach the lower third of the windscreen.
                // Preserve both the integer lens flag and fractional seed.
                const double Cowl=Zones->HasSeparateHood?Cut->Rear:
                    Car.MechanicalParts[0]->GetComponentTransform().GetRelativeTransform(Car.GetActorTransform())
                        .TransformPosition(FVector(Cut->Rear,0.,Cut->RearZ)).X;
                const double ReachPane=FMath::Clamp(Lip.Point.X-Cowl+31.,88.,151.);
                const double Fracture=FMath::SmoothStep(7.5,12.0,Load/TravelRatio)*Pressure;
                Lip.Radius=float(FMath::Lerp(double(Lip.Radius),FMath::Max(double(Lip.Radius),ReachPane),Fracture));
                const float Gain=FMath::FloorToFloat(Lip.Wear*128.f)/128.f;
                const float Boost=FMath::RoundToFloat(float(Fracture)*2.445f*128.f)/128.f;
                Lip.Wear+=FMath::Max(0.f,Boost-FMath::Fmod(Gain,4.f));
            }
            if(Count<DentSlots&&Pry>.32)
            {
                const FVector Tip(Box.Min.X+Span*(.935-.035*Edge),
                    Box.GetCenter().Y+HalfWidth*FMath::Clamp(Side*.91+Slide*.17,-.9,.9),
                    FMath::Lerp(Dent.Point.Z,Ridge.Z,.47));
                const double Radius=FMath::Clamp(Span*Panel.Spread*.84,34.,76.);
                const double Rise=Lift*Pry*(.68+.24*Yield);
                Shapes[Count++]={Tip,FVector(-.16,Slide*.14,1.)*Rise,float(Radius),0.f};
            }
            else if(Count<DentSlots)
            {
                Shapes[Count++]={Ridge,FVector(-.13-.18*Yield,Slide*.34+Side*.20,1.)*Lift,float(Width),0.f};
                // Continue a diagonal crease across the loaded half. The
                // low shoulder trails the peak, with a shorter reach on a scrape.
                if(Count<DentSlots&&HalfWidth>34.&&FMath::Abs(Across)>.10&&
                    !(HasRail&&NeedsWingSpread(*Zones,Dents[Nose])))
                {
                    FVector Shoulder=Ridge;
                    Shoulder.Y-=FMath::Sign(Across)*FMath::Min(MetalWidth*.81,Width*.86);
                    Shoulder.X+=Span*FMath::Clamp(.097+.17*Slide*FMath::Sign(Across),-.08,.21);
                    Shapes[Count++]={Shoulder,FVector(-.17,.27*Slide,.72-.33*Edge)*Lift,
                        float(FMath::Max(30.,Width*.78)),0.f};
                }
            }
            Buckled=true;
        }
        if(Car.Kind==ECRVehicleKind::BlackOrangeMuscle43&&Reach>.53)
        {
            // This mesh contains a rigid bulkhead 3.8 cm high at X=188.
            // The skin above it has only a few cm of clearance. Let the
            // low nose transfer the crush into the long span behind it.
            auto& Valley=Shapes[Hood];
            Valley.Point.X=FMath::Min(Valley.Point.X,Box.Min.X+Span*.385);
            Valley.Radius=FMath::Min(Valley.Radius,float(Span*.49));
        }
    }
    for(int32 I=0;I<Hits&&Count<DentSlots;++I)
        if(OnDoorSkin(Shapes[Order[I]],Skin))
            AppendDoorResponse(Skin,Car,Order[I],Shapes,Count);
    bool Shaped[DentSlots]={};
    if(Zones)
    {
        Count=AppendDentSpread(Car,*Zones,Shapes,Count);
        const auto Cabin=CabinPress(Car.Kind,Skin);
        // Keep the main displacement even on a fully marked car. Spare
        // folds are allocated to the most loaded remaining sheet first.
        for(int32 I=0;I<Hits;++I)
        {
            const int32 HitIndex=Order[I];
            if(HitIndex!=Hood&&!OnDoorSkin(Shapes[HitIndex],Skin))
                Shaped[HitIndex]=ShapeRoofOrTail(Cabin,*Zones,Dents[HitIndex],HitIndex,Shapes,Count);
        }
    }
    for(int32 I=0;I<Hits&&Count<DentSlots;++I)
    {
        if(Shaped[Order[I]]||(Buckled&&Order[I]==Hood))continue;
        const FDentShape& Hit=Shapes[Order[I]];
        const double Depth=Hit.Push.Size();
        if(Depth<=4.)continue;
        if(OnDoorSkin(Hit,Skin))continue;
        // A bonnet folds across its width, a door along the sill. The crease
        // runs towards the centre of the struck panel rather than off its edge.
        const bool Rear=Zones&&CRDentZones::OnBumper(Zones->RearBumper,Hit.Point,-1.);
        const bool Door=!Rear&&FMath::Abs(Hit.Push.Y)>FMath::Max(FMath::Abs(Hit.Push.X),FMath::Abs(Hit.Push.Z));
        const bool Top=Hit.Push.Z<-.90*Depth;
        const bool Corner=CRDentZones::IsFoldedCorner(Dents[Order[I]]);
        const double Along=Door?Hit.Point.X:Hit.Point.Y;
        const FVector Direction=Hit.Push/Depth;
        const double Seam=Door?.45*Stiffness+.35*Direction.X+.20*FMath::Clamp(Hit.Point.X/90.,-1.,1.)
            :Rear?.45*Stiffness+.35*Direction.Z+.20*FMath::Clamp((Hit.Point.Z-Zones->RearBumper.GetCenter().Z)
                /FMath::Max(1.,Zones->RearBumper.GetExtent().Z),-1.,1.):0.;
        const double Offset=Hit.Radius*(Door?.74+.07*Seam:Rear?.72+.06*Seam:.80);
        const double TowardCentre=Along>0.?-1.:1.;
        const int32 Lips=(!Door&&FMath::Abs(Along)<Offset*.30&&Dents.Num()==1)?2:1;
        for(int32 Lip=0;Lip<Lips&&Count<DentSlots;++Lip)
        {
            const double Sign=Lip==0?TowardCentre:-TowardCentre;
            // Corners kick the upper bumper edge up towards the grille.
            // Creases across a bonnet run back towards its hinge, while
            // the load from a roof landing spreads towards the side rails.
            const double End=Hit.Point.X>=0.?1.:-1.;
            // Pull just the trailing seam out of the side panel, letting
            // the front mount and wheel arch stay on the original shell.
            const double DoorEnd=Hit.Point.X<-34.?1.:-1.;
            const FVector Axis=Door?FVector(DoorEnd,0.,.24+Direction.Z*.25+.23*Seam)
                :Top?FVector(Hit.Point.X>70.?-.34:0.,Sign,0.)
                :Rear?FVector(.16+.09*Seam,Sign,(Corner?.30:.14)-.20*Seam)
                :FVector(-End*.19,Sign,Corner?.40:.22);
            const FVector Edge=Hit.Point+Axis.GetSafeNormal()*Offset;
            const float Radius=Hit.Radius*float(Door?.34-.05*Seam:Rear?.42+.04*Seam:.48);
            // A new hit takes precedence over a cosmetic fold.
            if(Dents.ContainsByPredicate([&](const FCRDent& D)
                {return FVector::DistSquared(Edge,D.Point)<FMath::Square(Radius*1.1);}))continue;
            const double Rise=FMath::Min(Depth*.46,(Depth-4.)*.82);
            const FVector Lift=Door?FVector(DoorEnd*.13,FMath::Sign(Hit.Point.Y),.28+.09*Seam).GetSafeNormal()
                :Corner?FVector(.28*End,0.,1.).GetSafeNormal()
                :Rear?(-Direction+FVector(0.,0.,.15-.19*Seam)).GetSafeNormal():-Direction;
            Shapes[Count++]={Edge,Lift*Rise,Radius,0.f};
        }
    }
    return Count;
}
}

void ACRVehicle::AddDent(const FVector& WorldPoint,float Amount,bool bDeferRefresh)
{
    if(!HasAuthority()||Amount<2.5f||!FMath::IsFinite(Amount)||WorldPoint.ContainsNaN())return;
    FCRDent D;D.Point=GetActorTransform().InverseTransformPosition(WorldPoint);
    FVector Inward(-D.Point.X,-D.Point.Y,0);
    const auto* Shell=HasMechanicalModel()?MechanicalParts[0].Get()
        :HasTrapPickupModel()?TrapPickupMesh.Get():HasImportedVehicleModel()?ImportedVehicleMesh.Get():nullptr;
    bool SurfaceResolved=false,bCornerFold=false,bBonnet=false;
    if(Shell&&Shell->GetStaticMesh())
    {
        const auto Zones=CRDentZones::ForVehicle(*this,*Shell);
        const FVector LocalContact=D.Point;
        const bool FrontCorner=!IsPanelDetached(0)&&BumperCorner(Zones.FrontBumper,LocalContact,1.);
        const bool RearCorner=!IsPanelDetached(1)&&BumperCorner(Zones.RearBumper,LocalContact,-1.);
        const FBox& Hood=Zones.Hood;
        if(Amount>=6.f&&(FrontCorner||RearCorner))
        {
            const FBox& Bumper=FrontCorner?Zones.FrontBumper:Zones.RearBumper;
            const double End=FrontCorner?1.:-1.,Side=LocalContact.Y>Bumper.GetCenter().Y?1.:-1.;
            D.Point=Bumper.GetClosestPointTo(LocalContact);
            D.Point.X=FMath::Lerp(D.Point.X,FrontCorner?Bumper.Max.X:Bumper.Min.X,.46);
            D.Point.Y=FMath::Lerp(D.Point.Y,Side>0.?Bumper.Max.Y:Bumper.Min.Y,.20);
            // The struck face still crushes inward. Its outer edge folds sideways
            // and down while the mounting points and collision stay in place.
            const double Reach=FMath::Clamp(FMath::Abs(LocalContact.Y-Bumper.GetCenter().Y)
                /FMath::Max(1.,Bumper.GetExtent().Y),0.,1.);
            Inward=FVector(-End,Side*(.40+.25*Reach),-.10-.10*Reach);
            bCornerFold=true;
            SurfaceResolved=true;
        }
        else if((Zones.HasSeparateHood?!IsPanelDetached(2):!CRBonnetResponse::Lost(*this))&&CRDentZones::OnHood(Hood,LocalContact))
        {
            D.Point=Hood.GetClosestPointTo(LocalContact);
            // At its leading edge a bonnet also concertinas rearward.
            const double Nose=FMath::Clamp((D.Point.X-Hood.Min.X)/FMath::Max(1.,Hood.GetSize().X),0.,1.);
            Inward=FVector(-.32*Nose,0.,-1.);
            bBonnet=true;
            SurfaceResolved=true;
        }
        const FBox Bounds=Shell->GetStaticMesh()->GetBoundingBox();
        const FTransform Pose=Shell->GetComponentTransform();
        const FVector Local=Pose.InverseTransformPosition(WorldPoint);
        const FVector Relative=(Local-Bounds.GetCenter())/Bounds.GetExtent().ComponentMax(FVector(1));
        const auto* Load=CRImpactLoad::For(*this);
        if(!SurfaceResolved&&Load&&HasMechanicalModel()&&ResolveDoorSkin(*this,*Load,D.Point))
        {
            Inward=FVector(0.,-FMath::Sign(D.Point.Y),0.);
            SurfaceResolved=true;
        }
        // The tall van's roof hardware and sports-car wings are outside
        // the cabin. Project a real roof hit onto the load-bearing bows.
        if(!SurfaceResolved&&Load&&HasMechanicalModel()&&Load->Inward.Z<-.24)
        {
            const auto Cabin=CabinPress(Kind,DoorSkin(Kind));
            // A glancing rollover can load the upper rail through the side.
            // Preserve which post took the blow when projecting onto the roof.
            const bool Rail=Load->Inward.Z>=-.61&&GetActorUpVector().Z<-.18&&
                Load->ClosingSpeed>1000.f&&FMath::Abs(D.Point.Y-Cabin.Centre.Y)>.53*Cabin.Half.Y;
            if((Rail||Load->Inward.Z<-.61)&&HitsCabinRoof(Cabin,D.Point))
            {
                const FVector Half(Cabin.Half.X*.94,FMath::Min(Cabin.Half.Y*.95,Cabin.Width*.93),0.);
                D.Point.X=FMath::Clamp(D.Point.X,Cabin.Centre.X-Half.X,Cabin.Centre.X+Half.X);
                D.Point.Y=FMath::Clamp(D.Point.Y,Cabin.Centre.Y-Half.Y,Cabin.Centre.Y+Half.Y);
                D.Point.Z=Cabin.Roof;
                Inward=Rail?FVector(0.,-.43*FMath::Sign(D.Point.Y-Cabin.Centre.Y),-1.):-FVector::UpVector;
                SurfaceResolved=true;
                // The rollover HP cost is intentionally small. Convert
                // only the normal component to additional visual travel,
                // never sliding speed, panel wear, or further health loss.
                if(GetActorUpVector().Z<-.18&&Load->ClosingSpeed>1100.f)
                    Amount+=(Rail?11.f:16.f)*FMath::SmoothStep(1100.f,2200.f,Load->ClosingSpeed);
            }
        }
        const bool TopLoad=Load&&Load->Inward.Z<-.61&&Relative.Z>.55&&FMath::Abs(Relative.X)<.6;
        if(!SurfaceResolved&&(TopLoad||(Relative.Z>.65&&Relative.Z>FMath::Max(FMath::Abs(Relative.X),FMath::Abs(Relative.Y)))))
        {
            FVector Surface=Bounds.GetClosestPointTo(Local);
            if(TopLoad)
            {
                // A vertical hit at the top corner of the rectangular chassis
                // belongs on the roof rail rather than high above the door.
                const double Reach=Bounds.GetExtent().Y*.65;
                Surface.Y=FMath::Clamp(Surface.Y,Bounds.GetCenter().Y-Reach,Bounds.GetCenter().Y+Reach);
            }
            Surface.Z=FMath::Max(Surface.Z,Bounds.Max.Z-Bounds.GetExtent().Z*.12);
            D.Point=GetActorTransform().InverseTransformPosition(Pose.TransformPosition(Surface));
            Inward=GetActorQuat().UnrotateVector(Pose.TransformVectorNoScale(-FVector::UpVector));
            SurfaceResolved=true;
        }
    }
    if(!SurfaceResolved&&HasMechanicalModel())
    {
        const auto* Body=Shell;
        int32 PanelSlot=INDEX_NONE;
        // Separate bumpers and bonnets occupy their own height range. Using
        // the full hull bounds lifts low bumper contacts toward a tall roof.
        // Project onto the actual struck panel while it remains attached.
        if(PanelDamageEnabled())
        {
            const int32 Slot=PanelSlotAt(D.Point);
            if(const auto* Panel=PanelComponent(Slot);Panel&&Panel->IsVisible()&&Panel->GetStaticMesh())
            {
                Body=Panel;
                PanelSlot=Slot;
            }
        }
        const FBox Bounds=Body->GetStaticMesh()->GetBoundingBox();
        const FTransform T=Body->GetComponentTransform();
        const FVector Centre=Bounds.GetCenter();
        FVector Local=T.InverseTransformPosition(WorldPoint);
        const FVector Extent=Bounds.GetExtent().ComponentMax(FVector(1));
        const FVector Relative=Local-Centre;
        const double Along=FMath::Abs(Relative.X)/Extent.X;
        const double Across=FMath::Abs(Relative.Y)/Extent.Y;
        Local=Bounds.GetClosestPointTo(Local);
        Local.Z=FMath::Clamp(Local.Z,Bounds.Min.Z+Extent.Z*.32,Bounds.Max.Z-Extent.Z*.10);
        // Wheel and ground contacts can be below the paint or inside the hull.
        // Bias toward the actual struck edge without jumping to a box corner.
        FVector Face;
        if(Across>Along&&PanelSlot!=0&&PanelSlot!=1)
        {
            Local.Y=FMath::Lerp(Local.Y,Relative.Y>=0?Bounds.Max.Y:Bounds.Min.Y,.54);
            Face=FVector(0,Relative.Y>=0?-1:1,0);
        }
        else
        {
            // A swept hit can land inside the bumper bounds. Its panel slot
            // still identifies which end of the vehicle faces outward.
            const bool Front=PanelSlot==0||(PanelSlot!=1&&Relative.X>=0);
            Local.X=FMath::Lerp(Local.X,Front?Bounds.Max.X:Bounds.Min.X,.54);
            Face=FVector(Front?-1:1,0,0);
        }
        D.Point=GetActorTransform().InverseTransformPosition(T.TransformPosition(Local));
        Inward=GetActorQuat().UnrotateVector(T.TransformVectorNoScale(Face));
    }
    else if(!SurfaceResolved)D.Point.Z=FMath::Clamp(D.Point.Z,40.,130.);
    const float Compliance=FMath::Clamp(205.f/CRDriveProfiles::Get(Kind).Durability,.63f,1.3f);
    const auto* Load=CRImpactLoad::For(*this);
    // Chassis compression has more travel than isolated cosmetic hits.
    // Keep shallow tangential contacts out of the full crush regime.
    const float Crush=Load?FMath::SmoothStep(3.f,15.f,Amount):0.f;
    const float MetalTravel=(Kind==ECRVehicleKind::Armored?8.f:12.f)*(1.f+.5f*Crush);
    // Sheet travel is independent of latch travel. Cap the accumulated
    // shallow dent itself, so a replay or a later refresh cannot turn a
    // series of parking knocks into a released lid.
    const bool FrontCorner=bCornerFold&&D.Point.X>0.;
    const float Release=(bBonnet||FrontCorner)?CRImpactLoad::BonnetLoad(Load,Amount/MaxHealth()):1.f;
    // Authored, velocity-free impacts share the other panels' depth budget.
    // Reduce their opening moment only, so equal marks stay equal when the
    // replicated dent history fills up.
    // Keep an upward decorative bumper lip small on a glancing blow: it
    // otherwise pokes above the closed sheet even when the hinge is at rest.
    const float MaxDepth=Load?FMath::Lerp(FrontCorner?6.f:4.5f,MetalTravel,Release):MetalTravel;
    if(bBonnet&&!Load)Inward.X*=Release;
    // One impact can dent a panel, but the same spot must have room to crease
    // further before the deformation cap is reached.
    // Distinguish a hard compression from a glancing strike even once
    // survival damage has saturated. Keep the existing panel travel cap.
    const float Severe=Load&&FMath::Abs(Load->Inward.Z)<.5?
        FMath::SmoothStep(1750.f,3150.f,Load->ClosingSpeed)*Load->LatchTransfer*Release:0.f;
    const float SingleHitLimit=MaxDepth*(.79f+(.12f+.055f*Severe)*Crush);
    // Only the authority samples the yield variation. Clients replay the
    // stored vector and never roll again while the vehicle is moving.
    const float Yield=Crush>0.f?1.f+FRandomStream(HashCombineFast(GetUniqueID(),
        uint32(GetWorld()->GetTimeSeconds()*60.f)+uint32(Kind)*37u)).FRandRange(-.075f,.075f)*Crush:1.f;
    // Let solid circuit impacts crease the sheet a little earlier. This
    // changes only the replicated shape, preserving HP, mounts and latch.
    const float FoldGain=bOnFoundryGrid&&Load?1.f+.16f*FMath::SmoothStep(850.f,1600.f,Load->ClosingSpeed):1.f;
    const float Depth=SingleHitLimit*(1.f-FMath::Exp(-Amount*Compliance*Yield*FoldGain*(1.f+.45f*Crush)/SingleHitLimit));
    if(Load&&bBonnet)
    {
        // The hood normal points down, so a frontal strike fails the general
        // normal alignment test. Retain axial compression and signed slip
        // in the replicated vector. A falling object pushes down locally.
        const double Axial=FMath::Clamp(-Load->Inward.X,0.,1.);
        const double Drag=FMath::Clamp(.50*Load->Shear.Y+.39*Load->Inward.Y,-.50,.50);
        // A low nose striking upwards curls the free edge. Keep its moment
        // in the axial component, beyond the range of an ordinary front hit.
        const double Under=FMath::SmoothStep(.08,.58,Load->Inward.Z+.37*Load->Shear.Z)
            *FMath::SmoothStep(.28,.74,Axial);
        // A latched panel may sink, but it stores no axial opening moment.
        // Later cosmetic hits must not reuse leverage from an earlier tap.
        Inward=FVector(FMath::Lerp((Inward.X-.15)*Axial,-.74,Under)*Release,Drag,-1.);
    }
    else if(Load)
        Inward=CRImpactLoad::Bend(Inward,*Load,bCornerFold);
    D.Push=Inward.GetSafeNormal()*Depth;
    if(D.Push.IsNearlyZero())D.Push=FVector(0,0,-1);
    int32 Slot=INDEX_NONE;
    double Closest=DBL_MAX;
    for(int32 i=0;i<Dents.Num();++i)
    {
        const double Distance=FVector::DistSquared(Dents[i].Point,D.Point);
        // A contact already inside the crushed patch can still deepen it
        // even when all material channels are in use.
        const double MergeDistance=Dents.Num()>=DentSlots
            ?FMath::Max(52.,CRDentZones::Radius(Dents[i])*.57):52.;
        if(Distance<Closest&&Distance<FMath::Square(MergeDistance)
            &&FVector::DotProduct(Dents[i].Push.GetSafeNormal(),D.Push.GetSafeNormal())>.70)
        {
            Slot=i;
            Closest=Distance;
        }
    }
    if(Slot!=INDEX_NONE)
    {
        const FCRDent& Previous=Dents[Slot];
        D.SurfacePattern=Previous.SurfacePattern;
        const double OldDepth=Previous.Push.Size(),NewDepth=D.Push.Size();
        if(bBonnet&&Release<1.f&&OldDepth>=MaxDepth)return;
        // A glancing scrape cannot drag an existing deep crease across a panel.
        const double Contact=FMath::Clamp(1.-Closest/FMath::Square(double(CRDentZones::Radius(Previous))),.20,1.);
        const double Share=NewDepth/(OldDepth+NewDepth);
        const double Limit=FMath::Max(OldDepth,double(MaxDepth));
        const double Travel=Share*Share*Contact*(1.-OldDepth/Limit);
        D.Point=FMath::Lerp(Previous.Point,D.Point,Travel);
        // Each blow uses a fraction of the remaining crush travel. A second
        // heavy impact no longer bottoms out the panel for the rest of play.
        const double Gain=(Limit-OldDepth)*(NewDepth/Limit)*.72*Contact;
        const double Crushed=FMath::Clamp(FMath::Max(NewDepth,OldDepth+Gain),OldDepth,Limit);
        // A genuine ram after a shallow tap determines the new lever arm.
        const bool Seated=OldDepth<5.||-Previous.Push.X<.12*FMath::Max(1.,-Previous.Push.Z);
        const double DirectionBlend=bBonnet&&Release>.5f&&Seated&&NewDepth>7.?1.:Travel;
        const FVector Direction=FMath::Lerp(Previous.Push.GetSafeNormal(),D.Push.GetSafeNormal(),DirectionBlend);
        D.Push=Direction.GetSafeNormal()*Crushed;
        if(D.Push.Equals(Previous.Push,.001)&&D.Point.Equals(Previous.Point,.001))return;
        Dents[Slot]=D;
    }
    else
    {
        const uint32 ContactKey=HashCombineFast(GetTypeHash(D.Point),GetTypeHash(D.Push));
        const uint32 CarKey=HashCombineFast(GetUniqueID(),uint32(GetWorld()->GetTimeSeconds()*60.f));
        D.SurfacePattern=ChooseDentPattern(Dents,HashCombineFast(ContactKey,CarKey));
        // Preserve the strongest old dents instead of making them disappear in impact order.
        if(Dents.Num()<DentHistory)Dents.Add(D);
        else
        {
            int32 Weakest=0;
            for(int32 i=1;i<DentHistory;++i)
                if(Dents[i].Push.SizeSquared()<Dents[Weakest].Push.SizeSquared())Weakest=i;
            // Equal-strength knocks (including rounding differences) must
            // never move the oldest crease across the car. Only trade a
            // shallow mark for a visibly stronger, independent contact.
            const double OldDepth=Dents[Weakest].Push.Size();
            if(D.Push.Size()<=OldDepth+FMath::Max(.45,OldDepth*.12))return;
            Dents[Weakest]=D;
        }
    }
    if(Dents.Num()>DentSlots)
    {
        // The first four records are tied to the body material channels.
        // Promote a new or re-struck crease only when it is visibly stronger.
        // A displaced record remains part of the damage history.
        int32 Weak=0,Strong=DentSlots;
        for(int32 I=1;I<DentSlots;++I)
            if(Dents[I].Push.SizeSquared()<Dents[Weak].Push.SizeSquared())Weak=I;
        for(int32 I=DentSlots+1;I<Dents.Num();++I)
            if(Dents[I].Push.SizeSquared()>Dents[Strong].Push.SizeSquared())Strong=I;
        const double DepthHere=Dents[Weak].Push.Size();
        if(Dents[Strong].Push.Size()>DepthHere+FMath::Max(.45,DepthHere*.12))
            Dents.Swap(Weak,Strong);
    }
    if(!bDeferRefresh){RefreshDents();ForceNetUpdate();}
}
namespace
{
constexpr float DentReturnTime=.183f;

float Compression(const FCRDentChannel& C)
{
    if(C.Peak<=0.f)return 1.f;
    const float T=C.Age-C.Delay;
    // Show an initial bite on the contact frame. The load reaches the
    // adjacent sheet slightly later than the panel which actually struck.
    const float Bite=C.Delay>0.f?0.f:.068f;
    if(T<=0.f)return Bite;
    if(T<C.Peak)
    {
        const float X=T/C.Peak;
        // Vary the rate continuously from the first contact to peak force.
        // The last derivative is zero where relaxation starts.
        const float Travel=X*(.72f+X*(1.56f-1.28f*X));
        return FMath::Lerp(Bite,1.f+C.Spring,Travel);
    }
    const float Return=(T-C.Peak)/DentReturnTime;
    if(Return>=1.f)return 1.f;
    return 1.f+C.Spring*(1.f-FMath::SmoothStep(0.f,1.f,Return));
}

FVector DisplayedPush(const FCRDentChannel& C)
{
    if(C.Peak<=0.f)return C.Target;
    return FMath::Lerp(C.Start,C.Target,double(Compression(C)));
}

void UploadDents(ACRVehicle& Car,int32 FlexSlot=INDEX_NONE,double Flex=0.)
{
    const int32 Count=Car.DentMotionCount;
    FDentShape Shapes[DentSlots];
    for(int32 I=0;I<Count;++I)
    {
        const FCRDentChannel& C=Car.DentMotion[I];
        Shapes[I]={C.Point,DisplayedPush(C),C.Radius,C.Paint};
        if(I==FlexSlot)Shapes[I].Push.Y+=Flex;
        // A corner can snag during the crush animation. Do not lose that
        // short impulse while waiting for the sheet to settle.
        if(Car.bAnimatingDents&&I>=Car.Dents.Num()&&C.Target.Y*FMath::Sign(C.Point.Y)>6.)
        {
            const auto Skin=DoorSkin(Car.Kind);
            if(Skin.Width>0.&&FMath::Abs(C.Point.X-Skin.Rear)<26.&&C.Point.Z>=Skin.Height)
                if(const auto* Track=Car.FindComponentByClass<UCRSideTrack>())
                    Shapes[I].Push.Y+=7.*FMath::Sign(C.Point.Y)*Track->ReleasePull(FMath::Sign(C.Point.Y));
        }
    }
    FDentShape Extra[DentHistory-DentSlots];
    const int32 ExtraCount=Count==DentSlots?
        FMath::Clamp(Car.Dents.Num()-DentSlots,0,DentHistory-DentSlots):0;
    if(ExtraCount>0)
    {
        TOptional<CRDentZones::FZones> Zones;
        if(Car.HasMechanicalModel()&&Car.MechanicalParts[0]&&Car.MechanicalParts[0]->GetStaticMesh())
            Zones=CRDentZones::ForVehicle(Car,*Car.MechanicalParts[0]);
        for(int32 I=0;I<ExtraCount;++I)
            Extra[I]=SurfaceShape(Car,Car.Dents[DentSlots+I],Zones,DoorSkin(Car.Kind));
    }
    const auto Upload=[&Car,Count,&Shapes,&Extra,ExtraCount](UStaticMeshComponent* B)
    {
        if(!B)return;
        const FTransform ToMesh=Car.GetActorTransform().GetRelativeTransform(B->GetComponentTransform());
        const float Scale=float(ToMesh.GetScale3D().GetAbs().GetMin());
        float Data[DentSlots*8]={};
        // Every separate bonnet, wing or bumper can use its own four channels.
        // Never replace a shape whose influence overlaps this piece; that would
        // open a seam where adjacent panels share the same displacement.
        const FBox Bounds=ExtraCount&&B->GetStaticMesh()?B->GetStaticMesh()->GetBoundingBox():FBox(ForceInit);
        uint32 Used=0;
        for(int32 i=0;i<Count;++i)
        {
            const FDentShape* Selected=&Shapes[i];
            if(Bounds.IsValid&&Bounds.ComputeSquaredDistanceToPoint(ToMesh.TransformPosition(Selected->Point))>
                FMath::Square(Selected->Radius*Scale+4.f))
            {
                double Best=0.;
                int32 SlotId=INDEX_NONE;
                for(int32 J=0;J<ExtraCount;++J)
                {
                    if(Used&(1u<<J))continue;
                    const double Dist2=Bounds.ComputeSquaredDistanceToPoint(ToMesh.TransformPosition(Extra[J].Point));
                    const double R=FMath::Max(1.,double(Extra[J].Radius*Scale));
                    const double Force=Extra[J].Push.SizeSquared()*(1.-Dist2/(R*R));
                    if(Force>Best){Best=Force;SlotId=J;}
                }
                if(SlotId!=INDEX_NONE){Selected=&Extra[SlotId];Used|=1u<<SlotId;}
            }
            const FVector3f P(ToMesh.TransformPosition(Selected->Point));
            const FVector3f Push(ToMesh.TransformVector(Selected->Push));
            float* Slot=Data+i*8;
            Slot[0]=P.X;Slot[1]=P.Y;Slot[2]=P.Z;Slot[3]=Selected->Radius*Scale;
            Slot[4]=Push.X;Slot[5]=Push.Y;Slot[6]=Push.Z;Slot[7]=Selected->Wear;
        }
        // Wear encodes paint, lamp and glass bits. Never tween it.
        B->SetCustomPrimitiveDataFloatArray(0,MakeConstArrayView(Data));
        if(B->BoundsScale!=1.25f)B->SetBoundsScale(1.25f);
    };
    if(Car.HasMechanicalModel())
    {
        // The Hornet's split core has a rigid lip behind the door. Keep
        // the continuous painted shell while both bumpers are intact.
        if(Car.Kind==ECRVehicleKind::Hornet&&Car.PanelDamageEnabled()&&Car.Health>0.f&&
            !Car.bBombShattered&&!Car.IsPhasing()&&Car.FleetPanels.IsValidIndex(7)&&Car.FleetPanels[7])
        {
            const bool DoorOnly=!Car.Dents.IsEmpty()&&
                (!Car.PanelWear.IsValidIndex(1)||(!Car.PanelWear[0]&&!Car.PanelWear[1]))&&
                !Car.Dents.ContainsByPredicate([&](const FCRDent& D){
                    return !OnDoorSkin({D.Point,D.Push,0.f,0.f},DoorSkin(Car.Kind));});
            if(DoorOnly)
            {
                for(auto& Panel:Car.FleetPanels)if(Panel)Panel->SetVisibility(false);
                Car.MechanicalParts[0]->SetVisibility(true);
            }
            else if(!Car.Dents.IsEmpty()&&!Car.FleetPanels[7]->GetVisibleFlag()&&Car.MechanicalParts[0]->GetVisibleFlag())
                Car.RefreshFleetPanels(true);
        }
        if(const auto* M=CRMovingFleet::Find(Car.Kind))
            for(int32 i=0;i<M->Count;++i)if(M->Parts[i].Type==0)Upload(Car.MechanicalParts[i]);
    }
    else if(Car.HasJumpKartModel())
    {
        Upload(Car.JumpKartChassis);
        for(int32 i:{0,1,10,11,14,15,18,19,20})
            if(Car.JumpKartParts.IsValidIndex(i))Upload(Car.JumpKartParts[i]);
    }
    else if(Car.HasTrapPickupModel())Upload(Car.TrapPickupMesh);
    else if(Car.HasImportedVehicleModel())Upload(Car.ImportedVehicleMesh);
    else for(int32 i=0;i<FMath::Min(8,Car.Parts.Num());++i)Upload(Car.Parts[i]);
    for(auto P:Car.FleetPanels)if(P&&P->GetStaticMesh()&&(P->GetVisibleFlag()||!Count))Upload(P.Get());
    // Copy the same displacements to both cut pieces and follow the hinge.
    CRVehicleUnderbody::RefreshEngine(Car);
    CRCabin::Refresh(Car);
    UCRSideTrack::Refresh(Car);
}
}

void CRDoor::UpdateFlex(ACRVehicle& Car,float Delta,const FVector& PriorVelocity)
{
    if(Delta<=0.f||Car.GetNetMode()==NM_DedicatedServer||Car.bAnimatingDents||Car.IsPhasing()
        ||Car.Dents.IsEmpty()||Car.DentMotionCount<=Car.Dents.Num()||!Car.HasMechanicalModel()
        ||Car.Kind==ECRVehicleKind::Klin)return;
    const auto Skin=DoorSkin(Car.Kind);
    const auto* Body=Car.MechanicalParts[0].Get();
    if(!Body||Skin.Width<=0.)return;
    const auto& Data=Body->GetCustomPrimitiveData().Data;
    for(int32 I=Car.Dents.Num();I<Car.DentMotionCount;++I)
    {
        const auto& C=Car.DentMotion[I];
        const double Side=FMath::Sign(C.Point.Y);
        if(C.Target.Y*Side<6.||C.Point.Z<Skin.Height||FMath::Abs(C.Point.X-Skin.Rear)>26.
            ||FMath::Abs(FMath::Abs(C.Point.Y)-Skin.Width)>10.||!Data.IsValidIndex(I*8+6))continue;
        if(!Car.Dents.ContainsByPredicate([&](const FCRDent& D){
            return D.Point.Y*Side>0.&&D.Push.Y*Side<-9.&&D.Point.X>=Skin.Rear-5.&&D.Point.X<=Skin.Front+5.;}))continue;
        // Read the current visual offset, never integrate it into saved damage.
        const auto Local=Body->GetComponentTransform().GetRelativeTransform(Car.GetActorTransform());
        const int32 P=I*8+4;
        const double Held=FMath::Clamp(Side*(Local.TransformVector(FVector(Data[P],Data[P+1],Data[P+2])).Y-C.Target.Y),0.,9.);
        const double Prev=PriorVelocity.Size2D();
        const double Lost=Prev-Car.GetVelocity().Size2D();
        const double Decel=FMath::SmoothStep(140.,980.,Lost/Delta)*FMath::SmoothStep(55.,265.,Prev);
        const auto* Track=Car.FindComponentByClass<UCRSideTrack>();
        const double Hook=Track?Track->ReleasePull(Side):0.;
        const double Goal=FMath::Min(8.,3.2*Decel+7.*Hook);
        double Next=FMath::Lerp(Held,Goal,1.-FMath::Exp(-Delta*(Goal>Held?21.:12.)));
        if(Next<.025)Next=0.;
        if(FMath::Abs(Next-Held)>.005)UploadDents(Car,I,Next*Side);
        return;
    }
}

float ACRVehicle::DentTravel(int32 Slot) const
{
    if(!bAnimatingDents||Slot<0||Slot>=DentMotionCount)return 1.f;
    const auto& C=DentMotion[Slot];
    if(C.Peak<=0.f||C.Target.IsNearlyZero())return 1.f;
    // During a second hit keep the displacement already borne by the hinge.
    const double Held=FMath::Clamp((C.Start|C.Target)/C.Target.SizeSquared(),0.,1.);
    return FMath::Min(1.08f,FMath::Lerp(float(Held),1.f,Compression(C)));
}

void ACRVehicle::RefreshDents()
{
    if(GetNetMode()==NM_DedicatedServer)return;
    FDentShape Shapes[DentSlots];
    const int32 Count=BuildDentShapes(*this,Shapes);
    static_assert(UE_ARRAY_COUNT(DentMotion)==DentSlots);
    const bool Animate=bCrushingContact||(GetNetMode()==NM_Client&&HasActorBegunPlay());
    const FBonnet Response=BonnetFor(Kind);
    const auto Skin=DoorSkin(Kind);
    const bool DoorMotion=Count>0&&OnDoorSkin(Shapes[0],Skin);
    const float Yield=FMath::Clamp(float((Response.Travel-.84)/.31),0.f,1.f);
    const float ContactTime=.094f+.024f*Yield;
    bool Moving=false;
    for(int32 I=0;I<Count;++I)
    {
        const auto& S=Shapes[I];
        auto& C=DentMotion[I];
        const bool SameSheet=I<DentMotionCount&&(C.Paint>0.f)==(S.Wear>0.f)
            &&FVector::DistSquared(C.Point,S.Point)<FMath::Square(45.)&&(C.Target|S.Push)>0.;
        // Replication, phase changes and panel swaps may upload the same
        // snapshot twice. Do not rewind a moving or already settled crease.
        if(SameSheet&&C.Target.Equals(S.Push,.001)&&C.Point.Equals(S.Point,.01))
        {
            C.Paint=S.Wear;
            C.Radius=S.Radius;
            Moving|=C.Peak>0.f;
            continue;
        }
        const FVector Previous=SameSheet?DisplayedPush(C):FVector::ZeroVector;
        C=FCRDentChannel{};
        C.Target=S.Push;C.Point=S.Point;C.Paint=S.Wear;C.Radius=S.Radius;
        const float DeltaCm=float(FVector::Dist(S.Push,Previous));
        if(!Animate||DeltaCm<.12f)continue;
        // A fixed delay per affected region makes the rail compress before
        // the raised ridge. All timings are elapsed seconds, never tick counts.
        const bool Secondary=I>=Dents.Num();
        C.Delay=Secondary?.026f:0.f;
        C.Start=Previous;
        const float Load=FMath::SmoothStep(2.f,14.f,DeltaCm);
        C.Peak=ContactTime*(.73f+.44f*Load);
        if(DoorMotion)
        {
            // Door pressure builds from the bumper to the waist, then to
            // the latch. A released lower seam follows the top edge.
            if(Secondary)C.Delay=S.Push.Y*S.Point.Y>0.?(S.Point.Z<0.?.073f:.049f):.023f;
            C.Peak*=Secondary?1.52f:1.28f;
        }
        if(Secondary)C.Delay*=1.16f;
        C.Spring=FMath::Min(1.60f/DeltaCm,.084f+.038f*(1.f-Yield)+.021f*Load);
        if(Secondary)C.Spring*=.70f;
        Moving=true;
    }
    for(int32 I=Count;I<DentMotionCount;++I)DentMotion[I]=FCRDentChannel{};
    DentMotionCount=uint8(Count);
    bAnimatingDents=Moving;
    if(Moving&&HasMechanicalModel())AnimateFleetPanels(0.f);
    UploadDents(*this);
}

void ACRVehicle::AdvanceDentAnimation(float Delta)
{
    if(!bAnimatingDents||Delta<=0.f||!FMath::IsFinite(Delta))return;
    bAnimatingDents=false;
    for(int32 I=0;I<DentMotionCount;++I)
    {
        auto& C=DentMotion[I];
        if(C.Peak<=0.f)continue;
        C.Age+=Delta;
        if(C.Age>=C.Delay+C.Peak+DentReturnTime)
            C.Peak=0.f;
        else bAnimatingDents=true;
    }
    if(!bAnimatingDents&&HasMechanicalModel())AnimateFleetPanels(0.f);
    UploadDents(*this);
}
