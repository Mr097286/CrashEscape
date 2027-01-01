#include "CRPolarIce.h"
#include "CRTrackFork.h"
#include "CRPolarPort.h"
#include "../CRGame.h"
#include "Components/BoxComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#endif

namespace CRPolarIce
{
namespace
{
    using V=FVector;
    const V Up=V::UpVector;
    constexpr double In=CRTrackFork::PortIn,Lip=.183,IceStart=.190,IceEnd=.256,ExitLip=.282,Runout=.287,Out=CRTrackFork::PortOut;
    constexpr double Seam=1226.,Edge=3680.,Frozen=120.;
    constexpr int32 Rows=7,Columns=3;
    constexpr float Warning=.49f,Thaw=8.5f;
    const FColor Gold(255,130,16),Cream(255,227,170),Lamp(255,185,54),Steel(39,59,88),Iron(11,21,34),
        Frost(139,209,255),Aqua(14,183,238),Snow(217,244,255);
    double L(){return CRPolarPort::Length();}
    V Point(double T,double Y,double Z)
    {
        V P=CRPolarPort::Point(T*L(),Y);P.Z=Z;return P;
    }
    double Depth(double T)
    {
        return Seam+CRTrackFork::IceWidth(T);
    }
    // The lip has a modest positive tangent. Too much vertical impulse here
    // would launch the faster cars past the far side of the ice.
    double Level(double T)
    {
        const double Deck=CRPolarPort::Point(T*L()).Z;
        if(T<=.164)return Deck;
        if(T<=Lip)
        {
            const double U=(T-.164)/(Lip-.164);
            return 600.+215.*(U*U*(2.68-1.68*U));
        }
        if(T<=IceStart)
        {
            // Match both the outgoing tangent of the lip and the flat ice.
            // The previous quadratic began with a 162% downhill grade right
            // after the uphill lip, presenting a sharp edge in both directions.
            const double U=(T-Lip)/(IceStart-Lip);
            const double Slope=215.*(2.*2.68-3.*1.68)*(IceStart-Lip)/(Lip-.164);
            return FMath::Lerp(815.,Frozen,U*U*(3.-2.*U))+Slope*U*FMath::Square(1.-U);
        }
        if(T<=IceEnd)return Frozen;
        if(T<=ExitLip)
        {
            const double U=(T-IceEnd)/(ExitLip-IceEnd);
            return FMath::Lerp(Frozen,CRPolarPort::Point(ExitLip*L()).Z+75.,U*U*(2.38-1.38*U));
        }
        // The launch tangent stays positive up to the crest. Close the
        // former 75 cm cliff with a six-metre fall-away that can be driven
        // in either direction and meets the flat merge without a step.
        const double Landing=FMath::Clamp((T-ExitLip)/(Runout-ExitLip),0.,1.);
        return Deck-.6+75.6*FMath::Square(1.-Landing);
    }
    double Station(int32 Row){return FMath::Lerp(IceStart,IceEnd,double(Row)/Rows);}
    double Lane(int32 Column){return FMath::Lerp(Seam,Edge,double(Column)/Columns);}
    int32 Cell(double T,double Y)
    {
        if(T<IceStart||T>=IceEnd||Y<=Seam||Y>=Edge)return INDEX_NONE;
        return FMath::Clamp(FMath::FloorToInt((T-IceStart)*Rows/(IceEnd-IceStart)),0,Rows-1)*Columns+FMath::Clamp(int((Y-Seam)*Columns/(Edge-Seam)),0,Columns-1);
    }
    bool Wear(FTile& Tile,float Clock,bool Hard)
    {
        if(Tile.BreakAt>=0.f||Tile.OpenAt>=0.f)return false;
        Tile.Wear+=Hard?2:1;
        if(Tile.Wear>=3)Tile.BreakAt=Clock+Warning;
        return true;
    }
    void Change(FTile& Tile,bool Solid)
    {
        if(auto* M=Tile.Deck.Get())
        {
            M->SetCollisionEnabled(Solid?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision);
            M->SetVisibility(Solid);
        }
        if(auto* M=Tile.Details.Get())M->SetVisibility(Solid);
        if(auto* M=Tile.Cracks.Get())M->SetVisibility(false);
    }
    void Update(FTile& Tile,float Clock,bool Occupied)
    {
        if(Tile.BreakAt>=0.f&&Clock>=Tile.BreakAt)
        {
            Tile.BreakAt=-1.f;Tile.OpenAt=Clock;Change(Tile,false);
        }
        if(Tile.OpenAt>=0.f)
        {
            const float Age=Clock-Tile.OpenAt;
            if(auto* B=Tile.Shards.Get())
            {
                if(Age<.87f)
                {
                    if(!B->IsVisible())B->SetVisibility(true);
                    B->SetWorldLocation(Tile.Centre+Up*(632.*Age-883.*Age*Age));
                    B->SetWorldScale3D(V(.22+Age*1.52));
                }
                else if(B->IsVisible())B->SetVisibility(false);
            }
            if(Age>=Thaw&&!Occupied)
            {
                Tile.OpenAt=-1.f;Tile.Wear=0;Change(Tile,true);
            }
        }
        else if(Tile.Wear>0)
        {
            if(auto* C=Tile.Cracks.Get())
            {
                const bool Show=Tile.BreakAt<0.f||FMath::Frac(Clock*7.f)<.72f;
                if(C->IsVisible()!=Show)C->SetVisibility(Show);
            }
        }
    }

