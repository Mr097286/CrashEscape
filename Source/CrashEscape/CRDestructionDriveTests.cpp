#include "CRGame.h"
#include "CRConceptRoute.h"
#include "CRDestructibleProp.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRDestructionDrive,"CrashEscape.Physics.DestructionDrive",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRDestructionDrive::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_DestructionDrive")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
    auto Tick=[&](int N){for(int I=0;I<N;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}};
    auto* Floor=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(B);B->SetBoxExtent(FVector(14000,14000,25));B->SetWorldLocation(FVector(0,0,-25));B->SetCollisionProfileName(TEXT("BlockAll"));B->SetMobility(EComponentMobility::Static);B->RegisterComponent();
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,90),FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind::Rocket);C->ParkOnGround();Tick(60);
    TestEqual(TEXT("Parked transmission is neutral"),int(C->CurrentGear),0);
    C->SetActorTickEnabled(false);C->Collision->SetSimulatePhysics(false);
    C->SetDriveInput(1,0);C->GroundedWheels=4;C->UpdateTransmission(.1,0,true);TestEqual(TEXT("Throttle engages first gear"),int(C->CurrentGear),1);
    const float Limits[]={0,.23f,.40f,.61f,.82f};
    for(int Gear=1;Gear<5;++Gear)
    {
        Tick(48);C->SetDriveInput(1,0);C->GroundedWheels=4;C->UpdateTransmission(.1,C->Speed()*Limits[Gear]*.9f,true);
        TestEqual(TEXT("Upshift advances by exactly one gear"),int(C->CurrentGear),Gear+1);
        TestTrue(TEXT("Upshift briefly reduces engine torque"),C->TransmissionTorque()<.25f);
        for(int I=0;I<20;++I)C->UpdateTransmission(.016f,C->Speed()*Limits[Gear]*.9f,true);
        TestTrue(TEXT("RPM falls after an upshift"),C->EngineRPM<5500&&C->EngineRPM>1500);
    }
    Tick(48);C->SetDriveInput(-1,0);C->UpdateTransmission(.1,0,true);TestEqual(TEXT("Reverse engages only near a stop"),int(C->CurrentGear),-1);
    C->SetDriveInput(0,0);C->UpdateTransmission(.1,0,false);TestEqual(TEXT("Leaving car returns to neutral"),int(C->CurrentGear),0);C->Destroy();
    auto* Route=W->SpawnActorDeferred<ACRConceptRoute>(ACRConceptRoute::StaticClass(),FTransform(FVector(0,0,5000)),nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    Route->Points={{0,0,0},{250,0,0},{500,0,0},{750,0,0},{1000,0,0},{1250,0,0},{1500,0,0}};Route->Width=1000;Route->bSupports=false;Route->FinishSpawning(FTransform(FVector(0,0,5000)));Tick(2);
    auto RailHit=[&](float X,float Sign){FHitResult H;return W->LineTraceSingleByChannel(H,FVector(X,Sign*400,5040),FVector(X,Sign*600,5040),ECC_Visibility);};
    TestTrue(TEXT("Guardrail has real collision before impact"),RailHit(450,1));
    TestFalse(TEXT("Slow scrape does not remove rail"),Route->BreakRail(FVector(450,500,5040),200,Floor));
    TestTrue(TEXT("A single solid hit breaks the bridge rail"),Route->BreakRail(FVector(450,500,5040),900,Floor));Tick(2);
    TestFalse(TEXT("Broken panel leaves no invisible collision"),RailHit(450,1));TestFalse(TEXT("Panel joint clears a car-width exit"),RailHit(570,1));
    TestTrue(TEXT("Opposite side of bridge stays intact"),RailHit(450,-1));
    FHitResult H;TestTrue(TEXT("Road deck remains solid after rail destruction"),W->LineTraceSingleByChannel(H,FVector(450,0,5200),FVector(450,0,4900),ECC_Visibility));
    auto* RailCar=W->SpawnActor<ACRVehicle>(FVector(1250,0,5090),FRotator(0,90,0),P);RailCar->Configure(ECRVehicleKind::Trap);RailCar->ParkOnGround();Tick(30);
    const int BrokenBefore=Route->BrokenRailPanels.Num();RailCar->bCoasting=true;RailCar->Collision->SetPhysicsLinearVelocity(FVector(0,1600,0));Tick(80);
    AddInfo(FString::Printf(TEXT("REAL_RAIL_BREAK panels=%d travel=%s"),Route->BrokenRailPanels.Num()-BrokenBefore,*RailCar->GetActorLocation().ToString()));
    TestTrue(TEXT("Driving car breaks an intact rail in a real Chaos contact"),Route->BrokenRailPanels.Num()>BrokenBefore);
    TestTrue(TEXT("Car continues through breach and falls below bridge"),RailCar->GetActorLocation().Y>900&&RailCar->GetActorLocation().Z<4900);
    RailCar->Destroy();Route->Destroy();
    auto* Tree=W->SpawnActor<ACRDestructibleProp>(FVector(5000,5000,0),FRotator::ZeroRotator,P);Tree->Kind=ECRPropKind::Tree;Tree->IntactMesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Environment/Toy/Meshes/SM_T01_Oak.SM_T01_Oak"));Tree->Rebuild();
    TestNotNull(TEXT("Real tree mesh exists"),Tree->IntactMesh.Get());
    TestFalse(TEXT("Light tree contact leaves tree standing"),Tree->ReceiveImpact(400,Tree->GetActorLocation(),Floor));TestTrue(TEXT("Fast impact breaks tree"),Tree->ReceiveImpact(1500,Tree->GetActorLocation(),Floor));
    TestTrue(TEXT("Broken tree stops blocking cars"),Tree->Mesh->GetCollisionEnabled()==ECollisionEnabled::NoCollision);TestTrue(TEXT("Broken tree leaves visible stump"),Tree->Stump->IsVisible());Tree->Destroy();
    for(int Case=0;Case<3;++Case)
    {
        auto* A=W->SpawnActor<ACRVehicle>(FVector(-850,Case*1500,90),FRotator::ZeroRotator,P);A->Configure(ECRVehicleKind::Trap);A->ParkOnGround();
        auto* Victim=W->SpawnActor<ACRVehicle>(FVector(0,Case*1500,90),FRotator(0,Case==1?90:0,0),P);Victim->Configure(ECRVehicleKind::Trap);Victim->ParkOnGround();Tick(60);
        const float StartZ=Victim->GetActorLocation().Z;A->bCoasting=true;A->Collision->SetPhysicsLinearVelocity(FVector(Case==2?2600:1600,0,0));
        float Peak=0,PeakV=0;for(int I=0;I<75;++I){Tick(1);Peak=FMath::Max(Peak,float(Victim->GetActorLocation().Z-StartZ));PeakV=FMath::Max(PeakV,float(Victim->GetVelocity().Z));}
        const float LostA=A->MaxHealth()-A->Health,LostV=Victim->MaxHealth()-Victim->Health;
        AddInfo(FString::Printf(TEXT("REAL_CONTACT case=%d attacker=%.2f victim=%.2f rise=%.1f vertical=%.1f dents=%d"),Case,LostA,LostV,Peak,PeakV,Victim->Dents.Num()));
        TestTrue(TEXT("Actual Chaos ram hurts victim substantially more"),LostV>LostA*2.f&&LostV>10&&LostV<=Victim->MaxHealth()*.275f+.1f);TestTrue(TEXT("Road-level contact does not launch car into air"),Peak<160&&PeakV<650);
        TestTrue(TEXT("Impact creates persistent body dent"),!Victim->Dents.IsEmpty());A->Destroy();Victim->Destroy();
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
