#include "CRWarmup.h"
#include "Foundry/CRFoundryGameMode.h"
#include "CRBonnetCuts.h"
#include "CRGame.h"
#include "CRPhysicsAudio.h"
#include "CRPolishFX.h"
#include "CRCharacters.h"
#include "CRMonkeyAssets.h"
#include "CRFleetPanelData.h"
#include "CRMovingFleetData.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "MoviePlayer.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"
#include "Misc/App.h"

namespace
{
void AppendCar(TArray<FSoftObjectPath>& Paths,const CRMovingFleet::FModel& Car)
{
    for(int32 Part=0; Part<Car.Count; ++Part)
        if(Car.Parts[Part].Path)Paths.AddUnique(FSoftObjectPath(Car.Parts[Part].Path));
}
}

void UCRWarmup::PrioritizeVehicle(int32 Kind)
{
    if(!FApp::CanEverRender()||IsRunningDedicatedServer()||IsRunningCommandlet()||!CRMovingFleet::IsSelectable(Kind))return;
    const auto* Car=CRMovingFleet::Find(ECRVehicleKind(Kind));
    if(!Car)return;
    PreferredVehicle=Kind;
    TArray<FSoftObjectPath> Parts;
    AppendCar(Parts,*Car);
    // Keep the handle on the game instance, not on the preview actor destroyed by travel.
    // Request full mips only for the chosen car. Other cars use normal distance streaming.
    FTSTicker::GetCoreTicker().RemoveTicker(MipTicker);
    MipTicker.Reset();
    FocusedCar=UAssetManager::GetStreamableManager().RequestAsyncLoad(Parts,FStreamableDelegate(),FStreamableManager::AsyncLoadHighPriority);
    if(!FocusedCar)return;
    // A package can be ready before its static mesh finishes compiling in PIE.
    // Retry just those parts on subsequent ticks; never wait on the render thread.
    MipTicker=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this,[this,Parts=MoveTemp(Parts)](float) mutable
    {
        if(!FocusedCar||FocusedCar->WasCanceled())return false;
        if(!FocusedCar->HasLoadCompleted())return true;
        TSet<UMaterialInterface*> Seen;
        for(int32 I=Parts.Num()-1;I>=0;--I)
        {
            auto* Mesh=Cast<UStaticMesh>(Parts[I].ResolveObject());
            if(Mesh&&Mesh->IsCompiling())continue;
            Parts.RemoveAtSwap(I);
            if(Mesh)
                for(const auto& Slot:Mesh->GetStaticMaterials())
                    if(auto* Material=Slot.MaterialInterface.Get();Material&&!Seen.Contains(Material))
                    {
                        Seen.Add(Material);
                        Material->SetForceMipLevelsToBeResident(false,false,10.f);
                    }
        }
        return !Parts.IsEmpty();
    }),.05f);
}

