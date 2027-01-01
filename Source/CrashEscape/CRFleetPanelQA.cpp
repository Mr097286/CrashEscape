#include "CRGame.h"
#include "CRDentZones.h"
#include "CRImpactLoad.h"
#include "CRPhaseEcho.h"
#include "CRMovingFleetData.h"
#include "ShaderCompiler.h"
#include "HAL/FileManager.h"
#include "CRPanelDebris.h"
#include "CRGameplayExperiments.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "HAL/PlatformTime.h"
#include "UnrealClient.h"
#if !UE_BUILD_SHIPPING
#include "CRVehicleUnderbody.h"
#include "ProceduralMeshComponent.h"
#include "AssetCompilingManager.h"
#include "ContentStreaming.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInterface.h"
#include "CRDestructionShowcase.inl"
#endif

namespace
{
#if !UE_BUILD_SHIPPING
// Runtime material instances can submit shader jobs at the first draw,
// after the normal spawn-time flush. Check each body once in the gallery.
static void CRWarmGalleryPaint(ACRVehicle& Car)
{
    TInlineComponentArray<UMeshComponent*> Parts(&Car);
    TSet<UMaterialInterface*> Paint;
    for(auto* Part:Parts)
    {
        if(!Part||!Part->IsVisible())continue;
        TArray<UMaterialInterface*> Used;
        Part->GetUsedMaterials(Used);
        for(auto* Material:Used)if(Material)Paint.Add(Material);
    }
    TSet<UTexture*> Textures;
    for(auto* Material:Paint)
    {
        // Force pending on-demand permutations, including the MID's parent.
        Material->EnsureIsComplete();
        TArray<UTexture*> Used;
        Material->GetUsedTextures(Used);
        for(auto* Texture:Used)if(Texture)Textures.Add(Texture);
    }
#if WITH_EDITOR
    FAssetCompilingManager::Get().FinishAllCompilation();
#endif
    for(auto* Texture:Textures)Texture->SetForceMipLevelsToBeResident(20.f);
    for(auto* Texture:Textures)Texture->WaitForStreaming();
    for(auto* Part:Parts)if(Part&&Part->IsVisible())Part->MarkRenderStateDirty();
    UE_LOG(LogTemp,Display,TEXT("CR_FLEET_PAINT_READY kind=%d materials=%d textures=%d"),int32(Car.Kind),Paint.Num(),Textures.Num());
}

// Every pair uses exactly one parked pose and one camera. Only the local
// impact changes between the two captures, even for asymmetric shells.
struct FCRGalleryView
{
    FVector Hit,Normal,Velocity;
    bool Frame(const ACRVehicle& Car,ACameraActor& Camera,int32 View)
    {
        const auto* Shell=Car.HasMechanicalModel()?Car.MechanicalParts[0].Get():nullptr;
        if(!Shell||!Shell->GetStaticMesh())return false;
        const FTransform Pose=Car.GetActorTransform();
        const FBox Body=Shell->GetStaticMesh()->GetBoundingBox().TransformBy(
            Shell->GetComponentTransform().GetRelativeTransform(Pose));
        if(!Body.IsValid)return false;
        const FVector Centre=Body.GetCenter(),Half=Body.GetExtent();
        FVector Local,Inward,Drag,Offset;
        if(View==0||View==2)
        {
            const auto Zones=CRDentZones::ForVehicle(Car,*Shell);
            const double End=View==0?1.:-1.;
            const FBox& Bumper=View==0?Zones.FrontBumper:Zones.RearBumper;
            if(!Bumper.IsValid)return false;
            Local=Bumper.GetCenter()+Bumper.GetExtent()*FVector(End,.72*End,.49);
            Inward=FVector(-End,-.16*End,-.08);
            Drag=FVector(0,420*End,-80);
            Offset=FVector(End,.95*End,.53);
        }
        else if(View==1)
        {
            Local=Centre+Half*FVector(.025,-1,-.08);
            Inward=FVector(0,1,0);
            Drag=FVector(-880,0,65);
            Offset=FVector(.29,-1,.21);
        }
        else
        {
            Local=Centre+Half*FVector(-.08,.17,1);
            Inward=FVector(0,0,-1);
            Drag=FVector(360,-245,0);
            Offset=FVector(.49,.34,1);
        }
        Hit=Pose.TransformPosition(Local);
        Normal=Pose.TransformVectorNoScale(Inward.GetSafeNormal());
        Velocity=Normal*1950.+Pose.TransformVectorNoScale(Drag);
        const FVector Aim=Pose.TransformPosition(FMath::Lerp(Local,Centre,View==3?.08:.18));
        const double Distance=FMath::Clamp(Half.Size()*1.55,330.,500.)*(View==3?1.13:1.);
        const FVector Eye=Aim+Pose.TransformVectorNoScale(Offset.GetSafeNormal())*Distance;
        Camera.SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());
        return true;
    }
};

// Stage 2 is a real missing bonnet only when the model exports one. For a
// welded shell use a temporary inspection cutaway, never a gameplay change.
static bool CRInspectEngineBay(ACRVehicle& Car,bool Separate,const FVector& HoodHit,int32 Stage)
{
    if(Stage==1)
    {
        Car.AddDent(HoodHit,35.f);
        if(Car.Dents.IsEmpty())return false;
    }
    if(Separate)
    {
        if(!Car.PanelWear.IsValidIndex(2))return false;
        Car.PanelWear[2]=Stage==1?65:100;
        Car.RefreshFleetPanels(true);
        auto* Bonnet=Car.PanelComponent(2);
        if(!Bonnet||Bonnet->IsVisible()!=(Stage==1)||Car.IsPanelDetached(2)!=(Stage==2))return false;
    }
    Car.AnimateFleetPanels(0.f);
    Car.RefreshDents();
    CRVehicleUnderbody::RefreshCritical(Car);
    auto* Bay=Car.FindComponentByTag<UProceduralMeshComponent>(FName(TEXT("CR_EngineCompartment")));
    if(!Bay||!Bay->GetNumSections())return false;
    if(Stage==2&&!Separate)
    {
        const auto* Model=CRMovingFleet::Find(Car.Kind);
        if(!Model)return false;
        for(int32 I=0;I<Model->Count;++I)
            if(Model->Parts[I].Type==0&&Car.MechanicalParts.IsValidIndex(I)&&Car.MechanicalParts[I])
                Car.MechanicalParts[I]->SetVisibility(false,false);
        if(Car.FleetPanels.IsValidIndex(7)&&Car.FleetPanels[7])Car.FleetPanels[7]->SetVisibility(false,false);
        Bay->SetHiddenInGame(false);
        Bay->SetVisibility(true);
    }
    if(Stage==2)
    {
        if(!Bay->IsVisible())return false;
        bool Geometry=false;
        for(int32 I=0;I<Bay->GetNumSections();++I)
        {
            const auto* Section=Bay->GetProcMeshSection(I);
            if(Section&&Section->bSectionVisible&&Section->ProcIndexBuffer.Num()>=3){Geometry=true;break;}
        }
        if(!Geometry)return false;
        UE_LOG(LogTemp,Display,TEXT("CR_ENGINE_BAY_MODEL kind=%d mode=%s sections=%d depth=%.2f"),
            int32(Car.Kind),Separate?TEXT("detached"):TEXT("cutaway"),Bay->GetNumSections(),Car.Dents[0].Push.Size());
    }
    return true;
}

