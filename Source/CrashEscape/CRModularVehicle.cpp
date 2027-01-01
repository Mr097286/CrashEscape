#include "CRMovingFleetData.h"
#include "CRPanelDebris.h"
#include "CRGame.h"
#include "CRJumpKartData.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
    // Keep the cabin and painted shell intact; only mechanically plausible bolt-on parts detach.
    constexpr int32 TrimIndices[]={10,11,12,16}; // Front/rear bumper and mirrors.
    constexpr uint32 WheelMask=(1u<<2)|(1u<<3)|(1u<<4)|(1u<<5);
    constexpr uint32 DetachableMask=WheelMask|(1u<<10)|(1u<<11)|(1u<<12)|(1u<<16);
}

void ACRVehicle::CreateJumpKartComponents()
{
    JumpKartChassis=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("JumpKartChassis"));
    JumpKartChassis->SetupAttachment(VisualRoot);
    JumpKartChassis->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    JumpKartChassis->SetCanEverAffectNavigation(false);JumpKartChassis->SetVisibility(false);
    for(const auto& Definition:CRJumpKart::Parts)
    {
        auto* Part=CreateDefaultSubobject<UStaticMeshComponent>(Definition.Name);
        Part->SetupAttachment(VisualRoot);Part->SetRelativeLocation(Definition.Offset);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);Part->SetCanEverAffectNavigation(false);
        Part->SetVisibility(false);JumpKartParts.Add(Part);
    }
    // The generated tyres differ slightly in radius; seat all four on the same plane.
    for(int32 Index:CRJumpKart::WheelIndices)
    {
        FVector Offset=CRJumpKart::Parts[Index].Offset;
        Offset.Z=-75.f-CRJumpKart::Parts[Index].MinZ;
        JumpKartParts[Index]->SetRelativeLocation(Offset);
    }
}

void ACRVehicle::RefreshJumpKart()
{
    if(CRMovingFleet::IsIntegrated(Kind)){JumpKartChassis->SetVisibility(false);for(auto P:JumpKartParts)P->SetVisibility(false);bJumpKartLoaded=false;return;}
    if(!DetachedModules)SpawnedModuleDebris=0;
    if(Kind==ECRVehicleKind::Jumper&&!bJumpKartLoaded)
    {
        bool Loaded=true;
        for(int32 i=0;i<JumpKartParts.Num();++i)
        {
            auto* Part=JumpKartParts[i].Get();
            if(!Part->GetStaticMesh())
            {
                const TCHAR* Name=CRJumpKart::Parts[i].Name;
                Part->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/Vehicles/UserJumpKartRefined/Parts/%s.%s"),Name,Name)));
            }
            Loaded&=Part->GetStaticMesh()!=nullptr;
        }
        JumpKartChassis->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Vehicles/UserJumpKartRefined/Parts/UK_Chassis.UK_Chassis")));
        bJumpKartLoaded=Loaded&&JumpKartChassis->GetStaticMesh()!=nullptr;
    }
    const bool Show=HasJumpKartModel();
    if(Show)
    {
        for(const auto& Part:Parts)Part->SetVisibility(false);
        SetVehicleExtent(FVector(210,150,75));
    }
    for(int32 i=0;i<JumpKartParts.Num();++i)
        JumpKartParts[i]->SetVisibility(Show&&!(DetachedModules&(1u<<i)));
    JumpKartChassis->SetVisibility(Show);
    if(Show)RefreshPanelDamage();
    if(Show&&Health<=0)
    {
        const auto Bounds=JumpKartChassis->GetStaticMesh()->GetBounds();
        float Bottom=Bounds.Origin.Z-Bounds.BoxExtent.Z;
        for(int32 i=0;i<JumpKartParts.Num();++i)if(JumpKartParts[i]->IsVisible())
            Bottom=FMath::Min(Bottom,float(CRJumpKart::Parts[i].Offset.Z+CRJumpKart::Parts[i].MinZ));
        VisualRoot->SetRelativeRotation(FRotator::ZeroRotator);
        VisualRoot->SetRelativeLocation(FVector(0,0,-(UsesRigidBody()?Collision->GetScaledBoxExtent().Z:WheelBottom())-Bottom+1.f));
    }
}

