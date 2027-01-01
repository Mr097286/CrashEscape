#include "CRGame.h"
#include "CRChaosAbilities.h"
#include "CRPickups.h"
#include "CRGroundDamage.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/AudioComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Sound/SoundWave.h"
#include "Engine/StaticMesh.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "UnrealClient.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPortalMomentumTest,"CrashEscape.Gameplay.PortalMomentum",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPortalMomentumTest::RunTest(const FString&)
{
    for(const FVector N:{FVector::UpVector,FVector(-.25f,.2f,1).GetSafeNormal()})for(float Speed:{0.f,350.f,1500.f,3200.f,6000.f})for(float Direction:{-1.f,1.f})
    {
        FCRPortalState S;S.Normal=N;S.Start.SetLocation(FVector(-200,40,80));S.Center=FVector::ZeroVector;
        S.Velocity=FVector::VectorPlaneProject(FVector(Direction*Speed,0,0),N);S.Seconds=FCRPortalState::TimeForSpeed(Speed);
        const FVector A=S.PositionAt(0),B=S.PositionAt(.002f);TestTrue(TEXT("No position jump on capture"),A.Equals(S.Start.GetLocation(),.001));
        if(Speed>0)TestTrue(TEXT("Initial travel retains incoming inertia, forward and reverse"),FVector::DotProduct((B-A)/.002f,S.Velocity.GetSafeNormal())>S.Velocity.Size()*.91f);
        TestTrue(TEXT("Capture lasts 0.42 to 0.68 seconds"),S.Seconds>=.4199f&&S.Seconds<=.6801f);
        float Depth=0;
        for(int I=1;I<=60;++I)
        {
            const auto P=S.PositionAt(S.Seconds*I/60.f);const float Z=FVector::DotProduct(S.Start.GetLocation()-P,N);
            TestTrue(TEXT("Descent remains finite and monotonic"),!P.ContainsNaN()&&Z>=Depth-.001f);Depth=Z;
            TestTrue(TEXT("Capture stays near the aperture"),FVector::VectorPlaneProject(P-S.Center,N).Size()<360);
        }
        TestTrue(TEXT("Fully submerged before relocation"),Depth>=S.Depth-.01f);
    }
    for(const TCHAR* Name:{TEXT("PortalEnter"),TEXT("PortalExit"),TEXT("PortalHum")})
    {
        auto* Wave=LoadObject<USoundWave>(nullptr,*FString::Printf(TEXT("/Game/Audio/FX/SW_%s.SW_%s"),Name,Name));TestNotNull(TEXT("Portal sound imported"),Wave);
        if(Wave)TestTrue(TEXT("Portal sound has real audio data"),Wave->Duration>.4f&&Wave->NumChannels==1);
    }
    for(const TCHAR* Name:{TEXT("SM_ImpulseMineBody"),TEXT("SM_ImpulseMineLens")})TestNotNull(TEXT("Selected mine model imported"),LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/Prototype/Abilities/ImpulseMine/%s.%s"),Name,Name)));
    return true;
}
#endif

void CRPortalMineQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRPortalMineQA")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    static int Stage=0,Case=0,Frame=0,Skip=0;static float At=0,StartZ=0,Peak=0;static FVector Ground;
    static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACRRoadTrap> Portal;static TWeakObjectPtr<ACRMine> Mine;static TWeakObjectPtr<ACameraActor> Camera;
    const float Now=W->GetTimeSeconds();
    auto Check=[&](bool Pass,const TCHAR* Why){if(!Pass){UE_LOG(LogTemp,Error,TEXT("CR_PORTAL_MINE_QA_FAILED stage=%d case=%d %s"),Stage,Case,Why);Stage=99;FPlatformMisc::RequestExitWithStatus(false,1);}return Pass;};
    auto Focus=[&](FVector Target,FVector Offset){if(!Camera.IsValid())Camera=W->SpawnActor<ACameraActor>();Camera->GetCameraComponent()->SetFieldOfView(48);Camera->SetActorLocationAndRotation(Target+Offset,(-Offset).Rotation());PC->SetViewTarget(Camera.Get());};
    auto Shot=[&](const FString& Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/PortalMine-2026-10-13"),Name),false,false);};
    auto SpawnCar=[&](FVector P){Car=W->SpawnActor<ACRVehicle>(P+FVector(0,0,130),FRotator::ZeroRotator);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();Car->bCoasting=true;};
    if(Stage==0&&Now>5)
    {
        FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./60);GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=60;
        for(TActorIterator<ACRDriver> It(W);It;++It)if(It->bBot)It->SetActorTickEnabled(false);
        auto* S=W->GetGameState<ACRGameState>();S->StartTime=Now;S->EndTime=Now+300;
        if(D->Vehicle)D->ExitVehicle(false);D->SetActorLocation(FVector(-4800,2800,140));
        FHitResult H;W->LineTraceSingleByObjectType(H,FVector(-3800,1800,1200),FVector(-3800,1800,-1200),FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams());
        if(!Check(H.bBlockingHit,TEXT("test road not found")))return;Ground=H.ImpactPoint;
        for(TActorIterator<ACRPowerup> It(W);It;++It)if(FVector::Dist2D(It->GetActorLocation(),Ground)<1400)It->SetActorHiddenInGame(true);
        Stage=1;
    }
    if(Stage==1)
    {
        Portal=W->SpawnActor<ACRRoadTrap>(Ground+FVector(0,0,3),FRotator::ZeroRotator);Portal->BornAt=Now;
        SpawnCar(Ground+FVector(-600,0,0));Focus(Ground+FVector(-180,0,0),FVector(-1000,-1100,760));At=Now;Stage=2;
    }
    if(Stage==2&&Now-At>.55f)
    {
        if(!Check(Portal->PortalHum->Sound&&Portal->PortalHum->AttenuationSettings,TEXT("portal hum unconfigured")))return;
        if(!FParse::Param(FCommandLine::Get(),TEXT("nosound"))&&!Check(Portal->PortalHum->IsPlaying(),TEXT("portal hum did not start playback")))return;
        Car->Collision->SetPhysicsLinearVelocity(FVector(Case==0?700:Case==1?1700:3400,0,0));Car->Collision->WakeAllRigidBodies();Stage=3;At=Now;
    }
    if(Stage==3)
    {
        if(Car->IsTeleporting()){UE_LOG(LogTemp,Display,TEXT("CR_PORTAL_MOMENTUM_CAPTURE case=%d speed=%.1f seconds=%.3f"),Case,Car->PortalState.Velocity.Size(),Car->PortalState.Seconds);At=Now;Stage=4;}
        else if(Now-At>3){Check(false,TEXT("moving car not captured"));return;}
    }
    if(Stage==4&&Now-Car->PortalState.Started>Car->PortalState.Seconds*.45f){Shot(FString::Printf(TEXT("portal-speed-%d.png"),Case));Stage=5;}
    if(Stage==5&&!Car->IsTeleporting())
    {
        if(!Check(Car->PortalState.Completed&&Car->Collision->IsSimulatingPhysics(),TEXT("physics not restored after capture")))return;
        UE_LOG(LogTemp,Display,TEXT("CR_PORTAL_MOMENTUM_RELEASE case=%d seconds=%.3f"),Case,Now-Car->PortalState.Started);Stage=6;At=Now;
    }
    if(Stage==6&&Now-At>.5f){Car->Destroy();if(Portal.IsValid())Portal->Destroy();++Case;Stage=Case<3?1:10;At=Now;}
    if(Stage==10)
    {
        Mine=W->SpawnActor<ACRMine>(Ground+FVector(0,0,5),FRotator::ZeroRotator);Mine->SetLifeSpan(40);
        SpawnCar(Ground+FVector(-900,0,0));Focus(Ground+FVector(0,0,12),FVector(160,-230,165));At=Now;Stage=11;
    }
    if(Stage==11&&Now-At>2.5f)
    {
        if(!Check(Mine.IsValid()&&Mine->Visual->GetStaticMesh()->GetName()==TEXT("SM_ImpulseMineBody")&&Mine->Visual->GetNumMaterials()==4,TEXT("wrong mine model/materials")))return;
        Shot(TEXT("mine-01-close.png"));Stage=12;At=Now;
    }
    if(Stage==12&&Now-At>.3f){Focus(Ground+FVector(0,0,12),FVector(0,0,350));Shot(TEXT("mine-02-top.png"));Stage=13;At=Now;}
    if(Stage==13&&Now-At>.3f){Focus(Ground+FVector(-110,0,90),FVector(-950,-1100,680));Shot(TEXT("mine-03-approach.png"));Stage=14;At=Now;}
    if(Stage==14&&Now-At>.3f){Car->Collision->SetPhysicsLinearVelocity(FVector(1200,0,0));Car->Collision->WakeAllRigidBodies();StartZ=Car->GetActorLocation().Z;Peak=StartZ;Stage=15;At=Now;}
    if(Stage==15)
    {
        Peak=FMath::Max(Peak,float(Car->GetActorLocation().Z));
        if(!Mine.IsValid()||Mine->IsActorBeingDestroyed()){Shot(TEXT("mine-04-blast.png"));Stage=16;At=Now;}
        else if(Now-At>3){Check(false,TEXT("drive-over mine did not explode"));return;}
    }
    if(Stage==16)
    {
        Peak=FMath::Max(Peak,float(Car->GetActorLocation().Z));
        if(Now-At>.3f){Shot(TEXT("mine-05-lift.png"));Stage=17;}
    }
    if(Stage==17)
    {
        Peak=FMath::Max(Peak,float(Car->GetActorLocation().Z));
        if(Now-At>2)
        {
            if(!Check(Car->Health<Car->MaxHealth()&&Peak-StartZ>100,TEXT("mine has no physical impulse/damage")))return;
            FHitResult H;W->LineTraceSingleByObjectType(H,Ground+FVector(0,0,60),Ground-FVector(0,0,120),FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams());
            if(!Check(H.bBlockingHit&&H.ImpactPoint.Z<Ground.Z-10,TEXT("mine did not leave a physical crater")))return;
            Focus(Ground,FVector(350,-500,410));Shot(TEXT("mine-06-crater.png"));UE_LOG(LogTemp,Display,TEXT("CR_PORTAL_MINE_QA_OK captures=3 impulse=%.1f crater=%.1f"),Peak-StartZ,Ground.Z-H.ImpactPoint.Z);Stage=18;At=Now;
        }
    }
    if(Stage==18&&Now-At>.4f){Stage=99;FPlatformMisc::RequestExitWithStatus(false,0);}
    if(FParse::Param(FCommandLine::Get(),TEXT("CRPortalMineVideo"))&&Stage>=2&&Stage<=6&&++Skip%3==0)Shot(FString::Printf(TEXT("portal-video/frame-%04d.png"),Frame++));
    if(Stage!=99&&Now>70)Check(false,TEXT("timeout"));
#endif
}
