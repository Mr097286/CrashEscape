#include "CRDestructibleProp.h"
#include "CRTrackProp.h"
#include "CRPersistentDebris.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "PhysicsEngine/BodySetup.h"

namespace
{
UStaticMesh* FenceMesh(const TCHAR* Name)
{
    auto* M=LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/Environment/ArenaRubber04/%s.%s"),Name,Name));
    if(M)if(auto* Body=M->GetBodySetup())Body->CreatePhysicsMeshes();
    return M;
}
}
void ACRDestructibleProp::RebuildRubberFence()
{
    const bool Broken=DamageStage>=3;Stump->SetVisibility(false);
    IntactMesh=FenceMesh(TEXT("SM_ArenaRubberFrame"));Mesh->SetStaticMesh(IntactMesh);Mesh->EmptyOverrideMaterials();
    Mesh->SetVisibility(!Broken);Mesh->SetCollisionEnabled(Broken?ECollisionEnabled::NoCollision:ECollisionEnabled::QueryAndPhysics);
    Mesh->SetCollisionObjectType(ECC_WorldStatic);Mesh->SetCollisionResponseToAllChannels(ECR_Block);Mesh->SetCollisionResponseToChannel(ECC_GameTraceChannel2,ECR_Ignore);
    RubberTyres->ClearInstances();RubberTyres->SetStaticMesh(FenceMesh(TEXT("SM_ArenaRubberTyre")));RubberTyres->SetVisibility(!Broken);
    RubberTyres->SetAbsolute(false,false,true);RubberTyres->SetRelativeScale3D(FVector::OneVector);RubberTyres->UpdateComponentToWorld();
    RubberTyres->SetCollisionEnabled(Broken?ECollisionEnabled::NoCollision:ECollisionEnabled::QueryAndPhysics);
    RubberTyres->SetCollisionObjectType(ECC_WorldStatic);RubberTyres->SetCollisionResponseToAllChannels(ECR_Block);RubberTyres->SetCollisionResponseToChannel(ECC_GameTraceChannel2,ECR_Ignore);
    if(Broken)return;
    if(auto* PM=LoadObject<UPhysicalMaterial>(nullptr,TEXT("/Game/Environment/TrackProps/PM_Rubber.PM_Rubber")))RubberTyres->SetPhysMaterialOverride(PM);
    const FVector S=GetActorScale3D().GetAbs().ComponentMax(FVector(.01));
    const float Span=380.f*S.X,Radius=61.f;
    const int Count=FMath::Clamp(FMath::FloorToInt((Span-28)/(Radius*2+5)),2,10);
    const float Step=(Span-30-Radius*2)/FMath::Max(1,Count-1);
    // Cancel nonuniform legacy fence scale on tyres. The frame follows the
    // authored span, but each tyre retains its round cross-section.
    for(int I=0;I<Count;++I)
    {
        FVector Base=GetActorTransform().TransformPosition(FVector((I-(Count-1)*.5f)*Step/S.X,0,0));FVector Normal=GetActorUpVector();
        FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(RubberFenceFooting),false,this);
        if(GetWorld()->LineTraceSingleByObjectType(H,Base+FVector(0,0,35),Base-FVector(0,0,160),FCollisionObjectQueryParams(ECC_WorldStatic),Q)&&H.ImpactNormal.Z>.65f)
        {Base=H.ImpactPoint;Normal=H.ImpactNormal;}
        for(int J=0;J<2;++J)
        {
            const FVector Local=RubberTyres->GetComponentTransform().InverseTransformPosition(Base+Normal*(28.7f+J*56.5f));
            const FQuat R=RubberTyres->GetComponentQuat().Inverse()*FRotationMatrix::MakeFromZ(Normal).ToQuat()*FRotator(0,I*19+J*31,0).Quaternion();
            RubberTyres->AddInstance(FTransform(R,Local,FVector::OneVector));
        }
    }
}
void ACRDestructibleProp::ReleaseRubberFence(const FVector& Incoming)
{
    if(!HasAuthority())return;
    TArray<FTransform> Poses;
    for(int I=0;I<RubberTyres->GetInstanceCount();++I){FTransform T;if(RubberTyres->GetInstanceTransform(I,T,true))Poses.Add(T);}
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);RubberTyres->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    int Count=0;for(TActorIterator<ACRTrackProp> It(GetWorld());It;++It)if(It->ActorHasTag(TEXT("CR_RubberFenceDebris")))++Count;
    auto Spawn=[&](UStaticMesh* Shape,const FTransform& T,bool Rubber,float Mass)
    {
        if(!Shape||Count>=96)return; // Bound active rigid bodies during a chain explosion.
        auto* P=GetWorld()->SpawnActorDeferred<ACRTrackProp>(ACRTrackProp::StaticClass(),T,this,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if(!P)return;
        P->PropMesh=Shape;P->bRubber=Rubber;P->MassKg=Mass;P->Tags.Add(TEXT("CR_RubberFenceDebris"));P->FinishSpawning(T);
        P->Body->SetCollisionResponseToChannel(ECC_Pawn,ECR_Ignore);P->Body->SetMaxDepenetrationVelocity(NAME_None,120);
        P->Body->SetPhysicsLinearVelocity(Incoming*(Rubber?.27f:.20f)+FVector(0,0,Rubber?65:40));
        const FVector Axis=FVector::CrossProduct(FVector::UpVector,Incoming.GetSafeNormal2D());
        P->Body->SetPhysicsAngularVelocityInRadians(Axis*(Rubber?1.5f:.6f));
        CRDebris::Schedule(P,Rubber?75.f:55.f);++Count;
    };
    for(const auto& T:Poses)Spawn(RubberTyres->GetStaticMesh(),T,true,36);
    const FTransform Actor=GetActorTransform();
    for(float X:{-190.f,190.f})Spawn(FenceMesh(TEXT("SM_ArenaRubberPost")),FTransform(GetActorQuat(),Actor.TransformPosition(FVector(X,0,0)),GetActorScale3D()),false,48);
    Spawn(FenceMesh(TEXT("SM_ArenaRubberRail")),FTransform(GetActorQuat(),Actor.TransformPosition(FVector(0,0,134)),FVector(GetActorScale3D().X,1,1)),false,28);
}
