#include "CRGame.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

void ACRController::FleetSmokeTick()
{
#if !UE_BUILD_SHIPPING
    const bool Smoke=FParse::Param(FCommandLine::Get(),TEXT("CRFleetSmoke"));
    const bool HoverDemo=FParse::Param(FCommandLine::Get(),TEXT("CRHoverDemo"));
    const bool Demo=FParse::Param(FCommandLine::Get(),TEXT("CRFleetDemo"))||HoverDemo;
    if((!Smoke&&!Demo)||bMenuMap)return;
    auto* Person=Cast<ACRDriver>(GetPawn());if(!Person)return;
    static const ECRVehicleKind Kinds[]={ECRVehicleKind::Jumper,ECRVehicleKind::Trap,ECRVehicleKind::Magnet,ECRVehicleKind::Hover,ECRVehicleKind::Rocket,ECRVehicleKind::Shield};
    static TArray<TWeakObjectPtr<ACRVehicle>> Cars;static int32 Stage=0,Index=0;static float At=0;static FVector Start;
    static TWeakObjectPtr<ACRVehicle> MagnetTarget;static FVector MagnetStart;
    const float Time=GetWorld()->GetTimeSeconds();
    auto Fail=[&](const TCHAR* Reason){UE_LOG(LogTemp,Error,TEXT("CR_FLEET_FAILED stage=%d index=%d %s"),Stage,Index,Reason);FPlatformMisc::RequestExitWithStatus(false,1);};
    auto Key=[&](EInputEvent Event){InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,Event,Event==IE_Released?0.f:1.f));};
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),Name),true,false);};
    if(Stage==0&&Time>1)
    {
        for(auto Kind:Kinds){int32 Count=0;for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)Count+=It->Kind==Kind;if(!Count){Fail(TEXT("Missing normal arena vehicle kind"));return;}}
        for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)It->Destroy();
        FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        for(int32 i=0;i<UE_ARRAY_COUNT(Kinds);++i)
        {
            auto* Car=GetWorld()->SpawnActor<ACRVehicle>(FVector(-1400,(i-2)*650.f,90),FRotator::ZeroRotator,Spawn);Car->Configure(Kinds[i]);Car->ParkOnGround();Cars.Add(Car);
            if(!Car->HasJumpKartModel()&&!Car->HasTrapPickupModel()&&!Car->HasImportedVehicleModel()){Fail(TEXT("Missing imported mesh"));return;}
            for(const auto& Part:Car->Parts)if(Part->IsVisible()){Fail(TEXT("Primitive fallback visible"));return;}
            if(Car->HasImportedVehicleModel())
            {
                UStaticMesh* Mesh=Car->ImportedVehicleMesh->GetStaticMesh();if(Mesh->GetNumTriangles(0)<28900||Mesh->GetNumTriangles(0)>30100){Fail(TEXT("Unexpected mesh triangle count"));return;}
                if(Car->Kind==ECRVehicleKind::Rocket&&Car->ImportedVehicleMesh->GetNumMaterials()<8){Fail(TEXT("Rocket glass/interior material slots missing"));return;}
                if(Car->Kind==ECRVehicleKind::Magnet&&(Mesh->GetNumTriangles(0)!=28932||Car->ImportedVehicleMesh->GetNumMaterials()!=4)){Fail(TEXT("Magnet geometry/materials mismatch"));return;}
                for(int32 w=0;w<4;++w){const FVector P=Car->VisualRoot->GetComponentTransform().TransformPosition(Car->ImportedVehicleContact(w));FHitResult Hit;FCollisionQueryParams Params(SCENE_QUERY_STAT(FleetGround),false,Car);Params.AddIgnoredActor(Person);if(!GetWorld()->LineTraceSingleByObjectType(Hit,P+FVector(0,0,50),P-FVector(0,0,50),FCollisionObjectQueryParams(ECC_WorldStatic),Params)||P.Z-Hit.ImpactPoint.Z<-.3f||P.Z-Hit.ImpactPoint.Z>3){Fail(TEXT("Grounding mismatch"));return;}}
            }
        }
        GetWorld()->GetGameState<ACRGameState>()->EndTime=Time+3600;
        const int32 First=HoverDemo?3:2;
        Person->SetActorLocation(Cars[First]->GetActorLocation()+FVector(0,-300,30));Person->Enter(Cars[First].Get());
        ChaseYaw=HoverDemo?0:175;ChasePitch=HoverDemo?-12:-25;ChaseZoom=HoverDemo?950:2200;bCameraReady=false;Stage=1;At=Time;
        UE_LOG(LogTemp,Display,TEXT("CR_FLEET_READY six imported models"));
    }
    if(Demo)return;
    if(Stage==1&&Time>At+5){Shot(TEXT("vehicle-fleet-game.png"));Stage=5;At=Time;}
    if(Stage==5&&Time>At+.4f){Person->ExitVehicle(false);Stage=2;At=Time;}
    if(Stage==2&&Time>At+.2f)
    {
        auto* Car=Cars[Index].Get();Person->GetCharacterMovement()->StopMovementImmediately();Person->SetActorLocation(Car->GetActorLocation()+FVector(0,-260,30));Person->SetActorRotation(FRotator::ZeroRotator);Person->GetCharacterMovement()->SetMovementMode(MOVE_Walking);Person->AbilityReady=0;
        if(!Person->Enter(Car)){Fail(TEXT("Enter failed"));return;}Start=Person->GetActorLocation();Key(IE_Pressed);At=Time;Stage=3;
    }
    if(Stage==3&&Time>At+1)
    {
        Key(IE_Released);Person->GetCharacterMovement()->StopMovementImmediately();if(FVector::Dist2D(Start,Person->GetActorLocation())<100){Fail(TEXT("Vehicle did not drive"));return;}
        Person->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        if(Cars[Index]->Kind==ECRVehicleKind::Magnet)
        {
            FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            MagnetTarget=GetWorld()->SpawnActor<ACRVehicle>(Person->GetActorLocation()+FVector(1000,0,0),FRotator::ZeroRotator,Spawn);
            MagnetTarget->Configure(ECRVehicleKind::Trap);MagnetTarget->ParkOnGround();MagnetStart=MagnetTarget->GetActorLocation();
        }
        Person->HeldAbility=Cars[Index]->Kind==ECRVehicleKind::Shield?ECRPickupKind::Shield:Cars[Index]->Kind==ECRVehicleKind::Rocket?ECRPickupKind::Rocket:Cars[Index]->Kind==ECRVehicleKind::Magnet?ECRPickupKind::Magnet:ECRPickupKind::Boost;
        Person->UseAbility(Person->GetActorLocation()+FVector(2500,0,150));
        if(Person->AbilityReady<=Time){Fail(TEXT("Ability failed"));return;}
        auto* Car=Cars[Index].Get();if(Car->Kind==ECRVehicleKind::Shield){const float Health=Car->Health;Car->Damage(20);if(FMath::Abs(Health-Car->Health)>0.1f){Fail(TEXT("Shield immunity failed"));return;}Car->ShieldUntil=0;}
        if(Car->Kind==ECRVehicleKind::Hover&&Person->BoostUntil<=Time){Fail(TEXT("Hover boost failed"));return;}
        Stage=Car->Kind==ECRVehicleKind::Magnet?6:7;At=Time;
    }
    if(Stage==6&&Time>At+.7f)
    {
        if(!MagnetTarget.IsValid()||FVector::Dist2D(MagnetStart,MagnetTarget->GetActorLocation())<200){Fail(TEXT("Magnet did not pull target"));return;}
        MagnetTarget->Destroy();Stage=7;
    }
    if(Stage==7)
    {
        auto* Car=Cars[Index].Get();
        Person->ExitVehicle(false);Person->SetActorLocation(Car->GetActorLocation()+FVector(0,-260,30));if(!Person->Enter(Car)){Fail(TEXT("Re-enter failed"));return;}
        Car->Damage(10000);if(Person->Vehicle||Person->bDead||Car->IsAvailable()){Fail(TEXT("Wreck ejection failed"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_FLEET_VEHICLE_OK kind=%d enter drive ability exit wreck"),int32(Kinds[Index]));++Index;Stage=Index<UE_ARRAY_COUNT(Kinds)?2:4;At=Time;
    }
    if(Stage==4&&Time>At+.5f){UE_LOG(LogTemp,Display,TEXT("CR_FLEET_SMOKE_OK six models, normal spawns, materials, ground, movement, abilities, magnet, shield, ejection"));FPlatformMisc::RequestExitWithStatus(false,0);}
    if(Time>35)Fail(TEXT("Timeout"));
#endif
}
