#include "CRGame.h"
#include "CRPassBomb.h"
#include "CRFleetPanelData.h"
#include "CRBonnetCuts.h"
#include "CRBonnetResponse.h"
#include "CRMovingFleetData.h"
#include "CRJumpKartData.h"
#include "CRGameplayExperiments.h"
#include "CRPanelDebris.h"
#include "CRVehicleUnderbody.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Misc/PackageName.h"

namespace
{
constexpr int32 KartModules[]={10,11,20,14,15,18,19};

struct FMountLoad
{
    double Side=0.,Height=0.,Reach=0.,Force=0.,Variation=0.,Travel=1.;
};

// Only dents belonging to this panel may change its resting pose. Weight by
// compression energy, so scraping the opposite corner cannot flip the lean.
FMountLoad PanelMountLoad(const CRFleetPanels::FPart& Part,int Slot,ECRVehicleKind Kind,const ACRVehicle& Car)
{
    const auto& Dents=Car.Dents;
    double Travel=0.;
    const FVector Half=Part.Box.GetExtent().ComponentMax(FVector(1.));
    FVector Sum=FVector::ZeroVector;
    double Weight=0.;
    for(const FCRDent& Dent:Dents)
    {
        if(Part.Box.ComputeSquaredDistanceToPoint(Dent.Point)>FMath::Square(16.))continue;
        const double Power=Dent.Push.SizeSquared();
        // The leading edge of the bonnet can overlap the top of the bumper.
        if(Slot<2&&FMath::Square(Dent.Push.Z)>.60*Power)continue;
        if(Slot==2&&Part.Offset.X>0.&&Dent.Point.Z<Part.Box.Min.Z-3.)continue;
        Sum+=(Dent.Point-Part.Offset)*Power;
        Weight+=Power;
        Travel+=Power*Car.DentTravel(int32(&Dent-Dents.GetData()));
    }
    const FVector Local=Sum/FMath::Max(1.,Weight)/Half;
    FMountLoad Hit;
    if(Weight>0.)Hit.Travel=Travel/Weight;
    Hit.Side=FMath::Clamp(Local.Y,-1.,1.);
    Hit.Height=FMath::Clamp(Local.Z,-1.,1.);
    Hit.Reach=FMath::Clamp(Local.X,-1.,1.);
    Hit.Force=FMath::Clamp(Weight/180.,0.,1.);
    // Mirrored response derived only from replicated local marks and model.
    const double Tune=((int32(Kind)*7+Slot*3)%13-6)/6.;
    Hit.Variation=.55*Tune+.22*Hit.Height+.13*Hit.Reach+.10*(2.*Hit.Force-1.);
    return Hit;
}
}

