#include "CRGame.h"
#include "CRBombShard.h"
#include "CRPanelDebris.h"
#include "CRPickups.h"
#include "AIController.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "UnrealClient.h"

namespace
{
#if !UE_BUILD_SHIPPING
void PairContactReview(ACRController* PC)
{
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());auto* S=W->GetGameState<ACRGameState>();
    if(!D||!S||S->bLobby||W->GetTimeSeconds()<5)return;
    static TWeakObjectPtr<ACRVehicle> Attacker,Target;
    static TWeakObjectPtr<ACameraActor> Camera;
    static int Frame=0;
    static float PeakVisualDepth=0,ClosestGap=FLT_MAX;
    static FTransform PeakA,PeakB;
    FString Folder=FPaths::ProjectDir()/TEXT("Previews/PairContact");
    FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder);
    auto Look=[&](FVector Offset){const FVector At=(Attacker->GetActorLocation()+Target->GetActorLocation())*.5+FVector(0,0,30);Camera->SetActorLocationAndRotation(At+Offset,(-Offset).Rotation());PC->SetViewTarget(Camera.Get());};
    auto MeshDepth=[](const ACRVehicle* A,const ACRVehicle* B)
    {
        const auto* AM=A->MechanicalParts[0].Get();const auto* BM=B->MechanicalParts[0].Get();float Depth=0;
        for(const auto& AH:AM->GetStaticMesh()->GetBodySetup()->AggGeom.ConvexElems)
        for(const FVector& V:AH.VertexData)
        {
            const FVector P=BM->GetComponentTransform().InverseTransformPosition(AM->GetComponentTransform().TransformPosition(AH.GetTransform().TransformPosition(V)));
            for(const auto& BH:BM->GetStaticMesh()->GetBodySetup()->AggGeom.ConvexElems)
            {
                const FVector Local=BH.GetTransform().InverseTransformPosition(P);TArray<FPlane> Planes;BH.GetPlanes(Planes);
                double Phi=-DBL_MAX;for(const auto& Plane:Planes){Phi=FMath::Max(Phi,Plane.PlaneDot(Local));if(Phi>=0)break;}
                if(Phi<0)Depth=FMath::Max(Depth,float(-Phi));
            }
        }
        return Depth;
    };
    if(Frame==0)
    {
        FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./120);GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=120;
        PC->ConsoleCommand(TEXT("r.MotionBlurQuality 0"));PC->ConsoleCommand(TEXT("r.ScreenPercentage 100"));
        IFileManager::Get().MakeDirectory(*(Folder/TEXT("frames")),true);
        if(D->Vehicle)D->ExitVehicle(true);
        for(TActorIterator<ACRDriver> I(W);I;++I)if(*I!=D){I->SetActorTickEnabled(false);I->SetActorHiddenInGame(true);I->SetActorEnableCollision(false);}
        for(TActorIterator<ACRVehicle> I(W);I;++I)I->Destroy();
        for(TActorIterator<ACRPowerup> I(W);I;++I)I->Destroy();
        S->EndTime=W->GetTimeSeconds()+1000;S->bOvertime=false;
        auto* FloorActor=W->SpawnActor<AActor>();auto* Floor=NewObject<UBoxComponent>(FloorActor);FloorActor->SetRootComponent(Floor);
        Floor->SetBoxExtent(FVector(10000,10000,25));Floor->SetWorldLocation(FVector(0,0,5975));Floor->SetCollisionProfileName(TEXT("BlockAll"));Floor->SetMobility(EComponentMobility::Static);Floor->RegisterComponent();
        auto* Tile=NewObject<UStaticMeshComponent>(FloorActor);Tile->SetupAttachment(Floor);Tile->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
        Tile->SetRelativeScale3D(FVector(200,200,.5));Tile->SetCollisionEnabled(ECollisionEnabled::NoCollision);Tile->RegisterComponent();
        Tile->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype")));
        if(auto* Material=Tile->CreateAndSetMaterialInstanceDynamic(0))Material->SetVectorParameterValue(TEXT("Color"),FLinearColor(.3,.32,.35));
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Attacker=W->SpawnActor<ACRVehicle>(FVector(0,0,6160),FRotator::ZeroRotator,P);Attacker->Configure(ECRVehicleKind::Armored);Attacker->ParkOnGround();
        Target=W->SpawnActor<ACRVehicle>(FVector(1100,60,6160),FRotator(0,90,0),P);Target->Configure(ECRVehicleKind::Forsazh);Target->ParkOnGround();Target->bCoasting=true;
        D->SetActorLocation(Attacker->GetActorLocation()+FVector(0,-270,30));D->Enter(Attacker.Get());D->SetActorTickEnabled(false);
        Camera=W->SpawnActor<ACameraActor>();Camera->GetCameraComponent()->SetFieldOfView(55);
        UE_LOG(LogTemp,Display,TEXT("CR_PAIR_REVIEW_BEGIN a=Armored b=Forsazh angle=90 fps=120 speed=1600"));
    }
    if(!Attacker.IsValid()||!Target.IsValid()){FPlatformMisc::RequestExitWithStatus(false,1);return;}
    ++Frame;Attacker->SetDriveInput(0,0);
    if(Frame<720)Look(FVector(-850,-1200,850));
    if(Frame==360){Attacker->CurrentGear=3;Attacker->Collision->SetPhysicsLinearVelocity(FVector(1600,0,0));}
    if(Frame>=360&&Frame<720)
    {
        const float Depth=FMath::Max(MeshDepth(Attacker.Get(),Target.Get()),MeshDepth(Target.Get(),Attacker.Get()));
        const float Gap=FVector::Dist2D(Attacker->GetActorLocation(),Target->GetActorLocation());
        if(Depth>PeakVisualDepth||(FMath::IsNearlyEqual(Depth,PeakVisualDepth,.0001f)&&Gap<ClosestGap)){PeakVisualDepth=Depth;ClosestGap=Gap;PeakA=Attacker->GetActorTransform();PeakB=Target->GetActorTransform();}
        if(Frame%4==0)FScreenshotRequest::RequestScreenshot(Folder/FString::Printf(TEXT("frames/frame-%04d.png"),(Frame-360)/4),false,false);
    }
    if(Frame==720)
    {
        for(auto* C:{Attacker.Get(),Target.Get()}){C->Collision->SetSimulatePhysics(false);C->SetActorTickEnabled(false);}
        Attacker->SetActorTransform(PeakA,false,nullptr,ETeleportType::TeleportPhysics);Target->SetActorTransform(PeakB,false,nullptr,ETeleportType::TeleportPhysics);
        UE_LOG(LogTemp,Display,TEXT("CR_PAIR_REVIEW_PEAK visual_depth=%.3f a=%s b=%s"),PeakVisualDepth,*PeakA.ToString(),*PeakB.ToString());
    }
    if(Frame>=720&&Frame<=750)Look(FVector(-700,-1000,360));
    if(Frame==745)FScreenshotRequest::RequestScreenshot(Folder/TEXT("peak-low.png"),false,false);
    if(Frame>750)Look(FVector(-500,-650,1150));
    if(Frame==775)FScreenshotRequest::RequestScreenshot(Folder/TEXT("peak-top.png"),false,false);
    if(Frame==795){UE_LOG(LogTemp,Display,TEXT("CR_PAIR_REVIEW_COMPLETE"));FPlatformMisc::RequestExitWithStatus(false,0);}
}

