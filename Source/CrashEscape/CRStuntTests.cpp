#include "CRGame.h"
#include "CRStuntRamp.h"
#include "CRMovingFleetData.h"
#include "Engine/StaticMesh.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRStuntTest,"CrashEscape.Physics.StuntsAndRecovery",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRStuntTest::RunTest(const FString&)
{
    const bool Trace=FParse::Param(FCommandLine::Get(),TEXT("CRStuntRecoveryTrace"));
    const bool Legacy=FParse::Param(FCommandLine::Get(),TEXT("CRStuntLegacy"));
    int32 OnlyKind=INDEX_NONE;FParse::Value(FCommandLine::Get(),TEXT("CRStuntKind="),OnlyKind);
    TArray<ECRVehicleKind> Kinds;
    if(Legacy){for(int32 K=0;K<10;++K)Kinds.Add(ECRVehicleKind(K));}
    else for(const auto& Model:CRMovingFleet::ActiveModels)Kinds.Add(Model.Kind);
    if(OnlyKind!=INDEX_NONE)Kinds.RemoveAll([&](ECRVehicleKind K){return int32(K)!=OnlyKind;});
    if(!TestTrue(TEXT("Stunt selection contains supported models"),!Kinds.IsEmpty()))return false;
    int32 RampTrials=0,RecoveryTrials=0;
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_Stunts")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);State->EndTime=10000;W->BeginPlay();State->HandleBeginPlay();
    auto Box=[&](FVector P,FVector E){auto* A=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(A);A->SetRootComponent(B);B->SetBoxExtent(E);B->SetWorldLocation(P);B->SetCollisionProfileName(TEXT("BlockAll"));B->SetCollisionObjectType(ECC_WorldStatic);B->SetMobility(EComponentMobility::Static);B->RegisterComponent();return A;};
    Box(FVector(0,0,-25),FVector(50000,50000,25));
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Ramp=W->SpawnActor<ACRStuntRamp>();
    for(int32 FPS:{30,60,120})for(const auto SelectedKind:Kinds)for(int32 High=0;High<2;++High)
    {
        const int32 Kind=int32(SelectedKind);++RampTrials;
        Ramp->Length=High?2400:1400;Ramp->Height=High?800:240;Ramp->Width=1050;Ramp->Rebuild();
        auto* Car=W->SpawnActor<ACRVehicle>(FVector(-1900,0,90),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind(Kind));Car->ParkOnGround();
        auto* D=W->SpawnActor<ACRDriver>(FVector(-1900,-300,110),FRotator::ZeroRotator,P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Enter stunt vehicle"),D->Enter(Car));
        float Apex=0,AirTime=0,LongestAir=0;bool Landed=false;float MinLandingUp=1;
        for(int32 F=0;F<FPS*12;++F)
        {
            Car->SetDriveInput(1,0);++GFrameCounter;W->Tick(LEVELTICK_All,1.f/FPS);
            Apex=FMath::Max(Apex,float(Car->GetActorLocation().Z));
            if(!Car->GroundedWheels){AirTime+=1.f/FPS;LongestAir=FMath::Max(LongestAir,AirTime);}else{if(LongestAir>.25f&&Car->GetActorLocation().X>Ramp->Length){Landed=true;MinLandingUp=FMath::Min(MinLandingUp,float(Car->GetActorUpVector().Z));}AirTime=0;}
        }
        AddInfo(FString::Printf(TEXT("STUNT kind=%d fps=%d high=%d apex=%.0f flight=%.2f x=%.0f landed=%d up=%.3f impacts=%d"),Kind,FPS,High,Apex,LongestAir,Car->GetActorLocation().X,Landed,MinLandingUp,Car->ImpactCount));
        TestTrue(TEXT("Smooth ramp produces real flight"),Apex>Ramp->Height*.8f+70&&LongestAir>.25f);
        TestTrue(TEXT("Vehicle clears the lip and lands"),Landed&&Car->GetActorLocation().X>Ramp->Length+600);
        TestTrue(TEXT("Straight jump lands without an involuntary roll"),MinLandingUp>.65f);
        TestTrue(TEXT("Ramp does not instantly wreck car"),Car->Health>Car->MaxHealth()*.8f&&Car->ImpactCount<=2);
        D->Destroy();Car->Destroy();AI->Destroy();
    }
    Ramp->Destroy();
    for(const auto SelectedKind:Kinds)
    {
        const int32 Kind=int32(SelectedKind);++RecoveryTrials;
        auto Tick=[&](int32 N){for(int32 i=0;i<N;++i){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}};
        auto* Car=W->SpawnActor<ACRVehicle>(FVector(0,0,90),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind(Kind));Car->ParkOnGround();
        auto* D=W->SpawnActor<ACRDriver>(FVector(0,-300,100),FRotator::ZeroRotator,P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);D->Enter(Car);Tick(60);
        Car->Collision->SetPhysicsLinearVelocity(FVector(1200,0,0));D->ExitVehicle(false);TestNull(TEXT("Driver exits a rolling car"),D->Vehicle.Get());
        const FVector Start=Car->GetActorLocation();TArray<UStaticMeshComponent*> Parts;Car->GetComponents<UStaticMeshComponent>(Parts);TArray<FRotator> Rotations;for(auto* C:Parts)Rotations.Add(C->GetRelativeRotation());Tick(30);
        bool Animated=false;for(int32 i=0;i<Parts.Num();++i)
        {
            const bool Moved=!Parts[i]->GetRelativeRotation().Equals(Rotations[i],1);Animated|=Moved;
            if(Trace)AddInfo(FString::Printf(TEXT("COAST_COMPONENT kind=%d part=%s mesh=%s visible=%d moved=%d before=%s after=%s"),Kind,*Parts[i]->GetName(),*GetPathNameSafe(Parts[i]->GetStaticMesh()),Parts[i]->IsVisible(),Moved,*Rotations[i].ToString(),*Parts[i]->GetRelativeRotation().ToString()));
        }
        TestTrue(TEXT("Empty car keeps rolling after exit"),Car->GetVelocity().Size2D()>600&&FVector::Dist2D(Start,Car->GetActorLocation())>400);
        if(Kind!=int32(ECRVehicleKind::Ram))TestTrue(TEXT("Wheels and propeller keep animating while coasting"),Animated);
        else TestTrue(TEXT("Tracks continue moving while the tractor coasts"),FMath::Abs(Car->TrackPhase[0])>1);
        Tick(1200);TestTrue(TEXT("Empty car eventually stops on level ground"),Car->GetVelocity().Size2D()<30);
        Car->SetActorLocationAndRotation(FVector(0,0,100),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Car->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        D->SetActorLocation(FVector(0,-300,100));TestTrue(TEXT("Reenter for recovery"),D->Enter(Car));Tick(60);
        Car->Health=Car->MaxHealth()*.55f;const float Health=Car->Health;
        AddInfo(FString::Printf(TEXT("RECOVERY_HEALTH kind=%d phase=before_forced_rollovers health=%.6f impacts=%d"),Kind,Health,Car->ImpactCount));
        Car->Collision->SetPhysicsLinearVelocity(FVector(500,0,0));TestFalse(TEXT("Recovery prohibited while moving"),Car->RecoverUpright());Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
        Car->SetActorRotation(FRotator(0,0,170),ETeleportType::TeleportPhysics);D->SetRecoveryHeld(true);Tick(60);TestTrue(TEXT("One second hold is insufficient"),Car->RecoveryReadyAt==0);D->SetRecoveryHeld(false);TestTrue(TEXT("Release cancels recovery"),D->RecoveryStartedAt<0);
        Car->SetActorLocationAndRotation(FVector(0,0,100),FRotator(0,0,170),false,nullptr,ETeleportType::TeleportPhysics);Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Car->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);Tick(180);
        for(int32 Wait=0;Wait<600&&Car->GetVelocity().Size()>30;++Wait)Tick(1);
        AddInfo(FString::Printf(TEXT("RECOVERY_START kind=%d speed=%.2f up=%.2f pos=%s"),Kind,Car->GetVelocity().Size(),Car->GetActorUpVector().Z,*Car->GetActorLocation().ToString()));
        // Forced rollover setup can deal ordinary collision damage. Measure
        // recovery's health contract from the actual held recovery, not before setup.
        const float HealthBeforeHold=Car->Health;
        AddInfo(FString::Printf(TEXT("RECOVERY_HEALTH kind=%d phase=before_hold health=%.6f setup_delta=%.6f impacts=%d"),Kind,HealthBeforeHold,HealthBeforeHold-Health,Car->ImpactCount));
        D->SetRecoveryHeld(true);
        for(int32 Frame=0;Frame<150;++Frame)
        {
            Tick(1);
            if(Trace)AddInfo(FString::Printf(TEXT("RECOVERY_FRAME kind=%d frame=%d global=%llu time=%.6f health=%.6f impacts=%d speed=%.6f up=%.6f ready=%.6f held=%.6f x=%.6f y=%.6f z=%.6f"),Kind,Frame,GFrameCounter,W->GetTimeSeconds(),Car->Health,Car->ImpactCount,Car->GetVelocity().Size(),Car->GetActorUpVector().Z,Car->RecoveryReadyAt,D->RecoveryStartedAt,Car->GetActorLocation().X,Car->GetActorLocation().Y,Car->GetActorLocation().Z));
        }
        AddInfo(FString::Printf(TEXT("RECOVERY_HEALTH kind=%d phase=after_hold health=%.6f hold_delta=%.6f impacts=%d"),Kind,Car->Health,Car->Health-HealthBeforeHold,Car->ImpactCount));
        AddInfo(FString::Printf(TEXT("RECOVERY_END kind=%d speed=%.2f up=%.2f cooldown=%.2f notice=%s"),Kind,Car->GetVelocity().Size(),Car->GetActorUpVector().Z,Car->RecoveryReadyAt-W->GetTimeSeconds(),*D->PickupNotice));
        TestTrue(TEXT("Two second hold restores upright vehicle"),Car->RecoveryReadyAt>W->GetTimeSeconds()&&Car->GetActorUpVector().Z>.9f);
        TestTrue(TEXT("Recovery never repairs or inflicts significant damage"),Car->Health<=HealthBeforeHold&&Car->Health>HealthBeforeHold-.3f);
        TestFalse(TEXT("Recovery obeys cooldown"),Car->RecoverUpright());
        D->Destroy();Car->Destroy();AI->Destroy();
    }
    TestEqual(TEXT("Every selected model receives all six ramp trials"),RampTrials,Kinds.Num()*6);
    TestEqual(TEXT("Every selected model receives coasting and held recovery"),RecoveryTrials,Kinds.Num());
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRQuickRecovery,"CrashEscape.Physics.QuickRecovery",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRQuickRecovery::RunTest(const FString&)
{
    auto* World=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_QuickRecovery")));
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    auto* State=World->SpawnActor<ACRGameState>();World->SetGameState(State);
    State->EndTime=10000;World->BeginPlay();State->HandleBeginPlay();

    auto Box=[&](const FVector& Position,const FVector& Extent)
    {
        auto* Actor=World->SpawnActor<AActor>();auto* Component=NewObject<UBoxComponent>(Actor);
        Actor->SetRootComponent(Component);Component->SetBoxExtent(Extent);
        Component->SetCollisionProfileName(TEXT("BlockAll"));Component->SetMobility(EComponentMobility::Static);
        Component->SetWorldLocation(Position);Component->RegisterComponent();
    };
    Box(FVector(0,0,-25),FVector(12000,12000,25));
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for(int32 Scenario=0;Scenario<5;++Scenario)
    {
        const FVector Start(0,Scenario*1400,390);
        auto* Car=World->SpawnActor<ACRVehicle>(Start,FRotator::ZeroRotator,Spawn);
        Car->Configure(ECRVehicleKind::Trap);
        auto* Driver=World->SpawnActor<ACRDriver>(Start+FVector(0,-320,0),FRotator::ZeroRotator,Spawn);
        auto* AI=World->SpawnActor<AAIController>();AI->Possess(Driver);
        TestTrue(TEXT("Driver enters fixture"),Driver->Enter(Car));
        if(Scenario!=2)
        {
            Car->SetActorRotation(FRotator(0,0,180),ETeleportType::TeleportPhysics);
            const double RoofBottom=Car->CabinCollision->Bounds.GetBox().Min.Z;
            Car->SetActorLocation(Start+FVector(0,0,(Scenario==1?260.:5.)-RoofBottom),
                false,nullptr,ETeleportType::TeleportPhysics);
        }
        if(Scenario==3)
        {
            // The fixture's overturned roof is on the ground. The upright
            // cabin would hit this ceiling at every nearby destination.
            Box(FVector(0,Start.Y,171),FVector(650,500,6));
        }
        Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
        Car->Collision->SetPhysicsAngularVelocityInRadians(Scenario==4?FVector(3,0,0):FVector::ZeroVector);
        const FVector Before=Car->GetActorLocation();
        const float Health=Car->Health;

        Driver->RequestQuickRecovery();
        if(Scenario==0)
        {
            TestTrue(TEXT("A single press restores the car before another frame"),Car->GetActorUpVector().Z>.9f);
            TestTrue(TEXT("Immediate recovery starts the normal 15-second cooldown"),Car->RecoveryReadyAt>=World->GetTimeSeconds()+14.9f);
            TestTrue(TEXT("Recovery stays close to the original contact"),FVector::Dist2D(Before,Car->GetActorLocation())<20.);
            Car->SetActorLocationAndRotation(Before,FRotator(0,0,180),false,nullptr,ETeleportType::TeleportPhysics);
            TestFalse(TEXT("Cooldown disallows another quick recovery"),Car->RecoverUpright(true));
        }
        else
        {
            TestEqual(TEXT("Airborne, upright, obstructed and actively rolling cars keep their positions"),Car->GetActorLocation(),Before);
            TestEqual(TEXT("A rejected recovery leaves the vehicle cooldown untouched"),Car->RecoveryReadyAt,0.f);
        }
        TestEqual(TEXT("Quick recovery preserves durability"),Car->Health,Health);
        Driver->Destroy();Car->Destroy();AI->Destroy();
    }
    World->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(World);World->DestroyWorld(false);
    return true;
}
#endif
