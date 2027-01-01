#include "CRGame.h"
#include "CRSideTrack.h"
#include "CRSalvageLook.h"
#include "CRPhysicsAudio.h"
#include "CREngineWave.h"
#include "CRDentZones.h"
#include "CRDriveProfiles.h"
#include "CRGameplayExperiments.h"
#include "CRPolishFX.h"
#include "CRArenaFeatures.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Sound/SoundWave.h"
#include "Sound/SoundAttenuation.h"
#include "Engine/StaticMesh.h"

void ACRVehicle::RepairAtGarage()
{
    if(!HasAuthority()||Health<=0)return;
    CRSalvageLook::Clear(*this);
    UCRSideTrack::Clear(*this);
    PanelWear.Init(0,11);Dents.Reset();Health=MaxHealth();ImpactCount=0;LastDamageStage=0;DetachedMechanical=0;DetachedModules=0;
    SpawnedMechanicalDebris=0;SpawnedModuleDebris=0;
    bMountSampleValid=false;MountLastYawLoad=0.f;MountCooldown=0.f;
    NextCollisionDamage=0;LastCollisionDose=0;ImpactPanelJolt=0;PanelFlexStrength=0;
    Refresh();ForceNetUpdate();
}
void ACRVehicle::RepairPickupCue_Implementation()
{ACRPolishFX::Burst(GetWorld(),GetActorLocation()+FVector(0,0,100),ACRPolishFX::Arm);ACRFeedback::Sound(GetWorld(),GetActorLocation(),TEXT("/Game/Audio/FX/SW_Repair.SW_Repair"),.7f);}
void ACRVehicle::UpdateFeedback(float Delta)
{
    if(GetNetMode()==NM_DedicatedServer)return;
    ImpactPanelJolt*=FMath::Exp(-10.f*Delta);
    const auto* State=GetWorld()->GetGameState<ACRGameState>();
    const bool Shielded=State&&State->GetServerWorldTimeSeconds()<ShieldUntil&&Health>0;
    if(Shielded&&!bFXShield){ShieldVisualStarted=GetWorld()->GetTimeSeconds();ACRFeedback::Sound(GetWorld(),GetActorLocation(),TEXT("/Game/Audio/FX/SW_Shield.SW_Shield"),.4f);}bFXShield=Shielded;
    if(ShieldBubble)
    {
        ShieldBubble->SetVisibility(Shielded);
        if(Shielded)
        {
            const float Now=State->GetServerWorldTimeSeconds();
            UpdateShieldVisual(Now,ShieldUntil-Now);
        }
    }
    const bool Running=Driver&&Health>0&&!IsEngineDisabled()&&State&&!State->bLobby&&!State->bOver;
    auto* Controller=Driver?Driver->GetController():nullptr;
    const bool bLocalDriver=IsValid(Controller)&&Controller->IsLocalPlayerController();
    if(Running&&(bLocalDriver||ACRPolishFX::NearView(GetWorld(),GetActorLocation(),4100.f)))
    {
        auto* Motor=Cast<UCREngineWave>(EngineAudio->Sound.Get());
        if(!EngineAudio->Sound||(Motor&&Motor->Kind()!=int32(Kind))||
            (!Motor&&CREngineDSP::Find(int32(Kind))))
        {
            if(const auto* Spec=CREngineDSP::Find(int32(Kind)))
            {
                Motor=NewObject<UCREngineWave>(EngineAudio.Get(),NAME_None,RF_Transient);
                Motor->Setup(*Spec,GetUniqueID());
                EngineAudio->SetSound(Motor);
            }
            else
            {
                // Older non-selectable bodies retain the original cooked loop.
                Motor=nullptr;
                auto* Audio=GetWorld()->GetSubsystem<UCRPhysicsAudio>();
                EngineAudio->SetSound(Audio?Audio->FeedbackWave(TEXT("/Game/Audio/FX/SW_Engine.SW_Engine")):nullptr);
            }
            FSoundAttenuationSettings Attenuation;
            Attenuation.bAttenuate=true;Attenuation.bSpatialize=true;
            Attenuation.AttenuationShapeExtents=FVector(650);Attenuation.FalloffDistance=3000;
            EngineAudio->AdjustAttenuation(Attenuation);
        }
        const float Revs=FMath::Clamp((EngineRPM-850.f)/5650.f,0.f,1.f);
        const bool Critical=Health<MaxHealth()*.3f;
        const bool Shift=State->GetServerWorldTimeSeconds()<GearShiftUntil;
        const float Load=CurrentGear==0?FMath::Abs(ThrottleInput):FMath::Max(0.f,CurrentGear<0?-ThrottleInput:ThrottleInput);
        if(Motor)Motor->SetDrive(EngineRPM,Load,Shift,Critical);
        const float Sputter=!Motor&&Critical?(.65f+.35f*FMath::Abs(FMath::Sin(GetWorld()->GetTimeSeconds()*17.f))):1.f;
        EngineAudio->SetPitchMultiplier(Motor?1.f:(.67f+Revs*1.65f)*Sputter*CRDriveProfiles::Handling(Kind).EnginePitch);
        // The procedural voice already follows the combustion cycle. Let its
        // short release breathe instead of cutting the gain on the input frame.
        const float EngineGain=bLocalDriver?.31f+.17f*Load+.105f*Revs:.095f+.065f*Load+.039f*Revs;
        const float TargetGain=EngineGain*Sputter*(!Motor&&Shift?.55f:1.f)*CRPresentation::Current().EngineVolume;
        const float Before=EngineAudio->VolumeMultiplier;
        const float Rate=TargetGain>Before?18.f:7.f;
        const float Gain=TargetGain<=0.f||!EngineAudio->IsPlaying()?TargetGain:
            FMath::Lerp(Before,TargetGain,1.f-FMath::Exp(-Rate*Delta));
        EngineAudio->SetVolumeMultiplier(Gain);
        if(EngineAudio->Sound&&!EngineAudio->IsPlaying())EngineAudio->Play();
    }
    else if(EngineAudio->IsPlaying())EngineAudio->Stop();
    if(IsEngineDisabled()&&GetWorld()->GetTimeSeconds()>NextEMPArc)
    {NextEMPArc=GetWorld()->GetTimeSeconds()+.12f;const float A=NextEMPArc*13;ACRPolishFX::Trail(GetWorld(),GetActorTransform().TransformPosition(FVector(130,FMath::Sin(A)*90,45)),FVector(0,0,25),ACRPolishFX::Electric,.55f);}
    UpdateDrivingFX(Delta);
    UpdateBodyworkAudio();
}
void ACRVehicle::ShieldImpact_Implementation(FVector_NetQuantize Point)
{
    ShieldFlashPoint=ShieldBubble?ShieldBubble->GetComponentTransform().InverseTransformPosition(Point):FVector(Point);
    if(ShieldBubble&&ShieldBubble->GetStaticMesh())
    {
        const auto Bounds=ShieldBubble->GetStaticMesh()->GetBounds();const FVector E=Bounds.BoxExtent.ComponentMax(FVector(1));
        FVector Direction=(ShieldFlashPoint-Bounds.Origin)/E;if(Direction.IsNearlyZero())Direction=FVector::ForwardVector;
        ShieldFlashPoint=Bounds.Origin+Direction.GetSafeNormal()*E;
    }
    ShieldFlashUntil=GetWorld()->GetTimeSeconds()+.55f;ACRPolishFX::Burst(GetWorld(),Point,ACRPolishFX::Shield);
}
void ACRVehicle::MagnetFeedback_Implementation(ACRVehicle* Target)
{ACRPolishFX::Magnet(GetWorld(),this,Target);ACRFeedback::Sound(GetWorld(),GetActorLocation(),TEXT("/Game/Audio/FX/SW_Magnet.SW_Magnet"),.55f);}
void ACRVehicle::ImpactFeedback_Implementation(FVector_NetQuantize Point,float Strength,uint8 PackedSurface)
{
    // The server classifies the hit before replication. Keep the extra bits
    // out of the surface lookup used by camera, panel flex and sound.
    const uint8 ImpactSurface=PackedSurface&0x3f;
    ++ContactFeedbackCount;
    ImpactPanelJolt=FMath::Max(ImpactPanelJolt,FMath::Clamp(Strength,0.f,1.5f));
    if(Strength>=.28f&&ImpactSurface!=1&&ImpactSurface!=4)
    {
        PanelFlexPoint=GetActorTransform().InverseTransformPosition(FVector(Point));
        PanelFlexTime=GetWorld()->GetTimeSeconds();
        PanelFlexStrength=FMath::Min(Strength,1.35f);
    }
    LandingImpact(Strength*240);
    auto* PC=Driver?Cast<ACRController>(Driver->GetController()):nullptr;
    const bool bLocalImpact=PC&&PC->IsLocalController();
    if(bLocalImpact)PC->AddContactKick(Point,Strength*(ImpactSurface==1?.30f:.85f));
    FVector Out=(FVector(Point)-GetActorLocation()).GetSafeNormal2D();
    if((PackedSurface&0x80)&&HasMechanicalModel()&&GetNetMode()!=NM_DedicatedServer)
    {
        if(const auto* Body=MechanicalParts[0].Get();Body&&Body->GetStaticMesh())
        {
            // Use the nearest broad face of the intact shell even if a panel
            // has just detached. A door hit should scatter along the sill.
            const FTransform Pose=Body->GetComponentTransform();
            const FBox Bounds=Body->GetStaticMesh()->GetBoundingBox();
            const FVector Q=(Pose.InverseTransformPosition(Point)-Bounds.GetCenter())/Bounds.GetExtent().ComponentMax(FVector(1));
            const FVector Face=(PackedSurface&0x40)
                ?FVector(FMath::Sign(Q.X),.65*FMath::Sign(Q.Y),.04)
                :Q*Q*Q;
            Out=Pose.TransformVectorNoScale(Face).GetSafeNormal(UE_SMALL_NUMBER,Out);
        }
    }
    ACRPolishFX::Contact(GetWorld(),Point,Out,GetVelocity(),Strength,PackedSurface);
    const bool Detailed=CRGameplay::Enabled(GetWorld(),CRGameplay::ImpactCues);
    auto* Audio=GetWorld()->GetSubsystem<UCRPhysicsAudio>();
    if(!Audio||GetNetMode()==NM_DedicatedServer)return;
    const float Weight=FMath::Clamp(CRDriveProfiles::Get(Kind).Mass/1200.f,.75f,1.36f);
    const float Gain=(bLocalImpact?1.12f:.90f)*FMath::Lerp(1.f,Weight,.28f);
    const bool Heavy=Strength>=.80f;
    // The contacted material takes precedence over the shape of the car.
    // In particular a tyre does not sound like a bumper or a tin can.
    if(ImpactSurface!=0)
    {
        UCRPhysicsAudio::Impact(GetWorld(),Point,ImpactSurface,Strength,bLocalImpact);
        if(Detailed&&Heavy&&(ImpactSurface==2||ImpactSurface==3))
            Audio->Play(Point,TEXT("MetalHeavy"),Strength,Gain*.66f,bLocalImpact);
    }
    else
    {
        auto Area=CRDentZones::EImpactArea::Other;
        if(Detailed&&Strength>=.20f&&HasMechanicalModel())
            if(const auto* Body=MechanicalParts[0].Get();Body&&Body->GetStaticMesh())
                Area=CRDentZones::ImpactAreaAt(*this,CRDentZones::ForVehicle(*this,*Body),
                    GetActorTransform().InverseTransformPosition(Point));
        const bool HasZone=Area!=CRDentZones::EImpactArea::Other;
        if(Heavy||!HasZone)
            Audio->Play(Point,Heavy?TEXT("MetalHeavy"):Strength>=.36f?TEXT("Metal"):TEXT("MetalLight"),
                Strength,Gain,bLocalImpact);
        if(HasZone)
            Audio->Play(Point,Area==CRDentZones::EImpactArea::Hood?TEXT("Hood"):TEXT("Bumper"),
                Strength,Gain*(Heavy?.48f:1.f),bLocalImpact);
    }
    // This bit is sent only on the first break of the impacted lens.
    if(Detailed&&(PackedSurface&0x40))
        Audio->Play(Point,TEXT("Lens"),Strength,Gain*.51f,bLocalImpact);
}
void ACRDriver::EnvironmentImpact_Implementation(FVector_NetQuantize Point,bool Wood)
{
    const FVector Out=(GetActorLocation()-Point).GetSafeNormal2D();
    ACRPolishFX::Contact(GetWorld(),Point,Out,GetVelocity(),.35f,Wood?3:2);
}
void ACRDriver::WarnAttack_Implementation()
{
    // The raised pipe is the warning. Red falling particles are reserved for the meteor.
    ACRFeedback::Sound(GetWorld(),GetActorLocation(),TEXT("/Game/Audio/FX/SW_Monkey.SW_Monkey"),.65f);
}
