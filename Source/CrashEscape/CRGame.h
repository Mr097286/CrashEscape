#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "CRPortalState.h"
#include "CRCombatFeel.h"
#include "CRMatchRoster.h"
#include "CRMenuPreferences.h"
#include "CRGame.generated.h"

class UCRPhaseEcho;
class UBoxComponent;
class USphereComponent;
class UStaticMeshComponent;
class USceneComponent;
class UCameraComponent;
class USpringArmComponent;
class UProjectileMovementComponent;
class SWidget;
class ACRDriver;
class ACRMonkey;
class ACRVehicle;
class UBlendSpace1D;
class UMaterialInstanceDynamic;
class ACRCharacterPreview;
class UAudioComponent;
class UAnimSequence;
class ACRHUDPortrait;
class ACRArenaStation;
class UInstancedStaticMeshComponent;
class UPoseableMeshComponent;

USTRUCT()
struct FCRSideGrip
{
    GENERATED_BODY()
    UPROPERTY() TObjectPtr<ACRVehicle> Car=nullptr;
    UPROPERTY() FVector Anchor=FVector::ZeroVector;
    UPROPERTY() float Until=0;
};

UENUM(BlueprintType)
enum class ECRVehicleKind : uint8
{
    Nitro, Rocket, Trap, Jumper, Bike, Hover, Shield, Magnet, Ram, Wing, Tricycle, Klin, Armored,
    Muscle, Barracuda, Vector, Hornet, Ricochet, Klyk, Bizon, Kometa, Virazh, Forsazh, Tesak, Poloz, Baklan,
    BlackOrangeMuscle, BlackOrangeMuscle43, MirageCar, Count UMETA(Hidden)
};
UENUM(BlueprintType)
enum class ECRPickupKind : uint8 { None, Boost, Shield, Banana, Rocket, Mine, Jump, Magnet, Shockwave, SpringTrap, Smoke, Repair, Teleport, MonkeyAttack, Oil, PhaseEcho, PassBomb, EMP, Ram, MirageDecoys, Tomato };

USTRUCT()
struct FCRDent
{
    GENERATED_BODY()
    UPROPERTY() FVector Point=FVector::ZeroVector;
    UPROPERTY() FVector Push=FVector::ZeroVector;
    // Chosen once on contact. Replicate and replay the mark with its dent.
    UPROPERTY() uint8 SurfacePattern=0;
};

// Local rendering state only. Dents remains the sole replicated shape and
// gameplay damage source. Four channels match the body material layout.
struct FCRDentChannel
{
    FVector Point=FVector::ZeroVector,Start=FVector::ZeroVector,Target=FVector::ZeroVector;
    float Radius=0.f,Paint=0.f,Age=0.f,Peak=0.f,Delay=0.f,Spring=0.f;
};

USTRUCT()
struct FCRRamReplayPose
{
    GENERATED_BODY()
    UPROPERTY() FVector_NetQuantize Location=FVector::ZeroVector;
    UPROPERTY() FRotator Rotation=FRotator::ZeroRotator;
    UPROPERTY() bool bVisible=true;
};

USTRUCT()
struct FCRRamReplayFrame
{
    GENERATED_BODY()
    UPROPERTY() uint16 Milliseconds=0;
    UPROPERTY() FCRRamReplayPose First;
    UPROPERTY() FCRRamReplayPose Second;
};

USTRUCT()
struct FCRRamReplayBody
{
    GENERATED_BODY()
    UPROPERTY() uint32 Detached=0;
    UPROPERTY() TArray<uint8> Wear;
    UPROPERTY() TArray<FCRDent> Dents;
    UPROPERTY() bool bWreck=false;
};

USTRUCT()
struct FCRRamReplay
{
    GENERATED_BODY()
    UPROPERTY() ECRVehicleKind FirstKind=ECRVehicleKind::Armored;
    UPROPERTY() ECRVehicleKind SecondKind=ECRVehicleKind::Armored;
    UPROPERTY() FCRRamReplayBody FirstBefore;
    UPROPERTY() FCRRamReplayBody SecondBefore;
    UPROPERTY() FCRRamReplayBody FirstAfter;
    UPROPERTY() FCRRamReplayBody SecondAfter;
    UPROPERTY() TArray<FCRRamReplayFrame> Frames;
    UPROPERTY() uint16 HitTimeMs=0;
    UPROPERTY() FVector_NetQuantize ImpactPoint=FVector::ZeroVector;
    bool IsReady() const { return Frames.Num()>=4 && Frames.Last().Milliseconds>HitTimeMs; }
};

// Small, globally relevant snapshots: distant opponents do not need their full
// vehicle actors replicated just to appear on the map.
USTRUCT()
struct FCRMinimapParticipant
{
    GENERATED_BODY()
    UPROPERTY() int32 Id=0;
    UPROPERTY() FVector_NetQuantize Position=FVector::ZeroVector;
    UPROPERTY() uint16 Heading=0;
    UPROPERTY() bool bOnFoot=false;
};

USTRUCT()
struct FCRMinimapFrame
{
    GENERATED_BODY()
    UPROPERTY() float Time=0;
    UPROPERTY() TArray<FCRMinimapParticipant> Participants;
};

