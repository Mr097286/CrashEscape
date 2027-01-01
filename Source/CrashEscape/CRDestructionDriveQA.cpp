#include "CRGame.h"
#include "CRConceptRoute.h"
#include "CRBowl.h"
#include "CRDestructibleProp.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Engine/StaticMeshActor.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "ShaderCompiler.h"

void CRDestructionDriveVisuals(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRDestructionDriveVisuals")))return;
    auto* W=PC->GetWorld();if(!Cast<ACRDriver>(PC->GetPawn()))return;
    static int Stage=0;static float At=0;const float Now=W->GetTimeSeconds();
    static TWeakObjectPtr<ACameraActor> View;static TWeakObjectPtr<ACRConceptRoute> Bridge;static TWeakObjectPtr<ACRDestructibleProp> Tree;
    static FVector RailPoint;static TArray<ACRConceptRoute*> Entries;
    static TWeakObjectPtr<AStaticMeshActor> FallingTree;static float MinTreeUp=1;
    auto Camera=[&](FVector Focus,FVector Offset){View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());PC->SetViewTarget(View.Get());};
    auto Shot=[&](FString Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),Name+TEXT(".png")),false,false);};
    if(Stage==0&&Now>6)
    {
        View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(60);View->GetCameraComponent()->SetConstraintAspectRatio(false);
        int Trees=0;for(TActorIterator<ACRDestructibleProp> It(W);It;++It)if(It->Kind==ECRPropKind::Tree){++Trees;if(!Tree.IsValid())Tree=*It;}
        checkf(Trees>150,TEXT("Saved map must contain breakable trees"));
        for(TActorIterator<ACRConceptRoute> It(W);It;++It)if(It->Zone==1||It->Zone==4||(It->Zone==2&&!It->bJump))Entries.Add(*It);
        check(Entries.Num()>=3);Bridge=Entries[0];
        for(auto* R:Entries)if(R->Zone==1)Bridge=R;
        if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();Stage=1;At=Now;
        UE_LOG(LogTemp,Display,TEXT("CR_MAP_BREAKABLE_TREES %d"),Trees);
    }
    if(Stage>=1&&Stage<=int(Entries.Num()))
    {
        auto* R=Entries[Stage-1];const float Along=R->Zone==2?R->RouteLength()-1300:1800;const FVector Focus=R->RoutePoint(Along);const FVector F=R->RouteDirection(Along).GetSafeNormal2D();
        Camera(Focus,F*-1800+FVector(-F.Y,F.X,0)*1400+FVector(0,0,1350));
        if(Now-At>1){Shot(FString::Printf(TEXT("drive-entry-%d"),R->Zone));++Stage;At=Now;}
    }
    if(Stage==int(Entries.Num())+1&&Now-At>.3f)
    {
        const float D=8500;const FVector F=Bridge->RouteDirection(D).GetSafeNormal2D();RailPoint=Bridge->RoutePoint(D)+FVector(-F.Y,F.X,0)*Bridge->Width*.5+FVector(0,0,40);
        Camera(RailPoint,F*-950+FVector(-F.Y,F.X,0)*1350+FVector(0,0,750));Stage=10;At=Now;
    }
    if(Stage==10&&Now-At>.7f){Shot(TEXT("drive-rail-before"));Stage=11;At=Now;}
    if(Stage==11&&Now-At>.25f){check(Bridge->BreakRail(RailPoint,1500,PC->GetPawn()));Stage=12;At=Now;}
    if(Stage==12&&Now-At>.3f){Shot(TEXT("drive-rail-broken"));Stage=13;At=Now;}
    if(Stage==13&&Now-At>.4f){Camera(Tree->GetActorLocation()+FVector(0,0,180),FVector(900,-1100,550));Stage=14;At=Now;}
    if(Stage==14&&Now-At>.6f){Shot(TEXT("drive-tree-before"));Stage=15;At=Now;}
    if(Stage==15&&Now-At>.3f)
    {
        check(Tree->ReceiveImpact(1700,Tree->GetActorLocation()+FVector(-60,0,80),PC->GetPawn()));
        check(!Tree->Mesh->IsVisible()&&Tree->Stump->IsVisible());
        for(TActorIterator<AStaticMeshActor> It(W);It;++It)
            if(It->ActorHasTag(TEXT("CR_PropDebris"))&&It->GetStaticMeshComponent()->GetStaticMesh()==Tree->IntactMesh&&FVector::Dist(It->GetActorLocation(),Tree->GetActorLocation())<100)FallingTree=*It;
        check(FallingTree.IsValid());MinTreeUp=1;Stage=16;At=Now;
    }
    if(Stage==16&&FallingTree.IsValid())MinTreeUp=FMath::Min(MinTreeUp,float(FallingTree->GetActorUpVector().Z));
    if(Stage==16&&Now-At>2.5f)
    {
        UE_LOG(LogTemp,Display,TEXT("CR_FALLING_TREE minUp=%.3f up=%.3f position=%s com=%s extent=%s"),MinTreeUp,FallingTree->GetActorUpVector().Z,*FallingTree->GetActorLocation().ToString(),*FallingTree->GetStaticMeshComponent()->GetCenterOfMass().ToString(),*FallingTree->GetStaticMeshComponent()->Bounds.BoxExtent.ToString());
        Shot(TEXT("drive-tree-broken"));Stage=17;At=Now;
    }
    if(Stage==17&&Now-At>.4f){UE_LOG(LogTemp,Display,TEXT("CR_DESTRUCTION_DRIVE_VISUALS_OK"));FPlatformMisc::RequestExitWithStatus(false,0);}
    if(Now>50){UE_LOG(LogTemp,Error,TEXT("CR_DESTRUCTION_DRIVE_VISUALS_FAILED stage=%d"),Stage);FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
