#include "CRChaosAbilities.h"
#include "CRPickups.h"
#include "CRAbilityIconGeometry.h"
#include "Components/BoxComponent.h"
#include "ProceduralMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCROilTrailTest,"CrashEscape.Gameplay.OilTrail",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCROilTrailTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_OilTrailTest")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;S->StartTime=-10;W->BeginPlay();S->HandleBeginPlay();
    auto* Floor=W->SpawnActor<AActor>();auto* Box=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Box);Box->SetBoxExtent(FVector(10000,10000,25));Box->SetWorldLocation(FVector(0,0,-25));Box->SetCollisionProfileName(TEXT("BlockAll"));Box->SetMobility(EComponentMobility::Static);Box->RegisterComponent();
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto Car=[&](FVector Pos){auto* C=W->SpawnActor<ACRVehicle>(Pos,FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind::Trap);C->GroundedWheels=4;return C;};
    auto* Own=Car(FVector(0,0,95));auto* Rival=Car(FVector(2000,2000,95));
    auto* Oil=W->SpawnActorDeferred<ACRRoadTrap>(ACRRoadTrap::StaticClass(),FTransform::Identity);Oil->Kind=ECRPickupKind::Oil;Oil->BornAt=-1;Oil->OilStopAt=2.4f;Oil->OilSource=Own;
    TestTrue(TEXT("Oil begins on supported road"),Oil->AppendOilSample(Own));Oil->FinishSpawning(FTransform::Identity);
    for(int I=1;I<=12;++I){Own->SetActorLocationAndRotation(FVector(I*100,I*I*2,95),FRotator(0,I*2,0),false,nullptr,ETeleportType::TeleportPhysics);Own->GroundedWheels=4;TestTrue(TEXT("Curved path is sampled"),Oil->AppendOilSample(Own));}
    TestTrue(TEXT("Trail extends well beyond a single puddle"),Oil->OilSamples.Num()>12&&FVector::Dist2D(Oil->OilSamples[0].Center,Oil->OilSamples.Last().Center)>1000);
    TestTrue(TEXT("Oil is surface-only, with no blocking geometry"),Oil->Surface->GetCollisionEnabled()==ECollisionEnabled::NoCollision);
    // Reproduce the circuit's non-colliding road/paint layer above its floor.
    auto* Paint=NewObject<UProceduralMeshComponent>(Floor);Paint->RegisterComponent();Paint->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    const TArray<FVector> PaintV={FVector(-10000,-10000,2),FVector(10000,-10000,2),FVector(10000,10000,2),FVector(-10000,10000,2)};
    Paint->CreateMeshSection_LinearColor(0,PaintV,{0,1,2,0,2,3},{},{},{},{},false);
    Oil->BuildOilVisual();const auto* Slick=Oil->Surface->GetProcMeshSection(0);
    TestNotNull(TEXT("Oil has rendered surface geometry"),Slick);
    if(Slick)for(const auto& Vertex:Slick->ProcVertexBuffer)
    {
        const float Z=Oil->Surface->GetComponentTransform().TransformPosition(Vertex.Position).Z;
        if(Z<=2.2f||Z>8){AddError(TEXT("Slick must sit above visible lane paint and close to the road"));break;}
    }
    if(Slick)
    {
        int Backfaces=0;const auto& V=Slick->ProcVertexBuffer;const auto& T=Slick->ProcIndexBuffer;
        for(int I=0;I+2<T.Num();I+=3)
        {
            const FVector Face=FVector::CrossProduct(V[T[I+1]].Position-V[T[I]].Position,V[T[I+2]].Position-V[T[I]].Position);
            if(Oil->Surface->GetComponentTransform().TransformVectorNoScale(Face).Z>.01)++Backfaces;
        }
        TestEqual(TEXT("Connected oil and droplets both face upward with backface culling enabled"),Backfaces,0);
    }
    const FVector Middle=Oil->OilSamples[Oil->OilSamples.Num()/2].Center;
    Rival->SetActorLocation(Middle+FVector(0,450,94),false,nullptr,ETeleportType::TeleportPhysics);Rival->GroundedWheels=4;
    TestTrue(TEXT("Fast swept crossing touches oil even if final position is outside"),Oil->TryAffect(Rival,Middle+FVector(0,-450,94)));
    TestTrue(TEXT("Crossing starts actual grip loss"),Rival->OilUntil>2);
    Rival->SetActorLocation(Middle+FVector(0,800,94),false,nullptr,ETeleportType::TeleportPhysics);
    TestFalse(TEXT("Driving alongside trail is unaffected"),Oil->TryAffect(Rival,Rival->GetActorLocation()));
    Rival->SetActorLocation(Middle+FVector(0,0,650),false,nullptr,ETeleportType::TeleportPhysics);
    TestFalse(TEXT("Another road above the oil is unaffected"),Oil->TryAffect(Rival,Rival->GetActorLocation()));
    Rival->SetActorLocation(Middle+FVector(0,0,94),false,nullptr,ETeleportType::TeleportPhysics);Rival->ShieldUntil=10;
    TestFalse(TEXT("Shield protects from trail"),Oil->TryAffect(Rival,Rival->GetActorLocation()));Rival->ShieldUntil=0;Rival->GroundedWheels=0;
    TestFalse(TEXT("Airborne car is unaffected"),Oil->TryAffect(Rival,Rival->GetActorLocation()));
    const int Count=Oil->OilSamples.Num();Own->GroundedWheels=0;TestFalse(TEXT("Jump ends emission"),Oil->AppendOilSample(Own));TestEqual(TEXT("Jump cannot draw floating oil"),Oil->OilSamples.Num(),Count);
    Own->GroundedWheels=4;Own->SetActorLocation(FVector(5000,0,95),false,nullptr,ETeleportType::TeleportPhysics);TestFalse(TEXT("Teleport-sized gap cannot be filled with oil"),Oil->AppendOilSample(Own));TestEqual(TEXT("Gap preserves existing trail"),Oil->OilSamples.Num(),Count);
    TArray<FVector> V;TArray<int32> T;TArray<FVector2D> UV;CRAbilityIcons::Build(ECRPickupKind::Oil,V,T,&UV);
    TestEqual(TEXT("Drop material has UV per vertex"),V.Num(),UV.Num());TestTrue(TEXT("Hot drop has a filled center"),V.Num()>100&&UV[0].Y==0);
    for(int Index:T)if(Index<0||Index>=V.Num()){AddError(TEXT("Invalid oil icon triangle index"));break;}
    Oil->OilStopAt=-11;Oil->BornAt=-12;Oil->Tick(.1f);TestTrue(TEXT("Expired trail is cleaned up"),Oil->IsActorBeingDestroyed());
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif

void CROilTrailVisuals(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    extern void CROilRoadQA(ACRController*);CROilRoadQA(PC);
    if(!FParse::Param(FCommandLine::Get(),TEXT("CROilTrailQA")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;const float Now=W->GetTimeSeconds();
    static int Stage=0,Frame=0;static float At=0;static TWeakObjectPtr<ACRVehicle> Car,Rival;static TWeakObjectPtr<ACameraActor> Camera;static TWeakObjectPtr<ACRRoadTrap> Oil;static TWeakObjectPtr<ACRPowerup> Orb;
    auto Fail=[&](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_OIL_VISUAL_FAILED %s"),Why);Stage=99;FPlatformMisc::RequestExitWithStatus(false,1);};
    auto Focus=[&](FVector P,FVector Offset){Camera->SetActorLocationAndRotation(P+Offset,(-Offset).Rotation());PC->SetViewTarget(Camera.Get());};
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/OilTrail-2026-10-14"),Name),false,false);};
    if(Stage==0&&Now>5)
    {
        for(TActorIterator<ACRDriver> It(W);It;++It)if(It->bBot)It->SetActorTickEnabled(false);
        auto* State=W->GetGameState<ACRGameState>();State->StartTime=Now;State->EndTime=Now+300;
        if(D->Vehicle)D->ExitVehicle(false);FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Car=W->SpawnActor<ACRVehicle>(FVector(-3900,3800,400),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();
        Rival=W->SpawnActor<ACRVehicle>(FVector(-3800,4200,400),FRotator::ZeroRotator,P);Rival->Configure(ECRVehicleKind::Jumper);Rival->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,-260,20));if(!D->Enter(Car.Get())){Fail(TEXT("enter"));return;}
        Camera=W->SpawnActor<ACameraActor>();Camera->GetCameraComponent()->SetFieldOfView(56);
        Orb=W->SpawnActor<ACRPowerup>(Car->GetActorLocation()+FVector(-850,-250,90),FRotator::ZeroRotator,P);Orb->Kind=ECRPickupKind::Oil;Orb->RefreshPickup();
        D->HeldAbility=ECRPickupKind::Oil;D->SecondaryAbility=ECRPickupKind::Oil;
        Focus(Orb->GetActorLocation(),FVector(-230,-330,70));At=Now;Stage=1;
    }
    if(Stage==1&&Now-At>.8f){Shot(TEXT("hot-oil-drop.png"));At=Now;Stage=2;}
    if(Stage==2&&Now-At>.3f)
    {
        D->AbilityReady=0;D->UseAbilitySlot(0,FVector::ZeroVector);
        for(TActorIterator<ACRRoadTrap> It(W);It;++It)if(It->Kind==ECRPickupKind::Oil&&It->GetOwner()==D)Oil=*It;
        if(!Oil.IsValid()){Fail(TEXT("activation"));return;}
        Car->SetDriveInput(1,.14f);Car->Collision->SetPhysicsLinearVelocity(FVector(850,0,0));At=Now;Stage=3;
    }
    if(Stage==3)
    {
        Car->SetDriveInput(.5f,.18f);Focus(Oil->GetActorLocation()+FVector(650,50,0),FVector(-1050,-1550,1050));
        if(Now-At>1.3f&&Frame==0){Shot(TEXT("oil-emitting.png"));++Frame;}
        if(Now-At>2.7f)
        {
            Car->SetDriveInput(0,0);Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
            if(Oil->OilSamples.Num()<5){Fail(TEXT("trail did not extend"));return;}
            const FVector P=Oil->OilSamples[Oil->OilSamples.Num()/2].Center;
            Rival->SetActorLocationAndRotation(P+FVector(0,-260,130),FRotator(0,75,0),false,nullptr,ETeleportType::TeleportPhysics);Rival->Collision->SetPhysicsLinearVelocity(FVector(150,800,0));Rival->bCoasting=true;
            Shot(TEXT("oil-trail.png"));At=Now;Stage=4;
        }
    }
    if(Stage==4&&Now-At>.35f)
    {
        Shot(TEXT("oil-crossing.png"));UE_LOG(LogTemp,Display,TEXT("CR_OIL_VISUAL samples=%d grip_until=%.2f now=%.2f"),Oil->OilSamples.Num(),Rival->OilUntil,Now);
        if(Rival->OilUntil<=Now){Fail(TEXT("rival failed to slip"));return;}Stage=5;At=Now;
    }
    if(Stage==5&&Now-At>.5f){UE_LOG(LogTemp,Display,TEXT("CR_OIL_VISUAL_OK"));Stage=99;FPlatformMisc::RequestExitWithStatus(false,0);}
    if(Now>30&&Stage!=99)Fail(TEXT("timeout"));
#endif
}
