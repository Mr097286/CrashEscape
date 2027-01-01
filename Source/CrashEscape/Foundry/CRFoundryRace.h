#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CRFoundryOrbs.h"
#include "CRFoundryRoad.h"
#include "CRFoundryRules.h"
#include "CRRaceCable.h"
#include "CRRaceCableFX.h"
#include "CRPolarSlide.h"
#include "CRPortSnowmen.h"
#include "CRPolarIce.h"
#include "CRFoundryRace.generated.h"

struct FStreamableHandle;
class ACRDriver;
class ACRPassBomb;
class ACRVehicle;
class UMaterialInstanceDynamic;
class USceneComponent;
class UStaticMeshComponent;
class UBoxComponent;
class UPrimitiveComponent;
class UProceduralMeshComponent;

// Standalone circuit. Only AI participants receive a steering request here.
// The player's steering, suspension and tyre contacts remain owned by the derby.
UCLASS()
class CRASHESCAPE_API ACRFoundryRace : public AActor
{
    GENERATED_BODY()
public:
    ACRFoundryRace();
    virtual void Tick(float DeltaSeconds) override;
    void StartRace(int32 VehicleKind);
    void ResetPlayer();
    void UseAbility(int32 Slot);
    void Hook(bool Down);
    int32 Held(int32 Slot) const;
    FString HookLabel() const;
    bool HasHook()const;
    int32 RemainingCars=15,Knockouts=0,FuseSlot=INDEX_NONE;
    float FuseLeft=0.f,BlinkAtTime=-10.f;
    bool bKnockedOut=false;
    FString PortWarning;
    void IceImpact(ACRVehicle& V,UPrimitiveComponent* Surface,double Closing);
    bool MachineContact(ACRVehicle& Vehicle,UPrimitiveComponent* Part,const FVector& Point,const FVector& Incoming);
    bool IsCharged(int32 Slot) const;
    float AbilitySeconds(int32 Slot) const;
    void GetRacerLocations(TArray<FVector>& Out) const;
    ACRVehicle* PlayerCar() const;
    static float TrapOpen(int32 Index,float RaceTime);

    FCRTrack Track{false};
    int32 Place=8;
    int32 Lap=1;
    int32 TotalLaps=6;
    int32 GateCount=0;
    int32 Reward=0;
    float RemainingCountdown=3.f;
    float Elapsed=0.f;
    double PlayerDistance=0.;
    bool bReady=false;
    bool bFinished=false;
    FString Hint;

private:
    // Only the current grid's alternate bodywork stays resident for this race.
    TSharedPtr<FStreamableHandle> GridDamageMeshes;
    struct FEntry
    {
        TWeakObjectPtr<ACRDriver> Driver;
        TWeakObjectPtr<ACRVehicle> Car;
        int32 Kind=0,Slot=0,Completed=0,Passed=0,FinishPlace=0;
        double Distance=0,Right=0,GridLane=0,ReturnD=0,BestDistance=0;
        int32 LastOrb=-1;
        FTransform LastBody=FTransform::Identity;
        int32 LastTrap[5]={-1,-1,-1,-1,-1};
        bool bBranch=false;
        int32 LastBoostPad=INDEX_NONE;
        float RestoreAt=0,RecoverAt=0,SlowUntil=0,NoProgress=0,OffRoute=0;
        float FinishTime=0,StartDelay=0,DesiredLane=0;
        float RestingOverturned=0;
        CRFoundryRules::FInventory Bag;
        FRandomStream Random;
        int32 LastBlink=-1,ReverseTurn=0;
        float ShiftAt=-10.f,ReverseUntil=0.f,NextShunt=0.f;
        float BotToolAt=0.f,WaterUntil=0.f;
        double IceEntry=0.;
        bool bIce=false;
        int32 FailedIceLap=-1;
        double PlanLane=0.;
        float DecideAt=0.f,HoldUntil=0.f;
        int32 Plan=0,PlanRow=-1;
        int32 PickupCount=0,Spent=0,Passes=0,Defends=0,Chases=0;
        float CableReady=0.f;
        CRRaceCable::FLink Cable;
        CRRaceCableFX::FVisual CableVisual;
        double LastSide=0.;
    };
    TArray<FEntry> Field;
    CRFoundryRules::FPickupGrid Pickups;
    struct FRequest { int Driver,Row,Lane;float At; };
    TArray<FRequest,TInlineAllocator<15>> Requests;
    void ResolvePickups();
    void Tactics(FEntry& Entry,double Speed,double& Lane,bool Danger,bool Launch);
    void LogField();
    int32 FinishCount=0;
    CRRaceCable::FLink Tow;
    CRRaceCableFX::FVisual Rope;
    CRPortSnowmen::FState Snowmen;
    CRPolarSlide::FState Avalanche;
    CRPolarIce::FState IceRoad;
    TWeakObjectPtr<ACRPassBomb> Fuse;
    float Deadline=0.f;
    bool bTowing=false,bHookHeld=false;
    void Release();
    void ToolsTick(float Dt);
    void RivalCables(float Dt,TConstArrayView<ACRVehicle*> Cars);
    bool Sight(const CRRaceCable::FLink& Link) const;
    void ClearLines(ACRVehicle* Car);
    void KnockoutTick();
    bool Collect(FEntry& Entry,double Before,double Side);
    void BotTools(FEntry& Entry);
    float HintUntil=0;
    float RetryResetUntil=0;
    bool bTestDriver=false;
#if !UE_BUILD_SHIPPING
    bool bBenchmark=false,bRoofTest=false,bTrapTest=false;
    void CheckTraps(float Dt);
    void CheckRoof(float Dt);
    int32 ForkCheck=0,QAHeat=0,QAReversal=0;
    float LastProbe=-10.f;
    bool bMainCheck=false;
    int32 LastForkSample=-1;
    void DriveBench();
    struct FMeasure { float AtTwo=-1,StartBrake=-1; double BrakeD=0.; bool Done=false; };
    FMeasure Measures[3];
    int32 BenchGroup=-1;
    float BenchStart=0.f;
#endif
    void Notify(const FString& Text,float Seconds=1.5f);
    bool Reposition(FEntry& Entry,bool AtStart,bool Rebuild);
    void BeginRepair(FEntry& Entry);
    void Advance(FEntry& Entry,float Dt);
    void Pilot(FEntry& Entry,float Dt);
    void Activate(FEntry& Entry,int32 Slot);
    void RecordPlaces();
    void HitMachine(FEntry& Entry,ACRVehicle& Vehicle,int32 Site,const FVector& Point,const FVector& Incoming);
    void BuildDevices();
    void MoveDevices();

    struct FMechanism
    {
        TWeakObjectPtr<USceneComponent> Head;
        TWeakObjectPtr<UBoxComponent> Blocker;
        TArray<TWeakObjectPtr<UStaticMeshComponent>> Steam;
        TWeakObjectPtr<UMaterialInstanceDynamic> Warning;
        TWeakObjectPtr<UProceduralMeshComponent> Signal;
        TWeakObjectPtr<UStaticMeshComponent> Rams[2];
    };
    FMechanism Mechanisms[5];
    TArray<CRFoundryOrbs::FGlobe> Orbs;
};