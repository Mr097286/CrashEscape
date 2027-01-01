#include "CRFoundryGameMode.h"
#include "CRFoundryRace.h"
#include "CRFoundryRoad.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "CRFoundryProgress.h"
#include "../CRMenuPreferences.h"
#include "../CRRearView.h"
#include "../CRCabin.h"
#include "CRTrackFork.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "InputKeyEventArgs.h"

ACRFoundryController::ACRFoundryController(){bAutoManageActiveCameraTarget=false;bShowMouseCursor=false;}
void ACRFoundryController::BeginPlay()
{
    // Bypass the arena controller's lobby, its HUD and derby-only bindings.
    APlayerController::BeginPlay();
    if(!IsLocalController())return;

    FApp::SetVolumeMultiplier(CRPresentation::Current().MasterVolume);
    FApp::SetUnfocusedVolumeMultiplier(CRPresentation::Current().BackgroundAudio?1.f:0.f);
    Chase=GetWorld()->SpawnActor<ACameraActor>();
    Chase->GetCameraComponent()->bConstrainAspectRatio=false;
    const FCRTrack Track(GetWorld());
    Chase->SetActorLocationAndRotation(Track.Point(-2900,0,410),FRotator(-13,Track.Rotation(0).Yaw,0));
    SetViewTarget(Chase);
    SwitchCursor(false);
}
ACRFoundryRace* ACRFoundryController::GetRace()const
{
    const auto* GM=GetWorld()->GetAuthGameMode<ACRFoundryGameMode>();
    return GM?GM->Race.Get():nullptr;
}
void ACRFoundryController::SwitchCursor(bool Enabled)
{
    bShowMouseCursor=Enabled;
    if(Enabled)SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
    else SetInputMode(FInputModeGameOnly().SetConsumeCaptureMouseDown(false));
}
void ACRFoundryController::Finish(){bResults=true;SwitchCursor(true);}
void ACRFoundryController::SetupInputComponent()
{
    APlayerController::SetupInputComponent();
    auto& Settings=CRPresentation::Current();
    Settings.Read();
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("CRFoundryQA"))&&FParse::Param(FCommandLine::Get(),TEXT("CRArrowQA"))){
        Settings.SetRaceKey(0,EKeys::Q);Settings.SetRaceKey(1,EKeys::W);Settings.SetRaceKey(2,EKeys::E);
    }
