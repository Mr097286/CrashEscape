#include "CRBowl.h"
#include "CRPickups.h"
#include "CRConceptRoute.h"
#include "CRDestructibleProp.h"
#include "Engine/Engine.h"
#include "GameFramework/HUD.h"
#include "Misc/App.h"
#include "ContentStreaming.h"

// Standalone QA only. Drive the real Chaos scene at 60 Hz and save each
// rendered frame, so slow motion needs neither interpolation nor re-simulation.
static void CRDestructionShowcase(ACRController* PC)
{
    auto* W=PC->GetWorld();
    auto* State=W->GetGameState<ACRGameState>();
    auto* D=Cast<ACRDriver>(PC->GetPawn());
    if(W->GetNetMode()!=NM_Standalone||!D||!State||PC->bMenuMap||W->GetTimeSeconds()<5.f)return;
    struct FReview
    {
        int32 Scene=0,Last=5,Frame=-72;
        bool Compare=false,Hornet=false,Fleet=false,Latch=false,LatchMovie=false,Doors=false;
        bool Variants=false,Probe=false,Height=false;
        int32 SceneStep=1;
        float CrossSpeed=1210.f,StartOffset=480.f;
        int32 DoorContact=INDEX_NONE;
        double InitialHP[2]={},PeakPitch[2]={};
        int32 LatchFailures=0;
        FString Output;
        FVector Focus=FVector::ZeroVector;
        TWeakObjectPtr<ACameraActor> Camera;
        TWeakObjectPtr<ACRVehicle> A,B;
        TWeakObjectPtr<ACRDestructibleProp> Target;
        TArray<TWeakObjectPtr<AActor>> Props;
    };
    static FReview R;
    using K=ECRVehicleKind;
    static constexpr float LatchSpeeds[][2]={{800,800},{1000,1000},{1390,1350}};
    // The last run is a perpendicular contact. The same solver and damage
    // path as the match are used; only the initial placement/speed is set.
    static constexpr K Pairs[][2]={
        {K::Armored,K::Rocket},{K::Hornet,K::Ricochet},
        {K::BlackOrangeMuscle,K::BlackOrangeMuscle43},{K::Barracuda,K::Vector},
        {K::Klyk,K::Bizon},{K::Kometa,K::Virazh},{K::Forsazh,K::Tesak},
        {K::Poloz,K::Baklan},{K::Klin,K::MirageCar},{K::MirageCar,K::Hornet}};
    constexpr int32 SideScene=UE_ARRAY_COUNT(Pairs)-1;
    static constexpr K DoorTargets[]={
        K::Hornet,K::Ricochet,K::Muscle,K::Armored,K::Rocket,K::Klin,K::Barracuda,K::Vector,
        K::Klyk,K::Bizon,K::Kometa,K::Virazh,K::Forsazh,K::Tesak,K::Poloz,K::Baklan,
        K::BlackOrangeMuscle,K::BlackOrangeMuscle43,K::MirageCar};
    constexpr int32 LastDoor=UE_ARRAY_COUNT(DoorTargets)-1;
    constexpr int32 DoorCut=31;
    if(!R.Camera.IsValid())
    {
        R.Output=FPaths::ProjectSavedDir()/TEXT("QA/Destruction");
        R.Height=FParse::Param(FCommandLine::Get(),TEXT("CRDoorHeights"));
        FParse::Value(FCommandLine::Get(),TEXT("CRDoorCross="),R.CrossSpeed);
        FParse::Value(FCommandLine::Get(),TEXT("CRDoorOffset="),R.StartOffset);
        R.Variants=R.Height||FParse::Param(FCommandLine::Get(),TEXT("CRDoorVariants"));
        R.Probe=R.Variants&&FParse::Param(FCommandLine::Get(),TEXT("CRDoorProbe"));
        R.Doors=R.Variants||FParse::Param(FCommandLine::Get(),TEXT("CRDoorExamples"));
        R.Fleet=R.Doors||FParse::Param(FCommandLine::Get(),TEXT("CRFleetHeadOn"));
        if(R.Fleet)R.Last=R.Variants?8:R.Doors?LastDoor:SideScene;
        if(R.Variants&&FParse::Param(FCommandLine::Get(),TEXT("CRDoorOneModel")))R.SceneStep=3;
        FParse::Value(FCommandLine::Get(),TEXT("CRPanelOutput="),R.Output);
        FParse::Value(FCommandLine::Get(),TEXT("CRFirstScene="),R.Scene);
        FParse::Value(FCommandLine::Get(),TEXT("CRLastScene="),R.Last);
        R.Compare=FParse::Param(FCommandLine::Get(),TEXT("CRImpactAngles"));
        R.Hornet=FParse::Param(FCommandLine::Get(),TEXT("CRImpactHornet"));
        if(R.Compare&&!R.Fleet){R.Scene=0;R.Last=2;}
        R.Latch=!R.Doors&&FParse::Param(FCommandLine::Get(),TEXT("CRLatchPass"));
        if(R.Latch)
        {
            R.LatchMovie=FParse::Param(FCommandLine::Get(),TEXT("CRLatchMovie"));
            R.Fleet=R.Compare=false;
            R.Scene=0;R.Last=UE_ARRAY_COUNT(LatchSpeeds)-1;
        }
        const int32 LastAllowed=R.Variants?8:R.Doors?LastDoor:R.Fleet?SideScene:5;
        R.Scene=FMath::Clamp(R.Scene,0,LastAllowed);R.Last=FMath::Clamp(R.Last,R.Scene,LastAllowed);
        FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./60);
        GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=60;
        PC->ConsoleCommand(TEXT("DisableAllScreenMessages"));
        PC->ConsoleCommand(TEXT("r.MotionBlurQuality 0"));
        PC->ConsoleCommand(TEXT("r.ScreenPercentage 100"));
        if(PC->GetHUD())PC->GetHUD()->bShowHUD=false;
        State->GameplayFeatures|=CRGameplay::PanelDamage;
        State->StartTime=0;State->EndTime=W->GetTimeSeconds()+600;
        for(TActorIterator<ACRDriver> It(W);It;++It)
        {
            if(It->Vehicle)It->ExitVehicle(false);
            It->SetActorTickEnabled(false);It->SetActorHiddenInGame(true);It->SetActorEnableCollision(false);
        }
        for(TActorIterator<ACRVehicle> It(W);It;++It)It->Destroy();
        for(TActorIterator<ACRPowerup> It(W);It;++It)It->ReadyAt=FLT_MAX;
        R.Camera=W->SpawnActor<ACameraActor>();
        R.Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
        R.Camera->GetCameraComponent()->SetFieldOfView(50);
        PC->SetViewTarget(R.Camera.Get());
    }
    if(FScreenshotRequest::IsScreenshotRequested())return;
    constexpr int32 RepeatFrame=65;
    if(R.Frame>=(R.Variants?108+(R.Scene>=6?RepeatFrame:0):180))
    {
        if(R.Doors&&R.A.IsValid())PC->HiddenActors.Remove(R.A.Get());
        for(const auto& Vehicle:{R.A,R.B})if(Vehicle.IsValid())
            for(const auto& Dent:Vehicle->Dents)
                UE_LOG(LogTemp,Display,TEXT("CR_CRUSH scene=%d kind=%d point=%s push=%s"),R.Scene,int(Vehicle->Kind),*Dent.Point.ToString(),*Dent.Push.ToString());
        UE_LOG(LogTemp,Display,TEXT("CR_SHOWCASE scene=%d hp=%.1f dents=%d other=%.1f stage=%d position=%s"),
            R.Scene,R.A.IsValid()?R.A->Health:0.f,R.A.IsValid()?R.A->Dents.Num():0,R.B.IsValid()?R.B->Health:0.f,
            R.Target.IsValid()?int(R.Target->DamageStage):-1,R.A.IsValid()?*(R.A->GetActorLocation()-R.Focus).ToString():TEXT("gone"));
        if(R.Latch)
        {
            for(int32 I=0;I<2;++I)
            {
                const auto* V=I?R.B.Get():R.A.Get();
                const double Loss=V?R.InitialHP[I]-V->Health:0.;
                const bool ExpectedOpen=R.Scene==2;
                const bool Passed=Loss>0.&&((R.PeakPitch[I]>.1)==ExpectedOpen);
                if(!Passed)++R.LatchFailures;
                UE_LOG(LogTemp,Display,TEXT("CR_LATCH scene=%d kind=%d speed_cm_s=%.0f max_pitch_deg=%.3f hp_loss=%.2f expected_open=%d pass=%d"),
                    R.Scene,V?int(V->Kind):-1,LatchSpeeds[R.Scene][I],R.PeakPitch[I],Loss,int(ExpectedOpen),int(Passed));
            }
        }
        R.Scene+=R.SceneStep;
        if(R.Scene>R.Last)
        {
            if(R.Latch)UE_LOG(LogTemp,Display,TEXT("CR_LATCH_DONE failures=%d"),R.LatchFailures);
            FPlatformMisc::RequestExitWithStatus(false,R.LatchFailures?1:0);return;
        }
        for(auto& Prop:R.Props)if(Prop.IsValid())Prop->Destroy();
        R.Props.Reset();R.Target.Reset();R.B.Reset();R.Frame=-72;
        for(TActorIterator<ACRPanelDebris> It(W);It;++It)It->Destroy();
    }
    const int S=(R.Fleet||R.Latch)?0:R.Compare?6:R.Scene;
    const bool Crossing=R.Doors||(R.Fleet&&R.Scene==SideScene);
    const int32 Variant=R.Variants?R.Scene/3:0;
    const bool Second=Variant==2&&R.Frame>=RepeatFrame;
    const int32 PassFrame=R.Frame-(Second?RepeatFrame:0);
    // Offset the oblique start so the leading corner reaches the door.
    const bool Sweep=!R.Height&&Variant==1;
    const float YawIn=Sweep?26.f:0.f;
    const float Lane=Sweep?-558.f:Variant==2?-27.f:0.f;
    const K Striker=!R.Height?K::MirageCar:Variant==0?K::Vector:Variant==1?K::Rocket:K::MirageCar;
    const int Side=R.Scene==1?-1:R.Scene==2?1:0;
    const FString Folder=R.Output/FString::Printf(TEXT("scene-%d"),R.Scene);
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    if(R.Frame==-72)
    {
        IFileManager::Get().MakeDirectory(*Folder,true);
        R.Focus=FVector(-1750,S==3?-4700:-4070,0);
        R.Focus.Z=ACRBowl::HeightAt(R.Focus);
        auto Car=[&](ECRVehicleKind Kind,float X,float Y,float Yaw)
        {
            auto* V=W->SpawnActor<ACRVehicle>(R.Focus+FVector(X,Y,180),FRotator(0,Yaw,0),P);
            V->Configure(Kind);V->ParkOnGround();R.Props.Add(V);
            for(const auto& Component:V->MechanicalParts)if(Component)Component->SetTextureForceResidentFlag(true);
            return V;
        };
        auto Obstacle=[&](bool Concrete,float Y)
        {
            FVector Base=R.Focus+FVector(Concrete?0.:35.,Y,0);
            Base.Z=ACRBowl::HeightAt(Base);
            const float Slope=(ACRBowl::HeightAt(Base+FVector(0,150,0))-ACRBowl::HeightAt(Base-FVector(0,150,0)))/300.f;
            const FRotator Rotation=FVector(0,1,Slope).Rotation();
            const FTransform T(Rotation,Base+Rotation.RotateVector(FVector(0,0,Concrete?68.:0.)),
                Concrete?FVector(4,.55,1.4):FVector(1.17,1,1));
            auto* V=W->SpawnActorDeferred<ACRDestructibleProp>(ACRDestructibleProp::StaticClass(),T,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            V->Kind=Concrete?ECRPropKind::Concrete:ECRPropKind::Fence;V->IntactMesh=nullptr;
            V->FinishSpawning(T);R.Props.Add(V);return V;
        };
        if(S==6)
        {
            // Same target and camera. Only the initial speed and direction
            // change. No authored damage, no teleports after release.
            R.A=Car(R.Hornet?ECRVehicleKind::Hornet:ECRVehicleKind::Muscle,310,0,180);
            R.B=Car(ECRVehicleKind::MirageCar,Side?-1130:-725,Side*500.,-Side*21.);
        }
        if(S==0)
        {
            R.A=Car(R.Doors?Striker:R.Latch?K::Kometa:R.Fleet?Pairs[R.Scene][0]:K::MirageCar,Crossing?-1310:-945,Crossing?Lane:-41,YawIn);
            R.B=Car(R.Doors?DoorTargets[R.Variants?R.Scene%3:R.Scene]:R.Fleet?Pairs[R.Scene][1]:K::Muscle,Crossing?0:920,Crossing?0:41,Crossing?90:180);
            UE_LOG(LogTemp,Display,TEXT("CR_REAL_PAIR scene=%d first=%d second=%d side=%d"),
                R.Scene,int(R.A->Kind),int(R.B->Kind),int(Crossing));
        }
        if(S==1||S==4)
        {
            R.A=Car(S==1?ECRVehicleKind::BlackOrangeMuscle:ECRVehicleKind::Armored,S==1?-1180:-1610,0,0);
            R.Target=Obstacle(S==4,0);
            for(float Sign:{-1.f,1.f})Obstacle(S==4,Sign*(S==4?398.f:408.f));
        }
        if(S==2)
        {
            R.A=Car(ECRVehicleKind::Muscle,-1190,-60,0);
            // Start the repeat-impact shot with two previous knocks on the
            // latch. The actual approach, fracture and release run in Chaos.
            R.A->RefreshFleetPanels(true);
            const FVector Nose=R.A->GetActorTransform().TransformPosition(R.A->PanelHitPoint(0));
            for(int I=0;I<2;++I)
            {
                R.A->DamagePanels(R.A->MaxHealth()*.236f,Nose);
                R.A->AddDent(Nose,R.A->MaxHealth()*.16f);
            }
            R.Target=Obstacle(true,0);
        }
        if(S==3)R.A=Car(ECRVehicleKind::MirageCar,0,0,0);
        if(S==5)
        {
            R.A=Car(ECRVehicleKind::Muscle,-1120,0,0);
            R.B=Car(ECRVehicleKind::BlackOrangeMuscle,225,0,180);
            R.B->Health=R.B->MaxHealth()*.07f;
            R.Target=Obstacle(false,365);
            FVector Drum=R.Focus+FVector(493,-170,0);Drum.Z=ACRBowl::HeightAt(Drum)+1;
            R.Props.Add(W->SpawnActor<ACRConceptOilBarrel>(Drum,FRotator::ZeroRotator,P));
        }
        FAssetCompilingManager::Get().FinishAllCompilation();
        if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
        if(R.Doors)
        {
            for(const auto& Vehicle:{R.A,R.B})if(Vehicle.IsValid())
            {
                TInlineComponentArray<UStaticMeshComponent*> Meshes(Vehicle.Get());
                for(auto* Mesh:Meshes)if(Mesh&&Mesh->GetStaticMesh())Mesh->SetTextureForceResidentFlag(true);
            }
            IStreamingManager::Get().StreamAllResources(5.f);
        }
    }
    if(!R.A.IsValid()||((R.Latch||R.Doors)&&!R.B.IsValid())){FPlatformMisc::RequestExitWithStatus(false,1);return;}
    if(R.Variants&&PassFrame==0)
    {
        if(Second)
        {
            // Re-stage the two damaged cars between shots. No repair, damage
            // injection, contact bypass or velocity adjustment after release.
            PC->HiddenActors.Remove(R.A.Get());
            auto Reset=[&](ACRVehicle& V,float X,float Y,float Heading)
            {
                V.Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
                V.Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
                V.bCoasting=false;
                V.SetActorLocationAndRotation(R.Focus+FVector(X,Y,180),FRotator(0,Heading,0),
                    false,nullptr,ETeleportType::TeleportPhysics);
                V.ParkOnGround();
            };
            Reset(*R.A.Get(),R.Height?-980:-1310,R.Height?0:Lane,YawIn);
            Reset(*R.B.Get(),0,R.Height?-R.StartOffset:0,90);
        }
        R.InitialHP[1]=R.B->Health;
        R.DoorContact=INDEX_NONE;
    }
    if(PassFrame==6)
    {
        auto Send=[](ACRVehicle* Car,float Speed)
        {
            Car->bCoasting=true;Car->Collision->SetEnableGravity(true);Car->Collision->WakeAllRigidBodies();
            Car->Collision->SetPhysicsLinearVelocity(FVector(Speed,0,0));
        };
        if(R.Latch)
        {
            R.InitialHP[0]=R.A->Health;R.InitialHP[1]=R.B->Health;
            R.PeakPitch[0]=R.PeakPitch[1]=0.;
            Send(R.A.Get(),LatchSpeeds[R.Scene][0]);
            Send(R.B.Get(),-LatchSpeeds[R.Scene][1]);
        }
        else if(R.Variants)
        {
            Send(R.A.Get(),0);
            Send(R.B.Get(),0);
            const float Speed=Second?2580.f:Sweep?2500.f:2260.f;
            // The second pass is a moving cross-traffic contact. The
            // damaged vehicle drives past the other car's leading corner.
            R.A->Collision->SetPhysicsLinearVelocity(R.A->GetActorForwardVector()*((R.Height&&Second)?1550.f:Speed));
            if(R.Height&&Second)R.B->Collision->SetPhysicsLinearVelocity(R.B->GetActorForwardVector()*R.CrossSpeed);
        }
        else if(S==6&&R.B.IsValid())
        {
            Send(R.A.Get(),0);
            Send(R.B.Get(),0);
            R.B->Collision->SetPhysicsLinearVelocity(R.B->GetActorForwardVector()*(Side?2490.f:870.f));
        }
        else if(S==3)
        {
            auto* Asset=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Environment/BridgeFractures/SM_BridgeSlab_0.SM_BridgeSlab_0"));
            if(!Asset){FPlatformMisc::RequestExitWithStatus(false,1);return;}
            const double Scale=330./Asset->GetBoundingBox().GetSize().GetMax();
            const FRotator Rotation(7,28,12);
            const FVector Start=R.Focus+FVector(100,0,940)-Rotation.RotateVector(Asset->GetBoundingBox().GetCenter()*Scale);
            const FTransform T(Rotation,Start,FVector(Scale));
            auto* Slab=W->SpawnActorDeferred<ACRPanelDebris>(ACRPanelDebris::StaticClass(),T,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            Slab->bStructural=true;Slab->PartMass=690;Slab->FinishSpawning(T);
            Slab->LaunchPanel(Asset,FVector(30,-32,-150));Slab->Mesh->SetPhysicsAngularVelocityInDegrees(FVector(8,3,7));
            R.Props.Add(Slab);
        }
        else
        {
            const float Speeds[]={1390,1480,1710,0,2900,1810};
            Send(R.A.Get(),Crossing?2260:Speeds[S]);if(S==0&&R.B.IsValid())Send(R.B.Get(),Crossing?0:-1350);
        }
    }
    // Measure the visible lid about its own hinge on every physics step.
    // Kometa's slot 2 is not a bonnet. The separate lid belongs to Muscle.
    if(R.Latch&&R.Frame>=6)
    {
        for(int32 I=0;I<2;++I)
        {
            auto* V=I?R.B.Get():R.A.Get();
            const auto* Lid=V->Kind==K::Muscle?V->PanelComponent(2):
                V->FindComponentByTag<UStaticMeshComponent>(TEXT("CR_LiftBonnet"));
            if(Lid&&Lid->GetStaticMesh()&&Lid->IsVisible()&&!Lid->bHiddenInGame)
                R.PeakPitch[I]=FMath::Max(R.PeakPitch[I],double(Lid->GetRelativeRotation().Pitch));
        }
    }
    // Keep fast cars framed while retaining the motion of the hit relative to the track.
    const FVector CarPos=R.A->GetActorLocation();
    const float T=FMath::SmoothStep(0.f,1.f,float(R.Frame)/180);
    FVector Aim=R.Focus+FVector(0,0,100),EyeOffset(350-600*T,-2150+820*T,610-260*T);
    if(S==6&&R.B.IsValid())
    {
        const double Detail=FMath::SmoothStep(0.,1.,(R.Frame-58.)/76.);
        const FVector Centre=(CarPos+R.B->GetActorLocation())*.5+FVector(0,0,28);
        const FVector Nose=R.A->GetActorTransform().TransformPosition(FVector(152,0,7));
        Aim=FMath::Lerp(Centre,Nose,Detail);
        const double Width=FVector::Dist2D(CarPos,R.B->GetActorLocation());
        const FVector View(-235,-(900.+Width*.92),790.);
        EyeOffset=FMath::Lerp(View,R.A->GetActorQuat().RotateVector(FVector(470,-Side*200.,302)),Detail);
    }
    if(R.Doors)
    {
        const auto* Target=R.B.Get();
        if(R.Variants&&R.DoorContact==INDEX_NONE&&Target->Health<R.InitialHP[1]-.1)
        {
            R.DoorContact=R.Frame;
            const auto* Dmg=Target->Dents.IsEmpty()?nullptr:&Target->Dents.Last();
            UE_LOG(LogTemp,Display,TEXT("CR_DOOR_HIT scene=%d pass=%d frame=%d hp=%.2f->%.2f point=%s bend=%s depth=%.2f"),
                R.Scene,int(Second),R.Frame,R.InitialHP[1],Target->Health,Dmg?*Dmg->Point.ToString():TEXT("none"),
                Dmg?*Dmg->Push.ToString():TEXT("none"),Dmg?Dmg->Push.Size():0.);
        }
        const int32 Cut=R.Variants?(R.DoorContact==INDEX_NONE?INT_MAX:R.DoorContact+2):DoorCut;
        if(R.Frame<Cut)
        {
            Aim=(CarPos+Target->GetActorLocation())*.5+FVector(0,0,20);
            EyeOffset=FVector(-295.,930.+1.06*FVector::Dist2D(CarPos,Target->GetActorLocation()),740.);
        }
        else
        {
            // Camera-only cutaway. Mirage continues to collide and slide in
            // Chaos while this observer looks along the struck (+Y) door.
            if(R.Frame==Cut)
            {
                PC->HiddenActors.AddUnique(R.A.Get());
                UE_LOG(LogTemp,Display,TEXT("CR_DOOR_CUT scene=%d kind=%d frame=%d dents=%d hp=%.2f"),
                    R.Scene,int(Target->Kind),R.Frame,Target->Dents.Num(),Target->Health);
            }
            const FTransform Pose=Target->GetActorTransform();
            FVector Door(0,90,3);
            if(Target->HasMechanicalModel()&&Target->MechanicalParts[0]&&Target->MechanicalParts[0]->GetStaticMesh())
            {
                const auto* Shell=Target->MechanicalParts[0].Get();
                const FBox Bounds=Shell->GetStaticMesh()->GetBoundingBox().TransformBy(
                    Shell->GetComponentTransform().GetRelativeTransform(Pose));
                Door=Bounds.GetCenter()+Bounds.GetExtent()*FVector(0.,.86,-.11);
            }
            const double Orbit=FMath::SmoothStep(0.,1.,(R.Frame-Cut)/(R.Variants?72.:122.));
            if(R.Variants)
            {
                Door=FVector(-4.,Target->Kind==K::Hornet?94.:Target->Kind==K::Ricochet?108.:116.,10.);
                EyeOffset=Pose.TransformVectorNoScale(FVector(38.+178.*Orbit,264.-115.*Orbit,66.+29.*Orbit));
            }
            else EyeOffset=Pose.TransformVectorNoScale(FVector(140.+150.*Orbit,315.-135.*Orbit,110.-50.*Orbit));
            Aim=Pose.TransformPosition(Door);
        }
    }
    else if(S==0&&R.B.IsValid())
    {
        const double Detail=FMath::SmoothStep(0.,1.,(R.Frame-44.)/52.);
        const FVector Centre=(CarPos+R.B->GetActorLocation())*.5+FVector(0,0,26);
        const auto* CloseCar=R.Frame<131?R.A.Get():R.B.Get();
        const bool Door=Crossing&&R.Frame>=131;
        const FVector Hood=CloseCar->GetActorTransform().TransformPosition(Door?FVector(0,85,8):FVector(144,10,10));
        Aim=FMath::Lerp(Centre,Hood,Detail);
        const FVector Wide(400-740*T,1.06*FVector::Dist2D(CarPos,R.B->GetActorLocation())+666,674-270*T);
        EyeOffset=FMath::Lerp(Wide,CloseCar->GetActorQuat().RotateVector(Door?FVector(202,403,205):FVector(300,342,229)),Detail);
    }
    if(S==1||S==4)
    {
        const float Progress=FMath::SmoothStep(0.f,1.f,(R.Frame-(S==1?26.f:15.f))/55.f);
        const FVector Track=CarPos+FVector(210,0,60);
        const FVector Break=R.Focus+FVector(S==1?410:500,0,S==1?155:130);
        Aim=FMath::Lerp(Track,Break,Progress);
        EyeOffset=S==1?FVector(555-1220*T,1190+155*Progress,465+185*T):FVector(825-1540*T,-1260-110*Progress,585+185*T);
    }
    if(S==2)
    {
        Aim=CarPos+FVector(120,0,15);
        EyeOffset=FVector(220+450*T,900-420*T,500-180*T);
    }
    if(S==3)
    {
        const float Drop=FMath::SmoothStep(0.f,1.f,float(R.Frame-25)/62);
        Aim=CarPos+FVector(50,0,320-295*Drop);
        EyeOffset=FVector(620-225*T,-1450+610*Drop,405-50*T);
    }
    if(S==5)EyeOffset=FVector(-550+950*T,1670-265*T,655-200*T);
    R.Camera->SetActorLocationAndRotation(Aim+EyeOffset,(-EyeOffset).Rotation());
    if(!R.Probe&&R.Frame>=0&&(!R.Latch||R.LatchMovie||R.Frame==31||R.Frame==119||R.Frame==163))
        FScreenshotRequest::RequestScreenshot(Folder/FString::Printf(TEXT("%04d.png"),R.Frame),false,false);
    ++R.Frame;
}
