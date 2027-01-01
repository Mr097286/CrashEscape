#include "CRPanelDebris.h"
#include "CRBonnetResponse.h"
#include "CRPhysicsMeshReady.h"
#include "CRPhysicsAudio.h"
#include "CRJumpKartData.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "CRPersistentDebris.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
const FName TireContactBank(TEXT("Rubber"));
FName PanelContactBank(const UStaticMesh& Asset,int32 Module,bool Structural)
{
    // Resolve the asset once when it is installed, never on a solver callback.
    if(Structural)return TEXT("StoneBreak");
    const FString Name=Asset.GetName();
    if((Module>=2&&Module<=5)||Name.Contains(TEXT("Wheel"))||
        Name.Contains(TEXT("Tyre"))||Name.Contains(TEXT("Tire")))return TireContactBank;
    if(Module==10||Module==11||Name==TEXT("PD_0")||Name==TEXT("PD_1")||
        Name.Contains(TEXT("Bumper"))||Name.Contains(TEXT("Mirror")))return TEXT("Plastic");
    return TEXT("MetalLight");
}
}

void CRDebris::TireRoll(UPrimitiveComponent& Wheel,const FVector& Point,const FVector& Normal,
    float NormalDeltaV,float& NextRoll)
{
    UWorld* W=Wheel.GetWorld();
    if(!W||W->GetNetMode()==NM_DedicatedServer||Normal.Z<.55||Point.ContainsNaN())return;
    const float Now=W->GetTimeSeconds();
    if(Now<NextRoll)return;
    // One light contact can be reported every solver frame. Probe motion
    // at most ten times per second while the tyre is actually on the ground.
    NextRoll=Now+.10f;
    if(NormalDeltaV>95.f||!Wheel.IsAnyRigidBodyAwake())return;
    const FVector Velocity=Wheel.GetPhysicsLinearVelocity();
    const FVector Along=FVector::VectorPlaneProject(Velocity,Normal);
    const double Speed=Along.Size();
    if(Speed<90.||FMath::Abs(Velocity|Normal)>100.)return;
    // During rolling the tread moves opposite the hub at the contact patch.
    // A flat spinning tyre or a sliding wheel should not sound like rolling.
    const FVector Tread=Wheel.GetPhysicsAngularVelocityInRadians()^(Point-Wheel.GetCenterOfMass());
    const double Ratio=-(Tread|Along)/(Speed*Speed);
    if(!FMath::IsFinite(Ratio)||Ratio<.30||Ratio>2.2)return;
    // The ~0.6 s one-shots never overlap on the same wheel, even at low pitch.
    NextRoll=Now+.67f+.017f*float(Wheel.GetUniqueID()%5);
    const float Strength=FMath::GetMappedRangeValueClamped(FVector2f(90.f,950.f),FVector2f(.13f,.61f),float(Speed));
    UCRPhysicsAudio::Cue(W,Point,TEXT("RollTire"),Strength,.23f);
}

