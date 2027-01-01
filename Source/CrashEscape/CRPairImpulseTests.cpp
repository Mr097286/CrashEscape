#include "CRGame.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "CRMovingFleetData.h"
#include "CRPairSeparation.h"
#include "CRRamAbility.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

namespace
{
    struct FPairImpactLab
    {
        UWorld* W;
        FActorSpawnParameters Spawn;
        FPairImpactLab()
        {
            W=UWorld::CreateWorld(EWorldType::Game,false);
            GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
            W->InitializeActorsForPlay(FURL());
            auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
            State->StartTime=-3;State->EndTime=1000;
            W->BeginPlay();State->HandleBeginPlay();
            auto* Ground=W->SpawnActor<AActor>();
            auto* Floor=NewObject<UBoxComponent>(Ground);Ground->SetRootComponent(Floor);
            Floor->SetBoxExtent(FVector(10000,10000,25));
            Floor->SetWorldLocation({0,0,-25});Floor->SetCollisionProfileName(TEXT("BlockAll"));Floor->RegisterComponent();
            Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        }
        ~FPairImpactLab()
        {
            W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
        }
        ACRVehicle* Car(ECRVehicleKind Kind,FVector P,double Yaw,bool Seat=false)
        {
            auto* C=W->SpawnActor<ACRVehicle>(P,FRotator(0,Yaw,0),Spawn);
            C->Configure(Kind);
            if(P.Z<200.)C->ParkOnGround();
            if(Seat)
            {
                auto* D=W->SpawnActor<ACRDriver>(C->GetActorLocation()+FVector(0,0,180),C->GetActorRotation(),Spawn);
                D->SetActorTickEnabled(false);D->SetActorEnableCollision(false);D->Enter(C);
            }
            C->bCoasting=true;C->Collision->SetEnableGravity(true);C->Collision->WakeAllRigidBodies();
            return C;
        }
        void Step()
        {
            ++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60.f);
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRBodyPairResponse,"CrashEscape.Physics.PairResponse",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRBodyPairResponse::RunTest(const FString&)
{
    using namespace CRPairSeparation;
    const double Front=TargetSpeed(2000,0,1,1);
    const double Side=TargetSpeed(2000,0,1,0);
    const double Rear=TargetSpeed(2000,0,1,-1);
    const double Slide=TargetSpeed(2000,2800,1,0);
    TestTrue(TEXT("Direct, side, rear and grazing hits give progressively less rebound"),
        Front>Side&&Side>Rear&&Rear>Slide&&Slide>0.);
    TestTrue(TEXT("Speed changes restitution smoothly within bounds"),TargetSpeed(500,0,1,1)==0.&&
        TargetSpeed(1100,0,1,1)<Front&&TargetSpeed(7000,0,1,1)<=835.);
    TestEqual(TEXT("Callback ordering preserves a glancing strike"),TargetSpeed(2000,-2800,0,1),Slide);
    FPairImpactLab Lab;
    for(int Case=0;Case<4;++Case)
    {
        // Snapshot immediately before and immediately after compression,
        // above the ground so no tyre impulse enters the momentum check.
        auto* A=Lab.Car(ECRVehicleKind::Vector,FVector(-330,0,2100),0);
        auto* B=Lab.Car(ECRVehicleKind::Armored,FVector(330,0,2100),Case==0?180:Case==2?0:90);
        const double MA=A->Collision->GetMass(),MB=B->Collision->GetMass();
        const double Initial=Case==0?950.:1900.;
        const double Other=Case==0?-950.:0.;
        const double Tangent=Case==3?1700.:0.;
        A->Collision->SetPhysicsLinearVelocity(FVector(Initial,Tangent,0));
        B->Collision->SetPhysicsLinearVelocity(FVector(Other,0,0));
        A->PhysicsDrive(1.f/60);B->PhysicsDrive(1.f/60);
        const double Common=(MA*Initial+MB*Other)/(MA+MB);
        A->Collision->SetPhysicsLinearVelocity(FVector(Common,Tangent,0));
        B->Collision->SetPhysicsLinearVelocity(FVector(Common,0,0));
        const double Impulse=(Initial-Other)/(1./MA+1./MB);
        const FVector Point(0,Case==1?85.:0.,2100);
        auto Hit=[&](ACRVehicle* First,ACRVehicle* Second,double Sign)
        {
            FHitResult H;H.ImpactPoint=Point;H.ImpactNormal=FVector(Sign,0,0);
            First->PhysicsHit(First->Collision,Second,Second->Collision,H.ImpactNormal*Impulse,H);
        };
        Hit(A,B,-1);
        const float HP1=A->Health,HP2=B->Health;
        Hit(B,A,1);Hit(A,B,-1);
        TestTrue(TEXT("Both normal hits register exactly once"),HP1<A->MaxHealth()&&HP2<B->MaxHealth()&&
            HP1==A->Health&&HP2==B->Health);
        Lab.Step();
        const FVector VA=A->Collision->GetPhysicsLinearVelocity(),VB=B->Collision->GetPhysicsLinearVelocity();
        const double DeltaA=Common-VA.X,DeltaB=VB.X-Common;
        AddInfo(FString::Printf(TEXT("PAIR_RESPONSE case=%d mass=%.0f/%.0f delta=%.1f/%.1f separation=%.1f"),
            Case,MA,MB,DeltaA,DeltaB,VB.X-VA.X));
        TestTrue(TEXT("The two bodies separate along the contact normal"),
            DeltaA>15.&&DeltaB>15.&&VB.X-VA.X<600.);
        TestTrue(TEXT("The lighter body takes the larger speed change"),(MA-MB)*(DeltaA-DeltaB)<0.);
        TestTrue(TEXT("Opposing momentum changes balance, within one frame of drag"),
            FMath::Abs(MA*DeltaA-MB*DeltaB)/(MA+MB)<24.);
        TestTrue(TEXT("Tangential travel survives a sideswipe"),FMath::Abs(VA.Y-Tangent)<35.&&FMath::Abs(VB.Y)<35.);
        A->Collision->SetPhysicsLinearVelocity({-900,0,0});
        B->Collision->SetPhysicsLinearVelocity({900,0,0});
        TestEqual(TEXT("A solver rebound that is already sufficient is left alone"),
            Apply(*A->Collision,*B->Collision,FVector::ForwardVector,Point,FVector(1900,0,0),Impulse),0.);
        A->Destroy();B->Destroy();Lab.Step();
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRamDrivingFleet,"CrashEscape.Gameplay.Ram.DrivingFleet",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRamDrivingFleet::RunTest(const FString&)
{
    int32 Count=0;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        FPairImpactLab Lab;
        auto* A=Lab.Car(Model.Kind,FVector(-660,0,138),0,true);
        auto* B=Lab.Car(ECRVehicleKind::Armored,FVector(590,0,138),Count%3==0?180:Count%3==1?90:0);
        const FString Id=FString::Printf(TEXT("Ram kind=%d "),int(Model.Kind));
        if(!TestTrue(Id+TEXT("seated and armed"),A->Driver&&ACRRamAbility::Activate(A->Driver)))continue;
        const float Before=A->Health,Other=B->Health;
        A->Collision->SetPhysicsLinearVelocity({1800,0,0});
        for(int I=0;I<52;++I)
        {
            A->SetDriveInput(A->Driver&&A->Driver->RamHits==0?.48f:0.f,0.f);
            Lab.Step();
        }
        AddInfo(Id+FString::Printf(TEXT("driver wear=%.4f target damage=%.1f"),Before-A->Health,Other-B->Health));
        TestTrue(Id+TEXT("only driving wear on the attacker"),Before-A->Health<.04f&&
            A->Dents.IsEmpty()&&A->ImpactCount==0&&!A->DetachedMechanical&&!A->DetachedModules);
        TestTrue(Id+TEXT("one charged hit and one victim"),A->Driver&&A->Driver->RamHits==1&&B->Health<Other-8.f&&B->ImpactCount==1);
        ++Count;
    }
    TestEqual(TEXT("Entire selectable fleet tested"),Count,int32(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRamDualContact,"CrashEscape.Gameplay.Ram.DualContact",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRamDualContact::RunTest(const FString&)
{
    FPairImpactLab Lab;
    auto* A=Lab.Car(ECRVehicleKind::Hornet,FVector(-620,0,150),0,true);
    auto* B=Lab.Car(ECRVehicleKind::Ricochet,FVector(620,0,150),180,true);
    if(!TestTrue(TEXT("Both cars armed"),ACRRamAbility::Activate(A->Driver)&&ACRRamAbility::Activate(B->Driver)))return false;
    A->Collision->SetPhysicsLinearVelocity({1300,0,0});B->Collision->SetPhysicsLinearVelocity({-1300,0,0});
    for(int I=0;I<52;++I)Lab.Step();
    for(auto* Car:{A,B})
    {
        TestTrue(TEXT("Opposing powered bumpers consume one charge each"),Car->Driver&&Car->Driver->RamHits==1&&!ACRRamAbility::ForCar(Car));
        TestTrue(TEXT("No self or reflected contact damage"),Car->MaxHealth()-Car->Health<.04f&&Car->Dents.IsEmpty());
    }
    return true;
}
#endif
