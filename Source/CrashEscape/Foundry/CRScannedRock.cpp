#include "CRScannedRock.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Misc/App.h"
#include "Materials/MaterialInstanceDynamic.h"

FCRScannedRock::FCRScannedRock(EType Kind)
{
    if(!FApp::CanEverRender())return;
    static const TCHAR* Paths[]={
        TEXT("/Game/Fab/Megascans/3D/Red_Sandstone_Cliff_sfEby/High/sfEby_tier_1/StaticMeshes/sfEby_tier_1.sfEby_tier_1"),
        TEXT("/Game/Fab/Megascans/3D/Huge_Nordic_Coastal_Cliff_venrdcgga/High/venrdcgga_tier_1/StaticMeshes/venrdcgga_tier_1.venrdcgga_tier_1"),
        TEXT("/Game/Fab/Megascans/3D/Ice_Cliff_vd5leh0ga/High/vd5leh0ga_tier_1/StaticMeshes/vd5leh0ga_tier_1.vd5leh0ga_tier_1"),
        TEXT("/Game/Fab/Megascans/3D/Snow_Hill_vdbmabvva/High/vdbmabvva_tier_1/StaticMeshes/vdbmabvva_tier_1.vdbmabvva_tier_1"),
        TEXT("/Game/Scene_RoadsideConstruction/Assets/MS/3D/Ind_Con_CableWheel_Wood_L_01/SM_Ind_Con_CableWheel_Wood_L_01"),
        TEXT("/Game/Scene_RoadsideConstruction/Assets/MS/3D/Ind_War_Pallet_Wood_Worn_04/SM_Ind_War_Pallet_Wood_Worn_04"),
        TEXT("/Game/Scene_RoadsideConstruction/Assets/MS/3D/Urb_Roa_Barrel_Plastic_Orange_01/SM_Urb_Roa_Barrel_Plastic_Orange_01")};
    Mesh=LoadObject<UStaticMesh>(nullptr,Paths[static_cast<int>(Kind)]);
}

bool FCRScannedRock::Add(FVector Foot,FVector Axis,FVector Size,double Twist,double Bank)
{
    if(!Mesh)return false;
    const auto Box=Mesh->GetBounds();
    if(Box.BoxExtent.GetMin()<1.)return false;
    const FVector Scale=Size/(Box.BoxExtent*2.);
    const FQuat Rotation=FRotator(0.,Axis.Rotation().Yaw+Twist,Bank).Quaternion();
    const FVector Pivot(Box.Origin.X,Box.Origin.Y,Box.Origin.Z-Box.BoxExtent.Z);
    Instances.Emplace(Rotation,Foot-Rotation.RotateVector(Pivot*Scale),Scale);
    return true;
}

void FCRScannedRock::Install(AActor* Owner,float Range)
{
    if(!Mesh||Instances.IsEmpty())return;
    auto* Batch=NewObject<UInstancedStaticMeshComponent>(Owner,NAME_None,RF_Transient);
    Batch->SetupAttachment(Owner->GetRootComponent());
    Batch->SetMobility(EComponentMobility::Static);
    Batch->SetStaticMesh(Mesh);
    if(Mesh->GetName()==TEXT("sfEby_tier_1"))
    {
        if(auto* Stone=Batch->CreateDynamicMaterialInstance(0))
            Stone->SetVectorParameterValue(TEXT("BaseColor Tint"),FLinearColor(.51f,.42f,.34f));
    }
    Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Batch->SetGenerateOverlapEvents(false);
    Batch->SetCanEverAffectNavigation(false);
    Batch->SetReceivesDecals(false);
    Batch->SetCastShadow(true);
    Batch->SetCullDistances(int32(.86f*Range),int32(Range));
    Batch->AddInstances(Instances,false,false,false);
    Batch->RegisterComponent();
    UE_LOG(LogTemp,Display,TEXT("Course scan %s: %d instances"),*Mesh->GetName(),Instances.Num());
}
