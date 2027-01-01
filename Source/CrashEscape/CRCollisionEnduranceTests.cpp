#include "CRGame.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "CRImpactLoad.h"
#include "CRGameplayExperiments.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRCollisionEndurance,"CrashEscape.Damage.CollisionEndurance",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRCollisionEndurance::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
    State->StartTime=-3;State->EndTime=1000;State->GameplayFeatures=CRGameplay::All;
    W->BeginPlay();State->HandleBeginPlay();
    FActorSpawnParameters S;S.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,2900),FRotator::ZeroRotator,S);
    auto* Across=W->SpawnActor<ACRVehicle>(FVector(0,920,2900),FRotator::ZeroRotator,S);
    C->Configure(ECRVehicleKind::Hornet);Across->Configure(ECRVehicleKind::Muscle);
    const float Max=C->MaxHealth();
    const auto P=C->GetActorTransform().TransformPosition({0,92,3});
    auto Contact=[&](float Speed,float Price,float Sheet,bool Wall=false,uint8 Surface=0)
    {
        CRImpactLoad::FSample Load{C,FVector(0,-1,0),FVector::ZeroVector,Speed};
        if(!Wall)Load.Across=Across;
        TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&Load);
        const float Old=C->Health;
        C->Damage(Price,P,Wall,Surface,false,Sheet);
        C->AdvanceDentAnimation(.55f);
        return Old-C->Health;
    };
    auto Near=[](float A,float B){return FMath::Abs(A-B)<.004f;};
    TestTrue(TEXT("A low-speed bump keeps its price"),Near(Contact(810.f,1.f,4.f),1.f));
    C->RepairAtGarage();
    TestTrue(TEXT("Small transfer at speed keeps its price"),Near(Contact(2250.f,1.f,4.f),1.f));
    C->RepairAtGarage();
    TestTrue(TEXT("Rubber remains soft"),Near(Contact(1800.f,14.f,0.f,true,1),14.f*.34f));
    C->RepairAtGarage();
    C->ShieldUntil=100.f;
    TestTrue(TEXT("Shield costs no HP"),Near(Contact(1960.f,10.f,18.f),0.f));
    C->ShieldUntil=0.f;
    C->RepairAtGarage();
    const float WallPrice=Max*.13f;
    const float WallLoss=Contact(1700.f,WallPrice,0.f,true,2);
    TestTrue(TEXT("Solid obstacle +14 percent"),Near(WallLoss,WallPrice*.34f*1.14f));
    TestTrue(TEXT("No second charge in the same manifold"),Near(Contact(1700.f,WallPrice,0.f,true,2),0.f));
    C->RepairAtGarage();
    C->Damage(8.f,P);
    TestTrue(TEXT("Non-contact ability damage unchanged"),Near(Max-C->Health,8.f));
    C->RepairAtGarage();
    // Feed the same resolved side strike repeatedly, as independent pair
    // callbacks. This isolates chassis loss from the solver and part wear.
    const float Price=Max*.102f,Sheet=Max*.17f;
    const float PairLoss=Contact(1910.f,Price,Sheet);
    TestTrue(TEXT("Vehicle contact +14 percent"),Near(PairLoss,Price*1.14f));
    TestTrue(TEXT("One physical contact produces one paint dent"),C->Dents.Num()==1);
    const int32 Previous=FMath::CeilToInt(.88f*Max/Price);
    int32 Hits=1;
    while(C->Health>.12f*Max&&Hits<12)
    {
        Contact(1910.f,Price,Sheet);
        ++Hits;
    }
    TestTrue(TEXT("Fewer strikes to reach the existing 12 percent threshold"),
        Hits==8&&Previous==9&&C->Health>0.f&&C->Health<=.12f*Max&&!C->bBombShattered);
    AddInfo(FString::Printf(TEXT("ENDURANCE max=%.2f pair=%.2f->%.2f wall=%.2f->%.2f hits_to_12pct=%d->%d"),
        Max,Price,PairLoss,WallPrice*.34f,WallLoss,Previous,Hits));
    C->RepairAtGarage();
    TestTrue(TEXT("Repair still restores the original HP"),Near(C->Health,Max)&&C->Dents.IsEmpty());
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
