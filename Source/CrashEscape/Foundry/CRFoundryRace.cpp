#include "CRFoundryRace.h"
#include "CRFoundryRoad.h"
#include "CRFoundryContact.h"
#include "CRTrackFork.h"
#include "CRRaceTyres.h"
#include "CRRaceWeapons.h"
#include "../CRPassBomb.h"
#include "../CRVehicleContactDiagnostics.h"
#include "CRFoundryRules.h"
#include "CRFoundryProgress.h"
#include "../CRGame.h"
#include "../CRMovingFleetData.h"
#include "../CRBonnetCuts.h"
#include "../CRFleetPanelData.h"
#include "../CRGameplayExperiments.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"
#include "../CRVehicleSize.h"
#include "../CRDriveProfiles.h"
#include "../CRPolishFX.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

ACRFoundryRace::ACRFoundryRace()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("RaceOrigin")));
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PostPhysics;
}
void ACRFoundryRace::IceImpact(ACRVehicle& V,UPrimitiveComponent* Surface,double Closing)
{
    if(Track.Polar&&bReady&&!bFinished&&Elapsed>0.f)CRPolarIce::Impact(IceRoad,V,Surface,Elapsed,Closing);
}

void ACRFoundryRace::StartRace(int32 VehicleKind)
{
    using namespace CRFoundryRules;
    if(!HasAuthority()||bReady||Field.Num())return;
    UWorld* W=GetWorld();Track=FCRTrack(W);
    TotalLaps=Laps(Track.River,Track.Polar);
    APlayerController* PC=W->GetFirstPlayerController();
    ACRDriver* Player=PC?Cast<ACRDriver>(PC->GetPawn()):nullptr;
    ACRGameState* State=W->GetGameState<ACRGameState>();
    if(!State||!Player){UE_LOG(LogTemp,Error,TEXT("CR_FOUNDRY_GRID no driver or game state"));return;}
    State->bLobby=State->bOver=State->bWaitingForHost=false;
    State->Alive=Count;
    State->StartTime=State->GetServerWorldTimeSeconds()+3.f;
    if(!CRMovingFleet::IsSelectable(VehicleKind))VehicleKind=int32(ECRVehicleKind::Tesak);
#if !UE_BUILD_SHIPPING
    bTestDriver=FParse::Param(FCommandLine::Get(),TEXT("CRFoundryPilot"));
    if(bTestDriver&&FParse::Param(FCommandLine::Get(),TEXT("CRFoundryQA")))
    {
        FParse::Value(FCommandLine::Get(),TEXT("CRForkQA="),ForkCheck);
        FParse::Value(FCommandLine::Get(),TEXT("CRHeatQA="),QAHeat);
        FParse::Value(FCommandLine::Get(),TEXT("CRReverseQA="),QAReversal);
        bMainCheck=FParse::Param(FCommandLine::Get(),TEXT("CRMainLine"));
        if(QAReversal<1||QAReversal>2)QAReversal=0;
        if(ForkCheck<1||ForkCheck>(Track.River?2:1))ForkCheck=0;
    }
    bTrapTest=FParse::Param(FCommandLine::Get(),TEXT("CRFoundryQA"))&&FParse::Param(FCommandLine::Get(),TEXT("CRFoundryTrapQA"));
    bRoofTest=FParse::Param(FCommandLine::Get(),TEXT("CRFoundryQA"))&&FParse::Param(FCommandLine::Get(),TEXT("CRFoundryRoofQA"));
    bBenchmark=bTestDriver&&FParse::Param(FCommandLine::Get(),TEXT("CRFoundryQA"))&&FParse::Param(FCommandLine::Get(),TEXT("CRFoundryBench"));
#endif
    constexpr int32 Fleet[]={12,11,13,1,14,15,23,24,25,19};
    static const TCHAR* Callsigns[]={TEXT("Фокс"),TEXT("Поршень"),TEXT("Точка"),TEXT("Шпиль"),TEXT("Компас"),TEXT("Холод"),TEXT("Стрела"),TEXT("Ты"),TEXT("Тайга"),TEXT("Дым"),TEXT("Каска"),TEXT("Кай"),TEXT("Безумец"),TEXT("Шорох"),TEXT("Скай")};
    TArray<int32> Grid;
    for(int32 Kind:Fleet)if(Kind!=VehicleKind)Grid.Add(Kind);
    for(int32 I=0;Grid.Num()<Count-1;I++)Grid.Add(Fleet[(VehicleKind*3+6+I*3)%10]);
    Grid.Insert(VehicleKind,Human);
    int32 Seed=FMath::Rand();
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("CRFoundryQA")))Seed=47395;
#endif
#if !UE_BUILD_SHIPPING
    if(QAHeat>0)
    {
        constexpr int FleetSize=UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);
        QAHeat=FMath::Clamp(QAHeat,1,2);
        for(int I=0;I<Count;++I)Grid[I]=int(CRMovingFleet::ActiveModels[((QAHeat-1)*Count+I)%FleetSize].Kind);
    }