bool ACRVehicle::PanelDamageEnabled() const
{
    return CRGameplay::Enabled(GetWorld(),CRGameplay::PanelDamage)&&
        (HasJumpKartModel()||Kind==ECRVehicleKind::Bike||bFleetPanelsLoaded&&FleetPanelKind==uint8(Kind));
}
void ACRVehicle::CreateFleetPanels()
{
    for(int I=0;I<8;++I)
    {
        auto* P=CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("BodyPanel_%d"),I));
        P->SetupAttachment(VisualRoot);P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        P->SetCanEverAffectNavigation(false);P->SetVisibility(false);FleetPanels.Add(P);
    }
}
void ACRVehicle::RefreshFleetPanels(bool bImpact)
{
    if(CRMovingFleet::IsIntegrated(Kind)&&Kind==ECRVehicleKind::Hover)
    {
        for(auto P:FleetPanels)P->SetVisibility(false);
        bFleetPanelsLoaded=false;
        FleetPanelKind=255;
        CRVehicleUnderbody::RefreshCritical(*this);
        return;
    }
    // The temporary black fuse coat must never become a panel's real paint.
    // Rebuild its saved slots after any change of visible panels or wheels.
    auto* Fuse=ACRPassBomb::ForCar(this);
    if(Fuse)Fuse->ClearCoat();
    const auto* M=CRFleetPanels::Find(Kind);
    const bool ImpactBody=CRFleetPanels::HasImpactParts(Kind);
    bool HasWear=!Dents.IsEmpty()||CRBonnetResponse::Lost(*this)||ActorHasTag(TEXT("CR_MagnetBonnet"));
    if(!HasWear)for(uint8 Wear:PanelWear)if(Wear){HasWear=true;break;}
    if(!HasWear)for(const auto& Tag:Tags)if(Tag.ToString().StartsWith(TEXT("CR_MagneticMount"))){HasWear=true;break;}
    if(!HasWear){bMountSampleValid=false;MountLastYawLoad=0.f;MountCooldown=0.f;}
    const bool Enabled=CRGameplay::Enabled(GetWorld(),CRGameplay::PanelDamage)&&(!ImpactBody||bImpact||HasWear);
    if(M&&Enabled&&(FleetPanelKind!=uint8(Kind)||!FleetPanels[7]->GetStaticMesh()||FleetPanels[7]->GetStaticMesh()->GetPathName()!=M->Parts[7].Path))
    {
        FleetPanelKind=uint8(Kind);bFleetPanelsLoaded=true;
        for(int I=0;I<8;++I)
        {
            auto* P=FleetPanels[I].Get();P->SetStaticMesh(M->Parts[I].Path?LoadObject<UStaticMesh>(nullptr,M->Parts[I].Path):nullptr);
            P->EmptyOverrideMaterials();
            // The first impact swaps the intact shell for fresh static panels.
            // Match source slots by asset (slot indices may differ after cutting).
            auto* Body=HasMechanicalModel()?MechanicalParts[0].Get():nullptr;
            for(int Slot=0;Slot<P->GetNumMaterials();++Slot){
                auto* Original=P->GetMaterial(Slot);
                if(Body&&Body->GetStaticMesh()&&Original)
                    for(int J=0;J<Body->GetStaticMesh()->GetStaticMaterials().Num();++J)
                        if(Body->GetStaticMesh()->GetMaterial(J)==Original&&Body->GetMaterial(J)!=Original){
                            P->SetMaterial(Slot,Body->GetMaterial(J));break;
                        }
                if(P->GetMaterial(Slot)==Original)P->CreateAndSetMaterialInstanceDynamic(Slot);
            }
            P->SetRelativeTransform(FTransform(FRotator::ZeroRotator,M->Parts[I].Offset));
            if(M->Parts[I].Path&&!P->GetStaticMesh())bFleetPanelsLoaded=false;
        }
    }
    const bool Show=M&&Enabled&&bFleetPanelsLoaded&&FleetPanelKind==uint8(Kind);
    // These separated panels have their own materials, independent of the
    // original full-body mesh. Keep its burnt treatment on the remaining core.
    for(const auto& P:FleetPanels)for(int Slot=0;Slot<P->GetNumMaterials();++Slot)
        if(auto* Material=Cast<UMaterialInstanceDynamic>(P->GetMaterial(Slot)))
            Material->SetScalarParameterValue(TEXT("Brightness"),Health<=0?.18f:1.f);
    for(int I=0;I<8;++I)FleetPanels[I]->SetVisibility(Show&&FleetPanels[I]->GetStaticMesh()&&(I==7||!IsPanelDetached(I)));
    if(!Show&&ImpactBody&&HasMechanicalModel())MechanicalParts[0]->SetVisibility(!bBombShattered);
    if(Show)
    {
        if(HasMechanicalModel())MechanicalParts[0]->SetVisibility(false);
        else if(Kind==ECRVehicleKind::Ram)ImportedVehicleMesh->SetVisibility(false);
    }
    if(Kind==ECRVehicleKind::Bike&&Enabled)
        for(int I=0;I<2;++I)Parts[I+1]->SetVisibility(Health>0&&!IsPanelDetached(I));
    // Repair hides impact-only pieces. Reset their mounts before reuse.
    if(Show||Kind==ECRVehicleKind::Bike||(ImpactBody&&!HasWear))AnimateFleetPanels(0);
    CRVehicleUnderbody::RefreshCritical(*this);
    if(Fuse)Fuse->RefreshCarrier();
}
UStaticMeshComponent* ACRVehicle::PanelComponent(int32 Slot) const
{
    if(Slot<0||Slot>=7)return nullptr;
    if(HasJumpKartModel())return JumpKartParts[KartModules[Slot]];
    if(Kind==ECRVehicleKind::Bike)return Slot<2?Parts[Slot+1].Get():nullptr;
    const auto* M=CRFleetPanels::Find(Kind);
    return M&&M->Parts[Slot].Path&&bFleetPanelsLoaded?FleetPanels[Slot].Get():nullptr;
}
bool ACRVehicle::IsPanelDetached(int32 Slot) const
{
    if(!PanelDamageEnabled()||Slot<0||Slot>=7)return false;
    if(Kind==ECRVehicleKind::Hover&&Slot!=2)return false; // Flexible skirt stays attached to the hull.
    return HasJumpKartModel()?(DetachedModules&(1u<<KartModules[Slot]))!=0:PanelWear.IsValidIndex(Slot)&&PanelWear[Slot]>=85;
}
FVector ACRVehicle::PanelHitPoint(int32 Slot) const
{
    if(auto* P=PanelComponent(Slot))
    {
        if(HasJumpKartModel())return CRJumpKart::Parts[KartModules[Slot]].Offset;
        if(Kind==ECRVehicleKind::Bike)return Slot?FVector(-35,0,55):FVector(120,0,40);
        FVector Hit=CRFleetPanels::Find(Kind)->Parts[Slot].Box.GetCenter();
        if((Slot>=3&&Kind!=ECRVehicleKind::Hover)||(Kind==ECRVehicleKind::Tricycle&&Slot==1))Hit.Z=FMath::Max(15.,Hit.Z);
        return Hit;
    }
    return FVector::ZeroVector;
}
int32 ACRVehicle::PanelSlotAt(const FVector& P) const
{
    if(HasJumpKartModel())
    {
        if(FMath::Abs(P.Y)>75&&FMath::Abs(P.X)>60&&FMath::Abs(P.X)<175)return 3+(P.Y<0?2:0)+(P.X<0?1:0);
        if(P.X>55&&P.Z>85&&FMath::Abs(P.Y)<90)return 2;
        if(P.X>145)return 0;if(P.X<-155)return 1;return INDEX_NONE;
    }
    // A low hit at the measured tyre belongs to that suspension even when
    // a close bumper box also lies within the broad impact-part search radius.
    double Best=DBL_MAX;int Corner=INDEX_NONE;
    for(int I=0;I<WheelCount();++I)
    {
        const FVector Foot=PhysicsContact(I);const double D=FVector::DistSquared2D(P,Foot);
        if(FMath::Abs(P.Y-Foot.Y)<FMath::Max(18.,FMath::Abs(Foot.Y)*.30)&&D<Best){Best=D;Corner=I;}
    }
    if(Corner!=INDEX_NONE&&Best<FMath::Square(55.f)&&P.Z<10)return 3+Corner;
    if(CRFleetPanels::HasImpactParts(Kind)){
        const auto* Layout=CRFleetPanels::Find(Kind);
        int32 Nearest=INDEX_NONE;double Dist=FMath::Square(52.);
        for(int32 Slot=0;Slot<3;++Slot)if(Layout->Parts[Slot].Path){
            const double D=FVector::DistSquared(P,Layout->Parts[Slot].Box.GetClosestPointTo(P));
            if(D<Dist){Dist=D;Nearest=Slot;}
        }
        if(Nearest!=INDEX_NONE)return Nearest;
    }
    if(Kind==ECRVehicleKind::Bike)return P.X>25?0:1;
    const auto* M=CRFleetPanels::Find(Kind);if(!M)return INDEX_NONE;
    int Hit=INDEX_NONE;Best=DBL_MAX;
    for(int I=0;I<7;++I)if(M->Parts[I].Path)
    {
        const double D=FVector::DistSquared(P,M->Parts[I].Box.GetClosestPointTo(P));
        if(D<Best){Best=D;Hit=I;}
    }
    return Best<FMath::Square(75.f)?Hit:INDEX_NONE;
}
void ACRVehicle::AnimateFleetPanels(float Delta)
{
    if(!PanelDamageEnabled()||HasJumpKartModel()||GetNetMode()==NM_DedicatedServer)return;
    if(Delta>0&&!PanelWear.ContainsByPredicate([](uint8 Value){return Value>0;}))return;
    const auto* M=CRFleetPanels::Find(Kind);
    // Damped local rebound after compression. Time based, independent of FPS,
    // with an exact return to the bent rest pose. No second physics impulse.
    const float Age=GetWorld()->GetTimeSeconds()-PanelFlexTime;
    const float Flex=Age>=0&&Age<.42f&&PanelFlexStrength>0
        ?PanelFlexStrength*FMath::Exp(-10.f*Age)*FMath::Sin(39.f*Age):0.f;
    for(int I=0;I<7;++I)
    {
        // Reuse the layout found above. A refresh (Delta == 0) always resets
        // the original transforms, including the first frame after a repair.
        auto* P=M?(M->Parts[I].Path?FleetPanels[I].Get():nullptr):PanelComponent(I);
        if(!P)continue;
        const FVector Base=M?M->Parts[I].Offset:PanelHitPoint(I);const float W=PanelWear.IsValidIndex(I)?PanelWear[I]/100.f:0;
        if(Delta>0.f&&(!P->IsVisible()||(W==0.f&&Kind!=ECRVehicleKind::Hover)))continue;
        if(Kind==ECRVehicleKind::Hover&&I!=2)
        {
            float PressureLoss=W;
            if(I>=3&&PanelWear.IsValidIndex(7+I-3))PressureLoss=FMath::Max(PressureLoss,PanelWear[7+I-3]/100.f);
            const float Squash=1.f-.27f*PressureLoss;
            // Keep the upper seam at the hull; compress the flexible bellows towards it.
            P->SetRelativeScale3D(FVector(1,1,Squash));
            const float Top=M->Parts[I].Box.Max.Z;
            P->SetRelativeLocationAndRotation(FVector(Base.X,Base.Y,Top+(Base.Z-Top)*Squash),FRotator::ZeroRotator);
            continue;
        }
        // Mounts yield on the first solid impact. Later blows progress to
        // loose metal without changing the wear or breakaway thresholds.
        const bool Sheet=M&&Kind!=ECRVehicleKind::Hover&&!(I==2&&Base.X<0);
        const bool BonnetLatch=I==2&&CRBonnetCuts::FindTrim(int32(Kind))!=nullptr;
        const float Bend=BonnetLatch?FMath::SmoothStep(.15f,.56f,W):
            Sheet?FMath::Clamp(FMath::Min(3.f*(W-.04f),.42f+.94f*(W-.18f)),0.f,1.f)
                              :FMath::Clamp((W-.10f)/.70f,0.f,1.f);
        FVector Offset=FVector::ZeroVector;FRotator R=FRotator::ZeroRotator;
        if(Sheet?Bend>0.f:W>=.15f)
        {
            const float Loose=FMath::Clamp((W-.4f)/.45f,0.f,1.f);
            const FMountLoad Hit=M?PanelMountLoad(M->Parts[I],I,Kind,*this):FMountLoad{};
            // The front rail can jolt a bonnet, never a rear wing in that slot.
            const bool Rail=Flex!=0.f&&M&&I==2&&Base.X>0&&M->Parts[0].Path
                &&M->Parts[0].Box.ComputeSquaredDistanceToPoint(PanelFlexPoint)<FMath::Square(24.);
            const float Pulse=Flex!=0.f&&(!M||Rail||M->Parts[I].Box.ComputeSquaredDistanceToPoint(PanelFlexPoint)<FMath::Square(24.))?Flex:0.f;
            if(Kind==ECRVehicleKind::Hover){Offset=FVector(-3,0,-2)*Bend;R=FRotator(0,Bend*3,Loose*8+Pulse*2);}
            else if(I<2)
            {
                // Weight the lean by actual dents on this end. A centred hit
                // sinks both mounts, a corner strike twists only that end down.
                const float End=I?-1.f:1.f;
                Offset.Z=-5*Bend-1.6f*Pulse;
                R.Pitch=End*(Bend*6+3.f*Pulse);
                if(M)
                {
                    const FBox& Box=M->Parts[I].Box;
                    const FVector Half=Box.GetExtent();
                    const double Width=FMath::Max(1.,Half.Y);
                    const double Bias=Hit.Side;
                    // Bound the movement of the two ends in cm, independent
                    // of bumper width. Leave the far mount against the body.
                    const double DegreesPerCm=FMath::RadiansToDegrees(1.)/Width;
                    const double Crush=FMath::Clamp((9.4+1.4*Hit.Force+1.1*Hit.Variation)*Bend+3.*Pulse,0.,Half.X*.68);
                    Offset.X=-End*Crush;
                    R.Yaw=End*Bias*FMath::Min(6.,Crush*.89*DegreesPerCm);
                    double Sag=6.*Bend+3.*Loose+1.6*Pulse;
                    if(I==1)
                    {
                        // A low rear hit catches the bottom lip. The damaged
                        // mount drops, the opposite end stays close to its seat.
                        const double Peel=(.68-.32*Hit.Height+.14*Hit.Variation)*Bend;
                        Sag+=Peel*3.;
                        Offset.Z-=Peel*(1.+FMath::Abs(Bias)*3.);
                        Offset.Y=Bias*FMath::Min(3.2,Peel*3.5);
                        R.Pitch+=Peel*7.5;
                    }
                    R.Roll=Bias*FMath::Clamp(Sag*DegreesPerCm,0.,8.);
                    // Original tyre contact plane is Z=-75. Budget for pitch
                    // and roll together, even on the ground-level ram blade.
                    const double Clearance=FMath::Max(0.,Box.Min.Z+72.);
                    const double Drop=-Offset.Z+FMath::DegreesToRadians(Half.X*FMath::Abs(R.Pitch)+Half.Y*FMath::Abs(R.Roll));
                    if(Drop>Clearance)
                    {
                        const double Limit=Clearance/Drop;
                        Offset.Z*=Limit;R.Pitch*=Limit;R.Roll*=Limit;
                    }
                }
                else Offset.X=-End*(8*Bend+4*Pulse);
                if(Hit.Travel<1.){Offset*=Hit.Travel;R=R*Hit.Travel;}
            }
            else if(I==2&&M)
            {
                if(Base.X<0)
                {
                    // This slot is a rear wing on several sports cars.
                    R=FRotator(-Bend*(5.+Hit.Variation)+Pulse*2.,Hit.Side*(Bend*2.+Loose*2.),Hit.Side*(Bend*3.+Loose*3.+Pulse));
                    Offset=FVector(3,0,-4)*Bend;
                }
                else
                {
                    const FBox& Bonnet=M->Parts[I].Box;
                    // A downward blow creases the sheet in place. A low
                    // strike at the nose lifts the latch, especially at one corner.
                    const double Lift=FMath::SmoothStep(-.50,.65,.25+.33*Hit.Reach-.86*Hit.Height
                        +.28*Hit.Force+.16*Hit.Variation+.22*Loose);
                    const double Raise=Bend*(3.5+10.5*Lift+1.3*Hit.Variation)+Loose*6.;
                    const double Swing=BonnetLatch?Pulse*Bend:Pulse;
                    R.Pitch=FMath::Clamp((Raise+Swing*3.4)*Hit.Travel,0.,20.);
                    R.Roll=-Hit.Side*FMath::Clamp((Bend*(2.1+2.2*Lift)+Swing*1.4)*Hit.Travel,0.,4.5);
                    if(BonnetLatch)
                    {
                        const auto Load=CRBonnetResponse::Opening(*this,Bonnet);
                        if(Load.Index!=INDEX_NONE)
                        {
                            const double Strength=Load.Torque*Hit.Travel;
                            R.Roll=FMath::Clamp(.52*R.Roll+Load.Twist*Strength*5.7,-6.3,6.3);
                            R.Yaw=Load.Slip*Strength*3.1;
                        }
                    }
                    const auto* Cut=CRBonnetCuts::FindTrim(int32(Kind));
                    const FVector Hinge=Cut?FVector(Cut->Rear,0.,Cut->RearZ):FVector(Bonnet.Min.X,Base.Y,Base.Z);
                    Offset=Hinge+R.RotateVector(Base-Hinge)-Base;
                }
            }
            else if(M)
            {
                // Peel the arch away from the tyre about its top seam.
                const double Side=Base.Y>=0?1.:-1.;
                const double Height=M->Parts[I].Box.Max.Z-Base.Z;
                R.Roll=-Side*FMath::Clamp(Bend*(10.+Hit.Variation)+Pulse*2.,0.,12.);
                const double Angle=FMath::DegreesToRadians(R.Roll);
                Offset.Y=-Height*Angle;
                Offset.Z=.5*Height*Angle*Angle;
            }
        }
        P->SetRelativeLocationAndRotation(Base+Offset,R);
    }
    // Mechanical wheel spin, Ackermann steering and damaged camber are composed
    // once in AnimateMechanicalParts. Bodywork must never reset their roll phase.
    if(!HasMechanicalModel()&&Kind==ECRVehicleKind::Bike)
        for(int W=0;W<2;++W)Parts[W?10:8]->SetRelativeRotation(FRotator(0,W?0:FrontSteerAngle,SuspensionDamage(W)*3.f).Quaternion()*FRotator(MechanicalWheelAngle/45.f*180.f/PI,0,0).Quaternion());
}
void ACRVehicle::ResetPanelDamage()
{
    PanelWear.Init(0,11);
    bMountSampleValid=false;MountLastYawLoad=0.f;MountCooldown=0.f;
    if(HasJumpKartModel())for(int Module:KartModules)DetachedModules&=~(1u<<Module);
    // Reset poses even when switching off; Refresh will restore original body visibility.
    if(HasJumpKartModel())for(int Module:KartModules)JumpKartParts[Module]->SetRelativeTransform(FTransform(FRotator::ZeroRotator,CRJumpKart::Parts[Module].Offset));
    if(Kind==ECRVehicleKind::Bike){Parts[1]->SetRelativeLocationAndRotation(FVector(120,0,40),FRotator::ZeroRotator);Parts[2]->SetRelativeLocationAndRotation(FVector(-35,0,55),FRotator::ZeroRotator);}
    Refresh();ForceNetUpdate();
}
void ACRGameState::RefreshGameplayFeatures()
{
    for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)It->ResetPanelDamage();
}
static FAutoConsoleCommandWithWorldAndArgs CRPanelToggle(TEXT("cr.PanelDamage"),TEXT("cr.PanelDamage 0/1: host toggles fleet bodywork; resets panel wear, retains health and existing dents."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args,UWorld* W)
    {
        if(!W||W->GetNetMode()==NM_Client||Args.Num()!=1)return;
        auto* S=W->GetGameState<ACRGameState>();if(!S)return;
        const bool On=Args[0]==TEXT("1");if(On)S->GameplayFeatures|=CRGameplay::PanelDamage;else S->GameplayFeatures&=~CRGameplay::PanelDamage;
        S->RefreshGameplayFeatures();S->ForceNetUpdate();
        if(!On)for(TActorIterator<ACRPanelDebris> It(W);It;++It)It->Destroy();
        UE_LOG(LogTemp,Display,TEXT("CR_FLEET_PANEL_OPTION %s"),On?TEXT("ON"):TEXT("OFF"));
    }));
