#include "CREMPWave.h"
#include "CRGame.h"
#include "CRGroundDamage.h"
#include "CRBowl.h"
#include "CRWindingTrack.h"
#include "CRRocketScar.h"
#include "CRPhaseEcho.h"
#include "CRPickups.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
namespace
{
struct FEMPWorld
{
    UWorld* W;ACRGameState* S;FActorSpawnParameters P;
    FEMPWorld()
    {
        W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
        S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;S->StartTime=-10;W->BeginPlay();S->HandleBeginPlay();P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    }
    ~FEMPWorld(){W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);}
    AActor* Box(FVector At,FVector Extent)
    {
        auto* A=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(A);A->SetRootComponent(B);B->SetBoxExtent(Extent);B->SetCollisionProfileName(TEXT("BlockAll"));B->SetCollisionObjectType(ECC_WorldStatic);B->RegisterComponent();B->SetWorldLocation(At);return A;
    }
    void Step(int N,ACRVehicle* Driving=nullptr,float Input=1)
    {for(int I=0;I<N;++I){if(Driving)Driving->SetDriveInput(Input,0);++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}}
    ACRVehicle* Car(int K,FVector At)
    {auto* C=W->SpawnActor<ACRVehicle>(At,FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind(K));C->ParkOnGround();return C;}
    ACRDriver* Driver(ACRVehicle* C)
    {auto* D=W->SpawnActor<ACRDriver>(C->GetActorLocation()+FVector(0,-300,0),FRotator::ZeroRotator,P);W->SpawnActor<AAIController>()->Possess(D);D->bBot=false;D->SetActorTickEnabled(false);D->Enter(C);return D;}
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCREMPRules,"CrashEscape.Gameplay.EMP.Propagation",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCREMPRules::RunTest(const FString&)
{
    FEMPWorld T;T.Box(FVector(0,0,-25),FVector(12000,12000,25));auto* Own=T.Car(2,FVector(0,0,110));auto* D=T.Driver(Own);
    T.Step(30);Own->SetActorTickEnabled(false);
    auto* Near=T.Car(0,FVector(600,0,110));auto* Far=T.Car(0,FVector(-900,0,110));auto* High=T.Car(0,FVector(0,650,700));High->SetActorLocation(FVector(0,650,700));
    auto* Shield=T.Car(0,FVector(0,-700,110));Shield->ShieldUntil=D->Time()+10;
    auto* Covered=T.Car(0,FVector(0,800,110));auto* Wall=T.Box(FVector(0,400,120),FVector(260,15,160));
    for(auto* C:{Near,Far,High,Shield,Covered}){C->SetActorTickEnabled(false);C->Collision->SetSimulatePhysics(false);}
    const float HP=Near->Health;
    D->HeldAbility=ECRPickupKind::EMP;D->SecondaryAbility=ECRPickupKind::Rocket;D->UseAbilitySlot(0,FVector::ZeroVector);
    TestEqual(TEXT("EMP consumes its selected slot"),D->HeldAbility,ECRPickupKind::None);TestEqual(TEXT("Other ability slot stays intact"),D->SecondaryAbility,ECRPickupKind::Rocket);
    T.Step(6);TestFalse(TEXT("No instant radius damage before wave arrives"),Near->IsEngineDisabled());
    T.Step(16);TestTrue(TEXT("Near car hit by arriving wave"),Near->IsEngineDisabled());TestFalse(TEXT("Far car waits for the same expanding front"),Far->IsEngineDisabled());
    const float Until=Near->EngineDisabledUntil;TestTrue(TEXT("Shutdown lasts two seconds from contact"),Until-D->Time()>1.8f&&Until-D->Time()<=2.001f);
    T.Step(24);TestTrue(TEXT("Far car is also disabled"),Far->IsEngineDisabled());TestFalse(TEXT("Emitter is immune to own wave"),Own->IsEngineDisabled());
    TestFalse(TEXT("A different road elevation is not hit"),High->IsEngineDisabled());TestFalse(TEXT("Shield blocks EMP"),Shield->IsEngineDisabled());TestFalse(TEXT("Solid wall blocks EMP"),Covered->IsEngineDisabled());
    TestEqual(TEXT("No chassis damage from electrical shutdown"),Near->Health,HP);TestEqual(TEXT("Lingering visual never refreshes shutdown"),Near->EngineDisabledUntil,Until);
    T.Step(125);TestFalse(TEXT("Automatic recovery after two seconds"),Near->IsEngineDisabled());
    D->AbilityReady=0;D->HeldAbility=ECRPickupKind::EMP;T.S->bOver=true;D->UseAbilitySlot(0,FVector::ZeroVector);TestEqual(TEXT("Cannot activate after match"),D->HeldAbility,ECRPickupKind::EMP);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCREMPFleet,"CrashEscape.Physics.EMP.FleetCoasting",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCREMPFleet::RunTest(const FString&)
{
    for(int K=0;K<14;++K)
    {
        FEMPWorld T;T.Box(FVector(0,0,-25),FVector(12000,12000,25));auto* C=T.Car(K,FVector(0,0,110));auto* D=T.Driver(C);T.Step(30,C,0);
        TInlineComponentArray<UPrimitiveComponent*> Visuals(C);for(auto* Part:Visuals)TestFalse(TEXT("World decals never project onto vehicle or wheels"),Part->bReceivesDecals);
        C->Collision->SetPhysicsLinearVelocity(FVector(1100,0,0));C->EngineDisabledUntil=D->Time()+2;const float Health=C->Health;
        T.Step(45,C);const float Coast=C->GetVelocity().Size2D();
        TestTrue(TEXT("EMP cuts forward power without freezing inertia on every vehicle"),Coast>200&&Coast<1120);
        TestTrue(TEXT("RPM falls with engine power"),C->EngineRPM<100);
        TestTrue(TEXT("Only ordinary driving wear applies while coasting"),FMath::Abs(C->Health-(Health-.035f*.75f))<.002f);
        T.Step(60,C,-1);TestTrue(TEXT("Opposite input brakes during shutdown"),C->GetVelocity().Size2D()<Coast*.65f);
        T.Step(100,C);TestFalse(TEXT("Fleet engine restarts"),C->IsEngineDisabled());TestTrue(TEXT("Each vehicle drives after restart"),C->GetVelocity().Size2D()>400);
        AddInfo(FString::Printf(TEXT("EMP_FLEET kind=%d coast=%.1f recovered=%.1f"),K,Coast,C->GetVelocity().Size2D()));
    }
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRLargeCrater,"CrashEscape.Physics.ExplosionCraterGrowth",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRLargeCrater::RunTest(const FString&)
{
    FEMPWorld T;auto* Bowl=T.W->SpawnActor<ACRBowl>();Bowl->InitializeCraterCollision();const FVector P(-4000,0,ACRBowl::HeightAt(FVector(-4000,0,0)));
    auto Trace=[&](FVector At){FHitResult H;T.W->LineTraceSingleByObjectType(H,At+FVector(0,0,100),At-FVector(0,0,120),FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams());return H;};
    const float OuterBefore=Trace(P+FVector(700,0,0)).ImpactPoint.Z; const float ShoulderBefore=Trace(P+FVector(240,0,0)).ImpactPoint.Z;
    ACRRocketScar::Impact(T.W,Trace(P),nullptr);const float Small=P.Z-Trace(P).ImpactPoint.Z;
    // Exercise enlargement explicitly. Wrecks now have a smaller blast than
    // rockets, and fatal damage starts a fuse rather than exploding immediately.
    ACRRocketScar::Impact(T.W,Trace(P),nullptr,1.6f);
    auto H=Trace(P);const float Large=P.Z-H.ImpactPoint.Z;
    TestTrue(TEXT("Larger blast deepens an existing rocket crater"),Large>Small+15&&Large<=62.1f);
    TestTrue(TEXT("Larger crater affects actual wheel support far beyond old radius"),Trace(P+FVector(240,0,0)).ImpactPoint.Z<ShoulderBefore-10);
    TestTrue(TEXT("Outer ground remains stable"),FMath::Abs(Trace(P+FVector(700,0,0)).ImpactPoint.Z-OuterBefore)<1);
    for(TActorIterator<ACRGroundDamage> It(T.W);It;++It)TestEqual(TEXT("Nearby repeated blast enlarges same depression"),It->Dents.Num(),1);
    const FVector WreckPoint=P+FVector(0,1800,0);const float BeforeWreck=Trace(WreckPoint).ImpactPoint.Z;
    auto* C=T.Car(2,WreckPoint+FVector(0,0,150));C->Health=0;C->ExplodeWreck();
    const float WreckDepth=BeforeWreck-Trace(WreckPoint).ImpactPoint.Z;
    TestTrue(TEXT("An actual grounded wreck creates a bounded collision depression"),WreckDepth>18&&WreckDepth<38);
    AddInfo(FString::Printf(TEXT("CRATER_GROWTH rocket=%.1f vehicle=%.1f"),Small,Large));return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRCraterSeries,"CrashEscape.Physics.CraterSeries",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRCraterSeries::RunTest(const FString&)
{
    FEMPWorld T;auto* Bowl=T.W->SpawnActor<ACRBowl>();Bowl->InitializeCraterCollision();
    auto Trace=[&](FVector P){P.Z=ACRBowl::HeightAt(P);FHitResult H;T.W->LineTraceSingleByObjectType(H,P+FVector(0,0,150),P-FVector(0,0,160),FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams());return H;};
    TArray<FVector> Original;TArray<double> Heights,Times;
    for(int I=0;I<20;++I)
    {
        const FVector P(-4500+(I%5)*1500,-2200+(I/5)*1450,0);const auto H=Trace(P);Original.Add(H.ImpactPoint);
        const double Start=FPlatformTime::Seconds();TestTrue(TEXT("Each blast deforms actual arena"),ACRGroundDamage::Impact(T.W,H,210));Times.Add((FPlatformTime::Seconds()-Start)*1000);
        const auto Dent=Trace(Original.Last());TestTrue(TEXT("New collision has a depression"),Dent.bBlockingHit&&Original.Last().Z-Dent.ImpactPoint.Z>28);Heights.Add(Dent.ImpactPoint.Z);
        for(int J=0;J<=I;++J)TestTrue(TEXT("Later remote explosions never restore or deepen old holes"),FMath::Abs(Trace(Original[J]).ImpactPoint.Z-Heights[J])<.02);
    }
    double Max=0,Total=0;for(double Ms:Times){Max=FMath::Max(Max,Ms);Total+=Ms;}
    for(TActorIterator<ACRGroundDamage> It(T.W);It;++It){const double Start=FPlatformTime::Seconds();It->Rebuild();AddInfo(FString::Printf(TEXT("CRATER_PERF count=20 mean_ms=%.3f max_ms=%.3f unchanged_ms=%.3f"),Total/Times.Num(),Max,(FPlatformTime::Seconds()-Start)*1000));}
    TestFalse(TEXT("Only partitioned floor is rendered; no old floor over the holes"),Bowl->Surface->GetProcMeshSection(0)->bSectionVisible);
    for(auto Tile:Bowl->CraterCollisionTiles)TestTrue(TEXT("Collision and visible ground share the same patch"),Tile->IsVisible()&&Tile->GetProcMeshSection(0)->bEnableCollision&&Tile->GetMaterial(0)!=nullptr);
    for(FVector P:{FVector(6900,0,0),FVector(12500,0,0)})
    {
        const auto Before=Trace(P);const double Start=FPlatformTime::Seconds();TestTrue(TEXT("Bank and apron can be dented"),ACRGroundDamage::Impact(T.W,Before,270));
        const double Ms=(FPlatformTime::Seconds()-Start)*1000;TestTrue(TEXT("Bank and apron collision follows visible hole"),Before.ImpactPoint.Z-Trace(P).ImpactPoint.Z>30);
        AddInfo(FString::Printf(TEXT("CRATER_EDGE_PERF x=%.0f ms=%.3f"),P.X,Ms));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPaintedCrater,"CrashEscape.Physics.PaintedRoadCrater",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPaintedCrater::RunTest(const FString&)
{
    FEMPWorld T;auto* Bowl=T.W->SpawnActor<ACRBowl>();auto* Road=T.W->SpawnActor<ACRWindingTrack>();
    const FVector Desired=ACRWindingTrack::CircuitPoint(.13f);FVector P=Desired;double Best=DBL_MAX;
    for(const auto& V:Road->Road->GetProcMeshSection(0)->ProcVertexBuffer){const double Distance=FVector::DistSquared2D(V.Position,Desired);if(Distance<Best){Best=Distance;P=V.Position;}}
    FHitResult H;T.W->LineTraceSingleByObjectType(H,P+FVector(0,0,1000),P-FVector(0,0,1000),FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams());
    auto Lowest=[&](){float Z=FLT_MAX;for(const auto& V:Road->Road->GetProcMeshSection(0)->ProcVertexBuffer)if(FVector::DistSquared2D(V.Position,P)<FMath::Square(140.f))Z=FMath::Min(Z,float(V.Position.Z));return Z;};
    const float Before=Lowest();TestTrue(TEXT("Road sample exists"),Before<FLT_MAX);
    TestTrue(TEXT("Supporting terrain receives blast"),ACRGroundDamage::Impact(T.W,H,300));
    TestTrue(TEXT("Visible non-colliding asphalt follows the physical hole"),Lowest()<Before-12);
    return true;
}
#endif
