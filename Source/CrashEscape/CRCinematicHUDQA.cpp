#include "CRGame.h"
#include "CRCharacters.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "ShaderCompiler.h"
#include "Widgets/Text/STextBlock.h"
#include "Layout/Children.h"

namespace
{
void HUDText(const TSharedRef<SWidget>& Widget,FString& Text,TSet<FName>* VisibleTags=nullptr)
{
    if(!Widget->GetVisibility().IsVisible())return;
    if(VisibleTags&&!Widget->GetTag().IsNone())VisibleTags->Add(Widget->GetTag());
    if(Widget->GetTypeAsString()==TEXT("STextBlock"))
    {
        const FString Value=StaticCastSharedRef<STextBlock>(Widget)->GetText().ToString();Text+=Value+TEXT("\n");
        if(Value==TEXT("ЛЁТЧИК"))checkf(Widget->GetCachedGeometry().GetAbsoluteSize().Y>=13,TEXT("Player profile was scaled below a readable size"));
    }
    auto* Children=Widget->GetChildren();for(int32 I=0;I<Children->Num();++I)HUDText(Children->GetChildAt(I),Text,VisibleTags);
}
}
void CRCinematicHUDVisuals(ACRController* PC,TSharedPtr<SWidget> HUD)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRCinematicHUDVisuals"))||!HUD)return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    const float Now=W->GetTimeSeconds();static int32 Stage=0;static float At=0;
    static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACameraActor> View;
    auto Shot=[&](const TCHAR* Name){int32 X,Y;PC->GetViewportSize(X,Y);FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),FString::Printf(TEXT("hud10-%dx%d-%s.png"),X,Y,Name)),true,false);};
    auto Require=[&](const TCHAR* Value){FString Text;HUDText(HUD.ToSharedRef(),Text);checkf(Text.Contains(Value),TEXT("HUD missing '%s': %s"),Value,*Text);};
    if(Stage==0&&Now>6)
    {
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        if(D->Vehicle)D->ExitVehicle(false);D->ColorIndex=9;D->Refresh();
        Car=W->SpawnActor<ACRVehicle>(FVector(-2300,-800,100),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,-280,60));check(D->Enter(Car.Get()));D->HeldAbility=ECRPickupKind::Shield;D->AbilityReady=0;
        View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(65);View->GetCameraComponent()->SetConstraintAspectRatio(false);
        const FVector Focus=Car->GetActorLocation()+FVector(300,0,100),Offset(-1250,0,420);
        View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());PC->SetViewTarget(View.Get());
        if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();Stage=1;At=Now;
    }
    if(Stage==1&&Now-At>2){Require(TEXT("ЛЁТЧИК"));Require(TEXT("ПИКАП-МИНЁР"));Require(TEXT("ЩИТ"));Require(TEXT("КМ/Ч"));Shot(TEXT("ready"));Stage=2;At=Now;}
    if(Stage==2&&Now-At>.4f)
    {
        D->ExitVehicle(false);Car->Destroy();FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Car=W->SpawnActor<ACRVehicle>(FVector(-2300,-800,100),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Rocket);Car->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,-280,60));check(D->Enter(Car.Get()));Car->Health=43;Car->Refresh();D->HumanHealth=67;
        D->HeldAbility=ECRPickupKind::SpringTrap;D->AbilityReady=D->Time()+8;Stage=3;At=Now;
    }
    if(Stage==3&&Now-At>2){Require(TEXT("РАКЕТНЫЙ ФУРГОН"));Require(TEXT("ПРУЖИННАЯ ЛОВУШКА"));Require(TEXT("ЧЕРЕЗ"));FString Text;TSet<FName> Tags;HUDText(HUD.ToSharedRef(),Text,&Tags);check(!Text.Contains(TEXT("67 / 100"))&&!Text.Contains(TEXT("43 / 225")));check(Tags.Contains(FName(TEXT("CRDriverHealth")))&&Tags.Contains(FName(TEXT("CRVehicleHealth")))&&!Tags.Contains(FName(TEXT("CRMirageHUDPortrait"))));Shot(TEXT("cooldown"));Stage=4;At=Now;}
    if(Stage==4&&Now-At>.4f){D->ExitVehicle(false);D->HeldAbility=ECRPickupKind::None;D->AbilityReady=0;D->PickupNoticeUntil=0;Stage=5;At=Now;}
    if(Stage==5&&Now-At>1)
    {
        Require(TEXT("Движение"));
        FString Text;TSet<FName> Tags;HUDText(HUD.ToSharedRef(),Text,&Tags);
        check(Tags.Contains(FName(TEXT("CRDriverHealth")))&&!Tags.Contains(FName(TEXT("CRVehicleHealth"))));
        Shot(TEXT("on-foot"));
        D->ColorIndex=CRCharacters::MirageSelection;
        D->Refresh();
        Stage=51;At=Now;
    }
    if(Stage==51&&Now-At>.5f)
    {
        FString Text;TSet<FName> Tags;HUDText(HUD.ToSharedRef(),Text,&Tags);
        check(Text.Contains(TEXT("МИРАЖ"))&&!Text.Contains(TEXT("67 / 100")));
        check(Tags.Contains(FName(TEXT("CRMirageHUDPortrait")))&&Tags.Contains(FName(TEXT("CRDriverHealth"))));
        Shot(TEXT("mirage-portrait"));
        Stage=6;At=Now;
    }
    if(Stage==6&&Now-At>.4f)
    {
        Require(TEXT("Свободная машина"));
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,-280,60));check(D->Enter(Car.Get()));
        auto* State=W->GetGameState<ACRGameState>();State->bOvertime=true;State->EndTime=Now+45;D->PickupNoticeUntil=0;D->DamageNoticeUntil=0;
        Stage=7;At=Now;
    }
    if(Stage==7&&Now-At>1){Require(TEXT("Ремонт отключён"));Shot(TEXT("finale"));Stage=8;At=Now;}
    if(Stage==8&&Now-At>.4f){UE_LOG(LogTemp,Display,TEXT("CR_CINEMATIC_HUD_OK profile, vehicle switch, health, ready, cooldown, empty, on-foot navigation, Mirage portrait and final stage"));FPlatformMisc::RequestExitWithStatus(false,0);}
    if(Now>40){UE_LOG(LogTemp,Error,TEXT("CR_CINEMATIC_HUD_FAILED stage=%d"),Stage);FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
