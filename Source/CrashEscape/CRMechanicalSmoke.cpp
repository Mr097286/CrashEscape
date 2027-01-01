#include "CRGame.h"
#include "CRStuntRamp.h"
#include "CRSpawnLayout.h"
#include "CRArenaFeatures.h"
#include "CRMovingFleetData.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

void ACRController::MechanicalSmokeTick()
{
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("CRLayoutSmoke"))&&!bMenuMap)
    {
        const float Now=GetWorld()->GetTimeSeconds();static bool Started=false;static TSet<ACRDriver*> Drove;
        if(!Started&&Now>.15f)
        {
            int32 CarsFound=0,BotsFound=0,People=0;bool Ring=true;
            for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)++CarsFound;
            for(TActorIterator<ACRDriver> It(GetWorld());It;++It)if(!It->IsA<ACRMonkey>())
            {++People;BotsFound+=It->bBot;Ring&=FMath::Abs(ACRBowl::BoundaryDistance(It->GetActorLocation())+1200)<350;}
            if(CarsFound!=24||BotsFound!=9||People!=10||!Ring)
            {UE_LOG(LogTemp,Error,TEXT("CR_LAYOUT_FAILED cars=%d bots=%d people=%d ring=%d"),CarsFound,BotsFound,People,Ring);FPlatformMisc::RequestExitWithStatus(false,1);return;}
            Started=true;UE_LOG(LogTemp,Display,TEXT("CR_LAYOUT_START_OK cars=24 people=10 ring=1"));
        }
        for(TActorIterator<ACRDriver> It(GetWorld());It;++It)if(It->bBot&&It->Vehicle)Drove.Add(*It);
        if(Started&&Drove.Num()==9)
        {UE_LOG(LogTemp,Display,TEXT("CR_LAYOUT_BOTS_OK all_nine_entered_cars time=%.2f"),Now);FPlatformMisc::RequestExitWithStatus(false,0);}
        else if(Now>35)
        {UE_LOG(LogTemp,Error,TEXT("CR_LAYOUT_FAILED only_%d_bots_drove"),Drove.Num());FPlatformMisc::RequestExitWithStatus(false,1);}
        return;
    }
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRMechanicalSmoke"))||bMenuMap)return;
    auto* Person=Cast<ACRDriver>(GetPawn());if(!Person)return;
    static const ECRVehicleKind Kinds[]={ECRVehicleKind::Trap,ECRVehicleKind::Shield,ECRVehicleKind::Magnet,ECRVehicleKind::Rocket,ECRVehicleKind::Hover,ECRVehicleKind::Jumper,ECRVehicleKind::Nitro,ECRVehicleKind::Bike};
    static TArray<TWeakObjectPtr<ACRVehicle>> Cars;static int32 Stage=0,Index=0,Hit=0;static float At=0;static FVector Start;static FQuat Rotation;static bool SawRotorCoast=false;
    static TWeakObjectPtr<ACRVehicle> WallCar;
    const float Time=GetWorld()->GetTimeSeconds();
    auto Fail=[&](const TCHAR* Reason){UE_LOG(LogTemp,Error,TEXT("CR_MECHANICAL_FAILED stage=%d index=%d hit=%d %s"),Stage,Index,Hit,Reason);FPlatformMisc::RequestExitWithStatus(false,1);};
    auto Key=[&](EInputEvent Event){InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,Event,Event==IE_Released?0.f:1.f));};
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),Name),true,false);};
    auto MovingPart=[](ACRVehicle* Car){return Car->HasMechanicalModel()?Car->MechanicalParts[1].Get():Car->HasJumpKartModel()?Car->JumpKartParts[2].Get():Car->Parts[8].Get();};
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    if(Stage==0&&Time>1)
    {
        // This fleet test drives fixed lanes. Authored scenery and activities are
        // covered by the separate map test and must not obstruct these lanes.
        for(TActorIterator<AStaticMeshActor> It(GetWorld());It;++It)It->Destroy();
        for(TActorIterator<ACRStuntRamp> It(GetWorld());It;++It)It->Destroy();
        for(TActorIterator<ACRArenaStation> It(GetWorld());It;++It)It->Destroy();
        for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)It->Destroy();
        for(int32 i=0;i<UE_ARRAY_COUNT(Kinds);++i)
        {
            auto* Car=GetWorld()->SpawnActor<ACRVehicle>(FVector(-1500,(i-3)*720.f,90),FRotator::ZeroRotator,Spawn);Car->Configure(Kinds[i]);Car->ParkOnGround();Cars.Add(Car);
            if(i<5)
            {
                if(!Car->HasMechanicalModel()){Fail(TEXT("Mechanical assets missing"));return;}
                const auto* M=CRMovingFleet::Find(Car->Kind);int32 Triangles=0;
                for(int32 p=0;p<M->Count;++p){auto* Part=Car->MechanicalParts[p].Get();if(!Part->GetStaticMesh()||(M->Parts[p].Type!=1&&!Part->IsVisible())||(M->Parts[p].Type==1&&Part->IsVisible())){Fail(TEXT("Missing real part or visible dummy guard"));return;}if(Part->IsVisible())Triangles+=Part->GetStaticMesh()->GetNumTriangles(0);}
                if(Triangles>36000){Fail(TEXT("Unexpected triangle budget"));return;}
                for(const auto& P:Car->Parts)if(P->IsVisible()){Fail(TEXT("Duplicated primitive"));return;}
                if(Car->ImportedVehicleMesh->IsVisible()||Car->TrapPickupMesh->IsVisible()){Fail(TEXT("Duplicated original shell"));return;}
                if(!Car->Collision->GetUnscaledBoxExtent().Equals(FVector(M->Extent.X,M->Extent.Y,30),.1f)){Fail(TEXT("Scaled collision mismatch"));return;}
                for(int32 w=0;w<4;++w)
                {
                    const FVector P=Car->VisualRoot->GetComponentTransform().TransformPosition(Car->MechanicalContact(w));FHitResult Ground;FCollisionQueryParams Params(SCENE_QUERY_STAT(MechanicalGround),false,Car);Params.AddIgnoredActor(Person);
                    if(!GetWorld()->LineTraceSingleByObjectType(Ground,P+FVector(0,0,50),P-FVector(0,0,50),FCollisionObjectQueryParams(ECC_WorldStatic),Params)||FMath::Abs(P.Z-Ground.ImpactPoint.Z)>2.f){Fail(TEXT("Ground contact mismatch"));return;}
                }
                UE_LOG(LogTemp,Display,TEXT("CR_MECHANICAL_ASSET kind=%d triangles=%d scale=%.2f"),int32(Car->Kind),Triangles,M->Scale);
            }
        }
        GetWorld()->GetGameState<ACRGameState>()->EndTime=Time+3600;Stage=2;At=Time;
    }
    if(Stage==2&&Time>At+.2f)
    {
        auto* Car=Cars[Index].Get();Person->GetCharacterMovement()->StopMovementImmediately();Person->SetActorLocation(Car->GetActorLocation()+FVector(0,-300,40));Person->SetActorRotation(FRotator::ZeroRotator);Person->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        if(!Person->Enter(Car)){Fail(TEXT("Cannot enter enlarged car"));return;}
        ChaseYaw=Car->Kind==ECRVehicleKind::Hover?0:130;ChasePitch=-15;ChaseZoom=950;bCameraReady=false;
        Start=Person->GetActorLocation();Rotation=MovingPart(Car)->GetRelativeRotation().Quaternion();Key(IE_Pressed);Stage=3;At=Time;
    }
    if(Stage==3&&Time>At+1.1f)
    {
        Key(IE_Released);Person->GetCharacterMovement()->StopMovementImmediately();auto* Car=Cars[Index].Get();
        if(FVector::Dist2D(Start,Person->GetActorLocation())<150||Rotation.AngularDistance(MovingPart(Car)->GetRelativeRotation().Quaternion())<.02f){Fail(TEXT("Driving or wheel/rotor animation missing"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_MECHANICAL_MOTION_OK kind=%d"),int32(Car->Kind));
        ChaseYaw=Car->Kind==ECRVehicleKind::Hover?25:80;Stage=30;At=Time;
    }
    if(Stage==30&&Time>At+.5f)
    {
        if(Index==0)Shot(TEXT("vehicle-motion-pickup.png"));
        if(Cars[Index]->Kind==ECRVehicleKind::Hover)Shot(TEXT("vehicle-motion-hover.png"));
        Stage=31;At=Time;
    }
    if(Stage==31&&Time>At+.1f)
    {
        auto* Car=Cars[Index].Get();Person->ExitVehicle(false);
        if(Car->Kind==ECRVehicleKind::Hover){Rotation=MovingPart(Car)->GetRelativeRotation().Quaternion();Stage=4;At=Time;}
        else{++Index;Stage=Index<UE_ARRAY_COUNT(Kinds)?2:5;At=Time;}
    }
    if(Stage==4&&Time>At+.25f&&!SawRotorCoast){SawRotorCoast=Rotation.AngularDistance(MovingPart(Cars[Index].Get())->GetRelativeRotation().Quaternion())>.03f;}
    if(Stage==4&&Time>At+4.f){Rotation=MovingPart(Cars[Index].Get())->GetRelativeRotation().Quaternion();Stage=40;At=Time;}
    if(Stage==40&&Time>At+.3f)
    {
        if(!SawRotorCoast||Rotation.AngularDistance(MovingPart(Cars[Index].Get())->GetRelativeRotation().Quaternion())>.015f){Fail(TEXT("Rotor did not coast to a stop"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_MECHANICAL_ROTOR_OK enter-drive-coast-stop"));++Index;Stage=2;At=Time;
    }
    if(Stage==5&&Time>At+.2f)
    {
        Person->SetActorLocation(Cars[0]->GetActorLocation()+FVector(0,-300,40));if(!Person->Enter(Cars[0].Get())){Fail(TEXT("Damage test enter failed"));return;}
        ChaseYaw=100;ChasePitch=-12;ChaseZoom=1050;bCameraReady=false;Stage=6;At=Time;
    }
    if(Stage==6&&Time>At+1.25f)
    {
        ChaseYaw=90;
        ++Hit;
        for(auto& Ref:Cars)
        {
            auto* Car=Ref.Get();if(!Car){Fail(TEXT("Wreck expired too early"));return;}
            Car->Damage(Car->MaxHealth()*2,Car->GetActorLocation()+FVector(230,100,0),true);
            const float Health=Car->Health;const int32 Count=Car->ImpactCount;Car->Damage(1000,{},true);
            if(Car->Health!=Health||Car->ImpactCount!=Count){Fail(TEXT("One collision counted twice"));return;}
            const bool Major=Car->Kind==ECRVehicleKind::Hover?(Car->DetachedMechanical&2)!=0:Car->MissingMechanicalWheels()>0;
            if((Hit<7&&Major)||(Hit==7&&!Major)||(Hit<14&&Health<=0)){Fail(TEXT("Wrong damage staging"));return;}
            if(Car->HasMechanicalModel()&&!Car->MechanicalParts[0]->IsVisible()){Fail(TEXT("Body disappeared"));return;}
            Car->Refresh();if(Car->HasMechanicalModel())for(int32 p=0;p<Car->MechanicalParts.Num();++p)if((Car->DetachedMechanical&(1u<<p))&&Car->MechanicalParts[p]->IsVisible()){Fail(TEXT("Detached part restored on refresh"));return;}
            UE_LOG(LogTemp,Display,TEXT("CR_MECHANICAL_HIT kind=%d hit=%d health=%.1f missing=%d mask=%u"),int32(Car->Kind),Hit,Health,Car->MissingMechanicalWheels(),Car->DetachedMechanical);
        }
        if(Hit==3)Shot(TEXT("vehicle-damage-hit3.png"));if(Hit==4)Shot(TEXT("vehicle-damage-hit4.png"));
        if(Hit==14)
        {
            for(const auto& Car:Cars)if(Car->Health>0){Fail(TEXT("Fourteenth maximum impact did not wreck"));return;}
            if(Person->Vehicle||Person->bDead){Fail(TEXT("Driver was not ejected alive"));return;}
            int32 Debris=0;for(TActorIterator<AStaticMeshActor> It(GetWorld());It;++It)if(It->ActorHasTag(TEXT("CR_MechanicalDebris"))){++Debris;if(!It->GetStaticMeshComponent()->IsSimulatingPhysics()){Fail(TEXT("Whole part has no physics"));return;}}
            if(Debris<8){Fail(TEXT("Missing physical debris"));return;}Stage=7;
        }
        At=Time;
    }
    if(Stage==7&&Time>At+.3f)
    {
        WallCar=GetWorld()->SpawnActor<ACRVehicle>(FVector(-1500,0,90),FRotator::ZeroRotator,Spawn);WallCar->Configure(ECRVehicleKind::Nitro);WallCar->ParkOnGround();
        auto* Wall=GetWorld()->SpawnActor<AStaticMeshActor>(FVector(-400,0,180),FRotator::ZeroRotator,Spawn);auto* Mesh=Wall->GetStaticMeshComponent();Mesh->SetMobility(EComponentMobility::Movable);Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));Wall->SetActorScale3D(FVector(1,12,3.6));Mesh->SetCollisionProfileName(TEXT("BlockAll"));
        Person->GetCharacterMovement()->StopMovementImmediately();Person->SetActorLocation(WallCar->GetActorLocation()+FVector(0,-280,40));Person->SetActorRotation(FRotator::ZeroRotator);Person->GetCharacterMovement()->SetMovementMode(MOVE_Walking);if(!Person->Enter(WallCar.Get())){Fail(TEXT("Wall car entry failed"));return;}Key(IE_Pressed);Stage=8;At=Time;
    }
    if(Stage==8&&WallCar->ImpactCount>0)
    {
        Key(IE_Released);Person->GetCharacterMovement()->StopMovementImmediately();if(WallCar->Health<80||WallCar->MissingMechanicalWheels()!=0||WallCar->DetachedMechanical!=0){Fail(TEXT("First actual wall hit must leave the exterior intact"));return;}
        int32 Scrap=0;for(TActorIterator<AStaticMeshActor> It(GetWorld());It;++It)Scrap+=It->ActorHasTag(TEXT("CR_InternalScrap"));
        if(Scrap==0){Fail(TEXT("Actual impact produced no internal debris"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_MECHANICAL_OK eight types; visible rotation; hover coast; enlarged collisions; fourteen-hit wrecks; actual wall hit; whole debris; live ejection"));FPlatformMisc::RequestExitWithStatus(false,0);Stage=9;
    }
    if(Time>80)Fail(TEXT("Timeout"));
#endif
}