    struct FMesh : FProcMeshSection
    {
        uint32 Add(V P,V Normal,FColor Tint,double U=0.,double W=0.)
        {
            auto& A=ProcVertexBuffer.AddDefaulted_GetRef();A.Position=P;A.Normal=Normal;
            A.Color=Tint;A.UV0=FVector2D(U,W);
            A.Tangent=FProcMeshTangent(((FMath::Abs(Normal.Z)<.8?Up:V::RightVector)^Normal).GetSafeNormal(),false);
            SectionLocalBox+=P;
            return uint32(ProcVertexBuffer.Num()-1);
        }
        void Quad(V A,V B,V C,V D,FColor Tint,double U=1.,double W=1.)
        {
            const V Normal=((B-A)^(D-A)).GetSafeNormal(1.e-10,Up);
            const uint32 K=Add(A,Normal,Tint);
            Add(B,Normal,Tint,U,0.);Add(C,Normal,Tint,U,W);Add(D,Normal,Tint,0.,W);
            ProcIndexBuffer.Append({K,K+2,K+1,K,K+3,K+2});
        }
        void Face(V P,V R,V U,FColor Tint)
        {
            Quad(P-R+U,P+R+U,P+R-U,P-R-U,Tint);
        }
        void Beam(V A,V B,double Radius,FColor Tint)
        {
            const V F=(B-A).GetSafeNormal();
            const V Y=((FMath::Abs(F.Z)<.9?Up:V::RightVector)^F).GetSafeNormal()*Radius;
            const V Z=F^Y;
            const V D=(B-A)*.5,P=(A+B)*.5;
            Face(P+Z,D,-Y,Tint);Face(P-Z,D,Y,Tint);
            Face(P+Y,D,Z,Tint);Face(P-Y,-D,Z,Tint);
            Face(A,Y,Z,Tint);Face(B,-Y,Z,Tint);
        }
        UProceduralMeshComponent* Spawn(AActor& Owner,UMaterialInterface* Material,bool Solid=false,V Origin=V::ZeroVector)
        {
            if(!ProcIndexBuffer.Num())return nullptr;
            auto* M=NewObject<UProceduralMeshComponent>(&Owner,NAME_None,RF_Transient);
            M->SetMobility(EComponentMobility::Movable);M->SetupAttachment(Owner.GetRootComponent());
            M->SetRelativeTransform(FTransform(Origin).GetRelativeTransform(Owner.GetActorTransform()));
            M->SetCollisionProfileName(Solid?TEXT("BlockAll"):TEXT("NoCollision"));
            M->SetCollisionEnabled(Solid?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision);
            if(Solid)M->SetCollisionObjectType(ECC_WorldStatic);
            M->SetCollisionResponseToChannel(ECC_Camera,ECR_Ignore);
            M->SetCanEverAffectNavigation(false);M->SetGenerateOverlapEvents(false);
            M->SetCastShadow(false);M->bUseComplexAsSimpleCollision=true;M->bUseAsyncCooking=false;
            bEnableCollision=Solid;
            M->SetMaterial(0,Material);M->RegisterComponent();M->SetProcMeshSection(0,*this);
            return M;
        }
    };
    void BuildRamp(FMesh& Road,FMesh& Asphalt,FMesh& Rails,FMesh& Barrier,FMesh& Paint,FMesh& Glow,FMesh& Trim,
        double Start,double Finish,bool Apron=false)
    {
        // Only the short, steep catch needs tighter tessellation. Keep the
        // road and its two retaining walls on the same station grid.
        const int32 Count=FMath::CeilToInt((Finish-Start)*L()/(Apron?24.:72.));
        for(int32 I=0;I<Count;++I)
        {
            const double A=FMath::Lerp(Start,Finish,double(I)/Count),B=FMath::Lerp(Start,Finish,double(I+1)/Count);
            const double T=(A+B)*.5,EA=Depth(A),EB=Depth(B);
            const double H=Level(A);
            const double K=Level(B);
            const bool Ramp=(T>.164&&T<Lip)||(T>IceEnd&&T<ExitLip);
            const V P=Point(A,Seam,H),Q=Point(B,Seam,K),U=Point(A,EA,H),W=Point(B,EB,K);
            if(Start!=IceStart)
            {
                if(!Ramp&&!Apron)
                {
                    // An open rail-side launch lane with a continuous amber
                    // shoulder. Leave the line dotted where cars can cross.
                    if(FMath::Min(EA,EB)>Seam+70.)
                    {
                        Paint.Quad(Point(A,EA-65.,H+2.7),Point(B,EB-65.,K+2.7),
                                   Point(B,EB-49.,K+2.7),Point(A,EA-49.,H+2.7),Lamp);
                        if((Start==In||Start==Runout)&&I%7<3)
                            Paint.Quad(Point(A,Seam-21.,H+2.5),Point(B,Seam-21.,K+2.5),
                                       Point(B,Seam-3.,K+2.5),Point(A,Seam-3.,H+2.5),Cream);
                    }
                    const double StartV=1.-A*42.,EndV=1.-B*42.;
                    const double U0=CRTrackFork::Bare(0.),UA=CRTrackFork::Bare(EA-Seam),UB=CRTrackFork::Bare(EB-Seam);
                    if((U-P).SizeSquared()<.001||(W-Q).SizeSquared()<.001){
                        Asphalt.Add(P,Up,FColor::White,U0,StartV);
                        const uint32 N=Asphalt.ProcVertexBuffer.Num()-1;
                        Asphalt.Add(Q,Up,FColor::White,U0,EndV);
                        if(EA<=Seam)Asphalt.Add(W,Up,FColor::White,UB,EndV);
                        else Asphalt.Add(U,Up,FColor::White,UA,StartV);
                        Asphalt.ProcIndexBuffer.Append({N,N+2,N+1});
                    }else{
                    const uint32 BaseIndex=Asphalt.Add(P,Up,FColor::White,U0,StartV);
                    Asphalt.Add(Q,Up,FColor::White,U0,EndV);
                    Asphalt.Add(W,Up,FColor::White,UB,EndV);
                    Asphalt.Add(U,Up,FColor::White,UA,StartV);
                    Asphalt.ProcIndexBuffer.Append({BaseIndex,BaseIndex+2,BaseIndex+1,BaseIndex,BaseIndex+3,BaseIndex+2});
                    }
                }
                else
                {
                    const double StartV=(A-Start)*L()/532.,EndV=(B-Start)*L()/532.;
                    const int32 Cuts=Apron?8:1;
                    for(int32 Cut=0;Cut<Cuts;++Cut)
                    {
                        const double V0=double(Cut)/Cuts,V1=double(Cut+1)/Cuts;
                        const V X=FMath::Lerp(P,U,V0),Y=FMath::Lerp(Q,W,V0);
                        const V Normal=((Y-X)^(U-P)).GetSafeNormal(1.e-9,Up);
                        const FColor DeckTint=Ramp?FColor(41,42,45):FColor(111,149,184);
                        const uint32 BaseIndex=Road.Add(X,Normal,DeckTint,4.*V0,StartV);
                        Road.Add(Y,Normal,DeckTint,4.*V0,EndV);
                        Road.Add(FMath::Lerp(Q,W,V1),Normal,DeckTint,4.*V1,EndV);
                        Road.Add(FMath::Lerp(P,U,V1),Normal,DeckTint,4.*V1,StartV);
                        Road.ProcIndexBuffer.Append({BaseIndex,BaseIndex+2,BaseIndex+1,BaseIndex,BaseIndex+3,BaseIndex+2});
                    }
                }
                if(Ramp)
                {
                    // Recessed steel grating runs along the launch direction.
                    if(I%4==0)
                        Rails.Quad(P+Up*1.12,FMath::Lerp(P,Q,.056)+Up*1.12,FMath::Lerp(U,W,.056)+Up*1.12,U+Up*1.12,Iron);
                    for(double Side:{.12,.28,.72,.88})
                    {
                        const V X=FMath::Lerp(P,U,Side)+Up*2.,Y=FMath::Lerp(Q,W,Side)+Up*2.;
                        Rails.Quad(X,Y,Y+(W-Q)*.005,X+(U-P)*.005,Steel);
                    }
                }
            }
            for(int32 Side:{-1,1})
            {
                const bool Divider=Side<0;
                if(Divider&&(T<.164||T>=Runout))continue;
                // The upper road extends 17 cm beyond Seam. Put its edge
                // inside a solid parapet instead of leaving it exposed to
                // a car descending from the jump. The ice runs under the
                // parapet, never a permanent horizontal ledge on the ice side.
                const V D=Divider?Point(A,Seam+24.,H):U,E=Divider?Point(B,Seam+24.,K):W;
                const V Inward=(P-U).GetSafeNormal(1.e-9,(Q-W).GetSafeNormal())*double(Side);
                const V InwardEnd=(Q-W).GetSafeNormal(1.e-9,(P-U).GetSafeNormal())*double(Side);
                const V Front=(E-D).GetSafeNormal2D();
                const double HA=Divider?FMath::Max(H,CRPolarPort::Point(A*L()).Z):H;
                const double HB=Divider?FMath::Max(K,CRPolarPort::Point(B*L()).Z):K;
                const V Top(D.X,D.Y,HA),Tail(E.X,E.Y,HB);
                // Continue the high catch fence through take-off and landing.
                // Taper with station so adjoining pieces share their end cap.
                auto GuardAt=[](double S){
                    return 94.+180.*FMath::SmoothStep(.169,Lip,S)*(1.-FMath::SmoothStep(.215,.237,S));
                };
                const V Foot(D.X,D.Y,Divider?-200.:H-165.),End(E.X,E.Y,Divider?-200.:K-165.);
                if(Divider){
                    // One continuous facing from the submerged toe to the
                    // cap. The two coincident skins used to fight on bends.
                    const V F=Foot-Up*4.,G=End-Up*4.;
                    Rails.Quad(G,F,Top+Up*24.,Tail+Up*24.,FColor(44,71,99));
                    if(T>Lip&&T<IceEnd){
                        for(int J=1;J<5;++J){
                            const V M=FMath::Lerp(D,Top,J/5.)+Inward*1.6;
                            const V N=FMath::Lerp(E,Tail,J/5.)+InwardEnd*1.6;
                            Rails.Quad(N,M,M+Up*4.,N+Up*4.,J==1?Frost:Steel);
                        }
                    }
                    // Opposing coincident triangles can return conflicting
                    // normals on a glancing hit. Separate the two contact
                    // faces and close the crown over the full length.
                    const V BackA=Point(A,Seam-12.,-200.),BackB=Point(B,Seam-12.,-200.);
                    const V CapA=Top+Up*GuardAt(A),CapB=Tail+Up*GuardAt(B);
                    const V InnerA=BackA+Up*(200.+HA+GuardAt(A)),InnerB=BackB+Up*(200.+HB+GuardAt(B));
                    if(GuardAt(A)>94.||GuardAt(B)>94.){
                        // Rolled upper lip follows both rows of fence wires.
                        const V A0=CapA-Inward*7.,A1=CapB-InwardEnd*7.;
                        Rails.Quad(A0,A1,A1-InwardEnd*9.,A0-Inward*9.,Snow);
                        Rails.Quad(A1,A0,A0-Up*7.,A1-Up*7.,Steel);
                        Rails.Quad(A0-Inward*9.,A1-InwardEnd*9.,A1-InwardEnd*9.-Up*7.,A0-Inward*9.-Up*7.,Steel);
                        if(I%(Apron?11:4)==0)Rails.Beam(Top+Up*89.-Inward*11.,A0-Inward*4.,5.6,Steel);
                        for(int J=1;J<=4;++J)
                        {
                            const V M=FMath::Lerp(Top+Up*94.,CapA,J*.2)-Inward*11.;
                            const V N=FMath::Lerp(Tail+Up*94.,CapB,J*.2)-InwardEnd*11.;
                            Rails.Quad(N,M,M+Up*3.1,N+Up*3.1,Steel);
                        }
                    }
                    Barrier.Quad(End,Foot,CapA,CapB,Steel);
                    Barrier.Quad(BackA,BackB,InnerB,InnerA,Steel);
                    Barrier.Quad(InnerA,InnerB,CapB,CapA,Steel);
                    // Keep the high catch fence open between its wires.
                    // Recess the service panels inside the collision plane
                    // and bring only the lips of the rolled rails to it.
                    const V WallA(BackA.X,BackA.Y,HA),WallB(BackB.X,BackB.Y,HB);
                    auto Skin=[&](double Bottom,double U,double Crown,double V1,FColor Tint)
                    {
                        Rails.Quad(WallA+Inward*U+Up*Bottom,WallB+InwardEnd*U+Up*Bottom,
                            WallB+InwardEnd*V1+Up*Crown,WallA+Inward*V1+Up*Crown,Tint);
                    };
                    Rails.Quad(BackA+Inward*2.,BackB+InwardEnd*2.,WallB+InwardEnd*2.,WallA+Inward*2.,Steel);
                    Skin(0.,2.,11.,2.,FColor(29,46,68));
                    Skin(11.,2.,19.,8.,Steel);
                    Skin(19.,8.,32.,8.,Iron);
                    Skin(32.,8.,36.,.8,Steel);
                    Skin(36.,.8,42.,.8,Frost);
                    Skin(42.,.8,49.,7.8,Steel);
                    Skin(49.,7.8,64.,7.8,Iron);
                    Skin(64.,7.8,72.,.65,FColor(93,126,150));
                    Skin(72.,.65,79.,.65,Steel);
                    Skin(79.,.65,86.,8.,Frost);
                    Skin(86.,8.,90.,8.,Iron);
                    Skin(90.,8.,94.,0.,Steel);
                    Skin(94.,0.,94.,24.,Snow);
                    if(Ramp)
                    {
                        // Surface-following rolled red/white lip. These rails
                        // are outside the take-off path, inside the wall top.
                        Skin(94.4,2.,98.,5.,Steel);
                        Skin(98.,5.,99.,17.,(I/3)%2?FColor(179,31,20):Snow);
                        Skin(99.,17.,94.4,21.,Frost);
                    }
                    if(I%(Apron?9:3)==0)
                    {
                        const V MidPoint=FMath::Lerp(WallA,WallB,.5);
                        const V Brace=MidPoint+Inward*4.2;
                        Rails.Beam(Brace+Up*9.,Brace+Up*90.,4.1,Steel);
                        for(double Bolt:{39.,75.})
                            Trim.Face(MidPoint+Up*Bolt-Inward*.63,Front*2.2,Up*2.2,Iron);
                        Rails.Face(MidPoint+Up*56.-Inward*.61,Front*8.6,Up*6.8,Iron);
                        Paint.Face(MidPoint+Up*56.-Inward*1.1,Front*6.8,Up*4.3,Lamp);
                    }
                    if(I%6<3)Skin(19.2,7.6,27.5,7.6,Gold);
                    if(HA>CRPolarPort::Point(A*L()).Z+30.)
                    {
                        const V CrossA=WallA+Inward*1.1,CrossB=WallB+InwardEnd*1.1;
                        Rails.Beam(CrossA-Up*15.,CrossB-Up*15.,1.4,Steel);
                        if(I%3==0)Rails.Beam(CrossA-Up*16.,CrossA-Up*190.,1.1,Frost);
                    }
                    if(I==0&&Start==.164){
                        Barrier.Quad(BackA,InnerA,CapA,Foot,Steel);
                        Rails.Quad(BackA,InnerA,CapA,Foot,Steel);
                    }
                    if(I+1==Count&&Finish==Runout){
                        Barrier.Quad(BackB,End,CapB,InnerB,Steel);
                        Rails.Quad(BackB,End,CapB,InnerB,Steel);
                    }
                }
                else Barrier.Quad(End,Foot,Top+Up*95.,Tail+Up*95.,Steel);
                if(!Divider)
                {
                    // Carry the outside face below the harbour surface as
                    // well as the ramp. No visible edge below the bridge.
                    const V Low(Top.X,Top.Y,-170.),LowEnd(Tail.X,Tail.Y,-170.);
                    Rails.Quad(Low,LowEnd,Tail+Up*24.,Top+Up*24.,FColor(32,54,78));
                }
                if(Divider&&Start==IceStart&&I%6==0)
                {
                    // Pilasters are seated in the wall and extend below the
                    // ice. Recess each lamp, with its brace terminating at the
                    // hood instead of a loose diagonal strut above the lane.
                    const V Mid=Top+Inward*4.-Up*53.;
                    const V Sill=Point(A,Seam+28.,Frozen-194.);
                    Rails.Beam(Sill,Mid+Up*65.,11.5,Steel);
                    for(double Depth0:{116.,279.}){
                        const V Pin=Top+Inward*5.-Up*Depth0;
                        Rails.Beam(Pin-Up*4.,Pin+Up*4.,13.4,Iron);
                        for(double D0:{-1.,1.})Trim.Face(Pin+Inward*13.8+Front*(D0*6.),Front*1.94,Up*1.94,Frost);
                    }
                    Rails.Beam(Mid+Up*39.,Mid+Up*43.,15.,Frost);
                    const V Hood=Mid+Inward*11.-Up*19.;
                    // Sealed marine lamp, half-dome lens and a protective cage
                    // attached to the upright. The projecting hood sheds snow.
                    auto RingPoint=[&](int32 J,double R0,double H0){
                        const double Angle=J*UE_DOUBLE_PI/8.;
                        return Hood+Front*(FMath::Cos(Angle)*R0)+Inward*(FMath::Sin(Angle)*R0)+Up*H0;
                    };
                    for(int32 J=0;J<16;J++){
                        auto Profile=[&](FMesh& Mesh,double A0,double Z0,double B0,double Z1,FColor Tint){
                            Mesh.Quad(RingPoint(J,A0,Z0),RingPoint(J+1,A0,Z0),RingPoint(J+1,B0,Z1),RingPoint(J,B0,Z1),Tint);
                        };
                        Profile(Rails,.2,-20.,14.,-16.,Steel);
                        Profile(Rails,14.,-16.,14.,-12.,Iron);
                        Profile(Paint,11.,-12.,12.,10.,Lamp);
                        Profile(Rails,15.,10.,21.,13.,Iron);
                        Profile(Rails,21.,13.,20.,16.,Steel);
                        Profile(Rails,20.,16.,11.,22.,Frost);
                        Profile(Rails,11.,22.,.2,24.,Snow);
                        if(J<8){
                            const V L0=RingPoint(J,13.,-12.),L1=RingPoint(J,13.,11.);
                            if(J%2==0)Trim.Beam(L0,L1,.88,Iron);
                            Trim.Beam(RingPoint(J,13.,-.5),RingPoint(J+1,13.,-.5),.78,Iron);
                        }
                    }
                    Glow.Face(Hood+Inward*14.,Front*57.,Up*53.,FColor(254,124,57,134));
                    const V R=Point(A,Seam+106.,Frozen+7.);
                    Glow.Face(R,Front*165.,Inward*71.,FColor(240,129,50,123));
                }
                // Pressed steel rail, bevelled shoe and a wind-packed snow
                // ridge. The strips share endpoints even on the curved pier.
                auto Rib=[&](double X,double Z,double Y,double H0,FColor Tint){
                    const V A0=Top+Inward*X+Up*Z,A1=Tail+InwardEnd*X+Up*Z;
                    const V B0=Top+Inward*Y+Up*H0,B1=Tail+InwardEnd*Y+Up*H0;
                    if(Divider)Rails.Quad(A1,A0,B0,B1,Tint);
                    else Rails.Quad(A0,A1,B1,B0,Tint);
                };
                Rib(0.,24.,0.,35.,Steel);
                Rib(14.,0.,14.,14.,Steel);
                Rib(14.,14.,3.,24.,Frost);
                Rib(3.,24.,0.,24.,Steel);
                Rib(0.,35.,9.,43.,Iron);
                Rib(9.,43.,9.,57.,Steel);
                Rib(9.,57.,3.,65.,Frost);
                Rib(3.,65.,12.,72.,Iron);
                Rib(12.,72.,12.,86.,I%6<3?Gold:Steel);
                Rib(12.,86.,9.,94.,Frost);
                if(Divider)Rib(9.,94.,-12.,94.,Snow);
                else
                {
                    Rib(9.,94.,-10.,95.,Snow);
                    Rib(-10.,95.,-13.,91.,Frost);
                    Rib(-13.,91.,-13.,33.,Steel);
                    Rib(-13.,33.,0.,24.,Iron);
                }
                if(I%(Apron?14:5)==1)
                {
                    const V Post=Top+Inward*7.;
                    Rails.Beam(Post,Post+Up*91.,7.6,Steel);
                    Trim.Beam(Post+Up*5.,Post+Up*12.,9.2,Iron);
                    Trim.Beam(Post+Up*88.,Post+Up*95.,8.4,Frost);
                    const V Marker=Top+Up*62.+Inward*15.1;
                    Rails.Face(Marker,Front*17.,Up*9.1,Iron);
                    Paint.Face(Marker+Inward*.62,Front*13.,Up*5.2,Lamp);
                    Glow.Face(Marker+Inward*1.2,Front*80.,Up*70.,FColor(255,123,18,145));
                }
                // Crash cushions close both ends of the separating rail and
                // the step in the rolled profile at the ice bypass joins.
                if((I==0&&(Divider?Start==.164:Start==In))||
                   (I+1==Count&&(Divider?Finish==Runout:Finish==Out)))
                {
                    const V Along=I==0?-Front:Front;
                    const V SideAxis=I==0?Inward:InwardEnd;
                    const V Cushion=(I==0?Top:Tail)+SideAxis*(Divider?-11.:0.);
                    const double Radius=Divider?25.:23.;
                    auto RoundEnd=[&](double A0,double A1,double B0,double B1,FColor Tint){
                        for(int J=0;J<6;++J){
                            const V X0=SideAxis*FMath::Cos(UE_DOUBLE_PI*J/6.)+Along*FMath::Sin(UE_DOUBLE_PI*J/6.);
                            const V X1=SideAxis*FMath::Cos(UE_DOUBLE_PI*(J+1)/6.)+Along*FMath::Sin(UE_DOUBLE_PI*(J+1)/6.);
                            Rails.Quad(Cushion+X0*B0+Up*A0,Cushion+X1*B0+Up*A0,
                                       Cushion+X1*B1+Up*A1,Cushion+X0*B1+Up*A1,Tint);
                        }
                    };
                    RoundEnd(0.,9.,Radius+2.,Radius,Steel);
                    RoundEnd(9.,40.,Radius,Radius,Gold);
                    RoundEnd(40.,61.,Radius,Radius,Iron);
                    RoundEnd(61.,89.,Radius,Radius,Gold);
                    RoundEnd(89.,95.,Radius,Radius-5.,Frost);
                    RoundEnd(95.,96.,Radius-5.,.04,Snow);
                }
                if(Ramp)
                {
                    const V X=D+Inward*48.+Up*3.,Y=E+InwardEnd*48.+Up*3.;
                    auto Band=[&](FMesh& Mesh,V A0,V A1,V B1,V B0,FColor Colour){
                        if(Divider)Mesh.Quad(A0,A1,B1,B0,Colour);
                        else Mesh.Quad(A1,A0,B0,B1,Colour);
                    };
                    Band(Rails,X,Y,Y+InwardEnd*91.,X+Inward*91.,Iron);
                    Band(Paint,X+Up*.75,Y+Up*.75,Y+Up*.75+InwardEnd*17.,X+Up*.75+Inward*17.,Gold);
                    if(I%2==0)
                    {
                        const V Stripe=Inward*22.;
                        const V Flash=X+Up*.83+Inward*29.,EndFlash=FMath::Lerp(X,Y,.71)+Up*.83+Inward*61.;
                        Band(Paint,Flash,EndFlash,EndFlash+Stripe,Flash+Stripe,Cream);
                        Glow.Face(X+Up*1.1+Inward*34.,Front*177.,Inward*61.,FColor(248,156,32,162));
                    }
                }
            }
        }
        if(Start==.164||Start==IceEnd)
        {
            // The deck and its round shoulder rails use the same station
            // function as the driveable surface. The launch tangent and all
            // collision vertices are deliberately independent of the trim.
            const double Width=Edge-Seam, Mid=(Seam+Edge)*.5;
            const double Length=(Finish-Start)*L();
            auto OnDeck=[&](double X,double Y,double Z){
                const double U=Start+X/L();
                return Point(U,Mid+Y,Level(U)+Z);
            };
            const FColor Primer(149,27,19),Nickel(174,184,184),Brass(240,128,20);
            const int32 Bays=Start==IceEnd?12:9;
            const double Bay=Length/Bays;
            for(double Side:{-1.,1.})
            {
                // Dark steel gutters between the automatic launch lights
                // and the paired ribs. Red safety sleeves wrap a steel tube.
                for(int32 I=0;I<Bays*4;++I)
                {
                    const double X=I*Bay*.25,Y=X+Bay*.25;
                    auto Strip=[&](double Near,double Far,double Z,FColor C){
                        const double A=Side*(Width*.5-Near),B=Side*(Width*.5-Far);
                        Rails.Quad(OnDeck(X,A,Z),OnDeck(Y,A,Z),OnDeck(Y,B,Z),OnDeck(X,B,Z),C);
                    };
                    Strip(143.,235.,3.1,Steel);
                    Strip(231.,239.,3.9,Snow);
                    Strip(145.,153.,3.9,Nickel);
                    for(int32 J=0;J<10;++J)
                    {
                        const double Theta=J*.2*UE_DOUBLE_PI;
                        auto Ring=[&](double Station,double Angle){
                            return OnDeck(Station,Side*(Width*.5-29.+23.*FMath::Cos(Angle)),107.+23.*FMath::Sin(Angle));
                        };
                        const double Next=Theta+UE_DOUBLE_PI*.2;
                        if(I%4==0||I+1==Bays*4)
                        {
                            const double StartX=I+1==Bays*4?Y-7.:X;
                            auto Sleeve=[&](double T,double Angle){
                                return OnDeck(T,Side*(Width*.5-29.+25.*FMath::Cos(Angle)),107.+25.*FMath::Sin(Angle));
                            };
                            Trim.Quad(Sleeve(StartX,Theta),Sleeve(StartX+7.,Theta),Sleeve(StartX+7.,Next),Sleeve(StartX,Next),J>=6?Steel:Nickel);
                            if(I==0||I+1==Bays*4)
                            {
                                const double Stop=I?Y:X;
                                const V Centre=OnDeck(Stop,Side*(Width*.5-29.),107.);
                                const V A=Sleeve(Stop,Theta),B=Sleeve(Stop,Next);
                                Rails.Quad(A,B,FMath::Lerp(Centre,B,.59),FMath::Lerp(Centre,A,.59),Nickel);
                                Rails.Quad(FMath::Lerp(Centre,A,.59),FMath::Lerp(Centre,B,.59),FMath::Lerp(Centre,B,.01),FMath::Lerp(Centre,A,.01),Iron);
                            }
                        }
                        const bool Red=((I%(Bays*2))>=Bays-2&&(I%(Bays*2))<=Bays+1) || I<2 || I>=Bays*4-2;
                        FColor Coating=Red?Primer:Nickel;
                        if(J>5)Coating=Red?FColor(109,27,26):Steel;
                        else if(J==2)Coating=Red?FColor(239,82,45):Snow;
                        Rails.Quad(Ring(X,Theta),Ring(Y,Theta),Ring(Y,Next),Ring(X,Next),Coating);
                    }
                    if(I%2==0)
                    {
                        const double Offset=Side*(Width*.5-29.);
                        Rails.Beam(OnDeck(X,Offset,27.),OnDeck(X,Offset,103.),17.,Iron);
                        Rails.Beam(OnDeck(X,Offset,83.),OnDeck(X,Offset,114.),20.,Steel);
                    }
                    for(int32 J=0;J<3;++J)
                    {
                        const double Base=X+(Y-X)*(.09+J/3.);
                        const double A=Side*(Width*.5-164.),B=Side*(Width*.5-218.);
                        Trim.Quad(OnDeck(Base,A,4.1),OnDeck(Base+12.,B,4.1),OnDeck(Base+20.,B,4.1),OnDeck(Base+8.,A,4.1),Iron);
                    }
                }
                // A pair of rounded signal housings on each side of the ramp.
                for(double Fraction:{.06,.53,.965})
                {
                    const double X=Length*Fraction;
                    const V P=OnDeck(X,Side*(Width*.5-24.),0.);
                    const V Along=(OnDeck(X+10.,0.,0.)-OnDeck(X-10.,0.,0.)).GetSafeNormal2D();
                    const V Across=Up^Along;
                    const V Base=P+Up*88.;
                    Rails.Beam(Base,Base+Up*179.,19.,Steel);
                    Rails.Beam(Base+Up*7.,Base+Up*43.,24.,Primer);
                    Rails.Beam(Base+Up*43.,Base+Up*58.,21.,Nickel);
                    for(int32 G=0;G<3;++G)
                    {
                        const V Centre=Base+Up*(87.+G*39.)-Along*22.;
                        auto Circle=[&](double R,int32 J,double D){
                            const double Q=UE_DOUBLE_PI*J/6.;
                            return Centre+Across*(R*FMath::Cos(Q))+Up*(R*FMath::Sin(Q))-Along*D;
                        };
                        for(int32 J=0;J<12;++J)
                        {
                            Rails.Quad(Circle(18.,J,-12.),Circle(18.,J+1,-12.),Circle(18.,J+1,3.),Circle(18.,J,3.),Iron);
                            Rails.Quad(Circle(18.,J,3.),Circle(18.,J+1,3.),Circle(14.,J+1,5.),Circle(14.,J,5.),Nickel);
                            Paint.Quad(Circle(14.,J,5.),Circle(14.,J+1,5.),Circle(.1,J+1,9.),Circle(.1,J,9.),G==2?Cream:Brass);
                        }
                        Glow.Face(Centre-Along*10.,Across*51.,Up*51.,FColor(255,131,33,124));
                    }
                }
            }
            // Wide screen-printed arrows follow the compound curvature.
            constexpr int32 Arrows=3;
            for(int32 I=0;I<Arrows;++I)
            {
                const double Root=(I+.22)*Length/Arrows;
                const double ArrowWidth=FMath::Min(Length/Arrows*.338,447.);
                for(double Side:{-1.,1.})
                {
                    for(int32 J=0;J<9;++J)
                    {
                        auto Tip=[&](double S,double U,double Z){
                            return OnDeck(Root+ArrowWidth*(1.-S+U),S*Side*541.,Z);
                        };
                        const double A=J/9.,B=(J+1)/9.;
                        Rails.Quad(Tip(A,-.08,5.),Tip(B,-.08,5.),Tip(B,.77,5.),Tip(A,.77,5.),Iron);
                        Rails.Quad(Tip(A,.0,7.),Tip(B,.0,7.),Tip(B,.694,7.),Tip(A,.694,7.),Brass);
                        Paint.Quad(Tip(A,.56,8.2),Tip(B,.56,8.2),Tip(B,.69,8.2),Tip(A,.69,8.2),FColor(255,104,4));
                    }
                }
            }
        }
    }