void CRFrontBodyworkVisuals(ACRController* PC,bool Gallery=false,bool EngineBay=false,bool Crush=false)
{
    static constexpr const TCHAR* Labels[]={TEXT("clean"),TEXT("hood"),TEXT("bumper")};
    static constexpr const TCHAR* BayLabels[]={TEXT("clean"),TEXT("hit"),TEXT("open")};
    static constexpr const TCHAR* Views[]={TEXT("front"),TEXT("side"),TEXT("rear"),TEXT("roof")};
    constexpr int32 LastModel=UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)-1;
    struct FReview
    {
        int32 ModelIndex=0,Stage=0,Captured=0;
        int32 Last=UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)-1;
        int32 PaintFrames=0,ExtraFrame=0;
        bool CheckPatterns=false,SeparateHood=false,CheckBonnets=false,LiftViews=false,HoodPlan=false,PlanDamage=false;
        FCRDent FirstStrike;
        FCRGalleryView Shot;
        double Began=0,ReadyAt=0;
        bool Finished=false;
        FString Output,Pending;
        FVector HoodHit=FVector::ZeroVector,BumperHit=FVector::ZeroVector;
        TWeakObjectPtr<ACRVehicle> Car;
        TWeakObjectPtr<ACameraActor> Camera;
    };
    static FReview Review;
    auto* World=PC->GetWorld();
    if(Gallery&&World->GetNetMode()!=NM_Standalone)return;
    auto* Driver=Cast<ACRDriver>(PC->GetPawn());
    auto* State=World->GetGameState<ACRGameState>();
    if(Review.Finished||!Driver||!State||PC->bMenuMap||World->GetTimeSeconds()<5.f)return;
    const double Now=FPlatformTime::Seconds();
    auto Finish=[&](const TCHAR* Failure)
    {
        Review.Finished=true;
        if(Crush)
        {
            if(Failure)
            {
                UE_LOG(LogTemp,Error,TEXT("CR_CRUSH_VIEWS_FAILED model=%d frame=%d reason=%s"),
                    Review.ModelIndex,Review.Stage,Failure);
            }
            else
            {
                UE_LOG(LogTemp,Display,TEXT("CR_CRUSH_VIEWS_OK frames=%d"),Review.Captured);
            }
        }
        else if(EngineBay)
        {
            if(Failure)
            {
                UE_LOG(LogTemp,Error,TEXT("CR_ENGINE_BAY_VIEWS_FAILED model=%d stage=%d reason=%s"),Review.ModelIndex,Review.Stage,Failure);
            }
            else
            {
                const int32 Count=Review.HoodPlan&&!Review.PlanDamage?Review.Captured:Review.Captured/3;
                UE_LOG(LogTemp,Display,TEXT("CR_ENGINE_BAY_VIEWS_OK cars=%d frames=%d"),Count,Review.Captured);
            }
        }
        else if(Gallery)
        {
            if(Failure)
            {
                UE_LOG(LogTemp,Error,TEXT("CR_FLEET_BODYWORK_VIEWS_FAILED model=%d stage=%d reason=%s"),Review.ModelIndex,Review.Stage,Failure);
            }
            else
            {
                UE_LOG(LogTemp,Display,TEXT("CR_FLEET_BODYWORK_VIEWS_OK cars=%d frames=%d"),Review.Captured/8,Review.Captured);
            }
        }
        else if(Failure)
        {
            UE_LOG(LogTemp,Error,TEXT("CR_FRONT_BODYWORK_VISUALS_FAILED model=%d stage=%d reason=%s"),Review.ModelIndex,Review.Stage,Failure);
        }
        else
        {
            UE_LOG(LogTemp,Display,TEXT("CR_FRONT_BODYWORK_VISUALS_OK cars=%d frames=%d"),Review.ModelIndex,Review.Captured);
        }
        FPlatformMisc::RequestExitWithStatus(false,Failure?1:0);
    };
    if(Review.Began==0)
    {
        Review.Began=Now;
        Review.Output=FPaths::ProjectSavedDir()/(Gallery?TEXT("QA/FleetBodywork"):TEXT("QA/FrontBodywork"));
        if(Crush)
        {
            Review.Output=FPaths::ProjectSavedDir()/TEXT("QA/CrushViews");
            FApp::SetUseFixedTimeStep(true);
            FApp::SetFixedDeltaTime(1./60.);
            GEngine->bUseFixedFrameRate=true;
            GEngine->FixedFrameRate=60.f;
        }
        Review.LiftViews=EngineBay&&FParse::Param(FCommandLine::Get(),TEXT("CRLiftViews"));
        Review.HoodPlan=Review.LiftViews&&FParse::Param(FCommandLine::Get(),TEXT("CRHoodPlan"));
        Review.PlanDamage=Review.HoodPlan&&FParse::Param(FCommandLine::Get(),TEXT("CRPlanDamage"));
        if(EngineBay)Review.Output=FPaths::ProjectSavedDir()/(Review.LiftViews?TEXT("QA/LiftViews"):TEXT("QA/EngineBay"));
        if(Review.HoodPlan)Review.Output=FPaths::ProjectSavedDir()/TEXT("QA/HoodPlan");
        if(Gallery)
        {
            FParse::Value(FCommandLine::Get(),TEXT("CRFirstModel="),Review.ModelIndex);
            FParse::Value(FCommandLine::Get(),TEXT("CRLastModel="),Review.Last);
            Review.CheckPatterns=!EngineBay&&FParse::Param(FCommandLine::Get(),TEXT("CRCheckSurfacePatterns"));
            Review.CheckBonnets=EngineBay&&!Review.LiftViews&&FParse::Param(FCommandLine::Get(),TEXT("CRCheckBonnets"));
            if(Review.ModelIndex<0||Review.Last>LastModel||Review.ModelIndex>Review.Last){Finish(TEXT("bad model range"));return;}
            if(PC->GetHUD())PC->GetHUD()->bShowHUD=false;
            State->StartTime=0;
        }
        FParse::Value(FCommandLine::Get(),TEXT("CRPanelOutput="),Review.Output);
        IFileManager::Get().MakeDirectory(*Review.Output,true);
        PC->ConsoleCommand(TEXT("DisableAllScreenMessages"));
        PC->ConsoleCommand(TEXT("r.MotionBlurQuality 0"));
        PC->ConsoleCommand(TEXT("r.ScreenPercentage 100"));
        State->GameplayFeatures|=CRGameplay::PanelDamage;
        State->EndTime=World->GetTimeSeconds()+600.f;
        for(TActorIterator<ACRDriver> It(World);It;++It)
        {
            if(It->Vehicle)It->ExitVehicle(false);
            It->SetActorTickEnabled(false);
            It->SetActorHiddenInGame(true);
            It->SetActorEnableCollision(false);
            It->SetActorLocation(FVector(-18000,-18000,300));
        }
        for(TActorIterator<ACRVehicle> It(World);It;++It)It->Destroy();
        // A random pickup at the arena centre can cover a side window.
        // The gallery is a standalone inspection, never a playable match.
        if(Gallery)
            for(TActorIterator<ACRPowerup> It(World);It;++It)It->ReadyAt=FLT_MAX;
        Review.Camera=World->SpawnActor<ACameraActor>();
        if(!Review.Camera.IsValid()){Finish(TEXT("camera"));return;}
        Review.Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
        Review.Camera->GetCameraComponent()->SetFieldOfView(48.f);
        PC->SetViewTarget(Review.Camera.Get());
    }
    if(Now-Review.Began>(Review.CheckBonnets?1200.:(Gallery?480.:180.))){Finish(TEXT("timeout"));return;}
    if(FScreenshotRequest::IsScreenshotRequested())return;
    if(Crush)
    {
        // Same parked pose and camera throughout. Sample every 60 Hz simulation
        // step, exporting only key frames unless a continuous movie is requested.
        static constexpr ECRVehicleKind Cars[]={ECRVehicleKind::Hornet,ECRVehicleKind::MirageCar,ECRVehicleKind::Ricochet};
        static const bool Movie=FParse::Param(FCommandLine::Get(),TEXT("CRCrushMovie"));
        static const bool Remaining=FParse::Param(FCommandLine::Get(),TEXT("CRCrushRest"));
        static const bool Fleet=Remaining||FParse::Param(FCommandLine::Get(),TEXT("CRCrushAll"));
        const auto KindAt=[](int32 Id){return Fleet?CRMovingFleet::ActiveModels[Id].Kind:Cars[Id];};
        static const bool Roof=FParse::Param(FCommandLine::Get(),TEXT("CRCrushRoof"));
        static const TCHAR* View=Roof?TEXT("roof"):TEXT("front");
        constexpr int32 Contact=18,Frames=90;
        const int32 CarCount=Fleet?UE_ARRAY_COUNT(CRMovingFleet::ActiveModels):UE_ARRAY_COUNT(Cars);
        constexpr float Step=1.f/60.f;
        if(!Review.Pending.IsEmpty())
        {
            if(IFileManager::Get().FileSize(*Review.Pending)<128)return;
            Review.Pending.Reset();
            ++Review.Captured;
        }
        if(Review.Stage>0&&!Review.Car.IsValid()){Finish(TEXT("car lost"));return;}
        if(Review.Stage>=Frames)
        {
            Review.Car->Destroy();
            Review.Car.Reset();
            Review.Stage=0;
            ++Review.ModelIndex;
            for(TActorIterator<ACRPanelDebris> It(World);It;++It)It->Destroy();
        }
        if(!Review.Car.IsValid())
        {
            int32 Only=INDEX_NONE;
            FParse::Value(FCommandLine::Get(),TEXT("CRCrushKind="),Only);
            while(Review.ModelIndex<CarCount)
            {
                const auto K=KindAt(Review.ModelIndex);
                if(Only!=INDEX_NONE?Only==int32(K):(!Remaining||(K!=Cars[0]&&K!=Cars[1]&&K!=Cars[2])))break;
                ++Review.ModelIndex;
            }
            if(Review.ModelIndex>=CarCount)
            {
                Finish(Review.Captured?nullptr:TEXT("unsupported model"));
                return;
            }
            FActorSpawnParameters Spawn;
            Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            auto* Car=World->SpawnActor<ACRVehicle>(FVector(0,0,200),FRotator::ZeroRotator,Spawn);
            if(!Car){Finish(TEXT("car spawn"));return;}
            Car->Configure(KindAt(Review.ModelIndex));
            Car->ParkOnGround();
            Car->SetDriveInput(0,0);
            Car->Collision->SetSimulatePhysics(false);
            Car->SetActorEnableCollision(false);
            Car->SetActorTickEnabled(false);
            Review.Car=Car;
            if(!Review.Shot.Frame(*Car,*Review.Camera.Get(),Roof?3:0)){Finish(TEXT("framing"));return;}
            if(Roof)
            {
                auto* Shell=Car->MechanicalParts[0].Get();
                const auto Pose=Car->GetActorTransform();
                const FBox Bounds=Shell->GetStaticMesh()->GetBoundingBox().TransformBy(
                    Shell->GetComponentTransform().GetRelativeTransform(Pose));
                Review.Shot.Hit=Pose.TransformPosition(Bounds.GetCenter()+Bounds.GetExtent()*FVector(-.08,.54,1.));
            }
            const FString Folder=Review.Output/FString::Printf(TEXT("crush-%02d-%s"),int32(Car->Kind),View);
            IFileManager::Get().MakeDirectory(*Folder,true);
            CRWarmGalleryPaint(*Car);
            Review.PaintFrames=10;
            return;
        }
        if(Review.PaintFrames>0){--Review.PaintFrames;return;}
        auto* Car=Review.Car.Get();
        const int32 Frame=Review.Stage;
        if(Frame==Contact)
        {
            const auto& Shot=Review.Shot;
            const auto Load=CRImpactLoad::Resolve(*Car,Car->GetActorQuat(),Shot.Normal,Shot.Velocity);
            const float MaxHP=Car->MaxHealth(),Before=Car->Health;
            {
                TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&Load);
                Car->Damage(MaxHP*.08f,Shot.Hit,false,0,false,MaxHP*.245f);
            }
            if(Car->Dents.IsEmpty()||Car->Health>=Before){Finish(TEXT("strike rejected"));return;}
            CRWarmGalleryPaint(*Car);
            UE_LOG(LogTemp,Display,TEXT("CR_CRUSH_HIT kind=%d view=%s point=%s closing=%.1f loss=%.2f dents=%d"),
                int32(Car->Kind),View,*Car->GetActorTransform().InverseTransformPosition(Shot.Hit).ToString(),
                Load.ClosingSpeed,Before-Car->Health,Car->Dents.Num());
        }
        else if(Frame>Contact)
        {
            Car->AdvanceDentAnimation(Step);
            Car->AnimateFleetPanels(Step);
        }
        const bool Key=Frame==17||Frame==18||Frame==19||Frame==20||Frame==22||Frame==24||
            Frame==27||Frame==30||Frame==36||Frame==45||Frame==60||Frame==89;
        if(Key)
        {
            const auto& Data=Car->MechanicalParts[0]->GetCustomPrimitiveData().Data;
            FString Depths;
            for(int32 I=0;I<32&&I+7<Data.Num();I+=8)
                Depths+=FString::Printf(TEXT(" %.3f"),FVector(Data[I+4],Data[I+5],Data[I+6]).Size());
            UE_LOG(LogTemp,Display,TEXT("CR_CRUSH_FRAME kind=%d view=%s frame=%d ms=%.1f depth=%s"),
                int32(Car->Kind),View,Frame,(Frame-Contact)*1000./60.,*Depths);
        }
        if(Key||(Movie&&(!Fleet||Frame>=17&&Frame<=48)))
        {
            Review.Pending=Review.Output/FString::Printf(TEXT("crush-%02d-%s/%04d.png"),int32(Car->Kind),View,Frame);
            FScreenshotRequest::RequestScreenshot(Review.Pending,false,false);
        }
        ++Review.Stage;
        return;
    }
    if(!Review.Pending.IsEmpty())
    {
        if(!Review.Car.IsValid()){Finish(TEXT("car lost during capture"));return;}
        if(IFileManager::Get().FileSize(*Review.Pending)<128)return;
        Review.Pending.Reset();
        if(Review.LiftViews&&!Review.HoodPlan&&Review.Stage==1&&FParse::Param(FCommandLine::Get(),TEXT("CRCheckLiftPhase")))
        {
            auto* Inspect=Review.Car.Get();
            if(Review.ExtraFrame==0)
            {
                // Standalone inspection keeps the observer on the same camera.
                // Use the real ability, including its material and exit logic.
                Inspect->Driver=Driver;
                if(!Inspect->PhaseEcho||!Inspect->PhaseEcho->Activate()){Finish(TEXT("phase blocked"));return;}
                Review.ExtraFrame=1;
                Review.ReadyAt=Now+.65;
                return;
            }
            if(Review.ExtraFrame==1)
            {
                Inspect->PhaseEcho->EndsAt=-1.f;
                Review.ExtraFrame=2;
                Review.ReadyAt=Now+.45;
                return;
            }
            Inspect->Driver=nullptr;
        }
        if(Review.CheckBonnets&&Review.Stage==1)
        {
            ACRVehicle* Inspect=Review.Car.Get();
            if(Inspect->Dents.Num()!=1){Finish(TEXT("expected one hood contact"));return;}
            if(!Review.ExtraFrame)Review.FirstStrike=Inspect->Dents[0];
            Inspect->Dents[0]=Review.FirstStrike;
            if(Review.ExtraFrame<11)
            {
                const int32 Index=Review.ExtraFrame++;
                if(Index<5)Inspect->Dents[0].SurfacePattern=uint8(25+Index*31);
                else
                {
                    // Same dose, six different loads. Lock the finish so only
                    // the location and direction change between these frames.
                    const double Side=Index==5?-1.:Index==6?1.:0.;
                    const double Slip=Index==8?-1.:Index==9?1.:Side*.36;
                    const FVector Inward=Index==7?FVector(0,0,-1):
                        Index==10?FVector(-.8,0,.6):FVector(-1,0,0);
                    const CRImpactLoad::FSample Load{Inspect,Inward,FVector(0,Slip*.85,0)};
                    TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&Load);
                    const auto Zones=CRDentZones::ForVehicle(*Inspect,*Inspect->MechanicalParts[0]);
                    const FVector Hit=Zones.Hood.GetCenter()+Zones.Hood.GetExtent()*FVector(.42,.54*Side,.70);
                    Inspect->Dents.Reset();
                    Inspect->AddDent(Inspect->GetActorTransform().TransformPosition(Hit),35.f,true);
                    if(Inspect->Dents.Num()!=1){Finish(TEXT("missing directional hit"));return;}
                    Inspect->Dents[0].SurfacePattern=25;
                }
                Inspect->RefreshDents();
                Review.ReadyAt=Now+.15;
                return;
            }
        }
        // Standalone QA only. The regular before/after pair is already on disk.
        // Hold the camera and load fixed while sampling all five material families.
        if(Review.CheckPatterns&&Review.Stage==3)
        {
            ACRVehicle* Inspect=Review.Car.Get();
            const auto Kind=Inspect->Kind;
            const bool Samples=Kind==ECRVehicleKind::Hornet;
            const bool Shared=Kind==ECRVehicleKind::Armored||Kind==ECRVehicleKind::Klin||
                Kind==ECRVehicleKind::Muscle||Kind==ECRVehicleKind::Rocket;
            if(Samples&&Review.ExtraFrame<5)
            {
                const int32 Index=Review.ExtraFrame++;
                Inspect->Dents[0].SurfacePattern=uint8(25*(1+Index)+6*Index);
                Inspect->RefreshDents();
                Review.ReadyAt=Now+.20;
                return;
            }
            if(Shared&&Review.ExtraFrame==0)
            {
                const auto* Mesh=Inspect->MechanicalParts[0].Get();
                const FTransform Pose=Inspect->GetActorTransform();
                const auto Zones=CRDentZones::ForVehicle(*Inspect,*Mesh);
                const FBox Bounds=Mesh->GetStaticMesh()->GetBoundingBox().TransformBy(
                    Mesh->GetComponentTransform().GetRelativeTransform(Pose));
                const FVector Top=Bounds.GetCenter()+FVector(0,0,Bounds.GetExtent().Z);
                const FVector Right=Bounds.GetCenter()+FVector(0,Bounds.GetExtent().Y,0);
                const FCRDent Side=Inspect->Dents[0];
                Inspect->Dents.Reset();
                for(const FVector& Local:{Top,Right,Zones.FrontBumper.GetCenter()})
                    Inspect->AddDent(Pose.TransformPosition(Local),28.f,true);
                Inspect->AddDent(Review.Shot.Hit,28.f,true);
                if(Inspect->Dents.Num()!=4){Finish(TEXT("four independent contacts"));return;}
                // Preserve the photographed side impact in the last channel.
                Inspect->Dents[3]=Side;
                Inspect->RefreshDents();
                const auto& Data=Mesh->GetCustomPrimitiveData().Data;
                if(Data.Num()<32||Data[31]<2.f||Data[31]>=32.f){Finish(TEXT("fourth wear channel"));return;}
                UE_LOG(LogTemp,Display,TEXT("CR_FOURTH_WEAR kind=%d packed=%.5f"),int32(Kind),Data[31]);
                Review.ExtraFrame=1;
                Review.ReadyAt=Now+.20;
                return;
            }
        }
        Review.ExtraFrame=0;
        ++Review.Captured;
        ++Review.Stage;
        if((Review.HoodPlan&&!Review.PlanDamage)||
           Review.Stage==(EngineBay?UE_ARRAY_COUNT(BayLabels):(Gallery?2*UE_ARRAY_COUNT(Views):UE_ARRAY_COUNT(Labels))))
        {
            Review.Car->Destroy();
            Review.Car.Reset();
            // A torn panel can still occupy the next car's phase-exit probe.
            if(Review.LiftViews)for(TActorIterator<ACRPanelDebris> It(World);It;++It)It->Destroy();
            Review.Stage=0;
            if(++Review.ModelIndex>Review.Last){Finish(nullptr);return;}
        }
        else if(Review.LiftViews)
        {
            // Repeat exactly the same axial contact, retaining all damage. The
            // second blow may release the latch. Never force it for the photo.
            auto* Car=Review.Car.Get();
            const FVector Normal=-Car->GetActorForwardVector();
            const auto Load=CRImpactLoad::Resolve(*Car,Car->GetActorQuat(),Normal,Normal*2250.);
            const float MaxHP=Car->MaxHealth(),Before=Car->Health;
            {
                TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&Load);
                // 23.5% transfers 43 wear points to a separate bonnet, crossing
                // the 85-point threshold on the second hit, never on the first.
                Car->Damage(MaxHP*.08f,Review.BumperHit,false,0,false,MaxHP*.235f);
            }
            if(Car->Health>=Before||Car->Dents.IsEmpty()){Finish(TEXT("frontal contact rejected"));return;}
            Review.PaintFrames=3;
            Review.ReadyAt=FPlatformTime::Seconds()+(Review.Stage==1?.68:1.15);
        }
        else if(EngineBay)
        {
            if(!CRInspectEngineBay(*Review.Car.Get(),Review.SeparateHood,Review.HoodHit,Review.Stage))
                {Finish(TEXT("bonnet or engine compartment missing"));return;}
            Review.PaintFrames=3;
            Review.ReadyAt=FPlatformTime::Seconds()+.35;
        }
        else if(Gallery)
        {
            auto* Car=Review.Car.Get();
            if((Review.Stage&1)==0)
            {
                Car->RepairAtGarage();
                Car->Collision->SetSimulatePhysics(false);
                Car->SetActorEnableCollision(false);
                Car->SetActorTickEnabled(false);
                Car->AnimateFleetPanels(0.f);
                Car->RefreshDents();
                if(!Car->Dents.IsEmpty()||!Review.Shot.Frame(*Car,*Review.Camera.Get(),Review.Stage/2))
                    {Finish(TEXT("reset or framing"));return;}
                Review.ReadyAt=Now+.17;
            }
            else
            {
                const auto& Shot=Review.Shot;
                const auto Load=CRImpactLoad::Resolve(*Car,Car->GetActorQuat(),Shot.Normal,Shot.Velocity);
                const float Health=Car->MaxHealth();
                {
                    TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&Load);
                    Car->Damage(Health*.08f,Shot.Hit,false,0,false,Health*.245f);
                }
                if(Car->Dents.IsEmpty()||Car->IsPanelDetached(0)||Car->IsPanelDetached(1)||Car->IsPanelDetached(2))
                    {Finish(TEXT("missing dent or detached panel"));return;}
                Car->AnimateFleetPanels(0.f);
                Car->RefreshDents();
                UE_LOG(LogTemp,Display,TEXT("CR_SURFACE_PATTERN kind=%d view=%s pattern=%d"),
                    int32(Car->Kind),Views[Review.Stage/2],int32(Car->Dents[0].SurfacePattern));
                UE_LOG(LogTemp,Display,TEXT("CR_FLEET_BODYWORK_PAIR model=%d kind=%d view=%s depth=%.2f point=%s"),
                    Review.ModelIndex,int32(Car->Kind),Views[Review.Stage/2],Car->Dents[0].Push.Size(),*Car->Dents[0].Point.ToString());
                // Let transient sparks and flex settle before the damaged frame.
                Review.ReadyAt=Now+.62;
            }
        }
        else
        {
            auto* Car=Review.Car.Get();
            if(Review.Stage==2)Car->RepairAtGarage();
            const FVector Hit=Review.Stage==1?Review.HoodHit:Review.BumperHit;
            const float Health=Car->MaxHealth();
            // Exercise the same bodywork entry point and separated HP/body energy
            // as a car-to-car contact. Each view shows one attached-panel strike.
            Car->Damage(Health*.08f,Hit,false,0,false,Health*.22f);
            Car->Collision->SetEnableGravity(false);
            Car->AnimateFleetPanels(0.f);
            Car->RefreshDents();
            if(Car->Dents.IsEmpty()||Car->IsPanelDetached(0)||Car->IsPanelDetached(2))
            {
                Finish(TEXT("missing dent or detached panel"));return;
            }
            UE_LOG(LogTemp,Display,TEXT("CR_FRONT_BODYWORK_FRAME kind=%d state=%s depth=%.2f"),int32(Car->Kind),Labels[Review.Stage],Car->Dents[0].Push.Size());
            Review.ReadyAt=Now+1.35;
        }
    }
    if(!Review.Car.IsValid())
    {
        const auto& Model=CRMovingFleet::ActiveModels[Review.ModelIndex];
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Car=World->SpawnActor<ACRVehicle>(FVector(0,0,200),FRotator::ZeroRotator,Spawn);
        if(!Car){Finish(TEXT("car spawn"));return;}
        Car->Configure(Model.Kind);
        Car->ParkOnGround();
        Car->SetDriveInput(0,0);
        Car->Collision->SetSimulatePhysics(false);
        Car->SetActorEnableCollision(false);
        Car->SetActorTickEnabled(false);
        Review.Car=Car;
        if(Gallery)Review.PaintFrames=3;
        const auto* Shell=Car->HasMechanicalModel()?Car->MechanicalParts[0].Get():nullptr;
        if(!Shell||!Shell->GetStaticMesh()){Finish(TEXT("shell missing"));return;}
        const CRDentZones::FZones Zones=CRDentZones::ForVehicle(*Car,*Shell);
        if(!Zones.Hood.IsValid||!Zones.FrontBumper.IsValid){Finish(TEXT("missing front zones"));return;}
        const FVector Hood=Zones.Hood.GetCenter(),Bumper=Zones.FrontBumper.GetCenter();
        const FTransform Pose=Car->GetActorTransform();
        Review.HoodHit=Pose.TransformPosition(FVector(Hood.X,Hood.Y+Zones.Hood.GetExtent().Y*.31,FMath::Lerp(Zones.Hood.Min.Z,Zones.Hood.Max.Z,.74)));
        Review.BumperHit=Pose.TransformPosition(FVector(Zones.FrontBumper.Max.X,Bumper.Y+Zones.FrontBumper.GetExtent().Y*.63,Bumper.Z+Zones.FrontBumper.GetExtent().Z*.12));
        const FVector Aim=Pose.TransformPosition(FMath::Lerp(Hood,Bumper,.13));
        const double Distance=FMath::Max(540.,Shell->Bounds.SphereRadius*2.43);
        const FVector Eye=Aim+Car->GetActorQuat().RotateVector(FVector(1,.88,.62).GetSafeNormal()*Distance);
        if(Review.HoodPlan)
        {
            Review.SeparateHood=Zones.HasSeparateHood;
            Review.BumperHit=Pose.TransformPosition(Bumper+Zones.FrontBumper.GetExtent()*FVector(.78,0,-.62));
            // Keep the frame of the original mesh, even when a separate impact
            // panel subsequently becomes visible. Local X points up, Y right.
            const FTransform LocalToWorld=Shell->GetComponentTransform();
            const FVector Scale=LocalToWorld.GetScale3D().GetAbs();
            const FBox Box=Shell->GetStaticMesh()->GetBoundingBox();
            if(!Box.IsValid||Scale.GetMin()<=UE_SMALL_NUMBER){Finish(TEXT("bad plan transform"));return;}
            const double Height=FMath::Max(750.,Box.Max.Z+400.);
            auto* Lens=Review.Camera->GetCameraComponent();
            Lens->SetProjectionMode(ECameraProjectionMode::Orthographic);
            Lens->SetAutoCalculateOrthoPlanes(false);
            Lens->SetUpdateOrthoPlanes(false);
            Lens->SetOrthoNearClipPlane(1.f);
            Lens->SetOrthoFarClipPlane(float((Height-FMath::Min(0.,Box.Min.Z)+600.)*Scale.Z));
            Lens->SetOrthoWidth(float(400.*Scale.Y));
            Lens->SetAspectRatio(16.f/9.f);
            Lens->SetConstraintAspectRatio(true);
            Review.Camera->SetActorLocationAndRotation(LocalToWorld.TransformPosition(FVector(135.,0.,Height)),
                LocalToWorld.GetRotation()*FRotator(-90.,0.,0.).Quaternion());
        }
        else if(Review.LiftViews)
        {
            // Use the low centre of the actual bumper so the normal front-rail
            // transfer supplies the upward moment. Keep the same camera for all three shots.
            Review.SeparateHood=Zones.HasSeparateHood;
            Review.BumperHit=Pose.TransformPosition(Bumper+Zones.FrontBumper.GetExtent()*FVector(.78,0,-.62));
            const FBox Bounds=Shell->GetStaticMesh()->GetBoundingBox().TransformBy(
                Shell->GetComponentTransform().GetRelativeTransform(Pose));
            const FVector Target=Pose.TransformPosition(FMath::Lerp(Hood,Bumper,.22));
            const double Width=FMath::Max(Bounds.GetExtent().Y,Zones.FrontBumper.GetExtent().Y);
            const double Range=FMath::Clamp(Width*3.84,385.,545.);
            const FVector Position=Target+Pose.TransformVectorNoScale(FVector(1.,-.58,.37).GetSafeNormal())*Range;
            Review.Camera->SetActorLocationAndRotation(Position,(Target-Position).Rotation());
        }
        else if(EngineBay)
        {
            Review.SeparateHood=Zones.HasSeparateHood;
            Review.HoodHit=Pose.TransformPosition(Hood+Zones.Hood.GetExtent()*FVector(.42,0,.70));
            const FVector Target=Pose.TransformPosition(Hood-FVector(0,0,9));
            const double Range=FMath::Clamp(Zones.Hood.GetSize().Size2D()*1.97,300.,435.);
            const FVector Position=Target+Pose.TransformVectorNoScale(FVector(1.,-.63,1.15).GetSafeNormal())*Range;
            Review.Camera->SetActorLocationAndRotation(Position,(Target-Position).Rotation());
        }
        else if(Gallery)
        {
            if(!Review.Shot.Frame(*Car,*Review.Camera.Get(),0)){Finish(TEXT("first frame"));return;}
        }
        else Review.Camera->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());
        // A newly loaded paint texture can outlive shader compilation. Do not
        // compare the grey fallback in the first shot to a streamed-in car.
