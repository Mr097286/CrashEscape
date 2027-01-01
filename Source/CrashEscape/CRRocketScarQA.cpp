#include "CRRocketScar.h"
#include "CRGame.h"
#include "CRDrivingSurface.h"
#include "CRBowl.h"
#include "CRScenery.h"
#include "Camera/CameraActor.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
void CRRocketScarNetQA(ACRController* PC);
void CRRocketScarQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    CRRocketScarNetQA(PC);
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRRocketScarQA")))return;
    auto* W=PC->GetWorld();const float Now=W->GetTimeSeconds();static int Stage=0,Index=0;static float At=0;static FHitResult Target;static TWeakObjectPtr<ACameraActor> View;
    auto Fail=[&](const TCHAR* Message){UE_LOG(LogTemp,Error,TEXT("CR_ROCKET_SCAR_QA_FAILED %s index=%d"),Message,Index);FPlatformMisc::RequestExitWithStatus(false,1);};
    auto Trace=[&](FVector Start,FVector End){FHitResult H;W->LineTraceSingleByObjectType(H,Start,End,FCollisionObjectQueryParams(ECC_WorldStatic));return H;};
    if(Stage==0&&Now>4)
    {
        for(TActorIterator<ACRDriver> It(W);It;++It)if(It->bBot)It->SetActorTickEnabled(false);
        if(auto* S=W->GetGameState<ACRGameState>())S->EndTime=Now+500;
        View=W->SpawnActor<ACameraActor>();PC->SetViewTarget(View.Get());Stage=1;
    }
    if(Stage==1)
    {
        if(Index==0)Target=Trace(FVector(-2400,-1200,1300),FVector(-2400,-1200,-300));
        if(Index==1)
        {
            bool Found=false;
            for(int Y=-7000;Y<7000&&!Found;Y+=250)
            {
                auto H=Trace(FVector(-1800,Y,2200),FVector(-1800,Y,-200));
                if(H.bBlockingHit&&(H.GetActor()->IsA<ACRBowl>()||H.GetActor()->IsA<ACRScenery>())&&ACRBowl::BoundaryDistance(H.ImpactPoint)<-700&&H.ImpactNormal.Z>.75&&CRSurface::At(H)==CRSurface::Asphalt){Target=H;Found=true;}
            }
            if(!Found){Fail(TEXT("asphalt target"));return;}
        }
        if(Index>=2)
        {
            auto* Pad=W->SpawnActor<AStaticMeshActor>();auto* Mesh=Pad->GetStaticMeshComponent();Mesh->SetMobility(EComponentMobility::Movable);Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));Mesh->SetCollisionProfileName(TEXT("BlockAll"));Mesh->SetCollisionObjectType(ECC_WorldStatic);
            auto* M=UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype")),Mesh);M->SetVectorParameterValue(TEXT("Color"),FLinearColor(.30,.32,.34));Mesh->SetMaterial(0,M);
            const FVector Pos(-500+Index*1100,-1200,Index==2?420:400);Pad->SetActorLocationAndRotation(Pos,Index==2?FRotator(24,0,0):FRotator::ZeroRotator);Pad->SetActorScale3D(Index==2?FVector(10,8,.6):FVector(.6,8,8));
            Target=Index==2?Trace(Pos+FVector(0,0,700),Pos-FVector(0,0,700)):Trace(Pos-FVector(500,0,0),Pos+FVector(500,0,0));
        }
        if(!Target.bBlockingHit){Fail(TEXT("surface trace"));return;}
        FVector Across=FVector::VectorPlaneProject(FVector(1,-1,0),Target.ImpactNormal).GetSafeNormal();const FVector Offset=Target.ImpactNormal*570+Across*600;
        View->SetActorLocationAndRotation(Target.ImpactPoint+Offset,(-Offset).Rotation());
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* R=W->SpawnActor<ACRRocket>(Target.ImpactPoint+Target.ImpactNormal*500,(-Target.ImpactNormal).Rotation(),P);R->Movement->Velocity=-Target.ImpactNormal*4200;
        Stage=2;At=Now;
    }
    if(Stage==2&&Now-At>6)
    {
        ACRRocketScar* Found=nullptr;for(TActorIterator<ACRRocketScar> It(W);It;++It)if(FVector::Dist(It->GetActorLocation(),Target.ImpactPoint)<100)Found=*It;
        if(!Found){Fail(TEXT("actual rocket produced no scar"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_ROCKET_SCAR_QA_HIT index=%d surface=%d normal=%s depth=%.1f"),Index,Found->Surface,*Target.ImpactNormal.ToString(),Found->Depth);
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/BombRocket-2026-10-12"),FString::Printf(TEXT("scar-%d.png"),Index)),false,false);Stage=3;At=Now;
    }
    if(Stage==3&&Now-At>.5)
    {
        ++Index;if(Index==4){UE_LOG(LogTemp,Display,TEXT("CR_ROCKET_SCAR_QA_OK actual_impacts=4 dirt_asphalt_slope_wall=1"));FPlatformMisc::RequestExitWithStatus(false,0);Stage=4;}else Stage=1;
    }
    if(Now>40)Fail(TEXT("timeout"));
#endif
}

void CRRocketScarNetQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRRocketScarNetQA")))return;
    auto* W=PC->GetWorld();const float Now=W->GetTimeSeconds();static int Stage=0;static float At=0;static TWeakObjectPtr<ACRRocketScar> Scar;
    auto Find=[&]()->ACRRocketScar*{for(TActorIterator<ACRRocketScar> It(W);It;++It)if(!It->IsActorBeingDestroyed())return *It;return nullptr;};
    if(PC->HasAuthority())
    {
        if(Stage==0&&Now>8)
        {
            int Players=0;for(TActorIterator<ACRDriver> It(W);It;++It)if(It->IsPlayerControlled())++Players;if(Players<2)return;
            FHitResult H;W->LineTraceSingleByObjectType(H,FVector(-3500,-2200,1800),FVector(-3500,-2200,-300),FCollisionObjectQueryParams(ECC_WorldStatic));
            if(!H.bBlockingHit){UE_LOG(LogTemp,Error,TEXT("CR_SCAR_NET_GROUND_FAILED"));FPlatformMisc::RequestExitWithStatus(false,1);return;}
            auto* R=W->SpawnActor<ACRRocket>(H.ImpactPoint+H.ImpactNormal*500,(-H.ImpactNormal).Rotation());R->Movement->Velocity=-H.ImpactNormal*4200;Stage=1;At=Now;
        }
        if(Stage==1&&Find()){Scar=Find();Stage=2;At=Now;UE_LOG(LogTemp,Display,TEXT("CR_SCAR_NET_SERVER_SPAWN surface=%d"),Scar->Surface);}
        if(Stage==2&&Now-At>5){Scar->SetLifeSpan(.4f);Stage=3;At=Now;}
        if(Stage==3&&Now-At>1&&!Find()){Stage=4;UE_LOG(LogTemp,Display,TEXT("CR_SCAR_NET_SERVER_OK impact=1 cleanup=1"));}
    }
    else
    {
        if(Stage==0&&Find())
        {
            Scar=Find();
            if(Scar->Surface==1&&Scar->Radius==145&&Scar->BornAt>0&&Scar->Mark->GetDecalMaterial()&&Scar->Mark->DecalSize.Y==145)
            {Stage=1;At=Now;UE_LOG(LogTemp,Display,TEXT("CR_SCAR_NET_CLIENT_VISIBLE replicated_style=1 material=1 size=1"));}
        }
        if(Stage==1&&!Scar.IsValid()){Stage=2;UE_LOG(LogTemp,Display,TEXT("CR_SCAR_NET_CLIENT_OK cleanup=1"));}
    }
    if(Now>55&&Stage!=(PC->HasAuthority()?4:2)){UE_LOG(LogTemp,Error,TEXT("CR_SCAR_NET_TIMEOUT stage=%d"),Stage);FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