    // The tiles share a field of submerged air and pressure veins. The
    // clear coat also samples world space across all breakable seams.
    UMaterialInterface* Sheet(AActor& Owner,UMaterialInterface* Material)
    {
        if(!Material||IsRunningCommandlet()||Owner.GetNetMode()==NM_DedicatedServer)return Material;
        constexpr int32 M=640;
        TArray<FColor> Data;
        Data.Reserve(M*M);
        FRandomStream Random(79931);
        for(int32 J=0;J<M;++J)for(int32 I=0;I<M;++I)
        {
            const float X=I/float(M),Y=J/float(M);
            const float GX=FMath::Cos(6.2831853f*X),GY=FMath::Sin(6.2831853f*X);
            const float HX=FMath::Cos(6.2831853f*Y),HY=FMath::Sin(6.2831853f*Y);
            auto Noise=[&](float K)
            {
                return FMath::PerlinNoise3D(FVector((GX+.45f*HY)*K,(GY+.67f*HX)*K,(HX-.52f*HY)*K));
            };
            const float Large=Noise(1.11f),Detail=Noise(4.67f),Fibre=Noise(17.92f);
            const float Lines=FMath::Abs(Large+.16f*Detail+.046f*Fibre);
            const float Veins=1.f-FMath::SmoothStep(.001f,.014f,Lines);
            const float Bubble=Random.GetFraction()>.993f?.22f:0.f;
            const float FrostPatch=FMath::SmoothStep(.08f,.48f,Large+.4f*Detail);
            const float Intensity=FMath::Clamp(.16f+.15f*Large+.13f*Detail+.10f*Fibre+.17f*Veins+Bubble+.045f*Random.GetFraction()+.36f*FrostPatch,0.f,1.f);
            Data.Emplace(uint8(35.f+184.f*Intensity),uint8(99.f+139.f*Intensity),uint8(129.f+120.f*Intensity),uint8(125.f+124.f*Intensity));
        }
        const TConstArrayView64<uint8> Bytes(reinterpret_cast<const uint8*>(Data.GetData()),int64(Data.Num())*sizeof(FColor));
        auto* Texture=UTexture2D::CreateTransient(M,M,PF_B8G8R8A8,NAME_None,Bytes);
        if(!Texture)return Material;
        auto* MID=UMaterialInstanceDynamic::Create(Material,&Owner);
        MID->SetTextureParameterValue(TEXT("BaseMap"),Texture);
        return MID;
    }

