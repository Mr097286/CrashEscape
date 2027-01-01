#include "CRRaceWeapons.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CRFoundryRoad.h"
#include "../CRGame.h"
#include "../CRChaosAbilities.h"
#include "../CRGroundDamage.h"
#include "../CRRocketScar.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Misc/AutomationTest.h"

namespace
{
struct FCRCircuitWeaponsLab
{
    UWorld* W=UWorld::CreateWorld(EWorldType::Game,false);
    FCRTrack Track;
    FActorSpawnParameters Spawn;
    explicit FCRCircuitWeaponsLab(int Course):Track(Course==1)
    {
        Track.Polar=Course==2;
        GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
        W->InitializeActorsForPlay(FURL());
        auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);
        S->StartTime=-3;S->EndTime=1000;
        W->BeginPlay();S->HandleBeginPlay();
        auto* Ground=W->SpawnActor<AActor>();
        auto* Root=NewObject<USceneComponent>(Ground);Ground->SetRootComponent(Root);
        Root->SetMobility(EComponentMobility::Static);Root->RegisterComponent();
        Track.Build(Ground);
        Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    }
    ~FCRCircuitWeaponsLab()
    {
        W->bIsTearingDown=true;W->EndPlay(EEndPlayReason::Quit);
        GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    }
    ACRVehicle* Car(ECRVehicleKind Kind,double Station,double Lane,bool Seat)
    {
        const FTransform Pose(Track.Rotation(Station),Track.Point(Station,Lane,155));
        auto* Car=W->SpawnActorDeferred<ACRVehicle>(ACRVehicle::StaticClass(),Pose,nullptr,nullptr,
            ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        Car->bOnFoundryGrid=true;Car->Kind=Kind;
        Car->FinishSpawning(Pose);Car->ParkOnGround();
        if(Seat)
        {
            auto* Driver=W->SpawnActor<ACRDriver>(Car->GetActorLocation()+FVector(0,0,350),FRotator::ZeroRotator,Spawn);
            Driver->SetActorTickEnabled(false);Driver->SetActorEnableCollision(false);
            Driver->Enter(Car);
        }
        Car->bCoasting=true;Car->Collision->SetEnableGravity(true);Car->Collision->WakeAllRigidBodies();
        return Car;
    }
    void Tick(int Count=1)
    {
        while(Count-->0){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60.f);}
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRaceWeaponsTest,"CrashEscape.Foundry.Weapons",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRaceWeaponsTest::RunTest(const FString&)
{
    using K=ECRVehicleKind;
    for(int Course=0;Course<3;++Course)
    {
        FCRCircuitWeaponsLab Lab(Course);
        const FVector Forward=Lab.Track.Rotation(0).Vector();
        double Yaw[3]={};
        // A missed shot must leave a mark without splitting the racing surface.
        auto* Launcher=Lab.Car(K::Bizon,0,0,true);
        Lab.Tick(24);
        if(TestTrue(TEXT("Launcher can fire a test shot"),CRRaceWeapons::Fire(*Launcher)))
        {
            bool Checked=false;
            for(TActorIterator<ACRRocket> It(Lab.W);It;++It)
            {
                if(It->LaunchVehicle!=Launcher)continue;
                const FVector Surface=Lab.Track.Point(2150.,276.);
                FHitResult Hit;
                bool Grounded=Lab.W->LineTraceSingleByObjectType(Hit,Surface+FVector(0,0,100),Surface-FVector(0,0,100),
                    FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams::DefaultQueryParam);
                if(TestTrue(TEXT("Find race asphalt"),Grounded)){
                    TestNotNull(TEXT("Scorch survives on asphalt"),ACRRocketScar::Impact(Lab.W,Hit,*It));
                    TestFalse(TEXT("Race shots never recook the road"),bool(TActorIterator<ACRGroundDamage>(Lab.W)));
                    TestFalse(TEXT("Wrecks preserve the race surface too"),ACRGroundDamage::Impact(Lab.W,Hit,260.f));
                    Checked=true;
                }
                It->Destroy();
                break;
            }
            TestTrue(TEXT("Test exercised an actual missed shot"),Checked);
        }
        if(Launcher->Driver)Launcher->Driver->Destroy();
        Launcher->Destroy();Lab.Tick();
        for(int Trial=0;Trial<3;++Trial)
        {
            const bool Shield=Trial==2;
            auto* A=Lab.Car(Trial==0?K::Rocket:K::Bizon,0,0,true);
            auto* B=Lab.Car(K::Vector,1780,Trial==1?112.:0.,false);
            Lab.Tick(24);
            if(Shield)B->ShieldUntil=Lab.W->GetTimeSeconds()+4.f;
            A->Collision->SetPhysicsLinearVelocity(Forward*2730.);
            B->Collision->SetPhysicsLinearVelocity(Forward*1740.);
            const double HP=A->Health,OtherHP=B->Health;
            const FVector Expected=A->GetActorForwardVector()*4200.+A->Collision->GetPhysicsLinearVelocity();
            TestTrue(TEXT("Fire from a moving race car"),CRRaceWeapons::Fire(*A));
            int Shots=0;
            TWeakObjectPtr<ACRRocket> Rocket;
            for(TActorIterator<ACRRocket> It(Lab.W);It;++It)
            {
                if(It->LaunchVehicle.Get()!=A)continue;
                Rocket=*It;
                ++Shots;
                TestTrue(TEXT("Projectile ignores launcher, inherits speed above the derby cap"),
                    It->Collision->GetMoveIgnoreActors().Contains(A)&&It->Movement->Velocity.Equals(Expected,.1)&&
                    It->Movement->MaxSpeed>=Expected.Size()-.01);
            }
            TestEqual(TEXT("One round even from the launcher van"),Shots,1);
            int At=-1;
            double SpeedBefore=0.,SpeedAfter=0.;
            for(int I=0;I<40;++I)
            {
                const double Speed=B->GetVelocity()|Forward;
                Lab.Tick();
                if(!Rocket.IsValid()&&At<0){At=I;SpeedBefore=Speed;}
                if(At>=0)
                {
                    SpeedAfter=FMath::Max(SpeedAfter,B->GetVelocity()|Forward);
                    Yaw[Trial]=FMath::Max(Yaw[Trial],FMath::Abs(B->Collision->GetPhysicsAngularVelocityInRadians().Z));
                    if(I>=At+3)break;
                }
            }
            AddInfo(FString::Printf(TEXT("RACE_ROCKET course=%d trial=%d frame=%d damage=%.2f gain=%.1f yaw=%.3f"),
                Course,Trial,At,OtherHP-B->Health,SpeedAfter-SpeedBefore,Yaw[Trial]));
            TestTrue(TEXT("Projectile reaches its moving target without harming launcher"),
                At>0&&HP-A->Health<.1&&A->Dents.IsEmpty());
            if(Shield)
                TestTrue(TEXT("Shield takes both force and damage"),OtherHP==B->Health&&B->Dents.IsEmpty()&&
                    SpeedAfter-SpeedBefore<40.&&B->ShieldFlashUntil>Lab.W->GetTimeSeconds());
            else
                TestTrue(TEXT("Hit changes momentum and deforms a panel exactly once"),OtherHP-B->Health>12.&&
                    OtherHP-B->Health<47.&&B->ImpactCount==1&&!B->Dents.IsEmpty()&&SpeedAfter-SpeedBefore>70.);
            if(A->Driver)A->Driver->Destroy();
            if(Rocket.IsValid())Rocket->Destroy();
            A->Destroy();B->Destroy();Lab.Tick();
        }
        TestTrue(TEXT("Off-centre strike produces more yaw than centre hit"),Yaw[1]>Yaw[0]+.16);

        auto* A=Lab.Car(K::Bizon,0,0,true);
        auto* B=Lab.Car(K::Klyk,-1540,0,false);
        Lab.Tick(30);
        A->Collision->SetPhysicsLinearVelocity(Forward*2010.);
        B->Collision->SetPhysicsLinearVelocity(Forward*1660.);
        if(!TestTrue(TEXT("Oil dispenser starts on the actual course"),CRRaceWeapons::Spill(*A)))continue;
        ACRRoadTrap* Oil=nullptr;
        for(TActorIterator<ACRRoadTrap> It(Lab.W);It;++It)if(It->OilSource.Get()==A)Oil=*It;
        if(!TestNotNull(TEXT("Native oil trail exists"),Oil))continue;
        Lab.Tick(26);
        const int Samples=Oil->OilSamples.Num();
        const FVector Last=Oil->OilSamples.Last().Center;
        TestTrue(TEXT("Slick conforms to the circuit while source is moving"),Samples>3&&A->OilUntil==0);
        TestFalse(TEXT("Sweeping over skipped road after a blink cannot collect oil"),
            Oil->TouchesOil(B,B->GetActorLocation()+Forward*3900.));
        A->SetActorLocation(Lab.Track.Point(4700.,0.,155.),false,nullptr,ETeleportType::TeleportPhysics);
        A->ParkOnGround();Lab.Tick(9);
        TestTrue(TEXT("Jump interrupts the feed without bridging the gap"),Oil->OilSamples.Num()==Samples&&
            Oil->OilStopAt<=Lab.W->GetTimeSeconds()&&FVector(Oil->OilSamples.Last().Center).Equals(Last,.1));
        B->ShieldUntil=Lab.W->GetTimeSeconds()+2.f;
        Lab.Tick(22);
        TestTrue(TEXT("Shield protects a car crossing the oil"),B->OilUntil==0.&&Oil->TouchesOil(B,B->GetActorLocation()));
        B->ShieldUntil=0.f;
        // A stopped dispenser polls at 10 Hz. Cover two real polls
        // regardless of the tick phase at which the shield expired.
        Lab.Tick(13);
        AddInfo(FString::Printf(TEXT("RACE_OIL course=%d samples=%d duration=%.2f"),Course,Samples,B->OilUntil-Lab.W->GetTimeSeconds()));
        TestTrue(TEXT("The same exposed tyre contact activates the native slip timer"),
            B->OilUntil>Lab.W->GetTimeSeconds()+1.8f);
    }
    return true;
}
#endif