UCLASS()
class CRASHESCAPE_API ACRGameState : public AGameStateBase
{
    GENERATED_BODY()
public:
    ACRGameState();
    virtual void Tick(float DeltaSeconds) override;
    void UpdateMinimap();
    void UpdateMatchRoster();
    UPROPERTY(Replicated) TArray<FCRMatchParticipant> MatchRoster;
    float NextRosterUpdate=0;
    UPROPERTY(Replicated) FCRMinimapFrame MinimapFrame;
    int32 NextMinimapId=1;
    UPROPERTY(Replicated) float EndTime=0;
    UPROPERTY(Replicated) float RestartAt=0;
    UPROPERTY(Replicated) int32 Alive=0;
    UPROPERTY(Replicated) int32 Monkeys=0;
    UPROPERTY(Replicated) bool bOver=false;
    UPROPERTY(Replicated) FString Winner;
    UPROPERTY(Replicated) bool bLobby=false;
    UPROPERTY(Replicated) int32 WinnerCharacter=-1;
    UPROPERTY(Replicated) FString RoundHighlights;
    UPROPERTY(Replicated) FCRRamReplay RamReplay;
    UPROPERTY(Replicated) float StartTime=0;
    bool IsStarting() const { return GetServerWorldTimeSeconds()<StartTime; }
    UPROPERTY(Replicated) bool bWaitingForHost=false;
    UPROPERTY(Replicated) FString RoomTitle;
    UPROPERTY(Replicated) FString RoomCode;
    UPROPERTY(Replicated) float RoomStartAt=0;
    UPROPERTY(Replicated) bool bOvertime=false;
    UPROPERTY(ReplicatedUsing=RefreshGameplayFeatures) uint8 GameplayFeatures=127;
    UFUNCTION() void RefreshGameplayFeatures();
    UPROPERTY(Replicated) float FinalZoneStartedAt=0;
    float FinalZoneRadius() const;
    bool OutsideFinalZone(const FVector& Point) const;
    UPROPERTY(Replicated) uint8 Phase=0;
    UPROPERTY(Replicated) float FinalThreeAt=0;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
};