void UCRWarmup::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);if(IsRunningDedicatedServer()||IsRunningCommandlet())return;
    FCoreUObjectDelegates::PreLoadMap.AddUObject(this,&UCRWarmup::Loading);
    TArray<FSoftObjectPath> Paths;UCRPhysicsAudio::WarmPaths(Paths);UCRPhysicsAudio::FeedbackPaths(Paths);
    Paths.Add(FSoftObjectPath(TEXT("/Game/Vehicles/WheelJoints/SM_Hub.SM_Hub")));
    Paths.Add(FSoftObjectPath(TEXT("/Game/Vehicles/WheelJoints/SM_Link.SM_Link")));
    for(const TCHAR* Family:{TEXT("Slab"),TEXT("Pier")})for(int I=0;I<(FCString::Strcmp(Family,TEXT("Slab"))==0?6:3);++I)
    {
        const FString Name=FString::Printf(TEXT("SM_Bridge%s_%d"),Family,I);
        Paths.Add(FSoftObjectPath(TEXT("/Game/Environment/BridgeFractures/")+Name+TEXT(".")+Name));
    }
    for(const TCHAR* Name:{TEXT("SM_ArenaRubberFrame"),TEXT("SM_ArenaRubberTyre"),TEXT("SM_ArenaRubberPost"),TEXT("SM_ArenaRubberRail")})Paths.Add(FSoftObjectPath(FString::Printf(TEXT("/Game/Environment/ArenaRubber04/%s.%s"),Name,Name)));
    for(const TCHAR* Name:{TEXT("RamBody"),TEXT("RamRhinoIcon"),TEXT("StarCascadeIcon"),TEXT("AmberGravityIcon"),TEXT("EMPFilaments"),TEXT("GravityPressure"),TEXT("GravityDust"),TEXT("GravityVeins"),TEXT("GravityStone"),TEXT("TrapSteel"),TEXT("TrapPlate")})Paths.Add(FSoftObjectPath(FString::Printf(TEXT("/Game/Prototype/Abilities/M_%s.M_%s"),Name,Name)));
    for(const TCHAR* Name:{TEXT("SM_GravityStone"),TEXT("SM_SpringFrame"),TEXT("SM_SpringPlate"),TEXT("MI_TrapSilver")})Paths.Add(FSoftObjectPath(FString::Printf(TEXT("/Game/Prototype/Abilities/%s.%s"),Name,Name)));
    for(const TCHAR* Name:{TEXT("PortalEnter"),TEXT("PortalExit"),TEXT("PortalHum")})Paths.Add(FSoftObjectPath(FString::Printf(TEXT("/Game/Audio/FX/SW_%s.SW_%s"),Name,Name)));
    for(const TCHAR* Name:{TEXT("Asphalt"),TEXT("Dirt"),TEXT("Grass")})Paths.Add(FSoftObjectPath(FString::Printf(TEXT("/Game/Environment/Materials/M_Track%s.M_Track%s"),Name,Name)));
    Paths.Add(FSoftObjectPath(TEXT("/Game/Prototype/Abilities/M_OilSlick.M_OilSlick")));
    Paths.Add(FSoftObjectPath(TEXT("/Game/Prototype/Abilities/M_OilTrail.M_OilTrail")));
    Paths.Add(FSoftObjectPath(TEXT("/Game/Prototype/Runover/M_RunoverDecal.M_RunoverDecal")));
    Paths.Add(FSoftObjectPath(TEXT("/Game/Prototype/Impacts/M_RocketScar.M_RocketScar")));
    auto WarmFade=[&Paths](const FString& Source){const FString Name=TEXT("M_Fade")+Source.Replace(TEXT("/"),TEXT("_")).Replace(TEXT("."),TEXT("_"));Paths.Add(FSoftObjectPath(TEXT("/Game/Prototype/Runover/Fades/")+Name+TEXT(".")+Name));};
    WarmFade(TEXT("/Game/Characters/ClayRunner/M_SelectableRunner.M_SelectableRunner"));
    WarmFade(TEXT("/Game/Characters/ClayRunner/ImportedRun/Material_0.Material_0"));
    for(const TCHAR* Name:{TEXT("Chef"),TEXT("Driver"),TEXT("Mechanic"),TEXT("Pilot"),TEXT("Punk"),TEXT("Racer"),TEXT("Tourist"),TEXT("Welder")})
        WarmFade(FString::Printf(TEXT("/Game/Characters/Humans/%s/M_Character.M_Character"),Name));
    Paths.Add(FSoftObjectPath(TEXT("/Game/Prototype/Meteor/SM_Meteor_Concept.SM_Meteor_Concept")));
    Paths.Add(FSoftObjectPath(TEXT("/Game/Prototype/Meteor/M_MeteorRock.M_MeteorRock")));
    Paths.Add(FSoftObjectPath(TEXT("/Game/Prototype/Meteor/M_MeteorScorch.M_MeteorScorch")));
    for(const TCHAR* Name:{TEXT("MeteorFire"),TEXT("MeteorSmoke")})Paths.Add(FSoftObjectPath(FString::Printf(TEXT("/Game/Prototype/FX/M_FX%s.M_FX%s"),Name,Name)));
    for(const TCHAR* Name:{TEXT("PassBombSoot"),TEXT("PassBombFuse"),TEXT("PhaseBody"),TEXT("PhaseEdge"),TEXT("TyreMud"),TEXT("CombatTelegraph"),TEXT("ShieldLinesBurgundy"),TEXT("ShieldHitBurgundy"),TEXT("FleetShieldLine"),TEXT("FleetShieldFace"),TEXT("DenseSmoke"),TEXT("Portal"),TEXT("HexLines")})Paths.Add(FSoftObjectPath(FString::Printf(TEXT("/Game/Prototype/Abilities/M_%s.M_%s"),Name,Name)));
    for(const TCHAR* Name:{TEXT("Smoke"),TEXT("Dust"),TEXT("Spark"),TEXT("Fire"),TEXT("Water"),TEXT("Skid"),TEXT("Electric")})Paths.Add(FSoftObjectPath(FString::Printf(TEXT("/Game/Prototype/FX/M_FX%s.M_FX%s"),Name,Name)));
    for(const TCHAR* Name:{TEXT("Explosion"),TEXT("Impact"),TEXT("Landing"),TEXT("RocketLaunch"),TEXT("Boost"),TEXT("Shield"),TEXT("Magnet"),TEXT("Arm"),TEXT("TyreSkid")})Paths.Add(FSoftObjectPath(FString::Printf(TEXT("/Game/Audio/FX/SW_%s.SW_%s"),Name,Name)));
    for(const TCHAR* Name:{TEXT("ImpactMetal"),TEXT("ImpactRubber"),TEXT("ImpactConcrete"),TEXT("ImpactWood"),TEXT("PhaseReturn")})Paths.Add(FSoftObjectPath(FString::Printf(TEXT("/Game/Audio/FX/SW_%s.SW_%s"),Name,Name)));
    for(int32 i=0;i<CRCharacters::ModelCount;++i)
    {
        const int32 Index=CRCharacters::ModelSelection(i);const FString Folder=CRCharacters::GameplayAssetFolder(Index);
        Paths.Add(CRCharacters::SkeletalMeshPath(Index));
        Paths.Add(FSoftObjectPath(Folder+TEXT("/BS_Locomotion.BS_Locomotion")));
        Paths.Add(FSoftObjectPath(Folder+TEXT("/A_Idle.A_Idle")));
    }
    // Collision panels must be resident before the first impact, including
    // their material and texture dependencies. Retain handles for the match.
    for(const auto& Car:CRMovingFleet::ActiveModels)if(const auto* Model=CRFleetPanels::Find(Car.Kind))
        for(const auto& Part:Model->Parts)if(Part.Path)Paths.Add(FSoftObjectPath(Part.Path));
    Paths.Add(FSoftObjectPath(TEXT("/Engine/BasicShapes/Cone.Cone")));
    Paths.Add(FSoftObjectPath(TEXT("/Game/Audio/FX/SA_Portal.SA_Portal")));
    Paths.Add(FSoftObjectPath(TEXT("/Game/Audio/FX/SW_Engine.SW_Engine")));
    Paths.Add(FSoftObjectPath(TEXT("/Game/Characters/ManiacMonkey/SK_Monkey.SK_Monkey")));
    Paths.Add(FSoftObjectPath(TEXT("/Game/Characters/ManiacMonkey/BS_Locomotion.BS_Locomotion")));
    Paths.Add(FSoftObjectPath(TEXT("/Game/Characters/ManiacMonkey/A_Attack.A_Attack")));
    for(const TCHAR* Path:{CRMonkeyAssets::Mesh,CRMonkeyAssets::HoodStrike,CRMonkeyAssets::RoofStrike})
        Paths.Add(FSoftObjectPath(Path));
    Paths.Add(FSoftObjectPath(TEXT("/Game/Prototype/Abilities/M_RamConceptSphere.M_RamConceptSphere")));
    Paths.Add(FSoftObjectPath(TEXT("/Game/Prototype/Abilities/M_RamConceptUI.M_RamConceptUI")));
    Paths.Add(FSoftObjectPath(TEXT("/Game/Prototype/Abilities/M_SoftFX.M_SoftFX")));
    Paths.Add(FSoftObjectPath(TEXT("/Game/Prototype/Abilities/SM_PickupShell.SM_PickupShell")));
    Paths.Add(FSoftObjectPath(TEXT("/Game/Prototype/Abilities/SM_ShieldHex.SM_ShieldHex")));
    Paths.Add(FSoftObjectPath(TEXT("/Game/Prototype/Selected/Abilities/M_AmberGravityIcon.M_AmberGravityIcon")));
    Paths.Add(FSoftObjectPath(TEXT("/Game/Prototype/Selected/Abilities/M_OilDrop.M_OilDrop")));
    Paths.Add(FSoftObjectPath(TEXT("/Game/Prototype/Selected/Abilities/M_StarCascadeIcon.M_StarCascadeIcon")));
    Paths.Add(FSoftObjectPath(TEXT("/Game/Prototype/Abilities/M_MagnetPickup.M_MagnetPickup")));
    Paths.Add(FSoftObjectPath(TEXT("/Game/Prototype/Selected/M_PickupBurgundy.M_PickupBurgundy")));
    Paths.Add(FSoftObjectPath(TEXT("/Game/Prototype/Selected/M_PickupIcon.M_PickupIcon")));
    // Resolve package existence in small batches after the first frame. Avoid a
    // synchronous directory walk before Slate can draw the main menu.
    if(FApp::CanEverRender())
    {
        int32 Selected=int32(ECRVehicleKind::Muscle);
        GConfig->GetInt(TEXT("CrashEscape.Menu"),TEXT("Vehicle"),Selected,GGameUserSettingsIni);
        if(!CRMovingFleet::IsSelectable(Selected))Selected=int32(ECRVehicleKind::Muscle);
        if(const auto* Saved=CRMovingFleet::Find(ECRVehicleKind(Selected)))AppendCar(Pending,*Saved);
        // Start body materials first, then the wheels and attachments.
        for(const auto& Car:CRMovingFleet::ActiveModels)Pending.AddUnique(FSoftObjectPath(Car.Parts[0].Path));
        for(const auto& Car:CRMovingFleet::ActiveModels)AppendCar(Pending,Car);
    }
    FleetEnd=Pending.Num();
    for(const auto& Path:Paths)Pending.AddUnique(Path);
    // Keep split shells out of the first menu batch. They share the original
    // materials and can stream in after the selected cars and their paint.
    for(const auto& Cut:CRBonnetCuts::Fleet)for(bool Lid:{true,false})
    {
        const FString Name=Cut.Asset(Lid);
        Pending.AddUnique(FSoftObjectPath(Name+TEXT(".")+FPackageName::GetShortName(Name)));
    }
    // Queueing the entire library during game-instance creation lets the first
    // synchronous actor/material load flush all queued packages before any UI frame.
    Ticker=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this,&UCRWarmup::TickWarmup),.05f);
    // Do not preload the UWorld here. Finalizing its procedural components
    // stalls the menu game thread even with RequestAsyncLoad. Map travel has
    // its own loading screen. Only reusable assets are warmed here.
}
bool UCRWarmup::TickWarmup(float Delta)
{
    auto* World=GetWorld();
    if(!World||!World->HasBegunPlay()||World->GetTimeSeconds()<.10f)return true;
    const auto* State=World->GetGameState<ACRGameState>();
    if(!State)return true;
    // A race has already created its selected grid and course. Do not
    // stream the rest of the garage and unrelated arenas over the countdown.
    // Keep existing handles and resume at the same entry on returning to menu.
    if(World->GetAuthGameMode<ACRFoundryGameMode>())return true;
    if(Assets.Num()&&Assets.Last()&&!Assets.Last()->HasLoadCompleted()&&!Assets.Last()->WasCanceled())return true;
    if(NextAsset>=Pending.Num())
    {
        return false;
    }
    const bool Fleet=NextAsset<FleetEnd;
    TArray<FSoftObjectPath> Batch;
    const int32 Until=FMath::Min(NextAsset+(Fleet?4:8),Fleet?FleetEnd:Pending.Num());
    while(NextAsset<Until)
    {
        const auto& Path=Pending[NextAsset++];
        // Even resident fleet objects need a handle to survive the map switch.
        if((Fleet||!Path.ResolveObject())&&FPackageName::DoesPackageExist(Path.GetLongPackageName()))Batch.Add(Path);
    }
    if(!Batch.IsEmpty())Assets.Add(UAssetManager::GetStreamableManager().RequestAsyncLoad(Batch));
    return true;
}
void UCRWarmup::PrepareMatch()
{
    // Never synchronously drain the optional library on a fast Start click.
    // The game instance keeps its existing handles and continues small batches.
    const double Started=FPlatformTime::Seconds();
    if(PreferredVehicle==INDEX_NONE)
    {
        int32 Selected=int32(ECRVehicleKind::Muscle);
        GConfig->GetInt(TEXT("CrashEscape.Menu"),TEXT("Vehicle"),Selected,GGameUserSettingsIni);
        PrioritizeVehicle(Selected);
    }
    if(auto* World=GetWorld())
    {
        if(auto* Audio=World->GetSubsystem<UCRPhysicsAudio>())Audio->Prepare();
        ACRPolishFX::Get(World);
    }
    UE_LOG(LogTemp,Display,TEXT("CR_MATCH_WARMUP assets=%d seconds=%.3f queued=%d selected=%d"),NextAsset,FPlatformTime::Seconds()-Started,Pending.Num()-NextAsset,PreferredVehicle);
}
void UCRWarmup::Loading(const FString& Map)
{
    if(!IsMoviePlayerEnabled()||IsRunningDedicatedServer())return;
    FLoadingScreenAttributes Screen;Screen.bAutoCompleteWhenLoadingCompletes=true;Screen.MinimumLoadingScreenDisplayTime=.1;
    Screen.WidgetLoadingScreen=SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(.018,.025,.032)).HAlign(HAlign_Center).VAlign(VAlign_Center)
        [SNew(STextBlock).Text(FText::FromString(TEXT("CRASH ESCAPE\nПодготовка арены…"))).Font(FCoreStyle::GetDefaultFontStyle("Bold",28)).ColorAndOpacity(FLinearColor(.95,.68,.22)).Justification(ETextJustify::Center)];
    GetMoviePlayer()->SetupLoadingScreen(Screen);
}
void UCRWarmup::Deinitialize()
{
    FCoreUObjectDelegates::PreLoadMap.RemoveAll(this);FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
    FTSTicker::GetCoreTicker().RemoveTicker(MipTicker);
    if(FocusedCar)FocusedCar->CancelHandle();
    FocusedCar.Reset();
    for(auto& Handle:Assets)if(Handle)Handle->CancelHandle();Assets.Reset();Pending.Reset();Super::Deinitialize();
}
