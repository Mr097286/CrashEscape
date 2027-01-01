#include "CRCharacters.h"
#include "CRMovingFleetData.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

#if !UE_BUILD_SHIPPING
#include "Engine/TextureRenderTarget2D.h"
#include "ImageUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Styling/SlateBrush.h"

namespace
{
// Match the UI pass in Tools/build_menu_preview_material.py at the capture's
// native texel centres. SceneColorHDR stores inverse opacity and premultiplied
// linear light, so a plain screenshot of the render target gives wrong colours.
static FLinearColor CRMenuThumbTone(const FLinearColor& Sample)
{
    const float Opacity=FMath::Clamp(1.f-Sample.A,0.f,1.f);
    const float Peak=FMath::Max(0.f,FMath::Max3(Sample.R,Sample.G,Sample.B));
    const float Scale=1.f/(Peak+.70f*FMath::Max(Opacity,.05f));
    return FLinearColor(FMath::Max(0.f,Sample.R)*Scale,FMath::Max(0.f,Sample.G)*Scale,
        FMath::Max(0.f,Sample.B)*Scale,Opacity);
}

static bool CRDumpMenuThumb(const ACRCharacterPreview& Preview,int32 Index,const FString& Output)
{
    const FSlateBrush* Brush=Preview.GetVehicleBrush(Index);
    auto* MID=Brush?Cast<UMaterialInstanceDynamic>(Brush->GetResourceObject()):nullptr;
    UTexture* Texture=nullptr;
    if(!MID||!MID->GetTextureParameterValue(FMaterialParameterInfo(TEXT("Preview")),Texture))return false;
    auto* Target=Cast<UTextureRenderTarget2D>(Texture);
    if(!Target)return false;
    const int32 W=Target->SizeX,H=Target->SizeY;
    auto* Resource=Target->GameThread_GetRenderTargetResource();
    TArray<FFloat16Color> Raw;
    if(!Resource||W<1||H<1||!Resource->ReadFloat16Pixels(Raw,FReadSurfaceDataFlags(RCM_MinMax))||Raw.Num()!=W*H)
        return false;
    const auto Luma=[](const FLinearColor& C){return .2126f*C.R+.7152f*C.G+.0722f*C.B;};
    TArray<FColor> Pixels;
    Pixels.SetNumZeroed(Raw.Num());
    int32 Covered=0;
    for(int32 Y=0;Y<H;++Y)for(int32 X=0;X<W;++X)
    {
        const int32 I=Y*W+X;
        const FLinearColor Center=Raw[I].GetFloats();
        const FLinearColor Paint=CRMenuThumbTone(Center);
        if(Paint.A<.001f)continue;
        ++Covered;
        const float L=Luma(Paint);
        float AlphaEdge=0.f,ContrastEdge=0.f;
        // Four bilinear taps at +/- 0.75 pixels, as in the actual preview brush.
        for(int32 J:{X+1<W?I+1:I,X>0?I-1:I,Y+1<H?I+W:I,Y>0?I-W:I})
        {
            const FLinearColor N=CRMenuThumbTone(Center*.25f+Raw[J].GetFloats()*.75f);
            AlphaEdge=FMath::Max(AlphaEdge,Paint.A-N.A);
            const float NL=Luma(N);
            const float Contrast=FMath::Abs(L-NL)/FMath::Max3(.16f,L,NL);
            ContrastEdge=FMath::Max(ContrastEdge,Contrast*FMath::SmoothStep(.5f,.95f,N.A));
        }
        const float Contour=FMath::Max(FMath::SmoothStep(.08f,.55f,AlphaEdge),
            .28f*FMath::SmoothStep(.38f,.82f,ContrastEdge));
        FLinearColor Color=Paint*(1.f-.60f*Contour);
        Color.A=Paint.A;
        Pixels[I]=Color.ToFColorSRGB();
    }
    if(!Covered)return false;
    TArray64<uint8> PNG;
    FImageUtils::PNGCompressImageArray(W,H,TArrayView64<const FColor>(Pixels.GetData(),Pixels.Num()),PNG);
    const int32 Kind=int32(CRMovingFleet::ActiveModels[Index].Kind);
    const FString File=Output/FString::Printf(TEXT("thumbnail-%02d.png"),Kind);
    if(PNG.IsEmpty()||!FFileHelper::SaveArrayToFile(PNG,*File))return false;
    UE_LOG(LogTemp,Display,TEXT("CR_MENU_THUMBNAIL kind=%d width=%d height=%d covered=%d"),Kind,W,H,Covered);
    return true;
}
}
#endif

void CRFleetGlassQA(ACRCharacterPreview*,int32,TFunctionRef<void(int32)>,TFunctionRef<void()>);

