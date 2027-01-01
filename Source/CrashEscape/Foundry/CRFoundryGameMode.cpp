#include "CRFoundryGameMode.h"
#include "CRFoundryRoad.h"
#include "CRRiverCourse.h"
#include "CRPolarPort.h"
#include "CRFoundryRace.h"
#include "CRFoundryScenery.h"
#include "CRCourseWeather.h"
#include "CRFoundryProgress.h"
#include "CRFoundryBalance.h"
#include "../CRMenuPreferences.h"
#include "../CRPhysicsAudio.h"
#include "../CRPolishFX.h"
#include "../CRCharacters.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/RendererSettings.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

ACRFoundryCourse::ACRFoundryCourse()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Foundry")));
    GetRootComponent()->SetMobility(EComponentMobility::Static);
}
void ACRFoundryCourse::BeginPlay(){Super::BeginPlay();Generate();}
void ACRFoundryCourse::Generate()
{
    if(bGenerated)return;
    bGenerated=true;
    const FCRTrack Track(GetWorld());
    Track.Build(this);
    if(GetNetMode()==NM_DedicatedServer)return;
    if(Track.Polar)CRPolarPort::Build(this);else if(Track.River)CRRiverCourse::Build(this);else CRFoundryScenery::Build(this);
    CRCourseWeather::Install(this,Track.Polar,Track.River);
    // Capture the course's own sky once. No per-frame recapture and no
    // dependency on distance fields for the procedural circuit meshes.
    if(FApp::CanEverRender())
    {
        auto* Sky=NewObject<USkyLightComponent>(this,TEXT("CourseSky"));
        Sky->SetMobility(EComponentMobility::Movable);
        Sky->SetupAttachment(GetRootComponent());
        Sky->SetRelativeLocation(FVector(0,0,Track.Polar?2200.:4200.));
        Sky->SkyDistanceThreshold=Track.Polar?34500.f:74000.f;
        Sky->bCaptureEmissiveOnly=true;
        Sky->bRealTimeCapture=false;
        Sky->SetCastShadows(true);
        // Approximate diffuse ground bounce with the captured sky's lower
        // hemisphere. Snow returns more light than wet rock or red earth.
        Sky->bLowerHemisphereIsBlack=true;
        Sky->SetLowerHemisphereColor(Track.Polar?FLinearColor(.139f,.182f,.236f):
            Track.River?FLinearColor(.084f,.108f,.136f):FLinearColor(.164f,.114f,.085f));
        Sky->SetIntensity(Track.Polar?1.98f:Track.River?1.68f:.94f);
        Sky->RegisterComponent();
    }
    auto Light=[this,&Track](FRotator Angle,float Strength,FLinearColor Color,bool Shadow)
    {
        auto* A=GetWorld()->SpawnActor<ADirectionalLight>();
        UDirectionalLightComponent* Sun=CastChecked<UDirectionalLightComponent>(A->GetLightComponent());
        Sun->SetMobility(EComponentMobility::Movable);A->SetActorRotation(Angle);
        Sun->SetIntensity(Strength);Sun->SetLightColor(Color);
        // Only the sun should produce a directional reflection or fog halo.
        Sun->SetAtmosphereSunLight(Shadow);
        Sun->SetSpecularScale(Shadow?(Track.River?.26f:Track.Polar?.46f:.54f):0.f);
        Sun->SetCastShadows(Shadow);Sun->SetForwardShadingPriority(Shadow?2:0);
        if(Shadow)
        {
            Sun->SetLightSourceAngle(Track.River?2.45f:Track.Polar?1.35f:.86f);
            // Keep shadow resolution concentrated at the car, tapering out on the far bank.
            Sun->SetDynamicShadowDistanceMovableLight(15700.f);
            Sun->SetDynamicShadowCascades(3);
            Sun->SetCascadeDistributionExponent(2.87f);
            Sun->SetCascadeTransitionFraction(.14f);
            Sun->SetShadowDistanceFadeoutFraction(.22f);
            Sun->SetShadowBias(.39f);
            // A fixed centimetre trace keeps bolts, tyres and foliage grounded
            // without projecting metre-long dark streaks on distant cliffs.
            Sun->ContactShadowLengthInWS=true;
            Sun->ContactShadowLength=14.f;
            Sun->ContactShadowCastingIntensity=.80f;
            Sun->MarkRenderStateDirty();
        }
    };
    // Match the warm horizon painted into Night, M_RiftSky and M_Sky.
    // The light travels away from the bright patch (azimuth + 180 degrees).
    // A diffuse-only, high-angle fill keeps the shaded road legible.
    if(Track.Polar)
    {
        Light(FRotator(-19,-157.65,0),4.90f,{1.f,.814f,.642f},true);
        Light(FRotator(-56,22.35,0),.78f,{.59f,.773f,1.f},false);
    }
    else if(Track.River)
    {
        Light(FRotator(-19,135.84,0),5.35f,{1.f,.81f,.603f},true);
        Light(FRotator(-57,-44.16,0),.96f,{.63f,.782f,1.f},false);
    }
    else
    {
        Light(FRotator(-12.95,94.58,0),4.80f,{1.f,.742f,.486f},true);
        Light(FRotator(-65,-85.42,0),.97f,{.635f,.782f,1.f},false);
    }
    auto* Haze=GetWorld()->SpawnActor<AExponentialHeightFog>();
    auto* Fog=Haze->GetComponent();
    Fog->SetMobility(EComponentMobility::Movable);
    Fog->SetFogDensity(Track.Polar?.019f:Track.River?.014f:.015f);
    Fog->SetFogHeightFalloff(.155f);Fog->SetStartDistance(Track.Polar?2150.f:2900.f);
    Fog->SetFogInscatteringColor(Track.Polar?FLinearColor(.178f,.312f,.456f):Track.River?FLinearColor(.211f,.281f,.374f):FLinearColor(.361f,.315f,.352f));Fog->SetFogMaxOpacity(.65f);
    Fog->SetDirectionalInscatteringColor(Track.Polar?FLinearColor(.258f,.145f,.078f):
        Track.River?FLinearColor(.302f,.153f,.081f):FLinearColor(.52f,.217f,.083f));
    Fog->SetDirectionalInscatteringExponent(Track.River?5.f:8.f);
    Fog->SetDirectionalInscatteringStartDistance(4500.f);
    auto* Volume=GetWorld()->SpawnActor<APostProcessVolume>();
    Volume->bUnbound=true;Volume->Priority=65;
    auto& S=Volume->Settings;
    S.bOverride_AutoExposureMethod=true;S.AutoExposureMethod=EAutoExposureMethod::AEM_Manual;
    S.bOverride_AutoExposureApplyPhysicalCameraExposure=true;S.AutoExposureApplyPhysicalCameraExposure=false;
    S.bOverride_AutoExposureBias=true;S.AutoExposureBias=Track.Polar?.75f:Track.River?.72f:.68f;
    S.bOverride_MotionBlurAmount=true;S.MotionBlurAmount=.045f;
    S.bOverride_VignetteIntensity=true;S.VignetteIntensity=.115f;
    S.bOverride_BloomIntensity=true;S.BloomIntensity=Track.River?.215f:.183f;
    S.bOverride_BloomThreshold=true;S.BloomThreshold=1.05f;
    S.bOverride_ColorSaturation=true;S.ColorSaturation=FVector4(1.,1.,1.,.945);
    S.bOverride_ColorContrast=true;S.ColorContrast=FVector4(1.,1.,1.,1.035);
    S.bOverride_ColorGammaShadows=true;S.ColorGammaShadows=FVector4(1.,1.,1.,1.087);
    S.bOverride_AmbientOcclusionIntensity=true;S.AmbientOcclusionIntensity=1.03f;
    S.bOverride_AmbientOcclusionQuality=true;S.AmbientOcclusionQuality=90.f;
    S.bOverride_AmbientOcclusionRadiusInWS=true;S.AmbientOcclusionRadiusInWS=true;
    S.bOverride_AmbientOcclusionRadius=true;S.AmbientOcclusionRadius=119.f;
    S.bOverride_AmbientOcclusionPower=true;S.AmbientOcclusionPower=1.19f;
    // The scalability presets still cap SSR quality or turn the pass off.
    S.bOverride_ReflectionMethod=true;S.ReflectionMethod=EReflectionMethod::ScreenSpace;
    S.bOverride_ScreenSpaceReflectionIntensity=true;S.ScreenSpaceReflectionIntensity=Track.Polar?66.f:Track.River?46.f:38.f;
    S.bOverride_ScreenSpaceReflectionQuality=true;S.ScreenSpaceReflectionQuality=82.f;
    S.bOverride_ScreenSpaceReflectionMaxRoughness=true;S.ScreenSpaceReflectionMaxRoughness=.67f;
}
ACRFoundryGameMode::ACRFoundryGameMode()
{
    PrimaryActorTick.bCanEverTick=true;
    DefaultPawnClass=ACRDriver::StaticClass();PlayerControllerClass=ACRFoundryController::StaticClass();
    GameStateClass=ACRGameState::StaticClass();HUDClass=ACRFoundryHUD::StaticClass();
    bPauseable=true;
}
void ACRFoundryGameMode::BeginPlay()
{
    Super::BeginPlay();
    if(auto* S=GetGameState<ACRGameState>()){
        S->EndTime=GetWorld()->GetTimeSeconds()+7200;S->StartTime=GetWorld()->GetTimeSeconds()+4.f;S->bLobby=false;
    }
    TActorIterator<ACRFoundryCourse> Existing(GetWorld());
    if(Existing)Existing->Generate();
    else GetWorld()->SpawnActor<ACRFoundryCourse>();
    Model=UGameplayStatics::GetIntOption(OptionsString,TEXT("Vehicle"),CRFoundryProgress::Selection());
    bool CanUse=CRFoundryProgress::Unlocked(Model);
#if !UE_BUILD_SHIPPING
    CanUse|=FParse::Param(FCommandLine::Get(),TEXT("CRFoundryQA"));
#endif
    if(!CanUse)Model=23;
    // Keep on-demand contact effects off the first collision frame.
    // Avoid preloading any unselected vehicle or whole arena library.
    if(GetNetMode()!=NM_DedicatedServer)
    {
        if(auto* Audio=GetWorld()->GetSubsystem<UCRPhysicsAudio>())Audio->Prepare();
        if(FApp::CanEverRender())ACRPolishFX::Get(GetWorld());
    }
    GetWorldTimerManager().SetTimerForNextTick(this,&ACRFoundryGameMode::Launch);
}
void ACRFoundryGameMode::Launch()
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(!PC)return;
    const FCRTrack Track(GetWorld());
    if(!PC->GetPawn())RestartPlayerAtTransform(PC,FTransform(Track.Rotation(-2000),Track.Point(-2000,0,250)));
    Race=GetWorld()->SpawnActor<ACRFoundryRace>();
    if(Race)Race->StartRace(Model);
}
void ACRFoundryGameMode::UpdateDraft(float DeltaSeconds)
{
    // Only aligned, moving opponents immediately ahead cast a slipstream.
    // Strength does not depend on position, leader, model, or player status.
    TArray<ACRVehicle*,TInlineAllocator<16>> Cars;
    for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)
    {
        if(It->bOnFoundryGrid&&!It->IsHidden()&&It->Driver&&It->Health>0)Cars.Add(*It);
    }
    for(ACRVehicle* Car:Cars){
        float Goal=0;
        const FVector Axis=Car->GetActorForwardVector().GetSafeNormal2D();
        if(Car->GetVelocity().Dot(Axis)>1450 && Car->GroundedWheels>=2 && Car->ThrottleInput>0.f && !Car->bHandbrake){
            for(const auto* Leader:Cars){
                if(Leader==Car || Leader->GetVelocity().Dot(Axis)<1450 || Leader->GetActorForwardVector().Dot(Axis)<.966)continue;
                const FVector Gap=Leader->GetActorLocation()-Car->GetActorLocation();
                const double Long=Axis.Dot(Gap);
                if(Long<510||Long>3300||FMath::Abs(Gap.Z)>540.)continue;
                const float Side=FMath::Abs(float(Gap.X*Axis.Y-Gap.Y*Axis.X));
                const float Blend=(1.f-FMath::SmoothStep(118.f,262.f,Side))*(1.f-FMath::SmoothStep(1750.f,3300.f,float(Long)));
                Goal=FMath::Max(Goal,Blend);
            }
        }
        Car->DraftStrength=FMath::FInterpTo(Car->DraftStrength,Goal,DeltaSeconds,Goal>0?2.45f:1.55f);
    }
}
void ACRFoundryGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if(!Race||!Race->bReady)return;
    if(!Race->bFinished && Race->RemainingCountdown<=0)UpdateDraft(DeltaSeconds);
    if(Race->bFinished&&!bPaid)
    {
        bPaid=true;
        bool bTest=false;
#if !UE_BUILD_SHIPPING
        bTest=FParse::Param(FCommandLine::Get(),TEXT("CRFoundryPilot"))||FParse::Param(FCommandLine::Get(),TEXT("CRFoundryQA"));
#endif
        if(!bTest)CRFoundryProgress::Award(Race->Reward);
        if(auto* PC=Cast<ACRFoundryController>(GetWorld()->GetFirstPlayerController()))PC->Finish();
    }
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("CRFoundryQA"))){
        if(Race->RemainingCountdown<1.6f&&Race->Elapsed>=NextLog){
            NextLog=Race->Elapsed+3;
            if(FApp::CanEverRender()&&Race->Elapsed>=3.f&&Race->Elapsed<5.f)
            {
                for(const TCHAR* Name:{TEXT("T_Road"),TEXT("T_Plate_9"),TEXT("T_Plate_16"),TEXT("T_Plate_17")})
                {
                    const FString Path=FString::Printf(TEXT("/Game/Foundry/Scenery/%s.%s"),Name,Name);
                    if(auto* T=FindObject<UTexture2D>(nullptr,*Path))
                        UE_LOG(LogTemp,Display,TEXT("CR_TRACK_MIPS %s size=%dx%d count=%d"),Name,T->GetSizeX(),T->GetSizeY(),T->GetNumMips());
                }
            }
            if(FParse::Param(FCommandLine::Get(),TEXT("CRFoundryShots"))&&!FParse::Param(FCommandLine::Get(),TEXT("CRCourseViews"))){
                const FString Prefix=FParse::Param(FCommandLine::Get(),TEXT("CRCleanHUD"))?TEXT("Clean-"):FParse::Param(FCommandLine::Get(),TEXT("CRFoundryRoofQA"))?TEXT("Roof-"):TEXT("");
                const FString FileName=Prefix+FString::Printf(TEXT("%s-%02d-%03d.png"),Race->Track.Polar?TEXT("Polar"):Race->Track.River?TEXT("River"):TEXT("Foundry"),Model,FMath::RoundToInt(Race->Elapsed));
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Screenshots")/FileName,true,false);
            }
            auto* V=Race->PlayerCar();
            TArray<FVector> Field;Race->GetRacerLocations(Field);
            UE_LOG(LogTemp,Display,TEXT("FOUNDRY_QA t=%.1f lap=%d gate=%d d=%.1f kmh=%.1f hp=%.0f z=%.1f ground=%d draft=%.2f place=%d active=%d"),Race->Elapsed,Race->Lap,Race->GateCount,Race->PlayerDistance*.01,V?V->GetVelocity().Size2D()*.036:0.,V?V->Health:0.f,V?V->GetActorLocation().Z:0.,V?int(V->GroundedWheels):0,V?V->DraftStrength:0.f,Race->Place,Field.Num());
        }
        float Limit=400.f;FParse::Value(FCommandLine::Get(),TEXT("CRFoundrySeconds="),Limit);
        if(Race->Elapsed>=Limit||Race->bFinished)FPlatformMisc::RequestExit(false);
    }
#endif
}
