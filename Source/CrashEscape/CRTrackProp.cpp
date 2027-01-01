#include "CRTrackProp.h"
#include "CRPhysicsAudio.h"
#include "CRPanelDebris.h"
#include "CRGame.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Net/UnrealNetwork.h"
#include "PhysicsEngine/BodySetup.h"

ACRTrackProp::ACRTrackProp()
{
    bReplicates=true;SetReplicateMovement(true);NetUpdateFrequency=15;MinNetUpdateFrequency=2;
    NetCullDistanceSquared=FMath::Square(16000.f);
    PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.bStartWithTickEnabled=false;
    Body=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RigidBody"));SetRootComponent(Body);
    Body->SetMobility(EComponentMobility::Movable);Body->SetCollisionProfileName(TEXT("PhysicsActor"));
    Body->SetCanEverAffectNavigation(false);Body->SetVisibility(false);Body->SetCastShadow(false);Body->SetUseCCD(true);
    Skin=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RubberSkin"));Skin->SetupAttachment(Body);
    Skin->SetCollisionEnabled(ECollisionEnabled::NoCollision);Skin->SetCanEverAffectNavigation(false);
    Skin->SetGenerateOverlapEvents(false);Body->SetGenerateOverlapEvents(false);
}
void ACRTrackProp::OnConstruction(const FTransform& T){Super::OnConstruction(T);Rebuild();}
void ACRTrackProp::Rebuild()
{
    if(PropMesh)if(auto* Setup=PropMesh->GetBodySetup())Setup->CreatePhysicsMeshes();
    Body->SetStaticMesh(PropMesh);Skin->SetStaticMesh(PropMesh);Skin->SetRelativeTransform(FTransform::Identity);
    Body->SetVisibility(false);Skin->SetVisibility(true);
    ApplyCrush();
}
void ACRTrackProp::ApplyCrush()
{
    if(bRubber||!PropMesh)return;
    // Keep the opposite face anchored, including meshes with ground pivots.
    const FVector Loss=Crush.GetAbs();
    const auto Bounds=PropMesh->GetBounds();
    Skin->SetRelativeScale3D(FVector::OneVector-Loss);
    Skin->SetRelativeLocation(Bounds.Origin*Loss-Bounds.BoxExtent*FVector(Crush));
}
void ACRTrackProp::BeginPlay()
{
    Super::BeginPlay();RefreshPhysics();
}
void ACRTrackProp::RefreshPhysics()
{
    Rebuild();if(!PropMesh)return;
    auto* M=LoadObject<UPhysicalMaterial>(nullptr,bRubber?TEXT("/Game/Environment/TrackProps/PM_Rubber.PM_Rubber"):TEXT("/Game/Environment/TrackProps/PM_Canister.PM_Canister"));
    if(!M){M=NewObject<UPhysicalMaterial>(this);M->Friction=bRubber?.8f:.45f;M->Restitution=bRubber?.28f:.05f;M->bOverrideRestitutionCombineMode=true;M->RestitutionCombineMode=EFrictionCombineMode::Max;}
    Body->SetPhysMaterialOverride(M);Body->SetNotifyRigidBodyCollision(true);Body->OnComponentHit.AddUniqueDynamic(this,&ACRTrackProp::Hit);
    Body->BodyInstance.bStartAwake=!bStartAtRest;
    Body->SetSimulatePhysics(true);Body->SetMassOverrideInKg(NAME_None,MassKg,true);
    Body->SetLinearDamping(bRubber?.28f:.18f);Body->SetAngularDamping(bRubber?.75f:.45f);
    Body->SetPhysicsMaxAngularVelocityInDegrees(600);
    if(bStartAtRest){Body->SetPhysicsLinearVelocity(FVector::ZeroVector);Body->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);Body->PutAllRigidBodiesToSleep();}
    else Body->WakeAllRigidBodies();
}
void ACRTrackProp::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME(ACRTrackProp,PropMesh);DOREPLIFETIME(ACRTrackProp,bRubber);DOREPLIFETIME(ACRTrackProp,MassKg);DOREPLIFETIME(ACRTrackProp,Crush);
}
void ACRTrackProp::Hit(UPrimitiveComponent*,AActor* Other,UPrimitiveComponent* OtherComp,FVector Impulse,const FHitResult& H)
{
    if(!Other||Impulse.ContainsNaN()||H.ImpactNormal.ContainsNaN())return;
    const float Mass=FMath::Max(1.f,MassKg);
    const float Amount=FMath::Clamp(float(Impulse.Size()/Mass/2600.f),0.f,.19f);
    const float NormalDeltaV=FMath::Abs(float(Impulse|H.ImpactNormal))/Mass;
    if(bRubber&&IsValid(OtherComp)&&!H.bStartPenetrating&&H.ImpactNormal.Z>.55)
    {
        const auto Channel=OtherComp->GetCollisionObjectType();
        if(Channel==ECC_WorldStatic||(Channel==ECC_WorldDynamic&&!OtherComp->IsSimulatingPhysics()))
        {
            // Only metal props have a crush cooldown. Rubber uses that slot
            // for a separate, local roll cadence independent of impact RPCs.
            float& NextRoll=NextCrush;
            CRDebris::TireRoll(*Body,H.ImpactPoint,H.ImpactNormal,NormalDeltaV,NextRoll);
        }
    }
    if(Amount<.015f)return;
    const float Now=GetWorld()->GetTimeSeconds();
    if(!bRubber&&HasAuthority()&&Amount>.075f&&Now>=NextCrush&&Other->IsA<ACRVehicle>()
        &&PropMesh&&PropMesh->GetName().StartsWith(TEXT("SM_K0")))
    {
        const FVector Local=GetActorQuat().UnrotateVector(-H.ImpactNormal).GetSafeNormal();
        const int32 Index=Local.GetAbs().GetMax()==FMath::Abs(Local.X)?0:FMath::Abs(Local.Y)>FMath::Abs(Local.Z)?1:2;
        if(!Local.IsNearlyZero()&&FMath::Abs(Crush[Index])<.16)
        {
            NextCrush=Now+.28f;
            const double Side=FMath::Sign(Crush[Index]==0?Local[Index]:Crush[Index]);
            Crush[Index]=Side*FMath::Min(.16,FMath::Abs(Crush[Index])+FMath::RoundToDouble(Amount*58.)*.01);
            ApplyCrush();ForceNetUpdate();
        }
    }
    if(GetNetMode()!=NM_DedicatedServer)Compress(Amount,H.ImpactNormal);
    if(!HasAuthority()||Now<NextCue)return;
    if(bRubber)
    {
        // A newly released tyre can land during the first two seconds. Use
        // normal impulse rather than age or tangential friction to qualify it.
        if(H.bStartPenetrating||NormalDeltaV<FMath::Max(65.f,GetWorld()->GetDeltaSeconds()*1250.f))return;
        if(auto* Peer=Cast<ACRTrackProp>(Other);Peer&&Peer->bRubber&&Peer->GetUniqueID()<GetUniqueID())return;
    }
    else if(Now<=2.f&&!Other->IsA<ACRVehicle>())return;
    ContactCue(bRubber?FMath::Min(Amount,NormalDeltaV/2600.f):Amount,H.ImpactNormal);
    NextCue=Now+(bRubber?.14f:.12f);
    ForceNetUpdate();
}
void ACRTrackProp::ContactCue_Implementation(float A,FVector_NetQuantizeNormal N)
{
    if(GetNetMode()==NM_DedicatedServer)return;
    Compress(A,N);
    if(!bRubber){UCRPhysicsAudio::Cue(GetWorld(),GetActorLocation(),TEXT("Canister"),A*4.f,.6f);return;}
    const float Now=GetWorld()->GetTimeSeconds();
    const bool Bounce=NextCue>0.f&&Now<NextCue+.6f&&A<.145f;
    NextCue=Now+.14f;
    const float Strength=FMath::GetMappedRangeValueClamped(FVector2f(.025f,.19f),FVector2f(.12f,.96f),A);
    UCRPhysicsAudio::Cue(GetWorld(),GetActorLocation(),TEXT("Rubber"),Strength,Bounce?.42f:.84f);
}
void ACRTrackProp::Compress(float Amount,const FVector& N)
{
    if(!bRubber)return;
    Squash=FMath::Max(Squash,FMath::Clamp(Amount,0.f,.19f));SquashVelocity=0;
    Axis=GetActorQuat().UnrotateVector(N).GetAbs().GetSafeNormal();SetActorTickEnabled(true);
}
void ACRTrackProp::Tick(float Delta)
{
    Super::Tick(Delta);
    // Substepped damped spring is stable at 30/60/120 Hz, without changing Chaos hulls.
    float Remaining=FMath::Min(Delta,.1f);
    while(Remaining>0){const float Dt=FMath::Min(Remaining,1.f/120);SquashVelocity+=(-170*Squash-16*SquashVelocity)*Dt;Squash+=SquashVelocity*Dt;Remaining-=Dt;}
    Squash=FMath::Clamp(Squash,-.025f,.19f);
    const FVector Scale=FVector(1+Squash*.32)-Axis*(Squash*1.32);
    Skin->SetRelativeScale3D(Scale);
    if(PropMesh)Skin->SetRelativeLocation(PropMesh->GetBounds().Origin*(FVector::OneVector-Scale));
    if(FMath::Abs(Squash)<.0008f&&FMath::Abs(SquashVelocity)<.005f){Squash=0;Skin->SetRelativeTransform(FTransform::Identity);SetActorTickEnabled(false);}
}