// Optional end-to-end timing of the normal garage UI, using actual rendered readiness.
void CRVehicleMenuPerformanceQA(ACRCharacterPreview* Preview,int32 Selected,
    TFunctionRef<void(int32)> Choose,TFunctionRef<void()> Open)
{
#if !UE_BUILD_SHIPPING
    CRFleetGlassQA(Preview,Selected,Choose,Open);
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRVehicleMenuPerf")))return;
    static int32 Phase=0,Index=0,Pass=0,Saved=0,FrameCount=0,Hitches=0;
    static double Started=0,Requested=0,Next=0,PreviousFrame=0,MaxFrame=0,MaxCall=0,FirstHero=0;
    static TArray<double> Latencies[2];
    static FString Output,Entries;
    const double Now=FPlatformTime::Seconds();
    const auto Finish=[&](bool Success,const TCHAR* Reason)
    {
        double Average[2]={0,0},Maximum[2]={0,0};
        for(int32 P=0;P<2;++P){for(double T:Latencies[P]){Average[P]+=T;Maximum[P]=FMath::Max(Maximum[P],T);}Average[P]/=FMath::Max(1,Latencies[P].Num());}
        const FString Report=FString::Printf(TEXT("{\"passed\":%s,\"first_hero_ms\":%.3f,\"first_visit_average_ms\":%.3f,\"first_visit_max_ms\":%.3f,\"cached_average_ms\":%.3f,\"cached_max_ms\":%.3f,\"max_click_ms\":%.3f,\"max_frame_ms\":%.3f,\"hitches_over_100ms\":%d,\"frames\":%d,\"thumbnail_count\":%d,\"selections\":[%s]}\n"),
            Success?TEXT("true"):TEXT("false"),FirstHero,Average[0],Maximum[0],Average[1],Maximum[1],MaxCall*1000,MaxFrame*1000,Hitches,FrameCount,Preview?Preview->VehicleThumbnailCount():0,*Entries);
        FFileHelper::SaveStringToFile(Report,*(Output/TEXT("vehicle-loading.json")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        UE_LOG(LogTemp,Display,TEXT("CR_GARAGE_PERF_%s first_hero_ms=%.3f first_visit_max_ms=%.3f cached_max_ms=%.3f click_max_ms=%.3f %s"),
            Success?TEXT("OK"):TEXT("FAILED"),FirstHero,Maximum[0],Maximum[1],MaxCall*1000,Reason);
        Choose(Saved);Phase=99;FPlatformMisc::RequestExitWithStatus(false,Success?0:1);
    };
    if(Phase==99)return;
    if(!Started)
    {
        Started=Requested=PreviousFrame=Now;Saved=Selected;
        if(!FParse::Value(FCommandLine::Get(),TEXT("CRVehicleMenuPerfOutput="),Output))Output=FPaths::ProjectSavedDir()/TEXT("QA/GarageLoading");
        IFileManager::Get().MakeDirectory(*Output,true);Open();Phase=1;return;
    }
    if(Now-Started>120.){Finish(false,TEXT("Timeout"));return;}
    if(Phase<5)
    {
        const double Frame=Now-PreviousFrame;MaxFrame=FMath::Max(MaxFrame,Frame);++FrameCount;Hitches+=Frame>.1;
    }
    PreviousFrame=Now;
    if(!Preview||Now<Next)return;
    if(Phase==1&&Preview->VehicleReady())
    {
        FirstHero=(Now-Requested)*1000;Phase=2;Next=Now+.1;return;
    }
    if(Phase==2)
    {
        Requested=FPlatformTime::Seconds();Choose(int32(CRMovingFleet::ActiveModels[Index].Kind));
        MaxCall=FMath::Max(MaxCall,FPlatformTime::Seconds()-Requested);Phase=3;return;
    }
    if(Phase==3&&Preview->VehicleReady())
    {
        const int32 Expected=int32(CRMovingFleet::ActiveModels[Index].Kind);
        if(Preview->DisplayedVehicleKind()!=Expected){Finish(false,TEXT("Stale selected vehicle"));return;}
        const double Latency=(Now-Requested)*1000;Latencies[Pass].Add(Latency);
        if(!Entries.IsEmpty())Entries+=TEXT(",");
        Entries+=FString::Printf(TEXT("{\"pass\":%d,\"kind\":%d,\"ms\":%.3f}"),Pass,Expected,Latency);
        UE_LOG(LogTemp,Display,TEXT("CR_GARAGE_PERF_SELECTION pass=%d kind=%d latency_ms=%.3f"),Pass,Expected,Latency);
        if(++Index==UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)){Index=0;if(++Pass==2){Phase=4;return;}}
        Phase=2;Next=Now+.06;return;
    }
    if(Phase==4&&Preview->VehicleThumbnailCount()==UE_ARRAY_COUNT(CRMovingFleet::ActiveModels))
    {
        for(int32 I=0;I<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);++I)
            if(!Preview->VehicleThumbnailReady(I)){Finish(false,TEXT("Missing thumbnail cache entry"));return;}
        // Rapid competing clicks must leave the most recent car visible.
        Choose(int32(CRMovingFleet::ActiveModels[0].Kind));
        Choose(int32(CRMovingFleet::ActiveModels[5].Kind));
        Choose(int32(CRMovingFleet::ActiveModels[UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)-1].Kind));
        Phase=41;return;
    }
    if(Phase==41&&Preview->VehicleReady())
    {
        if(Preview->DisplayedVehicleKind()!=int32(CRMovingFleet::ActiveModels[UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)-1].Kind))
        {Finish(false,TEXT("Rapid selection displayed an older request"));return;}
        FScreenshotRequest::RequestScreenshot(Output/TEXT("garage-final.png"),true,false);Phase=5;Next=Now+1.;return;
    }
    if(Phase==5)
    {
        // All timing samples and the final UI screenshot precede the blocking
        // readback. Finish on this tick so PNG writes cannot affect the timer.
        if(FParse::Param(FCommandLine::Get(),TEXT("CRDumpThumbnails")))
        {
            for(int32 I=0;I<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);++I)
            {
                if(!Preview->VehicleThumbnailReady(I)||!CRDumpMenuThumb(*Preview,I,Output))
                {
                    UE_LOG(LogTemp,Error,TEXT("CR_MENU_THUMBNAIL_FAILED kind=%d"),int32(CRMovingFleet::ActiveModels[I].Kind));
                    Finish(false,TEXT("Thumbnail export failed"));return;
                }
            }
            UE_LOG(LogTemp,Display,TEXT("CR_MENU_THUMBNAILS_OK count=%d"),int32(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)));
        }
        Finish(MaxCall<.25,TEXT("Both passes and all 19 cached thumbnails verified"));
    }
#endif
}
