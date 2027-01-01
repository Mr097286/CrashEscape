#include "CRGame.h"
#include "CRBombShard.h"
#include "CRMovingFleetData.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRCriticalCollision,
    "CrashEscape.Damage.CriticalCollisionDetonation",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRCriticalCollision::RunTest(const FString&)
{
    auto* World=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_CriticalCollision")));
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    auto* State=World->SpawnActor<ACRGameState>();World->SetGameState(State);
    State->StartTime=-10;State->EndTime=10000;World->BeginPlay();State->HandleBeginPlay();
    auto* Floor=World->SpawnActor<AActor>();
    auto* Ground=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Ground);
    Ground->SetBoxExtent(FVector(20000,20000,25));Ground->SetWorldLocation(FVector(0,0,-25));
    Ground->SetCollisionProfileName(TEXT("BlockAll"));Ground->RegisterComponent();
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const auto Car=[&](ECRVehicleKind Kind)
    {
        auto* Result=World->SpawnActor<ACRVehicle>(FVector(0,0,140),FRotator::ZeroRotator,Spawn);
        Result->Configure(Kind);return Result;
    };
    const auto Fragments=[&](ACRVehicle* Owner)
    {
        int32 Count=0;for(TActorIterator<ACRBombShard> It(World);It;++It)if(It->GetOwner()==Owner)++Count;
        return Count;
    };
    const auto Cleanup=[&](ACRVehicle* Owner)
    {
        for(TActorIterator<ACRBombShard> It(World);It;++It)if(It->GetOwner()==Owner)It->Destroy();
        Owner->Destroy();
    };
    int32 Tested=0;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        auto* Victim=Car(Model.Kind);Victim->Health=Victim->MaxHealth()*.10f;
        const FVector Contact=Victim->GetActorLocation()+FVector(100,0,0);
        Victim->Damage(Victim->MaxHealth()*.08f,Contact,true);
        TestTrue(TEXT("Every critically damaged model detonates on a solid collision"),Victim->bBombShattered&&!Victim->IsCritical());
        const int32 Before=Fragments(Victim);
        TestTrue(TEXT("Immediate crash creates real original mesh debris"),Before>=2);
        Victim->Damage(10000,Contact,true);Victim->ShatterFromBomb();
        TestEqual(TEXT("A duplicate hit cannot explode the same car twice"),Fragments(Victim),Before);
        Cleanup(Victim);++Tested;
    }
    auto* Graze=Car(ECRVehicleKind::Armored);Graze->Health=Graze->MaxHealth()*.10f;
    Graze->Damage(.5f,Graze->GetActorLocation()+FVector(100,0,0),true);
    TestFalse(TEXT("A light scrape does not trigger the fuel explosion"),Graze->bBombShattered||Graze->IsCritical());Cleanup(Graze);
    auto* Shield=Car(ECRVehicleKind::Armored);Shield->Health=Shield->MaxHealth()*.10f;Shield->ShieldUntil=100.f;
    Shield->Damage(1000,Shield->GetActorLocation()+FVector(100,0,0),true);
    TestFalse(TEXT("An active shield blocks crash detonation"),Shield->bBombShattered||Shield->IsCritical());Cleanup(Shield);
    auto* Ram=Car(ECRVehicleKind::Armored);Ram->Health=Ram->MaxHealth()*.10f;
    Ram->Damage(Ram->MaxHealth()*.04f,Ram->GetActorLocation()+FVector(100,0,0),false,1,false,Ram->MaxHealth()*.10f);
    TestTrue(TEXT("Authoritative car-pair bodywork path also detonates immediately"),Ram->bBombShattered);Cleanup(Ram);
    auto* Weapon=Car(ECRVehicleKind::Armored);Weapon->Damage(100000);
    TestTrue(TEXT("Ordinary lethal damage retains the escape window"),Weapon->IsCritical()&&!Weapon->bBombShattered);
    Weapon->Damage(Weapon->MaxHealth()*.04f,Weapon->GetActorLocation()+FVector(100,0,0),false,1,false,Weapon->MaxHealth()*.10f);
    TestTrue(TEXT("A physical hit still detonates a car ignited by the first half of a pair collision"),Weapon->bBombShattered);
    Cleanup(Weapon);
    AddInfo(FString::Printf(TEXT("CRITICAL_COLLISION_MODELS %d"),Tested));
    World->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(World);World->DestroyWorld(false);
    return true;
}
#endif
