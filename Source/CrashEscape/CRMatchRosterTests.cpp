#include "CRGame.h"
#include "AIController.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerState.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace
{
struct FRoom
{
    UWorld* W;ACRGameMode* GM;ACRGameState* S;
    FRoom(int Bots=14)
    {
        W=UWorld::CreateWorld(EWorldType::Game,false);
        GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
        GM=W->SpawnActorDeferred<ACRGameMode>(ACRGameMode::StaticClass(),FTransform::Identity);
        FString Error;GM->InitGame(TEXT("CrashBowl"),FString::Printf(TEXT("?Match=1?Bots=%d"),Bots),Error);GM->PreInitializeComponents();S=W->GetGameState<ACRGameState>();
    }
    ~FRoom(){W->bIsTearingDown=true;GEngine->DestroyWorldContext(W);W->DestroyWorld(false);}
    ACRController* Human(int I,bool Pawn=true)
    {
        auto* PC=W->SpawnActor<ACRController>();
        if(!PC->PlayerState)PC->PlayerState=W->SpawnActor<APlayerState>();
        PC->PlayerState->SetPlayerName(FString::Printf(TEXT("Гонщик_%d"),I));
        if(Pawn)
        {
            FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            auto* D=W->SpawnActor<ACRDriver>(FVector(1000+I*400,0,150),FRotator::ZeroRotator,P);PC->Possess(D);
        }
        return PC;
    }
    int BotCount(){int N=0;for(TActorIterator<ACRDriver> I(W);I;++I)N+=I->bBot&&!I->IsA<ACRMonkey>();return N;}
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRosterFillTest,"CrashEscape.Multiplayer.Roster.FillAndJoin",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRosterFillTest::RunTest(const FString&)
{
    for(int Humans:{1,4,15})
    {
        FRoom R;for(int I=0;I<Humans;++I)R.Human(I);
        R.GM->SpawnMatchBots();R.S->UpdateMatchRoster();
        TestEqual(TEXT("Exactly fifteen participants"),R.S->MatchRoster.Num(),15);
        TestEqual(TEXT("Only free slots are filled"),R.BotCount(),15-Humans);
        R.GM->SpawnMatchBots();TestEqual(TEXT("Filling twice cannot duplicate bots"),R.BotCount(),15-Humans);
        TSet<FString> Names;TSet<int> Ids;for(const auto& Row:R.S->MatchRoster){Names.Add(Row.Name);Ids.Add(Row.Id);}
        TestEqual(TEXT("Distinct participant IDs"),Ids.Num(),15);TestEqual(TEXT("Distinct default bot names"),Names.Num(),15);
    }
    {FRoom R;R.GM->SpawnMatchBots();TestEqual(TEXT("Empty dedicated server waits for humans"),R.BotCount(),0);}
    {FRoom R(0);R.Human(0);R.GM->SpawnMatchBots();TestEqual(TEXT("Explicit Bots=0 still supports QA and empty sessions"),R.BotCount(),0);}
    {
        FRoom R;R.S->bWaitingForHost=true;
        auto* A=R.Human(0,false);auto* B=R.Human(1,false);
        auto* P=R.GM->SpawnDefaultPawnAtTransform_Implementation(A,FTransform::Identity);A->Possess(P);
        auto* Q=R.GM->SpawnDefaultPawnAtTransform_Implementation(B,FTransform::Identity);B->Possess(Q);
        TestTrue(TEXT("Waiting humans get separate start positions"),P&&Q&&FVector::Dist2D(P->GetActorLocation(),Q->GetActorLocation())>180);
    }
    {
        FRoom R;R.Human(0);R.GM->SpawnMatchBots();auto* PC=R.Human(1,false);auto* D=R.GM->ClaimMatchBot(PC);
        if(TestNotNull(TEXT("Late arrival claims existing bot"),D))PC->Possess(D);
        R.S->UpdateMatchRoster();TestEqual(TEXT("Late join never creates a sixteenth participant"),R.S->MatchRoster.Num(),15);TestEqual(TEXT("Late join reduces bot count"),R.BotCount(),13);
        for(TActorIterator<ACRDriver> I(R.W);I;++I)if(I->bBot){I->bDead=true;I->HumanHealth=0;}
        auto* Late=R.Human(2,false);auto* Eliminated=R.GM->ClaimMatchBot(Late);
        TestTrue(TEXT("Joining cannot revive a dead slot"),Eliminated&&Eliminated->bDead&&Eliminated->HumanHealth==0);
    }
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRosterTakeoverTest,"CrashEscape.Multiplayer.Roster.Takeover",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRosterTakeoverTest::RunTest(const FString&)
{
    FRoom R;auto* PC=R.Human(1);auto* D=Cast<ACRDriver>(PC->GetPawn());
    auto* C=R.W->SpawnActor<ACRVehicle>(FVector(1800,0,150),FRotator::ZeroRotator);C->Configure(ECRVehicleKind::Muscle);
    D->SetActorLocation(C->GetActorLocation()+FVector(0,-260,50));
    TestTrue(TEXT("Fixture enters car"),D->Enter(C));D->HumanHealth=61;C->Health=97;
    D->HeldAbility=ECRPickupKind::Rocket;D->SecondaryAbility=ECRPickupKind::PassBomb;D->AbilityReady=12.5f;
    D->SecondaryAbilityReady=14;D->BoostUntil=19;C->EngineDisabledUntil=9;C->bHandbrake=true;D->RecoveryStartedAt=1;
    R.S->UpdateMatchRoster();const int Id=D->MinimapId;const FVector Location=C->GetActorLocation();const FString Name=PC->PlayerState->GetPlayerName();
    TestTrue(TEXT("Disconnected controller handed over"),R.GM->HandOffDisconnectedPlayer(PC));
    TestNull(TEXT("Leaving controller no longer owns pawn"),PC->GetPawn());
    TestTrue(TEXT("AI owns exact same pawn"),D->GetController()&&D->GetController()->IsA<AAIController>());
    TestTrue(TEXT("Exact same car and driver relation"),D->Vehicle==C&&C->Driver==D);
    TestEqual(TEXT("Character HP retained"),D->HumanHealth,61.f);TestEqual(TEXT("Car HP retained"),C->Health,97.f);
    TestEqual(TEXT("Primary inventory retained"),D->HeldAbility,ECRPickupKind::Rocket);TestEqual(TEXT("Mystery inventory retained"),D->SecondaryAbility,ECRPickupKind::PassBomb);
    TestEqual(TEXT("Cooldown retained"),D->AbilityReady,12.5f);TestEqual(TEXT("Boost retained"),D->BoostUntil,19.f);TestEqual(TEXT("EMP status retained"),C->EngineDisabledUntil,9.f);
    TestEqual(TEXT("No teleport"),C->GetActorLocation(),Location);TestEqual(TEXT("Participant ID stable"),D->MinimapId,Id);TestEqual(TEXT("Human nickname retained"),D->ParticipantName,Name);
    TestFalse(TEXT("Stuck handbrake released"),C->bHandbrake);TestTrue(TEXT("No stuck recovery"),D->RecoveryStartedAt<0);
    TestFalse(TEXT("Duplicate logout is harmless"),R.GM->HandOffDisconnectedPlayer(PC));PC->Destroy();
    TestTrue(TEXT("Old controller cleanup does not destroy car or driver"),IsValid(D)&&IsValid(C)&&C->Driver==D);
    R.S->UpdateMatchRoster();TestTrue(TEXT("Replacement label replicates in roster"),R.S->MatchRoster.Num()==1&&R.S->MatchRoster[0].bReplacement&&R.S->MatchRoster[0].bBot);
    auto* Foot=R.Human(2);auto* FD=Cast<ACRDriver>(Foot->GetPawn());FD->HumanHealth=43;
    TestTrue(TEXT("On-foot takeover supported"),R.GM->HandOffDisconnectedPlayer(Foot));TestEqual(TEXT("On-foot HP retained"),FD->HumanHealth,43.f);
    auto* Dead=R.Human(3);auto* DD=Cast<ACRDriver>(Dead->GetPawn());DD->bDead=true;DD->HumanHealth=0;
    R.GM->HandOffDisconnectedPlayer(Dead);TestTrue(TEXT("Dead player not resurrected by disconnect"),DD->bDead&&DD->HumanHealth==0);
    auto* End=R.Human(4);R.S->bOver=true;TestFalse(TEXT("No takeover after round end"),R.GM->HandOffDisconnectedPlayer(End));R.S->bOver=false;
    R.W->bIsTearingDown=true;TestFalse(TEXT("No bots during world teardown"),R.GM->HandOffDisconnectedPlayer(End));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRosterNameTest,"CrashEscape.Multiplayer.Roster.NamesAndInput",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRosterNameTest::RunTest(const FString&)
{
    TestEqual(TEXT("Cyrillic nickname and spaces preserved"),CRMatchRoster::CleanName(TEXT("  Турбо Кот [RU]  ")),FString(TEXT("Турбо Кот [RU]")));
    TestEqual(TEXT("Newline cannot inject fake participant row"),CRMatchRoster::CleanName(TEXT("A\r\nB\tC")),FString(TEXT("ABC")));
    TestEqual(TEXT("Untrusted display name has bounded length"),CRMatchRoster::CleanName(FString::ChrN(512,TEXT('x'))).Len(),64);
    FRoom R;auto* PC=R.Human(0);PC->bMenuMap=false;
    PC->RosterPressed();TestTrue(TEXT("Tab opens roster"),PC->IsRosterVisible());PC->RosterReleased();TestFalse(TEXT("Tab release closes roster"),PC->IsRosterVisible());
    PC->bMenuMap=true;PC->RosterPressed();TestFalse(TEXT("Roster cannot cover main menu"),PC->IsRosterVisible());
    return true;
}
#endif