void DerbyReview(ACRController* PC)
{
    const bool bUnderbody=FParse::Param(FCommandLine::Get(),TEXT("CRWreckUndersideQA"));
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());auto* S=W->GetGameState<ACRGameState>();
    if(!D||!S||S->bLobby||W->GetTimeSeconds()<5)return;
    static TWeakObjectPtr<ACRVehicle> Attacker,Victim;
    static TWeakObjectPtr<ACRVehicle> GrilleTest;
    static TWeakObjectPtr<ACRBombShard> Underside;
    static TWeakObjectPtr<ACameraActor> Camera;
    static int32 Frame=0,ImpactFrame=INDEX_NONE;
    static float LostAttacker=0,LostVictim=0;
    static FVector BlastPoint;
    FString Folder=FPaths::ProjectDir()/TEXT("Previews/Derby-2026-11-12");
    FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder);
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(Folder/Name,false,false);};
    auto Look=[&](FVector Point,FVector Offset){Camera->SetActorLocationAndRotation(Point+Offset,(-Offset).Rotation());PC->SetViewTarget(Camera.Get());};
    auto Fail=[](const TCHAR* Reason){UE_LOG(LogTemp,Error,TEXT("CR_DERBY_QA_FAILED %s"),Reason);FPlatformMisc::RequestExitWithStatus(false,1);};
    if(Frame==0)
    {
        FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./60);GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=60;
        PC->ConsoleCommand(TEXT("r.MotionBlurQuality 0"));
        IFileManager::Get().MakeDirectory(*Folder,true);
        for(TActorIterator<ACRDriver> I(W);I;++I)
        {
            if(I->Vehicle)I->ExitVehicle(true);
            if(*I==D)continue;
            I->SetActorTickEnabled(false);I->SetActorHiddenInGame(true);I->SetActorEnableCollision(false);
            I->SetActorLocation(FVector(-18000,-18000,200));
        }
        for(TActorIterator<ACRVehicle> I(W);I;++I)I->Destroy();
        for(TActorIterator<ACRBombShard> I(W);I;++I)I->Destroy();
        // Random repair pickups can erase the measured dent during the camera move.
        for(TActorIterator<ACRPowerup> I(W);I;++I)I->Destroy();
        S->EndTime=W->GetTimeSeconds()+500;
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto Spawn=[&](FVector Point,ECRVehicleKind Kind){auto* C=W->SpawnActor<ACRVehicle>(Point,FRotator::ZeroRotator,P);C->Configure(Kind);C->ParkOnGround();return C;};
        Attacker=Spawn(FVector(-3100,-1500,120),ECRVehicleKind::Muscle);
        Victim=Spawn(FVector(-1970,-1500,120),ECRVehicleKind::Barracuda);
        auto* Opponent=W->SpawnActor<ACRDriver>(Victim->GetActorLocation()+FVector(0,260,0),FRotator::ZeroRotator,P);
        W->SpawnActor<AAIController>()->Possess(Opponent);Opponent->bBot=true;Opponent->ParticipantName=TEXT("Барракуда");
        if(!Opponent->Enter(Victim.Get())){Fail(TEXT("cannot seat target"));return;}
        Opponent->SetActorTickEnabled(false);
        D->SetActorLocation(Attacker->GetActorLocation()+FVector(0,-240,0));
        if(!D->Enter(Attacker.Get())){Fail(TEXT("cannot seat player"));return;}
        Camera=W->SpawnActor<ACameraActor>();Camera->GetCameraComponent()->SetFieldOfView(60);
    }
    if(!Attacker.IsValid()||!Victim.IsValid()){Fail(TEXT("fixture disappeared"));return;}
    ++Frame;
    const FVector Target=Victim->GetActorLocation();
    if(!Victim->bBombShattered)
    {
        const bool bImpactView=ImpactFrame==INDEX_NONE||Frame-ImpactFrame<=12;
        const bool RearInspection=ImpactFrame!=INDEX_NONE&&Frame-ImpactFrame>=40&&Frame-ImpactFrame<=58;
        Look(Target+(bImpactView?FVector(-250,0,40):RearInspection?FVector(-130,0,35):FVector(0,0,65)),
            bImpactView?FVector(-400,-1100,390):RearInspection?FVector(-460,-500,220):FVector(520,-760,335));
    }
    else Look(BlastPoint+FVector(0,0,55),FVector(660,-950,500));
    if(Frame==35)
    {
        Attacker->bCoasting=true;
        Attacker->Collision->SetPhysicsLinearVelocity(FVector(2250,0,0));
    }
    if(ImpactFrame==INDEX_NONE&&Victim->Health<Victim->MaxHealth())
    {
        ImpactFrame=Frame;
        LostAttacker=Attacker->MaxHealth()-Attacker->Health;
        LostVictim=Victim->MaxHealth()-Victim->Health;
        float Depth=0.f;
        for(const auto& Dent:Victim->Dents)Depth=FMath::Max(Depth,float(Dent.Push.Size()));
        UE_LOG(LogTemp,Display,TEXT("CR_DERBY_IMPACT attacker=%.1f victim=%.1f dents=%d deepest_cm=%.1f"),LostAttacker,LostVictim,Victim->Dents.Num(),Depth);
    }
    if(Frame>150&&ImpactFrame==INDEX_NONE){Fail(TEXT("Chaos impact did not happen"));return;}
    if(ImpactFrame==INDEX_NONE)return;
    const int32 After=Frame-ImpactFrame;
    if(After==9)Shot(TEXT("01-impact.png"));
    if(After==32)
    {
        Attacker->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
        Attacker->SetActorLocation(Target+FVector(-1750,0,30),false,nullptr,ETeleportType::TeleportPhysics);
        Victim->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
        Victim->Damage(Victim->Health-Victim->MaxHealth()*.46f);
    }
    if(After==48)Shot(TEXT("06-rear-dent.png"));
    if(After==92)Shot(TEXT("02-smoke.png"));
    if(After==122)Victim->Damage(Victim->Health-Victim->MaxHealth()*.19f);
    if(After==172)Shot(TEXT("03-fire.png"));
    if(After==190){BlastPoint=Target;Victim->Damage(Victim->MaxHealth());}
    if(After==376)Shot(TEXT("04-explosion.png"));
    if(After==490)Shot(TEXT("05-wreck.png"));
    if(bUnderbody&&After==430)
    {
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Muscle=W->SpawnActor<ACRVehicle>(Attacker->GetActorLocation()+FVector(-850,1400,30),FRotator::ZeroRotator,P);
        Muscle->Configure(ECRVehicleKind::Muscle);
        Muscle->ParkOnGround();
        const FVector Front=Muscle->GetActorTransform().TransformPosition(Muscle->PanelHitPoint(0));
        for(int32 Impact=0;Impact<3&&!Muscle->IsPanelDetached(0);++Impact)Muscle->DamagePanels(Muscle->MaxHealth(),Front);
        if(!Muscle->IsPanelDetached(0)){Fail(TEXT("failed to detach the Muscle grille"));return;}
        // Keep the released grille out of the inspection camera's line of sight.
        for(TActorIterator<ACRPanelDebris> I(W);I;++I)if(I->GetOwner()==Muscle)I->SetActorHiddenInGame(true);
        GrilleTest=Muscle;
    }
    if(GrilleTest.IsValid()&&After>=479&&After<=486)
    {
        Look(GrilleTest->GetActorLocation()+FVector(100,0,15),FVector(530,-180,100));
        if(After==484)Shot(TEXT("08-muscle-grille-detached.png"));
    }
    if(bUnderbody&&After==494)
    {
        auto* Muscle=GrilleTest.Get();
        if(!Muscle){Fail(TEXT("missing Muscle grille fixture"));return;}
        Muscle->ShatterFromBomb();
        for(TActorIterator<ACRBombShard> I(W);I;++I)if(I->GetOwner()==Muscle&&I->bCharredHull)
        {
            Underside=*I;
            I->Body->SetSimulatePhysics(false);
            I->SetActorLocationAndRotation(I->GetActorLocation()+FVector(0,0,95),FRotator(0,0,158));
            break;
        }
        if(!Underside.IsValid()){Fail(TEXT("missing Muscle wreck underside fixture"));return;}
        Camera->GetCameraComponent()->SetFieldOfView(46);
    }
    if(Underside.IsValid())
    {
        Look(Underside->GetActorLocation()+FVector(-34,0,0),FVector(-460,220,300));
        if(After==500)Shot(TEXT("07-wreck-underside.png"));
    }
    if(After==503)
    {
        int32 Hulls=0,Shards=0;
        for(TActorIterator<ACRBombShard> I(W);I;++I)if(I->GetOwner()==Victim.Get()){Hulls+=I->bCharredHull;Shards+=!I->bCharredHull;}
        const bool OK=Victim->bBombShattered&&Hulls==1&&Shards>=3&&LostVictim>LostAttacker*2.f&&!Victim->Dents.IsEmpty();
        UE_LOG(LogTemp,Display,TEXT("CR_DERBY_QA completed=%d hulls=%d shards=%d"),OK,Hulls,Shards);
        FPlatformMisc::RequestExitWithStatus(false,OK?0:1);
    }
}
#endif
}

