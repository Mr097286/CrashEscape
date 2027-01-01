#include "CRGame.h"
#include "CRPickups.h"
#include "CRBowl.h"
#include "CRConceptBowl.h"
#include "CRDrivingSurface.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "HAL/FileManager.h"
#include "CRCharacters.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "HAL/PlatformTime.h"
#include "CRMovingFleetData.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

#if !UE_BUILD_SHIPPING
namespace
{
double RequestedAt=0;
TWeakObjectPtr<UWorld> RequestedWorld;
TArray<TWeakObjectPtr<ACRVehicle>> OriginalCars;
bool Reported=false;
}
#endif
void CRLoadQARequest(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRFlowSmoke")))return;
    RequestedAt=FPlatformTime::Seconds();RequestedWorld=PC->GetWorld();Reported=false;OriginalCars.Reset();
    for(TActorIterator<ACRVehicle> It(PC->GetWorld());It;++It)OriginalCars.Add(*It);
    UE_LOG(LogTemp,Display,TEXT("CR_LOAD_QA_CLICK cars_before=%d"),OriginalCars.Num());
#endif
}
void CRLoadQATick(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!RequestedAt||Reported||PC->bMenuMap||!PC->GetPawn())return;
    Reported=true;auto* W=PC->GetWorld();int Bots=0,Cars=0,Pickups=0;TSet<int32> Styles;
    for(TActorIterator<ACRDriver> It(W);It;++It)if(It->bBot){++Bots;Styles.Add(It->ColorIndex);}
    for(TActorIterator<ACRVehicle> It(W);It;++It)++Cars;
    for(TActorIterator<ACRPowerup> It(W);It;++It)++Pickups;
    const auto* State=W->GetGameState<ACRGameState>();
    bool SameActors=W==RequestedWorld;
    for(auto Car:OriginalCars)SameActors&=Car.IsValid()&&Car->GetWorld()==W;
    const bool ExpectSame=FParse::Param(FCommandLine::Get(),TEXT("CRExpectInPlace"));
    const bool Valid=State&&!State->bLobby&&!State->bOver&&!State->bWaitingForHost&&State->EndTime-State->StartTime==240.f&&Bots==14&&Styles.Num()==CRCharacters::ModelCount&&Cars>=20&&Pickups>=60&&(!ExpectSame||SameActors);
    UE_LOG(LogTemp,Display,TEXT("CR_LOAD_QA_READY seconds=%.4f same_world=%d same_cars=%d bots=%d styles=%d cars=%d pickups=%d valid=%d"),FPlatformTime::Seconds()-RequestedAt,W==RequestedWorld,SameActors,Bots,Styles.Num(),Cars,Pickups,Valid);
    if(!Valid){UE_LOG(LogTemp,Error,TEXT("CR_LOAD_QA_FAILED"));FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}

