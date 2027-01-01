#include "CRGame.h"
#include "CRChaosAbilities.h"
#include "CRPickups.h"
#include "CRDriveProfiles.h"
#include "CRMovingFleetData.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Misc/App.h"
#include "UnrealClient.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRShieldHorizonTest,"CrashEscape.Gameplay.ShieldHorizon",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRShieldHorizonTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_ShieldHorizon")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;S->StartTime=-10;W->BeginPlay();S->HandleBeginPlay();
    auto* Floor=W->SpawnActor<AActor>();auto* Ground=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Ground);Ground->SetBoxExtent(FVector(20000,20000,25));Ground->SetWorldLocation(FVector(0,0,-25));Ground->SetCollisionProfileName(TEXT("BlockAll"));Ground->SetMobility(EComponentMobility::Static);Ground->RegisterComponent();
    auto Tick=[&](int N){for(int I=0;I<N;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}};
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    TSet<uint32> Palette;
    int Cars=0;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        const FString Label=FString::Printf(TEXT("kind=%d "),int32(Model.Kind));
        auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,100),FRotator::ZeroRotator,P);C->Configure(Model.Kind);C->ParkOnGround();
        // The real rigid chassis and the post-physics wheel poses must settle
        // before the first shield fit. Three spawn ticks sampled moving bounds.
        Tick(120);
        const float FitBefore=C->NextShieldFit;
        C->ShieldUntil=S->GetServerWorldTimeSeconds()+10;
        int FitWaitFrames=0;
        while(C->NextShieldFit<=FitBefore&&FitWaitFrames<45){Tick(1);++FitWaitFrames;}
        const bool Fitted=C->ShieldFitKind==uint8(Model.Kind)&&C->NextShieldFit>FitBefore;
        TestTrue(Label+TEXT("shield performs an actual fit after activation"),Fitted);
        Palette.Add(C->ShieldTint().ToFColorSRGB().ToPackedARGB());TestTrue(Label+TEXT("shield visible"),C->ShieldBubble->IsVisible());
        for(int Slot=0;Slot<2;++Slot)
        {
            auto* M=Cast<UMaterialInstanceDynamic>(C->ShieldBubble->GetMaterial(Slot));TestNotNull(Label+TEXT("fleet shield has dynamic materials"),M);
            if(M){FLinearColor Color;TestTrue(Label+TEXT("actual shader receives vehicle palette"),M->GetVectorParameterValue(FMaterialParameterInfo(TEXT("Color")),Color)&&Color.Equals(C->ShieldTint(),.001));}
        }
        const FBox FittedBody=C->VisibleVehicleBounds();
        const float FitCentreError=FVector::Dist(C->ShieldBubble->GetRelativeLocation(),FittedBody.GetCenter());
        // Keep the original one-centimetre centre contract at a known fit event.
        TestTrue(Label+TEXT("known settled fit follows model centre"),Fitted&&C->ShieldBubble->GetRelativeLocation().Equals(FittedBody.GetCenter(),1));
        const float HP=C->Health;C->Damage(25);TestEqual(Label+TEXT("visual change preserves shield protection"),C->Health,HP);

        auto* D=W->SpawnActor<ACRDriver>(C->GetActorLocation()+FVector(0,-300,110),FRotator::ZeroRotator,P);
        auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(Label+TEXT("driver enters shielded active vehicle"),D->Enter(C));
        float MinBoundsClearance=FLT_MAX,MaxBoundsOccupancy=0,MaxCachedCentreError=0;
        int MovingRefits=0,BoundsSamples=0;float LastFit=C->NextShieldFit;
        for(int Frame=0;Frame<120;++Frame)
        {
            C->SetDriveInput(.45f,Frame<60?.6f:-.6f);Tick(1);
            if(C->NextShieldFit>LastFit){++MovingRefits;LastFit=C->NextShieldFit;}
            const FBox Body=C->VisibleVehicleBounds();
            // Both boxes are relative to VisualRoot, including the actual
            // shield mesh origin and scale. This measures bounds enclosure
            // between scheduled half-second refits; an AABB does not prove
            // enclosure by the curved shield surface.
            const FTransform ShieldToVisual=C->ShieldBubble->GetComponentTransform().GetRelativeTransform(C->VisualRoot->GetComponentTransform());
            const FBox ShieldBounds=C->ShieldBubble->CalcBounds(ShieldToVisual).GetBox();
            if(!Body.IsValid||!ShieldBounds.IsValid||Body.Min.ContainsNaN()||Body.Max.ContainsNaN()||ShieldBounds.Min.ContainsNaN()||ShieldBounds.Max.ContainsNaN())
            {
                AddError(Label+TEXT("moving shield bounds must remain finite and valid"));continue;
            }
            const FVector Low=Body.Min-ShieldBounds.Min,High=ShieldBounds.Max-Body.Max,Extent=ShieldBounds.GetExtent();
            const FVector Offset=Body.GetCenter()-ShieldBounds.GetCenter();
            for(int Axis=0;Axis<3;++Axis)
            {
                MinBoundsClearance=FMath::Min(MinBoundsClearance,float(FMath::Min(Low[Axis],High[Axis])));
                if(Extent[Axis]<=0){AddError(Label+TEXT("actual shield mesh bounds have positive extent"));continue;}
                const float Occupancy=(FMath::Abs(Offset[Axis])+Body.GetExtent()[Axis])/Extent[Axis];
                MaxBoundsOccupancy=FMath::Max(MaxBoundsOccupancy,Occupancy);
            }
            MaxCachedCentreError=FMath::Max(MaxCachedCentreError,float(FVector::Dist(C->ShieldBubble->GetRelativeLocation(),Body.GetCenter())));
            ++BoundsSamples;
        }
        TestEqual(Label+TEXT("moving bounds sampled throughout steering"),BoundsSamples,120);
        TestTrue(Label+TEXT("moving shield keeps its scheduled fit updates"),MovingRefits>=3);
        TestTrue(Label+TEXT("actual shield mesh bounds enclose the moving visible vehicle"),MinBoundsClearance>=0&&MaxBoundsOccupancy<=1);
        AddInfo(FString::Printf(TEXT("SHIELD_ACTIVE_FIT kind=%d fitWaitFrames=%d fitCentreError=%.3f movingRefits=%d samples=%d minBoundsClearance=%.3f maxBoundsOccupancy=%.6f maxCachedCentreError=%.3f"),int32(Model.Kind),FitWaitFrames,FitCentreError,MovingRefits,BoundsSamples,MinBoundsClearance,MaxBoundsOccupancy,MaxCachedCentreError));
        C->SetDriveInput(0,0);C->ShieldUntil=0;Tick(1);TestFalse(Label+TEXT("shield expires cleanly"),C->ShieldBubble->IsVisible());
        D->Destroy();AI->Destroy();C->Destroy();++Cars;
    }
    TestEqual(TEXT("Every active vehicle supplies a distinct shield palette"),Palette.Num(),int32(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)));
    TestEqual(TEXT("Every active vehicle receives shield fit and motion coverage"),Cars,int32(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)));
    auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,100),FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind::Trap);C->ParkOnGround();Tick(3);
    auto* D=W->SpawnActor<ACRDriver>(FVector(0,270,100),FRotator::ZeroRotator,P);TestTrue(TEXT("Test driver enters"),D->Enter(C));
    D->HeldAbility=ECRPickupKind::Shield;D->AbilityReady=0;
    const FVector Start=C->GetActorLocation(),Destination(4500,1200,2500);
    TestTrue(TEXT("Starts capture"),C->StartPortalTransit(FVector::ZeroVector,FVector::UpVector,Destination));
    TestTrue(TEXT("Capture retains start rather than instant transfer"),C->GetActorLocation().Equals(Start,1));
    TestFalse(TEXT("Captured car is enterable"),C->IsAvailable());TestFalse(TEXT("Capture cannot stack"),C->StartPortalTransit(FVector::ZeroVector,FVector::UpVector,Destination));
    D->ExitVehicle(false);TestTrue(TEXT("Cannot eject below road"),D->Vehicle==C);D->UseAbility(FVector::ZeroVector);TestEqual(TEXT("Cast while sinking retains charge"),D->HeldAbility,ECRPickupKind::Shield);
    Tick(18);TestTrue(TEXT("Visible descent before fast capture completes"),C->IsTeleporting()&&C->GetActorLocation().Z<Start.Z-50&&FVector::Dist2D(Start,C->GetActorLocation())<300);
    TestTrue(TEXT("No terrain collision while sinking"),C->Collision->GetCollisionEnabled()==ECollisionEnabled::NoCollision&&!C->Collision->IsSimulatingPhysics());
    Tick(25);TestFalse(TEXT("Capture completes"),C->IsTeleporting());TestTrue(TEXT("Destination reached only after sinking"),FVector::Dist2D(C->GetActorLocation(),Destination)<80&&C->GetActorLocation().Z>2400);
    TestTrue(TEXT("Physics restored"),C->Collision->IsSimulatingPhysics()&&C->Collision->GetCollisionEnabled()==ECollisionEnabled::QueryAndPhysics);
    Tick(160);TestTrue(TEXT("Car lands on wheels"),C->GetActorLocation().Z<200&&C->GroundedWheels>0);
    const FVector Surface=C->GetActorLocation();TestTrue(TEXT("Second capture starts"),C->StartPortalTransit(Surface-FVector(0,0,C->WheelBottom()),FVector::UpVector,Destination));Tick(20);S->bOver=true;Tick(1);
    TestTrue(TEXT("Round-end cancels at safe start, restores physics"),!C->IsTeleporting()&&C->GetActorLocation().Equals(Surface,1)&&C->Collision->IsSimulatingPhysics());S->bOver=false;
    TestTrue(TEXT("Destruction scenario starts"),C->StartPortalTransit(Surface-FVector(0,0,C->WheelBottom()),FVector::UpVector,Destination));Tick(20);C->ShatterFromBomb();
    TestTrue(TEXT("Explosion cancels transit at surface"),!C->IsTeleporting()&&C->bBombShattered&&C->GetActorLocation().Equals(Surface,1));
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif

void CRShieldHorizonVisualQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRShieldHorizonVisualQA")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    static int Stage=0,Kind=0;static float At=0;static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACameraActor> Camera;static TWeakObjectPtr<ACRRoadTrap> Trap;static FVector Ground;
    const float Now=W->GetTimeSeconds();auto Fail=[](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_SHIELD_HORIZON_VISUAL_FAILED %s"),Why);FPlatformMisc::RequestExitWithStatus(false,1);};
    auto Focus=[&](FVector Target,FVector Offset){if(!Camera.IsValid())Camera=W->SpawnActor<ACameraActor>();Camera->GetCameraComponent()->SetFieldOfView(48);Camera->SetActorLocationAndRotation(Target+Offset,(-Offset).Rotation());PC->SetViewTarget(Camera.Get());};
    auto Shot=[&](const FString& Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/ShieldHorizon-2026-10-13"),Name),false,false);};
    auto Floor=[&](FVector P){FHitResult H;W->LineTraceSingleByObjectType(H,P+FVector(0,0,1000),P-FVector(0,0,1000),FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams());return H.bBlockingHit?H.ImpactPoint:P;};
    if(Stage==0&&Now>7)
    {
        FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./60);GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=60;
        for(TActorIterator<ACRDriver> It(W);It;++It)if(It->bBot)It->SetActorTickEnabled(false);
        auto* S=W->GetGameState<ACRGameState>();S->EndTime=Now+500;S->StartTime=Now;
        if(D->Vehicle)D->ExitVehicle(false);D->SetActorLocation(FVector(-4500,2800,200));Stage=FParse::Param(FCommandLine::Get(),TEXT("CRPortalOnly"))?10:1;
    }
    if(Stage==1)
    {
        Ground=Floor(FVector(-2500,1000,0));Car=W->SpawnActor<ACRVehicle>(Ground+FVector(0,0,130),FRotator(0,165,0));Car->Configure(ECRVehicleKind(Kind));Car->ParkOnGround();Car->ShieldUntil=Now+100;
        const FVector Target=Car->GetActorTransform().TransformPosition(Car->VisibleVehicleBounds().GetCenter());Focus(Target,Car->GetActorQuat().RotateVector(FVector(720,900,480)));Stage=2;At=Now;
    }
    if(Stage==2&&Now-At>.65f){Car->ShieldImpact(Car->GetActorLocation()+Car->GetActorForwardVector()*290+Car->GetActorRightVector()*95+FVector(0,0,60));Stage=3;At=Now;}
    if(Stage==3&&Now-At>.1f)
    {
        Shot(FString::Printf(TEXT("shield-%02d.png"),Kind));UE_LOG(LogTemp,Display,TEXT("CR_SHIELD_CAPTURE kind=%d tint=%s scale=%s"),Kind,*Car->ShieldTint().ToString(),*Car->ShieldBubble->GetRelativeScale3D().ToString());Stage=4;At=Now;
    }
    if(Stage==4&&Now-At>.25f){Car->Destroy();++Kind;Stage=Kind<14?1:10;At=Now;}
    if(Stage==10)
    {
        Ground=Floor(FVector(-3800,1800,0));for(TActorIterator<ACRPowerup> It(W);It;++It)if(FVector::Dist2D(It->GetActorLocation(),Ground)<1400)It->SetActorHiddenInGame(true);
        Trap=W->SpawnActor<ACRRoadTrap>(Ground+FVector(0,0,3),FRotator::ZeroRotator);Trap->BornAt=Now;
        Car=W->SpawnActor<ACRVehicle>(Ground+FVector(-620,0,130),FRotator::ZeroRotator);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();
        Focus(Ground+FVector(-170,0,20),FVector(-950,-1050,700));Stage=11;At=Now;
    }
    if(Stage==11&&Now-At>.6f){float Opacity=0;if(auto* M=Cast<UMaterialInstanceDynamic>(Trap->Surface->GetMaterial(0)))M->GetScalarParameterValue(FMaterialParameterInfo(TEXT("Opacity")),Opacity);UE_LOG(LogTemp,Display,TEXT("CR_PORTAL_WAIT opacity=%.3f born=%.3f world=%.3f server=%.3f pos=%s"),Opacity,Trap->BornAt,Now,W->GetGameState<ACRGameState>()->GetServerWorldTimeSeconds(),*Trap->GetActorLocation().ToString());Shot(TEXT("portal-01-waiting.png"));Stage=12;At=Now;}
    if(Stage==12&&Now-At>.3f)
    {
        Car->bCoasting=true;Car->Collision->SetPhysicsLinearVelocity(FVector(1050,0,0));Car->Collision->WakeAllRigidBodies();Stage=18;At=Now;
    }
    if(Stage==18&&Car->IsTeleporting()){Stage=13;At=Car->PortalState.Started;}
    if(Stage==18&&Now-At>3){Fail(TEXT("driving across actual portal"));Stage=99;}
    if(Stage==13&&Now-At>.23f){Shot(TEXT("portal-02-entry.png"));Stage=14;}
    if(Stage==14&&Now-At>.64f){Shot(TEXT("portal-03-sinking.png"));Stage=15;}
    if(Stage==15&&Now-At>1.07f){Shot(TEXT("portal-04-submerged.png"));Stage=16;}
    if(Stage==16&&Now-At>1.5f)
    {
        if(Car->IsTeleporting()||!Car->Collision->IsSimulatingPhysics()){Fail(TEXT("release physics"));return;}
        Focus(Car->GetActorLocation(),FVector(700,-800,400));Shot(TEXT("portal-05-arrival.png"));Stage=17;
    }
    if(Stage==17&&Now-At>4.5f){if(Car->GroundedWheels==0){Fail(TEXT("landing"));return;}UE_LOG(LogTemp,Display,TEXT("CR_SHIELD_HORIZON_VISUAL_OK fleet=14 staged_capture=1 landing=1"));FPlatformMisc::RequestExitWithStatus(false,0);Stage=99;}
    if(Stage!=99&&Now>80){Fail(TEXT("timeout"));Stage=99;}
    if(FParse::Param(FCommandLine::Get(),TEXT("CRPortalVideo"))&&((Stage>=11&&Stage<=16)||Stage==18))
    {
        static int Frame=0,Skip=0;if(++Skip%3==0)Shot(FString::Printf(TEXT("portal-video/frame-%04d.png"),Frame++));
    }
#endif
}

void CRShieldHorizonNetQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRShieldHorizonNetQA")))return;
    auto* W=PC->GetWorld();if(!PC->GetPawn())return;const float Now=W->GetTimeSeconds();
    static int Stage=0;static float At=0;static TWeakObjectPtr<ACRVehicle> Car;static uint16 Colors=0;static bool SeenSink=false,SeenReleased=false;static float FirstZ=0,LowestZ=0;
    auto Fail=[](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_SHIELD_HORIZON_NET_FAILED %s"),Why);FPlatformMisc::RequestExitWithStatus(false,1);};
    if(PC->HasAuthority())
    {
        if(Stage==0&&Now>8)
        {
            auto* S=W->GetGameState<ACRGameState>();S->StartTime=Now;S->EndTime=Now+200;
            for(int K=0;K<14;++K)
            {
                auto* C=W->SpawnActor<ACRVehicle>(FVector(-3200+(K%7)*820,-1600+(K/7)*900,160),FRotator::ZeroRotator);C->Configure(ECRVehicleKind(K));C->ParkOnGround();C->ShieldUntil=Now+100;C->bAlwaysRelevant=true;C->ForceNetUpdate();if(K==2)Car=C;
            }
            Stage=1;At=Now;
        }
        if(Stage==1&&Now-At>4)
        {
            Car->ShieldUntil=0;const FVector P=Car->GetActorLocation()-FVector(0,0,Car->WheelBottom());
            if(!Car->StartPortalTransit(P,FVector::UpVector,FVector(4500,2000,2500))){Fail(TEXT("server capture"));return;}Stage=2;At=Now;
        }
        if(Stage==2&&Now-At>5){if(Car->IsTeleporting()||!Car->Collision->IsSimulatingPhysics()){Fail(TEXT("server release"));return;}UE_LOG(LogTemp,Display,TEXT("CR_SHIELD_HORIZON_NET_SERVER_OK"));Stage=3;At=Now;}
        if(Stage==3&&Now-At>3){FPlatformMisc::RequestExitWithStatus(false,0);Stage=99;}
    }
    else
    {
        static float NextLog=0;if(Now>NextLog){NextLog=Now+2;UE_LOG(LogTemp,Display,TEXT("CR_SHIELD_HORIZON_NET_PROGRESS colors=%u sink=%d release=%d drop=%.1f sim=%d complete=%d distance=%.1f"),Colors,SeenSink,SeenReleased,FirstZ-LowestZ,Car.IsValid()?Car->Collision->IsSimulatingPhysics():0,Car.IsValid()?Car->PortalState.Completed:0,Car.IsValid()?FVector::Dist2D(Car->GetActorLocation(),Car->PortalState.Destination):-1);}
        for(TActorIterator<ACRVehicle> It(W);It;++It)
        {
            if(It->ShieldUntil>Now+20)
            {
                auto* M=Cast<UMaterialInstanceDynamic>(It->ShieldBubble->GetMaterial(0));FLinearColor Color;
                if(M&&M->GetVectorParameterValue(FMaterialParameterInfo(TEXT("Color")),Color)&&Color.Equals(It->ShieldTint(),.001))Colors|=1<<uint8(It->Kind);
            }
            if(It->PortalState.Active)
            {
                if(!SeenSink){Car=*It;FirstZ=It->PortalState.Start.GetLocation().Z;LowestZ=FirstZ;At=Now;}
                SeenSink=true;LowestZ=FMath::Min(LowestZ,float(It->GetActorLocation().Z));
                if(It->Collision->GetCollisionEnabled()!=ECollisionEnabled::NoCollision){Fail(TEXT("observer collision during descent"));return;}
            }
        }
        if(SeenSink&&Car.IsValid()&&!Car->IsTeleporting()&&Car->PortalState.Completed)SeenReleased=Car->Collision->IsSimulatingPhysics()&&FVector::Dist2D(Car->GetActorLocation(),Car->PortalState.Destination)<700;
        if(SeenReleased&&LowestZ<FirstZ-100&&Colors==16383)
        {if(Stage!=99)UE_LOG(LogTemp,Display,TEXT("CR_SHIELD_HORIZON_NET_CLIENT_OK colors=14 descent=%.1f release=1"),FirstZ-LowestZ);Stage=99;}
    }
    if(Stage!=99&&Now>65){Fail(TEXT("timeout or missing replicated colors/descent"));Stage=99;}
#endif
}