UCLASS()
class CRASHESCAPE_API ACRVehicle : public AActor
{
    GENERATED_BODY()
public:
    ACRVehicle();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Collision;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> CabinCollision;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UCRPhaseEcho> PhaseEcho;
    bool IsPhasing() const;
    UPROPERTY(ReplicatedUsing=ApplyPortalState) FCRPortalState PortalState;
    bool IsTeleporting() const { return PortalState.Active; }
    virtual void OnRep_ReplicatedMovement() override;
    bool StartPortalTransit(FVector Center,FVector Normal,FVector Destination);
    UFUNCTION() void ApplyPortalState();
    void UpdatePortalTransit();
    void CancelPortalTransit();
    bool bPortalFrozen=false,bPortalSavedSim=false;
    uint8 PortalSavedCollision=0,PortalSavedCabin=0;
    FBox VisibleVehicleBounds() const;
    FLinearColor ShieldTint() const;
    void UpdateShieldVisual(float Now,float Left);
    bool bShieldMaterialsReady=false;
    uint8 ShieldFitKind=255;
    float NextShieldFit=0;
    float PhaseRemaining() const;
    float PhaseDriveMultiplier() const;
    bool UsesRigidBody() const { return bRigidBodyReady; }
    void EnableRigidBody();
    void SetVehicleExtent(const FVector& Extent);
    // Opt-in from the Foundry race only.
    bool bOnFoundryGrid=false;
    float DraftStrength=0;
    void PhysicsDrive(float Delta);
    bool RestoreToArenaIfNeeded(float Delta);
    void SetDriveInput(float Throttle,float Steering);
    void DriveToward(const FVector& Direction);
    UPROPERTY(Replicated) bool bWingsDeployed=false;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> TrackLinks;
    UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UStaticMeshComponent>> FoldingWings;
    UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UStaticMeshComponent>> TrackRollers;
    float TrackPhase[2]={0,0};
    float TrackRollerAngle[2]={0,0};
    float WingBlend=0;
    void CreateSpecialMotion();
    void RefreshSpecialMotion();
    void AnimateSpecialMotion(float Delta);
    bool ToggleWings();
    bool RecoverUpright(bool Quick=false);
    UPROPERTY(Replicated) float RecoveryReadyAt=0;
    UPROPERTY(Replicated) bool bCoasting=false;
    FVector PhysicsContact(int32 Wheel) const;
    FVector PreContactVelocity() const { return LastPhysicsVelocity; }
    UFUNCTION() void PhysicsHit(UPrimitiveComponent* Component,AActor* Other,UPrimitiveComponent* OtherComponent,FVector Impulse,const FHitResult& Hit);
    UPROPERTY(Replicated) float ThrottleInput=0;
    UPROPERTY(Replicated) float SteeringInput=0;
    UPROPERTY(Replicated) bool bHandbrake=false;
    UPROPERTY(Replicated) float TyreMud=0;
    void UpdateTyreMud();
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> TyreMudMaterial;
    UPROPERTY(Replicated) uint8 GroundedWheels=0;
    UPROPERTY(Replicated) float WheelSlip=0;
    UPROPERTY(Replicated) uint8 DrivingSurface=0;
    UPROPERTY(Replicated,VisibleAnywhere,Category="Drivetrain") int8 CurrentGear=0;
    UPROPERTY(Replicated,VisibleAnywhere,Category="Drivetrain") float EngineRPM=850;
    UPROPERTY(Replicated) float GearShiftUntil=0;
    void UpdateTransmission(float Delta,float ForwardSpeed,bool Running);
    float TransmissionTorque() const;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> VisualRoot;
    UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UStaticMeshComponent>> Parts;
    UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UStaticMeshComponent>> JumpKartParts;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> JumpKartChassis;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> TrapPickupMesh;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> ImportedVehicleMesh;
    UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UStaticMeshComponent>> MechanicalParts;
    UPROPERTY(ReplicatedUsing=Refresh) uint32 DetachedMechanical=0;
    UPROPERTY(Replicated) uint8 ImpactCount=0;
    UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UStaticMeshComponent>> WheelJoints;
    UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UStaticMeshComponent>> WheelBrakes;
    void UpdateWheelJoints();
    void CreateMechanicalParts();
    void RefreshMechanicalParts();
    void AnimateMechanicalParts(float Delta);
    void DamageMechanicalParts(TOptional<FVector> ImpactPoint);
    bool HasMechanicalModel() const { return bMechanicalLoaded&&MechanicalKind==uint8(Kind); }
    FVector MechanicalContact(int32 Wheel) const;
    bool IsMechanicalWheelMissing(int32 Wheel) const;
    int32 MissingMechanicalWheels() const;
    FRotator MechanicalLean() const;
    float MechanicalSpeedMultiplier() const;
    UFUNCTION(NetMulticast,Reliable) void BreakMechanicalParts(uint32 Mask,FVector_NetQuantize Velocity);
    UPROPERTY(Replicated) float ShieldUntil=0;
    UPROPERTY(Replicated) float OilUntil=0;
    UPROPERTY(Replicated) float EngineDisabledUntil=0;
    UPROPERTY(Replicated) float SpringFlightUntil=0;
    bool IsEngineDisabled() const;
    float NextEMPArc=0;
    UPROPERTY(Replicated) float TeleportImmuneUntil=0;
    float TeleportDropExpires=0,TeleportFallSpeed=0;
    bool bTeleportAirborne=false;
    UPROPERTY(ReplicatedUsing=RefreshDents) TArray<FCRDent> Dents;
    UFUNCTION() void RefreshDents();
    FCRDentChannel DentMotion[4];
    uint8 DentMotionCount=0;
    bool bAnimatingDents=false,bCrushingContact=false;
    void AdvanceDentAnimation(float Delta);
    float DentTravel(int32 Slot) const;
    void AddDent(const FVector& Point,float Amount,bool bDeferRefresh=false);
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> ShieldBubble;
    UFUNCTION(NetMulticast,Unreliable) void ShieldImpact(FVector_NetQuantize Point);
    float ShieldFlashUntil=0;
    FVector ShieldFlashPoint=FVector::ZeroVector;
    UPROPERTY(ReplicatedUsing=Refresh) uint32 DetachedModules=0;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,ReplicatedUsing=Refresh,Category="Vehicle") ECRVehicleKind Kind=ECRVehicleKind::Nitro;
    UPROPERTY(ReplicatedUsing=OnRepVehicleHealth) float Health=100;
    UFUNCTION() void OnRepVehicleHealth(float PreviousHealth);
    UPROPERTY(ReplicatedUsing=RefreshDriver) TObjectPtr<ACRDriver> Driver;
    UFUNCTION() void Refresh();
    UFUNCTION() void RefreshDriver();
    UFUNCTION(NetMulticast,Unreliable) void BreakPieces(int32 First,int32 Count);
    UFUNCTION(NetMulticast,Reliable) void BreakJumpKartModules(uint32 Mask,FVector_NetQuantize Velocity);
    void CreateJumpKartComponents();
    void RefreshJumpKart();
    void DamageJumpKartModules(float Amount,TOptional<FVector> ImpactPoint);
    // Front/rear/hood, up to four corner panels, suspension in this model's native wheel order.
    UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UStaticMeshComponent>> FleetPanels;
    uint8 FleetPanelKind=255;
    bool bFleetPanelsLoaded=false;
    void CreateFleetPanels();
    void RefreshFleetPanels(bool bImpact=false);
    void AnimateFleetPanels(float Delta);
    bool PanelDamageEnabled() const;
    UStaticMeshComponent* PanelComponent(int32 Slot) const;
    bool IsPanelDetached(int32 Slot) const;
    FVector PanelHitPoint(int32 Slot) const;
    int32 PanelSlotAt(const FVector& Local) const;
    void ResetPanelDamage();
    UPROPERTY(ReplicatedUsing=RefreshPanelDamage) TArray<uint8> PanelWear;
    UFUNCTION() void RefreshPanelDamage();
    void DamagePanels(float Amount,const FVector& WorldPoint);
    void AnimateDamagedPanels(float Delta);
    float PanelDamageMultiplier(const FVector& WorldPoint) const;
    float SuspensionDamage(int32 Wheel) const;
    float FenderDrag(int32 Wheel) const;
    FString PanelDamageText() const;
    void AnimateJumpKart(float Delta);
    int32 MissingKartWheels() const;
    FRotator KartDamageLean() const;
    bool HasJumpKartModel() const { return bJumpKartLoaded&&Kind==ECRVehicleKind::Jumper; }
    FVector JumpKartWheelContact(int32 Wheel) const;
    void CreateTrapPickupComponent();
    void RefreshTrapPickup();
    bool HasTrapPickupModel() const { return bTrapPickupLoaded&&Kind==ECRVehicleKind::Trap; }
    FVector TrapPickupWheelContact(int32 Wheel) const;
    void CreateImportedVehicleComponent();
    void RefreshImportedVehicle();
    bool HasImportedVehicleModel() const { return bImportedVehicleLoaded&&ImportedModelKind==uint8(Kind); }
    FVector ImportedVehicleContact(int32 Wheel) const;
    UFUNCTION(BlueprintCallable,Category="Vehicle") void Configure(ECRVehicleKind Value);
    UPROPERTY(ReplicatedUsing=RefreshBombWreck) bool bBombShattered=false;
    UFUNCTION() void RefreshBombWreck();
    void ShatterFromBomb();
    UPROPERTY(Replicated) float CriticalExplodesAt=0;
    bool IsCritical() const { return CriticalExplodesAt>0&&!bBombShattered; }
    void BeginCriticalFailure();
    void UpdateCriticalFailure();
    float NextCriticalFX=0,NextCriticalBeep=0;
    void Damage(float Amount,TOptional<FVector> ImpactPoint={},bool CollisionHit=false,uint8 ImpactSurface=0,bool InternalExplosion=false,float ImpactBodywork=0.f);
    UFUNCTION(BlueprintCallable,CallInEditor,Category="Vehicle") void ParkOnGround();
    void PullToward(const FVector& Target);
    int32 WheelCount() const { return Kind==ECRVehicleKind::Bike?2:Kind==ECRVehicleKind::Tricycle?3:4; }
    float WheelBottom() const { return Kind==ECRVehicleKind::Bike?70.f:75.f; }
    void SettleWheels(float Delta,bool bImmediate=false);
    void UpdateChassisMotion(float Delta);
    void LandingImpact(float Speed);
    void UpdateWheelSuspension(float Delta);
    float WheelTravel[4]={0,0,0,0};
    float FrontSteerAngle=0;
    void UpdateFeedback(float Delta);
    void RepairAtGarage();
    UFUNCTION(NetMulticast,Unreliable) void RepairPickupCue();
    UFUNCTION(NetMulticast,Unreliable) void ImpactFeedback(FVector_NetQuantize Point,float Strength,uint8 ImpactSurface=0);
    UFUNCTION(NetMulticast,Unreliable) void ScrapeFeedback(FVector_NetQuantize Point,float Strength,uint8 Surface);
    void UpdateBodyworkAudio();
    UFUNCTION(NetMulticast,Unreliable) void PanelTearFeedback(FVector_NetQuantize Point);
    float ImpactPanelJolt=0;
    // Transient flex is reconstructed from the existing contact multicast.
    FVector PanelFlexPoint=FVector::ZeroVector;
    float PanelFlexTime=-100.f,PanelFlexStrength=0.f;
    float MountLastTravel[4]={},MountCooldown=0.f,MountLastYawLoad=0.f;
    bool bMountSampleValid=false;
    int32 ContactFeedbackCount=0,ScrapeFeedbackCount=0,TearFeedbackCount=0;
    UFUNCTION(NetMulticast,Unreliable) void MagnetFeedback(ACRVehicle* Target);
    void UpdateDrivingFX(float Delta);
    UPROPERTY(Replicated) float LastHitTime=-100;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UAudioComponent> EngineAudio;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UAudioComponent> TyreAudio;
    void ExplodeWreck();
    bool bWreckBlastApplied=false;
    UFUNCTION(NetMulticast,Reliable) void WreckExplosion(FVector_NetQuantize Point,float Strength);
    float MaxHealth() const;
    float Speed() const;
    FString DisplayName() const;
    FString AbilityName() const;
    float AppliedThrottle() const { return DriveThrottle; }
    FLinearColor Color() const;
    bool IsAvailable() const { return Health>0 && !Driver && !IsPhasing() && !IsTeleporting(); }