#endif
    // First contact otherwise blocks the game thread while it loads the
    // panels and split bonnet. Load the unique grid models in one batch
    // before cars spawn so mesh compilation can overlap grid creation.
    if(FApp::CanEverRender()&&GetNetMode()!=NM_DedicatedServer)
    {
        const double Start=FPlatformTime::Seconds();
        TArray<FSoftObjectPath> Meshes;
        const bool Panels=CRGameplay::Enabled(W,CRGameplay::PanelDamage);
        for(int32 Kind:Grid)
        {
            const auto Type=ECRVehicleKind(Kind);
            if(Panels&&CRFleetPanels::HasImpactParts(Type))
            {
                if(const auto* Layout=CRFleetPanels::Find(Type))
                    for(const auto& Part:Layout->Parts)
                        if(Part.Path)Meshes.AddUnique(FSoftObjectPath(Part.Path));
            }
            if(const auto* Cut=CRBonnetCuts::Find(Kind))
            {
                for(bool Lid:{false,true})
                {
                    const FString Path=Cut->Asset(Lid);
                    Meshes.AddUnique(FSoftObjectPath(Path+TEXT(".")+FPackageName::GetShortName(Path)));
                }
            }
        }
        if(!Meshes.IsEmpty())
        {
            GridDamageMeshes=UAssetManager::GetStreamableManager().RequestSyncLoad(
                Meshes,false,TEXT("Foundry grid damage"));
            int32 Ready=0;
            for(const auto& Path:Meshes)if(Path.ResolveObject())++Ready;
            UE_LOG(LogTemp,Display,TEXT("CR_GRID_DAMAGE ready=%d requested=%d seconds=%.3f"),
                Ready,Meshes.Num(),FPlatformTime::Seconds()-Start);
        }
    }
    Field.Reserve(Count);
    for(int32 I=0;I<Count;I++)
    {
        FEntry& E=Field.AddDefaulted_GetRef();
        E.Slot=I;E.Kind=Grid[I];
        E.Random.Initialize(Seed^(I*39527));
        E.BotToolAt=9.f+I*.2f;
        E.Distance=E.BestDistance=E.ReturnD=GridDistance(I);
        E.GridLane=E.Right=GridOffset(I);
#if !UE_BUILD_SHIPPING
        // Short approach test: spawn on ordinary tarmac. No changes to
        // velocity, inputs or suspension after the countdown.
        if(I==Human&&QAReversal)
        {
            const double Target=BlinkAt(QAReversal-1,Track.River,Track.Polar)*Track.Length();
            E.Distance=E.BestDistance=E.ReturnD=Target-6800.;
            E.GridLane=E.Right=QAReversal==1?-460.:460.;
            for(double Gate:Gates)if(E.Distance>Gate*Track.Length())++E.Passed;
        }
        if(I==Human&&ForkCheck)
        {
            const auto Fork=Track.Polar?CRTrackFork::FPath{.144*Track.Length(),.16*Track.Length(),1.}:CRTrackFork::Path(Track.River,ForkCheck-1,Track.Length());
            E.Distance=E.BestDistance=E.ReturnD=Fork.Start-11200.;
            E.GridLane=E.Right=Fork.Sign*590.;
            for(double Gate:Gates)if(E.Distance>Gate*Track.Length())++E.Passed;
        }
#endif
        E.DesiredLane=float(E.GridLane);
        E.StartDelay=I==Human?0.f:.07f+.105f*(I/3)+.023f*(I%3);
        if(I==Human)E.Driver=Player;
        else
        {
            const FTransform Pose(Track.Rotation(E.Distance),Track.Point(E.Distance,E.Right,215.));
            ACRDriver* PilotPawn=W->SpawnActorDeferred<ACRDriver>(ACRDriver::StaticClass(),Pose,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            if(PilotPawn)
            {
                PilotPawn->bBot=true;
                PilotPawn->AutoPossessAI=EAutoPossessAI::Disabled;
                PilotPawn->ColorIndex=uint8(I);
                PilotPawn->ParticipantName=Callsigns[I];
                PilotPawn->FinishSpawning(Pose);
                E.Driver=PilotPawn;
            }
        }
        if(!Reposition(E,true,true))
        {
            UE_LOG(LogTemp,Error,TEXT("CR_FOUNDRY_GRID seat failed slot=%d model=%d"),I,E.Kind);
            Hint=TEXT("Не удалось подготовить стартовую решётку");
            return;
        }
    }
    PC->SetControlRotation(Track.Rotation(Field[Human].Distance));
    BuildDevices();
    CRRaceTyres::Build(this);
    if(Track.Polar)
    {
        CRPolarIce::Build(*this,IceRoad);
        CRPolarSlide::Build(*this,Avalanche);
        CRPortSnowmen::Build(*this,Snowmen);
    }
    bReady=true;
    PlayerDistance=Field[Human].Distance;
    UE_LOG(LogTemp,Display,TEXT("CR_FOUNDRY_GRID entries=%d player=%d length=%.2f laps=%d"),Field.Num(),Field[Human].Kind,Track.Length(),TotalLaps);
}

ACRVehicle* ACRFoundryRace::PlayerCar() const
{
    return Field.IsValidIndex(CRFoundryRules::Human)?Field[CRFoundryRules::Human].Car.Get():nullptr;
}
void ACRFoundryRace::GetRacerLocations(TArray<FVector>& Out) const
{
    Out.Reset(Field.Num());
    for(const FEntry& E:Field)if(E.Car.IsValid()&&!E.FinishPlace)Out.Add(E.Car->GetActorLocation());
}
void ACRFoundryRace::Notify(const FString& Text,float Seconds)
{
    Hint=Text;HintUntil=Elapsed+Seconds;
}
float ACRFoundryRace::TrapOpen(int32 Index,float RaceTime){return CRFoundryRules::Opening(Index,RaceTime);}