    void TileMesh(AActor& Owner,FTile& Tile,int32 Row,int32 Col,UMaterialInterface* Glass,UMaterialInterface* Decal,UMaterialInterface* Solid)
    {
        FMesh Details,Cracks,Spray,Support;
        FRandomStream S(Row*13223+Col*839+22);
        const double Start=Station(Row),Finish=Station(Row+1);
        const double Left=Lane(Col),Right=Lane(Col+1);
        auto P=[&](double A,double B,double H=0.)
        {
            return Point(FMath::Lerp(Start,Finish,A),FMath::Lerp(Left,Right,B),Frozen+H);
        };
        Tile.Centre=P(.5,.5);
        // Only the top carries collision. Interior vertical plates would
        // overlap through the transparent skin. The walls appear at breakage.
        for(int32 I=0;I<=24;++I)
        {
            const double A=I/24.;
            for(int32 J=0;J<=8;++J)
            {
                const double U=J/8.;
                // Lap each end plate a centimetre under the fixed ramp. The
                // two meshes cook independently at different resolutions.
                // A shared mathematical edge alone leaves a ray-sized slit
                // on the seam. The lap disappears with its breakable tile.
                V D=P(A,U);
                if(Row==0&&I==0)D=Point(Start-1./L(),FMath::Lerp(Left,Right,U),Frozen-.18);
                if(Row==Rows-1&&I==24)D=Point(Finish+1./L(),FMath::Lerp(Left,Right,U),Frozen-.18);
                const uint32 K=Support.Add(D,Up,FColor::White,(D.X-20000.)*.00112,D.Y*.00112);
                // Continuous metre coordinates match the row of parapet lights.
                Support.ProcVertexBuffer[K].UV1=FVector2D((Start-IceStart+A*(Finish-Start))*L()*.01,
                    (FMath::Lerp(Left,Right,U)-Seam)*.01);
                if(I&&J)Support.ProcIndexBuffer.Append({K-10,K,K-1,K-10,K-9,K});
            }
            if(I==0)continue;
            const double B=(I-1)/24.;
            for(double Side:{0.,1.})
            {
                if((Col<Columns-1&&Side==1.)||(Col>0&&Side==0.))continue;
                const V D=P(A,Side),E=P(B,Side);
                const double Width=S.FRandRange(.006f,.022f)*(Side==0.?1.:-1.);
                Details.Quad(D+Up*2.,E+Up*2.,P(B,Side+Width,2.),P(A,Side+Width*.32,2.),FColor(19,111,173));
                Details.Quad(D,E,E-Up*S.FRandRange(6.f,27.f),D-Up*S.FRandRange(7.f,15.f),Aqua);
            }
        }
        // A broken fringe of wind-packed snow meets the steel parapet.
        // Each scarp belongs to its own tile and disappears with the ice.
        if(Col==0||Col==Columns-1)
        {
            V PrevBack=V::ZeroVector,PrevLip=V::ZeroVector,PrevFoot=V::ZeroVector;
            const double Width=Right-Left;
            for(int32 J=0;J<=52;++J)
            {
                const double A=J/52.,X=(Row+A)*11.5;
                const double Drift=FMath::PerlinNoise1D(X*.51+Col*21.);
                const double Ripple=FMath::PerlinNoise1D(X*1.63+Col*75.);
                const double Bank=FMath::SmoothStep(-.18,.54,Drift+.34*Ripple);
                auto At=[&](double Offset,double Z){
                    return P(A,Col?1.-Offset/Width:Offset/Width,Z);
                };
                const double Foot=26.+Bank*(48.+22.*Ripple)+(Col?0.:22.);
                const double H=1.6+Bank*(6.+2.7*Ripple);
                const V Back=At(1.,H*.79),Ridge=At(.42*Foot,H),Toe=At(Foot,.39);
                if(J)
                {
                    Details.Quad(PrevBack,Back,Ridge,PrevLip,FColor(58,99,138));
                    Details.Quad(PrevLip,Ridge,Toe,PrevFoot,FColor(75,132,161));
                }
                PrevBack=Back;PrevLip=Ridge;PrevFoot=Toe;
            }
        }
        // Trapped air at different depths and wind-polished streaks.
        for(int I=0;I<43;++I){
            const double A=S.FRandRange(.05f,.95f),B=S.FRandRange(.05f,.95f);
            const V F=(P(A+.01,B)-P(A,B)).GetSafeNormal(),Across=Up^F;
            const V C=P(A,B,-S.FRandRange(2.f,17.f));
            for(int J=0;J<6;++J){
                const double Size=S.FRandRange(.6f,3.8f);
                Details.Face(C+F*S.FRandRange(-19.f,19.f)+Across*S.FRandRange(-9.f,9.f),F*Size,Across*(Size*.73),FColor(114,173,187));
            }
        }
        // Hairline stress cracks are jagged, with a second branch embedded
        // below the polished top. The shared boundary does not show a grid.
        for(int32 I=0;I<8;++I)
        {
            const double X=S.FRandRange(.15f,.82f),Y=S.FRandRange(.15f,.82f);
            const double Angle=S.FRandRange(0.f,6.283f);
            V Prev=P(X,Y,1.3);
            for(int32 J=1;J<=8;++J)
            {
                const double T=J*.04;
                const double A=FMath::Clamp(X+T*FMath::Cos(Angle)+S.FRandRange(-.015f,.015f),.005,.995);
                const double B=FMath::Clamp(Y+T*FMath::Sin(Angle)+S.FRandRange(-.015f,.015f),.005,.995);
                const V Next=P(A,B,1.45);
                const V W=(Up^(Next-Prev)).GetSafeNormal()*S.FRandRange(.34f,1.9f);
                Details.Quad(Prev-W,Next-W*.7,Next+W*.7,Prev+W,FColor(24,78,101));
                Details.Quad(Prev+W,Next+W*.7,Next+W*.39,Prev+W*.43,FColor(129,201,213));
                Prev=Next;
            }
        }
        // Branching fissures stay within each tile. A new pattern appears
        // after the first heavy load, then flashes before the tile drops.
        const double OriginA=S.FRandRange(.34f,.65f),OriginB=S.FRandRange(.36f,.61f);
        for(int32 I=0;I<13;++I)
        {
            const double Angle=(I+S.FRandRange(-.35f,.35f))*6.283185307/13.;
            const double Lerp=S.FRandRange(.32,.54);
            V Prev=P(OriginA,OriginB,2.7);
            for(int32 J=1;J<=5;++J)
            {
                const double T=J*.2*Lerp;
                const double U=FMath::Clamp(OriginA+T*.75*FMath::Cos(Angle)+S.FRandRange(-.03f,.03f),.02,.98);
                const double W=FMath::Clamp(OriginB+T*FMath::Sin(Angle)+S.FRandRange(-.03f,.03f),.02,.98);
                const V Next=P(U,W,2.71);
                const V D=(Up^(Next-Prev)).GetSafeNormal()*(4.1-.48*J);
                const V Below=Up*1.14;
                Cracks.Quad(Prev-D*1.75-Below,Next-D*1.21-Below,Next+D*1.29-Below,Prev+D*1.87-Below,FColor(4,43,78));
                Cracks.Quad(Prev-D,Next-D*.66,Next+D*.66,Prev+D,Aqua);
                Cracks.Quad(Prev-D*.42+Up*.44,Next-D*.24+Up*.44,Next+D*.24+Up*.44,Prev+D*.42+Up*.44,Snow);
                if(J==4)
                {
                    const V Spur=P(FMath::Clamp(U-.085,.01,.99),FMath::Clamp(W+.08,.01,.99),2.74);
                    Cracks.Quad(Prev,Spur,Spur+D*.39,Prev+D*.42,Frost);
                }
                Prev=Next;
            }
        }
        for(int32 I=0;I<42;++I)
        {
            const double A=S.FRandRange(.03f,.96f),B=S.FRandRange(.04f,.93f);
            Details.Face(P(A,B,1.8),V(S.FRandRange(3.f,15.f),0.,0.),V(0.,S.FRandRange(.5f,2.75f),0.),I%4?FColor(36,102,158):Frost);
        }
        for(int32 I=0;I<72;++I)
        {
            const V C=S.VRand()*S.FRandRange(32.f,340.f);
            const V R=S.VRand()*S.FRandRange(6.f,62.f);
            if(I%4==0)
            {
                const V Across=(Up^R).GetSafeNormal()*S.FRandRange(12.f,34.f);
                const V P0=C-R,P1=C+Across,P2=C+R,P3=C-Across*.42;
                const V Thickness=Up*S.FRandRange(6.f,17.f);
                Spray.Quad(P0,P1,P2,P3,Snow);
                Spray.Quad(P0,P3,P3-Thickness,P0-Thickness,Frost);
                Spray.Quad(P3,P2,P2-Thickness,P3-Thickness,Aqua);
                Spray.Quad(P2,P1,P1-Thickness,P2-Thickness,Frost);
                Spray.Quad(P1,P0,P0-Thickness,P1-Thickness,FColor(13,93,135));
                Spray.Quad(P3-Thickness,P2-Thickness,P1-Thickness,P0-Thickness,Aqua);
                continue;
            }
            Spray.Face(C,R,Up*S.FRandRange(6.f,34.f),I%3?Snow:Aqua);
            Spray.Face(C,Up^R,Up*S.FRandRange(7.f,44.f),I%3?Frost:Aqua);
        }
        Tile.Deck=Support.Spawn(Owner,Glass,true);
        if(auto* M=Tile.Deck.Get()){M->SetTranslucentSortPriority(1);M->ComponentTags.Add(TEXT("CR_FrozenDeck"));}
        Tile.Details=Details.Spawn(Owner,Decal);
        Tile.Cracks=Cracks.Spawn(Owner,Decal);
        Tile.Shards=Spray.Spawn(Owner,Solid,false,Tile.Centre);
        if(auto* M=Tile.Cracks.Get())M->SetVisibility(false);
        if(auto* M=Tile.Shards.Get())M->SetVisibility(false);
    }
}

void Build(AActor& Owner,FState& State)
{
    if(State.bBuilt||!Owner.GetRootComponent())return;
    Owner.Tags.AddUnique(TEXT("CR_CircuitDeck"));
    auto* Solid=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CourseSurface.M_CourseSurface"));
    auto* Glass=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CircuitIce.M_CircuitIce"));
    if(!Glass)Glass=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_Fade.M_Fade"));
    auto* Light=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_Decal.M_Decal"));
    auto* GlowMat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_Glow.M_Glow"));
    if(GlowMat)
    {
        auto* MID=UMaterialInstanceDynamic::Create(GlowMat,&Owner);
        if(auto* Image=LoadObject<UTexture2D>(nullptr,TEXT("/Game/Foundry/Scenery/T_Plate_32.T_Plate_32")))
            MID->SetTextureParameterValue(TEXT("BaseMap"),Image);
        GlowMat=MID;
    }
    FMesh Road,Asphalt,Rail,Barrier,Paint,Glow,Fixings;
    BuildRamp(Road,Asphalt,Rail,Barrier,Paint,Glow,Fixings,In,.164);
    BuildRamp(Road,Asphalt,Rail,Barrier,Paint,Glow,Fixings,.164,Lip);
    BuildRamp(Road,Asphalt,Rail,Barrier,Paint,Glow,Fixings,Lip,IceStart,true);
    BuildRamp(Road,Asphalt,Rail,Barrier,Paint,Glow,Fixings,IceStart,IceEnd);
    BuildRamp(Road,Asphalt,Rail,Barrier,Paint,Glow,Fixings,IceEnd,ExitLip);
    BuildRamp(Road,Asphalt,Rail,Barrier,Paint,Glow,Fixings,ExitLip,Runout);
    BuildRamp(Road,Asphalt,Rail,Barrier,Paint,Glow,Fixings,Runout,Out);
    auto* Wet=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_RiftAsphalt.M_RiftAsphalt"));
    auto* DeckMetal=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CourseSteel.M_CourseSteel"));
    UMaterialInterface* Grate=DeckMetal?DeckMetal:Solid;
    if(Solid)if(auto* Image=LoadObject<UTexture2D>(nullptr,TEXT("/Game/Foundry/Scenery/T_Plate_21.T_Plate_21")))
    {
        auto* MID=UMaterialInstanceDynamic::Create(Grate,&Owner);
        MID->SetTextureParameterValue(TEXT("BaseMap"),Image);Grate=MID;
    }
    Road.Spawn(Owner,Grate,true);
    Asphalt.Spawn(Owner,Wet?Wet:Solid,true);
    auto* Trim=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CourseSteel.M_CourseSteel"));
    Rail.Spawn(Owner,Trim?Trim:Solid);
    if(auto* Detail=Fixings.Spawn(Owner,Trim?Trim:Solid))Detail->SetCullDistance(15200.f);
    Paint.Spawn(Owner,Light);
    Glow.Spawn(Owner,GlowMat);
    if(auto* Walls=Barrier.Spawn(Owner,Solid,true))Walls->SetVisibility(false);
    Glass=Sheet(Owner,Glass);
    State.Tiles.SetNum(Rows*Columns);
    for(int32 Row=0;Row<Rows;++Row)
        for(int32 Column=0;Column<Columns;++Column)
            TileMesh(Owner,State.Tiles[Row*Columns+Column],Row,Column,Glass,Light,Solid);
    State.bBuilt=true;
}

void Impact(FState& State,ACRVehicle& Car,UPrimitiveComponent* Deck,float Time,double Closing)
{
    // One contact manifold can report several hits in one physics step.
    if(!Deck||Closing<185.)return;
    for(int I=0;I<State.Tiles.Num();++I)if(State.Tiles[I].Deck.Get()==Deck){
        auto& C=State.Contacts.FindOrAdd(TWeakObjectPtr<ACRVehicle>(&Car));
        auto& Tile=State.Tiles[I];
        if(Tile.OpenAt>=0.f||Tile.BreakAt>=0.f)return;
        const double Severity=Closing*FMath::Sqrt(FMath::Clamp(Car.Collision->GetMass()/1500.,.65,1.55));
        // A grazing first point must not mask a harder roof strike from
        // the same manifold. Only upgrade to a through-fracture once.
        if(Time-C.LastBodyHit<.38f&&Severity<720.)return;
        C.LastBodyHit=C.LastSeen=Time;C.Cell=I;
        if(Severity>=720.)Tile.Wear=FMath::Max(1,Tile.Wear);
        Wear(Tile,Time,Severity>=440.);
        if(Tile.BreakAt>=0.f&&Severity>=720.)Tile.BreakAt=Time+.18f;
        return;
    }
}

void Tick(FState& State,TConstArrayView<ACRVehicle*> Cars,float Time,float Dt)
{
    if(!State.bBuilt||Dt<=0.f)return;
    bool Occupied[Rows*Columns]={};
    for(ACRVehicle* Car:Cars)
    {
        if(!IsValid(Car)||!Car->Collision||Car->IsHidden()||Car->Health<=0.f)continue;
        const V Position=Car->GetActorLocation();
        const TWeakObjectPtr<ACRVehicle> Key(Car);
        if(FVector::DistSquared2D(Position,Point(.22,2040.,Frozen))>FMath::Square(12500.))
        {
            State.Contacts.Remove(Key);continue;
        }
        double Side=0.;
        const double T=CRPolarPort::Project(Position,Side)/L();
        if(T<In||T>Out||Side<Seam-50.||Side>Edge+80.)
        {
            State.Contacts.Remove(Key);continue;
        }
        FContact& Contact=State.Contacts.FindOrAdd(Key);
        const V Speed=Car->Collision->GetPhysicsLinearVelocity();
        const int32 Slot=Cell(T,Side);
        if(Slot!=INDEX_NONE)
        {
            for(int32 I=0;I<Rows*Columns;++I)
                if(FVector::DistSquared2D(Position,State.Tiles[I].Centre)<FMath::Square(1010.))Occupied[I]=true;
            // Chaos can report an initial overlap on a fast roof landing,
            // which is ignored by the normal body hit callback. Recover
            // only a stopped descent at the ice plane, never a flyover.
            if(Car->GetActorUpVector().Z<.64&&Time-Contact.LastSeen<.17f&&
               Time-Contact.LastBodyHit>.38f&&Contact.LastSpeed< -440.f&&
               Speed.Z>Contact.LastSpeed*.32f&&Position.Z>Frozen&&
               Car->Collision->BodyInstance.GetBodyBounds().Min.Z<=Frozen+12.)
                Impact(State,*Car,State.Tiles[Slot].Deck.Get(),Time,-Contact.LastSpeed);
            const bool Supported=Car->GroundedWheels>=2&&Position.Z>Frozen+12.&&Position.Z<Frozen+166.;
            if(Supported&&Slot!=Contact.Cell)
            {
                const bool Heavy=Time-Contact.LastSeen<.17f&&Contact.LastSpeed< -730.f;
                Wear(State.Tiles[Slot],Time,Heavy);
                Contact.Cell=Slot;
            }
        }
        else Contact.Cell=INDEX_NONE;
        Contact.LastSpeed=float(Speed.Z);Contact.LastSeen=Time;
    }
    for(auto It=State.Contacts.CreateIterator();It;++It)
        if(!It.Key().IsValid()||Time-It.Value().LastSeen>.75f)It.RemoveCurrent();
    for(int32 I=0;I<Rows*Columns;++I)Update(State.Tiles[I],Time,Occupied[I]);
}
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPortIceTest,"CrashEscape.Foundry.PolarIce",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPortIceTest::RunTest(const FString& Parameters)
{
    using namespace CRPolarIce;
    TestTrue(TEXT("Ramp reaches lip at 8.15 m"),FMath::Abs(Level(Lip)-815.)<.01);
    TestTrue(TEXT("Catch rejoins ice at 1.2 m"),FMath::Abs(Level(IceStart)-Frozen)<.01);
    TestTrue(TEXT("Exit lip above road"),Level(ExitLip)>CRPolarPort::Point(ExitLip*L()).Z);
    TestTrue(TEXT("Fork merges to the right curb"),Depth(Out)==Seam);
    TestTrue(TEXT("Main road excluded from breakable cells"),Cell(.22,1000.)==INDEX_NONE);
    for(int32 R=0;R<Rows;++R)for(int32 C=0;C<Columns;++C)
        TestEqual(TEXT("Cell maps onto its own sheet"),Cell((Station(R)+Station(R+1))*.5,(Lane(C)+Lane(C+1))*.5),R*Columns+C);
    FTile Tile;
    TestTrue(TEXT("Hard landing accepted"),Wear(Tile,1.f,true));
    TestTrue(TEXT("First landing leaves a route"),Tile.Wear==2&&Tile.BreakAt<0.f);
    Wear(Tile,2.f,false);Update(Tile,2.1f,false);
    TestTrue(TEXT("Break is delayed"),Tile.OpenAt<0.f&&Tile.BreakAt>2.f);
    Update(Tile,2.6f,false);
    TestTrue(TEXT("Hole cannot take more wear"),Tile.OpenAt>0.f&&!Wear(Tile,3.f,true));
    Update(Tile,20.f,true);
    TestTrue(TEXT("No freezing under a car"),Tile.OpenAt>0.f);
    Update(Tile,20.1f,false);
    TestTrue(TEXT("Next lap can use a fresh tile"),Tile.OpenAt<0.f&&Tile.Wear==0);
    // Real wheel probes must pass through an open hole. Adjacent ice
    // remains solid, and a delayed restore returns the original plane.
    UWorld* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());W->BeginPlay();
    auto* Course=W->SpawnActor<AActor>();
    auto* Root=NewObject<USceneComponent>(Course);
    Course->SetRootComponent(Root);Root->RegisterComponent();
    FState State;
    Build(*Course,State);
    auto Probe=[&](V P)
    {
        FHitResult Hit;
        const bool Found=W->LineTraceSingleByObjectType(Hit,P+Up*250.,P-Up*250.,
            FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams::DefaultQueryParam);
        return Found?Hit.ImpactPoint.Z:-999.;
    };
    if(TestEqual(TEXT("Three ice lanes, seven cells per lane"),State.Tiles.Num(),Rows*Columns))
    {
        auto* Car=W->SpawnActor<ACRVehicle>(V(0,0,500),FRotator(0,0,180));
        auto& Face=State.Tiles[0];
        Impact(State,*Car,Face.Deck.Get(),1.f,320.);
        Impact(State,*Car,Face.Deck.Get(),1.01f,320.);
        TestTrue(TEXT("One scrape creates only one crack"),Face.Wear==1&&Face.BreakAt<0.f);
        Impact(State,*Car,Face.Deck.Get(),1.03f,1150.);
        TestTrue(TEXT("Stronger roof contact after a scrape still breaks the tile"),Face.BreakAt>1.03f);
        Impact(State,*Car,State.Tiles[2].Deck.Get(),2.f,1080.);
        TestTrue(TEXT("A roof-first landing breaks fresh ice"),State.Tiles[2].BreakAt>2.f);
        for(double T:{.191,.206,.229,.253}){
            for(const double H:{78.,119.}){
                const V Start=Point(T,Edge-180.,Frozen+H),End=Point(T,Edge+80.,Frozen+H);
                FHitResult Test;
                const bool HitRail=W->LineTraceSingleByObjectType(Test,Start,End,
                    FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams::DefaultQueryParam);
                TestEqual(TEXT("Outer ice rail blocks at its visible height only"),HitRail,H<95.);
            }
            const auto Wall=Point(T,Seam,Frozen+95.);
            const V Side=(Point(T,Seam+100.,Frozen+95.)-Wall);
            FHitResult Hit;
            TestTrue(TEXT("Left divider stops a car on the low side"),W->LineTraceSingleByObjectType(Hit,Wall+Side,Wall-Side,FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams::DefaultQueryParam));
            TestTrue(TEXT("No hole along divider"),FMath::Abs(Probe(Wall+Side*.26)-Frozen)<1.);
        }
        // Swept volume of a car headed diagonally into the left divider
        // while dropping from the ramp. The wall must be the first contact.
        for(double T:{.194,.205,.216}){
            const V Start=Point(T-.003,Seam+390.,Frozen+358.);
            const V End=Point(T+.003,Seam-140.,Frozen+86.);
            const FQuat Angle=(End-Start).Rotation().Quaternion();
            FHitResult Hit;
            const bool Blocked=W->SweepSingleByObjectType(Hit,Start,End,Angle,
                FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionShape::MakeBox(V(185.,84.,48.)),
                FCollisionQueryParams::DefaultQueryParam);
            const V Inward=(Point(T,Seam+100.,Frozen)-Point(T,Seam,Frozen)).GetSafeNormal();
            TestTrue(TEXT("Oblique landing hits ice-facing wall before passing below the road"),
                     Blocked&&!Hit.bStartPenetrating&&Hit.ImpactNormal.Dot(Inward)>.9);
        }
        Update(Face,3.f,false);
        TestTrue(TEXT("No invisible apron beside wall after fracture"),Probe(Point(.195,Seam+65.,Frozen))<0.);
        TestTrue(TEXT("Middle lane survives left tile breaking"),FMath::Abs(Probe(State.Tiles[1].Centre)-Frozen)<1.);
        FTile& Centre=State.Tiles[4];
        TestTrue(TEXT("Tyre on frozen water"),FMath::Abs(Probe(Centre.Centre)-Frozen)<1.);
        Wear(Centre,1.f,true);Wear(Centre,2.f,true);
        Update(Centre,2.1f,false);
        TestTrue(TEXT("Cracking sheet still supports wheels"),FMath::Abs(Probe(Centre.Centre)-Frozen)<1.);
        Update(Centre,3.f,false);
        TestTrue(TEXT("Open water has no invisible floor"),Probe(Centre.Centre)<0.);
        TestTrue(TEXT("Next lane stays drivable"),FMath::Abs(Probe(State.Tiles[5].Centre)-Frozen)<1.);
        Update(Centre,14.f,false);
        TestTrue(TEXT("Restored ice supports wheels again"),FMath::Abs(Probe(Centre.Centre)-Frozen)<1.);
        // The earlier roof-impact probes left two front-row panels broken
        // or in the process of breaking. Run the seam checks on intact ice.
        Update(State.Tiles[2],3.f,false);
        Update(Face,14.f,false);
        Update(State.Tiles[2],14.f,false);
        for(double Side:{1550.,2000.,2450.,2900.,3280.}){
            for(double Crest:{Lip,IceStart,IceEnd})
            {
                const double Delta=24./L();
                const double Top=Probe(Point(Crest,Side,Level(Crest)));
                const double Front=Probe(Point(Crest-Delta,Side,Level(Crest-Delta)));
                const double Back=Probe(Point(Crest+Delta,Side,Level(Crest+Delta)));
                AddInfo(FString::Printf(TEXT("ICE_SEAM crest=%.3f line=%.0f before=%.3f top=%.3f after=%.3f delta=%.3f"),Crest,Side,Front,Top,Back,Front+Back-2.*Top));
                TestTrue(*FString::Printf(TEXT("Cooked take-off and ice apron meet without a sharp edge at %.3f, lane %.0f"),Crest,Side),
                    FMath::Abs(Top-Level(Crest))<1.&&FMath::Abs(Front+Back-2.*Top)<5.);
            }
            // Probe the actual cooked road on either side of the crest.
            const double A=ExitLip-1./L(),B=ExitLip+1./L();
            const double Before=Probe(Point(A,Side,Level(A)));
            const double After=Probe(Point(B,Side,Level(B)));
            TestTrue(TEXT("No reverse-facing cliff at ice exit"),Before>Frozen&&After>Frozen&&FMath::Abs(Before-After)<2.);
        }
        for(double T:{.160,.175,.187,.250,.262,.291})
        {
            const V P=Point(T,.5*(Seam+Depth(T)),Level(T));
            TestTrue(*FString::Printf(TEXT("Approach, catch and exit at %.3f"),T),FMath::Abs(Probe(P)-Level(T))<7.);
        }
    }
    W->bIsTearingDown=true;W->EndPlay(EEndPlayReason::Quit);
    GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    return true;
}
#endif
