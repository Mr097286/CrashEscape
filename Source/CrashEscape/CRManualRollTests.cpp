#include "CRGame.h"
#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "CRManualRoll.h"
#include "CRPairSeparation.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

namespace
{
struct FManualRollLab
{
    UWorld* W=UWorld::CreateWorld(EWorldType::Game,false);
    FActorSpawnParameters Spawn;
    FManualRollLab()
    {
        GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
        W->InitializeActorsForPlay(FURL());
        auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);
        S->StartTime=-3;S->EndTime=1000;
        W->BeginPlay();S->HandleBeginPlay();
        auto* Floor=W->SpawnActor<AActor>();
        auto* Ground=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Ground);
        Ground->SetBoxExtent(FVector(30000,30000,40));
        Ground->SetWorldLocation({0,0,-40});Ground->SetCollisionProfileName(TEXT("BlockAll"));
        Ground->SetMobility(EComponentMobility::Static);Ground->RegisterComponent();
        Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    }
    ~FManualRollLab()
    {
        W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    }
    ACRVehicle* Seat(ECRVehicleKind Kind,bool Race,double Roll)
    {
        auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,350),FRotator(0,0,Roll),Spawn);
        C->bOnFoundryGrid=Race;C->Configure(Kind);
        C->bCoasting=true;C->Collision->SetEnableGravity(true);C->Collision->WakeAllRigidBodies();
        // A compact chassis is wider than its cabin. Spawning on the
        // cabin edge alone embeds the sill in the floor on either side.
        const double Bottom=FMath::Min(C->CabinCollision->Bounds.GetBox().Min.Z,
                                       C->Collision->Bounds.GetBox().Min.Z);
        C->SetActorLocation(C->GetActorLocation()+FVector(0,0,5.-Bottom),false,nullptr,ETeleportType::TeleportPhysics);
        auto* D=W->SpawnActor<ACRDriver>(C->GetActorLocation()+FVector(0,0,220),FRotator::ZeroRotator,Spawn);
        D->SetActorTickEnabled(false);D->SetActorEnableCollision(false);
        D->bBot=false;
        if(!D->Enter(C))return nullptr;
        C->Health-=23.f;
        C->RecoveryReadyAt=777.f;
        return C;
    }
    void Step(ACRVehicle& C,int FPS,float Turn=0.f)
    {
        C.SetDriveInput(0.f,Turn);
        ++GFrameCounter;W->Tick(LEVELTICK_All,1.f/FPS);
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRManualRollTest,"CrashEscape.Physics.ManualRoll",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRManualRollTest::RunTest(const FString& Parameters)
{
    using K=ECRVehicleKind;
    // The muscle car has a sloping side. Left unaided it falls back
    // onto its tyres, so it is not a stable side-rest fixture.
    for(float Direction:{0.f,1.f})
    {
        FManualRollLab Baseline;
        auto* Muscle=Baseline.Seat(K::Muscle,false,90.);
        if(!TestNotNull(TEXT("Muscle baseline"),Muscle))continue;
        for(int I=0;I<120;I++)Baseline.Step(*Muscle,60,Direction);
        AddInfo(FString::Printf(TEXT("MUSCLE_NATURAL turn=%.0f up=%.3f rate=%.3f"),
            Direction,Muscle->GetActorUpVector().Z,Muscle->Collision->GetPhysicsAngularVelocityInRadians().Size()));
    }
    for(int Scenario=0;Scenario<4;Scenario++)
    {
        FManualRollLab Lab;
        const bool Race=Scenario%2!=0;
        const double Roll=Scenario<2?180.:(Scenario==2?90.:-90.);
        const float Turn=Race?-1.f:1.f;
        const int FPS=Scenario==0?30:Scenario==1?120:60;
        auto* Car=Lab.Seat(K::Baklan,Race,Roll);
        if(!TestNotNull(TEXT("Human seated in overturned car"),Car))continue;
        const auto Id=FString::Printf(TEXT("scenario=%d fps=%d "),Scenario,FPS);
        // Keep a key down throughout landing. It must not be interpreted
        // as a deliberate command issued after the vehicle came to rest.
        for(int I=0;I<FPS*2;I++)Lab.Step(*Car,FPS,Turn);
        AddInfo(Id+FString::Printf(TEXT("settled up=%.3f rate=%.3f speed=%.1f"),
            Car->GetActorUpVector().Z,Car->Collision->GetPhysicsAngularVelocityInRadians().Size(),Car->GetVelocity().Size()));
        if(!TestTrue(Id+TEXT("No righting from a stuck key"),Car->GetActorUpVector().Z<.42))continue;
        for(int I=0;I<FPS/2;I++)Lab.Step(*Car,FPS);
        const float HP=Car->Health;
        double Peak=0.,Lift=0.,Travel=0.,Reached=-1.;
        const auto Start=Car->GetActorLocation();
        const double Initial=Car->GetActorUpVector().Z;
        for(int I=0;I<FPS*4;I++)
        {
            const auto Last=Car->GetActorLocation();
            Lab.Step(*Car,FPS,I<FPS*2?Turn:0.f);
            const auto P=Car->GetActorLocation();
            Peak=FMath::Max(Peak,FMath::Abs(Car->Collision->GetPhysicsAngularVelocityInRadians()|Car->GetActorForwardVector()));
            Lift=FMath::Max(Lift,P.Z-Start.Z); Travel=FMath::Max(Travel,FVector::Dist(P,Last));
            if(Reached<0.&&Car->GetActorUpVector().Z>.8&&Car->GroundedWheels>=2)Reached=double(I)/FPS;
        }
        AddInfo(Id+FString::Printf(TEXT("manual roll initial=%.2f end=%.2f reached=%.2f peak=%.2f lift=%.0f step=%.1f hp=%.1f"),
            Initial,Car->GetActorUpVector().Z,Reached,Peak,Lift,Travel,Car->Health));
        TestTrue(Id+TEXT("Steering rights the stopped chassis"),
            Reached>=0.&&Car->GetActorUpVector().Z>.85&&Car->GroundedWheels>=2);
        TestTrue(Id+TEXT("Finite physical motion without a respawn"),
            Peak>.4&&Travel*FPS<1140.&&Lift<150.&&Car->RecoveryReadyAt==777.f);
        TestTrue(Id+TEXT("No repair or major re-impact"),Car->Health<=HP+.01f&&Car->Health>HP-5.f);
    }
    FManualRollLab Lab;
    auto* Car=Lab.Seat(K::Baklan,false,180.);
    if(TestNotNull(TEXT("Negative cases"),Car))
    {
        Car->Driver->bBot=true;
        for(int I=0;I<140;I++)Lab.Step(*Car,60,I>80?1.f:0.f);
        TestTrue(TEXT("No manual torque for AI"),Car->GetActorUpVector().Z<-.85);
        Car->Driver->bBot=false;
        Car->SetActorLocation(FVector(0,0,2800),false,nullptr,ETeleportType::TeleportPhysics);
        for(int I=0;I<31;I++)Lab.Step(*Car,60,I>18?-1.f:0.f);
        TestTrue(TEXT("No steering torque without ground"),Car->GetActorUpVector().Z<-.85);
    }
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRBumperSpinTest,"CrashEscape.Physics.BumperSpin",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRBumperSpinTest::RunTest(const FString& Parameters)
{
    // At a broad, off-centre bumper impact the solver can fully separate
    // the contact before the centres move apart. Preserve that yaw and
    // measure the damage only once across both welded hit notifications.
    for(const bool Race:{false,true})
    {
        FManualRollLab Lab;
        auto* A=Lab.W->SpawnActor<ACRVehicle>(FVector(-405,0,1800),FRotator::ZeroRotator,Lab.Spawn);
        auto* B=Lab.W->SpawnActor<ACRVehicle>(FVector(405,0,1800),FRotator(0,180,0),Lab.Spawn);
        for(auto* Car:{A,B})
        {
            Car->bOnFoundryGrid=Race;
            Car->Configure(ECRVehicleKind::Baklan);
            Car->bCoasting=true;
            Car->Collision->SetEnableGravity(true);
            Car->Collision->SetPhysicsLinearVelocity(Car->GetActorForwardVector()*950.);
            Car->PhysicsDrive(1.f/60.f);
        }
        const double Sign=Race?1.:-1.;
        const FVector Hit(0.,Sign*101.,1800.);
        const auto Axis=FVector::ForwardVector;
        const double J=A->Collision->GetMass()*950.;
        auto* CA=A->Collision.Get();
        auto* CB=B->Collision.Get();
        CA->SetPhysicsLinearVelocity({0,0,0});CB->SetPhysicsLinearVelocity({0,0,0});
        CA->SetPhysicsAngularVelocityInRadians({0.,0.,Sign*3.4});
        CB->SetPhysicsAngularVelocityInRadians({0.,0.,-Sign*3.4});
        const double Opening=(CB->GetPhysicsLinearVelocityAtPoint(Hit)-CA->GetPhysicsLinearVelocityAtPoint(Hit))|Axis;
        const double Extra=CRPairSeparation::Apply(*CA,*CB,Axis,Hit,Axis*1900.,J);
        AddInfo(FString::Printf(TEXT("BUMPER_SPIN circuit=%d opening=%.1f target=%.1f extra=%.2f"),
            int(Race),Opening,CRPairSeparation::TargetSpeed(1900.,0.,1.,1.),Extra));
        TestTrue(TEXT("Corner already clears by yaw"),Opening>CRPairSeparation::TargetSpeed(1900.,0.,1.,1.));
        TestEqual(TEXT("No second impulse at the recentered manifold"),Extra,0.);
        const auto Report=[&](ACRVehicle* First,ACRVehicle* Second,double Dir)
        {
            FHitResult H;
            H.ImpactPoint=Hit;
            H.ImpactNormal=Axis*Dir;
            First->PhysicsHit(First->CabinCollision,Second,Second->CabinCollision,H.ImpactNormal*J,H);
        };
        Report(A,B,-1.);
        const float HP=A->Health+B->Health;
        const int Dents=A->Dents.Num()+B->Dents.Num();
        Report(B,A,1.);Report(A,B,-1.);
        TestTrue(TEXT("Post-solver yaw does not erase the actual front crush"),Dents>=2&&HP<A->MaxHealth()+B->MaxHealth());
        TestTrue(TEXT("One dose per car including mirrored reports"),Dents==A->Dents.Num()+B->Dents.Num()&&HP==A->Health+B->Health);
        ++GFrameCounter;Lab.W->Tick(LEVELTICK_All,1.f/60.f);
        TestTrue(TEXT("No extra horizontal kick or upward launch"),
            A->GetVelocity().Size2D()<2.&&B->GetVelocity().Size2D()<2.&&A->GetVelocity().Z<=0.&&B->GetVelocity().Z<=0.);
    }
    return true;
}
#endif
