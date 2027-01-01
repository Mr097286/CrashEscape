#if WITH_DEV_AUTOMATION_TESTS
#include "CRYardSide.h"
#include "CRGame.h"
#include "CRTrackProp.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRYardRoadsideTest,"CrashEscape.Yard.TyresAndShutters",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRYardRoadsideTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);
    S->StartTime=-3;S->EndTime=1000;
    W->BeginPlay();S->HandleBeginPlay();
    auto* Floor=W->SpawnActor<AActor>();
    auto* Ground=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Ground);
    Ground->SetBoxExtent(FVector(13500,13500,30));Ground->SetWorldLocation(FVector(0,0,-30));
    Ground->SetCollisionProfileName(TEXT("BlockAll"));Ground->RegisterComponent();
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const FRotator Yaw(0,36,0);
    auto* Rack=W->SpawnActor<ACRYardTyres>(FVector(0,0,0),Yaw,Spawn);
    auto* Bays=W->SpawnActor<ACRYardBays>(FVector(4550,0,730),Yaw,Spawn);
    auto* Car=W->SpawnActor<ACRVehicle>(FVector(0,0,250),Yaw,Spawn);
    Car->Configure(ECRVehicleKind::Hornet);Car->bCoasting=true;
    auto Pass=[&](AActor* A,double X,double Y,double Speed)
    {
        Car->SetActorLocationAndRotation(A->GetActorTransform().TransformPosition({X,Y,90}),Yaw,false,nullptr,ETeleportType::TeleportPhysics);
        Car->Collision->SetPhysicsLinearVelocity(Yaw.RotateVector({Speed,0,0}));
        Car->Collision->WakeAllRigidBodies();
    };
    auto Step=[&](int N){for(int I=0;I<N;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60.f);}};
    Pass(Rack,0,566,0);Rack->Tick(.05f);
    TestFalse(TEXT("Parked vehicle cannot trip the release"),Rack->IsReleased());
    Pass(Rack,-1450,566,1590);Step(183);
    TestTrue(TEXT("Car passes the release strip"),Rack->IsReleased());
    Pass(Rack,120,565,400);Rack->Tick(.05f);
    int32 Count=0,OnRoad=0;
    for(TActorIterator<ACRTrackProp> It(W);It;++It)if(It->ActorHasTag(TEXT("CR_YardRubber")))
    {
        ++Count;
        const FVector P=Rack->GetActorTransform().InverseTransformPosition(It->GetActorLocation());
        TestTrue(TEXT("Tyre goes to physics without a teleport"),It->bRubber&&It->Body->IsSimulatingPhysics()&&P.Z>0.&&P.Z<500.);
        if(P.Y>580)++OnRoad;
    }
    TestEqual(TEXT("One rack, one batch"),Count,5);
    TestTrue(TEXT("All released tyres roll clear of the rack"),OnRoad==5);
    Pass(Bays,-30,-330,590);Bays->Tick(.05f);
    TestEqual(TEXT("Occupant keeps shutter up"),Bays->Opening(),0.f);
    Pass(Bays,1500,-330,0);
    auto* Walker=W->SpawnActor<ACRDriver>(Bays->GetActorTransform().TransformPosition({0,-330,100}),Yaw,Spawn);
    for(int I=0;I<18;++I)Bays->Tick(.05f);
    TestEqual(TEXT("A walker under the leaf blocks travel"),Bays->Opening(),0.f);
    Walker->Destroy();
    for(int I=0;I<18;++I)Bays->Tick(.05f);
    TestEqual(TEXT("Opposite lane opens"),Bays->Opening(),1.f);
    Pass(Bays,35,330,-500);Bays->Tick(.05f);
    Pass(Bays,-1500,330,0);
    for(int I=0;I<18;++I)Bays->Tick(.05f);
    TestEqual(TEXT("Reverse passage reopens first lane"),Bays->Opening(),0.f);
    // A real impact with the closed leaf must open the lane. The collision
    // callback also distinguishes a tap from an old dent on a parked car.
    Pass(Bays,-440,330,410);Step(40);
    TestFalse(TEXT("Slow contact keeps the shutter intact"),Bays->IsBroken());
    Pass(Bays,-530,330,2200);Step(20);
    TestTrue(TEXT("Direct impact breaks the right leaf"),Bays->IsBroken());
    Pass(Bays,0,330,0);
    for(int I=0;I<380;++I)Bays->Tick(.05f);
    TestTrue(TEXT("Restock waits for a clear lane"),Bays->IsBroken());
    Pass(Bays,-1200,330,0);
    for(int I=0;I<34;++I)Bays->Tick(.05f);
    TestFalse(TEXT("Shutter lowers after the vehicle leaves"),Bays->IsBroken());
    Pass(Bays,-530,330,2200);Step(20);
    TestTrue(TEXT("Repaired shutter can be hit again"),Bays->IsBroken());

    const FTransform Site=Bays->GetActorTransform();
    auto DeckHeight=[&](double X,double Y)
    {
        const auto Point=Site.TransformPosition({X,Y,0});
        FHitResult H;
        return W->LineTraceSingleByObjectType(H,Point+FVector(0,0,900),Point-FVector(0,0,900),
            FCollisionObjectQueryParams(ECC_WorldStatic))?H.ImpactPoint.Z:-999.;
    };
    TestTrue(TEXT("Entry meets the apron"),FMath::Abs(DeckHeight(-4190,-330))<5.);
    TestTrue(TEXT("Upper launch climbs away from the bays"),DeckHeight(1970,-330)>900.);
    TestTrue(TEXT("No invisible surface under the jump"),FMath::Abs(DeckHeight(2600,-330))<2.);
    TestTrue(TEXT("Upper landing has a broad shelf"),DeckHeight(4100,-330)>865.);
    TestTrue(TEXT("Lower branch turns and crests"),DeckHeight(2660,645)>825.);
    TestTrue(TEXT("Lower branch descends below the bays"),DeckHeight(4320,1060)<340.);
    TestTrue(TEXT("Right exit rejoins the ground"),FMath::Abs(DeckHeight(5775,1424))<5.);
    TestTrue(TEXT("Left exit rejoins the ground"),FMath::Abs(DeckHeight(7595,-330))<5.);
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