#if WITH_EDITOR
        FAssetCompilingManager::Get().FinishAllCompilation();
#endif
        if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
        TInlineComponentArray<UMeshComponent*> Parts(Car);
        for(UMeshComponent* Part:Parts)
            if(Part&&Part->IsVisible())Part->PrestreamTextures(8.f,true);
        IStreamingManager::Get().StreamAllResources(5.f);
        Review.ReadyAt=FPlatformTime::Seconds()+(Review.HoodPlan?.30:(Gallery?.85:1.6));
    }
    if(Now<Review.ReadyAt)return;
    if(Gallery)
    {
        if(Review.PaintFrames>0)
        {
            if(Review.PaintFrames==3)CRWarmGalleryPaint(*Review.Car.Get());
            --Review.PaintFrames;
            return; // Give the updated scene proxies time to reach the renderer.
        }
        Review.Car->AnimateFleetPanels(0.f);
        if(Review.HoodPlan&&Review.Stage==0)
        {
            const FTransform T=Review.Car->MechanicalParts[0]->GetComponentTransform();
            FVector2D Center,AlongX,AlongY;
            if(!PC->ProjectWorldLocationToScreen(T.TransformPosition(FVector(135,0,0)),Center)||
               !PC->ProjectWorldLocationToScreen(T.TransformPosition(FVector(235,0,0)),AlongX)||
               !PC->ProjectWorldLocationToScreen(T.TransformPosition(FVector(135,100,0)),AlongY))
                {Finish(TEXT("plan camera projection"));return;}
            const FVector2D DX=AlongX-Center,DY=AlongY-Center;
            UE_LOG(LogTemp,Display,TEXT("CR_HOOD_PLAN kind=%d center=(%.2f,%.2f) x100=(%.2f,%.2f) y100=(%.2f,%.2f)"),
                int32(Review.Car->Kind),Center.X,Center.Y,DX.X,DX.Y,DY.X,DY.Y);
        }
        if(Review.LiftViews)
        {
            auto* Car=Review.Car.Get();
            const auto* Bay=Car->FindComponentByTag<UProceduralMeshComponent>(FName(TEXT("CR_EngineCompartment")));
            const bool Phase=Review.ExtraFrame==1;
            if(Car->IsPhasing()!=Phase||(Phase&&Bay&&Bay->IsVisible()))
            {Finish(TEXT("phase visibility mismatch"));return;}
            const auto* Bonnet=Review.SeparateHood?Car->PanelComponent(2):
                Car->FindComponentByTag<UStaticMeshComponent>(FName(TEXT("CR_LiftBonnet")));
            const int32 Wear=Review.SeparateHood&&Car->PanelWear.IsValidIndex(2)?int32(Car->PanelWear[2]):-1;
            UE_LOG(LogTemp,Display,TEXT("CR_LIFT_FRAME model=%d kind=%d state=%s hp=%.2f dents=%d wear=%d detached=%d pitch=%.2f bay=%d sections=%d"),
                Review.ModelIndex,int32(Car->Kind),BayLabels[Review.Stage],Car->Health,Car->Dents.Num(),Wear,
                int32(Review.SeparateHood&&Car->IsPanelDetached(2)),Bonnet?double(Bonnet->GetRelativeRotation().Pitch):0.,
                int32(Bay&&Bay->IsVisible()),Bay?Bay->GetNumSections():0);
        }
        if(EngineBay)
            Review.Pending=Review.Output/FString::Printf(TEXT("engine-%02d-%s.png"),int32(Review.Car->Kind),BayLabels[Review.Stage]);
        else Review.Pending=Review.Output/FString::Printf(TEXT("fleet-bodywork-%02d-%s-%s.png"),
            int32(Review.Car->Kind),Views[Review.Stage/2],(Review.Stage&1)?TEXT("hit"):TEXT("clean"));
        if(Review.LiftViews&&Review.ExtraFrame)
            Review.Pending=Review.Output/FString::Printf(TEXT("engine-%02d-%s.png"),int32(Review.Car->Kind),
                Review.ExtraFrame==1?TEXT("phase"):TEXT("restored"));
        else if(EngineBay&&Review.ExtraFrame)
            Review.Pending=Review.Output/FString::Printf(TEXT("bonnet-%02d-%d.png"),int32(Review.Car->Kind),Review.ExtraFrame);
        else if(Review.ExtraFrame)
            Review.Pending=Review.Output/FString::Printf(TEXT("surface-%02d-%d.png"),int32(Review.Car->Kind),Review.ExtraFrame);
    }
    else Review.Pending=Review.Output/FString::Printf(TEXT("front-bodywork-%02d-%s.png"),int32(Review.Car->Kind),Labels[Review.Stage]);
    FScreenshotRequest::RequestScreenshot(Review.Pending,false,false);
}
#endif
}

