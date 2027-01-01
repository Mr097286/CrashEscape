#include "CRNorwaySpruce.h"
#include "Components/InstancedSkinnedMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"
#if WITH_EDITOR
#include "SkinnedAssetCompiler.h"
#endif

FCRNorwaySpruce::FCRNorwaySpruce(AActor* Owner,bool Snow,bool River)
{
    if(!FApp::CanEverRender()||!USkinnedMeshComponent::ShouldRenderNaniteSkinnedMeshes())return;
    Winter=Snow;IsRift=River;
    UMaterialInterface* Frost=nullptr;
    if(Snow)
    {
        const TCHAR* Path=TEXT("/Game/Foundry/Scenery/M_NorwaySpruceSnow");
        if(!FPackageName::DoesPackageExist(Path))return;
        Frost=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_NorwaySpruceSnow.M_NorwaySpruceSnow"));
        if(!Frost)return;
    }

    const int32 Models=Snow?4:8;
    USkeletalMesh* Meshes[8]={};
#if WITH_EDITOR
    TArray<USkinnedAsset*> Pending;
#endif
    for(int32 I=0;I<Models;++I)
    {
        const FString Kind=I<4?TEXT("Tree_Norway_Spruce"):TEXT("Tree_Hornbeam");
        const FString Stem=Kind+TEXT("_01");
        const FString Asset=Stem+TEXT("_")+FString::Chr(TCHAR('A'+(I%4)));
        const FString Path=TEXT("/Game/Megaplant_Library/")+Kind+TEXT("/")+Stem+TEXT("/")+Asset;
        if(!FPackageName::DoesPackageExist(Path))continue;
        Meshes[I]=LoadObject<USkeletalMesh>(nullptr,*(Path+TEXT(".")+Asset));
#if WITH_EDITOR
        if(Meshes[I])Pending.Add(Meshes[I]);
#endif
    }
#if WITH_EDITOR
    // The Nanite assembly can still be building when the package first loads.
    if(!Pending.IsEmpty())FSkinnedAssetCompilingManager::Get().FinishCompilation(Pending);
#endif
    for(int32 I=0;I<Models;++I)
    {
        auto* Mesh=Meshes[I];
        if(!Mesh)continue;
        const double Height=Mesh->GetBounds().GetBox().Max.Z;
        if(Height<100.)continue;
        const auto& Slots=Mesh->GetMaterials();
        const int32 Foliage=Slots.IndexOfByPredicate([](const FSkeletalMaterial& Slot){
            return Slot.MaterialInterface&&Slot.MaterialInterface->GetName().Contains(TEXT("Spruce_Foliage"));
        });
        if(I<4&&Foliage==INDEX_NONE)continue;
        auto* Batch=NewObject<UInstancedSkinnedMeshComponent>(Owner,NAME_None,RF_Transient);
        Batch->SetupAttachment(Owner->GetRootComponent());
        Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Batch->SetGenerateOverlapEvents(false);
        Batch->SetCanEverAffectNavigation(false);
        Batch->SetSkinnedAssetAndUpdate(Mesh);
        // The conventional LOD is only a trunk. Never displace a complete
        // procedural crown with that fallback if the assembly is unavailable.
        if(!Batch->ShouldNaniteSkin())continue;
        if(Frost)Batch->SetMaterial(Foliage,Frost);
        // These are reference-pose Megaplants. GPU Nanite selects detail
        // per instance, wind comes from the material. No CPU pose is animated.
        Batch->SetMobility(Owner->GetRootComponent()->GetMobility());
        Batch->PrimaryComponentTick.bCanEverTick=false;
        Batch->bPerBoneMotionBlur=false;
        Batch->SetWorldPositionOffsetDisableDistance(Snow?11300:9600);
        Batch->SetCastShadow(true);
        Batch->SetReceivesDecals(false);
        Batch->SetCullDistances(Winter?52000:I<4?34000:26700,Winter?61500:I<4?42000:33500);
        Trees[I].Height=Height;
        Trees[I].Component=Batch;
    }
}