bool ACRFoundryRace::Reposition(FEntry& E,bool AtStart,bool Rebuild)
{
    using namespace CRFoundryRules;
    ACRDriver* D=E.Driver.Get();
    if(!D)return false;
    ACRVehicle* V=E.Car.Get();
    const double L=Track.Length();
    double Side=E.GridLane;
    if(!AtStart)
    {
        // Find space at the current station. No bonus metres, gates or pickups.
        bool Free=false;
        for(double Lane:{0.,-380.,380.,-695.,695.})
        {
            bool Busy=false;
            for(const FEntry& Other:Field)
            {
                if(&E==&Other||Other.FinishPlace||!Other.Car.IsValid())continue;
                // Reserve enough room for a car closing from behind during the
                // recovery. A space that is free now can be occupied next tick.
                const double Long=Shortest(Other.Distance-E.ReturnD,L);
                if(Long>810.||Long< -2450.||FMath::Abs(Other.Right-Lane)>900.)continue;
                const auto Road=Track.Rotation(E.ReturnD);
                const auto Speed=Road.UnrotateVector(Other.Car->GetVelocity());
                const double SideGap=Other.Right-Lane;
                const double Closest=FMath::Clamp(-SideGap/FMath::Max(FMath::Abs(Speed.Y),1.)*FMath::Sign(Speed.Y),0.,.36);
                if(Long+FMath::Max(0.,Speed.X)*.36> -810.&&FMath::Abs(SideGap+Speed.Y*Closest)<360.){Busy=true;break;}
            }
            if(!Busy){Free=true;Side=Lane;break;}
        }
        if(!Free)return false;
    }
    // Start at tyre height even on the first frame of a deferred spawn.
    const FRotator Heading=Track.Rotation(E.ReturnD);
    const auto* Model=CRMovingFleet::Find(ECRVehicleKind(E.Kind));
    double Radius=0.;
    if(Model)for(const auto& Contact:Model->Contacts)Radius=FMath::Max(Radius,-Contact.Z);
    const double Height=Radius*CRVehicleSize::Scale(E.Kind)/FMath::Max(.65,Heading.Quaternion().GetAxisZ().Z);
    const FTransform Pose(Heading,Track.Point(E.ReturnD,Side,AtStart&&Model?Height:154.));
    if(!AtStart&&V)ClearLines(V);
    if(!V||V->bBombShattered)
    {
        if(V){V->Driver=nullptr;V->Destroy();}
        D->Vehicle=nullptr;
        V=GetWorld()->SpawnActorDeferred<ACRVehicle>(ACRVehicle::StaticClass(),Pose,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if(!V)return false;
        V->Kind=ECRVehicleKind(E.Kind);
        V->bOnFoundryGrid=true;
        V->Tags.Add(TEXT("CR_FoundryCar"));
        V->FinishSpawning(Pose);
        E.Car=V;
    }
    else
    {
        V->SetActorLocationAndRotation(Pose.GetLocation(),Pose.GetRotation(),false,nullptr,ETeleportType::TeleportPhysics);
        if(Rebuild)V->Configure(ECRVehicleKind(E.Kind));
    }
    E.WaterUntil=0;
    V->OilUntil=0;
    V->SetDriveInput(0,0);
    V->bHandbrake=false;
    V->CurrentGear=0;
    V->GearShiftUntil=0;
    V->FrontSteerAngle=0;
    V->bOnFoundryGrid=true;V->DraftStrength=0;
    if(Rebuild&&E.Slot==Human)CRFoundryProgress::ApplyStyle(V);
    V->ParkOnGround();
    E.LastBody=V->CabinCollision->GetComponentTransform();
    V->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
    V->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
    V->Collision->WakeAllRigidBodies();
    if(!D->Vehicle)
    {
        D->bDead=false;D->HumanHealth=100;D->EliminatedAt=-1.f;
        D->GetCharacterMovement()->StopMovementImmediately();
        D->SetActorLocation(V->GetActorLocation()+FVector(0,0,180),false,nullptr,ETeleportType::TeleportPhysics);
        if(!D->Enter(V))return false;
    }
    D->BoostUntil=0;
    D->bSteeringControls=true;
    if(E.bIce){E.bIce=false;E.Passed=0;E.FailedIceLap=E.Completed;}
    E.ReverseTurn=0;E.ReverseUntil=E.NextShunt=0.f;E.Plan=0;E.HoldUntil=E.DecideAt=0.f;
    E.Distance=E.ReturnD;E.Right=Side;E.DesiredLane=float(Side);E.bBranch=false;
    E.NoProgress=E.OffRoute=E.RestoreAt=E.SlowUntil=E.RestingOverturned=0;
    E.BestDistance=E.Distance;
    E.RecoverAt=Elapsed+2.f;
    if(!AtStart)
    {
        if(Rebuild){V->ShieldUntil=D->Time()+2.f;V->RepairPickupCue();}
        if(E.Slot==Human){
            Notify(Rebuild?TEXT("Машина отремонтирована"):TEXT("Машина на трассе"));
#if !UE_BUILD_SHIPPING
            UE_LOG(LogTemp,Display,TEXT("CR_FOUNDRY_RETURN t=%.3f station=%.2f lateral=%.2f repair=%d"),Elapsed,E.Distance*.01,Side*.01,int32(Rebuild));
#endif
        }
    }
    return true;
}
void ACRFoundryRace::ResetPlayer()
{
    if(!bReady||bFinished||RemainingCountdown>0)return;
    FEntry& E=Field[CRFoundryRules::Human];
    if(E.RestoreAt>0||E.WaterUntil>0||E.RecoverAt>Elapsed||!E.Car.IsValid()||E.Car->Health<=0)return;
    if(!Reposition(E,false,false)){
        RetryResetUntil=Elapsed+1.5f;
        Notify(TEXT("Ищем свободное место"),1.5f);
    }else RetryResetUntil=0;
}
void ACRFoundryRace::BeginRepair(FEntry& E)
{
    if(E.RestoreAt>0)return;
    E.RestoreAt=Elapsed+2.6f;
    if(auto* V=E.Car.Get())
    {
        V->SetDriveInput(0,0);V->bHandbrake=true;
        // Circuit recovery keeps the seated driver. The wreck still explodes once.
        if(V->Health<=0.f&&!V->bBombShattered)V->ExplodeWreck();
        V->CriticalExplodesAt=0;
        if(!V->bBombShattered)V->ShieldUntil=GetWorld()->GetTimeSeconds()+3.f;
    }
    if(E.Slot==CRFoundryRules::Human)Notify(TEXT("Ремонт на трассе"),2.6f);
}
bool ACRFoundryRace::IsCharged(int32 Slot) const
{
    return Held(Slot)>=0;
}
float ACRFoundryRace::AbilitySeconds(int32 Slot) const
{
    const auto* V=PlayerCar();
    if(!V||!V->Driver||V->Health<=0)return 0.f;
    if(Slot==0)return FMath::Max(0.f,V->ShieldUntil-V->Driver->Time());
    if(Slot==1)return FMath::Max(0.f,V->Driver->BoostUntil-V->Driver->Time());
    return 0.f;
}
void ACRFoundryRace::UseAbility(int32 Slot)
{
    if(!bReady||bFinished||RemainingCountdown>0||Slot<0||Slot>=2)return;
    FEntry& E=Field[CRFoundryRules::Human];
    if(!IsCharged(Slot)){Notify(TEXT("Подберите сферу на трассе"),.85f);return;}
    Activate(E,Held(Slot));
}
namespace CRRaceService
{
    bool Mend(ACRVehicle& V)
    {
        if(V.Health<=0.f||V.bBombShattered||V.IsCritical()||V.IsPhasing()||V.IsTeleporting())return false;
        const float Limit=V.MaxHealth();
        if(V.Health>=Limit&&V.MissingMechanicalWheels()==0&&V.Dents.IsEmpty()&&
           V.DetachedMechanical==0&&V.DetachedModules==0&&!V.PanelWear.ContainsByPredicate([](uint8 W){return W>0;}))return false;
        const float After=FMath::Min(Limit,V.Health+.35f*Limit);
        V.RepairAtGarage();
        V.Health=After;
        return true;
    }
}

void ACRFoundryRace::Activate(FEntry& E,int32 Slot)
{
    auto* V=E.Car.Get();auto* D=E.Driver.Get();
#if !UE_BUILD_SHIPPING
    // Compare the two lanes from the same approach with no spent inventory.
    if(ForkCheck&&E.Slot==CRFoundryRules::Human&&FParse::Param(FCommandLine::Get(),TEXT("CRNoItems")))return;
#endif
    if(!E.Bag.Has(Slot)||E.WaterUntil>0||!V||!D||V->Health<=0||E.RestoreAt>0||E.FinishPlace)return;
    const float Clock=D->Time();
    if(Slot==0)
    {
        if(V->ShieldUntil>Clock)return;
        V->ShieldUntil=Clock+4.1f;E.SlowUntil=0;V->OilUntil=0;
    }
    else if(Slot==1)
    {
        if(D->BoostUntil>Clock)return;
        D->BoostUntil=Clock+3.8f;
    }
    else if(Slot==CRFoundryRules::RocketID){if(!CRRaceWeapons::Fire(*V))return;}
    else if(Slot==CRFoundryRules::OilID){if(!CRRaceWeapons::Spill(*V))return;}
    else if(Slot==CRFoundryRules::RepairID){
        if(!CRRaceService::Mend(*V)){
            if(E.Slot==CRFoundryRules::Human)Notify(TEXT("Ремонт пока не нужен"),.85f);
            return;
        }
        if(E.Slot==CRFoundryRules::Human)CRFoundryProgress::ApplyStyle(V);
        V->RepairPickupCue();
    }
    else return;
    E.Bag.Take(Slot);++E.Spent;
    if(E.Slot==CRFoundryRules::Human)Notify(CRFoundryRules::Abilities[Slot],.8f);
}


// A bumper or a welded wheel can reach a press before the chassis box.
// Forward the solver's actual contact rather than also counting a wall hit.
bool ACRFoundryRace::MachineContact(ACRVehicle& V,UPrimitiveComponent* Part,
    const FVector& Point,const FVector& Incoming)
{
    using namespace CRFoundryRules;
    if(!bReady||bFinished||RemainingCountdown>0||!Part)return false;
    FEntry* E=Field.FindByPredicate([&V](const FEntry& Entry){return Entry.Car.Get()==&V;});
    if(!E||!V.Driver||V.Health<=0.f)return false;
    for(int I=0;I<TrapCount;++I)
    {
        if(Mechanisms[I].Blocker.Get()!=Part)continue;
        if(E->LastTrap[I]<E->Completed&&!E->FinishPlace&&E->RestoreAt<=0.f)
            HitMachine(*E,V,I,Point,Incoming);
        return true;
    }
    return false;
}

void ACRFoundryRace::HitMachine(FEntry& E,ACRVehicle& V,int32 I,
    const FVector& Point,const FVector& Incoming)
{
    using namespace CRFoundryRules;
    E.LastTrap[I]=E.Completed;
    const auto& T=Hazard(I,Track.River,Track.Polar);
    const bool Local=E.Slot==Human;
    const double Q=Opening(I,Elapsed,Track.River);
#if !UE_BUILD_SHIPPING
    if(bTestDriver)
        UE_LOG(LogTemp,Display,TEXT("CR_HAZARD site=%d lap=%d slot=%d stroke=%.2f side=%.0f shield=%d"),
            I,E.Completed+1,E.Slot,Q,E.Right,int(V.ShieldUntil>V.Driver->Time()));
#endif
    if(V.ShieldUntil>V.Driver->Time())
    {
        V.ShieldImpact(Point);
        if(Local)Notify(TEXT("Щит принял удар"));
        return;
    }
    const FQuat Frame=Track.Rotation(Track.Length()*T.Position).Quaternion();
    const double Longitudinal=Frame.UnrotateVector(Incoming).X;
    const double Closing=FMath::Clamp(double(Opening(I,Elapsed+.045f,Track.River))-Q,0.,.1);
    const float Loss=T.Damage*float(FMath::Clamp(.32+FMath::Abs(Longitudinal)/3650.+1.9*Closing,.32,1.18));
    const float Old=V.Health;
    V.Damage(Loss,Point,true,2,false,Loss*1.35f);
    const double SideKick=T.Direction*((T.Mechanism==2?320.:175.)+3900.*Closing);
    // Chaos has already resolved the normal component of a solid collision.
    // Only the moving piston contributes extra momentum at the struck panel.
    const double Toward=Frame.UnrotateVector(V.Collision->GetPhysicsLinearVelocity()).X;
    const double Rebound=Toward*Longitudinal>0.?-FMath::Clamp(Toward*(1.-T.Retention),-750.,750.):0.;
    const FVector DeltaV=Frame.RotateVector(FVector(Rebound,SideKick,T.Mechanism==2?55.:0.));
    V.Collision->AddImpulseAtLocation(DeltaV*V.Collision->GetMass(),Point);
    ACRPolishFX::Burst(GetWorld(),Point,ACRPolishFX::Impact,.71f);
    if(Local)Notify(FString::Printf(TEXT("%s   −%.0f"),T.Name,Old-V.Health));
    if(V.Health<=0)BeginRepair(E);
}

void ACRFoundryRace::Advance(FEntry& E,float Dt)
{
    using namespace CRFoundryRules;
    auto* V=E.Car.Get();
    if(E.WaterUntil>0)
    {
        if(Elapsed>=E.WaterUntil)Reposition(E,false,false);
        return;
    }
    if(E.RestoreAt>0)
    {
        if(Elapsed>=E.RestoreAt)Reposition(E,false,true);
        return;
    }
    if(!V||!V->Driver||V->Health<=0||V->bBombShattered){BeginRepair(E);return;}
    const double L=Track.Length(),Before=E.Distance;
    const FVector P=V->GetActorLocation();
    double Side=0;
    const double Position=Track.Project(P,Side);
    const double Height=P.Z-Track.Point(Position).Z;
    const double Step=Shortest(Position-Before,L);
    const bool Elevated=Track.InBranch(Position/L,Side);
    if(Elevated&&!E.bBranch&&E.Slot==Human)Notify(Track.Polar?TEXT("Ледяной срез"):TEXT("Верхняя дорога"),1.1f);
    if(Track.Polar&&Elevated)
    {
        if(!E.bIce)
        {
            E.bIce=true;
            E.IceEntry=FMath::FloorToDouble(E.Distance/L)*L+.144*L;
        }
        if(P.Z<45.||Height< -750.)
        {
            ClearLines(V);
            E.ReturnD=E.IceEntry;
            E.Passed=0;
            E.FailedIceLap=E.Completed;
            E.WaterUntil=Elapsed+1.65f;
            V->SetDriveInput(0,0);V->bHandbrake=true;
            ACRPolishFX::Burst(GetWorld(),P,ACRPolishFX::Landing,1.3f);
            if(E.Slot==Human)Notify(TEXT("Пролом! Возврат к развилке"),1.65f);
            UE_LOG(LogTemp,Display,TEXT("CR_ICE_FALL slot=%d entry=%.1f"),E.Slot,E.ReturnD);
            return;
        }
    }
#if !UE_BUILD_SHIPPING
    if(ForkCheck&&E.Slot==Human)
    {
        const auto Branch=Track.Polar?CRTrackFork::FPath{.144*L,.16*L,1.}:CRTrackFork::Path(Track.River,ForkCheck-1,L);
        const int32 Sample=FMath::FloorToInt(Elapsed*5);
        if(LastForkSample<0)CRVehicleContactDiagnostics::Observe(V);
        for(const auto& Contact:CRVehicleContactDiagnostics::Drain())
        {
            if(Contact.Normal.Z<.65)
                UE_LOG(LogTemp,Display,TEXT("CR_FORK_SIDE t=%.2f part=%s actor=%s impulse=%.1f"),Elapsed,
                    *Contact.OtherComponent,*Contact.OtherActor,Contact.Impulse.Size());
        }
        float ProbeSpeed=0.f;
        if(LastForkSample<0&&FParse::Value(FCommandLine::Get(),TEXT("CRForkSpeed="),ProbeSpeed))
        {
            V->Collision->SetPhysicsLinearVelocity(Track.Rotation(E.Distance).Vector()*(FMath::Clamp(ProbeSpeed,0.f,180.f)/.036));
            UE_LOG(LogTemp,Display,TEXT("CR_FORK_LAUNCH %.1f"),ProbeSpeed);
        }
        if(Sample!=LastForkSample||E.bBranch!=Elevated)
        {
            LastForkSample=Sample;
            UE_LOG(LogTemp,Display,TEXT("CR_FORK t=%.1f along=%.1f side=%.1f height=%.1f wheels=%d speed=%.1f branch=%d"),
                Elapsed,(Position-Branch.Start)*.01,Side*.01,Height*.01,int32(V->GroundedWheels),V->GetVelocity().Size2D()*.036,int32(Elevated));
        }
    }
#endif
    E.bBranch=Elevated;
    // Discontinuous projections, out-of-bounds flight and cut corners must
    // never register progress or carry a reset past a gate.
    if(!FMath::IsFinite(Step)||!FMath::IsFinite(Side)||FMath::Abs(Step)>320.+Dt*10800.||
        (!Elevated&&FMath::Abs(Side)>1330.)||Height<(Track.Polar&&Elevated?-850.:-80.)||Height>(Elevated?2120.:1450.))
    {
        E.OffRoute+=Dt;
        // Let launches outside the rail play out while they are airborne.
        const bool Flying=V->GroundedWheels==0&&Height>40.&&V->GetVelocity().SizeSquared()>FMath::Square(110.);
        if(E.OffRoute>(Flying?3.f:.55f)||Height< -780.)Reposition(E,false,false);
        return;
    }
    E.OffRoute=0;E.Distance=Before+Step;E.LastSide=E.Right;E.Right=Side;
    if(Track.River&&Elevated&&Step>0.&&V->GroundedWheels>=2&&V->GetActorUpVector().Z>.65)
    {
        const int32 Index=Position>L*.5?1:0,Serial=E.Completed*2+Index;
        const auto Fork=CRTrackFork::Path(true,Index,L);
        if(Serial>E.LastBoostPad&&CRTrackFork::OnBoostPad(Position-Fork.Start,Side*Fork.Sign,Fork.Span)
            &&V->GetActorForwardVector().Dot(Track.Rotation(Position).Vector())>.6)
        {
            E.LastBoostPad=Serial;
            V->Driver->BoostUntil=FMath::Max(V->Driver->BoostUntil,V->Driver->Time()+3.8f);
            if(E.Slot==Human)Notify(TEXT("Ускорение"),1.f);
        }
    }
    if(Track.Polar&&E.bIce&&!Elevated&&Height>0.&&V->GroundedWheels>=2)E.bIce=false;
    if(E.bIce)E.ReturnD=E.IceEntry;
    else if((FMath::Abs(Side)<1125.||Elevated)&&Height<1250.&&V->GetActorUpVector().Z>.65)E.ReturnD=E.Distance;
    if(E.Distance>E.BestDistance+90.){E.BestDistance=E.Distance;E.NoProgress=0;}
    else E.NoProgress+=Dt;
    // A sliding roof or a second hit is a live collision, not a reset.
    // The local player chooses when to call for help. Bot recovery only
    // starts after the last impact has settled; it never rights a moving car.
    const bool Inverted=V->GetActorUpVector().Z<.42;
    const bool AtRest=Inverted&&V->Collision->GetPhysicsLinearVelocity().SizeSquared()<FMath::Square(90.)
        &&V->Collision->GetPhysicsAngularVelocityInRadians().SizeSquared()<FMath::Square(.33)
        &&V->Driver->Time()-V->LastHitTime>.48f;
    E.RestingOverturned=AtRest?E.RestingOverturned+Dt:0.f;
    if(Inverted)
    {
        E.NoProgress=0;
        if(E.Slot==Human&&!bTestDriver)
        {
            if(E.RestingOverturned>.66f&&Elapsed>=HintUntil)
                Notify(TEXT("Раскачай рулём   ← / →     •     Возврат   T / L3"),1.f);
        }
        else if(E.RestingOverturned>4.f&&Reposition(E,false,false))return;
    }
    if(E.SlowUntil>Elapsed&&V->ShieldUntil<V->Driver->Time())
    {
        const FVector Velocity=V->Collision->GetPhysicsLinearVelocity();
        if(Velocity.Size2D()>1450.)V->Collision->AddForce(-FVector(Velocity.X,Velocity.Y,0)*.62,NAME_None,true);
    }
    const bool Local=E.Slot==Human;
    const double LapStart=L*E.Completed;
    const FVector Velocity=V->Collision->GetPhysicsLinearVelocity();
    for(int32 I=0;I<TrapCount;I++)
    {
        const auto& T=Hazard(I,Track.River,Track.Polar);
        const double Mark=LapStart+L*T.Position;
        if(E.LastTrap[I]>=E.Completed||FMath::Min(Before,E.Distance)>Mark+1250.||
            FMath::Max(Before,E.Distance)<Mark-1250.)continue;
        const FQuat Frame=Track.Rotation(Mark).Quaternion();
        const FVector Centre=Track.Point(Mark);
        const FVector At=Frame.UnrotateVector(P-Centre);
        const auto Half=V->Collision->GetScaledBoxExtent();
        const auto Shape=(Frame.Inverse()*V->Collision->GetComponentQuat());
        const FVector H=Shape.GetAxisX().GetAbs()*Half.X+Shape.GetAxisY().GetAbs()*Half.Y+Shape.GetAxisZ().GetAbs()*Half.Z;
        // Reconstruct the prior ground position by station and actual lane.
        // Stream jets and the press must also clear cars above the main deck.
        FVector Previous=Track.Point(Before,E.LastSide);
        Previous.Z=P.Z-Velocity.Z*Dt;
        double Q=0.;
        if(!CRFoundryContact::Sweep(I,Track.River,Track.Polar,Elapsed,Dt,
            Frame.UnrotateVector(Previous-Centre),At,H,Q))continue;
        const double Scale=CRFoundryContact::WidthScale(Track.River);
        const double Gap=At.Y*T.Direction;
        const bool Steam=T.Mechanism==1;
        const bool Sweep=T.Mechanism==2;
        const double Edge=CRFoundryContact::Edge(T.Mechanism,Q,Scale);
        const FVector LocalSpeed=Frame.UnrotateVector(Velocity);
        const double Tip=FMath::Clamp(-At.X,-H.X,H.X);
        if(!Steam)
        {
            const FVector Offset(Tip,FMath::Clamp((Edge-Gap)*T.Direction,-H.Y,H.Y),Sweep?0.:H.Z*.52);
            HitMachine(E,*V,I,P+Frame.RotateVector(Offset),Velocity);
            if(E.RestoreAt>0)return;
            continue;
        }
        E.LastTrap[I]=E.Completed;
#if !UE_BUILD_SHIPPING
        if(bTestDriver)
            UE_LOG(LogTemp,Display,TEXT("CR_HAZARD site=%d lap=%d slot=%d stroke=%.2f side=%.0f shield=%d"),
                I,E.Completed+1,E.Slot,Q,At.Y,int(V->ShieldUntil>V->Driver->Time()));
#endif
        const auto Time=V->Driver->Time();
        const int32 Nozzle=FMath::Clamp(FMath::RoundToInt((-Gap/Scale-102.)/335.),0,2);
        const double Y=FMath::Clamp(-T.Direction*Scale*(102.+335.*Nozzle)-At.Y,-H.Y,H.Y);
        const FVector Contact=P+Frame.RotateVector(FVector(Tip,Y,-H.Z));
        if(V->ShieldUntil>Time)
        {
            V->ShieldImpact(Contact);
            if(Local)Notify(TEXT("Щит принял удар"));
            continue;
        }
        const float Old=V->Health;
        V->Damage(T.Damage*float(Q),Contact);
        {
            // The jet is an impulse at the most loaded nozzle. Its lever arm
            // comes from the actual body orientation and point of contact.
            const double Roll=FMath::Clamp(Y/FMath::Max(H.Y,1.),-1.,1.);
            const double Travel=FMath::Clamp(FMath::Abs(LocalSpeed.X)/3800.,0.,1.4);
            const double Brake=V->bHandbrake?.70:(V->ThrottleInput<-.1?.83:1.);
            const double Throw=(605.+455.*Travel)*Q*Brake;
            const double Mass=V->Collision->GetMass();
            const double Pressure=FMath::Clamp(1250./FMath::Max(500.,Mass),.72,1.26);
            const FVector Jet=Frame.RotateVector(FVector(-.09*LocalSpeed.X*Q,
                (T.Direction*165.+Roll*80.-LocalSpeed.Y*.07)*Q,Throw))*Pressure;
            const FVector Lever=Frame.RotateVector(FVector(Tip*.22,Y*.78,-H.Z*.55));
            V->Collision->AddImpulseAtLocation(Jet*Mass,V->Collision->GetCenterOfMass()+Lever);
            E.SlowUntil=Elapsed+.48f;
        }
        if(Local)Notify(FString::Printf(TEXT("%s   −%.0f"),T.Name,Old-V->Health));
        if(V->Health<=0){BeginRepair(E);return;}
    }
    const bool Reversed=Step>0&&Collect(E,Before,Side);
    E.LastBody=V->CabinCollision->GetComponentTransform();
    if(Step<=0||Reversed)return;
    if(E.Passed<4&&Crossed(Before,E.Distance,LapStart+L*Gates[E.Passed]))
    {
        E.Passed++;
        if(Local)
        {
            Notify(FString::Printf(TEXT("Точка %d / 4"),E.Passed),.86f);
            UE_LOG(LogTemp,Display,TEXT("CR_FOUNDRY_GATE lap=%d gate=%d t=%.2f"),E.Completed+1,E.Passed,Elapsed);
        }
    }
    if(E.Passed==4&&Crossed(Before,E.Distance,LapStart+L))
    {
        E.Completed++;E.Passed=0;
        if(Local)UE_LOG(LogTemp,Display,TEXT("CR_FOUNDRY_LAP lap=%d t=%.2f"),E.Completed,Elapsed);
        if(!Track.Polar&&E.Completed==TotalLaps)
        {
            E.FinishTime=Elapsed-Dt*float((E.Distance-LapStart-L)/Step);
            return;
        }
        const float Old=V->Health;
        V->Health=FMath::Min(Old+30.f,V->MaxHealth());
        if(Local)Notify(V->Health-Old>=.5f?FString::Printf(TEXT("Круг %d   •   +%.0f прочности"),E.Completed+1,V->Health-Old):FString::Printf(TEXT("Круг %d / %d"),E.Completed+1,TotalLaps));
    }
}
void ACRFoundryRace::RecordPlaces()
{
    using namespace CRFoundryRules;
    if(Track.Polar){KnockoutTick();return;}
    TArray<int32,TInlineAllocator<Count>> Finishers;
    for(int32 I=0;I<Field.Num();I++)if(Field[I].FinishTime>0&&!Field[I].FinishPlace)Finishers.Add(I);
    Finishers.Sort([this](int32 A,int32 B){return Field[A].FinishTime<Field[B].FinishTime;});
    for(int32 I:Finishers)
    {
        FEntry& E=Field[I];E.FinishPlace=++FinishCount;
#if !UE_BUILD_SHIPPING
        if(QAHeat>0)UE_LOG(LogTemp,Display,TEXT("CR_FLEET_FINISH slot=%d car=%d laps=%d t=%.2f"),I,E.Kind,E.Completed,E.FinishTime);
        if(I!=Human||QAHeat>0)
#else
        if(I!=Human)
#endif
        {
            if(auto* V=E.Car.Get())
            {
                V->SetDriveInput(0,0);V->DraftStrength=0;
                V->Collision->SetSimulatePhysics(false);
                V->SetActorEnableCollision(false);V->SetActorHiddenInGame(true);V->SetActorTickEnabled(false);
                if(V->EngineAudio)V->EngineAudio->Stop();
                if(V->TyreAudio)V->TyreAudio->Stop();
            }
        }
    }
    FEntry& User=Field[Human];
    PlayerDistance=User.Distance;GateCount=User.Passed;Lap=FMath::Min(User.Completed+1,TotalLaps);
    Place=1;
    for(const FEntry& E:Field)
    {
        if(E.Slot==Human)continue;
        if(E.FinishPlace||E.Distance>User.Distance+.01||(FMath::Abs(E.Distance-User.Distance)<=.01&&E.Slot<Human))Place++;
    }
#if !UE_BUILD_SHIPPING
    if(QAHeat>0&&FinishCount<Count)return;
#endif
    if(User.FinishPlace)
    {
        Place=User.FinishPlace;Reward=Points(Place);Elapsed=User.FinishTime;bFinished=true;
        Hint=TEXT("Финиш");
        if(auto* S=GetWorld()->GetGameState<ACRGameState>())S->bOver=true;
        UE_LOG(LogTemp,Display,TEXT("CR_FOUNDRY_FINISH place=%d reward=%d elapsed=%.2f"),Place,Reward,Elapsed);
    }
}
void ACRFoundryRace::Tick(float DeltaSeconds)
{
    using namespace CRFoundryRules;
    Super::Tick(DeltaSeconds);
    if(!bReady||bFinished||DeltaSeconds<=0.f)return;
    const auto* State=GetWorld()->GetGameState<ACRGameState>();
    if(!State)return;
    RemainingCountdown=FMath::Max(0.f,float(State->StartTime-State->GetServerWorldTimeSeconds()));
#if !UE_BUILD_SHIPPING
    if(QAHeat&&FParse::Param(FCommandLine::Get(),TEXT("CRGridProbe")))
    {
        const double SinceStart=State->GetServerWorldTimeSeconds()-State->StartTime;
        const int Mark=SinceStart<-.08?-2:SinceStart<0.?-1:SinceStart<.10?0:SinceStart<.45?1:2;
        if(LastProbe!=Mark&&SinceStart<.75)
        {
            LastProbe=Mark;
            for(const auto& Entry:Field)if(auto* Vehicle=Entry.Car.Get())
            {
                double Min=1.e6,Max=-1.e6;int32 Supports=0;
                for(int32 I=0;I<Vehicle->WheelCount();++I)
                {
                    const FVector P=Vehicle->GetActorTransform().TransformPosition(Vehicle->PhysicsContact(I)+FVector(0,0,Vehicle->WheelTravel[I]));
                    FHitResult Hit;
                    if(GetWorld()->LineTraceSingleByObjectType(Hit,P+FVector(0,0,45),P-FVector(0,0,150),
                            FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams(SCENE_QUERY_STAT(GridProbe),true,Vehicle)))
                    {
                        const double Gap=P.Z-Hit.ImpactPoint.Z;
                        Min=FMath::Min(Min,Gap);Max=FMath::Max(Max,Gap);++Supports;
                    }
                }
                UE_LOG(LogTemp,Display,TEXT("CR_GRID_TEST phase=%d car=%d min=%.2f max=%.2f ground=%d hits=%d vz=%.1f"),
                    Mark,Entry.Kind,Min,Max,int32(Vehicle->GroundedWheels),Supports,Vehicle->GetVelocity().Z);
            }
        }
        if(SinceStart>.8)FPlatformMisc::RequestExit(false);
    }
#endif
    if(RemainingCountdown>0){MoveDevices();return;}
    Elapsed=FMath::Max(0.f,float(State->GetServerWorldTimeSeconds()-State->StartTime));
#if !UE_BUILD_SHIPPING
    if(bRoofTest){CheckRoof(DeltaSeconds);return;}
    if(bTrapTest){CheckTraps(DeltaSeconds);return;}
    if(bBenchmark){DriveBench();return;}
#endif
    if(Elapsed>HintUntil)Hint.Reset();
#if !UE_BUILD_SHIPPING
    if(QAHeat&&Elapsed>=LastProbe+20.f)
    {
        LastProbe=Elapsed;
        for(auto& CarState:Field)if(!CarState.FinishPlace)
        {
            auto* Probe=CarState.Car.Get();
            UE_LOG(LogTemp,Display,TEXT("CR_QA_DRIVER t=%.1f slot=%d car=%d lap=%d gate=%d d=%.1f y=%.1f stuck=%.2f hp=%.0f"),
                Elapsed,CarState.Slot,CarState.Kind,CarState.Completed,CarState.Passed,CarState.Distance*.01,CarState.Right*.01,CarState.NoProgress,Probe?Probe->Health:0.f);
        }
    }
#endif
#if !UE_BUILD_SHIPPING
    if(Track.Polar&&bTestDriver&&ForkCheck&&Elapsed>=5.f&&Elapsed<5.2f&&FParse::Param(FCommandLine::Get(),TEXT("CRIceHoleQA")))
    {
        for(auto& Panel:IceRoad.Tiles)if(Panel.BreakAt<0.f)Panel.BreakAt=Elapsed+.5f;
        UE_LOG(LogTemp,Display,TEXT("CR_ICE_PREP tiles=%d t=%.3f"),IceRoad.Tiles.Num(),Elapsed);
    }
#endif
    Requests.Reset();
    for(FEntry& E:Field)if(!E.FinishPlace)Advance(E,DeltaSeconds);
    ResolvePickups();
    if(RetryResetUntil>0.f){
        auto& User=Field[Human];
        const auto* V=User.Car.Get();
        if(Elapsed>RetryResetUntil||User.FinishTime>0||User.RestoreAt>0||User.RecoverAt>Elapsed||!V||V->Health<=0||V->ThrottleInput>.05f)
            RetryResetUntil=0.f;
        else if(Reposition(User,false,false))RetryResetUntil=0.f;
    }
    ToolsTick(DeltaSeconds);
    RecordPlaces();
    if(bFinished){ClearLines(nullptr);LogField();}
    if(!bFinished)
    {
        for(FEntry& E:Field)if(!E.FinishPlace&&E.RestoreAt<=0&&E.WaterUntil<=0&&(E.Slot!=Human||bTestDriver))
        {
#if !UE_BUILD_SHIPPING
            if(QAReversal&&E.Slot==Human)
            {
                auto* Probe=E.Car.Get();
                if(Probe)
                {
                    if(Elapsed-BlinkAtTime<3.&&!FParse::Param(FCommandLine::Get(),TEXT("CRImmediateTurn")))
                    {
                        Probe->SetDriveInput(1.f,0.f);
                        if(Elapsed-LastProbe>.35f)
                        {
                            LastProbe=Elapsed;
                            UE_LOG(LogTemp,Display,TEXT("CR_REVERSE t=%.2f distance=%.2f facing=%.3f speed=%.1f"),Elapsed-BlinkAtTime,E.Distance*.01,Probe->GetActorForwardVector().Dot(Track.Rotation(E.Distance).Vector()),Probe->GetVelocity().Size2D()*.036);
                        }
                    }
                    else if(BlinkAtTime<0.)
                    {
                        const FVector Aim=Track.Point(E.Distance+1410.,QAReversal==1?-460.:460.);
                        const auto G=Probe->GetActorQuat().UnrotateVector(Aim-Probe->GetActorLocation());
                        Probe->SetDriveInput(1.f,FMath::Clamp(float(G.Y*.005),-1.f,1.f));
                    }
                    else Pilot(E,DeltaSeconds);
                }
                continue;
            }
#endif
            BotTools(E);
            Pilot(E,DeltaSeconds);
        }
        if(Elapsed>HintUntil)
        {
            const double L=Track.Length();
            const FEntry& User=Field[Human];
            for(int32 I=0;I<TrapCount;I++)
            {
                const auto& T=Hazard(I,Track.River,Track.Polar);
                const double Ahead=Wrap(T.Position*L-PlayerDistance,L);
                double Fraction=0.;
                if(User.bBranch&&Track.Branch(T.Position,Fraction)*User.Right>0.)continue;
                if(Ahead<11200.)Hint=FString::Printf(TEXT("%s  •  %d м  %s"),T.Name,FMath::CeilToInt(Ahead*.01),T.Direction>0?TEXT("Правее →"):TEXT("← Левее"));
            }
            const auto* V=PlayerCar();
            if(V&&FVector::DotProduct(V->GetVelocity(),Track.Rotation(PlayerDistance).Vector())< -460.)Hint=TEXT("НЕВЕРНОЕ НАПРАВЛЕНИЕ");
        }
    }
    MoveDevices();
}