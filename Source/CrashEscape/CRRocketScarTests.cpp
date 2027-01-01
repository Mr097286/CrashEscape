#include "CRRocketScar.h"
#include "CRGame.h"
#include "Components/BoxComponent.h"
#include "Components/DecalComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRocketScarTest,"CrashEscape.Gameplay.RocketScars",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRocketScarTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_RocketScarTest")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;S->StartTime=-10;W->BeginPlay();S->HandleBeginPlay();
    auto Tick=[&](int N){for(int I=0;I<N;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}};
    auto Solid=[&](FVector At,FVector Extent,FRotator Rot=FRotator::ZeroRotator)
    {
        auto* A=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(A);A->SetRootComponent(B);B->SetBoxExtent(Extent);B->SetCollisionProfileName(TEXT("BlockAll"));B->SetCollisionObjectType(ECC_WorldStatic);B->RegisterComponent();A->SetActorLocationAndRotation(At,Rot);return A;
    };
    auto* Ground=Solid(FVector(0,0,-25),FVector(50000,50000,25));Ground->Tags.Add(TEXT("CR_SurfaceDirt"));
    auto Count=[&](){int N=0;for(TActorIterator<ACRRocketScar> It(W);It;++It)if(!It->IsActorBeingDestroyed())++N;return N;};
    auto Trace=[&](FVector Start,FVector End){FHitResult H;W->LineTraceSingleByChannel(H,Start,End,ECC_Visibility);return H;};
    auto Shot=[&](const FHitResult& H)
    {
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* R=W->SpawnActor<ACRRocket>(H.ImpactPoint+H.ImpactNormal*420,(-H.ImpactNormal).Rotation(),P);R->Movement->Velocity=-H.ImpactNormal*4200;Tick(16);TestTrue(TEXT("Actual projectile collision explodes rocket"),R->bExploded);return R;
    };
    auto Dirt=Trace(FVector(0,0,500),FVector(0,0,-100));auto* Rocket=Shot(Dirt);
    TestEqual(TEXT("Real dirt impact creates one persistent scar"),Count(),1);
    auto* Soil=ACRRocketScar::Impact(W,Dirt,nullptr);TestNotNull(TEXT("Duplicate impact resolves to same scar"),Soil);TestEqual(TEXT("Duplicate cannot add a second scar"),Count(),1);
    if(Soil)
    {
        TestEqual(TEXT("Soil uses soft ground treatment"),int(Soil->Surface),1);TestTrue(TEXT("Soil rocket crater is 4.8 metres across"),FMath::IsNearlyEqual(Soil->Radius,240.f));
        TestTrue(TEXT("Scar is replicated and bounded in lifetime"),Soil->GetIsReplicated()&&Soil->GetLifeSpan()>98&&Soil->GetLifeSpan()<=100);
        TestNotNull(TEXT("Scar has cooked material"),Soil->Mark->GetDecalMaterial());
        TestTrue(TEXT("Floor projector aligned to surface"),FVector::DotProduct(-Soil->GetActorForwardVector(),Dirt.ImpactNormal)>.999);
    }
    Rocket->Hit(nullptr,Ground,Cast<UPrimitiveComponent>(Ground->GetRootComponent()),FVector::ZeroVector,Dirt);TestEqual(TEXT("Duplicate rocket callback adds nothing"),Count(),1);
    const auto FloorAfter=Trace(FVector(0,0,500),FVector(0,0,-100));TestTrue(TEXT("Cosmetic depression does not create invisible driving holes"),FloorAfter.ImpactPoint.Equals(Dirt.ImpactPoint,.01));
    auto* Wall=Solid(FVector(1800,0,350),FVector(25,450,350));const auto WallHit=Trace(FVector(1300,0,350),FVector(1900,0,350));Shot(WallHit);
    auto* WallScar=ACRRocketScar::Impact(W,WallHit,nullptr);TestNotNull(TEXT("Wall blast leaves a scar"),WallScar);
    if(WallScar){TestEqual(TEXT("Wall is hard surface"),int(WallScar->Surface),0);TestTrue(TEXT("Wall scar points into wall, never upward"),FVector::DotProduct(-WallScar->GetActorForwardVector(),WallHit.ImpactNormal)>.999);}
    auto* Ramp=Solid(FVector(4000,0,300),FVector(700,450,30),FRotator(24,0,0));const auto SlopeHit=Trace(FVector(4000,0,900),FVector(4000,0,-100));Shot(SlopeHit);
    auto* SlopeScar=ACRRocketScar::Impact(W,SlopeHit,nullptr);TestNotNull(TEXT("Slope accepts projectile damage"),SlopeScar);
    if(SlopeScar){TestTrue(TEXT("Slope normal retained"),FVector::DotProduct(-SlopeScar->GetActorForwardVector(),SlopeHit.ImpactNormal)>.999);TestTrue(TEXT("Projection stays shallow"),SlopeScar->Depth<=65);}
    auto* Prop=Solid(FVector(6000,0,70),FVector(35));Prop->SetReplicates(true);auto* Body=Cast<UBoxComponent>(Prop->GetRootComponent());Body->SetSimulatePhysics(true);
    FHitResult SmallHit(Prop,Body,FVector(6000,0,105),FVector::UpVector);SmallHit.bBlockingHit=true;auto* Small=ACRRocketScar::Impact(W,SmallHit,nullptr);TestNotNull(TEXT("Small physics prop accepts a scaled impact mark"),Small);
    if(Small)
    {
        TestEqual(TEXT("Loose prop treatment"),int(Small->Surface),2);TestTrue(TEXT("Mark is sized to prop"),Small->Radius<=48);TestTrue(TEXT("Mark follows replicated prop"),Small->GetAttachParentActor()==Prop);
        const FVector Before=Small->GetActorLocation();Prop->SetActorLocation(Prop->GetActorLocation()+FVector(0,300,0),false,nullptr,ETeleportType::TeleportPhysics);TestTrue(TEXT("Rolling object carries decal with it"),(Small->GetActorLocation()-Before).Equals(FVector(0,300,0),.1));
        Prop->Destroy();Small->Tick(.5);TestTrue(TEXT("Destroyed props leave no floating mark"),Small->IsActorBeingDestroyed());
    }
    FHitResult Air;TestNull(TEXT("Misses never leave floating scars"),ACRRocketScar::Impact(W,Air,nullptr));
    if(WallScar){Cast<UPrimitiveComponent>(Wall->GetRootComponent())->SetCollisionEnabled(ECollisionEnabled::NoCollision);WallScar->Tick(.5);TestTrue(TEXT("Removing a wall collider also removes its mark"),WallScar->IsActorBeingDestroyed());}
    for(int I=0;I<ACRRocketScar::Budget+8;++I)
    {
        FHitResult H(Ground,Cast<UPrimitiveComponent>(Ground->GetRootComponent()),FVector(-20000+I*400,5000,0),FVector::UpVector);H.bBlockingHit=true;ACRRocketScar::Impact(W,H,nullptr);
    }
    TestEqual(TEXT("Repeated fire cannot grow scar population without limit"),Count(),ACRRocketScar::Budget);
    if(Soil)TestTrue(TEXT("Oldest marks are removed when budget is full"),Soil->IsActorBeingDestroyed());
    ACRRocketScar* Expiring=nullptr;for(TActorIterator<ACRRocketScar> It(W);It;++It)if(!It->IsActorBeingDestroyed()){Expiring=*It;break;}
    if(Expiring){Expiring->SetLifeSpan(.05);Tick(5);TestTrue(TEXT("Lifetime actually removes decal actor"),Expiring->IsActorBeingDestroyed());}
    for(const auto Kind:{ECRVehicleKind::Baklan,ECRVehicleKind::Poloz,ECRVehicleKind::Virazh})
    {
        auto* Car=W->SpawnActor<ACRVehicle>(FVector(7800,4000,120),FRotator::ZeroRotator);
        Car->Configure(Kind);Car->ParkOnGround();Tick(10);
        const FVector Front=Car->GetActorLocation()+FVector(0,0,18);
        const auto Hit=Trace(Front+FVector(420,0,0),Front);
        const FString Label=FString::Printf(TEXT("kind=%d "),int32(Kind));
        if(TestTrue(Label+TEXT("The shot intersects the front of the vehicle hull"),Hit.GetActor()==Car&&FVector::DotProduct(Hit.ImpactNormal,Car->GetActorForwardVector())>.55))
        {
            const FVector LocalHit=Car->GetActorTransform().InverseTransformPosition(Hit.ImpactPoint);
            const float BeforeHealth=Car->Health;
            Shot(Hit);
            TestTrue(Label+TEXT("The rocket damages the actual car"),Car->Health<BeforeHealth);
            TestTrue(Label+TEXT("A front rocket impact leaves an inward dent near the hit"),Car->Dents.ContainsByPredicate([&](const FCRDent& D)
            {
                return FVector::DistSquared(D.Point,LocalHit)<FMath::Square(50.)&&D.Push.X<-5;
            }));
        }
        Car->Destroy();Tick(1);
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