#endif
    auto Bind=[this](FKey Key,void (ACRFoundryController::*Handler)()){
        InputComponent->BindKey(Key,IE_Pressed,this,Handler).bExecuteWhenPaused=true;
    };
    Bind(EKeys::Escape,&ACRFoundryController::TogglePause);
    Bind(EKeys::P,&ACRFoundryController::TogglePause);
    Bind(EKeys::Gamepad_Special_Right,&ACRFoundryController::TogglePause);
    Bind(EKeys::Enter,&ACRFoundryController::Again);
    Bind(EKeys::M,&ACRFoundryController::BackToMenu);
    Bind(EKeys::T,&ACRFoundryController::ReturnCar);
    Bind(EKeys::Gamepad_LeftThumbstick,&ACRFoundryController::ReturnCar);
    Bind(EKeys::LeftMouseButton,&ACRFoundryController::Click);
    InputComponent->BindKey(Settings.RaceKeys[0],IE_Pressed,this,&ACRFoundryController::Shield);
    Bind(Settings.RaceKeys[1],&ACRFoundryController::Turbo);
    for(const FKey& Key:{Settings.RaceKeys[2],EKeys::Gamepad_RightShoulder})
    {
        InputComponent->BindKey(Key,IE_Pressed,this,&ACRFoundryController::CableStart);
        InputComponent->BindKey(Key,IE_Released,this,&ACRFoundryController::CableEnd).bExecuteWhenPaused=true;
    }
    Bind(EKeys::RightMouseButton,&ACRFoundryController::Turbo);
    Bind(EKeys::Gamepad_FaceButton_Bottom,&ACRFoundryController::Accept);
    Bind(EKeys::Gamepad_FaceButton_Left,&ACRFoundryController::Turbo);
    Bind(EKeys::Gamepad_Special_Left,&ACRFoundryController::BackToMenu);
}
void ACRFoundryController::TogglePause(){
    if(bResults){BackToMenu();return;}
    if(SetPause(!bRacePaused)){bRacePaused=!bRacePaused;SwitchCursor(bRacePaused);}
}
void ACRFoundryController::Again(){
    if(bRacePaused){TogglePause();return;}
    if(!bResults)return;
    const auto* R=GetRace();const auto* V=R?R->PlayerCar():nullptr;
    const int32 Kind=V?int32(V->Kind):CRFoundryProgress::Selection();
    UGameplayStatics::OpenLevel(this,TEXT("/Game/Maps/FoundryPass"),true,FString::Printf(TEXT("Match=1?Bots=14?Vehicle=%d?River=%d?Polar=%d?game=/Script/CrashEscape.CRFoundryGameMode"),Kind,int32(FCRTrack(GetWorld()).River),int32(FCRTrack(GetWorld()).Polar)));
}
void ACRFoundryController::BackToMenu(){
    if(!bResults&&!bRacePaused)return;
    if(bRacePaused)SetPause(false);
    UGameplayStatics::OpenLevel(this,TEXT("/Game/Maps/MainMenu"),true);
}
void ACRFoundryController::MenuAction(int32 Slot){if(Slot==0)Again();else if(Slot==1)BackToMenu();}
void ACRFoundryController::Click(){
    if(bResults||bRacePaused){
        float X=0,Y=0;if(GetMousePosition(X,Y))if(auto* H=Cast<ACRFoundryHUD>(GetHUD()))MenuAction(H->ActionAt(X,Y));
    }else Shield();
}
void ACRFoundryController::Accept(){if(bRacePaused||bResults)Again();else Shield();}
void ACRFoundryController::Shield(){if(!bRacePaused&&!bResults)if(auto* R=GetRace())R->UseAbility(0);}
void ACRFoundryController::Turbo(){if(!bRacePaused)if(auto* R=GetRace())R->UseAbility(1);}
void ACRFoundryController::CableStart(){if(!bRacePaused&&!bResults)if(auto* R=GetRace())R->Hook(true);}
void ACRFoundryController::CableEnd(){if(auto* R=GetRace())R->Hook(false);}
void ACRFoundryController::ReturnCar(){if(!bRacePaused)if(auto* R=GetRace())R->ResetPlayer();}
void ACRFoundryController::PlayerTick(float DeltaSeconds)
{
    auto* R=GetRace();
#if !UE_BUILD_SHIPPING
    if(R&&R->bReady&&FParse::Param(FCommandLine::Get(),TEXT("CRFoundryPilot"))&&
       FParse::Param(FCommandLine::Get(),TEXT("CRRearQA")))
    {
        // Exercise the real key-state path, including changing devices
        // without dropping the view. No fabricated camera-only override.
        const auto Key=[this](FKey K,bool Down)
        {
            InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));
        };
        if(RearTestStep==0&&R->Elapsed>=2.f){Key(EKeys::V,true);++RearTestStep;}
        if(RearTestStep==1&&R->Elapsed>=3.25f){Key(EKeys::Gamepad_RightThumbstick,true);++RearTestStep;}
        if(RearTestStep==2&&R->Elapsed>=3.45f){Key(EKeys::V,false);++RearTestStep;}
        if(RearTestStep==3&&R->Elapsed>=4.f){Key(EKeys::Gamepad_RightThumbstick,false);++RearTestStep;}
    }
    if(R&&R->bReady&&FParse::Param(FCommandLine::Get(),TEXT("CRFoundryQA"))&&FParse::Param(FCommandLine::Get(),TEXT("CRFoundryInput")))
    {
        static int32 Step=0;
        auto Key=[&](FKey K,bool Down){
            if(FParse::Param(FCommandLine::Get(),TEXT("CRArrowQA"))){
                if(K==EKeys::W)K=EKeys::Up;else if(K==EKeys::A)K=EKeys::Left;else if(K==EKeys::D)K=EKeys::Right;
                else if(K==EKeys::S)K=EKeys::Down;else if(K==EKeys::One)K=EKeys::Q;
            }
            InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));};
        if(auto* Car=R->PlayerCar())
        {
            const float Kmh=Car->GetVelocity().Size2D()*.036;
            auto Check=[&](bool Ok){
                UE_LOG(LogTemp,Display,TEXT("FOUNDRY_INPUT test=%d pass=%d t=%.2f speed=%.1f steer=%.3f shield=%.1f"),Step,int32(Ok),R->Elapsed,Kmh,Car->FrontSteerAngle,R->AbilitySeconds(0));
                if(!Ok){UE_LOG(LogTemp,Error,TEXT("CR_FOUNDRY_FAILED keyboard stage %d"),Step);}
                Step++;
            };
            switch(Step)
            {
            case 0: Key(EKeys::W,true);Step++;break;
            case 1: if(R->RemainingCountdown<.2f)Check(Kmh<1.f);break;
            case 2: if(R->Elapsed>1.8f){Check(Kmh>35.f&&FMath::Abs(Car->FrontSteerAngle)<.03f);Key(EKeys::D,true);Key(EKeys::One,true);}break;
            case 3: if(R->Elapsed>2.05f){Check(Car->FrontSteerAngle>.05f&&R->AbilitySeconds(0)>0);Key(EKeys::D,false);Key(EKeys::One,false);Key(EKeys::A,true);}break;
            case 4: if(R->Elapsed>2.38f){Check(Car->FrontSteerAngle<-.05f);Key(EKeys::A,false);Key(EKeys::W,false);Key(EKeys::S,true);}break;
            case 5: if(R->Elapsed>3.76f){Check(Kmh<42.f);Key(EKeys::S,false);Key(EKeys::T,true);}break;
            case 6: if(R->Elapsed>4.1f&&(Kmh<6.f||R->Elapsed>5.5f)){Check(Kmh<6.f);Key(EKeys::T,false);Key(EKeys::J,true);}break;
            case 7: if(R->Elapsed>5.85f){Check(LookYaw< -55.f);Key(EKeys::J,false);Key(EKeys::L,true);}break;
            case 8: if(R->Elapsed>6.25f){Check(LookYaw>55.f);Key(EKeys::L,false);}break;
            case 9: if(R->Elapsed>6.75f)Check(FMath::Abs(LookYaw)<1.f);break;
            }
        }
    }