ACRPanelDebris::ACRPanelDebris()
{
    bReplicates=true;SetReplicateMovement(true);NetUpdateFrequency=15;MinNetUpdateFrequency=5;
    Mesh=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LoosePanel"));SetRootComponent(Mesh);
    Mesh->SetMobility(EComponentMobility::Movable);Mesh->SetCanEverAffectNavigation(false);
    // Movement replication can enable simulation before the asset's RepNotify runs.
    // Start with a compatible collision mode, including when the mesh is still empty.
    Mesh->SetCollisionObjectType(ECC_PhysicsBody);Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
    Mesh->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
    Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);Tags.Add(TEXT("CR_PanelDebris"));
    InitialLifeSpan=0;PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.TickInterval=.1f;
}
void ACRPanelDebris::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME(ACRPanelDebris,ModuleIndex);DOREPLIFETIME(ACRPanelDebris,PanelMesh);DOREPLIFETIME(ACRPanelDebris,bTintPanel);DOREPLIFETIME(ACRPanelDebris,PanelColor);DOREPLIFETIME(ACRPanelDebris,PartMass);DOREPLIFETIME(ACRPanelDebris,bStructural);DOREPLIFETIME(ACRPanelDebris,PanelMaterial);
}
void ACRPanelDebris::RefreshPanel()
{
    UStaticMesh* Asset=PanelMesh;
    if(!Asset&&ModuleIndex>=0&&ModuleIndex<UE_ARRAY_COUNT(CRJumpKart::Parts))
    {
        const TCHAR* Name=CRJumpKart::Parts[ModuleIndex].Name;
        Asset=LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/Vehicles/UserJumpKartRefined/Parts/%s.%s"),Name,Name));
    }
    if(!Asset)return;
    CRReadyPhysicsMesh(Asset);
    if(ModuleIndex==CRBonnetResponse::DebrisModule)
    {
        // A cut lid only has a render mesh. Keep PanelMesh as the real
        // original asset for salvage, and centre its physics on a thin box.
        UStaticMesh* Proxy=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
        if(!Proxy)return;
        CRReadyPhysicsMesh(Proxy);
        if(Mesh->GetStaticMesh()!=Proxy)Mesh->SetStaticMesh(Proxy);
        Mesh->SetVisibility(false,false);
        Mesh->SetCastShadow(false);
        if(GetNetMode()!=NM_DedicatedServer)
        {
            const FName Tag(TEXT("CR_FlyingBonnet"));
            auto* Skin=FindComponentByTag<UStaticMeshComponent>(Tag);
            if(!Skin)
            {
                Skin=NewObject<UStaticMeshComponent>(this);
                Skin->ComponentTags.Add(Tag);
                Skin->SetupAttachment(Mesh);
                Skin->SetMobility(EComponentMobility::Movable);
                Skin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Skin->SetCanEverAffectNavigation(false);
                Skin->SetGenerateOverlapEvents(false);
                Skin->SetStaticMesh(Asset);
                const auto Box=Asset->GetBoundingBox();
                const FVector Inverse=FVector::OneVector/CRBonnetResponse::ProxyScale(Box);
                Skin->SetRelativeTransform(FTransform(FQuat::Identity,-Box.GetCenter()*Inverse,Inverse));
                Skin->RegisterComponent();
            }
        }
    }
    else if(Mesh->GetStaticMesh()!=Asset)Mesh->SetStaticMesh(Asset);
    if(PanelMaterial)Mesh->SetMaterial(0,PanelMaterial);
    if(bTintPanel)
    {
        auto* M=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype"));
        auto* Dynamic=Mesh->CreateDynamicMaterialInstance(0,M);if(Dynamic)Dynamic->SetVectorParameterValue(TEXT("Color"),PanelColor);
    }
    Mesh->SetCollisionObjectType(ECC_PhysicsBody);Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
    Mesh->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
    // Movement and collision agree on server and clients after the spawn grace.
    Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    // Movement is already replicated. Emit local floor contacts from Chaos
    // on each audio peer instead of multicasting every bouncing fragment.
    if(GetNetMode()!=NM_DedicatedServer)
    {
        ImpactBank=PanelContactBank(*Asset,ModuleIndex,bStructural);
        Mesh->SetNotifyRigidBodyCollision(true);
    }
    {
        Mesh->SetMassOverrideInKg(NAME_None,ModuleIndex==20?9.f:PartMass,true);
        Mesh->SetLinearDamping(.7f);Mesh->SetAngularDamping(1.2f);Mesh->SetUseCCD(true);
        Mesh->SetSimulatePhysics(true);
    CRDebris::Contacts(Mesh,bStructural||GetGameTimeSinceCreation()>=.65f);
    if(bStructural)
    {
        Tags.AddUnique(TEXT("CR_BridgeDebris"));
        Mesh->SetCollisionResponseToChannel(ECC_WorldDynamic,ECR_Block);
        auto* Physical=NewObject<UPhysicalMaterial>(this);
        Physical->Friction=.65f;Physical->Restitution=.015f;
        Physical->bOverrideRestitutionCombineMode=true;Physical->RestitutionCombineMode=EFrictionCombineMode::Min;
        Mesh->SetPhysMaterialOverride(Physical);Mesh->SetLinearDamping(.12f);Mesh->SetAngularDamping(.8f);
        Mesh->SetMaxDepenetrationVelocity(NAME_None,140.f);
        Mesh->SetPhysicsMaxAngularVelocityInDegrees(180);
    }
    }
}
void ACRPanelDebris::Launch(int32 Module,const FVector& Velocity)
{
    if(!HasAuthority())return;ModuleIndex=Module;RefreshPanel();
    CRDebris::Schedule(this,CRDebris::Lifetime(Mesh->Bounds.BoxExtent.GetMax())+ModuleIndex%7);
    Mesh->SetPhysicsLinearVelocity(Velocity.GetClampedToMaxSize(2600));
    Mesh->SetPhysicsAngularVelocityInDegrees(FVector(60,110,75));ForceNetUpdate();
}

