#include "CRGame.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "CRVehicleContactDiagnostics.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

namespace
{
struct FRoofCrashLab
{
    UWorld* W=UWorld::CreateWorld(EWorldType::Game,false);
    FActorSpawnParameters Spawn;

    FRoofCrashLab()
    {
        GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
        W->InitializeActorsForPlay(FURL());
        auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);
        S->StartTime=-3;S->EndTime=1000;
        W->BeginPlay();S->HandleBeginPlay();
        auto* Ground=W->SpawnActor<AActor>();
        auto* Slab=NewObject<UBoxComponent>(Ground);Ground->SetRootComponent(Slab);
        Slab->SetBoxExtent(FVector(30000,30000,40));
        Slab->SetWorldLocation({0,0,-40});Slab->SetCollisionProfileName(TEXT("BlockAll"));
        Slab->SetMobility(EComponentMobility::Static);Slab->RegisterComponent();
        Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        CRVehicleContactDiagnostics::Reset();
    }
    ~FRoofCrashLab()
    {
        CRVehicleContactDiagnostics::Reset();
        W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    }
    ACRVehicle* Car(ECRVehicleKind Kind,FVector P,const FRotator& R)
    {
        auto* C=W->SpawnActor<ACRVehicle>(P,R,Spawn);
        C->bOnFoundryGrid=true;C->Configure(Kind);
        C->bCoasting=true;C->Collision->SetEnableGravity(true);C->Collision->WakeAllRigidBodies();
        return C;
    }
    void Step(int Frame)
    {
        CRVehicleContactDiagnostics::SetFrame(Frame);
        ++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60.f);
    }
    static double Crush(const ACRVehicle& C)
    {
        double Sum=0.;
        for(const auto& D:C.Dents)Sum+=D.Push.Size();
        return Sum;
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRoofCrash,"CrashEscape.Physics.RoofCrash",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRoofCrash::RunTest(const FString&)
{
    // No manual PhysicsHit or angular impulse. A light nose strike, followed
    // by a faster flank strike from the very same car, with a real air gap.
    {
        FRoofCrashLab Lab;
        auto* B=Lab.Car(ECRVehicleKind::Baklan,{0,0,350},FRotator(0,0,180));
        const double Bottom=B->CabinCollision->Bounds.GetBox().Min.Z;
        B->SetActorLocation(B->GetActorLocation()+FVector(0,0,6.-Bottom),false,nullptr,ETeleportType::TeleportPhysics);
        auto* D=Lab.W->SpawnActor<ACRDriver>(B->GetActorLocation()+FVector(0,0,220),FRotator::ZeroRotator,Lab.Spawn);
        D->bBot=true;D->SetActorTickEnabled(false);D->SetActorEnableCollision(false);
        TestTrue(TEXT("Driver seated in overturned circuit car"),D->Enter(B));
        for(int I=0;I<115;++I)Lab.Step(-1);
        TestTrue(TEXT("Roof is resting on the ground with no tyre support"),B->GetActorUpVector().Z<-.8&&
            B->GroundedWheels==0&&B->GetVelocity().Size()<100.);
        TestFalse(TEXT("Derby AI cannot reset an inverted circuit participant"),B->RecoverUpright());
        auto* A=Lab.Car(ECRVehicleKind::Bizon,{-870,0,150},FRotator::ZeroRotator);
        A->ParkOnGround();
        CRVehicleContactDiagnostics::Observe(B);
        for(int Pass=0;Pass<2;++Pass)
        {
            const FVector Side=B->GetActorRightVector().GetSafeNormal2D();
            const FVector Along=B->GetActorForwardVector().GetSafeNormal2D();
            const FVector Axis=Pass?Side:Along;
            const FVector Heading=Axis*(Pass?3260.:1540.);
            if(Pass)
            {
                FVector Start=B->GetActorLocation()-Axis*850.+Along*88.;
                Start.Z=150;
                A->SetActorLocationAndRotation(Start,Axis.Rotation(),false,nullptr,ETeleportType::TeleportPhysics);
                A->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
                A->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
                A->ParkOnGround();
            }
            Lab.Step(-1);
            CRVehicleContactDiagnostics::Drain();
            const float HP=B->Health;
            const double Depth=Lab.Crush(*B);
            const FVector Before=B->GetActorLocation();
            A->Collision->SetPhysicsLinearVelocity(Heading);
            int Contact=-1,Charges=0;
            double PeakImpulse=0,Spin=0;
            for(int I=0;I<64&&(Contact<0||I<Contact+6);++I)
            {
                const float Previous=B->Health;
                Lab.Step(I);
                for(const auto& H:CRVehicleContactDiagnostics::Drain())
                {
                    if(H.InitialOverlap||H.OtherActor!=A->GetPathName())continue;
                    const double J=FMath::Abs(H.Impulse|H.Normal);
                    if(J>5000.&&Contact<0)Contact=I;
                    PeakImpulse=FMath::Max(PeakImpulse,J);
                }
                if(Previous-B->Health>.1f)++Charges;
                Spin=FMath::Max(Spin,B->Collision->GetPhysicsAngularVelocityInRadians().Size());
            }
            AddInfo(FString::Printf(TEXT("ROOF_CRASH pass=%d frame=%d J_Ns=%.0f HP=%.2f dents_cm=%.2f spin=%.2f up=%.2f charges=%d"),
                Pass,Contact,PeakImpulse*.01,HP-B->Health,Lab.Crush(*B)-Depth,Spin,B->GetActorUpVector().Z,Charges));
            TestTrue(TEXT("A solver impulse moves the exposed roof car"),Contact>=0&&PeakImpulse>5000.&&
                FVector::DotProduct(B->GetActorLocation()-Before,Axis)>2.);
            TestTrue(TEXT("One HP charge despite welded and mirrored contact callbacks"),Charges==1&&HP>B->Health+1.f);
            TestTrue(TEXT("The next panel receives an additional permanent crease"),Lab.Crush(*B)>Depth+.1);
            TestTrue(TEXT("An end hit need not right the car, a corner strike produces spin"),
                Pass?Spin>.25:B->GetActorUpVector().Z<-.7);
        }
        TestEqual(TEXT("No recovery teleport was spent"),B->RecoveryReadyAt,0.f);
    }
    // Isolate normal impulse and torque from tyre and ground friction. Both
    // boxes fall freely, with the striker catching the upper flank. Mirror
    // the approach to prove the roll is signed and can turn through 90°.
    double Roll[2]={};
    for(int Pass=0;Pass<2;++Pass)
    {
        FRoofCrashLab Lab;
        const double Dir=Pass?-1.:1.;
        auto* B=Lab.Car(ECRVehicleKind::Vector,{0,0,4200},FRotator::ZeroRotator);
        auto* A=Lab.Car(ECRVehicleKind::Bizon,{0,-Dir*930.,4200},FRotator(0,Dir*90.,0));
        const FBox BA=A->CabinCollision->Bounds.GetBox(),BB=B->CabinCollision->Bounds.GetBox();
        A->SetActorLocation(A->GetActorLocation()+FVector(0,0,BB.Max.Z-BA.Min.Z-54.),false,nullptr,ETeleportType::TeleportPhysics);
        CRVehicleContactDiagnostics::Observe(B);
        A->Collision->SetPhysicsLinearVelocity({0,Dir*3400.,0});
        int Contact=-1;
        double MinUp=1.;
        for(int I=0;I<89;++I)
        {
            Lab.Step(I);
            for(const auto& H:CRVehicleContactDiagnostics::Drain())
                if(!H.InitialOverlap&&H.OtherActor==A->GetPathName()&&H.Impulse.Size()>5000.&&Contact<0)Contact=I;
            const double Spin=B->Collision->GetPhysicsAngularVelocityInRadians()|B->GetActorForwardVector();
            if(FMath::Abs(Spin)>FMath::Abs(Roll[Pass]))Roll[Pass]=Spin;
            MinUp=FMath::Min(MinUp,B->GetActorUpVector().Z);
        }
        AddInfo(FString::Printf(TEXT("ROOF_FLANK side=%.0f frame=%d spin=%.2f up=%.2f z=%.1f"),Dir,Contact,Roll[Pass],MinUp,B->GetActorLocation().Z));
        TestTrue(TEXT("Actual high side strike rolls the chassis freely above the road"),
            Contact>=0&&MinUp<0.&&B->Health<B->MaxHealth()&&B->GetActorLocation().Z>300.);
    }
    TestTrue(TEXT("Roll reverses when the other flank is struck"),Roll[0]<-.5&&Roll[1]>.5);

    // A pickup clips an exposed sill. The far roof rail can catch a raised
    // kerb as the car slides across the road. No assigned motion or transform
    // after settling. Check both the roll and sustained support.
    // The identical strike on flat asphalt is the control. It should slide,
    // without righting itself or receiving a guaranteed flip.
    for(double Kerb:{0.,52.})
    {
        FRoofCrashLab Lab;
        if(Kerb>0.)
        {
            auto* Verge=Lab.W->SpawnActor<AActor>();
            auto* EdgeBox=NewObject<UBoxComponent>(Verge);Verge->SetRootComponent(EdgeBox);
            EdgeBox->SetBoxExtent(FVector(2500,10000,Kerb*.5));
            EdgeBox->SetWorldLocation({0,-10320.,Kerb*.5});EdgeBox->SetCollisionProfileName(TEXT("BlockAll"));
            EdgeBox->SetMobility(EComponentMobility::Static);EdgeBox->RegisterComponent();
        }
        auto* B=Lab.Car(ECRVehicleKind::Baklan,{0,0,350},FRotator(0,0,180));
        const double Bottom=B->CabinCollision->Bounds.GetBox().Min.Z;
        B->SetActorLocation(B->GetActorLocation()+FVector(0,0,5.-Bottom),false,nullptr,ETeleportType::TeleportPhysics);
        for(int I=0;I<115;++I)Lab.Step(-1);
        const FVector Rest=B->GetActorLocation();
        TestTrue(TEXT("Receiving car settles upside down before the striker arrives"),
            B->GetActorUpVector().Z<-.9&&B->GroundedWheels==0&&B->GetVelocity().Size()<40.);
        const FVector Across=B->GetActorRightVector().GetSafeNormal2D();
        auto* A=Lab.Car(ECRVehicleKind::Bizon,Rest-Across*780.,Across.Rotation());
        A->SetActorLocation(A->GetActorLocation()+FVector(0,0,110.-Rest.Z),
            false,nullptr,ETeleportType::TeleportPhysics);
        CRVehicleContactDiagnostics::Observe(B);
        A->Collision->SetPhysicsLinearVelocity(Across*3820.);
        int Hit=-1,Edge=-1,Righted=-1,Supported=0;
        double PeakSpin=0.,PeakUp=-1.,PeakJ=0.;
        for(int I=0;I<220;++I)
        {
            Lab.Step(I);
            for(const auto& H:CRVehicleContactDiagnostics::Drain())
            {
                if(H.OtherActor!=A->GetPathName()||H.InitialOverlap)continue;
                const double J=FMath::Abs(H.Impulse|H.Normal);
                PeakJ=FMath::Max(PeakJ,J);
                if(Hit<0&&J>5000.)Hit=I;
            }
            const double Up=B->GetActorUpVector().Z;
            PeakSpin=FMath::Max(PeakSpin,FMath::Abs(B->Collision->GetPhysicsAngularVelocityInRadians()|B->GetActorForwardVector()));
            PeakUp=FMath::Max(PeakUp,Up);
            if(Hit>=0&&Edge<0&&FMath::Abs(Up)<.3)Edge=I;
            if(Edge>=0&&Righted<0&&Up>.8)Righted=I;
            Supported=Up>.8&&B->GroundedWheels>=3?Supported+1:0;
        }
        AddInfo(FString::Printf(TEXT("ROOF_RETURN kind=%d kerb=%.0f hit=%d edge=%d upright=%d support=%d J_Ns=%.0f spin=%.2f peak_up=%.2f final_up=%.2f z=%.1f"),
            int(B->Kind),Kerb,Hit,Edge,Righted,Supported,PeakJ*.01,PeakSpin,PeakUp,B->GetActorUpVector().Z,B->GetActorLocation().Z));
        TestTrue(TEXT("A real flank contact moves the car without recovery"),
            Hit>=0&&PeakJ>5000.&&B->RecoveryReadyAt==0.f&&FVector::Dist2D(Rest,B->GetActorLocation())>150.);
        if(Kerb>0.)
            TestTrue(TEXT("The far roof rail catches the raised verge and the chassis rolls back onto loaded tyres"),
                Edge>Hit&&Righted>Edge&&PeakSpin>1.&&Supported>=30);
        else
            TestTrue(TEXT("On flat asphalt the same blow slides the car on its roof"),
                Edge<0&&Righted<0&&PeakUp<-.7&&Supported==0);
    }
    return true;
}
#endif