#if !UE_BUILD_SHIPPING
void CRFleetPlaytestQA(ACRController* PC, ACRCharacterPreview* Preview, TFunctionRef<void()> Open,
    TFunctionRef<void(int32)> Select, TFunctionRef<void()> Start)
{
    struct FStart
    {
        TWeakObjectPtr<ACRVehicle> Car;
        FVector Position=FVector::ZeroVector;
        double MaxDistance=0;
        double CountdownMovement=0;
        double EarlyVerticalSpeed=0;
        uint8 PeakWheelContacts=0;
    };
    static TMap<TWeakObjectPtr<ACRDriver>,FStart> Participants;
    static int Stage=0,Index=0;
    static double Started=FPlatformTime::Seconds(),Requested=0,DoneAt=0,StartRequest=0;
    static bool SawCountdown=false;
    const double Now=FPlatformTime::Seconds();
    const auto Fail=[](const TCHAR* Reason)
    {
        UE_LOG(LogTemp,Error,TEXT("CR_PLAYTEST_FAILED %s"),Reason);
        FPlatformMisc::RequestExitWithStatus(false,1);
    };
    if(Now-Started>110){Fail(TEXT("Timeout"));return;}
    const auto Shot=[](const TCHAR* Name)
    {
        FString Folder=FPaths::ProjectDir();
        FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder);
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder,Name),true,false);
    };
    constexpr int Count=UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);
    if(Stage==0)
    {
        if(!PC->bMenuMap||PC->GetWorld()->GetTimeSeconds()<1)return;
        Open();
        Stage=1;
        return;
    }
    if(Stage==1&&Preview)
    {
        const int FleetIndex=(Index+Count-1)%Count;
        Requested=Now;
        Select(int32(CRMovingFleet::ActiveModels[FleetIndex].Kind));
        Stage=2;
        return;
    }
    if(Stage==2)
    {
        if(!Preview||!Preview->VehicleReady())return;
        const int FleetIndex=(Index+Count-1)%Count;
        UE_LOG(LogTemp,Display,TEXT("CR_PLAYTEST_PREVIEW pass=%d kind=%d latency_ms=%.1f"),
            Index/Count+1,int32(CRMovingFleet::ActiveModels[FleetIndex].Kind),(Now-Requested)*1000);
        if(Index==Count-1)Shot(TEXT("vehicle-selection.png"));
        if(++Index==2*Count)
        {
            Stage=3;
            Select(int32(ECRVehicleKind::Tesak));
        }
        else Stage=1;
        return;
    }
    if(Stage==3&&Preview&&Preview->VehicleReady())
    {
        Stage=4;
        StartRequest=Now;
        Start();
        return;
    }
    if(Stage==5)
    {
        if(Now>DoneAt+.6)FPlatformMisc::RequestExitWithStatus(false,0);
        return;
    }
    auto* World=PC->GetWorld();
    auto* Local=Cast<ACRDriver>(PC->GetPawn());
    const auto* Round=World->GetGameState<ACRGameState>();
    if(Stage!=4||PC->bMenuMap||!Local||!Local->Vehicle||!Round)return;
    const double RaceTime=Round->GetServerWorldTimeSeconds()-Round->StartTime;
    if(Participants.IsEmpty())
    {
        // The world-start timer aligns authored cars to the cooked bank first.
        // Sample the stationary countdown after that one-time placement.
        if(Round->IsStarting()&&RaceTime<-2.75)return;
        for(TActorIterator<ACRDriver> It(World);It;++It)
            if(It->Vehicle&&!It->IsA<ACRMonkey>())
                Participants.Add(*It,{It->Vehicle,It->Vehicle->GetActorLocation()});
        UE_LOG(LogTemp,Display,TEXT("CR_PLAYTEST_MATCH_READY seats=%d elapsed_ms=%.1f race_time=%.2f"),
            Participants.Num(),(Now-StartRequest)*1000,RaceTime);
        if(Participants.Num()!=15){Fail(TEXT("Starting cars are not occupied by all participants"));return;}
    }
    if(Round->IsStarting()&&!SawCountdown)
    {
        SawCountdown=true;
        Shot(TEXT("countdown.png"));
    }
    for(auto& Entry:Participants)
    {
        auto& Sample=Entry.Value;
        if(!Sample.Car.IsValid())continue;
        const FVector Position=Sample.Car->GetActorLocation();
        const double Distance=FVector::Dist2D(Position,Sample.Position);
        if(Round->IsStarting())Sample.CountdownMovement=FMath::Max(Sample.CountdownMovement,FVector::Dist(Position,Sample.Position));
        else Sample.MaxDistance=FMath::Max(Sample.MaxDistance,Distance);
        if(RaceTime>=0&&RaceTime<1.3)
        {
            Sample.EarlyVerticalSpeed=FMath::Max(Sample.EarlyVerticalSpeed,FMath::Abs(Sample.Car->GetVelocity().Z));
            Sample.PeakWheelContacts=FMath::Max(Sample.PeakWheelContacts,Sample.Car->GroundedWheels);
        }
    }
    if(RaceTime<12)return;
    int MovingBots=0,Supported=0;
    double CountdownDrift=0,PeakVertical=0;
    for(const auto& Entry:Participants)
    {
        const auto& Sample=Entry.Value;
        CountdownDrift=FMath::Max(CountdownDrift,Sample.CountdownMovement);
        PeakVertical=FMath::Max(PeakVertical,Sample.EarlyVerticalSpeed);
        Supported+=Sample.PeakWheelContacts>=2;
        if(Entry.Key.IsValid()&&Entry.Key->bBot)
        {
            MovingBots+=Sample.MaxDistance>350;
            UE_LOG(LogTemp,Display,TEXT("CR_PLAYTEST_BOT kind=%d moved_cm=%.0f contacts=%d vertical_cmps=%.0f"),
                Sample.Car.IsValid()?int32(Sample.Car->Kind):-1,Sample.MaxDistance,Sample.PeakWheelContacts,Sample.EarlyVerticalSpeed);
        }
    }
    UE_LOG(LogTemp,Display,TEXT("CR_PLAYTEST_MATCH bots_moving=%d/14 supported=%d/15 countdown_drift_cm=%.1f first_second_vertical_cmps=%.0f"),
        MovingBots,Supported,CountdownDrift,PeakVertical);
    if(!SawCountdown||CountdownDrift>5||MovingBots!=14||Supported!=15||PeakVertical>750)
    {
        Fail(TEXT("Arena movement or wheel support regression"));
        return;
    }
    Shot(TEXT("arena-after-start.png"));
    Stage=5;
    DoneAt=Now;
    UE_LOG(LogTemp,Display,TEXT("CR_PLAYTEST_OK"));
}
#endif

