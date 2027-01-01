#include "CRRaceCable.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../CRGame.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

namespace
{
struct FCRCableLab
{
    UWorld* W=UWorld::CreateWorld(EWorldType::Game,false);
    FActorSpawnParameters Spawn;
    TArray<ACRVehicle*> Field;
    static constexpr float Dt=1.f/60.f;
    FCRCableLab()
    {
        GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
        W->InitializeActorsForPlay(FURL());
        auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);
        S->StartTime=-3;S->EndTime=1000;
        W->BeginPlay();S->HandleBeginPlay();
        auto* Ground=W->SpawnActor<AActor>();
        auto* Road=NewObject<UBoxComponent>(Ground);Ground->SetRootComponent(Road);
        Road->SetBoxExtent(FVector(30000,30000,40));
        Road->SetWorldLocation({0,0,-40});Road->SetCollisionProfileName(TEXT("BlockAll"));
        Road->SetMobility(EComponentMobility::Static);Road->RegisterComponent();
        Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    }
    ~FCRCableLab()
    {
        W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    }
    ACRVehicle* Car(ECRVehicleKind Kind,FVector P,const FRotator& R=FRotator::ZeroRotator)
    {
        auto* C=W->SpawnActor<ACRVehicle>(P,R,Spawn);
        C->bOnFoundryGrid=true;C->Configure(Kind);
        if(P.Z<200.)C->ParkOnGround();
        C->bCoasting=true;C->Collision->SetEnableGravity(true);C->Collision->WakeAllRigidBodies();
        Field.Add(C);
        return C;
    }
    void Tick(int Count=1)
    {
        while(Count-->0){++GFrameCounter;W->Tick(LEVELTICK_All,Dt);}
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRaceCableTest,"CrashEscape.Foundry.Cable",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRaceCableTest::RunTest(const FString&)
{
    using namespace CRRaceCable;
    using K=ECRVehicleKind;
    constexpr float Dt=FCRCableLab::Dt;
    {
        FCRCableLab Lab;
        auto* A=Lab.Car(K::Klin,{0,0,4100});
        auto* B=Lab.Car(K::Bizon,{4100,0,4100});
        FLink L;
        TestFalse(TEXT("Reject self"),Attach(L,A,A));
        TestFalse(TEXT("Reject an out-of-range car"),Attach(L,A,B));
        B->SetActorLocation({250,0,4250},false,nullptr,ETeleportType::TeleportPhysics);
        TestFalse(TEXT("Reject a near-overlap"),Attach(L,A,B));
        B->SetActorLocation({2200,0,4100},false,nullptr,ETeleportType::TeleportPhysics);
        B->ShieldUntil=100.f;
        TestFalse(TEXT("Shield blocks the hook"),Attach(L,A,B));
        B->ShieldUntil=0.f;
        TestTrue(TEXT("Hook a live vehicle"),Attach(L,A,B));
        const double Free=L.Length;
        TestTrue(TEXT("Rest length follows actual sockets"),FMath::IsNearlyEqual(Free,
            FVector::Dist(Anchor(L,true),Anchor(L,false)),.01));
        B->SetActorLocation({2120,0,4100},false,nullptr,ETeleportType::TeleportPhysics);
        TestTrue(TEXT("A shortening line applies no repulsive impulse"),Step(L,Lab.Field,Dt,false)==EState::Slack&&L.Tension==0.);
        Lab.Tick();
        TestTrue(TEXT("No horizontal motion from a slack line"),A->GetVelocity().Size2D()+B->GetVelocity().Size2D()<.1);
        A->Collision->SetPhysicsLinearVelocity({0,0,0});
        B->Collision->SetPhysicsLinearVelocity({0,0,0});
        TestTrue(TEXT("Winch takes up the free end"),Attach(L,A,B)&&Step(L,Lab.Field,Dt,true)==EState::Taut&&L.Length<Free);
        Lab.Tick();
        const double VA=A->GetVelocity().X,VB=B->GetVelocity().X;
        const double MA=A->Collision->GetMass(),MB=B->Collision->GetMass();
        AddInfo(FString::Printf(TEXT("CABLE_PAIR mass=%.0f/%.0f dv=%.2f/%.2f tension=%.2f"),MA,MB,VA,VB,L.Tension));
        TestTrue(TEXT("Equal opposite impulse, light body accelerates more"),
            VA>0.&&VB<0.&&VA>-VB&&FMath::Abs(VA*MA+VB*MB)<(MA+MB)*.8);
        B->Collision->SetPhysicsLinearVelocity({3400,0,0});
        TestTrue(TEXT("Strong opening shock severs the line"),Attach(L,A,B)&&Step(L,Lab.Field,Dt,true)==EState::Broken);
        TestTrue(TEXT("Broken line stays inert"),Step(L,Lab.Field,Dt,true)==EState::Broken&&L.Tension==0.);
        B->Collision->SetPhysicsLinearVelocity(A->GetVelocity());
        TestTrue(TEXT("Reattach"),Attach(L,A,B));
        for(int I=0;I<179;++I)Step(L,Lab.Field,Dt,false);
        TestTrue(TEXT("Exactly three seconds of life"),!L.bBroken&&Step(L,Lab.Field,Dt,false)==EState::Broken);
        TestTrue(TEXT("Fresh attachment"),Attach(L,A,B));
        B->Destroy();
        TestTrue(TEXT("Repair or destruction invalidates the tether"),Step(L,Lab.Field,Dt,true)==EState::Broken);
    }
    {
        FCRCableLab Lab;
        auto* A=Lab.Car(K::Bizon,{-1350,0,140});
        auto* B=Lab.Car(K::Bizon,{1350,0,140});
        auto* C=Lab.Car(K::Vector,{0,-640,140},FRotator(0,59,0));
        Lab.Tick(50);
        FLink L;
        TestTrue(TEXT("Tie two grounded opponents"),Attach(L,A,B));
        C->Collision->SetPhysicsLinearVelocity(C->GetActorForwardVector()*2120.);
        int Hit=-1;
        double Yaw=0.;
        for(int I=0;I<28;++I)
        {
            const auto State=Step(L,Lab.Field,Dt,true);
            if(State==EState::Crossed)Hit=I;
            Lab.Tick();
            if(Hit>=0)
            {
                Yaw=FMath::Max(Yaw,FMath::Abs(C->Collision->GetPhysicsAngularVelocityInRadians().Z));
                if(I>=Hit+3)break;
            }
        }
        AddInfo(FString::Printf(TEXT("CABLE_CROSS frame=%d yaw=%.3f"),Hit,Yaw));
        TestTrue(TEXT("Grounded corner crossing turns car and severs once"),Hit>=0&&L.bCrossed&&
            Yaw>.35&&Step(L,Lab.Field,Dt,true)==EState::Broken);
        C->SetActorLocation({0,0,800},false,nullptr,ETeleportType::TeleportPhysics);
        C->Collision->SetPhysicsLinearVelocity({0,1500,0});
        Lab.Tick();
        TestTrue(TEXT("A jumper clears the cable"),Attach(L,A,B)&&C->GroundedWheels==0&&
            Step(L,Lab.Field,Dt,true)!=EState::Crossed&&!L.bCrossed);
    }
    // On the same level road and the same anchor, a slower tow can slide
    // a broad roof while a faster pickup rolls it past the supporting rail.
    // A narrower pickup also has to settle on its own suspension.
    struct FTow { K Towed; double PullSpeed; bool RollExpected; };
    const FTow Cases[]={{K::Hornet,420.,false},{K::Hornet,1800.,true},{K::Baklan,950.,true}};
    for(const auto& Trial:Cases)
    {
        FCRCableLab Lab;
        auto* A=Lab.Car(Trial.Towed,{0,0,350},FRotator(0,0,180));
        const double Bottom=A->CabinCollision->Bounds.GetBox().Min.Z;
        A->SetActorLocation(A->GetActorLocation()+FVector(0,0,5.-Bottom),false,nullptr,ETeleportType::TeleportPhysics);
        auto* B=Lab.Car(K::Bizon,{0,1750,140},FRotator(0,90,0));
        Lab.Tick(90);
        TestTrue(TEXT("Source rests on its roof"),A->GetActorUpVector().Z<-.9&&A->GroundedWheels==0);
        B->Collision->SetPhysicsLinearVelocity({0,Trial.PullSpeed,0});
        FLink L;
        TestTrue(TEXT("Attach from the inverted sill to a moving pickup"),Attach(L,A,B));
        const FVector Socket=L.LocalA;
        const FVector Start=A->GetActorLocation();
        double Roll=0.,Up=-1.;
        int End=-1,Edge=-1,Supported=0;
        const double Arm=Anchor(L,true).Z-A->Collision->GetCenterOfMass().Z;
        for(int I=0;I<86;++I)
        {
            const auto State=Step(L,Lab.Field,Dt,true);
            Lab.Tick();
            Roll=FMath::Max(Roll,FMath::Abs(A->Collision->GetPhysicsAngularVelocityInRadians()|A->GetActorForwardVector()));
            Up=FMath::Max(Up,A->GetActorUpVector().Z);
            if(Edge<0&&FMath::Abs(A->GetActorUpVector().Z)<.25)Edge=I;
            Supported=A->GetActorUpVector().Z>.8&&A->GroundedWheels>=3?Supported+1:0;
            if(State==EState::Broken&&End<0)End=I;
        }
        AddInfo(FString::Printf(TEXT("CABLE_TOW kind=%d speed=%.0f lever=%.1f roll=%.3f dy=%.1f max_up=%.3f up=%.3f age=%.2f end=%d edge=%d support=%d"),
            int(Trial.Towed),Trial.PullSpeed,Arm,Roll,A->GetActorLocation().Y-Start.Y,Up,A->GetActorUpVector().Z,L.Age,End,Edge,Supported));
        TestTrue(TEXT("Pull acts on the fixed sill with physical roll torque"),
            End<0&&Roll>.05&&A->GetActorLocation().Y>Start.Y+3.&&Anchor(L,true).Equals(A->GetActorTransform().TransformPosition(Socket),.01)&&A->RecoveryReadyAt==0.f);
        if(Trial.RollExpected)
            TestTrue(TEXT("Pull rolls through the flank into an upright pose"),Edge>0&&Up>.8);
        else
            TestTrue(TEXT("A low-speed pull does not guarantee a flip"),Edge<0&&Up<-.7);
        if(Trial.Towed==K::Baklan)
            TestTrue(TEXT("The pickup settles on its tyres"),Supported>=10);
    }
    return true;
}
#endif
