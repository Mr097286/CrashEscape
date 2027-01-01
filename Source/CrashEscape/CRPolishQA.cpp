#include "CRGame.h"
#include "CRPolishFX.h"
#include "CRCombatAbilities.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

void CRPolishVisuals(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRPolishVisuals")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;const float Now=W->GetTimeSeconds();
    static int32 Stage=0;static float At=0,OriginalHealth=0;static bool Air=false;static TWeakObjectPtr<ACRVehicle> Car,Rival;static TWeakObjectPtr<ACameraActor> View;
    auto Camera=[&](FVector Focus,FVector Offset){View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());PC->SetViewTarget(View.Get());};
    auto Shot=[&](const TCHAR* Name){auto* FX=ACRPolishFX::Get(W);FVector Eye;FRotator R;PC->GetPlayerViewPoint(Eye,R);UE_LOG(LogTemp,Display,TEXT("CR_POLISH_SHOT %s particles=%d near=%d boost=%.2f eye=%s car=%s speed=%.0f"),Name,FX->ParticleCount(),ACRPolishFX::NearView(W,Car->GetActorLocation(),4500),D->BoostUntil-D->Time(),*Eye.ToString(),*Car->GetActorLocation().ToString(),Car->GetVelocity().Size());for(auto C:FX->FXLayers)UE_LOG(LogTemp,Display,TEXT("CR_POLISH_LAYER %s instances=%d alpha=%.3f visible=%d"),*C->GetName(),C->GetInstanceCount(),C->PerInstanceSMCustomData.Num()?C->PerInstanceSMCustomData[0]:-1.f,C->IsVisible());FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),Name),false,false);};
    auto Use=[&](ECRPickupKind K,FVector Aim=FVector::ZeroVector){D->HeldAbility=K;D->AbilityReady=0;D->UseAbility(Aim);UE_LOG(LogTemp,Display,TEXT("CR_POLISH_USE stage=%d kind=%d consumed=%d driver=%s rival=%s"),Stage,int32(K),D->HeldAbility==ECRPickupKind::None,*D->GetActorLocation().ToString(),Rival.IsValid()?*Rival->GetActorLocation().ToString():TEXT("none"));check(D->HeldAbility==ECRPickupKind::None);};
    auto Reset=[&](){Car->SetActorLocationAndRotation(FVector(-3500,-1000,95),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Car->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);Car->SetDriveInput(0,0);Car->ParkOnGround();};
    if(Stage==0&&Now>7)
    {
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        if(D->Vehicle)D->ExitVehicle(false);
        Car=W->SpawnActor<ACRVehicle>(FVector(-3500,-1000,95),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();
        Rival=W->SpawnActor<ACRVehicle>(FVector(-2250,-1000,95),FRotator::ZeroRotator,P);Rival->Configure(ECRVehicleKind::Rocket);Rival->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,-280,60));check(D->Enter(Car.Get()));
        View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(60);PC->ConsoleCommand(TEXT("r.SetRes 1600x1000w"));
        Camera(Car->GetActorLocation()+FVector(0,0,70),FVector(720,-850,450));ACRPolishFX::Get(W);Use(ECRPickupKind::Shield);At=Now;Stage=1;
    }
    if(Stage==1&&Now-At>1){OriginalHealth=Car->Health;Car->Damage(20,Car->GetActorLocation()+FVector(200,-150,100));check(Car->Health==OriginalHealth);At=Now;Stage=2;}
    if(Stage==2&&Now-At>.16f){Shot(TEXT("fx-shield-impact.png"));At=Now;Stage=3;}
    if(Stage==3&&Now-At>.4f){Car->ShieldUntil=0;Use(ECRPickupKind::Boost);At=Now;Stage=4;}
    if(Stage==4){Car->SetDriveInput(1,.2f);Camera(Car->GetActorLocation()+FVector(0,0,40),FVector(-900,-700,350));if(Now-At>.8f){Shot(TEXT("fx-boost-dust.png"));At=Now;Stage=5;}}
    if(Stage==5&&Now-At>.2f){Reset();D->BoostUntil=0;Rival->SetActorLocationAndRotation(FVector(-2250,-1000,95),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);Rival->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Rival->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);Rival->bCoasting=false;Rival->ParkOnGround();At=Now;Stage=6;}
    if(Stage==6&&Now-At>.5f){Use(ECRPickupKind::Magnet,Rival->GetActorLocation());Camera((Car->GetActorLocation()+Rival->GetActorLocation())*.5,FVector(200,-1400,640));At=Now;Stage=7;}
    if(Stage==7&&Now-At>.15f){Shot(TEXT("fx-magnet.png"));At=Now;Stage=8;}
    if(Stage==8&&Now-At>.7f){Rival->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);OriginalHealth=Rival->Health;Use(ECRPickupKind::Rocket,Rival->GetActorLocation()+FVector(0,0,50));At=Now;Stage=9;}
    if(Stage==9&&Now-At>.045f){Shot(TEXT("fx-rocket-flight.png"));Stage=10;}
    if(Stage==10&&Rival->Health<OriginalHealth){At=Now;Stage=11;}
    if(Stage==11&&Now-At>.11f){Shot(TEXT("fx-rocket-explosion.png"));At=Now;Stage=12;}
    if(Stage==12&&Now-At>1.6f){Use(ECRPickupKind::Mine);At=Now;Stage=13;}
    if(Stage==13&&Now-At>1.2f){for(TActorIterator<ACRMine> It(W);It;++It)Camera(It->GetActorLocation(),FVector(260,-370,260));Shot(TEXT("fx-mine-ready.png"));At=Now;Stage=14;}
    if(Stage==14&&Now-At>.5f){Car->SetActorLocation(Car->GetActorLocation()+FVector(0,650,1000),false,nullptr,ETeleportType::TeleportPhysics);Car->Collision->SetPhysicsLinearVelocity(FVector(0,0,-300));Air=false;At=Now;Stage=15;}
    if(Stage==15){Camera(Car->GetActorLocation(),FVector(950,-1100,480));Air|=Car->GroundedWheels==0;if(Air&&Car->GroundedWheels&&Now-At>.4f){At=Now;Stage=16;}}
    if(Stage==16&&Now-At>.08f){Shot(TEXT("fx-landing.png"));At=Now;Stage=17;}
    if(Stage==17&&Now-At>1){Reset();Car->Collision->SetPhysicsLinearVelocity(FVector(1700,600,0));At=Now;Stage=18;}
    if(Stage==18){Car->SetDriveInput(-1,0);Camera(Car->GetActorLocation(),FVector(-850,-1000,520));if(Now-At>.2f){Shot(TEXT("fx-tyre-skid.png"));check(ACRPolishFX::Get(W)->FXLayers[ACRPolishFX::Skid]->GetInstanceCount()>0);At=Now;Stage=19;}}
    if(Stage==19&&Now-At>.5f)
    {
        bool Found=false;for(TActorIterator<AActor> It(W);It&&!Found;++It){TArray<UStaticMeshComponent*> Meshes;It->GetComponents(Meshes);for(auto* M:Meshes)if(M->GetStaticMesh()&&M->GetStaticMesh()->GetName().Contains(TEXT("P05_Puddle")))
        {
            FTransform T=M->GetComponentTransform();if(auto* ISM=Cast<UInstancedStaticMeshComponent>(M)){if(!ISM->GetInstanceCount())continue;ISM->GetInstanceTransform(0,T,true);}
            FVector P=T.TransformPosition(M->GetStaticMesh()->GetBounds().Origin);P.Z+=300;Car->SetActorLocationAndRotation(P,FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);Car->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);Car->ParkOnGround();Car->Collision->SetPhysicsLinearVelocity(FVector(650,0,0));Found=true;break;
        }}check(Found);At=Now;Stage=20;
    }
    if(Stage==20){Car->SetDriveInput(.2f,0);Camera(Car->GetActorLocation(),FVector(650,-850,480));if(Now-At>.35f){Shot(TEXT("fx-water-splash.png"));check(ACRPolishFX::Get(W)->FXLayers[ACRPolishFX::Water]->GetInstanceCount()>0);At=Now;Stage=21;}}
    if(Stage==21&&Now-At>.5f){Reset();Car->Configure(ECRVehicleKind::Rocket);Car->ParkOnGround();Camera(Car->GetActorLocation()+FVector(350,0,120),FVector(0,-1300,480));At=Now;Stage=22;}
    if(Stage==22&&Now-At>.3f){Use(ECRPickupKind::Rocket,Car->GetActorLocation()+FVector(4000,0,250));At=Now;Stage=23;}
    if(Stage==23&&Now-At>.07f){Shot(TEXT("fx-red-double-volley.png"));At=Now;Stage=24;}
    if(Stage==24&&Now-At>1)
    {
        auto* FX=ACRPolishFX::Get(W);check(FX&&FX->ParticleCount()<=ACRPolishFX::Budget);
        for(auto C:FX->FXLayers)check(C->GetCollisionEnabled()==ECollisionEnabled::NoCollision&&C->GetMaterial(0));
        UE_LOG(LogTemp,Display,TEXT("CR_POLISH_VISUALS_OK shield protects, boost, magnet, actual rocket damage, armed mine, landing, bounded cosmetic pool"));FPlatformMisc::RequestExitWithStatus(false,0);
    }
    if(Now>45){UE_LOG(LogTemp,Error,TEXT("CR_POLISH_VISUALS_FAILED stage=%d"),Stage);FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
