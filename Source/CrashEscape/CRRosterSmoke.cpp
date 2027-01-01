#include "CRGame.h"
#include "CRCharacters.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/BlendSpace1D.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/BufferArchive.h"
#include "TextureResource.h"
#include "UnrealClient.h"
#include "GameFramework/PlayerStart.h"
#include "CRImportedCharacterTests.inl"

void ACRController::RosterSmokeTick()
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRRosterSmoke")))return;
    static int32 Stage=0,Previous=0,Choice=0;static float At=0;static TSet<int32> Driven;
    const float Time=GetWorld()->GetTimeSeconds();
    auto Fail=[&](const TCHAR* Why){CRCharacters::SaveSelection(Previous);UE_LOG(LogTemp,Error,TEXT("CR_ROSTER_FAILED %s"),Why);FPlatformMisc::RequestExitWithStatus(false,1);};
    auto Shot=[&](const FString& Name){FString Folder=FPaths::ProjectDir();FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder);FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder,Name),true,false);};
    if(Stage==0&&bMenuMap&&Time>1)
    {
        Previous=CRCharacters::LoadSelection();
        BeginCharacterSelection(0);SetMenuPage(EMenuPage::Character);
        if(!Menu.IsValid()||!CharacterPreview){Fail(TEXT("Missing character menu"));return;}
        TSet<USkeletalMesh*> Meshes;
        for(int32 i=0;i<CRCharacters::ModelCount;++i)
        {
            const int32 Selection=CRCharacters::ModelSelection(i);const FString Folder=CRCharacters::GameplayAssetFolder(Selection);
            auto* Model=LoadObject<USkeletalMesh>(nullptr,*(Folder+(i==0?TEXT("/SK_ClayRunner.SK_ClayRunner"):TEXT("/SK_Human.SK_Human"))));
            auto* Blend=LoadObject<UBlendSpace1D>(nullptr,*(Folder+TEXT("/BS_Locomotion.BS_Locomotion")));
            const int32 ExpectedSamples=Selection==CRCharacters::MirageSelection?3:4;
            if(!Model||!Blend||Model->GetSkeleton()!=Blend->GetSkeleton()||Blend->GetBlendSamples().Num()!=ExpectedSamples){Fail(TEXT("Missing or incompatible character locomotion"));return;}
            for(const TCHAR* Name:{TEXT("A_Idle"),TEXT("A_Walk"),TEXT("A_Run")})
            {
                auto* Anim=LoadObject<UAnimSequence>(nullptr,*(Folder+TEXT("/")+Name+TEXT(".")+Name));
                if(!Anim||Anim->GetSkeleton()!=Model->GetSkeleton()){Fail(TEXT("Animation skeleton mismatch"));return;}
            }
            Meshes.Add(Model);
        }
        if(Meshes.Num()!=CRCharacters::ModelCount){Fail(TEXT("Each character must have a distinct mesh"));return;}
        FParse::Value(FCommandLine::Get(),TEXT("CRRosterStartAt="),Choice);
        Choice=FMath::Clamp(Choice,0,CRCharacters::ModelCount-1);
        if(FParse::Param(FCommandLine::Get(),TEXT("CRRosterLastOnly")))Choice=CRCharacters::ModelCount-1;
        // The roster screen is illustrated. Exercise the 3D preview asset pipeline directly.
        CharacterPreview->Select(CRCharacters::ModelSelection(Choice));
        CharacterPreview->ShowCharacter();
        At=Time;Stage=1;
    }
    float CaptureDelay=1.2f;FParse::Value(FCommandLine::Get(),TEXT("CRRosterCaptureDelay="),CaptureDelay);
    if(Stage==1&&bMenuMap&&Time>At+CaptureDelay&&CharacterPreview&&CharacterPreview->SelectionReady())
    {
        const int32 Selection=CRCharacters::ModelSelection(Choice);
        if(CharacterPreview->DisplayedSelection()!=Selection){Fail(TEXT("Wrong character shown in preview"));return;}
        const FSoftObjectPath ExpectedDetail=CRCharacters::DetailedPreviewPath(Selection);
        const auto* Detail=CharacterPreview->DisplayedDetailedMesh();
        if(!ExpectedDetail.IsNull())
        {
            if(!Detail||FSoftObjectPath(Detail)!=ExpectedDetail||Detail->GetNumTriangles(0)<500000)
            {
                Fail(TEXT("Detailed character mesh is missing or has been reduced in the menu"));
                return;
            }
            UE_LOG(LogTemp,Display,TEXT("CR_MENU_DETAIL_OK selection=%d triangles=%d"),Selection,Detail->GetNumTriangles(0));
        }
        else if(Selection==CRCharacters::MirageSelection)
        {
            const auto* Mesh=CharacterPreview->DisplayedSkeletalMesh();
            if(!Mesh||Mesh->GetPathName()!=CRCharacters::MiragePreviewMeshPath||CharacterPreview->IsCharacterPreviewAnimating())
            {
                Fail(TEXT("Original Mirage skeletal preview is missing or animating"));
                return;
            }
            const auto* Atlas=FindObject<UTexture2D>(nullptr,TEXT("/Game/Characters/Humans/Mirazh/MenuPreview/T_Mirage_Original_BaseColor.T_Mirage_Original_BaseColor"));
            const auto* Resource=Atlas?Atlas->GetResource():nullptr;
            const auto* RHITexture=Resource?Resource->GetTexture2DRHI():nullptr;
            if(!RHITexture||RHITexture->GetDesc().Extent!=FIntPoint(8192,8192))
            {Fail(TEXT("Expected full-resolution Mirage atlas on the GPU"));return;}
            UE_LOG(LogTemp,Display,TEXT("CR_MIRAGE_ATLAS_OK extent=8192x8192 mips=%d"),Resource->GetCurrentMipCount());
        }
        else if(Detail){Fail(TEXT("Wrong detailed mesh retained when switching characters"));return;}
        FString Folder=FPaths::ProjectDir();
        FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder);
        IFileManager::Get().MakeDirectory(*Folder,true);
        TArray<USceneCaptureComponent2D*> Captures;
        CharacterPreview->GetComponents(Captures);
        bool bSaved=false;
        const FString ScreenshotPath=FPaths::Combine(Folder,FString::Printf(TEXT("human-menu-%02d.png"),Choice));
        for(const auto* Capture:Captures)if(Capture->GetFName()==TEXT("Capture")&&Capture->TextureTarget)
        {
            FBufferArchive PNG;
            bSaved=FImageUtils::ExportRenderTarget2DAsPNG(Capture->TextureTarget,PNG)&&FFileHelper::SaveArrayToFile(PNG,*ScreenshotPath);
            break;
        }
        if(!bSaved){Fail(TEXT("Could not export the isolated character model preview"));return;}
        At=Time;Stage=2;
    }
    if(Stage==2&&bMenuMap&&Time>At+.3f)
    {
        if(++Choice<CRCharacters::ModelCount){CharacterPreview->Select(CRCharacters::ModelSelection(Choice));At=Time;Stage=1;}
        else
        {
            if(FParse::Param(FCommandLine::Get(),TEXT("CRRosterMenusOnly"))){CRCharacters::SaveSelection(Previous);UE_LOG(LogTemp,Display,TEXT("CR_ROSTER_MENUS_OK"));FPlatformMisc::RequestExitWithStatus(false,0);return;}
            DraftCharacterSelection=CRCharacters::MirageSelection;
            Stage=3;ConfirmCharacter();return;
        }
    }
    auto* Driver=Cast<ACRDriver>(GetPawn());
    if(Stage==3&&!bMenuMap&&Driver)
    {
        const int32 ExpectedSelection=CRCharacters::ModelSelection(CRCharacters::ModelCount-1);
        const auto* SelectedMesh=Driver->GetMesh()->GetSkeletalMeshAsset();
        const FString ExpectedMesh=CRCharacters::GameplayAssetFolder(ExpectedSelection)+TEXT("/SK_Human.SK_Human");
        if(Driver->ColorIndex!=ExpectedSelection||!SelectedMesh||SelectedMesh->GetPathName()!=ExpectedMesh)
        {
            Fail(TEXT("Selected character was not applied in the arena"));
            return;
        }

        int32 Bots=0,Bosses=0,Seated=0;
        TSet<USkeletalMesh*> Models;
        for(TActorIterator<ACRBoss> It(GetWorld());It;++It)++Bosses;
        for(TActorIterator<ACRDriver> It(GetWorld());It;++It)
        {
            if(It->bBot)
            {
                ++Bots;
                Models.Add(It->GetMesh()->GetSkeletalMeshAsset());
                if(It->Vehicle&&It->Vehicle->Driver==*It)++Seated;
            }
        }
        if(Bots!=14||Seated!=Bots||Bosses||Models.Num()!=CRCharacters::ModelCount){Fail(TEXT("Roster or boss mismatch"));return;}
        ChaseYaw=140;ChasePitch=-12;Stage=4;
        UE_LOG(LogTemp,Display,TEXT("CR_ROSTER_START_OK bots=14 distinct_models=%d boss=0 seated=%d selection=%d"),Models.Num(),Seated,ExpectedSelection);
    }
    if(Stage==4&&!bMenuMap)
    {
        int32 Dead=0;TSet<int32> Accounted=Driven;
        for(TActorIterator<ACRDriver> It(GetWorld());It;++It)if(It->bBot)
        {
            if(It->Vehicle){Driven.Add(It->ColorIndex);Accounted.Add(It->ColorIndex);}
            if(It->bDead){++Dead;Accounted.Add(It->ColorIndex);}
        }
        if(Time>1&&Time<1.1f)Shot(TEXT("human-edge-start.png"));
        if(Time>15&&Accounted.Num()==CRCharacters::ModelCount)
        {
            Shot(TEXT("human-bots-match.png"));CRCharacters::SaveSelection(Previous);
            UE_LOG(LogTemp,Display,TEXT("CR_ROSTER_OK models=%d, selection, animations, edge start, bot_models_drove=%d dead_participants=%d"),CRCharacters::ModelCount,Driven.Num(),Dead);At=Time;Stage=5;
        }
        if(Time>45){Fail(TEXT("Bots failed to reach cars"));return;}
    }
    if(Stage==5&&Time>At+.5f)FPlatformMisc::RequestExitWithStatus(false,0);
#endif
}

