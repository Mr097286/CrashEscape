#include "CRFoundryProgress.h"
#include "../CRGame.h"
#include "../CRMovingFleetData.h"
#include "../CRVehicleStyles.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "../CRGameplayExperiments.h"
#include "../CRPassBomb.h"
#include "Components/BoxComponent.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#endif

namespace CRFoundryProgress
{
namespace
{
    constexpr TCHAR Section[]=TEXT("CrashEscape.Foundry");
    constexpr int32 MaxBalance=10000000;
#if WITH_DEV_AUTOMATION_TESTS
    static FString TestFile;
#endif
    const FString& CollectionFile()
    {
#if WITH_DEV_AUTOMATION_TESTS
        if(!TestFile.IsEmpty())return TestFile;
#endif
        return GGameUserSettingsIni;
    }
    int32 Read(const TCHAR* Key,int32 Default=0)
    {
        int32 Value=Default;
        if(GConfig)GConfig->GetInt(Section,Key,Value,CollectionFile());
        return Value;
    }
    void Write(const TCHAR* Key,int32 Value)
    {
        GConfig->SetInt(Section,Key,Value,CollectionFile());
    }
    void Commit()
    {
        GConfig->Flush(false,CollectionFile());
    }
    FString OwnedCar(int32 Kind){return FString::Printf(TEXT("Vehicle%d"),Kind);}
    FString OwnedStyle(int32 Kind,int32 Id){return FString::Printf(TEXT("Paint%d_%d"),Kind,Id);}
    FString ActiveStyle(int32 Kind){return FString::Printf(TEXT("Equipped%d"),Kind);}
}

int32 Balance()
{
    return FMath::Clamp(Read(TEXT("Points")),0,MaxBalance);
}
void Award(int32 Points)
{
    if(!GConfig||Points<=0)return;
    const int32 Current=Balance();
    Write(TEXT("Points"),Current+FMath::Min(Points,MaxBalance-Current));
    Commit();
}

int32 Price(int32 Kind)
{
    if(!CRMovingFleet::IsSelectable(Kind))return INDEX_NONE;
    switch(ECRVehicleKind(Kind))
    {
        case ECRVehicleKind::Hornet: return 300;
        case ECRVehicleKind::Ricochet: return 350;
        case ECRVehicleKind::Klyk: return 400;
        case ECRVehicleKind::Kometa: return 450;
        case ECRVehicleKind::Virazh: return 500;
        case ECRVehicleKind::Forsazh: return 550;
        case ECRVehicleKind::BlackOrangeMuscle: return 600;
        case ECRVehicleKind::BlackOrangeMuscle43: return 650;
        case ECRVehicleKind::MirageCar: return 750;
        default: return 0;
    }
}

bool Unlocked(int32 Kind)
{
    const int32 Cost=Price(Kind);
    return Cost==0||(Cost>0&&Read(*OwnedCar(Kind))==1);
}
bool Purchase(int32 Kind)
{
    const int32 Cost=Price(Kind),Current=Balance();
    if(!GConfig||Cost<=0||Unlocked(Kind)||Current<Cost)return false;
    Write(TEXT("Points"),Current-Cost);
    Write(*OwnedCar(Kind),1);
    Commit();
    return true;
}
void SaveSelection(int32 Kind)
{
    if(!GConfig||!Unlocked(Kind))return;
    Write(TEXT("Selection"),Kind);
    Commit();
}
int32 Selection()
{
    int32 Kind=Read(TEXT("Selection"),INDEX_NONE);
    if(Unlocked(Kind))return Kind;
    if(GConfig)GConfig->GetInt(TEXT("CrashEscape.Menu"),TEXT("Vehicle"),Kind,GGameUserSettingsIni);
    return Unlocked(Kind)?Kind:int32(ECRVehicleKind::Tesak);
}

int32 StylePrice(int32 Id)
{
    return Id<3?0:Id<=4?100:Id<=6?150:200;
}
bool OwnsStyle(int32 Kind,int32 Id)
{
    if(!Unlocked(Kind)||!CRVehicleStyles::Supports(Kind)||!CRVehicleStyles::IsValid(Kind,Id))return false;
    return StylePrice(Id)==0||Read(*OwnedStyle(Kind,Id))==1;
}
int32 Style(int32 Kind)
{
    const int32 Id=Read(*ActiveStyle(Kind));
    return OwnsStyle(Kind,Id)?Id:0;
}
bool EquipStyle(int32 Kind,int32 Id)
{
    if(!GConfig||!Unlocked(Kind)||!CRVehicleStyles::Supports(Kind)||!CRVehicleStyles::IsValid(Kind,Id))return false;
    if(!OwnsStyle(Kind,Id))
    {
        const int32 Cost=StylePrice(Id),Current=Balance();
        if(Cost<=0||Current<Cost)return false;
        Write(*OwnedStyle(Kind,Id),1);
        Write(TEXT("Points"),Current-Cost);
    }
    Write(*ActiveStyle(Kind),Id);
    Commit();
    return true;
}

void ConfigureMaterial(UMaterialInstanceDynamic& Material,int32 Kind,int32 Id,bool bWheel,bool bRear)
{
    Material.SetScalarParameterValue(TEXT("Skin"),Id);
    Material.SetScalarParameterValue(TEXT("Wheel"),bWheel?1.f:0.f);
    if(Kind==int32(ECRVehicleKind::Klyk))Material.SetScalarParameterValue(TEXT("RearAxle"),bRear?1.f:0.f);
    if(Kind==int32(ECRVehicleKind::Muscle))return;
    const auto& Paint=CRVehicleStyles::Get(Kind,Id);
    Material.SetVectorParameterValue(TEXT("PaintColor"),FLinearColor(Paint.Paint));
    Material.SetVectorParameterValue(TEXT("AccentColor"),FLinearColor(Paint.Accent));
    Material.SetVectorParameterValue(TEXT("DetailColor"),FLinearColor(Paint.Trim));
    Material.SetVectorParameterValue(TEXT("RimColor"),FLinearColor(Paint.Rim));
}
void ApplyStyle(ACRVehicle* Car)
{
    if(!IsValid(Car))return;
    const int32 Kind=int32(Car->Kind);
    int32 Id=Style(Kind);
#if !UE_BUILD_SHIPPING
    int32 Display=0;
    if(FParse::Param(FCommandLine::Get(),TEXT("CRFoundryQA")) &&
       FParse::Value(FCommandLine::Get(),TEXT("CRFoundryPaint="),Display) &&
       CRVehicleStyles::Supports(Kind) && CRVehicleStyles::IsValid(Kind,Display))Id=Display;
#endif
    if(Id==0)return;
    auto* Parent=LoadObject<UMaterialInterface>(nullptr,*CRVehicleStyles::MaterialPath(Kind));
    if(!Parent)return;
    // Leave interiors, glass and damage-only materials intact. The original slot
    // remains the eligibility test even after a repair has reinstated the mesh.
    auto Apply=[&](UStaticMeshComponent* Piece,bool bWheel,bool bRear)
    {
        if(!Piece||!Piece->GetStaticMesh())return;
        const UStaticMesh* Mesh=Piece->GetStaticMesh();
        for(int32 Slot=0;Slot<Mesh->GetStaticMaterials().Num();++Slot)
        {
            auto* Original=Mesh->GetMaterial(Slot);
            if(!Original||!CRVehicleStyles::IsOriginalMaterial(Kind,Original->GetPathName()))continue;
            auto* Mat=Cast<UMaterialInstanceDynamic>(Piece->GetMaterial(Slot));
            if(!Mat||Mat->Parent!=Parent)
            {
                Mat=UMaterialInstanceDynamic::Create(Parent,Piece);
                Piece->SetMaterial(Slot,Mat);
            }
            ConfigureMaterial(*Mat,Kind,Id,bWheel,bRear);
        }
    };
    if(const auto* Model=CRMovingFleet::Find(Car->Kind))
    {
        for(int32 I=0;I<Model->Count&&Car->MechanicalParts.IsValidIndex(I);++I)
        {
            const bool bWheel=Model->Parts[I].Type==2;
            Apply(Car->MechanicalParts[I],bWheel,bWheel&&Model->Parts[I].Offset.X<0.);
        }
    }
    for(const auto& Panel:Car->FleetPanels)Apply(Panel,false,false);
}
}

