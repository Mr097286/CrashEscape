#include "CRMovingFleetData.h"
#include "CRGame.h"
#include "CRTrapPickupData.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

void ACRVehicle::CreateTrapPickupComponent()
{
    TrapPickupMesh=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TrapPickupMesh"));
    TrapPickupMesh->SetupAttachment(VisualRoot);
    TrapPickupMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    TrapPickupMesh->SetCanEverAffectNavigation(false);TrapPickupMesh->SetVisibility(false);
}

void ACRVehicle::RefreshTrapPickup()
{
    if(CRMovingFleet::IsIntegrated(Kind)){TrapPickupMesh->SetVisibility(false);bTrapPickupLoaded=false;return;}
    if(Kind==ECRVehicleKind::Trap&&!bTrapPickupLoaded)
    {
        TrapPickupMesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Vehicles/TrapPickup/SM_TrapPickup.SM_TrapPickup")));
        bTrapPickupLoaded=TrapPickupMesh->GetStaticMesh()!=nullptr;
        if(bTrapPickupLoaded)TrapPickupMaterial=TrapPickupMesh->CreateAndSetMaterialInstanceDynamic(0);
    }
    const bool Show=HasTrapPickupModel();TrapPickupMesh->SetVisibility(Show);
    if(!Show)return;
    for(const auto& Part:Parts)Part->SetVisibility(false);
    SetVehicleExtent(FVector(210,114,75));
    // Keep the optimized shell intact; this asset has no authored detachable pieces yet.
    if(TrapPickupMaterial)TrapPickupMaterial->SetScalarParameterValue(TEXT("Brightness"),Health<=0?.22f:FMath::Lerp(.78f,1.f,Health/MaxHealth()));
}

FVector ACRVehicle::TrapPickupWheelContact(int32 Wheel) const
{
    if(HasMechanicalModel())return MechanicalContact(Wheel);
    return CRTrapPickup::WheelContacts[FMath::Clamp(Wheel,0,3)];
}