#if !UE_BUILD_SHIPPING
// Drive the local controller through the production input path. Bots, terrain,
// collision, pickups and damage remain active in the original arena.
void CRTrafficQATick(ACRController* Controller,float& Throttle,float& Steering)
{
    auto* World=Controller->GetWorld();
    auto* Driver=Cast<ACRDriver>(Controller->GetPawn());
    auto* Round=World->GetGameState<ACRGameState>();
    if(!Driver||!Round||Round->bLobby||Round->bWaitingForHost)return;
    struct FCarSample
    {
        float FastestRise=0,LongestStall=0,StallSince=-1;
        double MaxAboveSurface=0,MaxTravel=0;
        FVector Spawn=FVector::ZeroVector,Last=FVector::ZeroVector;
        float LastLog=-20;
        bool bCounted=false;
    };
    static TMap<TWeakObjectPtr<ACRVehicle>,FCarSample> Cars;
    static bool Started=false;
    static int32 Launches=0,StartBots=0,StartCars=0,Stalls=0,NextFrame=0,Route=0,SeatColliders=0;
    static double PlayerTravel=0;
    static float NextPlayerRecovery=0,PlayerRimBlockedSince=-1;
    static int32 PlayerRecoveries=0;
    static bool PlayerRecoveryPending=false;
    static float LastSample=-10;
    static FVector LastPlayer=FVector::ZeroVector;
    static FVector Waypoints[]={FVector(-1800,1200,0),FVector(3400,1800,0),FVector(5800,-3800,0),FVector(-3600,-4200,0),FVector(-5000,3000,0)};
    const float Time=Round->GetServerWorldTimeSeconds()-Round->StartTime;
    const auto Shot=[](const TCHAR* Name)
    {
        FString Folder;
        if(FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder))
            FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder,Name),true,false);
    };
    if(!Started)
    {
        if(!Driver->Vehicle)return;
        Started=true;
        FApp::SetFixedDeltaTime(1./60.);
        FApp::SetUseFixedTimeStep(true);
        LastPlayer=Driver->Vehicle->GetActorLocation();
        for(TActorIterator<ACRVehicle> It(World);It;++It)++StartCars;
        for(TActorIterator<ACRDriver> It(World);It;++It)
        {
            if(!It->Vehicle||It->IsA<ACRMonkey>())continue;
            if(It->bBot)++StartBots;
            if(It->GetCapsuleComponent()->IsPhysicsStateCreated()||It->GetActorEnableCollision())
            {
                ++SeatColliders;
                UE_LOG(LogTemp,Warning,TEXT("CR_TRAFFIC_SEAT_COLLIDER driver=%s car=%s rigid=%d"),*It->GetName(),*It->Vehicle->GetName(),It->Vehicle->UsesRigidBody()?1:0);
            }
        }
        UE_LOG(LogTemp,Display,TEXT("CR_TRAFFIC_START kind=%d cars=%d bots_seated=%d seat_colliders=%d"),int32(Driver->Vehicle->Kind),StartCars,StartBots,SeatColliders);
        Shot(TEXT("01-countdown.png"));
    }
    if(Time<0)return;
    if(auto* PlayerCar=Driver->Vehicle.Get();PlayerCar&&PlayerCar->Health>0&&!Round->bOver)
    {
        const FVector Location=PlayerCar->GetActorLocation();
        PlayerTravel+=FMath::Min(200.,FVector::Dist2D(Location,LastPlayer));
        LastPlayer=Location;
        if(FVector::DistSquared2D(Location,Waypoints[Route])<FMath::Square(850.))
            Route=(Route+1)%UE_ARRAY_COUNT(Waypoints);
        const FVector Direction=(Waypoints[Route]-Location).GetSafeNormal2D();
        const double Forward=FVector::DotProduct(Direction,PlayerCar->GetActorForwardVector().GetSafeNormal2D());
        const double Side=FVector::DotProduct(Direction,PlayerCar->GetActorRightVector().GetSafeNormal2D());
        Steering=Time<.85f?0.f:FMath::Clamp(float(Side)*1.8f,-1.f,1.f);
        Throttle=Time<.85f?1.f:Forward<-.12?-.65f:FMath::Lerp(.54f,1.f,FMath::Max(0.f,float(Forward)));
        if(Throttle<0)Steering=-Steering;
        const float Speed=PlayerCar->GetVelocity().Size();
        const bool StrandedOnRoof=PlayerCar->GetActorUpVector().Z<.2f&&Speed<125.f;
        const bool StoppedAtRim=Speed<85.f&&FMath::Abs(ACRBowl::BoundaryDistance(Location))<310.f;
        if(!StoppedAtRim)PlayerRimBlockedSince=-1;
        else if(PlayerRimBlockedSince<0)PlayerRimBlockedSince=Time;
        const bool StrandedAtRim=StoppedAtRim&&Time-PlayerRimBlockedSince>1.5f;
        if(PlayerRecoveryPending&&PlayerCar->RecoveryReadyAt>Driver->Time())
        {
            ++PlayerRecoveries;
            UE_LOG(LogTemp,Display,TEXT("CR_TRAFFIC_PLAYER_RECOVERED time=%.2f"),Time);
            PlayerRecoveryPending=false;
            PlayerRimBlockedSince=-1;
            Route=(Route+1)%UE_ARRAY_COUNT(Waypoints);
        }
        if(StrandedOnRoof||StrandedAtRim)
        {
            Throttle=Steering=0;
            if(Time>=NextPlayerRecovery&&Driver->Time()>=PlayerCar->RecoveryReadyAt)
            {
                Driver->SetRecoveryHeld(true);
                NextPlayerRecovery=Time+2.8f;
                PlayerRecoveryPending=Driver->RecoveryStartedAt>=0;
            }
        }
        else if(PlayerRecoveryPending)
        {
            Driver->SetRecoveryHeld(false);
            PlayerRecoveryPending=false;
        }
    }
    else Throttle=Steering=0;
    const bool SampleGround=Time-LastSample>=.20f;
    if(SampleGround)LastSample=Time;
    for(TActorIterator<ACRVehicle> It(World);It;++It)
    {
        const auto* Car=*It;
        if(Car->bBombShattered||Car->IsTeleporting())continue;
        const FVector Location=Car->GetActorLocation();
        const FVector Velocity=Car->GetVelocity();
        auto& Data=Cars.FindOrAdd(*It);
        if(!Data.bCounted){Data.bCounted=true;Data.Spawn=Data.Last=Location;}
        Data.MaxTravel=FMath::Max(Data.MaxTravel,FVector::Dist2D(Location,Data.Spawn));
        Data.FastestRise=FMath::Max(Data.FastestRise,float(Velocity.Z));
        const bool BadLaunch=Velocity.Z>1550&&Time>0&&Car->SpringFlightUntil<=World->GetTimeSeconds();
        if(BadLaunch&&Time-Data.LastLog>2.5f)
        {
            Data.LastLog=Time;
            ++Launches;
            UE_LOG(LogTemp,Display,TEXT("CR_TRAFFIC_LAUNCH time=%.2f actor=%s kind=%d xyz=%s vel=%s contacts=%d active=%d"),
                Time,*Car->GetName(),int32(Car->Kind),*Location.ToCompactString(),*Velocity.ToCompactString(),Car->GroundedWheels,Car->Driver?1:0);
        }
        if(SampleGround)
        {
            FHitResult Ground;
            const FCollisionQueryParams Params(SCENE_QUERY_STAT(TrafficQA),false,Car);
            if(World->LineTraceSingleByObjectType(Ground,Location+FVector(0,0,50),Location-FVector(0,0,30000),FCollisionObjectQueryParams(ECC_WorldStatic),Params)&&Ground.ImpactNormal.Z>.4f)
                Data.MaxAboveSurface=FMath::Max(Data.MaxAboveSurface,Location.Z-Ground.ImpactPoint.Z);
        }
        const bool WantsDrive=Car->Driver&&Car->Health>0&&!Car->IsEngineDisabled()&&!Car->bHandbrake
            &&FMath::Abs(Car->ThrottleInput)>.30f;
        if(Time>3&&WantsDrive&&Velocity.Size2D()<85)
        {
            if(Data.StallSince<0)Data.StallSince=Time;
            const float Duration=Time-Data.StallSince;
            if(Duration>=5.f&&Data.LongestStall<5.f)
            {
                ++Stalls;
                UE_LOG(LogTemp,Display,TEXT("CR_TRAFFIC_STALL time=%.2f actor=%s kind=%d xyz=%s contacts=%d upright=%.2f gear=%d throttle=%.2f steering=%.2f intent=%d bot=%d"),
                    Time,*Car->GetName(),int32(Car->Kind),*Location.ToCompactString(),Car->GroundedWheels,Car->GetActorUpVector().Z,
                    int32(Car->CurrentGear),Car->ThrottleInput,Car->SteeringInput,int32(Car->Driver->BotIntent),Car->Driver->bBot);
            }
            Data.LongestStall=FMath::Max(Data.LongestStall,Duration);
        }
        else Data.StallSince=-1;
        Data.Last=Location;
    }
    constexpr float PictureAt[]={4,18,40,72,115};
    const TCHAR* PictureNames[]={TEXT("02-start.png"),TEXT("03-traffic.png"),TEXT("04-driving.png"),TEXT("05-late-traffic.png"),TEXT("06-late-match.png")};
    if(NextFrame<UE_ARRAY_COUNT(PictureAt)&&Time>=PictureAt[NextFrame]){Shot(PictureNames[NextFrame]);++NextFrame;}
    float Duration=100;
    FParse::Value(FCommandLine::Get(),TEXT("CRTrafficSeconds="),Duration);
    if(Time<Duration&&!Round->bOver)return;
    float Peak=0,Longest=0;
    double Highest=0;
    for(const auto& Pair:Cars)
    {
        Peak=FMath::Max(Peak,Pair.Value.FastestRise);
        Longest=FMath::Max(Longest,Pair.Value.LongestStall);
        Highest=FMath::Max(Highest,Pair.Value.MaxAboveSurface);
    }
    UE_LOG(LogTemp,Display,TEXT("CR_TRAFFIC_FINISH seconds=%.1f cars=%d seated=%d launch_events=%d stalls=%d peak_rise=%.0f highest_above_surface=%.0f longest_stall=%.2f player_travel=%.0f player_recoveries=%d"),
        Time,Cars.Num(),StartBots,Launches,Stalls,Peak,Highest,Longest,PlayerTravel,PlayerRecoveries);
    FPlatformMisc::RequestExitWithStatus(false,StartCars>=20&&StartBots==14&&SeatColliders==0&&Launches==0&&Time>=Duration-1&&PlayerTravel>1500?0:1);
}
#endif

