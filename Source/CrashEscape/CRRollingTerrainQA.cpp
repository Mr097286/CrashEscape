#include "CRGame.h"
#include "CRBowl.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
void CRRollingTerrainVisuals(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRRollingTerrainVisuals")))return;
    auto* W=PC->GetWorld();const float Now=W->GetTimeSeconds();static int Stage=0;static float At=0;static TWeakObjectPtr<ACameraActor> View;
    auto Camera=[&](FVector Focus,FVector Offset){View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());PC->SetViewTarget(View.Get());};
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),Name),false,false);UE_LOG(LogTemp,Display,TEXT("CR_TERRAIN_SHOT %s"),Name);};
    if(Stage==0&&Now>7)
    {
        check(TActorIterator<ACRBowl>(W));check(ACRBowl::PuddleCount()==8);
        for(int i=0;i<8;++i){const FVector P=ACRBowl::PuddleCentre(i);FHitResult H;check(W->LineTraceSingleByChannel(H,P+FVector(0,0,10),P-FVector(0,0,200),ECC_Visibility));check(P.Z-H.ImpactPoint.Z>20&&P.Z-H.ImpactPoint.Z<65);}
        View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(60);PC->ConsoleCommand(TEXT("r.SetRes 1600x1000w"));
        Camera(FVector(0,0,0),FVector(-8200,-10200,10500));Stage=1;At=Now;
    }
    if(Stage==1&&Now-At>1){Shot(TEXT("terrain-hills-overview.png"));Stage=2;At=Now;}
    if(Stage==2&&Now-At>.3f){Camera(FVector(-1800,150,100),FVector(-4800,-2700,2100));Stage=3;At=Now;}
    if(Stage==3&&Now-At>.8f){Shot(TEXT("terrain-lowlands-hills.png"));Stage=4;At=Now;}
    if(Stage==4&&Now-At>.3f){Camera(ACRBowl::PuddleCentre(0),FVector(1100,-1900,1350));Stage=5;At=Now;}
    if(Stage==5&&Now-At>.8f){Shot(TEXT("terrain-shallow-pond.png"));Stage=6;At=Now;}
    if(Stage==6&&Now-At>.5f){UE_LOG(LogTemp,Display,TEXT("CR_ROLLING_TERRAIN_VISUALS_OK eight_saved_basins=1"));FPlatformMisc::RequestExitWithStatus(false,0);}
    if(Now>30){UE_LOG(LogTemp,Error,TEXT("CR_ROLLING_TERRAIN_VISUALS_FAILED stage=%d"),Stage);FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