private:
    bool bRigidBodyReady=false;
    float LastDriveInput=-100;
    float NextParkingSupportCheck=0;
    float OutsideArenaTime=0;
    float NextLightFeedback=0;
    float NextScrapeFeedback=0,NextBodyworkAudio=0;
    friend class FCRRoadRecoveryTest;
    UPROPERTY(Replicated) float ImpactRecoveryUntil=0;
    FVector LastPhysicsVelocity=FVector::ZeroVector;
    FVector LastPhysicsSpin=FVector::ZeroVector;
    float BodySoilLoad=0,NextBodyGroundCue=0,NextBodyGroundDamage=0;
    void UpdateBodyGroundContact(float Delta);
    void BodyGroundImpact(const FHitResult& Hit,UPrimitiveComponent* Support);
    UFUNCTION(NetMulticast,Unreliable) void BodyGroundCue(FVector_NetQuantize Point,FVector_NetQuantizeNormal Normal,uint8 Surface,float Strength);
    TMap<TWeakObjectPtr<ACRVehicle>,float> PairImpactCooldowns;
    float NextSmoke=0;
    float NextExhaustFX=0;
    float NextGroundFX=0,NextBoostFX=0,FXAirTime=0,FXFallSpeed=0,ShieldVisualStarted=-100;
    bool bFXBoost=false,bFXShield=false,bBurgundyShield=false;
    FVector LastTyreFX[4]={};
    bool bHaveTyreFX[4]={false,false,false,false};
    bool bChassisAirborne=false;
    FRotator ChassisRate=FRotator::ZeroRotator;
    float SuspensionOffset=0, SuspensionSpeed=0;
    FVector PreviousChassisVelocity=FVector::ZeroVector;
    FRotator LoadTransfer=FRotator::ZeroRotator;
    float PreviousChassisYaw=0;
    bool bHaveChassisSample=false;
    FVector GroundVisualOffset=FVector::ZeroVector;
    bool bMechanicalLoaded=false;
    uint8 MechanicalKind=255;
    uint8 LastDamageStage=0;
    uint32 SpawnedMechanicalDebris=0;
    float NextCollisionDamage=0;
    float LastCollisionDose=0;
    FVector LastCollisionLocal=FVector::ZeroVector;
    float NextGearChange=0;
    float DriveThrottle=0;
    float ServicePressure=0;
    float LoadedRoadGrip=0;
    float MechanicalWheelAngle=0,RotorAngle=0,RotorSpeed=0;
    FVector MagnetPullTarget=FVector::ZeroVector;
    float MagnetPullUntil=0;
    bool bImportedVehicleLoaded=false;
    uint8 ImportedModelKind=255;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> ImportedMaterials;
    bool bTrapPickupLoaded=false;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> TrapPickupMaterial;
    bool bJumpKartLoaded=false;
    uint32 SpawnedModuleDebris=0;
    float JumpKartWheelAngle=0;
};

