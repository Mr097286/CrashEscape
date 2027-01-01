#include "CRCharacters.h"
#include "CRMovingFleetData.h"
#include "CRVehicleStyles.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ImageUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "UnrealClient.h"

// Opt-in native garage audit: original and preview paint share the real lighting,
// camera, component custom data and asynchronous material application path.
void CRFleetGlassQA(ACRCharacterPreview* Preview,int32 Selected,
    TFunctionRef<void(int32)> Choose,TFunctionRef<void()> Open)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRFleetGlassQA")))return;
    struct FProbe{int32 Kind;FString Name;FVector Center,Normal;};
    static TArray<FProbe> Probes;
    static int32 FirstIndex=0,Phase=0,Car=0,StylePass=0,View=0,Saved=0,Shots=0,Visible=0,Blue=0;
    static FString Output,Rows=TEXT("kind,style,view,pane,u,v,r,g,b,blue,camera_x,camera_y,camera_z,point_x,point_y,point_z,control\n");
    static double Started=0,Next=0;
    static bool Failed=false;
    static constexpr float Angles[]={0,180,90,270};
    static constexpr const TCHAR* Names[]={TEXT("front"),TEXT("rear"),TEXT("left"),TEXT("right")};
    if(Phase==99)return;
    if(Phase==0){FParse::Value(FCommandLine::Get(),TEXT("CRGlassFirstIndex="),FirstIndex);Car=FirstIndex=FMath::Clamp(FirstIndex,0,int32(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels))-1);}
    if(!Preview||Preview->GetWorld()->GetTimeSeconds()<3)return;
    const double Now=FPlatformTime::Seconds();
    const int32 Kind=int32(CRMovingFleet::ActiveModels[Car].Kind);
    const bool Styles=FParse::Param(FCommandLine::Get(),TEXT("CRGlassStyles"))&&CRVehicleStyles::Supports(Kind);
    const int32 Style=StylePass==0?0:StylePass==1?1:CRVehicleStyles::CountFor(Kind)-1;
    const auto Finish=[&]()
    {
        FFileHelper::SaveStringToFile(Rows,*(Output/TEXT("window-samples.csv")));
        FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"passed\":%s,\"cars\":%d,\"shots\":%d,\"visible_window_probes\":%d,\"blue_window_probes\":%d}\n"),Failed?TEXT("false"):TEXT("true"),(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)-FirstIndex),Shots,Visible,Blue),*(Output/TEXT("glass-qa.json")));
        UE_LOG(LogTemp,Display,TEXT("CR_GLASS_QA_FINISHED passed=%d shots=%d windows=%d blue=%d"),!Failed,Shots,Visible,Blue);
        Choose(Saved);Phase=99;FPlatformMisc::RequestExitWithStatus(false,Failed?1:0);
    };
    if(Phase==0)
    {
        Started=Now;Saved=Selected;FParse::Value(FCommandLine::Get(),TEXT("CRGlassOutput="),Output);
        if(Output.IsEmpty())Output=FPaths::ProjectSavedDir()/TEXT("QA/FleetGlass");
        IFileManager::Get().MakeDirectory(*Output,true);
        FString File,Text;FParse::Value(FCommandLine::Get(),TEXT("CRGlassProbes="),File);
        if(FFileHelper::LoadFileToString(Text,*File))
        {
            TArray<FString> Lines;Text.ParseIntoArrayLines(Lines);
            for(const FString& Line:Lines)
            {
                TArray<FString> C;Line.ParseIntoArray(C,TEXT(","));if(C.Num()!=8||!C[0].IsNumeric())continue;
                Probes.Add({FCString::Atoi(*C[0]),C[1],FVector(FCString::Atod(*C[2]),FCString::Atod(*C[3]),FCString::Atod(*C[4])),FVector(FCString::Atod(*C[5]),FCString::Atod(*C[6]),FCString::Atod(*C[7]))});
            }
        }
        Open();if(auto* PC=Preview->GetWorld()->GetFirstPlayerController())PC->ConsoleCommand(TEXT("DisableAllScreenMessages"));Choose(Kind);Phase=1;return;
    }
    if(Now-Started>420){Failed=true;Finish();return;}
    if(Phase==4){if(Now>=Next&&!FScreenshotRequest::IsScreenshotRequested())Finish();return;}
    if(Now<Next||FScreenshotRequest::IsScreenshotRequested())return;
    if(Phase==1)
    {
        if(!Preview->VehicleReady())return;
        if(FParse::Param(FCommandLine::Get(),TEXT("CRGlassWaitThumbnails"))&&Preview->VehicleThumbnailCount()!=UE_ARRAY_COUNT(CRMovingFleet::ActiveModels))return;
        Preview->SetVehicleStyle(Style);Phase=2;return;
    }
    if(Phase==2)
    {
        if(!Preview->VehicleStyleReady())return;
        Preview->RotateVehicle(Angles[View]-Preview->VehicleYaw());
        auto* PreviewMaterial=Cast<UMaterialInstanceDynamic>(Preview->GetBrush()->GetResourceObject());
        if(PreviewMaterial&&FParse::Param(FCommandLine::Get(),TEXT("CRGlassRawUI")))
            PreviewMaterial->SetVectorParameterValue(TEXT("TexelSize"),FLinearColor(0,0,1920,1080));
        TInlineComponentArray<USceneCaptureComponent2D*> Views(Preview);
        for(auto* Capture:Views)if(Capture->TextureTarget&&Capture->TextureTarget->SizeX==1920)
        {
            if(FParse::Param(FCommandLine::Get(),TEXT("CRGlassBaseColor")))Capture->CaptureSource=ESceneCaptureSource::SCS_BaseColor;
            if(FParse::Param(FCommandLine::Get(),TEXT("CRGlassNoShadows")))Capture->ShowFlags.SetDynamicShadows(false);
            Capture->bCameraCutThisFrame=true;Capture->CaptureSceneDeferred();
        }
        Next=Now+.35;Phase=3;return;
    }
    if(Phase!=3)return;
    const FString Stem=FString::Printf(TEXT("car-%02d-kind-%02d-style-%02d-%s"),Car,Kind,Style,Names[View]);
    FScreenshotRequest::RequestScreenshot(Output/(Stem+TEXT(".png")),true,false);
    auto* Material=Cast<UMaterialInstanceDynamic>(Preview->GetBrush()->GetResourceObject());
    UTexture* Texture=nullptr;if(Material)Material->GetTextureParameterValue(FMaterialParameterInfo(TEXT("Preview")),Texture);
    auto* Target=Cast<UTextureRenderTarget2D>(Texture);USceneCaptureComponent2D* Capture=nullptr;
    TInlineComponentArray<USceneCaptureComponent2D*> Captures(Preview);
    for(auto* C:Captures)if(C->TextureTarget==Target)Capture=C;
    TArray<FFloat16Color> Pixels;
    if(Target&&Capture&&!Preview->GetVehiclePieces().IsEmpty()&&Target->GameThread_GetRenderTargetResource()->ReadFloat16Pixels(Pixels,FReadSurfaceDataFlags(RCM_MinMax)))
    {
        auto* Body=Preview->GetVehiclePieces()[0].Get();
        const FTransform Transform=Body->GetComponentTransform(),Camera=Capture->GetComponentTransform();
        const double Tan=FMath::Tan(FMath::DegreesToRadians(Capture->FOVAngle*.5));
        const double Aspect=double(Target->SizeX)/Target->SizeY;
        for(const auto& Probe:Probes)if(Probe.Kind==Kind)
        {
            const FVector World=Transform.TransformPosition(Probe.Center);
            const FVector Normal=Transform.TransformVectorNoScale(Probe.Normal).GetSafeNormal();
            if(FVector::DotProduct(Normal,(Camera.GetLocation()-World).GetSafeNormal())<.45)continue;
            const FVector P=Camera.InverseTransformPosition(World);if(P.X<=1)continue;
            const double U=.5+P.Y/(2*P.X*Tan),V=.5-P.Z*Aspect/(2*P.X*Tan);
            const int32 X=FMath::RoundToInt(U*Target->SizeX),Y=FMath::RoundToInt(V*Target->SizeY);
            if(X<2||Y<2||X>=Target->SizeX-2||Y>=Target->SizeY-2)continue;
            FLinearColor Mean=FLinearColor::Black;
            for(int32 DY=-1;DY<=1;++DY)for(int32 DX=-1;DX<=1;++DX)Mean+=Pixels[(Y+DY)*Target->SizeX+X+DX].GetFloats()/9.f;
            const bool IsBlue=Mean.B>Mean.R*1.3f+.003f&&Mean.G>Mean.R*1.10f+.002f;
            ++Visible;Blue+=IsBlue;
            const FVector LocalCamera=Transform.InverseTransformPosition(Camera.GetLocation());
            const bool Control=Probe.Name.StartsWith(TEXT("paint"));
            Rows+=FString::Printf(TEXT("%d,%d,%s,%s,%.5f,%.5f,%.6f,%.6f,%.6f,%d,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%d\n"),Kind,Style,Names[View],*Probe.Name,U,V,Mean.R,Mean.G,Mean.B,IsBlue,LocalCamera.X,LocalCamera.Y,LocalCamera.Z,Probe.Center.X,Probe.Center.Y,Probe.Center.Z,Control);
            const bool Mirage=Kind==int32(ECRVehicleKind::MirageCar);
            const float Highest=FMath::Max3(Mean.R,Mean.G,Mean.B),Lowest=FMath::Min3(Mean.R,Mean.G,Mean.B);
            const bool DarkTint=Highest<.14f&&Lowest>=Highest*.45f;
            if(!Control&&!(Mirage?DarkTint:IsBlue)&&FParse::Param(FCommandLine::Get(),TEXT("CRGlassExpectBlue")))
            {Failed=true;UE_LOG(LogTemp,Error,TEXT("CR_GLASS_WRONG_COLOR kind=%d style=%d pane=%s rgb=%.3f,%.3f,%.3f"),Kind,Style,*Probe.Name,Mean.R,Mean.G,Mean.B);}
        }
    }
    ++Shots;UE_LOG(LogTemp,Display,TEXT("CR_GLASS_CAPTURE %s"),*Stem);
    if(++View<UE_ARRAY_COUNT(Angles)){Phase=2;return;}
    View=0;
    if(Styles&&++StylePass<3){Phase=1;return;}
    StylePass=0;
    if(++Car<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)){Choose(int32(CRMovingFleet::ActiveModels[Car].Kind));Phase=1;return;}
    Phase=4;Next=Now+.2;
#endif
}