#include "CRMovingFleetData.h"
#include "CRGame.h"
#include "CRFleetData.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

void ACRVehicle::CreateImportedVehicleComponent()
{
    ImportedVehicleMesh=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ImportedVehicleMesh"));
    ImportedVehicleMesh->SetupAttachment(VisualRoot);ImportedVehicleMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ImportedVehicleMesh->SetCanEverAffectNavigation(false);ImportedVehicleMesh->SetVisibility(false);
}
void ACRVehicle::RefreshImportedVehicle()
{
    if(CRMovingFleet::IsIntegrated(Kind)){ImportedVehicleMesh->SetVisibility(false);bImportedVehicleLoaded=false;return;}
    const auto* Model=CRFleet::Find(Kind);
    if(Model&&(!bImportedVehicleLoaded||ImportedModelKind!=uint8(Kind)))
    {
        ImportedVehicleMesh->EmptyOverrideMaterials();ImportedMaterials.Reset();
        ImportedVehicleMesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,Model->Path));
        bImportedVehicleLoaded=ImportedVehicleMesh->GetStaticMesh()!=nullptr;ImportedModelKind=uint8(Kind);
        if(bImportedVehicleLoaded)for(int32 i=0;i<ImportedVehicleMesh->GetNumMaterials();++i)ImportedMaterials.Add(ImportedVehicleMesh->CreateAndSetMaterialInstanceDynamic(i));
    }
    const bool Show=Model&&HasImportedVehicleModel();ImportedVehicleMesh->SetVisibility(Show);
    if(!Show)return;
    for(const auto& Part:Parts)Part->SetVisibility(false);
    SetVehicleExtent(Model->Extent);
    for(const auto& Mat:ImportedMaterials)if(Mat)Mat->SetScalarParameterValue(TEXT("Brightness"),Health<=0?.22f:FMath::Lerp(.78f,1.f,Health/MaxHealth()));
}
FVector ACRVehicle::ImportedVehicleContact(int32 Wheel) const
{
    if(HasMechanicalModel())return MechanicalContact(Wheel);
    if(const auto* Model=CRFleet::Find(Kind))return Model->Contacts[FMath::Clamp(Wheel,0,3)];
    return FVector(0,0,-75);
}
