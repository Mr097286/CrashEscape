#include "CRGame.h"
#include "CRMovingFleetData.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
namespace
{
// A fixed centre-distance threshold cannot describe two narrow motorcycles.
// Test their actual welded boxes on all separating axes, allowing 2cm solver slop.
bool BoxesSeparated(const UBoxComponent* A,const UBoxComponent* B)
{
 const FVector EA=A->GetScaledBoxExtent(),EB=B->GetScaledBoxExtent();
 const FQuat QA=A->GetComponentQuat(),QB=B->GetComponentQuat();
 const FVector AX[3]={QA.GetAxisX(),QA.GetAxisY(),QA.GetAxisZ()},BX[3]={QB.GetAxisX(),QB.GetAxisY(),QB.GetAxisZ()};
 TArray<FVector> Axes;for(int i=0;i<3;++i){Axes.Add(AX[i]);Axes.Add(BX[i]);for(int j=0;j<3;++j)Axes.Add(FVector::CrossProduct(AX[i],BX[j]));}
 const FVector D=B->GetComponentLocation()-A->GetComponentLocation();
 for(FVector N:Axes)
 {
  if(!N.Normalize())continue;
  double Radius=0;for(int i=0;i<3;++i)Radius+=EA[i]*FMath::Abs(FVector::DotProduct(N,AX[i]))+EB[i]*FMath::Abs(FVector::DotProduct(N,BX[i]));
  if(FMath::Abs(FVector::DotProduct(D,N))>=Radius-2)return true;
 }
 return false;
}
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFleetContact,"CrashEscape.Physics.FleetContactScenarios",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFleetContact::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
    auto Box=[&](FVector P,FVector E){auto* A=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(A);A->SetRootComponent(B);B->SetBoxExtent(E);B->SetWorldLocation(P);B->SetCollisionProfileName(TEXT("BlockAll"));B->SetMobility(EComponentMobility::Static);B->RegisterComponent();return A;};
    Box(FVector(0,0,-25),FVector(20000,20000,25));
    auto Tick=[&](){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);};
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for(const auto& Model:CRMovingFleet::ActiveModels)for(int Scenario=0;Scenario<5;++Scenario)
    {
        const int K=int(Model.Kind);
        auto* A=W->SpawnActor<ACRVehicle>(FVector(-1100,0,100),FRotator::ZeroRotator,P);A->Configure(ECRVehicleKind(K));A->ParkOnGround();
        ACRVehicle* B=nullptr;AActor* Wall=nullptr;
        if(Scenario!=2){B=W->SpawnActor<ACRVehicle>(FVector(500,Scenario==1?75:0,100),FRotator(0,Scenario==0?180:Scenario==1?90:0,0),P);B->Configure(Scenario==4?ECRVehicleKind::Bizon:ECRVehicleKind(K));B->ParkOnGround();B->bCoasting=true;}
        else Wall=Box(FVector(0,400,300),FVector(6000,20,300));
        A->bCoasting=true;for(int I=0;I<90;++I)Tick();
        UE_LOG(LogTemp,Display,TEXT("CR_CONTACT_BEGIN kind=%d scenario=%d"),K,Scenario);
        const FVector Start=A->GetActorLocation();const float Speed=Scenario==0?1100:1800;
        A->Collision->SetPhysicsLinearVelocity(FVector(Scenario==4?0:Speed,Scenario==2?450:0,0));
        if(B)B->Collision->SetPhysicsLinearVelocity(Scenario==0?FVector(-1100,0,0):Scenario==4?FVector(-1800,0,0):FVector::ZeroVector);
        float PeakLift=0,PeakSpeed=0,MinUp=1,MaxYaw=0;
        for(int I=0;I<150;++I)
        {
            Tick();PeakLift=FMath::Max(PeakLift,float(A->GetActorLocation().Z-Start.Z));PeakSpeed=FMath::Max(PeakSpeed,float(A->GetVelocity().Size()));MinUp=FMath::Min(MinUp,float(A->GetActorUpVector().Z));
            if(B){PeakLift=FMath::Max(PeakLift,float(B->GetActorLocation().Z-Start.Z));MaxYaw=FMath::Max(MaxYaw,FMath::Abs(FMath::FindDeltaAngleDegrees(Scenario==0?180.f:Scenario==1?90.f:0.f,float(B->GetActorRotation().Yaw))));}
        }
        AddInfo(FString::Printf(TEXT("CONTACT_LAB kind=%d scenario=%d impacts=%d hp=%.1f lift=%.1f up=%.3f speed=%.1f yaw=%.1f"),K,Scenario,A->ImpactCount,A->Health,PeakLift,MinUp,A->GetVelocity().Size2D(),MaxYaw));
        TestTrue(TEXT("Contacts cannot create launch energy on a flat surface"),PeakLift<180&&PeakSpeed<Speed*1.7f&&MinUp>.40f);
        if(B)
        {
            TestTrue(TEXT("A physical collision damages both cars and leaves both driveable"),A->Health<A->MaxHealth()&&B->Health<B->MaxHealth()&&A->Health>A->MaxHealth()*.55f&&B->Health>B->MaxHealth()*.55f);
            bool Separated=true;for(auto* Own:{A->Collision.Get(),A->CabinCollision.Get()})for(auto* Other:{B->Collision.Get(),B->CabinCollision.Get()})Separated&=BoxesSeparated(Own,Other);
            TestTrue(TEXT("Bodies separate rather than remaining interlocked"),Separated);
            TestTrue(TEXT("Actual contact creates visible dent data on both cars"),A->Dents.Num()>0&&B->Dents.Num()>0);
            if(Scenario==1)TestTrue(TEXT("Off-centre side impact rotates the victim"),MaxYaw>3);
            B->Destroy();
        }
        else
        {
            TestTrue(TEXT("A grazing contact slides along the wall without stopping forward travel"),A->GetActorLocation().X>Start.X+2000&&A->GetActorLocation().Y<400);
            Wall->Destroy();
        }
        A->Destroy();
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif

