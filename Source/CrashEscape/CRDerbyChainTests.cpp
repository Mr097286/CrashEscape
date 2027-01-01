#include "CRGame.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "CRPairSeparation.h"
#include "CRVehicleContactDiagnostics.h"
#include "CRWorkshopRack.h"
#include "CRYardCrane.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"

namespace
{
struct FDerbyChainWorld
{
    UWorld* W=UWorld::CreateWorld(EWorldType::Game,false);
    FActorSpawnParameters Spawn;

    FDerbyChainWorld()
    {
        GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
        W->InitializeActorsForPlay(FURL());
        auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);
        S->StartTime=-3;S->EndTime=1000;
        W->BeginPlay();S->HandleBeginPlay();
        auto* Ground=W->SpawnActor<AActor>();
        auto* Floor=NewObject<UBoxComponent>(Ground);Ground->SetRootComponent(Floor);
        Floor->SetBoxExtent(FVector(10000,10000,25));
        Floor->SetWorldLocation({0,0,-25});Floor->SetCollisionProfileName(TEXT("BlockAll"));Floor->RegisterComponent();
        Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        CRVehicleContactDiagnostics::Reset();
    }
    ~FDerbyChainWorld()
    {
        CRVehicleContactDiagnostics::Reset();
        W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    }
    ACRVehicle* Park(ECRVehicleKind Kind,double X,double Y=0)
    {
        auto* C=W->SpawnActor<ACRVehicle>(FVector(X,Y,150),FRotator::ZeroRotator,Spawn);
        C->Configure(Kind);C->ParkOnGround();
        C->bCoasting=false;C->Collision->SetEnableGravity(false);C->Collision->PutRigidBodyToSleep();
        return C;
    }
    void Step(int Frame)
    {
        CRVehicleContactDiagnostics::SetFrame(Frame);
        ++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60.f);
    }
    static double KineticJ(const UBoxComponent& Body)
    {
        const FQuat Frame=Body.GetComponentQuat()*Body.BodyInstance.GetMassSpaceLocal().GetRotation();
        const FVector Spin=Frame.UnrotateVector(Body.GetPhysicsAngularVelocityInRadians());
        return .00005*(Body.GetMass()*Body.GetPhysicsLinearVelocity().SizeSquared()+
            FVector::DotProduct(Spin,Body.GetInertiaTensor()*Spin));
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRDerbyChainChaos,"CrashEscape.Physics.DerbyChain.Chaos",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRDerbyChainChaos::RunTest(const FString&)
{
    // One initial velocity, then real substeps and OnComponentHit events.
    // The parked middle car and the crane's released shell are never driven.
    for(int Scenario=0;Scenario<3;++Scenario)
    {
        FDerbyChainWorld Lab;
        const bool Wreck=Scenario==2,Offset=Scenario==1;
        const FString Id=Wreck?TEXT("crane shell "):Offset?TEXT("corner "):TEXT("centred ");
        auto* A=Lab.Park(ECRVehicleKind::Muscle,-1240.);
        auto* C=Lab.Park(ECRVehicleKind::Ricochet,805.,Offset?173.:0.);
        UBoxComponent* Middle=nullptr;
        if(Wreck)
        {
            auto* Load=Lab.W->SpawnActor<ACRYardWreck>(FVector(0,0,60),FRotator::ZeroRotator,Lab.Spawn);
            Load->SetVehicleContact(true);Middle=Load->Body;
        }
        else Middle=Lab.Park(ECRVehicleKind::Hornet,0.)->Collision;
        for(int I=0;I<8;++I)Lab.Step(-1);
        CRVehicleContactDiagnostics::Observe(A);CRVehicleContactDiagnostics::Observe(C);
        const FString MiddleName=Middle->GetOwner()->GetPathName();
        const double StartX=C->GetActorLocation().X;
        const float HP=C->Health;
        A->bCoasting=true;A->Collision->SetEnableGravity(true);A->Collision->WakeAllRigidBodies();
        A->Collision->SetPhysicsLinearVelocity({3160.,0.,0.});
        const auto Kinetic=[&](){return Lab.KineticJ(*A->Collision)+Lab.KineticJ(*Middle)+Lab.KineticJ(*C->Collision);};
        const double StartJ=Kinetic();
        int AB=-1,BC=-1,Direct=0;
        double SpeedB=0.,SpeedC=0.,YawC=0.,J1=0.,J2=0.,PeakJ=0.;
        for(int I=0;I<88&& (BC<0||I<=BC+7);++I)
        {
            Lab.Step(I);
            for(const auto& H:CRVehicleContactDiagnostics::Drain())
            {
                const double J=FMath::Abs(H.Impulse|H.Normal);
                if(H.InitialOverlap||J<5000.)continue;
                if(H.OtherActor==MiddleName)
                {
                    if(H.Car==A->GetName()){if(AB<0)AB=I;J1=FMath::Max(J1,J);}
                    if(H.Car==C->GetName()){if(BC<0)BC=I;J2=FMath::Max(J2,J);}
                }
                if(H.OtherActor==A->GetPathName()||H.OtherActor==C->GetPathName())++Direct;
            }
            SpeedB=FMath::Max(SpeedB,Middle->GetPhysicsLinearVelocity().X);
            SpeedC=FMath::Max(SpeedC,C->Collision->GetPhysicsLinearVelocity().X);
            YawC=FMath::Max(YawC,FMath::Abs(C->Collision->GetPhysicsAngularVelocityInRadians().Z));
            if(AB>=0)PeakJ=FMath::Max(PeakJ,Kinetic());
        }
        AddInfo(FString::Printf(TEXT("DERBY_CHAIN %sframes=%d/%d J_Ns=%.0f/%.0f vx_cm_s=3160/%.0f/%.0f dxC_cm=%.1f yawC_rad_s=%.3f hpC_loss=%.2f kinetic_J=%.0f/%.0f/%.0f direct=%d"),
            *Id,AB,BC,.01*J1,.01*J2,SpeedB,SpeedC,C->GetActorLocation().X-StartX,YawC,HP-C->Health,StartJ,PeakJ,Kinetic(),Direct));
        TestTrue(Id+TEXT("A hit B before B hit C without any direct A-C contact"),AB>=0&&BC>AB&&Direct==0);
        TestTrue(Id+TEXT("C was moved by the middle body and left parking"),SpeedB>500.&&SpeedC>140.&&
            C->bCoasting&&C->GetActorLocation().X>StartX+8.);
        TestTrue(Id+TEXT("kinetic energy including rotation falls after the chain"),StartJ>0.&&PeakJ<StartJ*1.03&&Kinetic()<StartJ*.91);
        if(Offset)TestTrue(TEXT("Off-axis shunt gives the last car yaw"),YawC>.08);
        else TestTrue(Id+TEXT("C takes a bounded real impact"),C->Health<HP&&C->Health>HP*.80f);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRDerbyChainRelay,"CrashEscape.Physics.DerbyChain.Relay",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRDerbyChainRelay::RunTest(const FString&)
{
    using CRPairSeparation::RelaySpeed;
    const double Relay=RelaySpeed(1300.,980.,710.,620.,610000.);
    TestEqual(TEXT("Mirrored hit, unequal masses"),Relay,RelaySpeed(980.,1300.,-620.,-710.,610000.));
    TestTrue(TEXT("Bounded by transmitted momentum"),Relay>1000.&&Relay<=620.+980.*620./1300.);
    TestEqual(TEXT("A normal two-body exchange is not another hit"),RelaySpeed(1300.,980.,-700.,800.,910000.),0.);
    TestEqual(TEXT("A slide without normal impulse cannot relay"),RelaySpeed(1300.,980.,710.,620.,0.),0.);
    TestTrue(TEXT("A light contact remains below damage speed"),RelaySpeed(1000.,1000.,2000.,2000.,160000.)<750.);

    // Reproduce a single Chaos batch with two zero pre-step velocities.
    // The third car has just received the measured normal impulse. Reporting
    // both welded bodies must not create another kick, hit or latch release.
    for(int Scenario=0;Scenario<3;++Scenario)
    {
        FDerbyChainWorld Lab;
        auto* B=Lab.Park(ECRVehicleKind::Hornet,-340.);
        auto* C=Lab.Park(ECRVehicleKind::Hornet,340.);
        Lab.Step(-1);
        const bool Weak=Scenario==1,Shield=Scenario==2;
        if(Shield)C->ShieldUntil=100.f;
        const double Speed=Weak?240.:820.;
        const float HP=C->Health;
        for(auto* Car:{B,C})
        {
            Car->Collision->WakeAllRigidBodies();
            Car->Collision->SetPhysicsLinearVelocity(FVector(Speed,0.,0.));
        }
        const double J=C->Collision->GetMass()*Speed;
        auto Notify=[&](ACRVehicle* First,ACRVehicle* Second,double Sign)
        {
            FHitResult H;H.ImpactPoint={0,0,95};H.ImpactNormal=FVector(Sign,0,0);
            First->PhysicsHit(First->Collision,Second,Second->Collision,H.ImpactNormal*J,H);
        };
        Notify(C,B,1.);
        const float SavedB=B->Health,SavedC=C->Health;
        Notify(B,C,-1.);Notify(C,B,1.);
        TestTrue(TEXT("Once per physical pair"),B->Health==SavedB&&C->Health==SavedC);
        TestTrue(TEXT("A weak relay costs neither car HP"),Weak?(SavedB==HP&&SavedC==HP):SavedB<HP);
        TestTrue(TEXT("Shield and weak contacts protect the last car"),(Weak||Shield)?SavedC==HP:SavedC<HP);
        Lab.Step(0);
        TestTrue(TEXT("A solved relay cannot add another restitution impulse"),
            FMath::Abs(B->Collision->GetPhysicsLinearVelocity().X-Speed)<45.&&
            FMath::Abs(C->Collision->GetPhysicsLinearVelocity().X-Speed)<45.);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRDerbyRackRelay,"CrashEscape.Physics.DerbyChain.Rack",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRDerbyRackRelay::RunTest(const FString&)
{
    FDerbyChainWorld Lab;
    auto* Rack=Lab.W->SpawnActor<ACRWorkshopRack>();
    auto* B=Lab.Park(ECRVehicleKind::Hornet,865.,-242.5);
    auto* C=Lab.Park(ECRVehicleKind::Hornet,1580.,-242.5);
    // Leave a real bumper gap beyond the swept release area. No initial
    // velocities or scripts: only gravity and normal rack release.
    const double Gap=2.*B->CabinCollision->GetScaledBoxExtent().X+26.;
    C->SetActorLocation(B->GetActorLocation()+FVector(Gap,0,0),false,nullptr,ETeleportType::TeleportPhysics);
    C->Collision->PutRigidBodyToSleep();
    for(int I=0;I<12;++I)Lab.Step(-1);
    const double StartC=C->GetActorLocation().X;
    CRVehicleContactDiagnostics::Observe(B);
    CRVehicleContactDiagnostics::Observe(C);
    TSet<FString> Released;
    int First=-1,Next=-1;
    double PeakB=0.,PeakC=0.;
    Rack->Release();
    for(int I=0;I<244&&(Next<0||I<=Next+12);++I)
    {
        Lab.Step(I);
        for(TActorIterator<ACRVehicle> It(Lab.W);It;++It)
            if(It->ActorHasTag(TEXT("CR_RackDrop")))Released.Add(It->GetPathName());
        for(const auto& H:CRVehicleContactDiagnostics::Drain())
        {
            if(H.InitialOverlap||FMath::Abs(H.Impulse.X)<1500.)continue;
            if(First<0&&H.Car==B->GetName()&&Released.Contains(H.OtherActor))First=I;
            if(Next<0&&H.Car==C->GetName()&&H.OtherActor==B->GetPathName())Next=I;
        }
        PeakB=FMath::Max(PeakB,B->Collision->GetPhysicsLinearVelocity().X);
        PeakC=FMath::Max(PeakC,C->Collision->GetPhysicsLinearVelocity().X);
    }
    AddInfo(FString::Printf(TEXT("DERBY_RACK frames=%d/%d released=%d vx_cm_s=%.1f/%.1f dxC_cm=%.1f"),
        First,Next,Released.Num(),PeakB,PeakC,C->GetActorLocation().X-StartC));
    TestTrue(TEXT("A falling load reaches the first parked car"),First>=0&&PeakB>25.&&B->bCoasting);
    TestTrue(TEXT("The free car passes movement through the bumper gap"),
        First>=0&&Next>First&&PeakC>8.&&C->GetActorLocation().X>StartC+1.);
    return true;
}
#endif