UCLASS()
class CRASHESCAPE_API ACRDriver : public ACharacter
{
    GENERATED_BODY()
public:
    ACRDriver(const FObjectInitializer& ObjectInitializer=FObjectInitializer::Get());
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float Delta) override;
    virtual FVector GetVelocity() const override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    virtual void NotifyHit(UPrimitiveComponent* MyComp,AActor* Other,UPrimitiveComponent* OtherComp,bool bSelfMoved,FVector Location,FVector Normal,FVector Impulse,const FHitResult& Hit) override;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USpringArmComponent> Boom;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Camera;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Body;
    UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UStaticMeshComponent>> ClayParts;
    UPROPERTY(ReplicatedUsing=Refresh) uint8 ColorIndex=0;
    TWeakObjectPtr<ACRVehicle> BotTargetVehicle;
    UPROPERTY(ReplicatedUsing=Refresh) TObjectPtr<ACRVehicle> Vehicle;
    UPROPERTY(ReplicatedUsing=Refresh) bool bDead=false;
    UPROPERTY(ReplicatedUsing=Refresh) bool bSteeringControls=false;
    UPROPERTY(Replicated) float FootDashReadyAt=0;
    bool CanFootDash() const;
    void StartFootDash(const FVector& Direction);
    void ApplyFootDash(const FVector& Direction);
    UFUNCTION(Server,Reliable) void ServerFootDash(FVector_NetQuantizeNormal Direction,uint8 Request);
    UFUNCTION(Client,Reliable) void RejectFootDash(uint8 Request,float ReadyAt);
    uint8 FootDashRequest=0;
    UPROPERTY(Replicated) float FootWaveReadyAt=0;
    bool CanFootWave() const;
    UFUNCTION(Server,Reliable) void UseFootWave();
    UFUNCTION(NetMulticast,Unreliable) void FootSkillCue(uint8 Skill);
    // Prototype personal skill for Punk only; other characters retain FootWave.
    bool HasSideGripSkill() const {return ColorIndex==10&&!IsA<ACRMonkey>();}
    UPROPERTY(ReplicatedUsing=RefreshSideGrip) FCRSideGrip SideGrip;
    UPROPERTY(Replicated) float SideGripReadyAt=0;
    UFUNCTION() void RefreshSideGrip();
    UFUNCTION(Server,Reliable) void UseSideGrip(FVector_NetQuantizeNormal Direction);
    bool TrySideGrip(ACRVehicle* Car);
    void ReleaseSideGrip(FVector Direction=FVector::ZeroVector,bool Knocked=false);
    bool UpdateSideGrip(float Delta);
    void UpdateSideGripPose();
    UFUNCTION(NetMulticast,Reliable) void SideGripReleased(FVector_NetQuantize Point,FVector_NetQuantize Velocity);
    UPROPERTY() TObjectPtr<UPoseableMeshComponent> SideGripPose;
    bool bSideGripApplied=false;
    FVector GripPreviousVelocity=FVector::ZeroVector;
    float GripHardTurnTime=0;
    UPROPERTY(Replicated) float ProtectedUntil=0;
    UPROPERTY(Replicated) float BoostUntil=0;
    UPROPERTY(Replicated) float AbilityReady=0;
    UPROPERTY(Replicated) float SecondaryAbilityReady=0;
    UPROPERTY(Replicated) float TertiaryAbilityReady=0;
    UPROPERTY(Replicated) float SharedAbilityReady=0;
    bool bRoomReady=false;
    UPROPERTY(Replicated) int32 VehiclesUsed=0;
    UPROPERTY(Replicated) float LongestJump=0;
    int32 LastDrivenVehicleKind=INDEX_NONE;
    float EliminatedAt=-1.f;
    UPROPERTY(Replicated) float AttackWindupUntil=0;
    UPROPERTY(Replicated) float AttackStartedAt=-100;
    float TomatoUntil=0.f;
    UPROPERTY(Replicated) ECRPickupKind HeldAbility=ECRPickupKind::None;
    UPROPERTY(Replicated) ECRPickupKind SecondaryAbility=ECRPickupKind::None;
    UPROPERTY(Replicated) ECRPickupKind TertiaryAbility=ECRPickupKind::None;
    static constexpr uint8 AbilitySlotCount = 3;
    static const TCHAR* AbilitySlotKey(uint8 Slot);
    ECRPickupKind AbilityInSlot(uint8 Slot) const;
    float SlotReadyAt(uint8 Slot) const;
    int32 FreeAbilitySlot() const;
    bool StoreAbility(ECRPickupKind Kind);
    UPROPERTY(Replicated) int32 TreesAwakened=0;
    UPROPERTY(Replicated) FString LastDamageReason;
    UPROPERTY(Replicated) float DamageNoticeUntil=0;
    FString PickupName() const;
    ECRPickupKind AbilityForHUD() const;
    float ActiveAbilityRemaining() const;
    UPROPERTY(Replicated) float HumanHealth=100;
    virtual void Hurt(float Amount,const FString& Reason);
    UPROPERTY(Replicated) int32 MinimapId=0;
    UPROPERTY(Replicated) bool bBot=false;
    // Identity survives the loss of PlayerState when a connection closes.
    FString ParticipantName;
    FString ParticipantAccountId;
    bool bReplacementBot=false;
    UFUNCTION() void Refresh();
    UFUNCTION(Server,Reliable) void Interact();
    UFUNCTION(Server,Reliable) void RequestEnter(ACRVehicle* Car);
    UFUNCTION(Server,Reliable) void UseAbility(FVector Target);
    UFUNCTION(Server,Reliable) void UseAbilitySlot(uint8 Slot,FVector Target);
    void ActivateAbilitySlot(uint8 Slot,const FVector& Target);
    UFUNCTION(Server,Reliable) void DeployWings();
    UFUNCTION(Server,Reliable) void SetSteeringControls(bool Enabled);
    UFUNCTION(Server,Unreliable) void DriveVehicle(float Throttle,float Steering,bool Handbrake=false);
    UFUNCTION(Server,Reliable) void SetRecoveryHeld(bool Held);
    UFUNCTION(Server,Reliable) void RequestQuickRecovery();
    void UpdateRecovery();
    UPROPERTY(Replicated) float RecoveryStartedAt=-1;
    UPROPERTY(Replicated) FString PickupNotice;
    UPROPERTY(Replicated) float PickupNoticeUntil=0;
    bool Enter(ACRVehicle* Car);
    void ExitVehicle(bool bWrecked);
    void Kill();
    float Time() const;
    virtual bool UsesImportedCharacter() const { return true; }
    virtual void ThinkAI();
    void ThinkVehicleAI();
    void InitBotStyle();
    float BotRepairThreshold() const;
    bool SeekBotRepairOrb();
    FVector BotCombatGoal(ACRDriver* Enemy,bool Final);
    ECRBotStyle BotStyle=ECRBotStyle::Rammer;
    ECRBotIntent BotIntent=ECRBotIntent::Travel;
    bool bBotStyleAssigned=false;
    FVector BotTacticGoal=FVector::ZeroVector;
    void DriveBotTo(const FVector& Goal,float StopRadius=160,bool BrakeAtGoal=true);
    bool UpdateBotTour(bool UrgentRepair);
    void FinishBotTour(bool Success);
    bool IsBotTouring() const { return BotTourPoints.Num()>0; }
    int32 BotToursCompleted=0,BotStuckEvents=0;
    void ReceiveCarImpact(ACRVehicle* Car,const FVector& Point);
    UFUNCTION(NetMulticast,Unreliable) void HitReaction();
    UPROPERTY(Replicated) float StaggerUntil=0;
    UFUNCTION(NetMulticast,Unreliable) void WarnAttack();
    UFUNCTION(NetMulticast,Unreliable) void EnvironmentImpact(FVector_NetQuantize Point,bool Wood);
    TWeakObjectPtr<ACRDriver> AITarget;
    float AIActions=0;
    float AICombatTime=0,LastThreatAt=0;
    int32 RamHits=0;
    bool UpdateBotRepair();
    void AbandonBotRepair(bool Failed);
    ACRArenaStation* GetBotRepairGoal() const;
    int32 RepairFailureCount(ACRArenaStation* Bay) const;
