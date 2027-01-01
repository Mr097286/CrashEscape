#include "CRGame.h"
#include "CRPanelDebris.h"
#include "CRJumpKartData.h"
#include "CRFleetPanelData.h"
#include "Engine/StaticMesh.h"
#include "CRPhaseEcho.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "AIController.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
namespace
{
    struct FPanelWorld
    {
        UWorld* W;ACRGameState* State;FActorSpawnParameters Spawn;
        FPanelWorld()
        {
            W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
            W->InitializeActorsForPlay(FURL());State=W->SpawnActor<ACRGameState>();W->SetGameState(State);State->EndTime=1000;
            W->BeginPlay();State->HandleBeginPlay();
            auto* A=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(A);A->SetRootComponent(B);B->SetBoxExtent(FVector(30000,30000,25));B->SetWorldLocation(FVector(0,0,-25));B->SetCollisionProfileName(TEXT("BlockAll"));B->SetMobility(EComponentMobility::Static);B->RegisterComponent();
            Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        }
        ACRVehicle* Car(FVector P=FVector::ZeroVector)
        {auto* C=W->SpawnActor<ACRVehicle>(P+FVector(0,0,110),FRotator::ZeroRotator,Spawn);C->Configure(ECRVehicleKind::Jumper);C->ParkOnGround();return C;}
        ACRDriver* Drive(ACRVehicle* C)
        {auto* D=W->SpawnActor<ACRDriver>(C->GetActorLocation()+FVector(0,-280,70),FRotator::ZeroRotator,Spawn);W->SpawnActor<AAIController>()->Possess(D);D->Enter(C);D->SetSteeringControls(true);return D;}
        void Tick(int Frames){for(int I=0;I<Frames;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}}
        ~FPanelWorld(){W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);}
    };
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPanelProgressionTest,"CrashEscape.Gameplay.ProgressivePanels",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPanelProgressionTest::RunTest(const FString&)
{

    FPanelWorld F;auto* C=F.Car();C->Configure(ECRVehicleKind::Muscle);
    auto* Front=C->PanelComponent(0);auto* Rear=C->PanelComponent(1);
    if(!TestNotNull(TEXT("Imported front bumper exists"),Front)||!TestNotNull(TEXT("Imported rear bumper exists"),Rear))return false;
    const auto Rest=Front->GetRelativeTransform();
    const FVector Hit=C->GetActorTransform().TransformPosition(C->PanelHitPoint(0));
    const float Dose=C->MaxHealth()*.14f;
    C->DamagePanels(Dose,Hit);C->AddDent(Hit,Dose);
    TestTrue(TEXT("One hit bends but retains the bumper"),C->PanelWear[0]>=15&&C->PanelWear[0]<40&&Front->IsVisible()&&!C->IsPanelDetached(0));
    TestFalse(TEXT("Bent bumper changes its actual imported pose"),Front->GetRelativeTransform().Equals(Rest,.01f));
    TestTrue(TEXT("Rear bodywork remains undamaged"),C->PanelWear[1]==0&&Rear->IsVisible());
    C->DamagePanels(Dose,Hit);
    TestTrue(TEXT("Second hit produces a loose attached bumper"),C->PanelWear[0]>=40&&C->PanelWear[0]<85&&Front->IsVisible());
    C->DamagePanels(Dose,Hit);C->DamagePanels(Dose,Hit);
    TestTrue(TEXT("Repeated localized damage detaches only the front bumper"),C->IsPanelDetached(0)&&!Front->IsVisible()&&Rear->IsVisible());
    TestTrue(TEXT("Exposed front loses protection"),C->PanelDamageMultiplier(Hit)>1.f);
    int Pieces=0;for(TActorIterator<ACRPanelDebris> I(F.W);I;++I)if(!I->ActorHasTag(TEXT("CR_InternalScrap"))){++Pieces;TestTrue(TEXT("Detached bumper uses physical mesh"),I->Mesh->IsSimulatingPhysics());}
    TestEqual(TEXT("A panel detaches exactly once"),Pieces,1);
    auto* Late=F.Car(FVector(0,2000,0));Late->Configure(ECRVehicleKind::Muscle);Late->PanelWear=C->PanelWear;Late->Refresh();
    TestTrue(TEXT("Replicated snapshot preserves hidden bumper"),Late->IsPanelDetached(0)&&!Late->PanelComponent(0)->IsVisible());Late->Destroy();
    C->RepairAtGarage();
    TestTrue(TEXT("Repair restores pose, visibility, dents and wear"),Front->IsVisible()&&Front->GetRelativeTransform().Equals(Rest,.01f)&&C->PanelWear[0]==0&&C->Dents.IsEmpty());
    C->ShieldUntil=F.W->GetTimeSeconds()+10;C->Damage(50,Hit);
    TestEqual(TEXT("Shield blocks panel damage"),int(C->PanelWear[0]),0);C->ShieldUntil=0;
    C->Damage(10,Hit,false,4);TestEqual(TEXT("Zone damage does not detach bodywork"),int(C->PanelWear[0]),0);
    F.Tick(510);
    for(TActorIterator<ACRPanelDebris> I(F.W);I;++I)TestTrue(TEXT("Persistent panels keep chassis collision"),I->Mesh->GetCollisionResponseToChannel(ECC_PhysicsBody)==ECR_Block);

    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPanelHandlingTest,"CrashEscape.Gameplay.DamagedSuspensionDrive",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPanelHandlingTest::RunTest(const FString&)
{
    FPanelWorld F;auto* Clean=F.Car(FVector(-7000,-3500,0));auto* Damaged=F.Car(FVector(-7000,3500,0));
    auto* D1=F.Drive(Clean);auto* D2=F.Drive(Damaged);
    const FVector Corner=Damaged->GetActorTransform().TransformPosition(FVector(120,120,0));Damaged->Damage(30,Corner);Damaged->Damage(30,Corner);
    const FVector A=Clean->GetActorLocation(),B=Damaged->GetActorLocation();
    for(int I=0;I<240;++I){D1->AddMovementInput(FVector::ForwardVector,1,true);D2->AddMovementInput(FVector::ForwardVector,1,true);F.Tick(1);}
    const FVector DA=Clean->GetActorLocation()-A,DB=Damaged->GetActorLocation()-B;
    UE_LOG(LogTemp,Display,TEXT("CR_PANEL_DRIVE clean=%s damaged=%s speed=%.1f up=%.3f"),*DA.ToString(),*DB.ToString(),Damaged->GetVelocity().Size2D(),Damaged->GetActorUpVector().Z);
    TestTrue(TEXT("Damaged car can still accelerate and travel normally"),DB.X>1500&&Damaged->GetVelocity().Size2D()>800);
    TestTrue(TEXT("Damaged front corner creates bounded, measurable steering pull"),FMath::Abs(DB.Y)>FMath::Abs(DA.Y)+3&&FMath::Abs(DB.Y)<1400);
    TestTrue(TEXT("Damage does not launch or roll the car on flat ground"),Damaged->GetActorUpVector().Z>.85f&&FMath::Abs(DB.Z)<60);
    Damaged->RepairAtGarage();TestEqual(TEXT("Repair removes suspension force penalty"),Damaged->SuspensionDamage(0),0.f);
    D1->Destroy();Clean->Destroy();
    Damaged->SetActorLocationAndRotation(FVector(-1600,3500,75),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);
    Damaged->Collision->SetPhysicsLinearVelocity(FVector(900,0,0));Damaged->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
    auto* Panel=F.W->SpawnActor<ACRPanelDebris>(FVector(-600,3500+Damaged->PhysicsContact(0).Y,25),FRotator::ZeroRotator,F.Spawn);
    // A flat bonnet can remain still while virtual tyres roll across it.
    // Use the current deep bumper as a loose obstacle so physical contact
    // must actually displace it, without rescaling the supplied geometry.
    const auto* Layout=CRFleetPanels::Find(ECRVehicleKind::Muscle);
    auto* Hood=Layout?LoadObject<UStaticMesh>(nullptr,Layout->Parts[0].Path):nullptr;
    if(!TestNotNull(TEXT("Loose bodywork fixture exists"),Hood))return false;
    Panel->LaunchPanel(Hood,FVector::ZeroVector);
    Panel->Mesh->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
    const FVector Offset=Panel->Mesh->Bounds.Origin-Panel->GetActorLocation();
    Panel->SetActorLocation(FVector(-600,3500+Damaged->PhysicsContact(0).Y,Panel->Mesh->Bounds.BoxExtent.Z+2)-Offset,false,nullptr,ETeleportType::TeleportPhysics);
    const FVector ScrapStart=Panel->GetActorLocation();bool SawPanel=false;float PeakLift=0;float MinUpright=1;float PeakScrapMotion=0;
    for(int I=0;I<180;++I)
    {
        D2->AddMovementInput(FVector::ForwardVector,1,true);F.Tick(1);
        PeakLift=FMath::Max(PeakLift,float(Damaged->GetActorLocation().Z-75));MinUpright=FMath::Min(MinUpright,float(Damaged->GetActorUpVector().Z));
        PeakScrapMotion=FMath::Max(PeakScrapMotion,float(FVector::Dist(Panel->GetActorLocation(),ScrapStart)));
        for(int Wheel=0;Wheel<4;++Wheel)
        {
            const FVector Foot=Damaged->GetActorTransform().TransformPosition(Damaged->PhysicsContact(Wheel));FHitResult H;
            FCollisionQueryParams Q(SCENE_QUERY_STAT(PanelContactTest),false,Damaged);Q.AddIgnoredActor(D2);
            if(F.W->LineTraceSingleByObjectType(H,Foot+FVector(0,0,100),Foot-FVector(0,0,38),FCollisionObjectQueryParams(ECC_PhysicsBody),Q))SawPanel|=H.GetActor()==Panel;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("CR_PANEL_OBSTACLE contact=%d moved=%.1f peak_moved=%.1f lift=%.1f upright=%.3f"),SawPanel,FVector::Dist(Panel->GetActorLocation(),ScrapStart),PeakScrapMotion,PeakLift,MinUpright);
    TestTrue(TEXT("A tyre actually encounters current loose bodywork and moves it"),SawPanel&&PeakScrapMotion>2);
    TestTrue(TEXT("Crossing loose bodywork stays bounded instead of launching the car"),PeakLift<80&&MinUpright>.8f&&Damaged->GetActorLocation().X>500);
    return true;
}
#endif
