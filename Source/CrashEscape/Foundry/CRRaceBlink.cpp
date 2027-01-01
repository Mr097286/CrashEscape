#include "CRRaceBlink.h"
#include "CRFoundryRoad.h"
#include "CRFoundryRules.h"
#include "../CRGame.h"
#include "../CRMovingFleetData.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#endif

namespace CRRaceBlink
{
namespace
{
    constexpr double Prediction=.34; // seconds of clear running after arrival
    constexpr double Setbacks[]={3750.,3375.,4125.,3000.,4500.};

    // Test the full interval, not just the landing station. A transfer must
    // never return through a fork, the lap seam or a moving hazard.
    bool MainDeck(const FCRTrack& Track,double From,double Back)
    {
        const double L=Track.Length();
        const double Start=CRFoundryRules::Wrap(From,L);
        const double End=Start-Back;
        if(End<1100.||Start>L-950.)return false;
        for(int32 I=0;I<CRFoundryRules::TrapCount;++I)
        {
            const double Hazard=CRFoundryRules::Hazard(I,Track.River,Track.Polar).Position*L;
            if(Hazard>End-1450.&&Hazard<Start+1220.)return false;
        }
        double Alpha=0.;
        // The entire rollback span is much shorter than the shortest fork.
        if(Track.Branch((End-900.)/L,Alpha)||Track.Branch((Start+900.)/L,Alpha))return false;
        const FVector Ahead=Track.Rotation(From).Vector();
        const FVector Behind=Track.Rotation(From-Back).Vector();
        if(Ahead.Dot(Behind)<.895||FMath::Abs(Behind.Z)>.105)return false;
        return Track.Rotation(From-Back-400.).Vector().Dot(Track.Rotation(From-Back+400.).Vector())>.992;
    }

    // The box on the physical root is only a suspension belly. Use the full
    // authored wheel span and welded bodywork to reserve nose and side room.
    FVector Envelope(const ACRVehicle& Car)
    {
        FVector Half=Car.Collision->GetScaledBoxExtent();
        const FVector Scale=Car.GetActorScale3D().GetAbs();
        if(const auto* M=CRMovingFleet::Find(Car.Kind))Half=Half.ComponentMax(M->Extent*Scale);
        if(Car.CabinCollision)
        {
            const FVector Offset=Car.CabinCollision->GetRelativeLocation().GetAbs()*Scale;
            Half=Half.ComponentMax(Offset+Car.CabinCollision->GetScaledBoxExtent());
        }
        return Half;
    }
    struct FTraffic
    {
        FVector Location,Velocity;
        double Radius;
    };
    bool Conflict(const FTraffic& Other,const FVector& Location,const FVector& Velocity,double Radius)
    {
        const FVector A=Other.Location-Location;
        const FVector B=Other.Velocity-Velocity;
        const double Time=FMath::Clamp(-(A.X*B.X+A.Y*B.Y)/FMath::Max(1.,B.SizeSquared2D()),0.,Prediction);
        // Bounding discs also cover a sideways opponent and rotating wrecks.
        return (A+B*Time).SizeSquared2D()<FMath::Square(Radius+Other.Radius+64.);
    }

    bool Fit(const FCRTrack& Track,const ACRVehicle& Car,const FCollisionQueryParams& Query,
        const FVector& Half,const FQuat& Orientation,double Station,double Lane,FVector& Result)
    {
        UWorld* World=Car.GetWorld();
        const FVector Surface=Track.Point(Station,Lane);
        const FVector Vertical=FVector::UpVector;
        const FCollisionObjectQueryParams Floor(ECC_WorldStatic);
        FHitResult Centre;
        if(!World->LineTraceSingleByObjectType(Centre,Surface+Vertical*250.,Surface-Vertical*35.,Floor,Query)||
            Centre.bStartPenetrating||Centre.ImpactNormal.Z<.97||FMath::Abs(Centre.ImpactPoint.Z-Surface.Z)>6.)return false;
        // Solve for vertical displacement only. Steering, chassis pitch and
        // roll relative to the road are unchanged even on a grade transition.
        const FVector Scale=Car.GetActorScale3D();
        const FTransform Pose(Orientation,Centre.ImpactPoint,Scale);
        double Lift=-MAX_dbl,Lowest=MAX_dbl;
        for(int32 Wheel=0;Wheel<Car.WheelCount();++Wheel)
        {
            const FVector Foot=Pose.TransformPosition(Car.PhysicsContact(Wheel));
            const FVector Probe(Foot.X,Foot.Y,Surface.Z);
            FHitResult Hit;
            if(!World->LineTraceSingleByObjectType(Hit,Probe+Vertical*110.,Probe-Vertical*110.,Floor,Query)||
                Hit.bStartPenetrating||Hit.GetComponent()!=Centre.GetComponent()||Hit.ImpactNormal.Z<.97)return false;
            const double Gap=Hit.ImpactPoint.Z-Foot.Z;
            Lift=FMath::Max(Lift,Gap);Lowest=FMath::Min(Lowest,Gap);
        }
        if(Lift<20.||Lift>200.||Lift-Lowest>35.)return false;
        Result=Centre.ImpactPoint+Vertical*(Lift+1.5);
        // Reserve the entire silhouette above the asphalt, including a
        // margin beyond the doors. Keep the deck below the query volume.
        const double FloorClearance=6.;
        const FQuat Road=Track.Rotation(Station).Quaternion();
        const FVector X=Road.UnrotateVector(Orientation.GetAxisX()).GetAbs();
        const FVector Y=Road.UnrotateVector(Orientation.GetAxisY()).GetAbs();
        const FVector Z=Road.UnrotateVector(Orientation.GetAxisZ()).GetAbs();
        const FVector Size=X*Half.X+Y*Half.Y+Z*Half.Z;
        const double Height=.5*(Lift+Size.Z+22.-FloorClearance);
        const FVector Origin=Centre.ImpactPoint+Road.GetAxisZ()*(Height+FloorClearance);
        const FCollisionShape Bounds=FCollisionShape::MakeBox(FVector(Size.X+26.,Size.Y+23.,Height));
        return !World->OverlapBlockingTestByChannel(Origin,Road,ECC_PhysicsBody,Bounds,Query);
    }
}

bool Shift(const FCRTrack& Track,ACRVehicle& Car,TConstArrayView<ACRVehicle*> Cars,
    double From,double Lane,double& OutDistance,double& OutLane)
{
    if(!IsValid(&Car)||!Car.HasAuthority()||!Car.GetWorld()||!IsValid(Car.Collision.Get())||
        !Car.Collision->IsSimulatingPhysics()||Car.Health<=0.f||Car.bBombShattered||Car.IsTeleporting()||
        Car.IsPhasing()||Car.GroundedWheels<2||!FMath::IsFinite(From)||!FMath::IsFinite(Lane)||
        From<0.||FMath::Abs(Lane)>1110.)return false;
    const FVector Offset=Car.GetActorLocation()-Track.Point(From,Lane);
    if(Offset.SizeSquared2D()>FMath::Square(430.)||Offset.Z<20.||Offset.Z>205.)return false;
    const FQuat Source=Track.Rotation(From).Quaternion();
    const FQuat Attitude=Source.Inverse()*Car.GetActorQuat();
    if(Attitude.GetAxisZ().Z<.94)return false;
    const FVector Velocity=Car.Collision->GetPhysicsLinearVelocity();
    const FVector Spin=Car.Collision->GetPhysicsAngularVelocityInRadians();
    if(Velocity.ContainsNaN()||Spin.ContainsNaN())return false;
    const FVector LocalSpeed=Source.UnrotateVector(Velocity);
    // Reverse the travel frame around the new road normal. The chassis,
    // velocity and spin stay in the same relationship to the driver's inputs.
    if(LocalSpeed.X<=0.||Attitude.GetAxisX().X<=0.)return false;
    const FQuat Reverse(FVector::UpVector,UE_DOUBLE_PI);
    const FVector LocalSpin=Source.UnrotateVector(Spin);
    const FVector Half=Envelope(Car);
    const double Radius=Half.Size2D();
    TArray<FTraffic,TInlineAllocator<16>> Traffic;
    for(const ACRVehicle* Other:Cars)
    {
        if(Other==&Car||!IsValid(Other)||!IsValid(Other->Collision.Get())||Other->GetWorld()!=Car.GetWorld())continue;
        Traffic.Add(FTraffic{Other->GetActorLocation(),Other->Collision->GetPhysicsLinearVelocity(),Envelope(*Other).Size2D()});
    }
    FCollisionQueryParams Query(SCENE_QUERY_STAT(CRRaceBlink),false,&Car);
    if(Car.Driver)Query.AddIgnoredActor(Car.Driver.Get());
    const double Limit=FMath::Min(920.,1135.-Radius);
    if(Limit<0.)return false;
    const double Home=FMath::Clamp(Lane,-Limit,Limit);
    const double TowardsMiddle=Home>0.?-1.:1.;
    const double Alternatives[]={Home,Home+TowardsMiddle*390.,Home-TowardsMiddle*390.,0.,
                                 TowardsMiddle*710.,-TowardsMiddle*710.,TowardsMiddle*370.,-TowardsMiddle*370.};
    // Prefer a small change in rollback distance to an unexpected lane switch.
    for(int32 J=0;J<UE_ARRAY_COUNT(Alternatives);++J)
    {
        const double Side=Alternatives[J];
        if(FMath::Abs(Side)>Limit||FMath::Abs(Side-LocalSpeed.Y*Prediction)>Limit+35.)continue;
        bool Duplicate=false;
        for(int32 K=0;K<J;++K)if(FMath::Abs(Side-Alternatives[K])<15.)Duplicate=true;
        if(Duplicate)continue;
        for(double Back:Setbacks)
        {
            if(!MainDeck(Track,From,Back))continue;
            const double D=From-Back;
            const FQuat Destination=Track.Rotation(D).Quaternion()*Reverse;
            const FQuat Rotation=(Destination*Attitude).GetNormalized();
            const FVector Speed=Destination.RotateVector(LocalSpeed);
            FVector Location=Track.Point(D,Side);
            bool Busy=false;
            for(const auto& Other:Traffic)
                if(Conflict(Other,Location,Speed,Radius)){Busy=true;break;}
            if(Busy||!Fit(Track,Car,Query,Half,Rotation,D,Side,Location))continue;
            // TeleportPhysics avoids a synthetic 38-metre sweep or any reset
            // of drivetrain, damage, control inputs and active abilities.
            if(!Car.SetActorLocationAndRotation(Location,Rotation,false,nullptr,ETeleportType::TeleportPhysics))return false;
            Car.Collision->SetPhysicsLinearVelocity(Speed);
            Car.Collision->SetPhysicsAngularVelocityInRadians(Destination.RotateVector(LocalSpin));
            Car.Collision->WakeAllRigidBodies();
            Car.ForceNetUpdate();
            OutDistance=D;OutLane=Side;
            return true;
        }
    }
    return false;
}
}

#if WITH_DEV_AUTOMATION_TESTS
namespace CRRaceBlink
{
namespace
{
    // Use the real collision mesh and a live Chaos body. No race state,
    // scenery, human save or wallet is needed in this isolated world.
    struct FBlinkTestWorld
    {
        UWorld* W;
        FCRTrack Track;
        AActor* Course;
        FBlinkTestWorld(bool River,bool Port):Track(River)
        {
            Track.Polar=Port;
            W=UWorld::CreateWorld(EWorldType::Game,false);
            GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
            W->InitializeActorsForPlay(FURL());
            auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
            State->EndTime=7200.f;State->StartTime=-12.f;
            W->BeginPlay();State->HandleBeginPlay();
            Course=W->SpawnActor<AActor>();
            auto* Root=NewObject<USceneComponent>(Course);
            Course->SetRootComponent(Root);Root->SetMobility(EComponentMobility::Static);
            Root->RegisterComponent();
            Track.Build(Course);
        }
        ~FBlinkTestWorld()
        {
            W->bIsTearingDown=true;W->EndPlay(EEndPlayReason::Quit);
            GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
        }
        ACRVehicle* Place(ECRVehicleKind Kind,double Station,double Lane)
        {
            const FTransform Spawn(Track.Rotation(Station),Track.Point(Station,Lane,155.));
            ACRVehicle* C=W->SpawnActorDeferred<ACRVehicle>(ACRVehicle::StaticClass(),Spawn,nullptr,nullptr,
                ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            if(!C)return nullptr;
            C->bOnFoundryGrid=true;C->Kind=Kind;C->FinishSpawning(Spawn);
            C->ParkOnGround();C->GroundedWheels=C->WheelCount();
            return C;
        }
    };
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRaceBlinkTest,"CrashEscape.Foundry.Blink",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRaceBlinkTest::RunTest(const FString& Parameters)
{
    using namespace CRRaceBlink;
    TestTrue(TEXT("Reject a head-on collision in the arrival window"),
        Conflict({FVector(-2500.,0.,0.),FVector(3500.,0.,0.),245.},FVector::ZeroVector,FVector(-3500.,0.,0.),245.));
    TestTrue(TEXT("Intercepting car approaching from behind is unsafe"),
        Conflict({FVector(-1300.,0.,0.),FVector(6100.,0.,0.),245.},FVector::ZeroVector,FVector(3300.,0.,0.),245.));
    TestFalse(TEXT("Same spacing is safe when speeds match"),
        Conflict({FVector(-1300.,0.,0.),FVector(3300.,0.,0.),245.},FVector::ZeroVector,FVector(3300.,0.,0.),245.));
    for(int32 CourseIndex=0;CourseIndex<3;++CourseIndex)
    {
        const bool River=CourseIndex==1,Port=CourseIndex==2;
        FBlinkTestWorld Batch(River,Port);
        const FCRTrack& Track=Batch.Track;
        const double L=Track.Length();
        TestFalse(TEXT("Cannot cross the finish line"),MainDeck(Track,2.*L+1200.,3750.));
        TestFalse(TEXT("Cannot jump across a ramp"),MainDeck(Track,((River||Port)?.25:.46)*L,3750.));
        TestFalse(TEXT("Cannot land on a trap"),MainDeck(Track,CRFoundryRules::Hazard(0,River,Port).Position*L+3750.,3750.));
        for(int32 Site=0;Site<2;++Site)
        {
            const double T=CRFoundryRules::BlinkAt(Site,River,Port);
            if(River&&Site==1){
                // Even with a three second reaction delay at 130 km/h,
                // the default landing direction must leave a car-width margin.
                const double Exit=T*L-3750.;
                const auto Origin=Track.Point(Exit,460.);
                const auto Axis=Track.Rotation(Exit).Vector();
                for(int Step=1;Step<=11;++Step){
                    double Lateral=0.;
                    Track.Project(Origin-Axis*(1000.*Step),Lateral);
                    TestTrue(TEXT("Clear approach to second Rift U-turn"),FMath::Abs(Lateral)<1000.);
                }
            }
            const double From=(3.+T)*L,Lane=Site?-423.:360.;
            const FQuat Frame=Track.Rotation(From).Quaternion();
            ACRVehicle* Car=Batch.Place(Site?ECRVehicleKind::Rocket:ECRVehicleKind::Tesak,From,Lane);
            if(!TestNotNull(TEXT("Live racing vehicle"),Car))return false;
            const FQuat Pose=FRotator(.25,6.,-.27).Quaternion();
            Car->SetActorRotation(Frame*Pose,ETeleportType::TeleportPhysics);
            Car->Health=73.5f;Car->CurrentGear=4;Car->SetDriveInput(.69f,-.2f);
            const FVector Velocity(3530.,73.,-1.),Spin(.012,-.015,.255);
            Car->Collision->SetPhysicsLinearVelocity(Frame.RotateVector(Velocity));
            Car->Collision->SetPhysicsAngularVelocityInRadians(Frame.RotateVector(Spin));
            const FTransform Before=Car->GetActorTransform();
            double Station=-1.,Side=-2.;
            TArray<ACRVehicle*> Field={nullptr,Car};
            const bool Moved=Shift(Track,*Car,Field,From,Lane,Station,Side);
            TestTrue(*FString::Printf(TEXT("Safe landing on %s at %.3f"),Port?TEXT("Port"):River?TEXT("Rift"):TEXT("Pass"),T),Moved);
            if(Moved)
            {
                TestTrue(TEXT("Rollback remains within 30 to 45 m"),From-Station>=3000.&&From-Station<=4500.);
                TestTrue(TEXT("Absolute lap and original lane retained"),Station>3.*L&&Side==Lane);
                const FQuat RoadFrame=Track.Rotation(Station).Quaternion();
                const FQuat Target=RoadFrame*FQuat(FVector::UpVector,UE_DOUBLE_PI);
                TestTrue(TEXT("Car faces oncoming traffic"),(RoadFrame.GetAxisX()|Car->GetActorForwardVector())<-.98);
                TestTrue(TEXT("Motion goes towards oncoming racers"),(RoadFrame.GetAxisX()|Car->Collision->GetPhysicsLinearVelocity())< -3510.);
                TestTrue(TEXT("Speed new and old are equal"),FMath::IsNearlyEqual(Car->Collision->GetPhysicsLinearVelocity().Size(),Velocity.Size(),.01));
                TestTrue(TEXT("Same slip angle relative to the opposite travel direction"),(Target.Inverse()*Car->GetActorQuat()).Equals(Pose,.0001));
                const FVector NewVelocity=Target.UnrotateVector(Car->Collision->GetPhysicsLinearVelocity());
                const FVector NewSpin=Target.UnrotateVector(Car->Collision->GetPhysicsAngularVelocityInRadians());
                TestTrue(TEXT("Speed and lateral inertia retained"),NewVelocity.Equals(Velocity,.01));
                TestTrue(TEXT("Angular velocity retained"),NewSpin.Equals(Spin,.0001));
                TestTrue(TEXT("Health and controls unchanged"),Car->Health==73.5f&&Car->CurrentGear==4&&Car->SteeringInput==-.2f);
                double Offset=0.;
                const double Projected=Track.Project(Car->GetActorLocation(),Offset);
                TestTrue(TEXT("Pose agrees with reported route position"),
                    FMath::Abs(CRFoundryRules::Shortest(Projected-Station,L))<20.&&FMath::Abs(Side-Offset)<1.);
            }
            Car->SetActorTransform(Before,false,nullptr,ETeleportType::TeleportPhysics);
            Car->Collision->SetPhysicsLinearVelocity(Frame.RotateVector(Velocity));
            Car->GroundedWheels=0;
            TestFalse(TEXT("Airborne activation rejected"),Shift(Track,*Car,Field,From,Lane,Station,Side));
            Car->GroundedWheels=4;
            if(!Site)
            {
                auto* Other=Batch.Place(ECRVehicleKind::Armored,From-3750.,Lane);
                if(!TestNotNull(TEXT("Traffic blocker"),Other))return false;
                Field.Add(Other);
                const bool Detour=Shift(Track,*Car,Field,From,Lane,Station,Side);
                TestTrue(TEXT("Uses a different space if the ideal landing is occupied"),Detour);
                if(Detour)TestTrue(TEXT("Bodies have clearance"),FVector::Dist2D(Car->GetActorLocation(),Other->GetActorLocation())>535.);
                Field.Pop();Other->Destroy();
                Car->SetActorTransform(Before,false,nullptr,ETeleportType::TeleportPhysics);
                Car->Collision->SetPhysicsLinearVelocity(Frame.RotateVector(Velocity));
            }
            // Block the whole search band, including alternate lanes.
            auto* Wall=NewObject<UBoxComponent>(Batch.Course);
            Wall->SetMobility(EComponentMobility::Static);Wall->SetCollisionProfileName(TEXT("BlockAll"));
            Wall->SetBoxExtent(FVector(1300.,1900.,275.));
            Wall->SetWorldLocationAndRotation(Track.Point(From-3750.,0.,112.),Track.Rotation(From-3750.));
            Wall->RegisterComponent();
            const auto Saved=Car->GetActorTransform();
            const auto V=Car->Collision->GetPhysicsLinearVelocity();
            Station=-52.;Side=66.;
            TestFalse(TEXT("Blocked road rejects the blink"),Shift(Track,*Car,Field,From,Lane,Station,Side));
            TestTrue(TEXT("Safe refusal is a no-op"),Car->GetActorTransform().Equals(Saved,.01)&&
                Car->Collision->GetPhysicsLinearVelocity().Equals(V,.01)&&Station==-52.&&Side==66.);
            Wall->DestroyComponent();Car->Destroy();
        }
    }
    return true;
}
#endif