// Opt-in transient scene. Natural bot play, followed by localized damage and a
// controlled explosion; no map or gameplay state is saved by this recorder.
void CRFleetCombatQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
 if(FParse::Param(FCommandLine::Get(),TEXT("CRPairContactReview"))){PairContactReview(PC);return;}
 if(FParse::Param(FCommandLine::Get(),TEXT("CRDerbyReview"))){DerbyReview(PC);return;}
 if(!FParse::Param(FCommandLine::Get(),TEXT("CRFleetCombatQA")))return;
 auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());auto* S=W->GetGameState<ACRGameState>();if(!D||!S||W->GetTimeSeconds()<5)return;
 static int Frame=-1,DamageFrame=-1;
 static TWeakObjectPtr<ACameraActor> Camera;
 static TWeakObjectPtr<ACRDriver> Follow;
 static TWeakObjectPtr<ACRVehicle> Armored,Rocket;
 struct FBotRecord {TWeakObjectPtr<ACRDriver> Bot;FVector Last;double Travel=0;int Intents=0;};
 static TArray<FBotRecord> Records;
 static TArray<FString> Rows{TEXT("time,bot,style,intent,travel_cm,ability_uses,alive")};
 const FString Folder=FPaths::ProjectDir()/TEXT("Previews/FleetCombat-2026-11-01");
 auto Shot=[&](const FString& Name){FScreenshotRequest::RequestScreenshot(Folder/Name,false,false);};
 auto Aim=[&](FVector Target,FVector Offset){Camera->SetActorLocationAndRotation(Target+Offset,(-Offset).Rotation());PC->SetViewTarget(Camera.Get());};
 if(Frame<0)
 {
  FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./30);GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=30;
  PC->ConsoleCommand(TEXT("r.MotionBlurQuality 0"));PC->ConsoleCommand(TEXT("r.ScreenPercentage 100"));
  IFileManager::Get().MakeDirectory(*(Folder/TEXT("bots")),true);IFileManager::Get().MakeDirectory(*(Folder/TEXT("damage")),true);
  if(D->Vehicle)D->ExitVehicle(false);D->ProtectedUntil=W->GetTimeSeconds()+1000;D->SetActorLocation(FVector(-18000,-18000,300));D->SetActorHiddenInGame(true);D->SetActorEnableCollision(false);
  Camera=W->SpawnActor<ACameraActor>();Camera->GetCameraComponent()->SetFieldOfView(65);PC->SetViewTarget(Camera.Get());
  S->EndTime=W->GetTimeSeconds()+1000;
  int Retired=0;for(TActorIterator<ACRVehicle> I(W);I;++I)Retired+=I->Kind==ECRVehicleKind::Ram;
  for(TActorIterator<ACRDriver> I(W);I;++I)if(I->bBot&&!I->IsA<ACRMonkey>()){Records.Add({*I,I->GetActorLocation()});if(!Follow.IsValid()&&I->Vehicle)Follow=*I;}
  UE_LOG(LogTemp,Display,TEXT("CR_FLEET_REVIEW_BEGIN bots=%d retired_cars=%d"),Records.Num(),Retired);
  checkf(Records.Num()==14&&Retired==0,TEXT("Match roster must have 14 bots and no bulldozer"));Frame=0;
 }
 if(Frame<=750)
 {
  for(auto& R:Records)if(R.Bot.IsValid())
  {
   const FVector P=R.Bot->GetActorLocation();R.Travel+=FVector::Dist2D(P,R.Last);R.Last=P;R.Intents|=1<<int(R.Bot->BotIntent);
   if(Frame%30==0)Rows.Add(FString::Printf(TEXT("%.2f,%s,%d,%d,%.1f,%d,%d"),Frame/30.f,*R.Bot->GetName(),int(R.Bot->BotStyle),int(R.Bot->BotIntent),R.Travel,int(R.Bot->AIActions),!R.Bot->bDead));
  }
  if(!Follow.IsValid()||Follow->bDead||!Follow->Vehicle)
   for(auto& R:Records)if(R.Bot.IsValid()&&!R.Bot->bDead&&R.Bot->Vehicle){Follow=R.Bot;break;}
  const FVector Target=Follow.IsValid()?Follow->GetActorLocation():FVector::ZeroVector;
  Aim(Target+FVector(0,0,50),FVector(1350,-1800,1250));
  if(Frame%3==0)Shot(FString::Printf(TEXT("bots/frame-%04d.png"),Frame/3));
  if(Frame==750)
  {
   int Moving=0,Actions=0,Styles=0;double Travel=0;
   for(const auto& R:Records)if(R.Bot.IsValid()){Moving+=R.Travel>1000;Travel+=R.Travel;Actions+=R.Bot->AIActions;Styles|=1<<int(R.Bot->BotStyle);}
   UE_LOG(LogTemp,Display,TEXT("CR_FLEET_REVIEW_BOTS moving=%d/%d travel_cm=%.0f ability_uses=%d styles_mask=%d"),Moving,Records.Num(),Travel,Actions,Styles);
   FFileHelper::SaveStringArrayToFile(Rows,*(Folder/TEXT("bots.csv")));
   for(TActorIterator<ACRDriver> I(W);I;++I)if(*I!=D){I->SetActorTickEnabled(false);if(I->Vehicle){I->Vehicle->SetDriveInput(0,0);I->ExitVehicle(false);}I->SetActorHiddenInGame(true);I->SetActorEnableCollision(false);}
   for(TActorIterator<ACRVehicle> I(W);I;++I)I->Destroy();
   for(TActorIterator<ACRBombShard> I(W);I;++I)I->Destroy();
   FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
   auto Spawn=[&](FVector Pos,ECRVehicleKind Kind){auto* C=W->SpawnActor<ACRVehicle>(Pos,FRotator::ZeroRotator,P);C->Configure(Kind);C->ParkOnGround();return C;};
   Armored=Spawn(FVector(-1700,0,120),ECRVehicleKind::Armored);Rocket=Spawn(FVector(-1700,950,120),ECRVehicleKind::Rocket);DamageFrame=0;
  }
  ++Frame;return;
 }
 if(DamageFrame>=0)
 {
  const bool Blast=DamageFrame>=330;
  Aim(Blast?FVector(-1700,950,120):Armored->GetActorLocation()+FVector(0,0,50),Blast?FVector(1350,-1500,1150):FVector(620,-800,410));
  if(DamageFrame>0&&DamageFrame<=300&&DamageFrame%60==0)
  {
   const FVector Impact=Armored->GetActorTransform().TransformPosition(Armored->PanelHitPoint(0));
   Armored->Damage(28.f,Impact);
   UE_LOG(LogTemp,Display,TEXT("CR_FLEET_REVIEW_DAMAGE hit=%d health=%.1f wear=%d detached=%d dent_cm=%.2f"),DamageFrame/60,Armored->Health,int(Armored->PanelWear[0]),Armored->IsPanelDetached(0),Armored->Dents.IsEmpty()?0:Armored->Dents.Last().Push.Size());
  }
  if(DamageFrame==330)Rocket->ShatterFromBomb();
  if(DamageFrame%3==0)Shot(FString::Printf(TEXT("damage/frame-%04d.png"),DamageFrame/3));
  if(DamageFrame==570)
  {
   UE_LOG(LogTemp,Display,TEXT("CR_FLEET_REVIEW_OK"));FPlatformMisc::RequestExitWithStatus(false,0);
  }
  ++DamageFrame;
 }
#endif
}