#if !UE_BUILD_SHIPPING
void CRConceptBowlReview(UWorld* W)
{
    if(!CRConceptBowl::IsActive(W)||!FParse::Param(FCommandLine::Get(),TEXT("CRConceptBowlReview")))return;
    auto* PC=Cast<ACRController>(W->GetFirstPlayerController());
    auto* Player=PC?Cast<ACRDriver>(PC->GetPawn()):nullptr;
    const auto* Round=W->GetGameState<ACRGameState>();
    if(!Player||!Round)return;
    static TWeakObjectPtr<ACameraActor> Overview;
    static TMap<TWeakObjectPtr<ACRVehicle>,FVector> Starts;
    static TSet<TWeakObjectPtr<ACRVehicle>> MovedCars;
    static int32 Stage=0;
    static float At=0;
    static FVector PlayerStart;
    const float Now=W->GetTimeSeconds();
    const FString Folder=FPaths::ProjectDir()/TEXT("Previews/BowlConcept-2026-11-13");
    auto Fail=[](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_CONCEPT_QA_FAILED %s"),Why);FPlatformMisc::RequestExitWithStatus(false,1);};
    auto Trace=[W](const FVector& P,FHitResult& H)
    {
        return W->LineTraceSingleByObjectType(H,P+FVector(0,0,70),P-FVector(0,0,70),FCollisionObjectQueryParams(ECC_WorldStatic));
    };
    if(Stage>=4&&Stage<=6)
        for(const auto& Entry:Starts)
            if(Entry.Key.IsValid()&&FVector::Dist2D(Entry.Key->GetActorLocation(),Entry.Value)>360)MovedCars.Add(Entry.Key);
    if(Stage==0&&Now>.55f)
    {
        for(TActorIterator<ACameraActor> It(W);It;++It)if(It->ActorHasTag(TEXT("CR_ConceptOverview"))){Overview=*It;break;}
        if(!Overview.IsValid()){Fail(TEXT("Missing overview camera"));return;}
        int32 Seated=0,Bots=0,Supported=0;
        for(TActorIterator<ACRVehicle> It(W);It;++It)
        {
            auto* Car=*It;
            Starts.Add(Car,Car->GetActorLocation());
            Seated+=Car->Driver!=nullptr; Bots+=Car->Driver&&Car->Driver->bBot;
            int32 Contacts=0;
            bool Front=false,Rear=false;
            const float SuspensionReach=38.f*FMath::Abs(Car->GetActorScale3D().Z);
            for(int32 I=0;I<Car->WheelCount();++I)
            {
                FHitResult Hit;
                const FVector Local=Car->PhysicsContact(I);
                const FVector Foot=Car->GetActorTransform().TransformPosition(Local);
                if(Trace(Foot,Hit)&&Hit.ImpactNormal.Z>.98f&&Hit.ImpactPoint.Z>=Foot.Z-SuspensionReach&&Hit.ImpactPoint.Z<=Foot.Z+12)
                {
                    ++Contacts;
                    Front|=Local.X>0;
                    Rear|=Local.X<0;
                }
            }
            if(!Front||!Rear||Contacts<3)
                UE_LOG(LogTemp,Warning,TEXT("CR_CONCEPT_START_CONTACT kind=%d wheels=%d front=%d rear=%d"),int32(Car->Kind),Contacts,Front,Rear);
            Supported+=Front&&Rear&&Contacts>=3;
        }
        TActorIterator<ACRBowl> Bowl(W);
        if(!Bowl){Fail(TEXT("Missing arena surface"));return;}
        const FCollisionQueryParams TerrainQuery(SCENE_QUERY_STAT(ConceptBowlQA),true);
        double MaxError=0,MinNormal=1;
        for(int32 I=0;I<24;++I)
            for(float R:{0.f,.2f,.5f,CRConceptBowl::StartRing,.78f,.80f,.92f,.98f})
            {
                const FVector P=CRConceptBowl::Point((I+.5f)*2*PI/24,R);
                FHitResult Hit;
                if(!Bowl->TraceSurface(Hit,P+FVector(0,0,70),P-FVector(0,0,70),TerrainQuery)){Fail(TEXT("Missing dirt or bank collision"));return;}
                const auto Expected=R<CRConceptBowl::DirtEdge?CRSurface::Dirt:CRSurface::Asphalt;
                if(CRSurface::At(Hit)!=Expected){Fail(TEXT("Incorrect grip surface"));return;}
                MaxError=FMath::Max(MaxError,FMath::Abs(Hit.ImpactPoint.Z-P.Z));
                if(R<CRConceptBowl::DirtEdge)MinNormal=FMath::Min(MinNormal,Hit.ImpactNormal.Z);
            }
        const float Depth=-CRConceptBowl::HeightAt(FVector::ZeroVector);
        UE_LOG(LogTemp,Display,TEXT("CR_CONCEPT_GRID cars=%d seated=%d bots=%d supported=%d depth_cm=%.1f terrain_error_cm=%.2f min_dirt_up=%.3f"),
            Starts.Num(),Seated,Bots,Supported,Depth,MaxError,MinNormal);
        if(Starts.Num()!=15||Seated!=15||Bots!=14||Supported!=15||Depth<115||Depth>155||MaxError>4||MinNormal<.99)
        {Fail(TEXT("Start grid or terrain mismatch"));return;}
        IFileManager::Get().MakeDirectory(*Folder,true);
        PC->ConsoleCommand(TEXT("r.MotionBlurQuality 0"));
        PC->SetViewTarget(Overview.Get());
        for(TActorIterator<ACRPowerup> It(W);It;++It)It->SetActorHiddenInGame(true);
        PlayerStart=Player->Vehicle->GetActorLocation();
        Stage=1;At=Now;
    }
    else if(Stage==1&&Now>At+.35f)
    {
        FScreenshotRequest::RequestScreenshot(Folder/TEXT("01-overview.png"),false,false);
        Stage=2;At=Now;
    }
    else if(Stage==2&&Now>At+.3f)
    {
        PC->SetViewTarget(Player);
        for(TActorIterator<ACRPowerup> It(W);It;++It)It->SetActorHiddenInGame(false);
        Stage=3;
    }
    else if(Stage==3&&!Round->IsStarting())
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Pressed,1.f));
        Stage=4;At=Now;
    }
    else if(Stage==4&&Now>At+1.5f)
    {
        if(!Player->Vehicle||CRConceptBowl::Radius(Player->Vehicle->GetActorLocation())>.63f){Fail(TEXT("Player failed to enter the bowl"));return;}
        FScreenshotRequest::RequestScreenshot(Folder/TEXT("02-driving-hud.png"),true,false);
        Stage=5;
    }
    else if(Stage==5&&Now>At+2.2f)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Released,0.f));
        Stage=6;
    }
    else if(Stage==6&&(MovedCars.Num()==15||Now>At+8.f))
    {
        const int32 Moved=MovedCars.Num();
        const FVector P=Player->Vehicle?Player->Vehicle->GetActorLocation():Player->GetActorLocation();
        const float Run=FVector::Dist2D(P,PlayerStart);
        UE_LOG(LogTemp,Display,TEXT("CR_CONCEPT_DRIVE moved=%d player_run_cm=%.1f player_ground_cm=%.1f"),Moved,Run,CRConceptBowl::HeightAt(P));
        if(Moved!=15)
            for(const auto& Entry:Starts)
                if(Entry.Key.IsValid()&&!MovedCars.Contains(Entry.Key))UE_LOG(LogTemp,Warning,TEXT("CR_CONCEPT_STALLED kind=%d pos=%s"),int32(Entry.Key->Kind),*Entry.Key->GetActorLocation().ToCompactString());
        if(Moved!=15||Run<650){Fail(TEXT("Cars failed to leave their starts"));return;}
        Stage=7;At=Now;
    }
    else if(Stage==7&&Now>At+.35f)
    {
        UE_LOG(LogTemp,Display,TEXT("CR_CONCEPT_QA_OK"));
        FPlatformMisc::RequestExitWithStatus(false,0);
        Stage=8;
    }
}
#endif
