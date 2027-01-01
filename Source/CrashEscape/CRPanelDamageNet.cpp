#include "CRGame.h"
#include "CRPanelDebris.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

void CRPanelDamageNet(UWorld* W)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRPanelDamageNet")))return;
    auto* S=W->GetGameState<ACRGameState>();if(!S)return;const float Now=W->GetTimeSeconds();
    if(W->GetNetMode()!=NM_Client)
    {
        static TWeakObjectPtr<ACRVehicle> C;static float At=0;static int Stage=0;
        if(!C.IsValid())
        {
            int Players=0;for(TActorIterator<ACRDriver> It(W);It;++It)Players+=It->IsPlayerControlled();if(Players<2||Now<10)return;
            FActorSpawnParameters P;P.Name=TEXT("PanelNetVehicle");P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            C=W->SpawnActor<ACRVehicle>(FVector(0,-2600,110),FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind::Jumper);C->ParkOnGround();C->bAlwaysRelevant=true;At=Now;S->EndTime=Now+500;
        }
        auto Hit=[&](FVector P){C->Damage(22,C->GetActorTransform().TransformPosition(P));};
        if(Stage==0&&Now-At>5){Hit(FVector(200,0,44));Hit(FVector(200,0,44));Hit(FVector(120,120,0));Stage=1;}
        if(Stage==1&&Now-At>14){Hit(FVector(200,0,44));Stage=2;UE_LOG(LogTemp,Display,TEXT("CR_PANEL_NET_DETACHED"));}
        if(Stage==2&&Now-At>39){C->RepairAtGarage();UE_LOG(LogTemp,Display,TEXT("CR_PANEL_NET_REPAIRED pos=%s wear=%d mask=%u"),*C->GetActorLocation().ToString(),C->PanelWear[0],C->DetachedModules);Stage=3;}
        if(Stage==3&&Now-At>47){UE_LOG(LogTemp,Display,TEXT("CR_PANEL_NET_SERVER_OK"));FPlatformMisc::RequestExitWithStatus(false,0);Stage=4;}
    }
    else
    {
        static bool Loose=false,Detached=false,Piece=false,Repaired=false,Corner=false;
        static TWeakObjectPtr<ACRVehicle> Tracked;
        const bool Late=FParse::Param(FCommandLine::Get(),TEXT("CRPanelLate"));
        // Dynamically spawned actor names are not stable identities across connections.
        for(TActorIterator<ACRVehicle> It(W);It;++It)if(It->HasJumpKartModel()&&It->PanelWear.Num()==11&&(*It==Tracked.Get()||(!Tracked.IsValid()&&(It->PanelWear[0]>0||FVector::DistSquared2D(It->GetActorLocation(),FVector(0,-2600,0))<FMath::Square(300.f)))))
        {
            Tracked=*It;
            Loose|=It->PanelWear[0]>=40&&It->PanelWear[0]<85&&It->JumpKartParts[10]->IsVisible();
            Detached|=It->PanelWear[0]>=85&&(It->DetachedModules&(1u<<10))&&!It->JumpKartParts[10]->IsVisible();
            Corner|=It->SuspensionDamage(0)>0&&It->SuspensionDamage(2)==0;
            Repaired|=Detached&&It->PanelWear[0]==0&&It->DetachedModules==0&&It->JumpKartParts[10]->IsVisible()&&It->SuspensionDamage(0)==0;
        }
        for(TActorIterator<ACRPanelDebris> It(W);It;++It)Piece|=It->ModuleIndex==10&&It->Mesh->GetStaticMesh()!=nullptr;
        static uint8 LastMask=0;const uint8 Mask=uint8(Loose)|(uint8(Detached)<<1)|(uint8(Piece)<<2)|(uint8(Repaired)<<3)|(uint8(Corner)<<4);
        if(Mask!=LastMask){UE_LOG(LogTemp,Display,TEXT("CR_PANEL_NET_SEEN mask=%d late=%d"),Mask,Late);LastMask=Mask;}
        // Temporary scrap may already have expired when a late player finishes loading.
        if((Loose||Late)&&Detached&&(Piece||Late)&&Repaired&&Corner){UE_LOG(LogTemp,Display,TEXT("CR_PANEL_NET_CLIENT_OK late=%d loose=%d detached=1 debris=%d corner=1 repaired=1"),Late,Loose,Piece);FPlatformMisc::RequestExitWithStatus(false,0);}
    }
    if(Now>140){UE_LOG(LogTemp,Error,TEXT("CR_PANEL_NET_FAILED mode=%d"),int(W->GetNetMode()));FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