protected:
    virtual void ApplyCharacterModel();
    UPROPERTY() TObjectPtr<UBlendSpace1D> Locomotion;
private:
    TSet<TWeakObjectPtr<ACRVehicle>> DrivenCars;
    FVector BotGoal=FVector::ZeroVector,BotProgress=FVector::ZeroVector;
    TArray<FVector> BotRoute;
    TWeakObjectPtr<class ACRConceptRoute> BotStuntRoute;
    float BotStuntChooseAt=0,BotStuntUntil=0;
    float BotGoalUntil=0,BotPathAt=0,BotCheckAt=0,BotReverseUntil=0;
    float BotThreatRecognizedAt=0,BotNextAbilityAt=0;
    FVector BotPathGoal=FVector::ZeroVector;
    int32 BotRouteIndex=0;
    TArray<FVector> BotTourPoints;
    int32 BotTourIndex=0,BotStuckCount=0;
    FString BotTourKey;
    float BotTourChooseAt=0,BotTourExpires=0,BotCombatUntil=0,BotRepositionUntil=0;
    FVector BotReposition=FVector::ZeroVector;
    TWeakObjectPtr<ACRDriver> BotFlankTarget;
    float BotFlankSide=1,BotFlankChooseAt=0;
    TWeakObjectPtr<class ACRPowerup> BotRepairOrb;
    float BotRepairOrbSearchAt=0;
    bool bBotPreserving=false;
    TWeakObjectPtr<ACRArenaStation> BotRepair;
    struct FRepairExperience { int32 Failures=0;float AvoidUntil=0,LastFailure=0; };
    TMap<TWeakObjectPtr<ACRArenaStation>,FRepairExperience> RepairExperience;
    float BotRepairSearchAt=0,BotRepairProgressAt=0,BotRepairBestDistance=0,BotRepairExitUntil=0;
    FVector BotRepairApproach=FVector::ZeroVector,BotRepairExit=FVector::ZeroVector;
    bool bRepairApproachReached=false;
    TWeakObjectPtr<ACRVehicle> RecoveryCar;
    double NextQuickRecoveryRequest=0;
    FVector JumpStart=FVector::ZeroVector;
    bool bMeasuringJump=false;
    TWeakObjectPtr<ACRDriver> MeleeTarget;
    float NextCarSwap=0;
    FVector PreviousVelocity=FVector::ZeroVector;
    float NextImpact=0;
    float NextThink=0;
    float NextTargetChoice=0,NextProgressCheck=0,RecoverUntil=0,NextAIMelee=0;
    FVector LastAIPosition=FVector::ZeroVector;
    TWeakObjectPtr<ACRVehicle> AvoidVehicle;
    float AvoidVehicleUntil=0;
};

UCLASS()
class CRASHESCAPE_API ACRMonkey : public ACRDriver
{
    GENERATED_BODY()
public:
    ACRMonkey(const FObjectInitializer& ObjectInitializer=FObjectInitializer::Get());
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UPROPERTY(ReplicatedUsing=RefreshMeteorScale) bool bMeteorMonster=false;
    UFUNCTION() void RefreshMeteorScale();
    TWeakObjectPtr<ACRDriver> PursuitTarget;
    UPROPERTY(ReplicatedUsing=RefreshLatch) TObjectPtr<ACRVehicle> LatchedCar;
    UPROPERTY(ReplicatedUsing=RefreshLatch) int32 LatchSlot=0;
    UPROPERTY(ReplicatedUsing=RefreshLatch) float LatchStartedAt=-100;
    bool IsSphereMonkey() const { return LatchStartedAt>=0.f; }
    UFUNCTION() void RefreshLatch();
    void Latch(ACRVehicle* Car,int32 Slot);
    void ReleaseLatch();
    bool TickLatch(float Delta);
    float LatchExpires=0,LatchNextHit=0,LatchAirTime=0;
protected:
    virtual void ApplyCharacterModel() override;
private:
    float NextDecision=0;
    float NextPunch=0;
    UPROPERTY() TObjectPtr<UAnimSequence> GroundIdle;
    UPROPERTY() TObjectPtr<UAnimSequence> GroundRun;
    UPROPERTY() TObjectPtr<UAnimSequence> GroundFall;
    UPROPERTY() TObjectPtr<UAnimSequence> GroundStrike;
    UPROPERTY() TObjectPtr<UAnimSequence> LatchStrike;
    bool bUsesMonkey01Mesh=false;
    bool bPlayingAttack=false;
    float LatchTurnTime=0;
    int32 LatchSlaps=0;
    bool bLatchPoseApplied=false;
    FVector LatchMountPoint=FVector::ZeroVector;
    FTransform LatchMeshRest;
    TArray<FTransform,TInlineAllocator<16>> LatchClayRest;
    void AnimateVehicleLatch(float Age);
    UFUNCTION(NetMulticast,Unreliable) void LatchStrikeCue(FVector_NetQuantize Point);
};