#endif
    APlayerController::PlayerTick(DeltaSeconds);
    if(!IsLocalController()||!R||!R->bReady||bRacePaused||bResults)return;
    auto* V=R->PlayerCar();if(!IsValid(V))return;
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("CRFoundryPilot")))return;
#endif
    const auto& Prefs=CRPresentation::Current();
    const auto FreeKey=[&](FKey Key){return !Prefs.RaceUses(Key)&&IsInputKeyDown(Key)?1.f:0.f;};
    float Gas=FreeKey(EKeys::W)-FreeKey(EKeys::S)+(IsInputKeyDown(EKeys::Up)?1:0)-(IsInputKeyDown(EKeys::Down)?1:0)
      +GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis)-GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis);
    const float Keys=FMath::Clamp(FreeKey(EKeys::D)-FreeKey(EKeys::A)+(IsInputKeyDown(EKeys::Right)?1.f:0.f)-(IsInputKeyDown(EKeys::Left)?1.f:0.f),-1.f,1.f);
    const float Stick=GetInputAnalogKeyState(EKeys::Gamepad_LeftX);
    const float Pace=FMath::SmoothStep(450.f,2900.f,float(V->GetVelocity().Size2D()));
    // A tap gives fine control at speed. A reversal crosses the centre
    // immediately. The analogue stick already supplies proportional travel.
    if(Keys*KeyTurn<0.f)KeyTurn=0.f;
    if(Keys==0.f||V->GetActorUpVector().Z<.55)KeyTurn=Keys;
    else KeyTurn=FMath::FInterpConstantTo(KeyTurn,Keys,DeltaSeconds,FMath::Lerp(15.f,7.8f,Pace));
    float Steer=KeyTurn+Stick;
    if(R->RemainingCountdown>0.f){Gas=0;Steer=KeyTurn=0;}
    V->SetDriveInput(FMath::Clamp(Gas,-1.f,1.f),FMath::Clamp(Steer,-1.f,1.f));
    V->bHandbrake=IsInputKeyDown(EKeys::SpaceBar)||IsInputKeyDown(EKeys::Gamepad_FaceButton_Right);
    // Move the eye only after drive input is applied. Suppress right-stick
    // deflection during a click so releasing it restores the prior orbit.
    if(IsInputKeyDown(Prefs.RaceKeys[3])||IsInputKeyDown(EKeys::Gamepad_RightThumbstick)||bRearView)return;
    const int Glance=int(IsInputKeyDown(EKeys::L))-int(IsInputKeyDown(EKeys::J));
    if(Glance){
        LookYaw=FMath::FInterpTo(LookYaw,Glance*77.f,DeltaSeconds,17.f);LookPitch=0.f;LookTime=0.f;return;
    }
    float DX,DY;GetInputMouseDelta(DX,DY);
    DX=DX*.17f*Prefs.MouseSensitivity+GetInputAnalogKeyState(EKeys::Gamepad_RightX)*DeltaSeconds*144;
    DY=DY*.12f*Prefs.MouseSensitivity+GetInputAnalogKeyState(EKeys::Gamepad_RightY)*DeltaSeconds*75;
    if(FMath::Abs(DX)+FMath::Abs(DY)>.02f){
        LookYaw=FRotator::NormalizeAxis(LookYaw+DX);
        LookPitch=FMath::Clamp(LookPitch+DY*(Prefs.InvertY?-1.f:1.f),-9.f,28.f);LookTime=.72f;
    }
    LookTime-=DeltaSeconds;
    if(IsInputKeyDown(EKeys::C))LookTime=0;
    if(LookTime<=0){
        LookYaw=FMath::FInterpTo(LookYaw,0.f,DeltaSeconds,12.f);
        LookPitch=FMath::FInterpTo(LookPitch,0.f,DeltaSeconds,9.f);
    }
}
void ACRFoundryController::UpdateCameraManager(float DeltaSeconds)
{
    auto* R=GetRace();auto* V=R?R->PlayerCar():nullptr;
    if(IsValid(V)&&IsValid(Chase)&&!bRacePaused){
        const float RawSpeed=FMath::Clamp(float(V->GetVelocity().Size2D()/4600.),0.f,1.15f);
        const bool Shifted=R->BlinkAtTime>LastCameraBlink;
        const bool CameraCut=LastTarget.Get()!=V||Shifted;
        // Filter arm length and pitch together so a hit cannot kick the camera forward.
        ChaseSpeed=CameraCut?RawSpeed:FMath::Lerp(ChaseSpeed,RawSpeed,1.f-FMath::Exp(-4.8f*DeltaSeconds));
        const float Speed=ChaseSpeed;
        // Keep the horizon and heading stable while tumbling through vertical.
        const FVector Nose=V->GetActorForwardVector();
        const bool Rolling=V->GetActorUpVector().Z<.48||Nose.SizeSquared2D()<.29;
        float TargetYaw=Rolling&&LastTarget.Get()==V?ChaseYaw:V->GetActorRotation().Yaw;
        if(!Rolling&&Speed>.20f){
            const auto Heading=V->GetVelocity().GetSafeNormal2D();
            const float Forward=FVector::DotProduct(Nose,Heading);
            // Let the road lead the view in a controlled slide. Fade out in a spin.
            const float Slip=FMath::FindDeltaAngleDegrees(TargetYaw,float(Heading.Rotation().Yaw));
            const float Lead=.27f+.18f*FMath::SmoothStep(2.f,12.f,FMath::Abs(Slip));
            TargetYaw+=FMath::Clamp(Slip*Lead,-9.f,9.f)*FMath::SmoothStep(.45f,.86f,Forward)*FMath::SmoothStep(.20f,.56f,Speed);
        }
        if(Shifted)
        {
            LastCameraBlink=R->BlinkAtTime;
            LookYaw=LookPitch=LookTime=0.f;
            if(PlayerCameraManager)PlayerCameraManager->SetGameCameraCutThisFrame();
        }
        if(CameraCut){ChaseYaw=TargetYaw;LastTarget=V;}
        ChaseYaw+=FMath::FindDeltaAngleDegrees(ChaseYaw,TargetYaw)*(1.f-FMath::Exp(-11.f*DeltaSeconds));
#if !UE_BUILD_SHIPPING
        if(FParse::Param(FCommandLine::Get(),TEXT("CRFoundryQA"))&&FParse::Param(FCommandLine::Get(),TEXT("CRCabinQA")))
        {
            CRCabin::Inspect(*V,*Chase);
            if(GetViewTarget()!=Chase)SetViewTarget(Chase);
            APlayerController::UpdateCameraManager(DeltaSeconds);return;
        }
        if(FParse::Param(FCommandLine::Get(),TEXT("CRFoundryQA"))&&FParse::Param(FCommandLine::Get(),TEXT("CRCourseViews")))
        {
            static const double PortViews[]={0.,.042,.118,.145,.164,.183,.192,.204,.221,.236,.251,.269,.288,.35,.407,.467,.478,.484,.49,.59,.65,.745,.84,.959};
            static const double RiverViews[]={0.,.144,.185,.202,.216,.233,.264,.307,.395,.475,.501,.57,.707,.74,.773,.802,.898};
            static const double FoundryViews[]={0.,.08,.245,.274,.35,.404,.421,.437,.455,.472,.489,.512,.54,.551,.648,.75,.812,.874,.94};
            const auto& T=R->Track;
            if(T.River&&FParse::Param(FCommandLine::Get(),TEXT("CRReach")))
            {
                const bool Bench=FParse::Param(FCommandLine::Get(),TEXT("CRReachPerf"));
                const int32 Frame=FMath::FloorToInt((GetWorld()->GetTimeSeconds()-1.6f)*15.f);
                const int32 View=Bench?0:FMath::Clamp(Frame/45,0,2);
                const FVector Lens[]={FVector(-45000,2200,2130),FVector(-45540,1050,380),FVector(-45050,-1850,1480)};
                const FVector Aim[]={FVector(-47800,155,1310),FVector(-49300,-950,125),FVector(-46600,2700,400)};
                if(FParse::Param(FCommandLine::Get(),TEXT("CRReachTravel")))
                {
                    const double U=FMath::Clamp((GetWorld()->GetTimeSeconds()-1.4)/8.,0.,1.);
                    const double T0=.734+.087*U;
                    const FVector Eye=T.Point(T0*T.Length(),-390.,298.);
                    const FVector Target=T.Point(T0*T.Length()+2900.,-6100.,-2100.);
                    Chase->SetActorLocationAndRotation(Eye,(Target-Eye).Rotation());
                }
                else Chase->SetActorLocationAndRotation(Lens[View],(Aim[View]-Lens[View]).Rotation());
                Chase->GetCameraComponent()->SetFieldOfView(View==0?70.f:76.f);
                if(GetViewTarget()!=Chase)SetViewTarget(Chase);
                APlayerController::UpdateCameraManager(DeltaSeconds);
                if(Bench)return;
                static int32 LastFrame=-1;
                if(Frame>=135){FPlatformMisc::RequestExit(false);return;}
                if(Frame>=0&&Frame!=LastFrame&&(View<2||Frame==118)){
                    LastFrame=Frame;
                    FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Screenshots")/FString::Printf(TEXT("Reach-%03d.png"),Frame),true,false);
                }
                return;
            }
            if(FParse::Param(FCommandLine::Get(),TEXT("CRWaterStudy")))
            {
                const FVector Lens=T.Polar?FVector(1700,-14100,1050):T.River?FVector(34400,10300,5470):FVector(14980,-2374,5264);
                const FVector Aim=T.Polar?FVector(8100,-17700,820):T.River?FVector(30100,20100,4230):FVector(12450,1510,2930);
                Chase->SetActorLocationAndRotation(Lens,(Aim-Lens).Rotation());
                Chase->GetCameraComponent()->SetFieldOfView(74.f);
                if(GetViewTarget()!=Chase)SetViewTarget(Chase);
                APlayerController::UpdateCameraManager(DeltaSeconds);
                static int32 LastFrame=-1;
                const int32 Frame=FMath::FloorToInt((GetWorld()->GetTimeSeconds()-1.6f)*15.f);
                if(Frame>=45){FPlatformMisc::RequestExit(false);return;}
                if(Frame>=0&&Frame!=LastFrame)
                {
                    LastFrame=Frame;
                    const FString Filename=FString::Printf(TEXT("Motion-%s-%03d.png"),T.Polar?TEXT("Port"):T.River?TEXT("River"):TEXT("Pass"),Frame);
                    FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Screenshots")/Filename,true,false);
                }
                return;
            }
            const int32 Count=T.Polar?UE_ARRAY_COUNT(PortViews):T.River?UE_ARRAY_COUNT(RiverViews):UE_ARRAY_COUNT(FoundryViews);
            const float Session=GetWorld()->GetTimeSeconds();
            const int32 Index=FMath::FloorToInt(Session/1.26f);
            if(Index>=Count){FPlatformMisc::RequestExit(false);return;}
            const double Progress=(T.Polar?PortViews:T.River?RiverViews:FoundryViews)[Index];
            double Alpha=0;const double Sign=T.Branch(Progress,Alpha);
            const double L=T.Length(),At=Progress*L;
            const bool OnRamp=Sign&&Alpha>.13&&Alpha<.79;
            const auto Spur=CRTrackFork::Path(T.River,Progress>.5?1:0,L);
            const double Gap=T.River&&Sign?CRTrackFork::Separation(Alpha*Spur.Span,Spur.Span):0.;
            const double Side=OnRamp?Sign*((Alpha<.18?1020.:1800.)+Gap):0.;
            const double HeightOffset=T.Polar?(Progress<.19?0.:Progress<.256?-439.:0.):0.;
            const bool ShoreQA=FParse::Param(FCommandLine::Get(),TEXT("CRShoreQA"));
            FVector Lens=T.Point(At,Side,T.Polar?HeightOffset+630.:(OnRamp?FMath::SmoothStep(.14,.46,Alpha)*740.:0.)+519.);
            // The overhead gantry crosses the diagnostic high camera here.
            if(!T.Polar&&!T.River&&Progress>.93&&!ShoreQA)Lens=T.Point(At,Side,300.);
            const double Delta=T.Polar?(Progress<.07?-18.:Progress>.14&&Progress<.18?15.:0.):T.River&&(Index==2||Index==13)?(Index==2?23.:25.):(!T.River&&Index==8?-36.:0.);
            auto Angle=T.Rotation(At);
            Angle.Pitch-=(!T.River&&Index==8)?18.:10.8;Angle.Yaw+=Delta;
            if(!T.Polar&&!T.River&&Progress>.93&&!ShoreQA)Angle.Pitch+=5.;
            if(ShoreQA)
            {
                const double Face=T.Polar?(Progress<.33?1.:-1.):T.River?(Progress<.5?1.:-1.):Progress<.72?-1.:1.;
                Lens=T.Point(At,OnRamp?Side:Face*642.,(T.Polar?HeightOffset:OnRamp?FMath::SmoothStep(.14,.46,Alpha)*740.:0.)+246.);
                Angle.Pitch=-6.;Angle.Yaw=T.Rotation(At).Yaw+Face*55.;
            }
            const bool ShipStudy=T.Polar&&FParse::Param(FCommandLine::Get(),TEXT("CRShipStudy"));
            const bool Showcase=FParse::Param(FCommandLine::Get(),TEXT("CRArtTour"));
            const bool AssetStudy=FParse::Param(FCommandLine::Get(),TEXT("CRAssetStudy"));
            float AssetFov=72.f;
            if(AssetStudy)
            {
                if(Index>=14&&!FParse::Param(FCommandLine::Get(),TEXT("CRWildStudy"))){FPlatformMisc::RequestExit(false);return;}
                auto Frame=[&](FVector Eye,FVector Aim,float Fov){
                    Lens=Eye;Angle=(Aim-Eye).Rotation();AssetFov=Fov;
                };
                auto RoadView=[&](double U,double Range,double EyeSide,double EyeZ,double AimSide,double AimZ,float Fov){
                    Frame(T.Point(U*L-Range,EyeSide,EyeZ),T.Point(U*L,AimSide,AimZ),Fov);
                };
                // Fixed road-space lenses used for version comparisons.
                if(!T.Polar&&!T.River&&FParse::Param(FCommandLine::Get(),TEXT("CROakStudy"))){
                    // Fixed close-ups for checking bark scale, seam and branch orientation.
                    switch(Index){
                    case 0: Frame({-22790.,-16050.,664.},{-23328.,-16665.,665.},55.f);break;
                    case 1: Frame({-23047.,-16360.,599.},{-23368.,-16623.,642.},42.f);break;
                    case 2: Frame({-22810.,-16070.,860.},{-22963.,-16830.,897.},58.f);break;
                    default:FPlatformMisc::RequestExit(false);return;
                    }
                }else if(FParse::Param(FCommandLine::Get(),TEXT("CRWildStudy"))){
                    // Fixed framing and lenses for the six environment studies.
                    if(T.Polar){
                        switch(Index){
                        case 0: Frame({-24981.,-1226.,1232.},{-26680.,-2700.,1800.},70.f);break;
                        case 1: Frame({-24150.,1060.,1190.},{-11900.,-42300.,5990.},74.f);break;
                        case 2: Frame({20910.,-1660.,770.},{14000.,38300.,5650.},75.f);break;
                        case 3: RoadView(.775,2290.,-860.,174.,-2880.,1110.,63.f);break;
                        case 4: RoadView(.218,1830.,2780.,-134.,4920.,-418.,67.f);break;
                        case 5: RoadView(.233,680.,2950.,-160.,4260.,-524.,66.f);break;
                        case 6: RoadView(.72,2040.,-885.,229.,-2950.,932.,70.f);break;
                        case 7: RoadView(.803,2670.,-590.,230.,-2700.,925.,63.f);break;
                        case 8: Frame({-23780.,2000.,1000.},{-27000.,-2600.,1810.},62.f);break;
                        case 9: Frame({-24500.,-875.,1325.},{-26220.,-2950.,1890.},64.f);break;
                        case 10: Frame({-23010.,-2081.,1638.},{-26080.,-3020.,1900.},57.f);break;
                        case 11: Frame({19175.,-2390.,615.},{17246.,-92.,-78.},68.f);break;
                        case 12: Frame({19740.,-1280.,442.},{16769.,-862.,180.},63.f);break;
                        case 13: Frame({1520.,-13200.,1080.},{4169.,-14608.,276.},68.f);break;
                        case 14: Frame({-24981.,-1226.,1232.},{-26680.,-2700.,1820.},76.f);break;
                        case 15: Frame({-24200.,570.,1890.},{-9800.,-46300.,11900.},56.f);break;
                        case 16: Frame({-9260.,-2910.,2680.},{-6950.,-52890.,13200.},44.f);break;
                        case 17: Frame({19230.,4140.,543.},{16620.,1220.,30.},62.f);break;
                        case 18: Frame({-8400.,-9100.,893.},{-290.,-14540.,380.},61.f);break;
                        case 19: RoadView(.137,2180.,185.,314.,540.,252.,63.f);break;
                        case 20: RoadView(.276,2700.,2480.,307.,2210.,184.,70.f);break;
                        default:FPlatformMisc::RequestExit(false);return;
                        }
                    }else if(!T.River){
                        switch(Index){
                        case 0: RoadView(.088,905.,1655.,166.,3830.,348.,68.f);break;
                        case 1: RoadView(.094,1380.,-1680.,239.,-3880.,445.,69.f);break;
                        case 2: RoadView(.114,2400.,-995.,301.,-3210.,506.,74.f);break;
                        case 3: RoadView(.551,1070.,-1070.,258.,-3670.,506.,62.f);break;
                        case 4: RoadView(.086,1930.,-994.,161.,-2870.,135.,62.f);break;
                        case 5: Frame({14128.,-4760.,2190.},{13003.,112.,3250.},60.f);break;
                        case 6: Frame({14290.,-3532.,3254.},{12880.,1610.,2970.},69.f);break;
                        case 7: Frame({10790.,-1460.,7540.},{14500.,2630.,3690.},79.f);break;
                        case 8: Frame({-17984.,-13323.,700.},{-20840.,-17327.,1170.},71.f);break;
                        case 9: Frame({-21180.,-14130.,620.},{-21950.,-16812.,896.},64.f);break;
                        case 10: Frame({13600.,-6540.,2970.},{14450.,1050.,3350.},72.f);break;
                        case 11: Frame({13230.,-4650.,1970.},{13560.,1370.,2920.},65.f);break;
                        case 12: Frame({-21580.,-14730.,473.},{-22120.,-16812.,870.},69.f);break;
                        case 13: Frame({14590.,-9115.,2603.},{14188.,1251.,3533.},78.f);break;
                        case 14: Frame({-21020.,-15010.,480.},{-22540.,-15600.,344.},51.f);break;
                        case 15: Frame({-21180.,-14130.,620.},{-22770.,-16812.,896.},72.f);break;
                        case 16: RoadView(.404,2450.,282.,347.,970.,320.,71.f);break;
                        case 17: RoadView(.511,2700.,1880.,1040.,1140.,310.,67.f);break;
                        default:FPlatformMisc::RequestExit(false);return;
                        }
                    }else{
                        switch(Index){
                        case 0: RoadView(.144,2520.,-832.,367.,-3610.,975.,66.f);break;
                        case 1: RoadView(.775,3370.,-834.,444.,-3320.,-308.,67.f);break;
                        case 2: RoadView(.779,2100.,-2220.,-870.,-3900.,-311.,63.f);break;
                        case 3: RoadView(.767,4200.,-2920.,-874.,-4640.,-160.,62.f);break;
                        case 4: RoadView(.479,2850.,781.,251.,4320.,219.,64.f);break;
                        case 5: RoadView(.893,3170.,729.,256.,4680.,82.,68.f);break;
                        case 6: RoadView(.779,2550.,-3440.,641.,-7240.,-913.,70.f);break;
                        case 7: RoadView(.771,3400.,-752.,300.,-5420.,-452.,72.f);break;
                        case 8: RoadView(.896,2600.,872.,310.,5430.,-720.,66.f);break;
                        case 9: Frame({-29800.,-23300.,644.},{-27600.,-20200.,1390.},68.f);break;
                        case 10: Frame({-28380.,-22875.,949.},{-26700.,-20800.,490.},72.f);break;
                        case 11: Frame({-45000.,2200.,2130.},{-47800.,155.,1310.},70.f);break;
                        case 12: Frame({-43240.,3090.,5550.},{-47350.,630.,2900.},72.f);break;
                        case 13: Frame({-28580.,-23875.,1100.},{-26500.,-20800.,910.},74.f);break;
                        case 14: RoadView(.686,2440.,-430.,276.,-550.,315.,63.f);break;
                        case 15: RoadView(.791,2400.,-2910.,1020.,-1440.,384.,68.f);break;
                        default:FPlatformMisc::RequestExit(false);return;
                        }
                    }
                }else if(FParse::Param(FCommandLine::Get(),TEXT("CRGroveStudy"))){
                    // Fixed cameras for tyre shoulder, retroreflectors and the treeline.
                    const double Rim=T.River?1094.:1119.;
                    const double Bend=T.Polar?.382:T.River?.119:.182;
                    switch(Index){
                    case 0: RoadView(.045,372.,Rim-320.,173.,Rim,57.,66.f);break;
                    case 1: RoadView(Bend,408.,-Rim+417.,218.,-Rim,67.,67.f);break;
                    case 2: RoadView(.045,95.,Rim-569.,324.,Rim,66.,72.f);break;
                    case 3: RoadView(T.Polar?.425:T.River?.661:.578,642.,-Rim+204.,92.,-Rim,57.,69.f);break;
                    case 4: RoadView(.045,210.,Rim-324.,139.,Rim+65.,73.,57.f);break;
                    case 5: Frame(T.Point(.045*L-557.,826.,105.),T.Point(.045*L-362.,1220.,61.),72.f);break;
                    default:
                        if(T.Polar){
                            switch(Index){
                            case 6: RoadView(.762,1690.,-695.,315.,-4720.,1250.,74.f);break;
                            case 7: RoadView(.784,2670.,-621.,285.,-4940.,2150.,66.f);break;
                            case 8: RoadView(.414,1430.,-350.,229.,-2950.,1340.,67.f);break;
                            case 9: RoadView(.215,1040.,2340.,-225.,5030.,246.,72.f);break;
                            case 10: RoadView(.237,1580.,2090.,-394.,2540.,-411.,73.f);break;
                            case 11: RoadView(.215,1040.,2240.,-226.,2350.,-470.,69.f);break;
                            case 12: RoadView(.723,2170.,-665.,265.,-5600.,1980.,67.f);break;
                            case 13: RoadView(.6,1190.,-609.,153.,-2550.,1020.,74.f);break;
                            }
                        }else if(T.River&&Index<=7){
                            if(Index==6)Frame({38300.,-19700.,4320.},{42040.,-20910.,5520.},62.f);
                            if(Index==7)Frame({38800.,-20800.,5020.},{42730.,-19890.,5790.},56.f);
                        }else {FPlatformMisc::RequestExit(false);return;}
                    }
                }else if(FParse::Param(FCommandLine::Get(),TEXT("CRSurfaceStudy"))&&!T.River&&!T.Polar){
                    // Fixed viewpoints for inspecting the upper reach and the forest floor.
                    switch(Index){
                    case 0: Frame({8320.,320.,6490.},{14020.,3611.,3490.},71.f);break;
                    case 1: Frame({14128.,-4760.,2190.},{13003.,112.,3250.},60.f);break;
                    case 2: Frame({17260.,-4900.,9910.},{13650.,2630.,3020.},66.f);break;
                    case 3: Frame({-17984.,-13323.,990.},{-25783.,-21131.,2199.},80.f);break;
                    case 4: Frame({15136.,11630.,1100.},{25336.,18822.,2518.},80.f);break;
                    case 5: RoadView(.083,510.,236.,134.,1840.,18.,69.f);break;
                    case 6: RoadView(.55,760.,-482.,166.,-1965.,85.,60.f);break;
                    case 7: RoadView(.078,595.,-315.,144.,-106.,-92.,60.f);break;
                    case 8: Frame({8420.,-3710.,11250.},{13700.,2620.,3180.},79.f);break;
                    default: FPlatformMisc::RequestExit(false);return;
                    }
                }else if(FParse::Param(FCommandLine::Get(),TEXT("CRNearStudy"))){
                    if(Index>=4){FPlatformMisc::RequestExit(false);return;}
                    if(T.Polar){
                        if(Index==0)Frame({-1540.,-10640.,1160.},{680.,-8420.,1490.},64.f);
                        if(Index==1)RoadView(.254,1350.,1540.,15.,2470.,-398.,76.f);
                        if(Index==2)RoadView(.216,1600.,2230.,-276.,4000.,-414.,79.f);
                        if(Index==3)RoadView(.388,1740.,-840.,160.,-1940.,380.,64.f);
                    }else if(T.River){
                        if(Index==0){Lens={38346.,13100.,3910.};Angle=FRotator(10.,139.,0.);AssetFov=67.f;}
                        if(Index==1)Frame({32600.,14400.,3430.},{31000.,18700.,4490.},69.f);
                        if(Index==2)RoadView(.157,844.,-753.,127.,-1220.,104.,61.f);
                        if(Index==3)RoadView(.745,4361.,-3110.,-193.,-689.,121.,72.f);
                    }else{
                        if(Index==0)RoadView(.004,2980.,0.,250.,0.,605.,75.f);
                        if(Index==1)RoadView(.026,2200.,-340.,132.,-1920.,298.,68.f);
                        if(Index==2)RoadView(.416,1600.,-366.,188.,-2308.,998.,76.f);
                        if(Index==3)RoadView(.492,2250.,-116.,85.,1285.,283.,68.f);
                    }
                }else if(!T.Polar&&!T.River&&FParse::Param(FCommandLine::Get(),TEXT("CRMillView"))){
                    switch(Index){
                    case 0: Frame({-12800.,24600.,-700.},{-9600.,24800.,-390.},90.f);break;
                    case 1: Frame({-18200.,3800.,890.},{-19710.,1610.,982.},76.f);break;
                    case 2: Frame({-17600.,-14850.,1070.},{-14100.,-19800.,780.},80.f);break;
                    case 3: Frame({-2290.,-31200.,1400.},{-820.,-28900.,1510.},85.f);break;
                    case 4: RoadView(.76,1440.,135.,215.,-460.,145.,77.f);break;
                    case 5: RoadView(.28,3240.,711.,152.,-60.,492.,63.f);break;
                    case 6: RoadView(.56,746.,-531.,549.,509.,101.,76.f);break;
                    default: FPlatformMisc::RequestExit(false);return;
                    }
                }else switch(Index){
                    case 0: RoadView(T.Polar?.339:T.River?.14:.28,2300.,195.,289.,-158.,479.,74.f);break;
                    case 1: RoadView(T.River?.395:.56,1540.,-610.,357.,882.,224.,69.f);break;
                    case 2: RoadView(T.River?.58:.76,1380.,295.,280.,-799.,160.,64.f);break;
                    case 3: RoadView(T.Polar?.177:T.River?.211:.441,1760.,T.Polar?2090.:1580.,184.,T.Polar?2420.:1866.,218.,77.f);break;
                    case 4: RoadView(T.Polar?.403:T.River?.048:.815,1020.,-778.,145.,-1156.,58.,61.f);break;
                    case 5: RoadView(.0,3070.,178.,259.,-30.,418.,75.f);break;
                    case 6: RoadView(T.Polar?.295:T.River?.513:.223,2750.,735.,338.,1119.,265.,65.f);break;
                    case 7: RoadView(T.Polar?.221:T.River?.131:.81,1186.,T.Polar?1850.:671.,T.Polar?-210.:209.,T.Polar?1252.:1296.,T.Polar?-110.:158.,72.f);break;
                    case 8: RoadView(T.Polar?.180:T.River?.247:.476,2572.,0.,380.,1520.,477.,72.f);break;
                    case 9: RoadView(T.Polar?.087:T.River?.914:.092,2680.,-475.,432.,-1650.,337.,68.f);break;
                    case 10:
                        if(T.Polar)Frame({16000.,1150.,1830.},{8700.,-3810.,1490.},64.f);
                        else if(T.River)Frame({2110.,-35400.,1040.},{-120.,-32840.,1220.},74.f);
                        else Frame(T.Point(.846*L,4330.,-491.),T.Point(.826*L,1140.,-285.),68.f);break;
                    case 11:
                        if(T.Polar)Frame({-2050.,-11040.,1000.},{870.,-7970.,1960.},79.f);
                        else if(T.River)Frame({940.,-34600.,676.},{9.,-32920.,910.},72.f);
                        else Frame(T.Point(.83*L,-3420.,-483.),T.Point(.841*L,-1270.,-244.),67.f);break;
                    case 12:
                        if(T.Polar)Frame({-2150.,-11610.,840.},{0.,-11020.,1080.},76.f);
                        else if(T.River)Frame({4100.,25200.,5180.},{2350.,25620.,5110.},76.f);
                        else RoadView(.006,2420.,397.,355.,-1440.,359.,70.f);break;
                    case 13:
                        if(T.Polar)RoadView(.444,2480.,120.,459.,2777.,762.,71.f);
                        else if(T.River)Frame(T.Point(.246*L,2600.,-155.),T.Point(.25*L,4240.,337.),78.f);
                        else RoadView(.799,2200.,426.,440.,3680.,191.,81.f);break;
                }
            }else if(ShipStudy){
                // Fixed lenses for the complete silhouette, including the bow
                // sheer and the opposite profile from the seaward side.
                const FVector Eye[]={ {-3000.,-12000.,2000.},{18500.,-11500.,1500.},
                    {10000.,-29400.,2120.},{-3600.,-24500.,1900.},{7790.,-5950.,3150.},
                    {-4100.,-11340.,2810.},{-4300.,-22920.,3490.} };
                const FVector Aim[]={ {7000.,-17400.,1800.},{11000.,-17700.,1670.},
                    {8900.,-17700.,1790.},{6350.,-17700.,1760.},{8900.,-17700.,1770.},
                    {5420.,-17420.,1820.},{5150.,-17700.,1490.} };
                if(Index>=UE_ARRAY_COUNT(Eye)){FPlatformMisc::RequestExit(false);return;}
                Lens=Eye[Index];Angle=(Aim[Index]-Lens).Rotation();
            }else if(Showcase){
                if(Index>=3){FPlatformMisc::RequestExit(false);return;}
                if(!T.River&&!T.Polar){
                    const FVector Eye[]={ {14980.,-2374.,5264.},{14262.,-1097.,4594.},T.Point(.428*T.Length(),-740.,344.) };
                    const FVector Aim[]={ {12450.,1510.,3150.},{12400.,2100.,3500.},T.Point(.460*T.Length(),1600.,304.) };
                    Lens=Eye[Index];Angle=(Aim[Index]-Lens).Rotation();
                }else if(T.Polar){
                    const FVector Eye[]={ {1700.,-14100.,1610.},{8020.,-13730.,2070.},{13300.,-13800.,2920.} };
                    const FVector Aim[]={ {8100.,-17700.,1580.},{8550.,-17700.,1770.},{10300.,-17700.,1740.} };
                    Lens=Eye[Index];Angle=(Aim[Index]-Lens).Rotation();
                }else{
                    const FVector Eye[]={ {34400.,10300.,6320.},{33300.,12500.,3950.},{25800.,11600.,5100.} };
                    Lens=Eye[Index];Angle=(FVector(30100.,20100.,5060.)-Lens).Rotation();
                }
            }
            Chase->SetActorLocationAndRotation(Lens,Angle);
            Chase->GetCameraComponent()->SetFieldOfView(AssetStudy?AssetFov:ShipStudy?((Index==2||Index==4)?73.f:Index>=5?55.f:64.f):Showcase?(Index==1?65.f:74.f):84.f);
            if(GetViewTarget()!=Chase)SetViewTarget(Chase);
            APlayerController::UpdateCameraManager(DeltaSeconds);
            static int32 Last=-1;
            if(Last!=Index&&Session-Index*1.26f>.99f)
            {
                Last=Index;
                const FString Filename=FString::Printf(TEXT("%s-%s-%03d.png"),AssetStudy?(FParse::Param(FCommandLine::Get(),TEXT("CROakStudy"))?TEXT("Oak"):FParse::Param(FCommandLine::Get(),TEXT("CRWildStudy"))?TEXT("Wild"):FParse::Param(FCommandLine::Get(),TEXT("CRGroveStudy"))?TEXT("Grove"):FParse::Param(FCommandLine::Get(),TEXT("CRSurfaceStudy"))?TEXT("Surface"):FParse::Param(FCommandLine::Get(),TEXT("CRNearStudy"))?TEXT("Near"):FParse::Param(FCommandLine::Get(),TEXT("CRMillView"))?TEXT("Mill"):TEXT("Asset")):ShipStudy?TEXT("Hull"):Showcase?TEXT("Tour"):ShoreQA?TEXT("Shore"):TEXT("Course"),T.Polar?TEXT("Port"):T.River?TEXT("River"):TEXT("Pass"),AssetStudy?Index:FMath::RoundToInt(1000.*Progress));
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Screenshots")/Filename,true,false);
            }
            return;
        }
        if(FParse::Param(FCommandLine::Get(),TEXT("CRFoundryQA"))&&FParse::Param(FCommandLine::Get(),TEXT("CRFoundryInspect"))){
            const auto World=V->GetActorTransform();
            const auto At=V->GetActorLocation()+FVector(0,0,15);
            const auto Lens=At+World.TransformVectorNoScale(FVector(615.,479.,241.));
            Chase->SetActorLocationAndRotation(Lens,(At-Lens).Rotation());
            Chase->GetCameraComponent()->SetFieldOfView(51.f);
            APlayerController::UpdateCameraManager(DeltaSeconds);
            return;
        }
#endif
        const float Height=V->Kind==ECRVehicleKind::Rocket?155.f:V->Kind==ECRVehicleKind::Armored?58.f:0.f;
        const FVector Origin=V->GetActorLocation();
        const bool Rear=!bResults&&(IsInputKeyDown(CRPresentation::Current().RaceKeys[3])||IsInputKeyDown(EKeys::Gamepad_RightThumbstick));
        CRRearView::Switch(*this,bRearView,Rear);
        // Keep the normal filtered forward heading alive in the background,
        // preventing a 180-degree pan on either the press or the release.
        const float ViewYaw=ChaseYaw+(Rear?180.f:LookYaw);
        const float Elevation=Rear?15.f:19.5f-1.25f*FMath::SmoothStep(.1f,1.f,Speed)+LookPitch;
        const FVector Back=FRotator(-Elevation,ViewYaw,0).Vector();
        const auto* Viewport=GetWorld()->GetGameViewport();
        FVector2D Resolution(16,9);
        if(Viewport)Viewport->GetViewportSize(Resolution);
        const float Aspect=float(Resolution.X/FMath::Max(1.,Resolution.Y));
        const float Fast=FMath::SmoothStep(.18f,1.f,Speed);
        const float GoalFov=CRPresentation::Current().FOV+5.f+Speed*6.5f+2.f*Fast;
        const float CurrentFov=Chase->GetCameraComponent()->FieldOfView;
        const float Fov=CameraCut?GoalFov:FMath::Lerp(CurrentFov,GoalFov,1.f-FMath::Exp(-5.f*DeltaSeconds));
        const double Distance=((Rear?1095.+48.*Speed:1050.+65.*Speed)+Height*.9)*FMath::Clamp(Aspect/(16.f/9.f),1.f,1.42f)*FMath::Max(1.,FMath::Tan(FMath::DegreesToRadians(37.))/FMath::Tan(FMath::DegreesToRadians(.5*Fov)));
        const FVector Eye=Origin+FVector(0,0,98+Height)-Back*Distance;
        const FVector Target=Origin+FVector(0,0,(Rear?19.:45.)+Height*.48)+FRotator(0,ViewYaw,0).Vector()*(Rear?222.:300.+100.*Fast);
        Chase->SetActorLocationAndRotation(Eye,(Target-Eye).Rotation());
        Chase->GetCameraComponent()->SetFieldOfView(Fov);
#if !UE_BUILD_SHIPPING
        if(RearTestStep>0&&RearTestStep!=RearTestLogged)
        {
            RearTestLogged=RearTestStep;
            const double Dot=FVector::DotProduct(Chase->GetActorForwardVector().GetSafeNormal2D(),
                                                 FRotator(0.,ChaseYaw,0.).Vector());
            const bool Expected=RearTestStep<4;
            const bool Pass=Rear==Expected&&(Expected?Dot<-.99:Dot>.99);
            UE_LOG(LogTemp,Display,TEXT("CR_REAR_QA step=%d t=%.2f rear=%d dot=%.3f speed=%.1f pass=%d"),
                   int32(RearTestStep),R->Elapsed,int32(Rear),Dot,V->GetVelocity().Size2D()*.036,int32(Pass));
            if(!Pass)UE_LOG(LogTemp,Error,TEXT("CR_FOUNDRY_FAILED rear view step %d"),int32(RearTestStep));
        }
        if(RearTestStep>0&&R->Elapsed>=3.f&&!bRearTestShot)
        {
            bRearTestShot=true;
            // Keep the existing per-course naming when its capture is active.
            if(!(FParse::Param(FCommandLine::Get(),TEXT("CRFoundryQA"))&&FParse::Param(FCommandLine::Get(),TEXT("CRFoundryShots"))))
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Screenshots/RearView-003.png"),true,false);
        }
#endif
        if(GetViewTarget()!=Chase)SetViewTarget(Chase);
    }
    APlayerController::UpdateCameraManager(DeltaSeconds);
}
