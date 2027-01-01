#include "CRGame.h"
#include "CRMeteorEvent.h"
#include "CRFinalZone.h"
#include "CRBossEncounter.h"
#include "CRPickups.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "EngineUtils.h"
#include "Widgets/Text/STextBlock.h"
#include "Layout/Children.h"

namespace
{
void CollectText(const TSharedRef<SWidget>& W,FString& All,bool& BossBar)
{
    if(!W->GetVisibility().IsVisible())return;
    BossBar|=W->GetTag()==FName(TEXT("CRBossHealth"));
    if(W->GetTypeAsString()==TEXT("STextBlock"))
    {
        const FString T=StaticCastSharedRef<STextBlock>(W)->GetText().ToString();All+=T+TEXT("\n");
        if(T.StartsWith(TEXT("ФИНАЛ ·"))||T.StartsWith(TEXT("ОПАСНО ·"))||T.StartsWith(TEXT("Получено:")))
        {
            const auto Size=W->GetCachedGeometry().GetLocalSize();
            checkf(Size.X>=600&&Size.Y<80,TEXT("HUD notice is squeezed: %s size=%s"),*T,*Size.ToString());
        }
    }
    auto* C=W->GetChildren();for(int I=0;I<C->Num();++I)CollectText(C->GetChildAt(I),All,BossBar);
}
}
void CRMatchClarityVisuals(ACRController* PC,TSharedPtr<SWidget> HUD)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRMatchClarityVisuals"))||!HUD)return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());auto* S=W->GetGameState<ACRGameState>();if(!D||!S)return;
    static int Stage=0;static float At=0;static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACRMeteorBoss> Boss;static TWeakObjectPtr<ACameraActor> View;
    const float Now=W->GetTimeSeconds();
    auto Shot=[&](const TCHAR* Name){int X,Y;PC->GetViewportSize(X,Y);FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),FString::Printf(TEXT("clarity-%dx%d-%s.png"),X,Y,Name)),true,false);};
    auto Require=[&](const TCHAR* Part)
    {
        FString Text;bool BossBar=false;CollectText(HUD.ToSharedRef(),Text,BossBar);
        checkf(Text.Contains(Part),TEXT("Missing HUD text %s: %s"),Part,*Text);
    };
    auto RequireBossBar=[&]()
    {
        FString Text;bool BossBar=false;CollectText(HUD.ToSharedRef(),Text,BossBar);
        checkf(BossBar&&Text.Contains(TEXT("БОСС"))&&!Text.Contains(TEXT("/ 320"))&&!Text.Contains(TEXT(" HP")),
            TEXT("Boss health bar missing or still has numeric HP: %s"),*Text);
    };
    if(Stage==0&&Now>8)
    {
        S->EndTime=Now+1000;FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        if(D->Vehicle)D->ExitVehicle(false);
        Car=W->SpawnActor<ACRVehicle>(FVector(0,-900,150),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Muscle);Car->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,-280,50));check(D->Enter(Car.Get()));Car->Collision->SetSimulatePhysics(false);Car->SetActorTickEnabled(false);D->HeldAbility=ECRPickupKind::Shield;
        Boss=W->SpawnActor<ACRMeteorBoss>(FVector(700,-400,240),FRotator(0,180,0),P);Boss->RiseFloor=FVector(700,-400,0);Boss->RiseStartedAt=Now-5;Boss->Tick(0);Boss->SetActorTickEnabled(false);Boss->GetCharacterMovement()->DisableMovement();
        View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(65);View->GetCameraComponent()->SetConstraintAspectRatio(false);
        Stage=1;At=Now;
    }
    if(Car.IsValid()&&View.IsValid())
    {const FVector Focus=Car->GetActorLocation()+FVector(300,0,100),Offset(-1350,-750,650);View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());PC->SetViewTarget(View.Get());}
    if(Stage==1&&Now-At>2){RequireBossBar();Shot(TEXT("boss-full"));Stage=2;At=Now;}
    if(Stage==2&&Now-At>.5f){Boss->ProtectedUntil=0;Boss->BossAction=0;Boss->Hurt(100,TEXT("QA"));Stage=3;At=Now;}
    if(Stage==3&&Now-At>.5f){RequireBossBar();Shot(TEXT("boss-hit"));Stage=4;At=Now;}
    if(Stage==4&&Now-At>.5f)
    {
        S->bOvertime=true;S->FinalZoneStartedAt=Now;S->EndTime=Now+60;
        D->PickupNotice=TEXT("Получено: Ускорение · Q — использовать");D->PickupNoticeUntil=Now+20;
        W->SpawnActor<ACRFinalZone>();Stage=5;At=Now;
    }
    if(Stage==5&&Now-At>.7f){Require(TEXT("СУЖЕНИЕ ЧЕРЕЗ"));Require(TEXT("Получено:"));Shot(TEXT("final-warning"));Stage=6;At=Now;}
    if(Stage==6&&Now-At>.5f){S->FinalZoneStartedAt=Now-51;Car->SetActorLocation(FVector(4200,-400,150));Stage=7;At=Now;}
    if(Stage==7&&Now-At>.7f){Require(TEXT("ВЫ ВНЕ КРУГА"));Require(TEXT("Получено:"));Shot(TEXT("outside"));Stage=8;At=Now;}
    if(Stage==8&&Now-At>.5f){S->bOvertime=false;Boss->ProtectedUntil=0;Boss->Hurt(1000,TEXT("QA"));Stage=9;At=Now;}
    if(Stage==9&&Now-At>.7f){Require(TEXT("БОСС ПОВЕРЖЕН"));Shot(TEXT("victory"));Stage=10;At=Now;}
    if(Stage==10&&Now-At>.5f){UE_LOG(LogTemp,Display,TEXT("CR_MATCH_CLARITY_VISUALS_OK health, damage, warning priority, readable notices, victory"));FPlatformMisc::RequestExitWithStatus(false,0);}
    if(Now>40){UE_LOG(LogTemp,Error,TEXT("CR_MATCH_CLARITY_VISUALS_FAILED stage=%d"),Stage);FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