void ACRVehicle::DamageJumpKartModules(float Amount,TOptional<FVector> ImpactPoint)
{
    uint32 Target=DetachedModules;
    const uint8 Stage=uint8(FMath::Max(int32(ImpactCount),FMath::FloorToInt((1.f-Health/MaxHealth())*6.f)));
    if(Health<=0)Target|=DetachableMask;
    else if(Stage>LastDamageStage)
    {
        const FVector LocalHit=ImpactPoint.IsSet()?GetActorTransform().InverseTransformPosition(ImpactPoint.GetValue()):FVector(230,0,40);
        auto Nearest=[&](const int32* Indices,int32 Count)
        {
            int32 Best=INDEX_NONE;double Distance=DBL_MAX;
            for(int32 i=0;i<Count;++i)
            {
                const int32 Index=Indices[i];if(Target&(1u<<Index))continue;
                const double D=FVector::DistSquared2D(CRJumpKart::Parts[Index].Offset,LocalHit);
                if(D<Distance){Distance=D;Best=Index;}
            }
            return Best;
        };
        // Small parts first; major parts only after several hits or substantial accumulated wear.
        const bool MajorHit=Stage>=7&&Health<MaxHealth()*(MissingKartWheels()==0?.25f:.12f)&&MissingKartWheels()<2;
        // Body panels use their own accumulated, location-specific wear in DamagePanels.
        // Keep at least two wheels while the car is driveable.
        if(MajorHit)
        {
            const int32 Wheel=Nearest(CRJumpKart::WheelIndices,UE_ARRAY_COUNT(CRJumpKart::WheelIndices));
            if(Wheel!=INDEX_NONE)Target|=1u<<Wheel;
        }
    }
    LastDamageStage=Stage;const uint32 New=Target&~DetachedModules;
    if(New)
    {
        DetachedModules=Target;
        BreakJumpKartModules(New,Driver?Driver->GetVelocity():GetVelocity());
        UE_LOG(LogTemp,Display,TEXT("CR_KART_DAMAGE health=%.1f detached=%u new=%u"),Health,DetachedModules,New);
    }
}

void ACRVehicle::BreakJumpKartModules_Implementation(uint32 Mask,FVector_NetQuantize Velocity)
{
    DetachedModules|=Mask;RefreshJumpKart();
    Mask&=DetachableMask&~SpawnedModuleDebris;SpawnedModuleDebris|=Mask;
    if(!HasAuthority())return;
    bool CueSent=false;
    for(int32 i=0;i<JumpKartParts.Num();++i)
    {
        if(!(Mask&(1u<<i)))continue;
        auto* Source=JumpKartParts[i].Get();if(!Source->GetStaticMesh())continue;
        if(!CueSent&&Health>0){PanelTearFeedback(Source->GetComponentLocation());CueSent=true;}
        FActorSpawnParameters Spawn;Spawn.Owner=this;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Debris=GetWorld()->SpawnActor<ACRPanelDebris>(Source->GetComponentLocation(),Source->GetComponentRotation(),Spawn);if(!Debris)continue;
        Debris->Tags.Add(TEXT("CR_KartDebris"));Debris->SetActorScale3D(Source->GetComponentScale());
        const bool Wheel=(WheelMask&(1u<<i))!=0;Debris->PartMass=Wheel?16.f:6.f;
        FVector Outward=(Source->GetComponentLocation()-GetActorLocation()).GetSafeNormal2D();
        if(Wheel)Outward=GetActorRightVector()*(CRJumpKart::Parts[i].Offset.Y>0?1.f:-1.f);
        Debris->Launch(i,FVector(Velocity)*.75f+Outward*(Wheel?220.f:120.f)+FVector(0,0,Wheel?60.f:100.f));
        Debris->Mesh->SetPhysicsAngularVelocityInDegrees(Wheel?GetActorRightVector()*FMath::Clamp(float(Velocity.Size2D())*1.1f,180.f,900.f):FMath::VRand()*120);
        Source->SetVisibility(false);
    }
}

FVector ACRVehicle::JumpKartWheelContact(int32 Wheel) const
{
    const int32 Index=CRJumpKart::WheelIndices[Wheel];
    const FVector Offset=CRJumpKart::Parts[Index].Offset;
    return FVector(Offset.X,Offset.Y,-75.f);
}

int32 ACRVehicle::MissingKartWheels() const
{
    int32 Count=0;for(int32 Index:CRJumpKart::WheelIndices)Count+=(DetachedModules&(1u<<Index))!=0;
    return Count;
}

FRotator ACRVehicle::KartDamageLean() const
{
    if(!HasJumpKartModel())return FRotator::ZeroRotator;
    float Pitch=0,Roll=0;
    for(int32 Index:CRJumpKart::WheelIndices)if(DetachedModules&(1u<<Index))
    {
        const FVector P=CRJumpKart::Parts[Index].Offset;
        Pitch+=P.X>0?-2.5f:2.5f;Roll+=P.Y>0?3.5f:-3.5f;
    }
    return FRotator(Pitch,0,Roll);
}

void ACRVehicle::AnimateJumpKart(float Delta)
{
    if(!HasJumpKartModel())return;
    const float Speed=FVector::DotProduct(UsesRigidBody()?GetVelocity():(Driver?Driver->GetVelocity():GetVelocity()),GetActorForwardVector());
    JumpKartWheelAngle=FMath::Fmod(JumpKartWheelAngle-Speed*Delta/52.f*180.f/PI,360.f);
    for(int32 Index:CRJumpKart::WheelIndices)if(!(DetachedModules&(1u<<Index)))
        JumpKartParts[Index]->SetRelativeRotation(FRotator(JumpKartWheelAngle*52.f/FMath::Max(1.f,-CRJumpKart::Parts[Index].MinZ),CRJumpKart::Parts[Index].Offset.X>0?FrontSteerAngle:0,0));
}
