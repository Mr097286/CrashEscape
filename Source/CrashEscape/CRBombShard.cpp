#include "CRBombShard.h"
#include "CRPhysicsMeshReady.h"
#include "CRVehicleUnderbody.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "CRPersistentDebris.h"

ACRBombShard::ACRBombShard()
{
    bReplicates=true;SetReplicateMovement(true);NetUpdateFrequency=20;MinNetUpdateFrequency=5;InitialLifeSpan=0;PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.TickInterval=.1f;
    Body=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FragmentBody"));SetRootComponent(Body);
    Body->SetMobility(EComponentMobility::Movable);Body->SetCanEverAffectNavigation(false);
    Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);Body->SetCollisionObjectType(ECC_PhysicsBody);
    Body->SetCollisionResponseToAllChannels(ECR_Ignore);Body->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
    Body->SetGenerateOverlapEvents(false);Body->SetUseCCD(true);
    // One mesh and its authored convex collision share the original asset pivot.
    Mesh=Body;
    Tags.Add(TEXT("CR_BombShard"));
}
void ACRBombShard::RefreshShard()
{
    if(!Asset)return;
    CRReadyPhysicsMesh(Asset);
    Mesh->SetStaticMesh(Asset);const FBox Box=Asset->GetBoundingBox();
    if(bCharredHull)
    {
        auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype"));
        auto* Material=Mesh->CreateDynamicMaterialInstance(0,Base);
        if(Material)
        {
            Material->SetVectorParameterValue(TEXT("Color"),FLinearColor(.028f,.022f,.019f));
            for(int32 Slot=1;Slot<Mesh->GetNumMaterials();++Slot)Mesh->SetMaterial(Slot,Material);
        }
        CRVehicleUnderbody::RefreshWreck(*this,*Mesh,Material);
    }
    else if(bTint)
    {
        auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype"));
        if(auto* M=Mesh->CreateDynamicMaterialInstance(0,Base))M->SetVectorParameterValue(TEXT("Color"),Tint);
    }
    const FVector Scale=GetActorScale3D().GetAbs();
    const float Mass=FMath::Clamp(float(Box.GetVolume()*Scale.X*Scale.Y*Scale.Z/30000.),2.f,80.f);
    Body->SetMassOverrideInKg(NAME_None,bCharredHull?480.f:Mass,true);
    Body->SetLinearDamping(bCharredHull?.65f:.30f);Body->SetAngularDamping(bCharredHull?1.35f:.85f);
    Body->SetEnableGravity(true);Body->SetPhysicsMaxAngularVelocityInDegrees(300);
    Body->SetSimulatePhysics(true);
    CRDebris::Contacts(Body,GetGameTimeSinceCreation()>=.65f);
}
void ACRBombShard::Launch(const FVector& Velocity,const FVector& Spin)
{
    if(!HasAuthority())return;RefreshShard();Body->SetPhysicsLinearVelocity(Velocity.GetClampedToMaxSize(2200));
    CRDebris::Schedule(this,CRDebris::Lifetime(Body->Bounds.BoxExtent.GetMax(),bCharredHull)+GetUniqueID()%13);
    Body->SetPhysicsAngularVelocityInDegrees(Spin.GetClampedToMaxSize(300));ForceNetUpdate();
}
void ACRBombShard::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME(ACRBombShard,Asset);DOREPLIFETIME(ACRBombShard,bTint);DOREPLIFETIME(ACRBombShard,bCharredHull);DOREPLIFETIME(ACRBombShard,Tint);
}

void ACRBombShard::Tick(float Delta)
{
    Super::Tick(Delta);
    if(GetGameTimeSinceCreation()>=.65f){CRDebris::Contacts(Body,true);SetActorTickEnabled(false);}
}
