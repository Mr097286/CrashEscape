#include "CRChassisResponse.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CRGame.h"
#include "CRDriveCharacter.h"
#include "CRGameplayExperiments.h"
#include "CRMovingFleetData.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

namespace
{
    struct FChassisTestRoad
    {
        UWorld* W;
        AActor* Floor;
        UBoxComponent* Road;
        FActorSpawnParameters Spawn;

        FChassisTestRoad()
        {
            W=UWorld::CreateWorld(EWorldType::Game,false);
            GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
            W->InitializeActorsForPlay(FURL());
            auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
            State->StartTime=-3;State->EndTime=10000;State->GameplayFeatures=CRGameplay::All;
            W->BeginPlay();State->HandleBeginPlay();
            Floor=W->SpawnActor<AActor>();
            Road=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Road);
            Road->SetBoxExtent(FVector(25000,25000,30));Road->SetWorldLocation({0,0,-30});
            Road->SetCollisionProfileName(TEXT("BlockAll"));Road->SetCollisionObjectType(ECC_WorldStatic);
            Road->RegisterComponent();
            Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        }
        void Step(){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60.f);}
        ~FChassisTestRoad()
        {
            W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRoadRackTest,"CrashEscape.Control.RoadRackAndSupport",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRoadRackTest::RunTest(const FString&)
{
    using namespace CRChassisResponse;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        const float Soft=.04f+CRDriveCharacter::For(Model.Kind).Curve;
        for(bool Circuit:{false,true})
        {
            TestEqual(TEXT("Centre"),RackDemand(0,Soft,3100,Circuit),0.f);
            TestEqual(TEXT("Lock"),RackDemand(1,Soft,3100,Circuit),1.f);
            TestEqual(TEXT("Parking unchanged"),RackDemand(.5f,Soft,100,Circuit),.5f*(1.f-.5f*Soft));
            TestTrue(TEXT("More high-speed steering at half travel"),
                RackDemand(.5f,Soft,3100,Circuit)>.5f*(1.f-.5f*Soft)+.06f);
            float Last=0;
            bool Progressive=true;
            for(int32 I=1;I<=100;++I)
            {
                const float Positive=RackDemand(I*.01f,Soft,3100,Circuit);
                Progressive&=Positive>Last&&Positive<=1.f&&Positive==-RackDemand(-I*.01f,Soft,3100,Circuit);
                Last=Positive;
            }
            TestTrue(TEXT("Both rack directions are monotonic"),Progressive);
        }
    }
    TestTrue(TEXT("Keyboard entry shortens at road speed"),EntryRate(3100,true)>1.1f&&EntryRate(200,true)==1.f);
    TestTrue(TEXT("Load on both sides reduces the roll moment"),RollShare(.32f,.68f,2000,.04f,.25f,.1f,1,true)>.2f);
    TestEqual(TEXT("No roll correction in flight"),RollShare(0,0,2000,.04f,.25f,.1f,1,true),0.f);
    TestEqual(TEXT("No correction on one wheel bank"),RollShare(0,.7f,2000,.04f,.25f,.1f,1,true),0.f);
    TestEqual(TEXT("Hit recovery leaves the body free"),RollShare(.5f,.5f,2000,.04f,.25f,.1f,0,true),0.f);
    TestEqual(TEXT("A tumbling car can keep rolling"),RollShare(.3f,.6f,2000,.04f,2.f,.1f,1,true),0.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPedalRoadTest,"CrashEscape.Control.PedalsAndMixedGrip",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPedalRoadTest::RunTest(const FString&)
{
    using namespace CRChassisResponse;
    for(int Fps:{20,30,60,120})
    {
        const float Dt=1.f/Fps;
        for(bool Circuit:{false,true})
        {
            float Throttle=1.f,Pressure=0.f;
            Pedals(Throttle,Pressure,-1.f,true,3.f,2000.f,Dt,Circuit);
            TestTrue(TEXT("Throttle to brake has no dead frame"),Throttle==0.f&&Pressure>.5f);
            for(int I=1;I<Fps/10;++I)Pedals(Throttle,Pressure,-1.f,true,3.f,2000.f,Dt,Circuit);
            TestTrue(TEXT("Full braking by 100 ms"),Pressure>.999f&&Throttle==0.f);
            Pedals(Throttle,Pressure,-.24f,true,3.f,300.f,Dt,Circuit);
            TestTrue(TEXT("Partial brake releases excess pressure"),FMath::IsNearlyEqual(Pressure,.24f));
            Pedals(Throttle,Pressure,-1.f,false,3.f,20.f,Dt,Circuit);
            TestTrue(TEXT("Reverse starts with fresh spool"),Pressure==0.f&&FMath::IsNearlyEqual(Throttle,-3.f*Dt));
            Pedals(Throttle,Pressure,1.f,false,3.f,0.f,Dt,Circuit);
            TestTrue(TEXT("Launch never carries wrong-sign torque"),FMath::IsNearlyEqual(Throttle,3.75f*Dt));
        }
        float Angle=0.f;
        for(int I=0;I<Fps/10;++I)Angle+=RackTravel(6.f-Angle,6.f,2600.f,Dt/.08f,false);
        const float OneStep=RackTravel(6.f,6.f,2600.f,.1f/.08f,false);
        TestTrue(TEXT("Same high speed travel after 100 ms"),FMath::IsNearlyEqual(Angle,OneStep,.0001f));
    }
    const float Tap=RackTravel(6.f,6.f,2600.f,.25f,false);
    const float Return=RackTravel(6.f,6.f,2600.f,.25f,true);
    TestTrue(TEXT("Short taps gentler than countersteering"),Tap>0.f&&Tap<Return*.8f);
    TestEqual(TEXT("Parking retains full response"),RackTravel(6.f,6.f,0.f,.25f,false),Return);
    FRoadContact Split;
    Split.Add(750.f,1.4f,22.f);Split.Add(250.f,.6f,11.f);Split.Add(0.f,.2f,3.f);
    TestTrue(TEXT("Loaded tyres determine grip and yaw"),FMath::IsNearlyEqual(Split.Grip(0.f,.016f),1.2f)&&
        FMath::IsNearlyEqual(Split.SteeringAuthority(),.875f));
    TestTrue(TEXT("Grip falls faster than it recovers"),1.4f-Split.Grip(1.4f,.02f)>Split.Grip(1.f,.02f)-1.f);
    TestEqual(TEXT("Airborne patches reset road grip"),FRoadContact().Grip(1.4f,.016f),0.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRServiceRoadTest,"CrashEscape.Control.ServiceTransition",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRServiceRoadTest::RunTest(const FString&)
{
    FChassisTestRoad T;
    for(bool Circuit:{false,true})
    {
        auto* Car=T.W->SpawnActor<ACRVehicle>(FVector(0,0,140),FRotator::ZeroRotator,T.Spawn);
        Car->bOnFoundryGrid=Circuit;Car->Configure(ECRVehicleKind::Barracuda);Car->ParkOnGround();
        auto* Driver=T.W->SpawnActor<ACRDriver>(FVector(0,-320,125),FRotator::ZeroRotator,T.Spawn);
        auto* AI=T.W->SpawnActor<AAIController>();AI->Possess(Driver);
        TestTrue(TEXT("Driver takes control"),Driver->Enter(Car));
        for(int I=0;I<60;++I){Car->SetDriveInput(0.f,0.f);T.Step();}
        for(int I=0;I<60;++I){Car->SetDriveInput(1.f,0.f);T.Step();}
        const float LaunchSpeed=Car->GetVelocity().Size2D();
        Car->CurrentGear=3;
        Car->Collision->SetPhysicsLinearVelocity(Car->GetActorForwardVector()*1800.);
        const auto Start=Car->GetActorLocation();
        const auto Forward=Car->GetActorForwardVector();
        float First=0.f,After=0.f,Stop=0.f;
        int Tick=0;
        for(;Tick<300;++Tick)
        {
            Car->SetDriveInput(-1.f,0.f);T.Step();
            const float V=FVector::DotProduct(Car->GetVelocity(),Forward);
            if(Tick==0)First=V;
            if(Tick==5)After=V;
            if(V<=0.f){Stop=FVector::DotProduct(Car->GetActorLocation()-Start,Forward);break;}
        }
        AddInfo(FString::Printf(TEXT("ROAD_BRAKE circuit=%d launch1=%.3f first=%.3f at100ms=%.3f stop_cm=%.2f frames=%d"),
            Circuit,LaunchSpeed,First,After,Stop,Tick+1));
        TestTrue(TEXT("Brakes without first accelerating"),First<1800.f&&After<First-30.f);
        TestTrue(TEXT("Brakes before engaging reverse"),Tick<300&&Stop>0.f&&Car->CurrentGear==-1);
        TestTrue(TEXT("No instability while stopping"),Car->GetActorUpVector().Z>.95);
        Driver->Destroy();AI->Destroy();Car->Destroy();T.Step();
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRVanObstacleTest,"CrashEscape.Control.VanObstacle",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRVanObstacleTest::RunTest(const FString&)
{
    FChassisTestRoad T;
    for(int Fps:{60,30,120})
    {
        auto* Car=T.W->SpawnActor<ACRVehicle>(FVector(0,0,160),FRotator::ZeroRotator,T.Spawn);
        Car->Configure(ECRVehicleKind::Rocket);Car->ParkOnGround();
        auto* Driver=T.W->SpawnActor<ACRDriver>(FVector(0,-320,125),FRotator::ZeroRotator,T.Spawn);
        auto* AI=T.W->SpawnActor<AAIController>();AI->Possess(Driver);
        TestTrue(TEXT("Driver takes van"),Driver->Enter(Car));
        auto Tick=[&](float Gas){Car->SetDriveInput(Gas,0);++GFrameCounter;T.W->Tick(LEVELTICK_All,1.f/Fps);};
        for(int I=0;I<Fps*2;++I)Tick(0);
        auto* Prop=T.W->SpawnActor<AActor>();
        auto* Box=NewObject<UBoxComponent>(Prop);Prop->SetRootComponent(Box);
        Box->SetBoxExtent({25,80,40});Box->SetCollisionProfileName(TEXT("BlockAll"));
        Box->SetCollisionObjectType(ECC_PhysicsBody);Box->SetMobility(EComponentMobility::Movable);
        Box->SetWorldLocation({1400,0,40});Box->RegisterComponent();
        Box->SetSimulatePhysics(true);Box->SetMassOverrideInKg(NAME_None,25,true);Box->SetUseCCD(true);
        Car->CurrentGear=2;Car->Collision->SetPhysicsLinearVelocity({1000,0,0});
        float Peak=0.f,MinUp=1.f;
        // Driving already charges continuous wear. Measure it during the
        // unobstructed first half-second, at this same fixed physics rate.
        const float Start=Car->Health;
        float Wear=0.f;
        for(int I=0;I<3*Fps;++I)
        {
            Tick(.2f);Peak=FMath::Max(Peak,float(Box->GetPhysicsLinearVelocity().X));
            MinUp=FMath::Min(MinUp,float(Car->GetActorUpVector().Z));
            if(I+1==Fps/2)Wear=Start-Car->Health;
        }
        const float HitLoss=Start-Car->Health-6.f*Wear;
        AddInfo(FString::Printf(TEXT("ROAD_PROP fps=%d peak=%.1f position=%s collision_hp=%.4f up=%.4f"),
            Fps,Peak,*Box->GetComponentLocation().ToString(),HitLoss,MinUp));
        TestTrue(TEXT("Van engages the obstacle and keeps driving"),Peak>100.f&&Box->GetComponentLocation().X>1550.&&Car->GetActorLocation().X>2200.);
        TestTrue(TEXT("No jump or damage from light box"),MinUp>.95f&&FMath::Abs(HitLoss)<.001f&&Car->Dents.IsEmpty());
        Prop->Destroy();Driver->Destroy();AI->Destroy();Car->Destroy();T.Step();
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRLightBodyworkTest,"CrashEscape.Damage.LightBodywork",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRLightBodyworkTest::RunTest(const FString&)
{
    FChassisTestRoad T;
    for(float DeltaV:{75.f,550.f})
    {
        auto* Car=T.W->SpawnActor<ACRVehicle>(FVector(0,0,500),FRotator::ZeroRotator,T.Spawn);
        Car->Configure(ECRVehicleKind::Barracuda);Car->bCoasting=true;
        Car->Collision->SetPhysicsLinearVelocity(FVector(680,0,0));
        Car->PhysicsDrive(1.f/60.f);
        const FVector Point=Car->GetActorTransform().TransformPosition({200,35,55});
        const FVector Impulse(-DeltaV*Car->Collision->GetMass(),0,0);
        const FHitResult Hit(T.Floor,T.Road,Point,FVector(-1,0,0));
        Car->PhysicsHit(Car->Collision,T.Floor,T.Road,Impulse,Hit);
        TestEqual(TEXT("Only a solid bump marks metal"),Car->Dents.Num(),DeltaV>160.f?1:0);
        if(!Car->Dents.IsEmpty())
        {
            const FVector Push=Car->Dents[0].Push;
            TestTrue(TEXT("Shallow localized crease"),Push.Size()>0.&&Push.Size()<5.);
            Car->PhysicsHit(Car->Collision,T.Floor,T.Road,Impulse,Hit);
            TestTrue(TEXT("Duplicate report leaves one crease"),Car->Dents.Num()==1&&Push==Car->Dents[0].Push);
        }
        TestTrue(TEXT("No health, panel or velocity charge for a light crease"),
            Car->Health==Car->MaxHealth()&&Car->ImpactCount==0&&Car->GetVelocity().Equals({680,0,0},.01));
        Car->Destroy();
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRSlideTest,"CrashEscape.Control.SlideExit",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRSlideTest::RunTest(const FString&)
{
    FChassisTestRoad T;
    for(auto Kind:{ECRVehicleKind::Barracuda,ECRVehicleKind::Klin,ECRVehicleKind::Rocket})
    for(int Rate:{30,60,120})for(int Dir:{-1,1})
    {
        auto* Car=T.W->SpawnActor<ACRVehicle>(FVector(0,0,140),FRotator::ZeroRotator,T.Spawn);
        Car->bOnFoundryGrid=true;Car->Configure(Kind);Car->ParkOnGround();
        auto* D=T.W->SpawnActor<ACRDriver>(FVector(0,-320,125),FRotator::ZeroRotator,T.Spawn);
        auto* AI=T.W->SpawnActor<AAIController>();AI->Possess(D);
        TestTrue(TEXT("Driver takes the wheel"),D->Enter(Car));
        for(int I=0;I<60;++I){Car->SetDriveInput(0,0);T.Step();}
        Car->CurrentGear=4;
        Car->Collision->SetPhysicsLinearVelocity(Car->GetActorForwardVector()*2400.);
        float Peak=0.f,Exit=0.f,MinUp=1.f,Release=0.f;
        for(int I=0;I<Rate*2;++I)
        {
            const float Time=float(I)/Rate;
            Car->bHandbrake=Time>=.2f&&Time<.6f;
            Car->SetDriveInput(.52f,Dir*(Time<.6f?.95f:Time<.8f?-.38f:0.f));
            ++GFrameCounter;T.W->Tick(LEVELTICK_All,1.f/Rate);
            const FVector V=Car->GetActorQuat().UnrotateVector(Car->GetVelocity());
            const float Angle=FMath::Abs(FMath::RadiansToDegrees(FMath::Atan2(V.Y,V.X)));
            if(I==Rate*3/5-1)Release=V.X*.036f;
            Peak=FMath::Max(Peak,Angle);
            MinUp=FMath::Min(MinUp,float(Car->GetActorUpVector().Z));
            if(Time>=1.3f)Exit=FMath::Max(Exit,Angle);
        }
        AddInfo(FString::Printf(TEXT("SLIDE_EXIT kind=%d hz=%d side=%d peak=%.3f exit=%.3f release=%.2f up=%.3f"),
            int(Kind),Rate,Dir,Peak,Exit,Release,MinUp));
        TestTrue(TEXT("Handbrake arc stays controlled"),Peak>4.f&&Peak<19.f&&Release>35.f&&Release<86.f&&MinUp>.91f);
        TestTrue(TEXT("Countersteer recovers without impact damage"),Exit<3.f&&Car->ImpactCount==0);
        D->Destroy();AI->Destroy();Car->Destroy();T.Step();
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRoadRecoveryTest,"CrashEscape.Physics.CircuitRecovery",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRoadRecoveryTest::RunTest(const FString&)
{
    FChassisTestRoad T;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    for(int Scenario=0;Scenario<3;++Scenario)
    for(int Sign:{-1,1})
    {
        auto* Car=T.W->SpawnActor<ACRVehicle>(FVector(0,0,140),FRotator::ZeroRotator,T.Spawn);
        Car->bOnFoundryGrid=true;Car->Configure(Model.Kind);Car->ParkOnGround();
        auto* D=T.W->SpawnActor<ACRDriver>(FVector(0,-320,125),FRotator::ZeroRotator,T.Spawn);
        auto* AI=T.W->SpawnActor<AAIController>();AI->Possess(D);
        TestTrue(TEXT("Driver takes the wheel"),D->Enter(Car));
        for(int I=0;I<40;++I){Car->SetDriveInput(0,0);T.Step();}
        Car->CurrentGear=4;
        const double Initial=Scenario==2?2600.:3550.;
        Car->Collision->SetPhysicsLinearVelocity(Car->GetActorForwardVector()*Initial);
        if(Scenario==2){
            Car->Collision->SetPhysicsAngularVelocityInRadians(FVector(0,0,-Sign*.7));
            Car->ImpactRecoveryUntil=T.W->GetTimeSeconds()+.28f;
        }
        Car->Collision->WakeAllRigidBodies();
        float Peak=0.f,Correction=9.f,Speed=0.f;
        int Support=0;
        for(int I=0;I<120;++I){
            Car->SetDriveInput(Scenario==1&&I>=20?-1.f:.55f,Sign);T.Step();
            Peak=FMath::Max(Peak,float(FMath::Abs(Car->GetActorRotation().Roll)));
            if(Car->GroundedWheels>=3)++Support;
            if(Car->Collision->GetPhysicsAngularVelocityInRadians().Z*Sign>.01)Correction=FMath::Min(Correction,(I+1)/60.f);
            if(I==89)Speed=Car->GetVelocity().Size2D();
        }
        const FString Case=FString::Printf(TEXT("ROAD_CASE kind=%d scene=%d direction=%d roll=%.2f support=%d correction=%.3f speed=%.1f"),int(Model.Kind),Scenario,Sign,Peak,Support,Correction,Speed*.036f);
        AddInfo(Case);
        TestTrue(Case,Peak<17.f&&Support>=105&&Correction<.65f&&(Scenario!=1||Speed<Initial*.80));
        D->Destroy();AI->Destroy();Car->Destroy();T.Step();
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRoadTurnTest,"CrashEscape.Physics.CircuitTurnIn",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRoadTurnTest::RunTest(const FString&)
{
    FChassisTestRoad T;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        auto* Car=T.W->SpawnActor<ACRVehicle>(FVector(0,0,140),FRotator::ZeroRotator,T.Spawn);
        Car->bOnFoundryGrid=true;Car->Configure(Model.Kind);Car->ParkOnGround();
        auto* D=T.W->SpawnActor<ACRDriver>(FVector(0,-320,125),FRotator::ZeroRotator,T.Spawn);
        auto* AI=T.W->SpawnActor<AAIController>();AI->Possess(D);
        TestTrue(TEXT("Driver takes the wheel"),D->Enter(Car));
        for(int32 I=0;I<40;++I){Car->SetDriveInput(0,0);T.Step();}
        Car->CurrentGear=4;
        Car->Collision->SetPhysicsLinearVelocity(Car->GetActorForwardVector()*2600.);
        Car->Collision->WakeAllRigidBodies();
        const float Start=Car->GetActorRotation().Yaw;
        float PeakRoll=0.f;
        int32 Supported=0;
        for(int32 I=0;I<60;++I)
        {
            Car->SetDriveInput(.24f,.5f);T.Step();
            PeakRoll=FMath::Max(PeakRoll,float(FMath::Abs(Car->GetActorRotation().Roll)));
            if(Car->GroundedWheels>=3)++Supported;
        }
        const float Yaw=FMath::FindDeltaAngleDegrees(Start,float(Car->GetActorRotation().Yaw));
        AddInfo(FString::Printf(TEXT("ROAD_TURN kind=%d yaw=%.2f peak_roll=%.2f support=%d/60"),
            int32(Model.Kind),Yaw,PeakRoll,Supported));
        TestTrue(TEXT("Half stick turns into the bend with support"),Yaw>2.f&&PeakRoll<12.f&&Supported>=54);
        TestTrue(TEXT("No crash from steering"),Car->Dents.IsEmpty()&&Car->ImpactCount==0);
        D->Destroy();AI->Destroy();Car->Destroy();T.Step();
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRCornerLandingTest,"CrashEscape.Damage.CornerLanding",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRCornerLandingTest::RunTest(const FString&)
{
    FChassisTestRoad T;
    for(float Roll:{0.f,120.f,-120.f,180.f})
    {
        auto* Car=T.W->SpawnActor<ACRVehicle>(FVector(0,0,3700),FRotator(0,0,Roll),T.Spawn);
        Car->bOnFoundryGrid=true;Car->Configure(ECRVehicleKind::Hornet);Car->bCoasting=true;
        const auto Cabin=CRMovingFleet::IntegratedHull(Car->Kind);
        const float Side=Roll<0.f?-1.f:1.f;
        const FVector Local=Roll==0.f?Car->PhysicsContact(0):
            Cabin.GetLocation()+Cabin.GetScale3D()*FVector(-.61,.80*Side,1.);
        const FVector Point=Car->GetActorTransform().TransformPosition(Local);
        Car->Collision->SetPhysicsLinearVelocity({1450,0,-2000});
        Car->PhysicsDrive(1.f/60.f);
        const FVector After(1150,0,50);
        Car->Collision->SetPhysicsLinearVelocity(After);
        auto Hit=[&](){Car->PhysicsHit(Car->Collision,T.Floor,T.Road,FVector(0,0,1300000),
            FHitResult(T.Floor,T.Road,Point,FVector::UpVector));};
        Hit();
        const float Remaining=Car->Health;
        if(Roll==0.f)
            TestTrue(TEXT("Tyres absorb a normal landing"),Car->Dents.IsEmpty()&&Remaining==Car->MaxHealth());
        else
        {
            TestTrue(TEXT("Rollover health charge remains bounded"),Remaining<Car->MaxHealth()&&Car->MaxHealth()-Remaining<4.5f);
            if(TestEqual(TEXT("One dent for the roof contact"),Car->Dents.Num(),1))
            {
                const auto Mark=Car->Dents[0];
                TestTrue(TEXT("Crush at the correct roof rail"),Side*Mark.Point.Y>30.&&Mark.Push.Z<-5.);
                Hit();
                TestTrue(TEXT("Same manifold cannot deepen the mark twice"),Car->Dents.Num()==1&&Car->Dents[0].Push==Mark.Push);
                TestEqual(TEXT("Repeating a solver report cannot charge HP twice"),Car->Health,Remaining);
            }
        }
        TestTrue(TEXT("Damage preserves post-solver velocity"),Car->GetVelocity().Equals(After,.01));
        Car->Destroy();
    }
    return true;
}
#endif
