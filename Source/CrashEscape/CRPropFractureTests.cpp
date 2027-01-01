#if WITH_DEV_AUTOMATION_TESTS
#include "CRGame.h"
#include "CRDestructibleProp.h"
#include "CRConceptRoute.h"
#include "CRTrackProp.h"
#include "CRPanelDebris.h"
#include "CRBombShard.h"
#include "CRPhysicsMeshReady.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPropFractureTest,"CrashEscape.Environment.PropFracture",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPropFractureTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
    State->EndTime=10000;
    W->BeginPlay();State->HandleBeginPlay();
    auto* FX=W->SpawnActor<ACRPropFragments>();
    const FVector Centre(600,150,500);
    TArray<UInstancedStaticMeshComponent*> Components;
    FX->GetComponents(Components);
    auto AvgOffset=[&]()
    {
        double Sum=0;int32 Count=0;
        for(auto* Layer:Components)
        {
            TestFalse(TEXT("Cosmetic rubble cannot stop the next vehicle"),Layer->IsCollisionEnabled());
            for(int32 I=0;I<Layer->GetInstanceCount();++I)
            {
                FTransform T;
                if(Layer->GetInstanceTransform(I,T,true)&&!T.GetScale3D().IsNearlyZero())
                {
                    TestFalse(TEXT("Fragment transforms remain finite"),T.ContainsNaN());
                    Sum+=T.GetLocation().X-Centre.X;
                    ++Count;
                }
            }
        }
        return Sum/FMath::Max(1,Count);
    };
    auto Advance=[&](int32 Frames){for(int32 F=0;F<Frames;++F)FX->Tick(1.f/60);};
    ACRPropFragments::EmitWall(W,Centre,FVector::ForwardVector,1);
    Advance(12);const int32 Chips=FX->ActiveCount();
    TestTrue(TEXT("A chip ricochets off the still-solid wall"),Chips>0&&AvgOffset()<-10);
    Advance(300);
    ACRPropFragments::EmitWall(W,Centre,FVector::ForwardVector,3);
    Advance(12);
    TestTrue(TEXT("A breach throws more rubble through the opening"),FX->ActiveCount()>Chips&&AvgOffset()>15);
    auto* Prop=W->SpawnActor<ACRDestructibleProp>(Centre,FRotator::ZeroRotator);
    for(auto Kind:{ECRPropKind::Fence,ECRPropKind::Rock,ECRPropKind::Tyres,ECRPropKind::OilBarrel})
    {
        Prop->Kind=Kind;
        ACRPropFragments::Emit(*Prop,Centre,FVector(1600,0,0),3);
        Advance(1);
    }
    for(int32 I=0;I<40;++I)ACRPropFragments::EmitWall(W,Centre,FVector::ForwardVector,3);
    TestEqual(TEXT("Chain impacts share one bounded local pool"),FX->ActiveCount(),ACRPropFragments::Budget);
    Advance(300);
    TestTrue(TEXT("No active fragments or tick after cleanup"),FX->ActiveCount()==0&&!FX->IsActorTickEnabled());
    TestEqual(TEXT("All renderer slots hidden after cleanup"),AvgOffset(),0.);
    auto* Barrel=W->SpawnActor<ACRConceptOilBarrel>(FVector(-1000,0,500),FRotator::ZeroRotator);
    ACRDestructibleProp::Blast(W,Barrel->GetActorLocation(),200,0,State);
    TestEqual(TEXT("Zero energy cannot rupture a barrel"),int32(Barrel->DamageStage),0);
    TestTrue(TEXT("Barrel ruptures once"),Barrel->ReceiveImpact(1000,Barrel->GetActorLocation(),State));
    TestFalse(TEXT("No ghost drum, ribs or invisible collider"),Barrel->Mesh->IsVisible()||Barrel->MetalRings->IsVisible()||Barrel->Mesh->IsCollisionEnabled());
    TestFalse(TEXT("Broken barrel cannot spill twice"),Barrel->ReceiveImpact(2000,Barrel->GetActorLocation(),State));
    auto* Can=W->SpawnActor<ACRTrackProp>();
    Can->bRubber=false;
    Can->PropMesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Environment/TrackProps/Meshes/SM_K01_Classic.SM_K01_Classic"));
    Can->Rebuild();
    auto* Car=W->SpawnActor<ACRVehicle>(FVector(4000,0,500),FRotator::ZeroRotator);
    FHitResult Hit;Hit.ImpactNormal=-FVector::ForwardVector;
    Can->Hit(nullptr,Car,nullptr,FVector(25000,0,0),Hit);
    const FVector Scale=Can->Skin->GetRelativeScale3D();
    TestTrue(TEXT("Hit crushes only the struck local axis"),Scale.X<.95&&Scale.X>=.84&&Scale.Y==1&&Scale.Z==1);
    TestTrue(TEXT("Crushing keeps the rigid physics body stable"),Can->Body->GetComponentScale().Equals(FVector::OneVector));
    W->EndPlay(EEndPlayReason::Quit);
    GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPropScaleTest,"CrashEscape.Environment.PropFractureScale",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPropScaleTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());W->BeginPlay();
    auto* Ground=W->SpawnActor<AActor>();
    auto* Box=NewObject<UBoxComponent>(Ground);
    Ground->SetRootComponent(Box);
    Box->SetBoxExtent(FVector(4000,4000,25));
    Box->SetWorldLocation(FVector(0,0,-25));
    Box->SetCollisionProfileName(TEXT("BlockAll"));
    Box->RegisterComponent();
    auto* FX=W->SpawnActor<ACRPropFragments>();
    TArray<UInstancedStaticMeshComponent*> Components;
    FX->GetComponents(Components);
    auto Advance=[&](int32 Frames){for(int32 F=0;F<Frames;++F)FX->Tick(1.f/60);};
    for(bool Rails:{true,false})
    {
        const FTransform Pose(FRotator(0,90,0),FVector(0,0,Rails?0:70),Rails?FVector(1.17,1,1):FVector(4,.55,1.4));
        auto* Prop=W->SpawnActorDeferred<ACRDestructibleProp>(ACRDestructibleProp::StaticClass(),Pose,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        Prop->Kind=Rails?ECRPropKind::Fence:ECRPropKind::Concrete;
        Prop->FinishSpawning(Pose);
        const double Sign=Rails?1.:-1.;
        ACRPropFragments::Emit(*Prop,FVector(-Sign*28,0,85),FVector(Rails?1480:-2400,0,0),3);
        Prop->DamageStage=3;Prop->Rebuild();
        TestFalse(TEXT("Broken span releases its collider"),Prop->Mesh->IsCollisionEnabled());
        const int32 Sections=Rails?8:7;
        auto Inspect=[&](bool Landed)
        {
            int32 Large=0,Left=0,Right=0,Above=0,Forward=0,Resting=0;
            for(auto* Layer:Components)
            {
                TestFalse(TEXT("Large sections cannot block traffic"),Layer->IsCollisionEnabled());
                for(int32 I=0;I<Layer->GetInstanceCount();++I)
                {
                    FTransform T;
                    if(!Layer->GetInstanceTransform(I,T,true)||T.GetScale3D().IsNearlyZero())continue;
                    const auto Bounds=Layer->GetStaticMesh()->GetBoundingBox();
                    if((Bounds.GetSize()*T.GetScale3D()).GetMax()<85)continue;
                    const auto WorldBox=Bounds.TransformBy(T);
                    ++Large;
                    Left+=WorldBox.GetCenter().Y<-160;
                    Right+=WorldBox.GetCenter().Y>160;
                    Above+=WorldBox.Max.Z>200;
                    Forward+=WorldBox.GetCenter().X*Sign>50;
                    Resting+=FMath::Abs(WorldBox.Min.Z)<2.;
                }
            }
            TestEqual(TEXT("Original span breaks into full-size sections"),Large,Sections);
            if(Landed)TestEqual(TEXT("Resting sections lie flush on road"),Resting,Sections);
            else
            {
                TestTrue(TEXT("Ends clear both sides of vehicle"),Left>0&&Right>0);
                TestTrue(TEXT("Upper panels fly over roof"),Above>=2);
                TestEqual(TEXT("Every section travels with impact"),Forward,Sections);
            }
        };
        Advance(22);Inspect(false);
        Advance(165);Inspect(true);
        Advance(120);
        TestEqual(TEXT("Pool is empty after breakup"),FX->ActiveCount(),0);
        Prop->Destroy();
    }
    W->EndPlay(EEndPlayReason::Quit);
    GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPropChainTest,"CrashEscape.Environment.PropChainImpact",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPropChainTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
    State->EndTime=10000;
    W->BeginPlay();State->HandleBeginPlay();
    auto* Asset=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Environment/BridgeFractures/SM_BridgeSlab_0.SM_BridgeSlab_0"));
    if(TestNotNull(TEXT("Bridge slab for real collision"),Asset))
    {
        CRReadyPhysicsMesh(Asset);
        for(int Run=0;Run<3;++Run)
        {
            const FVector Base(Run*3000,0,500);
            auto* Barrel=W->SpawnActor<ACRConceptOilBarrel>(Base,FRotator::ZeroRotator);
            const double Gap=Run==2?16.:1300.;
            const FVector Start=Base+FVector(0,0,Gap+Barrel->Mesh->Bounds.BoxExtent.Z-Asset->GetBoundingBox().Min.Z);
            auto* Slab=W->SpawnActor<ACRPanelDebris>(Start,FRotator::ZeroRotator);
            // Same geometry, mass and drop height in runs 0 and 1, but only
            // structural debris is allowed to break the drum under it.
            Slab->bStructural=Run!=1;
            Slab->PartMass=690;
            Slab->LaunchPanel(Asset,FVector::ZeroVector);
            Slab->Mesh->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
            for(int32 I=0;I<140;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}
            AddInfo(FString::Printf(TEXT("CHAIN_DROP run=%d stage=%d travel=%.1f"),Run,Barrel->DamageStage,Start.Z-Slab->GetActorLocation().Z));
            TestTrue(TEXT("Body genuinely falls under gravity"),Start.Z-Slab->GetActorLocation().Z>Gap*.75);
            TestEqual(TEXT("Only the high-energy structural impact ruptures a drum"),int32(Barrel->DamageStage),Run==0?3:0);
            TestEqual(TEXT("Collider state follows the authoritative result"),Barrel->Mesh->IsCollisionEnabled(),Run!=0);
            Slab->Destroy();Barrel->Destroy();
        }
    }
    // A burnt shell can transmit normal energy. A fast scrape or pieces with
    // the same visual size but no intact shell do not get a second damage pass.
    auto* Target=W->SpawnActor<ACRConceptOilBarrel>(FVector(-2500,0,80),FRotator::ZeroRotator);
    auto* Shell=W->SpawnActor<ACRBombShard>(FVector(-3600,0,80),FRotator::ZeroRotator);
    Shell->Asset=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    Shell->bCharredHull=true;
    Shell->Launch(FVector::ZeroVector,FVector::ZeroVector);
    FHitResult H;H.bBlockingHit=true;
    const FVector Point=Target->GetActorLocation();
    Target->NotifyHit(Target->Mesh,Shell,Shell->Body,true,Point,FVector::ForwardVector,FVector(0,1000000,0),H);
    TestEqual(TEXT("Glancing shell does not rupture a drum"),int32(Target->DamageStage),0);
    Target->NotifyHit(Target->Mesh,Shell,Shell->Body,true,Point,FVector::ForwardVector,FVector(1000000,0,0),H);
    TestEqual(TEXT("Heavy shell impact transmits damage"),int32(Target->DamageStage),3);
    W->EndPlay(EEndPlayReason::Quit);
    GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