void CRFleetPanelVisuals(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("CRCrushViews"))){CRFrontBodyworkVisuals(PC,true,false,true);return;}
    if(FParse::Param(FCommandLine::Get(),TEXT("CRDestructionShowcase"))){CRDestructionShowcase(PC);return;}
    if(FParse::Param(FCommandLine::Get(),TEXT("CREngineBayViews"))){CRFrontBodyworkVisuals(PC,true,true);return;}
    if(FParse::Param(FCommandLine::Get(),TEXT("CRFleetBodyworkViews"))){CRFrontBodyworkVisuals(PC,true);return;}
    if(FParse::Param(FCommandLine::Get(),TEXT("CRFrontBodyworkVisuals"))){CRFrontBodyworkVisuals(PC);return;}
    const bool HoverOnly=FParse::Param(FCommandLine::Get(),TEXT("CRHoverDamageVisuals"));
    if(!HoverOnly&&!FParse::Param(FCommandLine::Get(),TEXT("CRFleetPanelVisuals")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());auto* S=W->GetGameState<ACRGameState>();if(!D||!S)return;
    const float Now=W->GetTimeSeconds();static int ModelIndex=0,Stage=0;const int Kind=HoverOnly?int(ECRVehicleKind::Hover):int(CRMovingFleet::ActiveModels[ModelIndex].Kind);static float At=0;static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACameraActor> View;
    const bool JointView=FParse::Param(FCommandLine::Get(),TEXT("CRWheelJointVisuals"));
    if(Now<9)return;S->EndTime=Now+1000;
    if(Stage==0)
    {
        if(D->Vehicle)D->ExitVehicle(false);FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Car=W->SpawnActor<ACRVehicle>(FVector(-2100,-700,110),FRotator(0,165,0),P);Car->Configure(ECRVehicleKind(Kind));Car->ParkOnGround();
        if(JointView)
        {
            Car->Collision->SetSimulatePhysics(false);
            Car->SetActorLocationAndRotation(Car->GetActorLocation()+FVector(0,0,155),FRotator(0,165,155));
            Car->FrontSteerAngle=14;
            Car->AnimateMechanicalParts(0);
            Car->UpdateWheelJoints();
        }
        if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
        if(!View.IsValid()){View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(48);PC->SetViewTarget(View.Get());}Stage=1;At=Now;
    }
    const bool RearView=FParse::Param(FCommandLine::Get(),TEXT("CRHoverRearView"));
    const FVector Aim=Car->GetActorLocation()+FVector(0,0,40),Offset=Car->GetActorQuat().RotateVector(FVector(RearView?-690:690,800,390));View->SetActorLocationAndRotation(Aim+Offset,(-Offset).Rotation());
    FString Output=FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"));FParse::Value(FCommandLine::Get(),TEXT("CRPanelOutput="),Output);IFileManager::Get().MakeDirectory(*Output,true);
    auto Shot=[&](const TCHAR* State){const FString Name=HoverOnly?FString::Printf(TEXT("hover-%s-%s.png"),RearView?TEXT("rear"):TEXT("front"),State):FString::Printf(TEXT("fleet-panel-%02d-%s.png"),Kind,State);FScreenshotRequest::RequestScreenshot(FPaths::Combine(Output,Name),false,false);};
    if(JointView&&Stage==1)
    {
        const FVector Target=Car->GetActorLocation();
        const FVector Eye=Target+FVector(-565,-710,475);
        View->SetActorLocationAndRotation(Eye,(Target-Eye).Rotation());
        int32 Wheels=0;
        const auto* Model=CRMovingFleet::Find(Car->Kind);
        for(int32 I=0;I<Model->Count;++I)Wheels+=Model->Parts[I].Type==2;
        int32 Joints=0;
        for(const auto& P:Car->WheelJoints)
            Joints+=P->IsVisible()&&P->GetStaticMesh()&&!P->GetRelativeTransform().ContainsNaN();
        if(Joints!=Wheels*3)
        {
            UE_LOG(LogTemp,Error,TEXT("CR_JOINT_MISMATCH kind=%d wheels=%d joints=%d"),Kind,Wheels,Joints);
            FPlatformMisc::RequestExitWithStatus(false,1);return;
        }
        if(Now-At>1.15f)
        {
            Shot(TEXT("mounts"));
            UE_LOG(LogTemp,Display,TEXT("CR_JOINTS_OK kind=%d wheels=%d joints=%d"),Kind,Wheels,Joints);
            Stage=4;At=Now;
        }
        return;
    }
    if(Stage==1&&Now-At>1.8f){Shot(TEXT("clean"));Stage=2;At=Now;}
    else if(Stage==2&&Now-At>.4f)
    {
        const FVector Hit=Car->GetActorTransform().TransformPosition(Car->PanelHitPoint(0));Car->Damage(20,Hit,true);Stage=5;At=Now;
        const auto* Body=Car->FleetPanels[7]->IsVisible()?Car->FleetPanels[7].Get():Car->MechanicalParts[0].Get();
        const auto& Data=Body->GetCustomPrimitiveData().Data;
        UE_LOG(LogTemp,Display,TEXT("CR_IMPACT_CHECK kind=%d dents=%d damage=%.2f shader_data=%d"),Kind,Car->Dents.Num(),Car->MaxHealth()-Car->Health,Data.Num());
    }
    else if(Stage==5&&Now-At>.5f){Shot(TEXT("dent"));Stage=6;At=Now;}
    else if(Stage==6&&Now-At>.4f)
    {
        for(int Slot:{0,2})if(Car->PanelComponent(Slot))for(int I=0;I<3;++I)Car->DamagePanels(Car->MaxHealth()*.14f,Car->GetActorTransform().TransformPosition(Car->PanelHitPoint(Slot)));
        const FVector Corner=Car->GetActorTransform().TransformPosition(Car->PhysicsContact(0)+FVector(0,0,25));for(int I=0;I<2;++I)Car->DamagePanels(Car->MaxHealth()*.14f,Corner);
        Stage=3;At=Now;
    }
    else if(Stage==3&&Now-At>.45f){Shot(TEXT("damaged"));Stage=4;At=Now;}
    else if(Stage==4&&Now-At>.4f)
    {
        Car->Destroy();for(TActorIterator<ACRPanelDebris> It(W);It;++It)It->Destroy();++ModelIndex;Stage=0;
        if(HoverOnly||ModelIndex>=UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)){UE_LOG(LogTemp,Display,TEXT("CR_FLEET_PANEL_VISUALS_OK"));FPlatformMisc::RequestExitWithStatus(false,0);return;}
    }
    if(Now>240)FPlatformMisc::RequestExitWithStatus(false,1);
