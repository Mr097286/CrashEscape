#include "CRChaosAbilities.h"
#include "CRBowl.h"
#include "CRMovingFleetData.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace {
struct FPortalWorld {
    UWorld* W; ACRGameState* S; AActor* Floor; float FPS=60;
    FPortalWorld() {
        W=UWorld::CreateWorld(EWorldType::Game,false);
        GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
        W->InitializeActorsForPlay(FURL());S=W->SpawnActor<ACRGameState>();W->SetGameState(S);
        S->StartTime=-10;S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
        Floor=Box(FVector(0,0,-50),FVector(30000,30000,50));Step(30);
    }
    AActor* Box(FVector P,FVector E) {
        auto* A=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(A);
        A->SetRootComponent(B);A->AddInstanceComponent(B);B->SetBoxExtent(E);
        B->SetCollisionProfileName(TEXT("BlockAll"));B->SetCollisionObjectType(ECC_WorldStatic);
        B->SetWorldLocation(P);B->SetMobility(EComponentMobility::Static);B->RegisterComponent();return A;
    }
    void Step(int N){for(int I=0;I<N;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/FPS);}}
    ACRVehicle* Car(ECRVehicleKind K,FVector P=FVector(0,0,110)){
        FActorSpawnParameters SP;SP.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* C=W->SpawnActor<ACRVehicle>(P,FRotator::ZeroRotator,SP);C->Configure(K);C->ParkOnGround();C->bCoasting=true;return C;
    }
    ACRRoadTrap* Portal(){auto* T=W->SpawnActor<ACRRoadTrap>(FVector(0,0,3),FRotator::ZeroRotator);T->BornAt=W->GetTimeSeconds()-.5f;return T;}
    ~FPortalWorld(){W->bIsTearingDown=true;W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);}
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPortalMulti,"CrashEscape.Gameplay.Portal.MultiVehicleLifecycle",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPortalMulti::RunTest(const FString&) {
    FPortalWorld F;auto* T=F.Portal();T->SetActorTickEnabled(false);
    TArray<ACRVehicle*> Cars;int Outside=0;
    for(const auto& Model:CRMovingFleet::ActiveModels) {
        auto* C=F.Car(Model.Kind);F.Step(2);C->GroundedWheels=C->WheelCount();
        const bool Accepted=T->TryAffect(C,C->GetActorLocation());
        TestTrue(*FString::Printf(TEXT("Captures active fleet kind %d after earlier cars"),int(Model.Kind)),Accepted);
        if(Accepted) {
            TestFalse(TEXT("Capture disables simulation only during descent"),C->Collision->IsSimulatingPhysics());
            TestFalse(TEXT("Same vehicle cannot be captured twice"),T->TryAffect(C,C->GetActorLocation()));
            if(ACRBowl::BoundaryDistance(C->PortalState.Destination)>350)++Outside;
            for(auto* Other:Cars)TestTrue(TEXT("Concurrent exits have at least 18m separation"),
                FVector::Dist2D(C->PortalState.Destination,Other->PortalState.Destination)>=1800);
        }
        Cars.Add(C);
    }
    TestTrue(TEXT("Exits include the wider map, not just the arena"),Outside>0);
    TestTrue(TEXT("Capture never arms single-use destruction"),T->GetLifeSpan()==0);
    F.Step(60);T->SetActorTickEnabled(true);
    TestTrue(TEXT("Portal remains usable after the first capture animation"),IsValid(T)&&!T->IsActorBeingDestroyed());
    for(auto* C:Cars) {
        TestTrue(TEXT("Transit finishes"),C->PortalState.Completed&&!C->IsTeleporting());
        TestTrue(TEXT("Physics and collision restored"),C->Collision->IsSimulatingPhysics()&&C->Collision->GetCollisionEnabled()==ECollisionEnabled::QueryAndPhysics);
        TestTrue(TEXT("Vehicle is falling"),C->GetVelocity().Z<0);
    }
    F.Step(240);
    for(auto* C:Cars) {
        AddInfo(FString::Printf(TEXT("PORTAL_LANDING kind=%d grounded=%d up=%.3f speed=%.1f hp=%.1f destination=%s"),int(C->Kind),C->GroundedWheels,C->GetActorUpVector().Z,C->GetVelocity().Size(),C->Health,*C->PortalState.Destination.ToString()));
        TestTrue(TEXT("Cars land upright and remain usable"),C->GroundedWheels>0&&C->GetActorUpVector().Z>.65f&&C->Health>0);
    }
    auto* Later=F.Car(ECRVehicleKind::Vector);F.Step(4);
    TestTrue(TEXT("A later vehicle can use the same persistent trap"),Later->IsTeleporting());
    T->BornAt=F.W->GetTimeSeconds()-18.1f;F.Step(1);
    TestTrue(TEXT("Trap still expires at its original lifetime"),T->IsActorBeingDestroyed());
    F.Step(60);TestTrue(TEXT("Deleting the trap does not strand a captured car"),Later->PortalState.Completed&&!Later->IsTeleporting()&&Later->Collision->IsSimulatingPhysics());
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPortalSafety,"CrashEscape.Gameplay.Portal.SafetyAndExclusions",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPortalSafety::RunTest(const FString&) {
    FPortalWorld F;auto* C=F.Car(ECRVehicleKind::Barracuda);F.Step(45);auto* T=F.Portal();T->SetActorTickEnabled(false);
    const FVector P=C->GetActorLocation();C->GroundedWheels=4;
    C->ShieldUntil=100;TestFalse(TEXT("Shield blocks capture"),T->TryAffect(C,P));C->ShieldUntil=0;
    C->TeleportImmuneUntil=100;TestFalse(TEXT("Exit immunity blocks immediate re-entry"),T->TryAffect(C,P));C->TeleportImmuneUntil=0;
    C->GroundedWheels=0;TestFalse(TEXT("Airborne cars are not captured through the ground"),T->TryAffect(C,P));C->GroundedWheels=4;
    T->BornAt=F.W->GetTimeSeconds();TestFalse(TEXT("Deployment arms before capture"),T->TryAffect(C,P));T->BornAt-=1;
    // A large low ceiling rules out one whole quadrant even when the floor is valid.
    auto* Ceiling=F.Box(FVector(5000,5000,1800),FVector(4500,4500,30));
    int Outer=0;
    for(int I=0;I<48;++I) {
        FVector D;C->Collision->SetPhysicsLinearVelocity(FVector(I%2?2300:-2300,300,0));
        const bool Found=CRChaos::FindPortalDestination(C,FVector::ZeroVector,D);TestTrue(TEXT("Safe random destination available"),Found);
        if(!Found)continue;
        if(ACRBowl::BoundaryDistance(D)>350)++Outer;
        FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(PortalSafetyTest),false,C);
        TestFalse(TEXT("Exit is not embedded in scenery"),F.W->OverlapBlockingTestByChannel(D,FQuat::Identity,ECC_Visibility,FCollisionShape::MakeBox(C->Collision->GetScaledBoxExtent()),Q));
        TestTrue(TEXT("Exit is far from the entrance"),D.Size2D()>2200);
        TestFalse(TEXT("Landing avoids known puddles"),ACRBowl::IsWaterAt(D));
    }
    TestTrue(TEXT("Randomized destinations actually cover outer regions"),Outer>=8);
    Ceiling->Destroy();F.Floor->Destroy();F.Step(2);
    FVector D;TestFalse(TEXT("No ground means no unsafe fallback"),CRChaos::FindPortalDestination(C,FVector::ZeroVector,D));
    TestFalse(TEXT("Failed destination does not consume portal"),T->bTriggered);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPortalGrip,"CrashEscape.Gameplay.Portal.SideGripRelease",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPortalGrip::RunTest(const FString&) {
    FPortalWorld F;auto* C=F.Car(ECRVehicleKind::Muscle,FVector(1000,0,100));F.Step(40);
    auto* D=F.W->SpawnActor<ACRDriver>(C->GetActorLocation()+FVector(0,240,60),FRotator::ZeroRotator);
    F.W->SpawnActor<AAIController>()->Possess(D);D->ColorIndex=10;D->Refresh();
    D->SetActorLocation(C->GetActorLocation()+FVector(0,C->Collision->GetUnscaledBoxExtent().Y+85,60),false,nullptr,ETeleportType::TeleportPhysics);
    TestTrue(TEXT("Character grabs another vehicle"),D->TrySideGrip(C));
    TestTrue(TEXT("Grabbed car starts transit"),C->StartPortalTransit(C->GetActorLocation()-FVector(0,0,90),FVector::UpVector,FVector(-4000,-3000,2500)));
    D->UpdateSideGrip(1.f/60);
    TestNull(TEXT("Grip releases when target enters portal"),D->SideGrip.Car.Get());
    TestTrue(TEXT("Released character has movement and collision"),D->GetCharacterMovement()->MovementMode!=MOVE_None&&D->GetCapsuleComponent()->GetCollisionEnabled()!=ECollisionEnabled::NoCollision);
    const FVector Before=D->GetActorLocation();F.Step(60);
    TestTrue(TEXT("Character is not teleported while holding outside"),FVector::Dist2D(Before,D->GetActorLocation())<1500);
    TestTrue(TEXT("Target vehicle completes transit"),C->PortalState.Completed);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPortalPullFleet,"CrashEscape.Gameplay.Portal.AttractionFleet",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPortalPullFleet::RunTest(const FString&) {
    TMap<ECRVehicleKind,FVector2D> Times[3];int Run=0;
    for(int FPS:{30,60,120}) {
        FPortalWorld F;F.FPS=FPS;auto* T=F.Portal();
        for(const auto& M:CRMovingFleet::ActiveModels)for(int Side=0;Side<2;++Side) {
            T->SetActorTickEnabled(false);auto* C=F.Car(M.Kind,FVector(1500,0,100));
            C->SetActorRotation(FRotator(0,Side?90:0,0),ETeleportType::TeleportPhysics);
            const FVector E=C->Collision->GetScaledBoxExtent();
            C->SetActorLocation(FVector(440+(Side?E.Y:E.X),0,C->GetActorLocation().Z),false,nullptr,ETeleportType::TeleportPhysics);
            C->ParkOnGround();C->bCoasting=false;F.Step(FPS/2);
            const FVector Start=C->GetActorLocation();const float Begin=F.W->GetTimeSeconds();
            TestTrue(TEXT("Starts beyond both centre trigger and visible rim"),Start.Size2D()>400);
            T->BornAt=Begin-.5f;T->SetActorTickEnabled(true);
            F.Step(1);TestFalse(TEXT("Nearby car begins with attraction, not instant capture"),C->IsTeleporting());
            float PeakSpeed=0,MaxLift=0;
            for(int I=0;I<FPS*5&&!C->IsTeleporting();++I) {
                F.Step(1);if(!C->IsTeleporting()){
                    PeakSpeed=FMath::Max(PeakSpeed,float(C->GetVelocity().Size2D()));
                    MaxLift=FMath::Max(MaxLift,float(C->GetActorLocation().Z-Start.Z));
                }
            }
            Times[Run].FindOrAdd(M.Kind,FVector2D::ZeroVector)[Side]=F.W->GetTimeSeconds()-Begin;
            AddInfo(FString::Printf(TEXT("PORTAL_PULL kind=%d fps=%d side=%d captured=%d seconds=%.3f speed=%.1f lift=%.1f"),int(M.Kind),FPS,Side,int(C->IsTeleporting()),Times[Run].FindChecked(M.Kind)[Side],PeakSpeed,MaxLift));
            TestTrue(TEXT("Attraction brings a stationary nearby car into transit"),C->IsTeleporting());
            TestTrue(TEXT("Pull remains on the road, without excessive speed or upward launch"),PeakSpeed<1500&&MaxLift<90);
            C->Destroy();F.Step(2);
        }
        ++Run;
    }
    for(const auto& M:CRMovingFleet::ActiveModels)for(int Side=0;Side<2;++Side)
        TestTrue(TEXT("Attraction time stays comparable at 30 and 120 FPS"),FMath::Abs(Times[0].FindChecked(M.Kind)[Side]-Times[2].FindChecked(M.Kind)[Side])<.35f);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPortalPullGradient,"CrashEscape.Gameplay.Portal.AttractionGradient",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPortalPullGradient::RunTest(const FString&)
{
    auto Measure=[&](ECRVehicleKind Kind,double Distance,bool Bot)
    {
        FPortalWorld F;
        auto* C=F.Car(Kind,FVector(1500,0,120));
        C->SetActorLocation({Distance+C->Collision->GetScaledBoxExtent().X,0.,120.},false,nullptr,ETeleportType::TeleportPhysics);
        C->ParkOnGround();C->bCoasting=false;
        if(Bot)
        {
            auto* D=F.W->SpawnActor<ACRDriver>(C->GetActorLocation()+FVector(0,320,45),FRotator::ZeroRotator);
            auto* AI=F.W->SpawnActor<AAIController>();AI->Possess(D);
            AI->SetActorTickEnabled(false);D->SetActorTickEnabled(false);
            if(!TestTrue(TEXT("Bot boards the heavy test vehicle"),D->Enter(C)))return 0.;
        }
        F.Step(24);
        const FVector Start=C->GetActorLocation();
        F.Portal();F.Step(12);
        const double Inward=-C->Collision->GetPhysicsLinearVelocity().X;
        AddInfo(FString::Printf(TEXT("PORTAL_GRADIENT kind=%d bot=%d edge_cm=%.0f seconds=0.2 vx_cm_s=%.1f dx_cm=%.1f"),
            int(Kind),int(Bot),Distance,Inward,Start.X-C->GetActorLocation().X));
        TestFalse(TEXT("Velocity is measured before the aperture consumes the car"),C->IsTeleporting());
        return Inward;
    };
    for(const auto Kind:{ECRVehicleKind::Klin,ECRVehicleKind::Bizon})
    {
        const double Mouth=Measure(Kind,360.,false);
        const double Fringe=Measure(Kind,510.,false);
        TestTrue(TEXT("The mouth exceeds the old 900 cm/s cap within 0.2 seconds"),Mouth>900.&&Mouth<1450.);
        TestTrue(TEXT("Fringe is gentle and the field stops at the original radius"),
            Fringe>10.&&Fringe<Mouth*.40&&FMath::Abs(Measure(Kind,590.,false))<4.);
    }
    TestTrue(TEXT("The attraction also pulls a bot in a heavy chassis"),Measure(ECRVehicleKind::Bizon,360.,true)>780.);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPortalPullGuards,"CrashEscape.Gameplay.Portal.AttractionExclusions",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPortalPullGuards::RunTest(const FString&) {
    for(int Case=0;Case<7;++Case) {
        FPortalWorld F;auto* C=F.Car(ECRVehicleKind::Muscle,FVector(Case==0?1100:600,0,100));C->bCoasting=false;F.Step(30);
        auto* T=F.Portal();const float Now=F.W->GetTimeSeconds();
        if(Case==1)F.Box(FVector(300,0,180),FVector(20,500,180));
        if(Case==2)C->ShieldUntil=Now+100;
        if(Case==3)C->TeleportImmuneUntil=Now+100;
        if(Case==4)T->BornAt=Now-19;
        if(Case==5)T->BornAt=Now;
        if(Case==6){C->SetActorLocation(FVector(600,0,900),false,nullptr,ETeleportType::TeleportPhysics);C->bCoasting=true;C->GroundedWheels=0;}
        const FVector Start=C->GetActorLocation();F.Step(12);
        TestTrue(*FString::Printf(TEXT("Excluded case %d has no horizontal attraction"),Case),FVector::Dist2D(Start,C->GetActorLocation())<3);
        TestFalse(TEXT("Excluded car was not captured"),C->IsTeleporting());
    }
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPortalPullGroup,"CrashEscape.Gameplay.Portal.AttractionGroup",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPortalPullGroup::RunTest(const FString&) {
    FPortalWorld F;auto* A=F.Car(ECRVehicleKind::Muscle,FVector(-620,0,100));auto* B=F.Car(ECRVehicleKind::Vector,FVector(620,0,100));
    A->bCoasting=false;B->bCoasting=false;F.Step(30);auto* T=F.Portal();
    bool CapturedA=false,CapturedB=false;
    for(int I=0;I<300&&!(CapturedA&&CapturedB);++I){F.Step(1);CapturedA|=A->IsTeleporting();CapturedB|=B->IsTeleporting();}
    TestTrue(TEXT("Two stationary nearby cars are pulled into the same portal"),CapturedA&&CapturedB);
    TestTrue(TEXT("Pulls do not consume the trap"),IsValid(T)&&!T->IsActorBeingDestroyed());
    TestTrue(TEXT("The two pulled cars retain separate exits"),FVector::Dist2D(A->PortalState.Destination,B->PortalState.Destination)>=1800);
    F.Step(240);TestTrue(TEXT("Both pulled cars finish transit and land"),A->PortalState.Completed&&B->PortalState.Completed&&A->GroundedWheels>0&&B->GroundedWheels>0);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPortalDeployment,"CrashEscape.Gameplay.Portal.AttractionDeployment",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPortalDeployment::RunTest(const FString&) {
    FPortalWorld F;
    auto* Car=F.Car(ECRVehicleKind::Muscle,FVector(3500,0,100));
    F.Step(45);
    auto* Driver=F.W->SpawnActor<ACRDriver>(Car->GetActorLocation()+FVector(0,280,25),FRotator::ZeroRotator);
    F.W->SpawnActor<APlayerController>()->Possess(Driver);
    if(!TestTrue(TEXT("Player boards their car"),Driver->Enter(Car)))return false;
    F.Step(30);
    const FVector Start=Car->GetActorLocation();
    if(!TestTrue(TEXT("Deploy teleport using the player ability"),CRChaos::Activate(Driver,Start,ECRPickupKind::Teleport)))return false;
    TActorIterator<ACRRoadTrap> Trap(F.W);
    if(!TestTrue(TEXT("Player deployment produced a road trap"),bool(Trap)))return false;
    F.Step(90);
    AddInfo(FString::Printf(TEXT("PORTAL_DEPLOY shift=%.2f protected=%d transit=%d"),FVector::Dist2D(Start,Car->GetActorLocation()),int(Trap->PortalDeployerInField.Get()==Car),int(Car->IsTeleporting())));
    TestTrue(TEXT("Vehicle that just deployed stays parked"),FVector::Dist2D(Start,Car->GetActorLocation())<5&&!Car->IsTeleporting());
    Car->SetActorLocation(Start+FVector(1200,0,0),false,nullptr,ETeleportType::TeleportPhysics);
    F.Step(3);
    Car->SetActorLocation(Start,false,nullptr,ETeleportType::TeleportPhysics);
    Car->ParkOnGround();
    for(int I=0;I<200&&!Car->IsTeleporting();++I)F.Step(1);
    TestTrue(TEXT("Returning to the same trap after leaving is dangerous again"),Car->IsTeleporting());
    return true;
}
#endif