UCLASS()
class CRASHESCAPE_API ACRBoss : public ACharacter
{
    GENERATED_BODY()
public:
    ACRBoss();
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Body;
    UPROPERTY(Replicated) float StunnedUntil=0;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
private:
    float NextThink=0;
    float NextAttack=0;
};

UCLASS()
class CRASHESCAPE_API ACRRocket : public AActor
{
    GENERATED_BODY()
public:
    ACRRocket();
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USphereComponent> Collision;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Visual;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UProjectileMovementComponent> Movement;
    UPROPERTY() TObjectPtr<ACRVehicle> LaunchVehicle;
    bool bExploded=false;
    float NextTrail=0;
    UFUNCTION() void Hit(UPrimitiveComponent* Component,AActor* Other,UPrimitiveComponent* OtherComp,FVector Impulse,const FHitResult& Result);
    UFUNCTION(NetMulticast,Unreliable) void ExplodeVisual();
};

UCLASS()
class CRASHESCAPE_API ACRMine : public AActor
{
    GENERATED_BODY()
public:
    ACRMine();
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Visual;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Indicator;
    UPROPERTY(Replicated) float ArmAt=0;
    UFUNCTION(NetMulticast,Unreliable) void ExplodeVisual();
    void Detonate();
private:
    bool bReadyFX=false;
    bool bDetonated=false;
};

UCLASS()
class CRASHESCAPE_API ACRGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ACRGameMode();
    virtual void InitGame(const FString& MapName,const FString& Options,FString& Error) override;
    virtual void InitGameState() override;
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual void PreLogin(const FString& Options,const FString& Address,const FUniqueNetIdRepl& Id,FString& Error) override;
    virtual APawn* SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer,const FTransform& SpawnTransform) override;
    void TriggerTreeAmbush(int32 TreeIndex,const FVector& TreeLocation,ACRDriver* Target);
    void FinishRound();
    void RestartRound();
    void StartRoomMatch();
    bool StartLocalMatchInPlace(APlayerController* Player);
    void CheckRoundEnd();
    virtual void PostLogin(APlayerController* NewPlayer) override;
    virtual void Logout(AController* Exiting) override;
    virtual FString InitNewPlayer(APlayerController* Player,const FUniqueNetIdRepl& Id,const FString& Options,const FString& Portal=TEXT("")) override;
    bool HandOffDisconnectedPlayer(AController* Player);
    ACRDriver* ClaimMatchBot(AController* Player);
    void SpawnMatchBots();
private:
    TMap<int32,float> TreeCooldowns;
    float NextAmbush=0;
    bool bMenu=false;
    int32 Bots=0;
    bool bRoom=false;
    float NextPressure=45;
    void InitializeArenaMatch();
    void UpdateRoundPressure();
    void UpdateFinalZone(float Delta);
    float NextZoneDamage=0;
    int32 NextPlayerSpawn=0;
    int32 PeakAlive=0;
    int32 PeakClients=0;
    bool bSmokeWrecked=false;
    float NextCar=25;
    void SpawnCar(int32 Slot);
};

