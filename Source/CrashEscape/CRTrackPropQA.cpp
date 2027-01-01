#include "CRGame.h"
#include "CRTrackProp.h"
#include "CRConceptRoute.h"
#include "CRPolishFX.h"
#include "CRPickups.h"
#include "CRBowl.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/LightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/PostProcessVolume.h"
#include "EngineUtils.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
static void DirtyPuddleVisuals(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRDirtyPuddleVisuals")))return;
    auto* W=PC->GetWorld();const float Now=W->GetTimeSeconds();static int Stage=0;static float At=0;
    static TWeakObjectPtr<ACameraActor> View;
    auto Camera=[&](FVector P,FVector Offset){View->SetActorLocationAndRotation(P+Offset,(-Offset).Rotation());PC->SetViewTarget(View.Get());};
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),Name),false,false);};
    if(Stage==0&&Now>5)
    {
        View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(55);View->GetCameraComponent()->SetConstraintAspectRatio(false);
        Camera(ACRBowl::PuddleCentre(0),FVector(-1150,-1350,1250));Stage=1;At=Now;
    }
    else if(Stage==1&&Now-At>2){Shot(TEXT("dirty-puddle-arena.png"));Stage=2;At=Now;}
    else if(Stage==2&&Now-At>.4f)
    {
        for(TActorIterator<ACRConceptRoute> It(W);It;++It)if(It->bDirt&&It->Zone==6&&It->WaterDistances.Num())
        {
            Camera(It->DirtDrivingPoint(It->WaterDistances[0]),FVector(-1750,-2300,1900));Stage=3;At=Now;break;
        }
    }
    else if(Stage==3&&Now-At>2){Shot(TEXT("dirty-puddle-route.png"));Stage=4;At=Now;}
    else if(Stage==4&&Now-At>.4f){UE_LOG(LogTemp,Display,TEXT("CR_DIRTY_PUDDLE_VISUALS_OK"));FPlatformMisc::RequestExitWithStatus(false,0);Stage=5;}
    if(Now>30&&Stage<4){UE_LOG(LogTemp,Error,TEXT("CR_DIRTY_PUDDLE_VISUALS_TIMEOUT"));FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
void CRTrackPropVisuals(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    extern void CRPropStartupQA(ACRController*);CRPropStartupQA(PC);
    DirtyPuddleVisuals(PC);
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRTrackPropVisuals")))return;
    auto* W=PC->GetWorld();const float Now=W->GetTimeSeconds();static int Stage=0;static float At=0;
    static TWeakObjectPtr<ACameraActor> View;static FVector Focus;static TArray<ACRTrackProp*> Props;
    auto Camera=[&](FVector P,FVector Offset){View->SetActorLocationAndRotation(P+Offset,(-Offset).Rotation());PC->SetViewTarget(View.Get());};
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),Name),false,false);};
    if(Stage==0&&Now>7)
    {
        TSet<UStaticMesh*> Variants;int Tyres=0,Cans=0,Awake=0;
        for(TActorIterator<ACRTrackProp> It(W);It;++It){Props.Add(*It);Variants.Add(It->PropMesh);It->bRubber?++Tyres:++Cans;Awake+=It->Body->IsAnyRigidBodyAwake();check(It->Body->IsSimulatingPhysics());}
        check(Variants.Num()==12&&Tyres>=35&&Cans>=10);
        UE_LOG(LogTemp,Display,TEXT("CR_TRACK_PROP_RUNTIME models=%d tyres=%d cans=%d awake=%d"),Variants.Num(),Tyres,Cans,Awake);
        View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(55);View->GetCameraComponent()->SetConstraintAspectRatio(false);
        Camera(FVector(0,0,100),FVector(-26000,-28000,29000));
        if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();Stage=1;At=Now;
    }
    if(Stage==1&&Now-At>1){Shot(TEXT("track-props-overview.png"));Stage=2;At=Now;}
    if(Stage==2&&Now-At>.3f)
    {
        float Best=FLT_MAX;for(auto* P:Props)if(!P->bRubber){float D=FVector::DistSquared(P->GetActorLocation(),FVector(8500,-15000,0));if(D<Best){Best=D;Focus=P->GetActorLocation();}}
        Camera(Focus,(-Focus).GetSafeNormal2D()*600+FVector(0,0,330));Stage=3;At=Now;
    }
    if(Stage==3&&Now-At>1){Shot(TEXT("track-props-cluster.png"));Stage=4;At=Now;}
    if(Stage==4&&Now-At>.3f)
    {
        Camera(FVector(-3300,-800,90),FVector(1400,-1600,1050));Stage=5;At=Now;
    }
    if(Stage==5&&Now-At>1){Shot(TEXT("daylight-soft-after.png"));Stage=6;At=Now;}
    if(Stage==6&&Now-At>.3f)
    {
        for(TActorIterator<ADirectionalLight> It(W);It;++It)It->GetLightComponent()->SetIntensity(3.f);
        for(TActorIterator<ASkyLight> It(W);It;++It)It->GetLightComponent()->SetIntensity(1.12f);
        for(TActorIterator<APostProcessVolume> It(W);It;++It)if(It->Priority==5)It->BlendWeight=0;
        Stage=7;At=Now;
    }
    if(Stage==7&&Now-At>1){Shot(TEXT("daylight-soft-before.png"));Stage=8;At=Now;}
    if(Stage==8&&Now-At>.3f)
    {
        for(TActorIterator<ADirectionalLight> It(W);It;++It)It->GetLightComponent()->SetIntensity(2.f);
        for(TActorIterator<ASkyLight> It(W);It;++It)It->GetLightComponent()->SetIntensity(1.03f);
        for(TActorIterator<APostProcessVolume> It(W);It;++It)if(It->Priority==5)It->BlendWeight=1;
        for(TActorIterator<ACRPowerup> It(W);It;++It)It->SetActorHiddenInGame(true);
        // A render-only contact sheet uses the imported game actors/materials at their saved sizes.
        const TCHAR* Names[]={TEXT("T01_Road"),TEXT("T02_Rally"),TEXT("T03_Offroad"),TEXT("T04_Industrial"),TEXT("T05_Worn"),TEXT("T06_Arena"),TEXT("K01_Classic"),TEXT("K02_Compact"),TEXT("K03_Industrial"),TEXT("K04_Reinforced"),TEXT("K05_Plastic"),TEXT("K06_Retro")};
        for(int I=0;I<12;++I)
        {
            auto* Mesh=LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/Environment/TrackProps/Meshes/SM_%s.SM_%s"),Names[I],Names[I]));check(Mesh);
            FVector Position(-3650+(I%6)*145,-100+(I/6)*170,0);
            Position.Z=ACRBowl::HeightAt(Position)+2;
            auto* P=W->SpawnActorDeferred<ACRTrackProp>(ACRTrackProp::StaticClass(),FTransform(Position),nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            P->PropMesh=Mesh;P->bRubber=I<6;P->FinishSpawning(FTransform(Position));P->Body->SetSimulatePhysics(false);P->Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        }
        Camera(FVector(-3290,0,100),FVector(170,-1250,740));Stage=9;At=Now;
    }
    if(Stage==9&&Now-At>1){Shot(TEXT("track-props-all-models.png"));Stage=10;At=Now;}
    if(Stage==10&&Now-At>.4f){UE_LOG(LogTemp,Display,TEXT("CR_TRACK_PROP_VISUALS_OK"));FPlatformMisc::RequestExitWithStatus(false,0);}
    if(Now>50){UE_LOG(LogTemp,Error,TEXT("CR_TRACK_PROP_VISUALS_FAILED stage=%d"),Stage);FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