void ACRPanelDebris::LaunchPanel(UStaticMesh* Asset,const FVector& Velocity,bool Tint,FLinearColor Color)
{
    if(!HasAuthority()||!Asset)return;PanelMesh=Asset;bTintPanel=Tint;PanelColor=Color;RefreshPanel();
    CRDebris::Schedule(this,CRDebris::Lifetime(Mesh->Bounds.BoxExtent.GetMax())+GetUniqueID()%11);
    Mesh->SetPhysicsLinearVelocity(Velocity.GetClampedToMaxSize(2600));
    Mesh->SetPhysicsAngularVelocityInDegrees(FVector(60,110,75));ForceNetUpdate();
}

void ACRPanelDebris::NotifyHit(UPrimitiveComponent* MyComp,AActor* Other,UPrimitiveComponent* OtherComp,bool bSelfMoved,
    FVector HitLocation,FVector HitNormal,FVector NormalImpulse,const FHitResult& Hit)
{
    Super::NotifyHit(MyComp,Other,OtherComp,bSelfMoved,HitLocation,HitNormal,NormalImpulse,Hit);
    if(ImpactBank.IsNone()||!IsValid(OtherComp)||MyComp!=Mesh||Hit.bStartPenetrating||
        HitNormal.ContainsNaN()||NormalImpulse.ContainsNaN()||HitLocation.ContainsNaN())return;
    const auto Channel=OtherComp->GetCollisionObjectType();
    if(Channel!=ECC_WorldStatic&&(Channel!=ECC_WorldDynamic||OtherComp->IsSimulatingPhysics()))return;
    const float Now=GetWorld()->GetTimeSeconds();
    const bool Wheel=ImpactBank==TireContactBank;
    if(Now<NextImpactAudio&&(!Wheel||Now<NextRollAudio))return;
    const float Mass=ModuleIndex==20?9.f:FMath::Max(1.f,PartMass);
    const float DeltaV=FMath::Abs(float(NormalImpulse|HitNormal))/Mass;
    if(Wheel)CRDebris::TireRoll(*Mesh,HitLocation,HitNormal,DeltaV,NextRollAudio);
    // Reject weight support and resting chatter, including long frames.
    const float Threshold=FMath::Max(bStructural?105.f:65.f,GetWorld()->GetDeltaSeconds()*1250.f);
    if(DeltaV<Threshold||Now<NextImpactAudio)return;
    const bool Rebound=NextImpactAudio>0.f&&Now<NextImpactAudio+.60f&&DeltaV<380.f;
    NextImpactAudio=Now+(bStructural?.45f:Wheel?.14f:.18f);
    const float Strength=FMath::GetMappedRangeValueClamped(FVector2f(65.f,750.f),FVector2f(.12f,.96f),DeltaV);
    const float Gain=bStructural?.85f:Wheel?.76f:.61f;
    UCRPhysicsAudio::Cue(GetWorld(),HitLocation,ImpactBank,Strength,Gain*(Rebound?.52f:1.f));
}

void ACRPanelDebris::Tick(float Delta)
{
    Super::Tick(Delta);
    if(bStructural||GetGameTimeSinceCreation()>=.65f){CRDebris::Contacts(Mesh,true);SetActorTickEnabled(false);}
}
