#include "CRGame.h"
#include "CRDestructibleProp.h"
#include "CRTrackProp.h"
#include "CRDrivingSurface.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "PhysicsEngine/BodySetup.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
namespace
{
struct FContactWorld
{
    UWorld* W;AActor* Floor;FActorSpawnParameters P;
    FContactWorld(const TCHAR* Name)
    {
        W=UWorld::CreateWorld(EWorldType::Game,false,FName(Name));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
        auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
        Floor=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(B);B->SetBoxExtent(FVector(30000,30000,30));B->SetCollisionProfileName(TEXT("BlockAll"));B->RegisterComponent();B->SetWorldLocation(FVector(0,0,-30));
        P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    }
    void Tick(float DT){++GFrameCounter;W->Tick(LEVELTICK_All,DT);}
    ~FContactWorld(){W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);}
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRBodyGroundTest,"CrashEscape.Physics.BodyGroundSurfaces",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRBodyGroundTest::RunTest(const FString&)
{
    FContactWorld T(TEXT("BodyGroundSurfaces"));
    const FName Tags[]={NAME_None,TEXT("CR_SurfaceDirt"),TEXT("CR_SurfaceMud"),TEXT("CR_SurfaceGrass")};
    for(int FPS:{30,60,120})
    {
        float Travel[4]={};
        for(int Surface=0;Surface<4;++Surface)
        {
            T.Floor->Tags.Reset();if(Surface)T.Floor->Tags.Add(Tags[Surface]);
            auto* C=T.W->SpawnActor<ACRVehicle>(FVector(0,0,170),FRotator(0,0,180),T.P);C->Configure(ECRVehicleKind::Trap);C->bCoasting=true;C->Collision->SetEnableGravity(true);
            // Isolate surface friction from the shell's tendency to tip over.
            // The unconstrained, rotating fleet scenarios below test rollovers.
            auto& Body=C->Collision->BodyInstance;
            Body.bLockXRotation=true;Body.bLockYRotation=true;Body.bLockZRotation=true;Body.SetDOFLock(EDOFMode::SixDOF);
            C->Collision->SetPhysicsLinearVelocity(FVector(1400,0,-80));float MinZ=FLT_MAX,MaxBounce=0;
            for(int I=0;I<FPS*8;++I)
            {
                T.Tick(1.f/FPS);MinZ=FMath::Min(MinZ,float(C->GetActorLocation().Z));MaxBounce=FMath::Max(MaxBounce,float(C->GetVelocity().Z));
                if(C->GetActorLocation().ContainsNaN()){AddError(TEXT("Non-finite body pose"));break;}
            }
            Travel[Surface]=C->GetActorLocation().X;
            AddInfo(FString::Printf(TEXT("BODY_SLIDE fps=%d surface=%d travel=%.1f speed=%.1f up=%.2f bounce=%.1f"),FPS,Surface,Travel[Surface],C->GetVelocity().Size(),C->GetActorUpVector().Z,MaxBounce));
            TestTrue(TEXT("Body stays above ground and retains bounded impact energy"),MinZ>20&&MaxBounce<450);
            TestTrue(TEXT("Roof landing retains horizontal travel"),Travel[Surface]>350);
            if(Surface)TestTrue(TEXT("Loose surface eventually stops the overturned car"),C->GetVelocity().Size()<120);
            C->Destroy();T.Tick(1.f/FPS);
        }
        TestTrue(TEXT("Dirt ploughing shortens slide compared with asphalt"),Travel[1]<Travel[0]*.85f);
        TestTrue(TEXT("Mud arrests the body earlier than asphalt"),Travel[2]<Travel[0]*.85f);
        TestTrue(TEXT("Grass resists body sliding more than asphalt"),Travel[3]<Travel[0]*.93f);
    }
    auto* Roof=T.W->SpawnActor<ACRVehicle>(FVector(0,9000,3900),FRotator(0,0,180),T.P);
    Roof->Configure(ECRVehicleKind::Trap);Roof->bCoasting=true;
    Roof->Collision->SetPhysicsLinearVelocity(FVector(900,0,-2150));
    Roof->PhysicsDrive(1.f/60);
    const FVector AfterSolver(800,0,15),AfterSpin(1.6,0,0);
    Roof->Collision->SetPhysicsLinearVelocity(AfterSolver);
    Roof->Collision->SetPhysicsAngularVelocityInRadians(AfterSpin);
    auto* Road=Cast<UPrimitiveComponent>(T.Floor->GetRootComponent());
    const FVector Contact=Roof->GetActorLocation()+FVector(0,-50,-110);
    const FHitResult RoofHit(T.Floor,Road,Contact,FVector::UpVector);
    Roof->PhysicsHit(Roof->Collision,T.Floor,Road,FVector(0,0,1000000),RoofHit);
    TestTrue(TEXT("Roof terrain hit keeps the solver's linear and angular velocity"),
        Roof->GetVelocity().Equals(AfterSolver,.01)&&Roof->Collision->GetPhysicsAngularVelocityInRadians().Equals(AfterSpin,.01));
    TestTrue(TEXT("A severe roof landing costs only a little durability"),
        Roof->Health<Roof->MaxHealth()&&Roof->MaxHealth()-Roof->Health<=4.5f);
    Roof->Destroy();

    // Every chassis: an angled, rotating arrival must resolve through Chaos,
    // retain visible travel/rotation, and settle without tunnelling or exploding.
    T.Floor->Tags={TEXT("CR_SurfaceDirt")};
    for(int K=0;K<14;++K)for(int FPS:{30,60})
    {
        auto* C=T.W->SpawnActor<ACRVehicle>(FVector(0,0,520),FRotator(15,0,145),T.P);C->Configure(ECRVehicleKind(K));C->bCoasting=true;C->SpringFlightUntil=T.W->GetTimeSeconds()+3;C->Collision->SetEnableGravity(true);
        C->Collision->SetPhysicsLinearVelocity(FVector(1150,180,-350));C->Collision->SetPhysicsAngularVelocityInRadians(FVector(-1.5,.4,.2));
        float MinZ=FLT_MAX,MaxSpeed=0;const FQuat Start=C->GetActorQuat();float Turn=0;
        for(int I=0;I<FPS*7;++I){T.Tick(1.f/FPS);MinZ=FMath::Min(MinZ,float(C->GetActorLocation().Z));MaxSpeed=FMath::Max(MaxSpeed,float(C->GetVelocity().Size()));Turn=FMath::Max(Turn,float(Start.AngularDistance(C->GetActorQuat())));}
        AddInfo(FString::Printf(TEXT("BODY_FLEET kind=%d fps=%d x=%.1f z=%.1f min=%.1f turn=%.2f vmax=%.1f"),K,FPS,C->GetActorLocation().X,C->GetActorLocation().Z,MinZ,Turn,MaxSpeed));
        TestTrue(TEXT("All fleet bodies contact the floor without tunnelling"),MinZ>0&&!C->GetActorLocation().ContainsNaN());
        TestTrue(TEXT("Momentum produces travel and rotation after angled fall"),C->GetActorLocation().X>200&&Turn>.35f);
        TestTrue(TEXT("Contact cannot create runaway launch energy"),MaxSpeed<3000);
        C->Destroy();T.Tick(1.f/FPS);
    }
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRBodyDynamicTest,"CrashEscape.Physics.BodyDynamicContact",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRBodyDynamicTest::RunTest(const FString&)
{
    FContactWorld T(TEXT("BodyDynamicContact"));
    auto* Support=T.W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(Support);Support->SetRootComponent(B);
    B->SetBoxExtent(FVector(450,350,30));B->SetCollisionProfileName(TEXT("PhysicsActor"));B->SetMobility(EComponentMobility::Movable);B->RegisterComponent();B->SetWorldLocation(FVector(0,0,30));B->SetSimulatePhysics(true);B->SetMassOverrideInKg(NAME_None,80,true);
    auto* C=T.W->SpawnActor<ACRVehicle>(FVector(-180,0,245),FRotator(0,0,180),T.P);C->Configure(ECRVehicleKind::Trap);C->bCoasting=true;C->Collision->SetEnableGravity(true);C->Collision->SetPhysicsLinearVelocity(FVector(1200,0,-120));
    float Top=0,Speed=0;
    for(int I=0;I<240;++I){T.Tick(1.f/60);Top=FMath::Max(Top,float(B->GetComponentLocation().Z));Speed=FMath::Max(Speed,float(B->GetPhysicsLinearVelocity().Size()));}
    AddInfo(FString::Printf(TEXT("BODY_DYNAMIC supportX=%.1f carX=%.1f top=%.1f speed=%.1f"),B->GetComponentLocation().X,C->GetActorLocation().X,Top,Speed));
    TestTrue(TEXT("Roof exchanges momentum with light movable debris"),B->GetComponentLocation().X>5&&Speed>50&&C->GetActorLocation().X>100);
    TestTrue(TEXT("Reduced mass prevents light debris from receiving runaway impulses"),Speed<2200&&Top<350);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRubberFenceTest,"CrashEscape.Environment.RubberFence04",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRubberFenceTest::RunTest(const FString&)
{
    FContactWorld T(TEXT("RubberFence04"));
    const FTransform Pose(FRotator(0,90,0),FVector(700,0,1),FVector(1.5,1,1));
    auto* F=T.W->SpawnActorDeferred<ACRDestructibleProp>(ACRDestructibleProp::StaticClass(),Pose);F->bArenaRubberFence=true;F->FinishSpawning(Pose);
    TestTrue(TEXT("Frame mesh imported"),F->Mesh->GetStaticMesh()!=nullptr);TestTrue(TEXT("Tyre mesh imported"),F->RubberTyres->GetStaticMesh()!=nullptr);
    const int Tyres=F->RubberTyres->GetInstanceCount();TestTrue(TEXT("Variable span filled with two rows of tyres"),Tyres>=6&&Tyres<=20&&Tyres%2==0);
    for(auto* M:{F->Mesh->GetStaticMesh().Get(),F->RubberTyres->GetStaticMesh().Get()})if(M)AddInfo(FString::Printf(TEXT("FENCE_MESH %s bounds=%s hulls=%d"),*M->GetName(),*M->GetBounds().BoxExtent.ToString(),M->GetBodySetup()?M->GetBodySetup()->AggGeom.ConvexElems.Num():-1));
    FHitResult BarrierHit;TestTrue(TEXT("Barrier blocks a cross-section trace"),T.W->LineTraceSingleByObjectType(BarrierHit,FVector(0,35,60),FVector(1200,35,60),FCollisionObjectQueryParams(ECC_WorldStatic)));
    for(int I=0;I<Tyres;++I){FTransform P;F->RubberTyres->GetInstanceTransform(I,P,true);TestTrue(TEXT("Nonuniform fence span does not distort tyres"),P.GetScale3D().Equals(FVector::OneVector,.001));}
    auto* C=T.W->SpawnActor<ACRVehicle>(FVector(0,0,180),FRotator::ZeroRotator,T.P);C->Configure(ECRVehicleKind::Trap);C->ParkOnGround();
    TestFalse(TEXT("Low speed touch does not demolish frame"),F->ReceiveImpact(200,FVector(700,0,65),C));
    C->bCoasting=true;C->Collision->SetEnableGravity(true);C->Collision->SetPhysicsLinearVelocity(FVector(1600,0,0));
    for(int I=0;I<90;++I)T.Tick(1.f/60);
    TestEqual(TEXT("Driving impact releases the barrier"),int(F->DamageStage),3);
    int Released=0,Rubber=0;float Spread=0;
    for(TActorIterator<ACRTrackProp> It(T.W);It;++It)if(It->ActorHasTag(TEXT("CR_RubberFenceDebris")))
    {
        ++Released;if(It->bRubber)++Rubber;Spread=FMath::Max(Spread,float(FMath::Abs(It->GetActorLocation().X-700)));
        AddInfo(FString::Printf(TEXT("FENCE_PIECE %s sim=%d block=%d hulls=%d"),*GetNameSafe(It->PropMesh),It->Body->IsSimulatingPhysics(),int(It->Body->GetCollisionResponseToChannel(ECC_PhysicsBody)),It->PropMesh->GetBodySetup()->AggGeom.ConvexElems.Num()));
        TestTrue(TEXT("Released component has physical contact and replication"),It->Body->IsSimulatingPhysics()&&It->GetIsReplicated()&&It->Body->GetCollisionResponseToChannel(ECC_PhysicsBody)==ECR_Block);
        TestTrue(TEXT("Debris is scheduled for bounded cleanup"),It->ActorHasTag(TEXT("CR_DebrisCleanup")));
    }
    AddInfo(FString::Printf(TEXT("RUBBER_FENCE tyres=%d released=%d spread=%.1f carX=%.1f hp=%.1f"),Tyres,Released,Spread,C->GetActorLocation().X,C->Health));
    TestEqual(TEXT("All tyres retained after fracture"),Rubber,Tyres);TestEqual(TEXT("Two posts and timber rail also detach"),Released,Tyres+3);
    TestTrue(TEXT("Real tyres receive momentum from impact"),Spread>40);TestTrue(TEXT("Car breaks through without hitting an invisible wall"),C->GetActorLocation().X>800);
    return true;
}
#endif