UCLASS()
class CRASHESCAPE_API ACRController : public APlayerController
{
    GENERATED_BODY() friend class FCRHandlingRegression; friend void CRHandlingProof(UWorld* World);
public:
    ACRController();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Destroyed() override;
    virtual void SetupInputComponent() override;
    virtual void PlayerTick(float Delta) override;
    virtual void OnPossess(APawn* NewPawn) override;
    virtual void AcknowledgePossession(APawn* NewPawn) override;
    UFUNCTION(Server,Reliable) void ServerSelectCharacter(uint8 Index);
    void StartGame(bool bHost);
    void QueueStartingVehicle(int32 Kind);
    void ApplyStartingVehicle();
    ACRVehicle* FindStartingVehicle() const;
    int32 PendingStartingVehicle=-1;
    void StartTricycleTest();
    void StartMuscleTest();
    bool bGarageMuscle=true;
    void StartArmoredTest();
    bool bGarageArmored=true;
    bool bShowFleetStats=false;
    TSharedRef<SWidget> BuildFleetStats();
    void TricycleTestTick();
    void ShowMenu();
    void HideMenu();
    void GoToMenu();
    void ToggleMenu();
    void Navigate(FVector Goal);
    bool bMenuMap=false;
    void AddImpactKick(float Strength);
    void AddContactKick(const FVector& Point,float Strength);
    UFUNCTION(Server,Reliable) void RequestNextRound();
    UFUNCTION(Server,Reliable) void RequestStartMatch();
    UFUNCTION(Server,Reliable) void ServerToggleRoomReady();
    UFUNCTION(Client,Reliable) void ClientTomatoSplash();
    UFUNCTION(Server,Reliable) void ServerScheduleRoomStart();
    void NextSpectator();
    void PreviousSpectator();
    void WingsPressed();
    void SelectSpectator(int32 Direction=0);
    void RosterPressed();
    void RosterReleased();
    bool IsRosterVisible() const { return bRosterHeld; }
    void PublishPlatformName();
    UFUNCTION(Server,Reliable) void ServerPlatformName(const FString& Name);
    UFUNCTION(Client,Unreliable) void ClientCombatContact(ACRVehicle* Opponent);
private:
    enum class EMatchMenuPage : uint8 { Actions, Controls, Settings, Roster, Leave };
    EMatchMenuPage MatchMenuPage=EMatchMenuPage::Actions;
    void OpenMatchSettings();
    void CloseMatchSubpage();
    void RefreshMatchMenu();
    TSharedRef<SWidget> BuildMatchMenu();
    void MatchMenuQATick();
    bool bRosterHeld=false;
    float NextNameChangeAt=0;
    TSharedRef<SWidget> BuildMatchRoster();
    bool bRecoveryKeyHeld=false;
    FString NavigationHint;
    float NextNavigationHint=0;
    void UpdateNavigationHint();
    bool bFinalMusic=false;
    void UpdateMatchCues();
    void QuickRecoveryPressed();
    float CameraShakeAmount=.35f;
    UPROPERTY() TObjectPtr<ACRHUDPortrait> HUDPortrait;
    TSharedRef<SWidget> BuildVitalsPanel(bool Car=false);
    ACRDriver* HUDSubject() const;
    FCRContactCamera ContactCamera;
    bool bResultsShown=false;
    void ShowRoundResults();
    void SetCameraShakeAmount(float Value);
    void ArenaFeaturesSmokeTick();
    void MeteorQATick();
    UPROPERTY() TObjectPtr<ACRCharacterPreview> CharacterPreview;
    UPROPERTY() TObjectPtr<UAudioComponent> MenuMusic;
    float MusicVolume=.65f;
    void SetMusicVolume(float Value);
    int32 SelectedCharacter=0;
    int32 DraftCharacterSelection=INDEX_NONE;
    int32 FadingCharacterSelection=INDEX_NONE;
    double CharacterRevealStartedAt=0.0;
    bool bAnimateCharacterSelection=false;
    enum class EMenuPage : uint8 { Main, Vehicle, Character, Abilities, Connect, Settings, VehicleStyle, About, Play, CreateRoom, Derby, Races, Preparation, FindRoom };
    int32 SelectedVehicle=13;
    int32 SettingsTab=4,VehicleGalleryStart=0;
    FCRMenuPreferences SettingsDraft;
    void ApplyMenuSettings();
    TSharedRef<SWidget> BuildSettingsPanel();
    bool bConfirmDisplay=false;
    float DisplayConfirmDeadline=0;
    FIntPoint PreviousResolution;
    int32 PreviousWindowMode=1;
    void RevertDisplaySettings();
    void ChooseVehicle(int32 Kind);
    void ConfirmVehicle();
    int32 PreviewVehicleStyle=0;
    void OpenVehicleStyles();
    void PreviewStyle(int32 ID);
    void ApplyVehicleStyle();
    TSharedRef<SWidget> BuildVehicleStylesPanel();
    void VehicleStylesQATick();
    void NocturneSmokeTick();
    void BarracudaSmokeTick();
    void VectorSmokeTick();
    EMenuPage MenuPage=EMenuPage::Main;
    int32 PendingPlayMode=0;
    EMenuPage MatchSetupPage() const;
    void LaunchPreparedMatch();
    bool bRiverRace=false,bPolarRace=false;
    bool bPublicDerby=false;
    bool bFoundDerby=false;
    FString JoinAddress;
    FString RoomTitleDraft=TEXT("Комната Crash Escape");
    bool bConceptMenuArena=true;
    bool bRoomMenuVisible=false;
    void UpdateRoomMenu();
    void JoinRoom();
    TSharedRef<SWidget> BuildConceptFrontPage();
    TSharedRef<SWidget> BuildRoomMenu();
    void SetMenuPage(EMenuPage Page);
    void BeginCharacterSelection(int32 PlayMode);
    void ConfirmCharacter();
    TSharedRef<SWidget> BuildGarageMenu();
    void ChooseCharacter(int32 Index);
    void CharacterMenuSmokeTick();
    void RosterSmokeTick();
    TSharedRef<SWidget> BuildCharacterPanel();
    TSharedPtr<SWidget> Menu;
    TSharedPtr<SWidget> HUD;
    bool bCameraReady=false;
    float ChaseZoom=1050;
    float SmoothSpeed=0;
    float ChaseYaw=0;
    float ChasePitch=-18;
    float SteeringYaw=0;
    float ForwardInput=0;
    float RightInput=0;
    FVector ChaseFocus=FVector::ZeroVector;
    FVector LookAhead=FVector::ZeroVector;
    bool bUICursor=false;
    bool bFreeLookApplied=false;
    bool bRequestedSteering=false;
    bool bSmokeSteering=false;
    TWeakObjectPtr<ACRDriver> CameraDriver;
    uint32 PathSerial=0;
    TArray<FVector> Path;
    int32 PathIndex=0;
    TWeakObjectPtr<ACRVehicle> PendingVehicle;
    bool bSmokeEntered=false;
    float NextSmokeAction=0;
    FString Message;
    FLinearColor ReticleColor=FLinearColor::White;
    FString ReticleHint;
    TOptional<float> ReticleTargetHealth;
    TWeakObjectPtr<ACRVehicle> RecentCombatOpponent;
    float CombatOpponentUntil=0;
    float ReticlePulse=0;
    float ObservedAbilityReady=0;
    void ShowHUD();
    void UpdateReticle(float Delta);
    bool IsReticleVisible() const;
    void UpdateCamera(float Delta);
    void UpdateMovement(float Delta);
    void FreeLookSmokeTick(float Delta);
    void JumpKartSmokeTick(float Delta);
    void TrapPickupSmokeTick();
    void FleetSmokeTick();
    void MechanicalSmokeTick();
    void MonkeySmokeTick();
    void GameplayQASmokeTick();
    void ReleaseQASmokeTick();
    void ApplyCameraInputMode();
    void LookHorizontal(float Value);
    void LookVertical(float Value);
    void CursorPressed();
    void CursorReleased();
    bool AimTrace(FHitResult& Hit,FVector& Target) const;
    void AbilityPressed();
    void SecondaryAbilityPressed();
    void TertiaryAbilityPressed();
    TSharedRef<SWidget> BuildAbilitySlots();
    void CastClick();
    void InteractPressed();
    void Forward(float Value);
    void Right(float Value);
    void ZoomCamera(float Value);
    void CenterCamera();
    void HandbrakePressed();
    void StopFootJump();
    void FootDashPressed();
};