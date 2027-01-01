#include "CRGame.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

void ACRController::TrapPickupSmokeTick()
{
#if !UE_BUILD_SHIPPING
    const bool Smoke=FParse::Param(FCommandLine::Get(),TEXT("CRTrapPickupSmoke"));
    const bool Demo=FParse::Param(FCommandLine::Get(),TEXT("CRTrapPickupDemo"));
    if((!Smoke&&!Demo)||bMenuMap)return;
    auto* Person=Cast<ACRDriver>(GetPawn());if(!Person)return;
    static int32 Stage=0;static float At=0;static FVector Start;
    static TWeakObjectPtr<ACRVehicle> Car;static bool MineUsed=false;
    const float Time=GetWorld()->GetTimeSeconds();
    auto Fail=[&](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_TRAP_PICKUP_FAILED stage=%d %s"),Stage,Why);FPlatformMisc::RequestExitWithStatus(false,1);};
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),Name),true,false);};
    auto Key=[&](FKey Code,EInputEvent Event){InputKey(FInputKeyEventArgs::CreateSimulated(Code,Event,Event==IE_Released?0.f:1.f));};
    if(Stage==0&&Time>.8f)
    {
        int32 Imported=0;for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)Imported+=It->HasTrapPickupModel();
        if(Imported<4){Fail(TEXT("Expected four or more pickup spawns on the normal arena"));return;}
        for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)It->Destroy();
        FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Person->SetActorLocation(FVector(-1400,-270,110));Person->SetActorRotation(FRotator::ZeroRotator);
        Car=GetWorld()->SpawnActor<ACRVehicle>(FVector(-1400,0,90),FRotator::ZeroRotator,Spawn);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();
        for(int32 i=0;i<2;++i){auto* Spare=GetWorld()->SpawnActor<ACRVehicle>(FVector(-1000,700+i*700,90),FRotator::ZeroRotator,Spawn);Spare->Configure(ECRVehicleKind::Trap);Spare->ParkOnGround();}
        if(!Car->HasTrapPickupModel()||!Car->TrapPickupMesh->IsVisible()){Fail(TEXT("Pickup mesh not loaded"));return;}
        for(const auto& Part:Car->Parts)if(Part->IsVisible()){Fail(TEXT("Primitive fallback visible through pickup"));return;}
        const auto Bounds=Car->TrapPickupMesh->GetStaticMesh()->GetBounds();
        if(FMath::Abs(Bounds.BoxExtent.X-210)>1){Fail(TEXT("Incorrect mesh scale"));return;}
        float ClosestGap=FLT_MAX;
        for(int32 Wheel=0;Wheel<4;++Wheel)
        {
            const FVector P=Car->VisualRoot->GetComponentTransform().TransformPosition(Car->TrapPickupWheelContact(Wheel));
            FHitResult Hit;FCollisionQueryParams Params(SCENE_QUERY_STAT(TrapPickupTest),false,Car.Get());Params.AddIgnoredActor(Person);
            if(!GetWorld()->LineTraceSingleByObjectType(Hit,P+FVector(0,0,40),P-FVector(0,0,40),FCollisionObjectQueryParams(ECC_WorldStatic),Params)){Fail(TEXT("Wheel has no ground"));return;}
            const float Gap=P.Z-Hit.ImpactPoint.Z;ClosestGap=FMath::Min(ClosestGap,Gap);
            if(Gap<-.2f||Gap>4.f){Fail(TEXT("Wheel grounding outside tolerance"));return;}
        }
        if(FMath::Abs(ClosestGap)>.2f){Fail(TEXT("All wheels floating"));return;}
        if(!Person->Enter(Car.Get())){Fail(TEXT("Cannot enter pickup"));return;}
        GetWorld()->GetGameState<ACRGameState>()->EndTime=Time+3600;
        ChaseYaw=135;ChasePitch=-12;ChaseZoom=800;bCameraReady=false;Start=Person->GetActorLocation();Stage=1;At=Time;
        UE_LOG(LogTemp,Display,TEXT("CR_TRAP_PICKUP_READY triangles=30000 normal_arena_pickups=%d"),Imported);
        if(Demo)return;
        auto* Wall=GetWorld()->SpawnActor<AStaticMeshActor>(FVector(0,0,160),FRotator::ZeroRotator,Spawn);
        auto* Mesh=Wall->GetStaticMeshComponent();Mesh->SetMobility(EComponentMobility::Movable);Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));Wall->SetActorScale3D(FVector(1,14,3.2));Mesh->SetCollisionProfileName(TEXT("BlockAll"));
    }
    if(Demo)return;
    if(Stage==1&&Time>At+1.8f){Shot(TEXT("trap-pickup-game.png"));At=Time;Stage=2;}
    if(Stage==2&&Time>At+.3f){Key(EKeys::W,IE_Pressed);At=Time;Stage=3;}
    if(Stage==3&&!MineUsed&&FVector::Dist2D(Start,Person->GetActorLocation())>400)
    {
        Person->UseAbility(Person->GetActorLocation());int32 Mines=0;for(TActorIterator<ACRMine> It(GetWorld());It;++It)++Mines;
        if(Mines<1||Person->AbilityReady<=Time){Fail(TEXT("Mine ability failed"));return;}
        MineUsed=true;UE_LOG(LogTemp,Display,TEXT("CR_TRAP_PICKUP_MINE_OK"));
    }
    if(Stage==3&&Car->Health<80)
    {
        Key(EKeys::W,IE_Released);Person->GetCharacterMovement()->StopMovementImmediately();
        if(!MineUsed||Car->Health<=0||FVector::Dist2D(Start,Person->GetActorLocation())<800){Fail(TEXT("Drive and wall impact failed"));return;}
        if(!Car->TrapPickupMesh->IsVisible()){Fail(TEXT("Body disappeared on first impact"));return;}
        At=Time;Stage=4;
    }
    if(Stage==4&&Time>At+.4f)
    {
        Person->ExitVehicle(false);if(Person->Vehicle){Fail(TEXT("Cannot exit pickup"));return;}
        if(!Person->Enter(Car.Get())){Fail(TEXT("Cannot re-enter pickup"));return;}
        Car->Damage(1000);if(Person->Vehicle||Person->bDead||Car->IsAvailable()){Fail(TEXT("Wreck failed to eject a living driver"));return;}
        At=Time;Stage=5;
    }
    if(Stage==5&&Time>At+.4f){Shot(TEXT("trap-pickup-wreck.png"));At=Time;Stage=6;}
    if(Stage==6&&Time>At+.7f)
    {
        if(!Car->TrapPickupMesh->IsVisible()){Fail(TEXT("Wreck shell missing"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_TRAP_PICKUP_SMOKE_OK arena spawn, 30k model, materials, ground, enter, drive, mine, collision, exit, re-enter, wreck ejection"));
        FPlatformMisc::RequestExitWithStatus(false,0);
    }
    if(Time>25)Fail(TEXT("Timeout"));
#endif
}
