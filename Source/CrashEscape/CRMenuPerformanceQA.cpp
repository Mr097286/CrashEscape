#include "CRGame.h"
#include "CRCharacters.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "UnrealClient.h"
void CRMenuPerformanceQA(ACRCharacterPreview* Preview,int32 Selected,TFunctionRef<void(int32)> Choose,TFunctionRef<void()> Begin)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRMenuPerformanceQA")))return;
    if(!Preview){Begin();return;}
    static int Phase=0,Index=0,Saved=-1,Frames=0,Hitches=0;static double Last=0,Started=0,RequestAt=0,Next=0,MaxCall=0,MaxFrame=0;
    const double Now=FPlatformTime::Seconds();if(!Started){Started=Now;Last=Now;Saved=Selected;Next=Now+.25;UE_LOG(LogTemp,Display,TEXT("CR_MENU_FIRST_FRAME elapsed=%.3f"),FPlatformTime::Seconds()-GStartTime);}
    const double Frame=Now-Last;Last=Now;
    // Screenshot readback deliberately blocks the GPU. Measure interaction
    // before requesting that QA artifact, not the capture/export overhead.
    if(Phase<3){MaxFrame=FMath::Max(MaxFrame,Frame);++Frames;if(Frame>.100){++Hitches;UE_LOG(LogTemp,Display,TEXT("CR_MENU_HITCH phase=%d elapsed=%.3f frame_ms=%.3f"),Phase,Now-Started,Frame*1000);}}
    if(Now-Started>60){UE_LOG(LogTemp,Error,TEXT("CR_MENU_PERF_TIMEOUT phase=%d index=%d shown=%d"),Phase,Index,Preview->DisplayedSelection());Choose(Saved);FPlatformMisc::RequestExitWithStatus(false,1);return;}
    if(Now<Next)return;
    if(Phase==0)
    {
        Begin();Phase=1;
    }
    if(Phase==1)
    {
        const int Selection=CRCharacters::ModelSelection(Index);const double Call=FPlatformTime::Seconds();
        // Competing clicks while loading must keep the most recent choice.
        Choose((Selection+1)%CRCharacters::Count);Choose(Selection);
        MaxCall=FMath::Max(MaxCall,FPlatformTime::Seconds()-Call);RequestAt=Now;Phase=2;return;
    }
    if(Phase==2&&Preview->SelectionReady())
    {
        const int Expected=CRCharacters::ModelSelection(Index);if(Preview->DisplayedSelection()!=Expected){UE_LOG(LogTemp,Error,TEXT("CR_MENU_STALE_SELECTION"));Choose(Saved);FPlatformMisc::RequestExitWithStatus(false,1);return;}
        const auto* Mesh=Preview->DisplayedSkeletalMesh();
        const auto* Detail=Preview->DisplayedDetailedMesh();
        const FSoftObjectPath ExpectedDetail=CRCharacters::DetailedPreviewPath(Expected);
        const bool CorrectSkeletal=Mesh&&(Expected==CRCharacters::MirageSelection
            ?Mesh->GetPathName()==CRCharacters::MiragePreviewMeshPath
            :Mesh->GetPathName().StartsWith(CRCharacters::AssetFolder(Expected)));
        const bool Correct=ExpectedDetail.IsNull()?CorrectSkeletal:Detail&&FSoftObjectPath(Detail)==ExpectedDetail;
        if(!Correct){UE_LOG(LogTemp,Error,TEXT("CR_MENU_WRONG_MODEL"));Choose(Saved);FPlatformMisc::RequestExitWithStatus(false,1);return;}
        UE_LOG(LogTemp,Display,TEXT("CR_MENU_SELECTION index=%d latency_ms=%.2f"),Expected,(Now-RequestAt)*1000);
        if(++Index<CRCharacters::ModelCount){Phase=1;Next=Now+.35;return;}
        // Allow the 30 Hz scene capture to render the last completed model.
        Phase=3;Next=Now+.5;return;
    }
    if(Phase==3)
    {
        const FString Dir=FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"));IFileManager::Get().MakeDirectory(*Dir,true);FScreenshotRequest::RequestScreenshot(FPaths::Combine(Dir,TEXT("menu-async-verified.png")),true,false);
        Phase=4;Next=Now+2;return;
    }
    if(Phase==4)
    {
        UE_LOG(LogTemp,Display,TEXT("CR_MENU_PERF_OK selections=%d max_click_ms=%.3f max_frame_ms=%.3f hitches_over100ms=%d frames=%d"),Index,MaxCall*1000,MaxFrame*1000,Hitches,Frames);
        Choose(Saved);CRCharacters::SaveSelection(Saved);FPlatformMisc::RequestExitWithStatus(false,MaxCall<.10?0:1);Phase=5;
    }
#endif
}