bool FCRNorwaySpruce::Plant(const FVector& Root,double Height,double Seed,double Distance)
{
    // Use the nearest drivable station, not the current camera. The open
    // ice basin has long, unobstructed views into the opposite treeline.
    const bool Basin=Winter&&Root.Y<-9400.;
    const double Range=Basin?31000.:Winter?16400.:IsRift?8550.:13100.;
    if(Height<(Winter?255.:IsRift?305.:260.)||Distance>Range||Distance<1100.+Height*.26)return false;
    const double Mix=FMath::Sin(Seed*2.761+Root.X*.0341+Root.Y*.0157);
    // Preserve the cheap distant layers and stagger the transition by grove.
    const double Core=Basin?31000.:Winter?13100.:IsRift?5550.:8900.;
    const double Fade=FMath::SmoothStep(Core,Range,Distance);
    if(Distance>Height*4.9&&Mix<(IsRift?(Distance>Core?.21:-1.):-1.+1.72*Fade))return false;
    const int32 I=Height<790.+195.*Mix?3:Height<1250.+290.*Mix?2:Mix>.14?0:1;
    auto& Variant=Trees[I];
    if(!Variant.Component)return false;
    const double Scale=Height/Variant.Height;
    const double Slim=FMath::Cos(Seed*6.14+Root.Y*.0021);
    const double Width=Scale*(.98+.114*Slim+.043*Mix);
    Variant.Instances.Emplace(FRotator(0.,FMath::RadiansToDegrees(Seed),0.),
        Root-FVector::UpVector*(.036*Height),FVector(Width,Width,Scale*1.036));
    return true;
}

bool FCRNorwaySpruce::Broadleaf(const FVector& Root,double Height,double Seed,double Distance)
{
    if(Winter||Height<260.||Distance>(IsRift?11200.:13100.)||Distance<1140.+Height*.37)return false;
    const double Mix=FMath::Cos(Seed*1.41+Root.X*.0017+Root.Y*.0036);
    auto& Variant=Trees[Height<850.?(Mix>.12?4:5):(Mix>-.16?6:7)];
    if(!Variant.Component)return false;
    const double Scale=Height/Variant.Height;
    Variant.Instances.Emplace(FRotator(0.,FMath::RadiansToDegrees(Seed),0.),
        Root-FVector::UpVector*(.049*Height),FVector(Scale*(.935+.092*Mix),Scale*(.92-.069*Mix),Scale*1.049));
    return true;
}

void FCRNorwaySpruce::Install()
{
    int32 Count=0,Groups=0,LeafCount=0;
    for(int32 I=0;I<8;++I)
    {
        auto& Variant=Trees[I];
        if(Variant.Instances.IsEmpty())continue;
        // Sector bounds allow frustum and occlusion tests to skip an
        // entire stand. Never rebuild a stand when the camera crosses a cell.
        using FStand=TArray<FTransform>;
        TMap<FIntPoint,FStand> Stands;
        const double CellSize=Winter?23800.:22400.;
        for(const auto& Transform:Variant.Instances)
        {
            const FVector P=Transform.GetTranslation();
            const FIntPoint Cell(FMath::FloorToInt(P.X/CellSize),FMath::FloorToInt(P.Y/CellSize));
            Stands.FindOrAdd(Cell).Add(Transform);
        }
        auto* Source=Variant.Component;
        FStand Fringe;
        auto Submit=[&](const FStand& Set)
        {
            if(Set.IsEmpty())return;
            auto* Batch=Source;
            if(Source->IsRegistered())
            {
                auto* Owner=Source->GetOwner();
                Batch=NewObject<UInstancedSkinnedMeshComponent>(Owner,NAME_None,RF_Transient);
                Batch->SetupAttachment(Owner->GetRootComponent());
                Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Batch->SetGenerateOverlapEvents(false);
                Batch->SetCanEverAffectNavigation(false);
                Batch->SetSkinnedAssetAndUpdate(Source->GetSkinnedAsset());
                for(int32 Slot=0;Slot<Source->GetNumOverrideMaterials();++Slot)
                    if(auto* Override=Source->GetMaterial(Slot))Batch->SetMaterial(Slot,Override);
                Batch->SetMobility(Owner->GetRootComponent()->GetMobility());
                Batch->PrimaryComponentTick.bCanEverTick=false;
                Batch->bPerBoneMotionBlur=false;
                Batch->SetWorldPositionOffsetDisableDistance(Source->GetWorldPositionOffsetDisableDistance());
                Batch->SetCastShadow(true);
                Batch->SetReceivesDecals(false);
                int32 Start=0,End=0;
                Source->GetCullDistances(Start,End);
                Batch->SetCullDistances(Start,End);
            }
            TArray<int32> RestPose;
            RestPose.AddZeroed(Set.Num());
            Batch->AddInstances(Set,RestPose,false);
            Batch->RegisterComponent();
            ++Groups;
        };
        for(const auto& Pair:Stands)
        {
            if(Pair.Value.Num()<28)Fringe.Append(Pair.Value);
            else Submit(Pair.Value);
        }
        Submit(Fringe);
        if(I>=4){LeafCount+=Variant.Instances.Num();continue;}
        Count+=Variant.Instances.Num();
    }
    UE_LOG(LogTemp,Display,TEXT("Course hornbeam: %d trees"),LeafCount);
    UE_LOG(LogTemp,Display,TEXT("Course Norway spruce: %d trees, %d forest sectors"),Count,Groups);
}