#endif
}

void CRFleetPanelNet(UWorld* W)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRFleetPanelNet")))return;
    auto* S=W->GetGameState<ACRGameState>();if(!S)return;const float Now=W->GetTimeSeconds();
    if(W->GetNetMode()!=NM_Client)
    {
        static TArray<TWeakObjectPtr<ACRVehicle>> Cars;static float At=0;static int Stage=0;
        if(Cars.IsEmpty())
        {
            int Players=0;for(TActorIterator<ACRDriver> It(W);It;++It)Players+=It->IsPlayerControlled();if(Players<2||Now<10)return;
            for(int K=0;K<=int(ECRVehicleKind::Muscle);++K)
            {
                FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                auto* C=W->SpawnActor<ACRVehicle>(FVector(-3000+K%7*950,-3200+K/7*850,110),FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind(K));C->ParkOnGround();C->bAlwaysRelevant=true;Cars.Add(C);
            }
            At=Now;S->EndTime=Now+500;
        }
        auto HitAll=[&](){for(auto C:Cars)C->DamagePanels(C->MaxHealth()*.14f,C->GetActorTransform().TransformPosition(C->PanelHitPoint(0)));};
        if(Stage==0&&Now-At>5){HitAll();HitAll();Stage=1;}
        if(Stage==1&&Now-At>13){HitAll();Stage=2;UE_LOG(LogTemp,Display,TEXT("CR_PANEL_NET_DETACHED"));}
        if(Stage==2&&Now-At>37){for(auto C:Cars){UE_LOG(LogTemp,Display,TEXT("CR_FLEET_PANEL_NET_REPAIR kind=%d wear=%d"),int(C->Kind),C->PanelWear[0]);C->RepairAtGarage();}Stage=3;}
        if(Stage==3&&Now-At>43){S->GameplayFeatures&=~CRGameplay::PanelDamage;S->RefreshGameplayFeatures();S->ForceNetUpdate();Stage=4;}
        if(Stage==4&&Now-At>50){UE_LOG(LogTemp,Display,TEXT("CR_FLEET_PANEL_NET_SERVER_OK"));FPlatformMisc::RequestExitWithStatus(false,0);Stage=5;}
    }
    else
    {
        static uint16 Detached=0,Repaired=0,Loose=0;static bool Debris=false;
        static TWeakObjectPtr<ACRVehicle> Tracked[14];uint16 Disabled=0;
        for(TActorIterator<ACRVehicle> It(W);It;++It)if(It->PanelWear.Num()==11)
        {
            const int K=uint8(It->Kind);const uint16 Bit=1u<<K;
            if(!Tracked[K].IsValid()&&It->PanelWear[0]>0)Tracked[K]=*It;
            if(Tracked[K].Get()!=*It)continue;
            if(It->PanelWear[0]>=40&&It->PanelWear[0]<85)Loose|=Bit;
            if(It->IsPanelDetached(0)&&It->PanelComponent(0)&&!It->PanelComponent(0)->IsVisible())Detached|=Bit;
            if((Detached&Bit)&&It->PanelWear[0]==0&&It->PanelComponent(0)&&It->PanelComponent(0)->IsVisible())Repaired|=Bit;
            if(!It->PanelDamageEnabled()&&It->PanelWear[0]==0)
            {
                bool Original=true;for(auto Panel:It->FleetPanels)Original&=!Panel->IsVisible();
                if(It->HasMechanicalModel())Original&=It->MechanicalParts[0]->IsVisible();
                if(It->Kind==ECRVehicleKind::Ram)Original&=It->ImportedVehicleMesh->IsVisible();
                if(Original)Disabled|=Bit;
            }
        }
        for(TActorIterator<ACRPanelDebris> It(W);It;++It)Debris|=It->Mesh->GetStaticMesh()!=nullptr;
        const bool Late=FParse::Param(FCommandLine::Get(),TEXT("CRPanelLate"));
        static uint64 Last=0;const uint64 Status=uint64(Loose)|(uint64(Detached)<<14)|(uint64(Repaired)<<28)|(uint64(Disabled)<<42);
        if(Status!=Last){UE_LOG(LogTemp,Display,TEXT("CR_FLEET_PANEL_NET_SEEN late=%d loose=%u detached=%u repaired=%u disabled=%u"),Late,Loose,Detached,Repaired,Disabled);Last=Status;}
        if(Detached==16383&&Repaired==16383&&Disabled==16383&&(Loose==16383||Late)&&(Debris||Late)&&!(S->GameplayFeatures&CRGameplay::PanelDamage))
        {UE_LOG(LogTemp,Display,TEXT("CR_FLEET_PANEL_NET_CLIENT_OK late=%d detached=14 repaired=14 toggle_off=1 debris=%d"),Late,Debris);FPlatformMisc::RequestExitWithStatus(false,0);}
        if(Now>135)UE_LOG(LogTemp,Error,TEXT("CR_FLEET_PANEL_NET_FAILED detached=%u repaired=%u loose=%u debris=%d"),Detached,Repaired,Loose,Debris);
    }
    if(Now>140)FPlatformMisc::RequestExitWithStatus(false,1);
#endif
}
