#include "CRPhysicsAudio.h"
#include "CRGame.h"
#include "CRDrivingSurface.h"
#include "CRPolishFX.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

bool FCRFootstepCadence::Advance(const FVector& P,bool Active,float Stride)
{
    if(P.ContainsNaN()){Initialized=false;Distance=0;return false;}
    const float Travel=Initialized?FVector::Dist2D(P,Previous):0.f;
    Previous=P;
    if(!Initialized||!Active||Travel>180.f)
    {Initialized=true;Distance=0;return false;}
    Distance+=Travel;
    if(Distance<FMath::Max(40.f,Stride))return false;
    Distance=FMath::Fmod(Distance,FMath::Max(40.f,Stride));return true;
}

UCRFootstepAudio::UCRFootstepAudio()
{PrimaryComponentTick.bCanEverTick=true;PrimaryComponentTick.TickGroup=TG_PostPhysics;PrimaryComponentTick.TickInterval=.04f;}
void UCRFootstepAudio::BeginPlay()
{
    Super::BeginPlay();
    if(GetNetMode()==NM_DedicatedServer){SetComponentTickEnabled(false);return;}
    if(auto* D=Cast<ACRDriver>(GetOwner()))AddTickPrerequisiteComponent(D->GetCharacterMovement());
}
FName UCRFootstepAudio::BankAt(const FHitResult& H)
{
    if((H.GetActor()&&H.GetActor()->ActorHasTag(TEXT("CR_SurfaceWood")))||
        (H.PhysMaterial.IsValid()&&int(H.PhysMaterial->SurfaceType)==6))return TEXT("FootWood");
    const auto Surface=CRSurface::At(H);
    if(Surface==CRSurface::Grass)return TEXT("FootGrass");
    if(Surface==CRSurface::Dirt||Surface==CRSurface::Mud||Surface==CRSurface::Rubber)return TEXT("FootDirt");
    return TEXT("FootConcrete");
}
void UCRFootstepAudio::TickComponent(float Delta,ELevelTick Tick,FActorComponentTickFunction* Function)
{
    Super::TickComponent(Delta,Tick,Function);
    const auto* D=Cast<ACRDriver>(GetOwner());if(!D)return;
    const auto* State=GetWorld()->GetGameState<ACRGameState>();
    const auto* Monkey=Cast<ACRMonkey>(D);const auto* Move=D->GetCharacterMovement();
    const FVector P=D->GetActorLocation();const float Speed=D->GetVelocity().Size2D();
    bool Active=State&&!State->bLobby&&!State->bOver&&!State->bWaitingForHost&&!D->bDead&&!D->Vehicle&&
        !(Monkey&&(Monkey->LatchedCar||Monkey->bMeteorMonster))&&Move->IsMovingOnGround()&&Speed>35&&
        ACRPolishFX::NearView(GetWorld(),P,1600);
    if(!Cadence.Advance(P,Active))return;
    // Query the material only when a foot contact is due, not on every component tick.
    FHitResult H;const float Height=D->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    FCollisionQueryParams Q(SCENE_QUERY_STAT(FootstepSurface),false,D);Q.bReturnPhysicalMaterial=true;
    if(!GetWorld()->LineTraceSingleByObjectType(H,P,P-FVector(0,0,Height+30),FCollisionObjectQueryParams(ECC_WorldStatic),Q)||H.ImpactNormal.Z<=.45f)return;
    const float Strength=FMath::Clamp(Speed/440.f,.25f,1.f);
    UCRPhysicsAudio::Cue(GetWorld(),H.ImpactPoint,BankAt(H),Strength,.55f);++StepsPlayed;
    bool Wet=CRSurface::At(H)==CRSurface::Mud;
    if(auto* FX=ACRPolishFX::Get(GetWorld()))Wet|=FX->Wet(H.ImpactPoint);
    if(Wet)UCRPhysicsAudio::Cue(GetWorld(),H.ImpactPoint,TEXT("Splash"),Strength,.16f);
}
