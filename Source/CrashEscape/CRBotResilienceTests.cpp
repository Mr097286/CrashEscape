#include "CRGame.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "CRTrio.h"
#include "CRCombatAbilities.h"
#include "CRGameplayExperiments.h"
#include "CRImpactLoad.h"
#include "CRRamAbility.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRTeamEscapeTest,"CrashEscape.AI.TeamAndEscape",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRTeamEscapeTest::RunTest(const FString&)
{
    for(bool Team:{false,true})
    {
        const FString Id=Team?TEXT("3v3 "):TEXT("free ");
        const FString Map=TEXT("AIProbe_")+FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT("_MountainWorkshop");
        auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(*Map),CreatePackage(*(TEXT("/Temp/")+Map)));
        GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
        W->InitializeActorsForPlay(FURL());
        auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);
        S->StartTime=-12;S->EndTime=1000;S->GameplayFeatures=CRGameplay::All|(Team?CRTrio::ModeBit:0);
        W->BeginPlay();S->HandleBeginPlay();
        FActorSpawnParameters Options;Options.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto Box=[&](FVector At,FVector Extent)
        {
            auto* Obstacle=W->SpawnActor<AActor>();
            auto* B=NewObject<UBoxComponent>(Obstacle);Obstacle->SetRootComponent(B);
            B->SetBoxExtent(Extent);B->SetWorldLocation(At);B->SetCollisionProfileName(TEXT("BlockAll"));B->RegisterComponent();
            return Obstacle;
        };
        Box({0,0,-25},{8500,8500,25});
        auto Bot=[&](int32 Seat,FVector At)
        {
            auto* V=W->SpawnActor<ACRVehicle>(At,FRotator::ZeroRotator,Options);
            V->Configure(ECRVehicleKind::Hornet);V->ParkOnGround();
            auto* D=W->SpawnActor<ACRDriver>(At-FVector(0,255,0),FRotator::ZeroRotator,Options);
            W->SpawnActor<AAIController>()->Possess(D);
            TestTrue(Id+TEXT("assigned vehicle"),D->Enter(V));
            D->MinimapId=Seat;
            return D;
        };
        auto* A=Bot(1,{0,0,120});
        auto* B=Bot(2,{720,0,120});
        auto* Rival=Bot(4,{1540,530,120});
        if(!A->Vehicle||!B->Vehicle||!Rival->Vehicle){W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return false;}
        auto* V=A->Vehicle.Get();
        auto* Other=B->Vehicle.Get();
        A->AITarget=B;
        A->ThinkVehicleAI();
        TestTrue(Id+TEXT("ignores team even with a cached closer target"),A->AITarget.Get()==(Team?Rival:B));
        TestTrue(Id+TEXT("offensive aim respects mode"),CRCombat::ShouldBotUse(A,B,ECRPickupKind::Rocket)!=Team);
        TestTrue(Id+TEXT("an opponent is still a valid target"),CRCombat::ShouldBotUse(A,Rival,ECRPickupKind::Rocket));
        if(Team)
        {
            V->Collision->SetPhysicsLinearVelocity(FVector(1750,0,0));
            Other->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
            V->PhysicsDrive(1.f/60.f);Other->PhysicsDrive(1.f/60.f);
            FHitResult H;H.ImpactPoint=V->GetActorLocation()+FVector(216,0,12);H.ImpactNormal=FVector(-1,0,0);
            const float Start=V->Health,OtherStart=Other->Health;
            V->PhysicsHit(V->Collision,Other,Other->Collision,FVector(-1400000,0,0),H);
            TestTrue(TEXT("team pair avoids damage and credit"),
                V->Health==Start&&Other->Health==OtherStart&&V->Dents.IsEmpty()&&Other->Dents.IsEmpty()&&!A->RamHits);
            V->Collision->SetPhysicsLinearVelocity(FVector(1750,0,0));
            Other->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
            TestTrue(TEXT("activate ram"),ACRRamAbility::Activate(A));
            auto* Ram=ACRRamAbility::ForCar(V);
            TestTrue(TEXT("team ram keeps the physical contact"),Ram&&Ram->Strike(Other,H.ImpactPoint,1750.f));
            TestTrue(TEXT("team ram avoids damage and credit"),V->Health==Start&&Other->Health==OtherStart&&
                V->Dents.IsEmpty()&&Other->Dents.IsEmpty()&&!A->RamHits);
            // Chaos queues AddImpulseAtLocation until the next solve. PhysicsDrive
            // also applies running wear of at most 0.06 HP/s to each moving car.
            for(int32 I=0;I<2;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60.f);}
            AddInfo(FString::Printf(TEXT("TEAM_RAM recipient_vx=%.2f wear=%.5f/%.5f"),Other->GetVelocity().X,
                Start-V->Health,OtherStart-Other->Health));
            TestTrue(TEXT("team ram still pushes the other vehicle"),Other->GetVelocity().X>50.);
            constexpr float MaxWear=.06f*2.f/60.f+KINDA_SMALL_NUMBER;
            TestTrue(TEXT("no delayed ram damage after physics solve"),Start-V->Health<=MaxWear&&
                OtherStart-Other->Health<=MaxWear&&V->Dents.IsEmpty()&&Other->Dents.IsEmpty()&&!A->RamHits);
            if(Ram)Ram->Destroy();
        }
        // The last enemy disappears and the last goal becomes unusable.
        // A fresh direction must be selected without a stationary tick.
        B->bDead=true;Rival->bDead=true;
        V->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
        V->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        V->SetDriveInput(0,0);A->ThinkVehicleAI();
        TestTrue(Id+TEXT("replans on the decision that loses the last target"),
            !A->AITarget.IsValid()&&FMath::Abs(V->ThrottleInput)>.1f);
        B->Vehicle->Destroy();Rival->Vehicle->Destroy();B->Destroy();Rival->Destroy();
        A->SetActorTickEnabled(false);
        V->Collision->SetSimulatePhysics(false);
        V->SetActorTickEnabled(false);
        const FVector At=V->GetActorLocation();
        Box({At.X+264.,At.Y,49.},{20.,640.,49.});
        const FVector Goal=At+FVector(1900,0,0);
        V->LastHitTime=W->GetTimeSeconds();
        V->GroundedWheels=4;
        A->DriveBotTo(Goal,0,false);
        const float Began=W->GetTimeSeconds();
        for(int I=1;I<=60&&A->BotStuckEvents==0;++I)
        {
            ++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60.f);
            if(I%6==0)A->DriveBotTo(Goal,0,false);
        }
        const float Delay=W->GetTimeSeconds()-Began;
        TestTrue(Id+TEXT("wall recovery selects reverse in under a second"),Delay<1.f&&
            A->BotStuckEvents==1&&V->ThrottleInput<-.5f);
        AddInfo(FString::Printf(TEXT("AI_ESCAPE team=%d decision_s=%.3f throttle=%.2f"),Team,Delay,V->ThrottleInput));
        A->DriveBotTo(At,100,true);
        TestTrue(Id+TEXT("an intentional parking stop still takes priority"),V->ThrottleInput==0.f);
        W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    }
    return true;
}
#endif