#if WITH_DEV_AUTOMATION_TESTS
namespace CRRaceService {bool Mend(ACRVehicle& V);}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFoundryFinishTest,"CrashEscape.Foundry.PanelLivery",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFoundryFinishTest::RunTest(const FString&)
{
    using namespace CRFoundryProgress;
    const auto Temp=FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(),TEXT("FleetPaint-"),TEXT(".ini"));
    FConfigFile Empty;GConfig->LoadFile(Temp,&Empty);
    TGuardValue<FString> Scope(CRFoundryProgress::TestFile,Temp);
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* Match=W->SpawnActor<ACRGameState>();W->SetGameState(Match);
    Match->StartTime=-3;Match->EndTime=10000;Match->GameplayFeatures=CRGameplay::All;
    W->BeginPlay();Match->HandleBeginPlay();
    FActorSpawnParameters How;How.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    int Passes=0;
    for(const auto& Model:CRMovingFleet::ActiveModels){
        const int Kind=int(Model.Kind);
        const int Count=CRVehicleStyles::Supports(Kind)?CRVehicleStyles::CountFor(Kind):1;
        Write(*OwnedCar(Kind),1);
        for(int Id=0;Id<Count;++Id){
            const FString Title=FString::Printf(TEXT("LIVERY_TEST kind=%d paint=%d"),Kind,Id);
            Write(*ActiveStyle(Kind),Id);Write(*OwnedStyle(Kind,Id),1);
            auto* V=W->SpawnActor<ACRVehicle>(FVector(0,0,3200),FRotator::ZeroRotator,How);
            V->bOnFoundryGrid=true;V->Configure(Model.Kind);ApplyStyle(V);
            auto* Body=V->MechanicalParts[0].Get();
            auto Check=[&](UStaticMeshComponent* P){
                if(!P||!P->GetStaticMesh())return true;
                for(int Slot=0;Slot<P->GetStaticMesh()->GetStaticMaterials().Num();++Slot){
                    auto* Base=P->GetStaticMesh()->GetMaterial(Slot);
                    if(!Base||!CRVehicleStyles::IsOriginalMaterial(Kind,Base->GetPathName()))continue;
                    auto* Mat=P->GetMaterial(Slot);
                    auto* Dynamic=Cast<UMaterialInstanceDynamic>(Mat);
                    if(!Id){if(Mat!=Base&&(!Dynamic||Dynamic->Parent!=Base))return false;continue;}
                    if(!Dynamic||!Dynamic->Parent||Dynamic->Parent->GetPathName()!=CRVehicleStyles::MaterialPath(Kind))return false;
                    float Value=-1.f;
                    if(!Dynamic->GetScalarParameterValue(FMaterialParameterInfo(TEXT("Skin")),Value)||Value!=Id)return false;
                }
                return true;
            };
            TestFalse(Title+TEXT(" leaves an intact vehicle alone"),CRRaceService::Mend(*V));
            ACRPassBomb* Fuse=nullptr;
            ACRDriver* FirstDriver=nullptr;
            UMaterialInterface* Coat=nullptr;
            if(Model.Kind==ECRVehicleKind::Tesak&&Id==2)
            {
                FirstDriver=W->SpawnActor<ACRDriver>(V->GetActorLocation()+FVector(0,-260,85),FRotator::ZeroRotator,How);
                TestTrue(TEXT("Styled driver can take the fuse"),FirstDriver->Enter(V));
                FirstDriver->SetActorTickEnabled(false);
                Fuse=W->SpawnActor<ACRPassBomb>();Fuse->bKnockout=true;
                TestTrue(TEXT("Fuse attaches before the first dent"),Fuse->AttachToCar(V));
                Coat=Body->GetMaterial(0);
                TestTrue(TEXT("Temporary soot is visible"),Coat&&Coat->GetName().Contains(TEXT("PassBombSoot")));
            }
            const float Top=V->Speed();
            V->Collision->SetPhysicsLinearVelocity(FVector(1800,0,0));
            V->Health=.32f*V->MaxHealth();
            for(int J=0;J<Model.Count;++J)if(Model.Parts[J].Type==2){V->DetachedMechanical|=1u<<J;break;}
            V->RefreshMechanicalParts();
            auto& Mark=V->Dents.AddDefaulted_GetRef();Mark.Point=FVector(140,46,12);Mark.Push=FVector(-15,-4,-1);
            V->RefreshFleetPanels(true);V->RefreshDents();
            if(Fuse)
            {
                auto* Core=V->FleetPanels[7].Get();
                TestTrue(TEXT("Soot follows the newly visible shell"),Core->IsVisible()&&Core->GetMaterial(0)==Coat);
                auto* Other=W->SpawnActor<ACRVehicle>(FVector(2000,0,3200),FRotator::ZeroRotator,How);
                Other->bOnFoundryGrid=true;Other->Configure(ECRVehicleKind::Vector);
                auto* Rival=W->SpawnActor<ACRDriver>(Other->GetActorLocation()+FVector(0,-260,85),FRotator::ZeroRotator,How);
                TestTrue(TEXT("Rival can receive the fuse"),Rival->Enter(Other));
                Rival->SetActorTickEnabled(false);
                const float End=Fuse->ExpiresAt;
                for(int Step=0;Step<4;++Step){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60.f);}
                TestTrue(TEXT("Fuse transfers without extending its deadline"),Fuse->TryTransfer(Other)&&Fuse->ExpiresAt==End);
                TestTrue(TEXT("Second livery restored after fuse transfer"),Core->GetMaterial(0)!=Coat&&Check(Core)&&Check(Body));
                Fuse->Destroy();Rival->Destroy();Other->Destroy();
            }
            bool Painted=Check(Body);
            int Matched=0;
            for(const auto& Part:V->MechanicalParts)Painted&=Check(Part.Get());
            for(const auto& Panel:V->FleetPanels)if(Panel&&Panel->GetVisibleFlag()&&Panel->GetStaticMesh()){
                Painted&=Check(Panel.Get());++Matched;
            }
            TestTrue(Title+TEXT(" retains style after impact"),Painted);
            TestTrue(Title+TEXT(" wheel loss cuts speed"),V->Speed()<Top);
            const auto Old=V->Collision->GetPhysicsLinearVelocity();
            TestTrue(Title+TEXT(" repair works"),CRRaceService::Mend(*V));
            TestTrue(Title+TEXT(" restores driveline without teleport or full heal"),
                Check(Body)&&V->MissingMechanicalWheels()==0&&V->Speed()>=Top-.01f&&
                FMath::IsNearlyEqual(V->Health/V->MaxHealth(),.67f,.001f)&&V->Collision->GetPhysicsLinearVelocity().Equals(Old,.1f));
            V->Configure(Model.Kind);ApplyStyle(V);V->RefreshFleetPanels(true);
            bool Rebuilt=Check(Body);
            for(const auto& Panel:V->FleetPanels)if(Panel&&Panel->GetVisibleFlag())Rebuilt&=Check(Panel.Get());
            TestTrue(Title+TEXT(" style after rebuild"),Rebuilt);
            V->Health=0;TestFalse(Title+TEXT(" cannot revive destroyed car"),CRRaceService::Mend(*V));
            if(Painted&&Rebuilt)++Passes;
            if(Id==Count-1)AddInfo(FString::Printf(TEXT("PAINT_MODELS kind=%d styles=%d panels=%d"),Kind,Count,Matched));
            if(FirstDriver)FirstDriver->Destroy();
            V->Destroy();
        }
    }
    AddInfo(FString::Printf(TEXT("PAINT_ALL count=%d"),Passes));
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    GConfig->Flush(true,Temp);IFileManager::Get().Delete(*Temp);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFoundryStoreTest,"CrashEscape.Foundry.Purchases",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFoundryStoreTest::RunTest(const FString& Parameters)
{
    using namespace CRFoundryProgress;
    const auto Temp=FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(),TEXT("FoundryStore-"),TEXT(".ini"));
    {
        FConfigFile Empty;
        GConfig->LoadFile(Temp,&Empty);
        TGuardValue<FString> Scope(CRFoundryProgress::TestFile,Temp);
        TestEqual(TEXT("New save"),Balance(),0);
        TestFalse(TEXT("Reject unaffordable car"),Purchase(16));
        TestFalse(TEXT("Locked car cannot equip"),EquipStyle(16,3));
        Award(460);
        TestTrue(TEXT("Buy car"),Purchase(16));
        TestFalse(TEXT("Already owned"),Purchase(16));
        TestTrue(TEXT("Equip paid finish"),EquipStyle(16,3));
        TestTrue(TEXT("Can select again"),EquipStyle(16,3));
        SaveSelection(16);
        TestEqual(TEXT("Charged exactly once"),Balance(),60);
        GConfig->Flush(true,Temp);
        GConfig->LoadFile(Temp);
        TestEqual(TEXT("Balance persisted"),Balance(),60);
        TestTrue(TEXT("Vehicle persisted"),Unlocked(16));
        TestEqual(TEXT("Restored vehicle"),Selection(),16);
        TestEqual(TEXT("Restored paint"),Style(16),3);
        GConfig->Flush(true,Temp);
    }
    IFileManager::Get().Delete(*Temp);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFoundryGarageTest,"CrashEscape.Foundry.Garage",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFoundryGarageTest::RunTest(const FString& Parameters)
{
    using namespace CRFoundryProgress;
    // Check the imported vehicle IDs against the actual roster, without using any save.
    constexpr int32 Starters[]={12,11,13,1,14,15,23,24,25,19};
    constexpr int32 Rewards[]={16,17,18,20,21,22,26,27,28};
    constexpr int32 Costs[]={300,350,400,450,500,550,600,650,750};
    static_assert(UE_ARRAY_COUNT(Costs)==UE_ARRAY_COUNT(Rewards));
    TestEqual(TEXT("Fleet size"),int32(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)),19);
    for(const int32 Id:Starters)
    {
        TestEqual(TEXT("Available on first launch"),Price(Id),0);
        TestTrue(TEXT("Factory finish can be equipped"),OwnsStyle(Id,0));
        TestTrue(TEXT("Second free finish can be equipped"),OwnsStyle(Id,2));
        TestFalse(TEXT("Reject a non-existent finish"),OwnsStyle(Id,CRVehicleStyles::CountFor(Id)));
    }
    for(int32 I=0;I<UE_ARRAY_COUNT(Rewards);++I)
        TestEqual(TEXT("Vehicle unlock cost"),Price(Rewards[I]),Costs[I]);
    TestEqual(TEXT("Missing vehicle"),Price(-1),int32(INDEX_NONE));
    TestEqual(TEXT("Retired vehicle"),Price(0),int32(INDEX_NONE));
    constexpr int32 PaintCosts[]={0,0,0,100,100,150,150,200,200,200};
    for(int32 I=0;I<UE_ARRAY_COUNT(PaintCosts);++I)
        TestEqual(TEXT("Livery price"),StylePrice(I),PaintCosts[I]);
    return true;
}
#endif
