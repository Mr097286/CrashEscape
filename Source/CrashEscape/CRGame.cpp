#include "CRGame.h"
#include "CRDerbyRooms.h"
#include "Foundry/CRFoundryBalance.h"
#include "Foundry/CRFoundryLamps.h"
#include "Foundry/CRRaceWeapons.h"
#include "CRVehicleSize.h"
#include "CRDentZones.h"
#include "CRImpactLoad.h"
#include "CRPinch.h"
#include "CRTrio.h"
#include "CRTrioQueue.h"
#include "CRSideTrack.h"
#include "CRSalvageLook.h"
#include "CRDoorSkin.h"
#include "CRMovingFleetData.h"
#include "CRWarmup.h"
#include "Engine/GameInstance.h"
#include "CRDriveProfiles.h"
#include "CRPanelDebris.h"
#include "CRPassBomb.h"
#include "CRRocketScar.h"
#include "CRRunoverFX.h"
#include "CRPhysicsAudio.h"
#include "CRGame.h"
#include "CRMonkeyAssets.h"
#include "CRGameplayExperiments.h"
#include "CRPhaseEcho.h"
#include "CRPolishFX.h"
#include "CRChaosAbilities.h"
#include "CRCombatAbilities.h"
void CRCombatNet(UWorld* World);
void CRRecoverySmoke(UWorld* World);
void CRRecoveryGallery(UWorld* World);
#include "CRBowl.h"
#include "CRConceptBowl.h"
#include "CRDestructibleProp.h"
#include "CRMovement.h"
#include "CRSpringArm.h"
#include "CRPickups.h"
#include "CRCharacters.h"
#include "CRScenery.h"
#include "CRSpawnLayout.h"
#include "CRWorkshopStart.h"
#include "CRArenaFeatures.h"
#include "Components/AudioComponent.h"
#include "GameFramework/PlayerStart.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/BlendSpace1D.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Engine/SkeletalMesh.h"
#include "AIController.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NavigationSystem.h"
#include "Net/UnrealNetwork.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/ConstructorHelpers.h"
#include "TimerManager.h"

namespace
{
    bool Playing(UWorld* World, bool AllowSeating=false) { const auto* State=World->GetGameState<ACRGameState>(); return State && !State->bOver && !State->bLobby && !State->bWaitingForHost && (AllowSeating || !State->IsStarting()); }
    void SetupVisual(UStaticMeshComponent* Part,const FVector& Scale,bool Sphere=false)
    {
        static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
        static ConstructorHelpers::FObjectFinder<UStaticMesh> Ball(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
        Part->SetStaticMesh(Sphere?Ball.Object:Cube.Object);
        Part->SetRelativeScale3D(Scale);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
    }
    void Tint(UStaticMeshComponent* Part,FLinearColor Color)
    {
        if (auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype")))
        {
            auto* Dynamic=Cast<UMaterialInstanceDynamic>(Part->GetMaterial(0));
            if (!Dynamic) Dynamic=UMaterialInstanceDynamic::Create(Material,Part);
            Dynamic->SetVectorParameterValue(TEXT("Color"),Color);
            Part->SetMaterial(0,Dynamic);
        }
    }
    void Blast(UWorld* World,FVector Point,float Radius,float Damage,ACRDriver* Shooter=nullptr,ACRVehicle* SourceCar=nullptr,float ForceScale=1,float FootScale=1,float Lift=230,bool Rocket=false,AActor* DirectHit=nullptr,FVector CoverOffset=FVector::ZeroVector)
    {
        auto Visible=[&](AActor* A){FCollisionQueryParams Q(SCENE_QUERY_STAT(ExplosionCover),false,A);if(Shooter)Q.AddIgnoredActor(Shooter);if(SourceCar)Q.AddIgnoredActor(SourceCar);FHitResult H;return !World->LineTraceSingleByObjectType(H,Point+CoverOffset,A->GetActorLocation(),FCollisionObjectQueryParams(ECC_WorldStatic),Q);};
        TArray<ACRDriver*> Foot;
        for (TActorIterator<ACRDriver> It(World);It;++It) if (*It!=Shooter && !It->Vehicle && !It->bDead && !CRTrio::Allied(Shooter,*It) && FVector::DistSquared(It->GetActorLocation(),Point)<Radius*Radius && Visible(*It)) Foot.Add(*It);
        for (TActorIterator<ACRVehicle> It(World);It;++It) if (!It->IsPhasing() && !It->IsTeleporting() && *It!=SourceCar && (!Shooter||It->Driver!=Shooter) && !CRTrio::Allied(Shooter,It->Driver) && FVector::DistSquared(It->GetActorLocation(),Point)<Radius*Radius && Visible(*It)) { if(It->Driver){It->Driver->LastDamageReason=TEXT("Взрыв рядом");It->Driver->DamageNoticeUntil=World->GetTimeSeconds()+2;}if(It->UsesRigidBody()&&World->GetTimeSeconds()>=It->ShieldUntil){It->bCoasting=true;It->Collision->SetEnableGravity(true);It->Collision->WakeAllRigidBodies();It->Collision->AddImpulse(((It->GetActorLocation()-Point).GetSafeNormal2D()*320+FVector(0,0,Lift))*It->Collision->GetMass()*ForceScale);It->ForceNetUpdate();}
            // A nearby strike may be on the ground, outside the body. Project
            // the sheet response onto the exposed surface, once per victim.
            FVector Contact=Point;
            if(Rocket&&*It!=DirectHit&&It->Collision)
            {
                FVector Nearest;
                if(It->Collision->GetClosestPointOnCollision(Point,Nearest)>0.f)Contact=Nearest;
            }
            It->Damage(Damage,Contact);
        }
        for (auto* Person:Foot)
        {
            const bool HumanRocket=Rocket&&!Person->IsA<ACRMonkey>();
            const float Distance=FVector::Dist(Person->GetActorLocation(),Point);
            const float Amount=HumanRocket?(Person==DirectHit?FMath::Max(140.f,Person->HumanHealth):Distance<=200?120.f:FMath::GetMappedRangeValueClamped(FVector2D(200,Radius),FVector2D(85,25),Distance)):55*FootScale;
            Person->Hurt(Amount,TEXT("Взрыв"));
            if(HumanRocket&&Person->bDead)
            {
                const FVector Feet=Person->GetActorLocation()-FVector(0,0,Person->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
                ACRRunoverFX::Spawn(World,Feet,(Person->GetActorLocation()-Point).GetSafeNormal2D()*100,nullptr,Person,11,true);
                Person->HitReaction();
            }
        }
        for (TActorIterator<ACRBoss> It(World);It;++It) if (FVector::DistSquared(It->GetActorLocation(),Point)<Radius*Radius) It->StunnedUntil=World->GetTimeSeconds()+3;
        ACRDestructibleProp::Blast(World,Point,Radius,Damage,SourceCar?static_cast<AActor*>(SourceCar):Shooter?static_cast<AActor*>(Shooter):World->GetGameState());
    }
    FVector SlotPosition(int32 Slot)
    {
        return CRSpawnLayout::Car(Slot);
    }
    bool MoveBankStart(ACRVehicle* Car)
    {
        const FVector Start=Car->GetActorLocation();
        const float Distance=ACRBowl::BoundaryDistance(Start);
        if(Distance>0||Distance<-ACRBowl::BankWidth-ACRBowl::ShoulderWidth)return false;

        UWorld* World=Car->GetWorld();
        const float Angle=FMath::Atan2(Start.Y,Start.X);
        FCollisionQueryParams Query(SCENE_QUERY_STAT(CRBankStart),true,Car);
        if(Car->Driver)Query.AddIgnoredActor(Car->Driver);
        const FVector Scale=Car->GetActorScale3D();
        const auto* Model=CRMovingFleet::Find(Car->Kind);
        const FVector Extent=(Model?Model->Extent:Car->Collision->GetUnscaledBoxExtent())*Scale.GetAbs();
        for(float Inset:{CRSpawnLayout::CarInset,CRSpawnLayout::CarInset+260.f,CRSpawnLayout::CarInset-160.f})
            for(float Arc:{0.f,-.024f,.024f})
            {
                const FVector Point=ACRBowl::PointOnPerimeter(Angle+Arc,Inset);
                FHitResult Ground;
                if(!World->LineTraceSingleByObjectType(Ground,Point+FVector(0,0,100),Point-FVector(0,0,125),FCollisionObjectQueryParams(ECC_WorldStatic),Query)
                    ||Ground.ImpactNormal.Z<.93f)continue;
                const FQuat Rotation=FRotationMatrix::MakeFromZX(Ground.ImpactNormal,CRSpawnLayout::FacingCentre(Point).Vector()).ToQuat();
                FVector Position=Ground.ImpactPoint+FVector(0,0,Car->WheelBottom()*Scale.GetAbs().Z/Ground.ImpactNormal.Z);
                const FTransform Pose(Rotation,Position,Scale);
                bool Supported=true;
                double Lift=-50;
                for(int32 Wheel=0;Wheel<Car->WheelCount();++Wheel)
                {
                    const FVector Foot=Pose.TransformPosition(Car->PhysicsContact(Wheel));
                    FHitResult Contact;
                    if(!World->LineTraceSingleByObjectType(Contact,Foot+FVector(0,0,50),Foot-FVector(0,0,50),FCollisionObjectQueryParams(ECC_WorldStatic),Query)
                        ||Contact.ImpactNormal.Z<.9f)
                    {Supported=false;break;}
                    Lift=FMath::Max(Lift,Contact.ImpactPoint.Z-Foot.Z);
                }
                if(!Supported)continue;
                Position.Z+=Lift;
                // Check occupied space above the road with the full vehicle footprint.
                const FVector Clearance=Position+Rotation.RotateVector(FVector(0,0,Extent.Z*.42));
                const FCollisionShape Shape=FCollisionShape::MakeBox(FVector(Extent.X+24,Extent.Y+24,Extent.Z*.65));
                if(World->OverlapBlockingTestByChannel(Clearance,Rotation,ECC_PhysicsBody,Shape,Query))continue;
                Car->SetActorLocationAndRotation(Position,Rotation,false,nullptr,ETeleportType::TeleportPhysics);
                Car->SettleWheels(0,true);
                return true;
            }
        return false;
    }
    FVector EdgeStart(int32 Slot)
    {
        return CRSpawnLayout::Player(Slot);
    }
    FTransform PlayerStartTransform(UWorld* World,int32 Slot)
    {
        if(CRWorkshopStart::Active(World))return CRWorkshopStart::Driver(Slot);
        const FName Tag(*FString::Printf(TEXT("CR_Start_%02d"),Slot));
        for(TActorIterator<APlayerStart> It(World);It;++It)if(It->PlayerStartTag==Tag)return It->GetActorTransform();
        const FVector P=EdgeStart(Slot);return FTransform(CRSpawnLayout::FacingCentre(P),P);
    }
    bool UsesAuthoredLayout(UWorld* World)
    {
        if(CRConceptBowl::IsActive(World)||CRWorkshopStart::Active(World))return true;
        for(TActorIterator<ACRScenery> It(World);It;++It)if(It->bEditableLayout)return true;
        return false;
    }
}

void ACRGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ACRGameState,MinimapFrame);DOREPLIFETIME(ACRGameState,MatchRoster);
    DOREPLIFETIME(ACRGameState,StartTime);DOREPLIFETIME(ACRGameState,bWaitingForHost);
    DOREPLIFETIME(ACRGameState,RoomTitle);DOREPLIFETIME(ACRGameState,RoomCode);DOREPLIFETIME(ACRGameState,RoomStartAt);DOREPLIFETIME(ACRGameState,Phase);DOREPLIFETIME(ACRGameState,FinalThreeAt);
    DOREPLIFETIME(ACRGameState,EndTime); DOREPLIFETIME(ACRGameState,RestartAt);
    DOREPLIFETIME(ACRGameState,bOvertime);DOREPLIFETIME(ACRGameState,GameplayFeatures);DOREPLIFETIME(ACRGameState,FinalZoneStartedAt);
    DOREPLIFETIME(ACRGameState,Alive); DOREPLIFETIME(ACRGameState,bOver); DOREPLIFETIME(ACRGameState,Winner);
    DOREPLIFETIME(ACRGameState,Monkeys);
    DOREPLIFETIME(ACRGameState,bLobby);DOREPLIFETIME(ACRGameState,WinnerCharacter);DOREPLIFETIME(ACRGameState,RoundHighlights);
    DOREPLIFETIME(ACRGameState,RamReplay);
}

ACRVehicle::ACRVehicle()
{
    bReplicates=true; SetReplicateMovement(true); PrimaryActorTick.bCanEverTick=true;
    Collision=CreateDefaultSubobject<UBoxComponent>(TEXT("VehicleCollision")); SetRootComponent(Collision);
    Collision->SetBoxExtent(FVector(210,105,75)); Collision->SetCollisionProfileName(TEXT("BlockAllDynamic")); Collision->SetCanEverAffectNavigation(false);
    Collision->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
    Collision->CanCharacterStepUpOn=ECB_No;
    CabinCollision=CreateDefaultSubobject<UBoxComponent>(TEXT("CabinCollision"));CabinCollision->SetupAttachment(Collision);CabinCollision->SetRelativeLocation(FVector(0,0,88));CabinCollision->SetBoxExtent(FVector(110,80,65));CabinCollision->SetCollisionProfileName(TEXT("BlockAllDynamic"));CabinCollision->SetCollisionResponseToChannel(ECC_Camera,ECR_Ignore);CabinCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);CabinCollision->SetCanEverAffectNavigation(false);
    VisualRoot=CreateDefaultSubobject<USceneComponent>(TEXT("VehicleVisualRoot")); VisualRoot->SetupAttachment(Collision);
    const FVector Locations[]={FVector(0,0,0),FVector(120,0,40),FVector(-30,0,85),FVector(-30,0,140),FVector(0,-100,55),FVector(0,100,55),FVector(210,0,0),FVector(-210,0,0),FVector(135,-115,-30),FVector(135,115,-30),FVector(-135,-115,-30),FVector(-135,115,-30),FVector(-120,0,100)};
    const FVector Scales[]={FVector(4,2,.4),FVector(1.3,1.9,.6),FVector(1.5,1.6,.9),FVector(1.8,1.8,.2),FVector(2,.15,.6),FVector(2,.15,.6),FVector(.25,2.3,.35),FVector(.25,2.3,.35),FVector(.9,.45,.9),FVector(.9,.45,.9),FVector(.9,.45,.9),FVector(.9,.45,.9),FVector(.9,.9,.6)};
    for (int32 i=0;i<13;++i)
    {
        auto* Part=CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Module_%d"),i));
        Part->SetupAttachment(VisualRoot); SetupVisual(Part,Scales[i],i>=8&&i<12); Part->SetRelativeLocation(Locations[i]); Parts.Add(Part);
    }
    CreateJumpKartComponents();
    CreateTrapPickupComponent();
    CreateImportedVehicleComponent();
    CreateMechanicalParts();
    CreateFleetPanels();
    CreateSpecialMotion();
    ShieldBubble=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ShieldBubble"));ShieldBubble->SetupAttachment(VisualRoot);
    SetupVisual(ShieldBubble,FVector(6,4,4),true);ShieldBubble->SetVisibility(false);ShieldBubble->SetCastShadow(false);
    PhaseEcho=CreateDefaultSubobject<UCRPhaseEcho>(TEXT("PhaseEcho"));
    EngineAudio=CreateDefaultSubobject<UAudioComponent>(TEXT("EngineAudio"));EngineAudio->SetupAttachment(Collision);
    EngineAudio->bAutoActivate=false;EngineAudio->bAllowSpatialization=true;
    CreateDefaultSubobject<UCRSurfaceAudio>(TEXT("SurfaceAudio"));
    TyreAudio=CreateDefaultSubobject<UAudioComponent>(TEXT("TyreAudio"));TyreAudio->SetupAttachment(Collision);TyreAudio->bAutoActivate=false;TyreAudio->bAllowSpatialization=true;
}
bool ACRVehicle::IsPhasing() const { return PhaseEcho&&PhaseEcho->bPhased; }
float ACRVehicle::PhaseRemaining() const { return PhaseEcho?PhaseEcho->Remaining():0.f; }
float ACRVehicle::PhaseDriveMultiplier() const { return PhaseEcho?PhaseEcho->DriveMultiplier():1.f; }
float ACRVehicle::MaxHealth() const { return CRDriveProfiles::Get(Kind).Durability; }
float ACRVehicle::Speed() const
{
    // Ring limits are calibrated against measured road speed in fifth gear.
    // The derby keeps its own governor compensation and damage multipliers.
    const float Kmh=bOnFoundryGrid
        ?CRFoundryBalance::Kmh(int32(Kind))*(1.f+CRFoundryBalance::DraftSpeed*DraftStrength)*1.005f
        :CRDriveProfiles::Get(Kind).MaxKmh*1.06f;
    return Kmh/.036f*(HasJumpKartModel()?(1.f-.18f*MissingKartWheels()):1.f)*MechanicalSpeedMultiplier()*PhaseDriveMultiplier();
}
FLinearColor ACRVehicle::Color() const
{
    switch(Kind) { case ECRVehicleKind::Muscle:return FLinearColor(.25,.035,.65); case ECRVehicleKind::Armored:return FLinearColor(.28,.012,.02); case ECRVehicleKind::Tricycle:return FLinearColor(.8,.025,.018); case ECRVehicleKind::Hover:return FLinearColor(.05,.8,1); case ECRVehicleKind::Shield:return FLinearColor(.8,.65,.1); case ECRVehicleKind::Rocket:return FLinearColor(1,.08,.035); case ECRVehicleKind::Trap:return FLinearColor(.28,1,.08); case ECRVehicleKind::Jumper:return FLinearColor(.1,.3,1); case ECRVehicleKind::Bike:return FLinearColor(.03,1,.8); default:return FLinearColor(1,.38,.015); }
}
FString ACRVehicle::DisplayName() const
{
    return CRDriveProfiles::Name(Kind);
}
FString ACRVehicle::AbilityName() const
{
    if(Kind==ECRVehicleKind::Magnet)return TEXT("Магнит — притянуть машину");
    switch(Kind) { case ECRVehicleKind::Shield:return TEXT("Щит на 5 секунд"); case ECRVehicleKind::Hover:return TEXT("Форсаж"); case ECRVehicleKind::Rocket:return TEXT("Ракета по курсору"); case ECRVehicleKind::Trap:return TEXT("Мина позади"); case ECRVehicleKind::Jumper:return TEXT("Прыжок"); default:return TEXT("Нитро"); }
}
void ACRVehicle::BeginPlay() { Super::BeginPlay(); if(HasAuthority()&&!Driver&&!ImpactCount&&!DetachedMechanical&&!DetachedModules)Health=MaxHealth(); Refresh(); EnableRigidBody(); RefreshDriver(); }
void ACRVehicle::OnConstruction(const FTransform& Transform){Super::OnConstruction(Transform);Refresh();}
void ACRVehicle::Configure(ECRVehicleKind Value) { CRSalvageLook::Clear(*this); UCRSideTrack::Clear(*this); if(CRVehicleSize::Enlarged(int32(Kind))&&!CRVehicleSize::Enlarged(int32(Value)))SetActorScale3D(FVector(1)); CriticalExplodesAt=0;NextCriticalFX=0;NextCriticalBeep=0;bWreckBlastApplied=false; if(bBombShattered){bBombShattered=false;SetActorHiddenInGame(false);SetActorEnableCollision(true);SetActorTickEnabled(true);} Kind=Value; PanelWear.Init(0,11); Health=MaxHealth(); DetachedModules=0; SpawnedModuleDebris=0;DetachedMechanical=0;SpawnedMechanicalDebris=0;ImpactCount=0;LastDamageStage=0;NextCollisionDamage=0;ImpactRecoveryUntil=0;CurrentGear=0;EngineRPM=850;GearShiftUntil=0;NextGearChange=0;DriveThrottle=0;ServicePressure=0;LoadedRoadGrip=0;Dents.Reset();bMountSampleValid=false;MountLastYawLoad=0.f;MountCooldown=0.f;PairImpactCooldowns.Reset();TeleportDropExpires=0;Refresh();if(bRigidBodyReady)EnableRigidBody(); }
void ACRVehicle::OnRepVehicleHealth(float PreviousHealth)
{
    // Dents, panel wear and missing parts replicate independently. On the
    // current fleet only crossing the wreck boundary needs a full refresh.
    if(!HasMechanicalModel()||PreviousHealth<=0||Health<=0)Refresh();
}
void ACRVehicle::Refresh()
{
    if(CRVehicleSize::Enlarged(int32(Kind))&&!GetActorScale3D().Equals(FVector(CRVehicleSize::Scale(int32(Kind))),.0001f))SetActorScale3D(FVector(CRVehicleSize::Scale(int32(Kind))));
    if(bBombShattered){RefreshBombWreck();return;}
    // The spring arm ignores its owning pawn, but an attached vehicle is a separate actor.
    Collision->SetCollisionResponseToChannel(ECC_Camera,ECR_Ignore);
    const bool Bike=Kind==ECRVehicleKind::Bike;
    for (int32 i=0;i<Parts.Num();++i)
    {
        bool Visible=Health>0 || IsCritical() || i==0;
        if (Bike && (i==3||i==4||i==5||i==6||i==7||i==9||i==11||i==12)) Visible=false;
        Parts[i]->SetVisibility(Visible);
        Tint(Parts[i],i>=8&&i<12?FLinearColor(.018,.025,.035):i==2?FLinearColor(.08,.14,.2):i==12?FLinearColor(.75,.15,1):Color());
    }
    if (Bike)
    {
        Parts[0]->SetRelativeScale3D(FVector(2.8,.55,.3)); Parts[1]->SetRelativeScale3D(FVector(.75,.6,.75));
        Parts[2]->SetRelativeScale3D(FVector(1.1,.65,.35)); Parts[2]->SetRelativeLocation(FVector(-35,0,55));
        Parts[8]->SetRelativeLocation(FVector(125,0,-25)); Parts[10]->SetRelativeLocation(FVector(-125,0,-25));
        SetVehicleExtent(FVector(165,45,70));
    }
    else if (Kind==ECRVehicleKind::Nitro)
    {
        Parts[3]->SetVisibility(false); Parts[4]->SetVisibility(false); Parts[5]->SetVisibility(false);
        Parts[1]->SetRelativeScale3D(FVector(1.6,1.7,.3)); Parts[2]->SetRelativeScale3D(FVector(1.2,1.4,.35));
        Parts[12]->SetRelativeScale3D(FVector(.65,1.5,.75)); Tint(Parts[12],FLinearColor(0.f,.85f,1.f));
    }
    else if (Kind==ECRVehicleKind::Rocket)
    {
        Parts[2]->SetRelativeScale3D(FVector(2.6,1.7,1.3)); Parts[2]->SetRelativeLocation(FVector(-30,0,100));
        Parts[3]->SetRelativeScale3D(FVector(2.9,1.95,.25)); Parts[3]->SetRelativeLocation(FVector(-30,0,175));
        Parts[12]->SetRelativeLocation(FVector(-30,0,210)); Parts[12]->SetRelativeScale3D(FVector(2.5,1.5,.5));
    }
    else if (Kind==ECRVehicleKind::Trap)
    {
        Parts[2]->SetRelativeLocation(FVector(85,0,90)); Parts[2]->SetRelativeScale3D(FVector(1.35,1.8,1.0));
        Parts[3]->SetRelativeLocation(FVector(85,0,155)); Parts[3]->SetRelativeScale3D(FVector(1.6,2,.2));
        Parts[12]->SetRelativeLocation(FVector(-110,0,65)); Parts[12]->SetRelativeScale3D(FVector(1.1,1.3,.3));
    }
    else if (Kind==ECRVehicleKind::Jumper)
    {
        Parts[0]->SetRelativeLocation(FVector(0,0,35));
        Parts[12]->SetRelativeLocation(FVector(-130,0,45)); Tint(Parts[12],FLinearColor(1.f,.8f,.02f)); Tint(Parts[3],FLinearColor(1.f,.8f,.02f));
    }
    Collision->SetCollisionEnabled(bRigidBodyReady?ECollisionEnabled::QueryAndPhysics:Health<=0?ECollisionEnabled::NoCollision:Driver?ECollisionEnabled::QueryOnly:ECollisionEnabled::QueryAndPhysics);
    RefreshJumpKart();
    RefreshTrapPickup();
    RefreshImportedVehicle();
    RefreshMechanicalParts();
    RefreshSpecialMotion();
    RefreshFleetPanels();
    RefreshDents();
}
void ACRVehicle::RefreshDriver()
{
    if(bBombShattered){RefreshBombWreck();return;}
    if(bRigidBodyReady)
    {
        if(GetAttachParentActor())DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
        // Match initialization can seat a bot before this authored vehicle's BeginPlay.
        if(Driver&&Driver->GetActorEnableCollision())Driver->Refresh();
        Collision->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        return;
    }
    if (Driver) { AttachToComponent(Driver->GetRootComponent(),FAttachmentTransformRules::SnapToTargetNotIncludingScale); SetActorRelativeLocation(FVector(0,0,WheelBottom()-102.15f)); AddTickPrerequisiteComponent(Driver->GetCharacterMovement()); }
    else { if(GetAttachParentActor()) DetachFromActor(FDetachmentTransformRules::KeepWorldTransform); VisualRoot->SetRelativeRotation(FRotator::ZeroRotator); VisualRoot->SetRelativeLocation(FVector::ZeroVector); }
    Collision->SetCollisionEnabled(bRigidBodyReady?ECollisionEnabled::QueryAndPhysics:Health<=0?ECollisionEnabled::NoCollision:Driver?ECollisionEnabled::QueryOnly:ECollisionEnabled::QueryAndPhysics);
}
void ACRVehicle::BreakPieces_Implementation(int32 First,int32 Count)
{
    if(!HasAuthority())return;
    for(int32 i=First;i<FMath::Min(First+Count,Parts.Num());++i)
    {
        if(!Parts[i]->IsVisible()||!Parts[i]->GetStaticMesh())continue;
        auto* Chunk=GetWorld()->SpawnActor<ACRPanelDebris>(Parts[i]->GetComponentLocation(),Parts[i]->GetComponentRotation());if(!Chunk)continue;
        Chunk->SetActorScale3D(Parts[i]->GetComponentScale());
        Chunk->LaunchPanel(Parts[i]->GetStaticMesh(),GetVelocity()*.6f+(FMath::VRand()+FVector(0,0,1.3))*240,true,Color());
    }
}

namespace
{
// Scale survival loss only after collision deduplication. Use the normal
// solver approach and the sheet load, never wheel speed or sliding speed.
// Abilities do not carry a rigid body sample. A rollover is still priced
// separately by BodyGroundImpact. Preserve the shielded contact contract.
float CollisionHealthFactor(const ACRVehicle& Car,float SheetLoad,uint8 Surface)
{
    const auto* Load=CRImpactLoad::For(Car);
    if(!Load||Surface==1||Load->ClosingSpeed<=850.f||SheetLoad<=6.f||
        FMath::Abs(Load->Inward.Z)>.55)return 1.f;
    if(Load->Across&&Car.GetWorld()->GetTimeSeconds()<Load->Across->ShieldUntil)return 1.f;
    const float Compression=FMath::SmoothStep(850.f,1260.f,Load->ClosingSpeed)
        *FMath::SmoothStep(6.f,12.f,SheetLoad);
    return 1.f+.14f*Compression;
}

// The front crush rail transfers a fraction of the compression into the
// bonnet. The second displacement shares the original contact's HP, audio
// and panel wear. Never generate a second collision for this load path.
bool CrushFrontRail(ACRVehicle& Car,const FVector& WorldHit,float Dose)
{
    const float Ratio=Dose/Car.MaxHealth();
    if(Ratio<.085f||!Car.HasMechanicalModel()||!Car.MechanicalParts[0]||
        !Car.MechanicalParts[0]->GetStaticMesh())return false;
    const FTransform Pose=Car.GetActorTransform();
    const FVector P=Pose.InverseTransformPosition(WorldHit);
    const auto Zones=CRDentZones::ForVehicle(Car,*Car.MechanicalParts[0]);
    const FBox& Nose=Zones.FrontBumper;
    const FBox& Hood=Zones.Hood;
    if((Zones.HasSeparateHood&&Car.IsPanelDetached(2))||
        !Nose.ExpandBy(FVector(18,9,13)).IsInsideOrOn(P)||P.X<Nose.Min.X-4.||
        CRDentZones::OnHood(Hood,P))return false;
    const double Across=FMath::Clamp((P.Y-Nose.GetCenter().Y)/FMath::Max(1.,Nose.GetExtent().Y),-1.,1.);
    const auto* Load=CRImpactLoad::For(Car);
    const float Direct=Load?FMath::Clamp(float(-Load->Inward.X),0.f,1.f):1.f;
    const float Compression=FMath::SmoothStep(.085f,.185f,Ratio)*Direct*CRImpactLoad::BonnetLoad(Load,Ratio);
    const float Transferred=Dose*Compression*(.46f-.12f*FMath::Abs(float(Across)));
    if(Transferred<2.5f)return false;
    const double FoldDepth=.65+.17*Compression-.08*FMath::Abs(Across);
    const FVector Fold(FMath::Lerp(Hood.Min.X,Hood.Max.X,FoldDepth),
        Hood.GetCenter().Y+Hood.GetExtent().Y*(Across*.78+(Load?Load->Shear.Y*.16:0.)),
        FMath::Lerp(Hood.Min.Z,Hood.Max.Z,.70));
    // Reserve the first free channel for the actual strike. The secondary
    // bonnet fold must never displace the primary bumper contact.
    Car.AddDent(WorldHit,Dose,true);
    {
        // A low bumper wedges underneath the front lip. Transfer this short
        // upward moment only to the hood; never feed it into chassis physics.
        const double Below=(Nose.GetCenter().Z-P.Z)/FMath::Max(1.,Nose.GetExtent().Z);
        const double Lever=FMath::SmoothStep(.16,.80,Below)*Compression;
        CRImpactLoad::FSample PanelLoad=Load?*Load:CRImpactLoad::FSample{&Car,FVector(-1,0,0),FVector::ZeroVector};
        PanelLoad.Inward.Z+=.64*Lever;
        PanelLoad.RailFraction=Ratio;
        TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,Load?&PanelLoad:nullptr);
        Car.AddDent(Pose.TransformPosition(Fold),Transferred,true);
    }
    Car.RefreshDents();
    return true;
}
}

void ACRVehicle::Damage(float Amount,TOptional<FVector> ImpactPoint,bool CollisionHit,uint8 ImpactSurface,bool InternalExplosion,float ImpactBodywork)
{
    if (!HasAuthority() || !FMath::IsFinite(Amount) || !FMath::IsFinite(ImpactBodywork) ||
        (ImpactPoint.IsSet()&&ImpactPoint.GetValue().ContainsNaN()) || Amount<=0 || IsPhasing() || !Playing(GetWorld())) return;
    // A car pair already has capped health damage and its own shared cooldown.
    // Surface 1 is rubber and must not be used to distinguish car pairs.
    const bool PairHit=!CollisionHit&&ImpactBodywork>0.f;
    const bool PhysicalCrash=ImpactPoint.IsSet()&&ImpactSurface!=4&&(CollisionHit||PairHit);
    if(PhysicalCrash)
        if(const auto* Load=CRImpactLoad::For(*this);Load&&Load->Across&&CRTrio::Allied(Driver,Load->Across->Driver))return;
    if(Health<=0)
    {
        // The first participant's blast may ignite the second car before the
        // authoritative pair callback applies its half of that same collision.
        // A genuine follow-up impact can detonate it; blast/weapon calls cannot.
        if(IsCritical()&&PhysicalCrash&&GetWorld()->GetTimeSeconds()>=ShieldUntil&&
            FMath::Max(CollisionHit?Amount*.5f:Amount,ImpactBodywork*.5f)>=MaxHealth()*.03f)
            ShatterFromBomb();
        return;
    }
    if(InternalExplosion){ShatterFromBomb();return;}
    if(IsTeleporting())return;
    // Survival damage is capped for playability; metal deformation still reflects
    // the impact before that cap. A hard wall hit can bend a bumper without
    // costing most of the vehicle's health.
    float BodyworkAmount=FMath::Max(ImpactBodywork,CollisionHit?FMath::Min(Amount,MaxHealth()*.18f):Amount);
    if(CollisionHit)
    {
        const float Now=GetWorld()->GetTimeSeconds();
        const FVector Local=GetActorTransform().InverseTransformPosition(ImpactPoint.Get(GetActorLocation()));
        Amount=FMath::Min(Amount*.34f,MaxHealth()*.06f);
        const float Dose=BodyworkAmount;
        if(Now<NextCollisionDamage)
        {
            // A second obstacle can catch the opposite flank during a spin.
            // Collapse manifold callbacks and only charge the difference when
            // a light initial contact is followed by a much harder compression.
            const bool NewSide=Now>=NextCollisionDamage-.54f&&
                FVector::DistSquared(Local,LastCollisionLocal)>FMath::Square(140.)&&
                FVector::DotProduct(Local.GetSafeNormal(),LastCollisionLocal.GetSafeNormal())<.35;
            if(!NewSide)
            {
                if(Dose<=FMath::Max(LastCollisionDose*1.6f,LastCollisionDose+MaxHealth()*.025f))return;
                BodyworkAmount-=LastCollisionDose;
                Amount=FMath::Max(0.f,Amount-LastCollisionDose*.34f);
            }
        }
        if(Now>=ShieldUntil)
        {
            NextCollisionDamage=Now+.70f;
            LastCollisionDose=Dose;
            LastCollisionLocal=Local;
        }
    }
    if(!InternalExplosion&&GetWorld()->GetTimeSeconds()<ShieldUntil){if(ImpactPoint.IsSet()||Amount>=1.f)ShieldImpact(ImpactPoint.Get(GetActorLocation()+GetActorForwardVector()*180));return;}
    // A fragile fuel system gives way under a real ram/wall impact. Normal
    // lethal weapon damage still keeps its existing three-second escape window.
    // Car-pair impacts already apply their own damage cap and pass bodywork
    // energy separately; they deliberately do not set CollisionHit.
    if(PhysicalCrash&&Health<=MaxHealth()*.12f&&
        FMath::Max(Amount,BodyworkAmount*.5f)>=MaxHealth()*.03f)
    {
        UE_LOG(LogTemp,Display,TEXT("CR_CRITICAL_COLLISION kind=%d hp=%.2f impact=%.2f"),
            int32(Kind),Health,FMath::Max(Amount,BodyworkAmount*.5f));
        ShatterFromBomb();return;
    }
    // Continuous driving wear changes durability only. Rebuilding panels,
    // materials and wheel transforms every frame causes hitches in a full match.
    if(!ImpactPoint.IsSet()&&Amount<1.f)
    {
        Health=FMath::Max(0.f,Health-Amount);
        if(Health<=0)BeginCriticalFailure();
        return;
    }
    if(UsesRigidBody()&&Amount>1){bCoasting=true;Collision->SetEnableGravity(true);Collision->WakeAllRigidBodies();}
    const bool SolidHit=PhysicalCrash&&(ImpactSurface==0||ImpactSurface==2);
    const uint8 OldLamps=SolidHit?CRDentZones::DamagedLamps(*this):0;
    if(ImpactPoint.IsSet()&&ImpactSurface!=4)
    {
        Amount*=PanelDamageMultiplier(ImpactPoint.GetValue());
        // Animate a real hit, including a bumper and its transferred fold
        // committed together. An editor pose or a garage reset snaps to rest.
        TGuardValue<bool> CrushScope(bCrushingContact,true);
        DamagePanels(BodyworkAmount,ImpactPoint.GetValue());
        if(!PhysicalCrash||(ImpactSurface!=0&&ImpactSurface!=2)||
            !CrushFrontRail(*this,ImpactPoint.GetValue(),BodyworkAmount))
            AddDent(ImpactPoint.GetValue(),BodyworkAmount);
        if(SolidHit&&PairHit)
        {
            const float ContactAt=GetWorld()->GetTimeSeconds();
            const auto Back=CRPinch::Apply(*this,ImpactPoint.GetValue(),BodyworkAmount,
                ContactAt<NextCollisionDamage?&LastCollisionLocal:nullptr);
            if(Back.IsSet())
            {
                // A simultaneous wall callback is a second report of this contact.
                // Keep the normal rule for a harder hit or a different flank.
                LastCollisionLocal=Back.GetValue();
                LastCollisionDose=BodyworkAmount;
                NextCollisionDamage=FMath::Max(NextCollisionDamage,ContactAt+.18f);
            }
        }
    }
    const float HealthLoss=PhysicalCrash?Amount*CollisionHealthFactor(*this,BodyworkAmount,ImpactSurface):Amount;
    Health=FMath::Max(0.f,Health-HealthLoss);
    if(FMath::Max(Amount,BodyworkAmount*.68f)>=MaxHealth()*.025f&&ImpactSurface!=4)
    {
        LastHitTime=GetWorld()->GetTimeSeconds();
        const bool NewLens=SolidHit&&(CRDentZones::DamagedLamps(*this)&~OldLamps)!=0;
        const uint8 FeedbackFlags=(PairHit?0:ImpactSurface)|(SolidHit?0x80:0)|(NewLens?0x40:0);
        ImpactFeedback(ImpactPoint.Get(GetActorLocation()+GetActorForwardVector()*170),
            FMath::Clamp(FMath::Max(Amount/25.f,BodyworkAmount/30.f),.25f,1.5f),FeedbackFlags);
    }
    if(ImpactSurface!=4&&Amount>=MaxHealth()*.025f)ImpactCount=uint8(FMath::Min(255,int32(ImpactCount)+1));
    if(Health<=0){BeginCriticalFailure();return;}
    if(ImpactSurface!=4)DamageMechanicalParts(ImpactPoint);
    if(HasJumpKartModel())DamageJumpKartModules(Amount,ImpactPoint);
    // DamagePanels and AddDent updated the affected meshes already. Rebuilding
    // the whole car here used to reset the pose and redo material work per hit.
    if(!HasMechanicalModel())Refresh();
    ForceNetUpdate();
}
void ACRVehicle::Tick(float Delta)
{
    Super::Tick(Delta);
    UpdateCriticalFailure();if(bBombShattered)return;
    if(IsTeleporting()){UpdatePortalTransit();return;}
    const FVector PriorVelocity=LastPhysicsVelocity;
    if(UsesRigidBody())PhysicsDrive(Delta);
    if(!UsesRigidBody()&&HasAuthority()&&!Driver&&Health>0&&GetWorld()->GetTimeSeconds()<MagnetPullUntil)
    {
        const FVector Offset=MagnetPullTarget-GetActorLocation();
        const float Step=FMath::Min(700.f*Delta,FMath::Max(0.f,float(Offset.Size2D())-500.f));
        // The parked chassis box touches the floor. Sweep a raised probe so the
        // ground does not block a horizontal pull; ParkOnGround follows its height.
        const FVector Lift(0,0,30),Start=GetActorLocation()+Lift,End=Start+Offset.GetSafeNormal2D()*Step;
        FHitResult Hit;FCollisionQueryParams Params(SCENE_QUERY_STAT(MagnetPull),false,this);
        GetWorld()->SweepSingleByChannel(Hit,Start,End,FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(95),Params);
        SetActorLocation((Hit.bBlockingHit?Hit.Location:End)-Lift);
        ParkOnGround();ForceNetUpdate();
        if(Hit.bBlockingHit||Step<=0)MagnetPullUntil=0;
    }
    if(Driver&&!UsesRigidBody())UpdateChassisMotion(Delta);
    if(!UsesRigidBody())UpdateWheelSuspension(Delta);
    AnimateJumpKart(Delta);
    AnimateMechanicalParts(Delta);
    if(bAnimatingDents)AdvanceDentAnimation(Delta);
    else if(!Dents.IsEmpty())CRDoor::UpdateFlex(*this,Delta,PriorVelocity);
    AnimateDamagedPanels(Delta);
    if(bOnFoundryGrid&&Kind==ECRVehicleKind::Tesak)CRFoundryLamps::Race(*this);
    AnimateSpecialMotion(Delta);
    UpdateFeedback(Delta);
    if (!UsesRigidBody() && HasAuthority() && Driver && Driver->GetVelocity().SizeSquared2D()>10000) Damage(Delta*(Driver->BoostUntil>Driver->Time()?.06f:.012f));
}
void ACRVehicle::PullToward(const FVector& Target)
{
    if(!HasAuthority()||Health<=0||IsPhasing()||IsTeleporting())return;
    if(UsesRigidBody()){bCoasting=true;Collision->SetEnableGravity(true);Collision->WakeAllRigidBodies();Collision->AddImpulse(((Target-GetActorLocation()).GetSafeNormal2D()*500+FVector(0,0,80))*Collision->GetMass());return;}
    if(Driver)Driver->LaunchCharacter((Target-GetActorLocation()).GetSafeNormal2D()*700+FVector(0,0,110),true,true);
    else {MagnetPullTarget=Target;MagnetPullUntil=GetWorld()->GetTimeSeconds()+.6f;}
}
void ACRVehicle::ParkOnGround()
{
    FHitResult Hit;
    const FVector P=GetActorLocation();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(ParkCar),false,this);
    // Search below the chassis, never above it: nearby walls/roofs must not lift a parked car.
    for(int32 Attempt=0;Attempt<8;++Attempt)
    {
        if(!GetWorld()->LineTraceSingleByObjectType(Hit,P+FVector(0,0,10),P-FVector(0,0,3000),FCollisionObjectQueryParams(ECC_WorldStatic),Params))return;
        if(Hit.ImpactNormal.Z>.65f)break;
        Params.AddIgnoredComponent(Hit.GetComponent());
    }
    if(Hit.bBlockingHit&&Hit.ImpactNormal.Z>.65f)
    {
        const FVector Normal=Hit.ImpactNormal;
        const FVector Heading=GetActorForwardVector().GetSafeNormal2D();
        const FQuat Rotation=FRotationMatrix::MakeFromZX(Normal,Heading).ToQuat();
        const FVector Scale=GetActorScale3D();
        double Depth=WheelBottom();
        if(UsesRigidBody()&&CRMovingFleet::IsIntegrated(Kind))
        {
            Depth=0.;
            for(int32 I=0;I<WheelCount();++I)Depth=FMath::Max(Depth,-PhysicsContact(I).Z);
        }
        FVector Position=Hit.ImpactPoint+FVector(0,0,Depth*FMath::Abs(Scale.Z)/Normal.Z);
        if(UsesRigidBody())
        {
            const FTransform RestPose(Rotation,Position,Scale);
            const double Reach=48.0*FMath::Abs(Scale.Z);
            double Lift=0.;
            double Gap[4]={};
            bool Found[4]={};
            for(int32 Wheel=0;Wheel<WheelCount();++Wheel)
            {
                const FVector Foot=RestPose.TransformPosition(PhysicsContact(Wheel));
                FHitResult Ground;
                if(GetWorld()->LineTraceSingleByObjectType(Ground,Foot+FVector(0,0,Reach),Foot-FVector(0,0,Reach),
                    FCollisionObjectQueryParams(ECC_WorldStatic),Params)&&Ground.ImpactNormal.Z>.65f)
                {
                    Gap[Wheel]=Ground.ImpactPoint.Z-Foot.Z;
                    Found[Wheel]=true;
                    Lift=FMath::Max(Lift,Gap[Wheel]);
                }
            }
            Lift=FMath::Min(Lift,18.0*FMath::Abs(Scale.Z));
            Position.Z+=Lift;
            if(CRMovingFleet::IsIntegrated(Kind))
            {
                GroundedWheels=0;
                for(int32 I=0;I<WheelCount();++I)
                {
                    const double Travel=(Gap[I]-Lift)*Normal.Z/FMath::Max(.01,FMath::Abs(Scale.Z));
                    WheelTravel[I]=Found[I]?float(FMath::Clamp(Travel,-14.,12.)):0.f;
                    if(Found[I]&&Travel>=-14.&&Travel<=12.&&!IsMechanicalWheelMissing(I))++GroundedWheels;
                }
            }
        }
        SetActorLocationAndRotation(Position,Rotation,false,nullptr,ETeleportType::TeleportPhysics);
        VisualRoot->SetRelativeRotation(FRotator::ZeroRotator);
        VisualRoot->SetRelativeLocation(FVector::ZeroVector);SettleWheels(0,true);
        if(HasJumpKartModel()&&Health<=0)RefreshJumpKart();
    }
}
void ACRVehicle::SettleWheels(float Delta,bool bImmediate)
{
    // A physical body and its wheel solver share one coordinate space. Never
    // add the old character-driven whole-car lift on top of tyre suspension.
    if(UsesRigidBody()){VisualRoot->SetRelativeTransform(FTransform::Identity);return;}
    if(HasMechanicalModel()&&Health<=0)
    {
        const auto Bounds=MechanicalParts[0]->GetStaticMesh()->GetBounds();
        VisualRoot->SetRelativeRotation(FRotator::ZeroRotator);
        VisualRoot->SetRelativeLocation(FVector(0,0,-WheelBottom()-(Bounds.Origin.Z-Bounds.BoxExtent.Z)+1.f));
        return;
    }
    // Match the visible tyres to the same collision surface used for driving.
    // Use the highest required support so a crest cannot bury a wheel in the ground.
    const bool Bike=Kind==ECRVehicleKind::Bike;
    FTransform Base=VisualRoot->GetComponentTransform();
    Base.SetLocation(GetActorLocation());
    float Required=-FLT_MAX;int32 Contacts=0;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(CRWheelContact),false,this);if(Driver)Params.AddIgnoredActor(Driver);
    for(int32 i=0;i<WheelCount();++i)
    {
        if(HasJumpKartModel()&&(DetachedModules&(1u<<(i+2))))continue;
        if(!HasJumpKartModel()&&Kind!=ECRVehicleKind::Hover&&IsMechanicalWheelMissing(i))continue;
        const FVector Wheel=Base.TransformPosition(FVector((i/2==0?1:-1)*(Bike?125.f:135.f),Bike?0:(i%2?115.f:-115.f),-WheelBottom()));
        // Bikes have one wheel at each end.
        const FVector Point=HasMechanicalModel()?Base.TransformPosition(MechanicalContact(i)):HasJumpKartModel()?Base.TransformPosition(JumpKartWheelContact(i)):HasTrapPickupModel()?Base.TransformPosition(TrapPickupWheelContact(i)):HasImportedVehicleModel()?Base.TransformPosition(ImportedVehicleContact(i)):Bike?Base.TransformPosition(FVector(i==0?125.f:-125.f,0,-WheelBottom())):Wheel;
        FHitResult Hit;
        if(GetWorld()->LineTraceSingleByObjectType(Hit,Point+FVector(0,0,90),Point-FVector(0,0,100),FCollisionObjectQueryParams(ECC_WorldStatic),Params)&&Hit.ImpactNormal.Z>.65f)
        {Required=FMath::Max(Required,float(Hit.ImpactPoint.Z-Point.Z));++Contacts;}
    }
    if(!Contacts)return;
    const FVector Desired=GetActorTransform().InverseTransformVectorNoScale(FVector(0,0,FMath::Clamp(Required,-45.f,60.f)));
    VisualRoot->SetRelativeLocation(bImmediate?Desired:FMath::VInterpTo(VisualRoot->GetRelativeLocation(),Desired,Delta,20.f));
}
void ACRVehicle::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ACRVehicle,PortalState);DOREPLIFETIME(ACRVehicle,CurrentGear);DOREPLIFETIME(ACRVehicle,EngineRPM);DOREPLIFETIME(ACRVehicle,GearShiftUntil);DOREPLIFETIME(ACRVehicle,ImpactRecoveryUntil);DOREPLIFETIME(ACRVehicle,Dents);DOREPLIFETIME(ACRVehicle,RecoveryReadyAt);DOREPLIFETIME(ACRVehicle,bCoasting);DOREPLIFETIME(ACRVehicle,ThrottleInput);DOREPLIFETIME(ACRVehicle,SteeringInput);DOREPLIFETIME(ACRVehicle,bHandbrake);DOREPLIFETIME(ACRVehicle,TyreMud);DOREPLIFETIME(ACRVehicle,GroundedWheels);DOREPLIFETIME(ACRVehicle,WheelSlip);DOREPLIFETIME(ACRVehicle,DrivingSurface);
    DOREPLIFETIME(ACRVehicle,CriticalExplodesAt);
    DOREPLIFETIME(ACRVehicle,bWingsDeployed);
    DOREPLIFETIME(ACRVehicle,bBombShattered);DOREPLIFETIME(ACRVehicle,Kind); DOREPLIFETIME(ACRVehicle,Health);DOREPLIFETIME(ACRVehicle,LastHitTime); DOREPLIFETIME(ACRVehicle,Driver);
    DOREPLIFETIME(ACRVehicle,EngineDisabledUntil);DOREPLIFETIME(ACRVehicle,SpringFlightUntil);DOREPLIFETIME(ACRVehicle,OilUntil);DOREPLIFETIME(ACRVehicle,TeleportImmuneUntil);
    DOREPLIFETIME(ACRVehicle,PanelWear);DOREPLIFETIME(ACRVehicle,DetachedModules); DOREPLIFETIME(ACRVehicle,ShieldUntil);
    DOREPLIFETIME(ACRVehicle,DetachedMechanical);DOREPLIFETIME(ACRVehicle,ImpactCount);
}

ACRDriver::ACRDriver(const FObjectInitializer& ObjectInitializer):Super(ObjectInitializer.SetDefaultSubobjectClass<UCRMovement>(ACharacter::CharacterMovementComponentName))
{
    CreateDefaultSubobject<UCRFootstepAudio>(TEXT("FootstepAudio"));
    PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.TickGroup=TG_PostPhysics; bReplicates=true; NetUpdateFrequency=60;
    GetCapsuleComponent()->InitCapsuleSize(34,100);
    GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
    auto* Move=GetCharacterMovement(); Move->MaxWalkSpeed=440; Move->MaxAcceleration=2200; Move->BrakingDecelerationWalking=1800;
    Move->bOrientRotationToMovement=true; Move->RotationRate=FRotator(0,400,0); Move->GravityScale=1; Move->JumpZVelocity=760.f; Move->AirControl=.35f;
    bUseControllerRotationYaw=false;
    Boom=CreateDefaultSubobject<UCRSpringArm>(TEXT("CameraArm")); Boom->SetupAttachment(GetRootComponent());
    Boom->SetUsingAbsoluteRotation(true); Boom->SetUsingAbsoluteLocation(true); Boom->SetRelativeRotation(FRotator(-18,0,0)); Boom->TargetArmLength=630; Boom->bDoCollisionTest=true;
    Boom->ProbeSize=28; Boom->PrimaryComponentTick.TickGroup=TG_PostPhysics; Boom->AddTickPrerequisiteComponent(GetCharacterMovement());
    Camera=CreateDefaultSubobject<UCameraComponent>(TEXT("Camera")); Camera->SetupAttachment(Boom,USpringArmComponent::SocketName);
    Camera->SetFieldOfView(70); Camera->bConstrainAspectRatio=false;
    Camera->PostProcessSettings.bOverride_VignetteIntensity=true; Camera->PostProcessSettings.VignetteIntensity=.22f;
    Camera->PostProcessSettings.bOverride_MotionBlurAmount=true; Camera->PostProcessSettings.MotionBlurAmount=0;
    Body=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ClayBody")); Body->SetupAttachment(GetRootComponent()); SetupVisual(Body,FVector(.5,.4,.7),true); ClayParts.Add(Body);
    const FVector Locations[]={FVector(0,0,55),FVector(0,-30,-5),FVector(0,30,-5),FVector(0,-15,-55),FVector(0,15,-55),FVector(21,-8,60),FVector(21,8,60)};
    for(int32 i=0;i<7;++i)
    {
        auto* Part=CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Clay_%d"),i)); Part->SetupAttachment(GetRootComponent());
        SetupVisual(Part,i==0?FVector(.46,.44,.5):i>=5?FVector(.06,.06,.06):FVector(.18,.18,.6),true); Part->SetRelativeLocation(Locations[i]); ClayParts.Add(Part);
    }
}
void ACRDriver::BeginPlay()
{
    Super::BeginPlay();if(HasAuthority()&&!bBot&&!IsPlayerControlled())ColorIndex=FMath::RandRange(0,CRCharacters::MirageSelection);
    if(UsesImportedCharacter())
    {
        // Monkeys can already have their own pose from the initial replication.
        if(!IsA<ACRMonkey>())
        {
            SetActorScale3D(FVector(1.08f));
            GetMesh()->SetRelativeLocation(FVector(0,0,-90.15f));GetMesh()->SetRelativeRotation(FRotator(0,-90,0));
            CacheInitialMeshOffset(GetMesh()->GetRelativeLocation(),GetMesh()->GetRelativeRotation());
        }
        GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);GetMesh()->SetCanEverAffectNavigation(false);
    }
    Refresh();
}
float ACRDriver::Time() const { const auto* State=GetWorld()->GetGameState(); return State?State->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds(); }
void ACRDriver::ApplyCharacterModel()
{
    CRCharacters::ApplyModel(GetMesh(),ColorIndex);
    Locomotion=LoadObject<UBlendSpace1D>(nullptr,*(CRCharacters::GameplayAssetFolder(ColorIndex)+TEXT("/BS_Locomotion.BS_Locomotion")));
}
void ACRDriver::Refresh()
{
    const bool Seated=Vehicle&&Vehicle->UsesRigidBody();
    auto* Capsule=GetCapsuleComponent();
    auto* Movement=GetCharacterMovement();
    static const FName SeatCollisionOff(TEXT("CR_SeatCollisionOff"));
    if(Seated)
    {
        // The pawn follows a rigid car from PostPhysics. Remove every pawn
        // shape and stop CharacterMovement before putting it inside the hull.
        if(!Tags.Contains(SeatCollisionOff))
        {
            Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            SetActorEnableCollision(false);
            Capsule->DestroyPhysicsState();
            Tags.Add(SeatCollisionOff);
        }
        if(Movement->MovementMode!=MOVE_None)Movement->DisableMovement();
    }
    if(UsesImportedCharacter())
    {
        ApplyCharacterModel();
    }
    if(GetMesh()->GetCollisionEnabled()!=ECollisionEnabled::NoCollision)
        GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GetCharacterMovement()->bOrientRotationToMovement=!(Vehicle && bSteeringControls);
    GetCharacterMovement()->bUseControllerDesiredRotation=Vehicle && bSteeringControls;
    for(int32 i=0;i<ClayParts.Num();++i)
    {
        ClayParts[i]->SetVisibility(!Vehicle && !bDead && !GetMesh()->GetSkeletalMeshAsset());
        const FLinearColor Color=UsesImportedCharacter()?FLinearColor::MakeFromHSV8(ColorIndex*17,175,235):FLinearColor(.23,.095,.025);
        Tint(ClayParts[i],i>=6&&i<8?FLinearColor(.015,.02,.025):i==1?FLinearColor(.95,.69,.43):Color);
    }
    if(!Seated)
        Capsule->SetCapsuleSize(Vehicle?(Vehicle->Kind==ECRVehicleKind::Bike?50:95):34,Vehicle||!UsesImportedCharacter()?100:88);
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera,ECR_Ignore);
    GetCapsuleComponent()->ClearMoveIgnoreActors();
    if(SideGrip.Car)GetCapsuleComponent()->IgnoreActorWhenMoving(SideGrip.Car,true);
    if(Vehicle)GetCapsuleComponent()->IgnoreActorWhenMoving(Vehicle,true);
    if(!Seated)
    {
        const bool LeftSeat=Tags.Remove(SeatCollisionOff)>0;
        if(LeftSeat)SetActorEnableCollision(true);
        Capsule->SetCollisionEnabled(bDead?ECollisionEnabled::NoCollision:ECollisionEnabled::QueryOnly);
        if(LeftSeat&&!bDead)
        {
            Capsule->CreatePhysicsState();
            Movement->SetMovementMode(MOVE_Walking);
        }
    }
    if(bDead)Movement->DisableMovement();
    GetMesh()->SetVisibility(!Vehicle&&!bDead&&!SideGrip.Car);GetMesh()->SetComponentTickEnabled(!Vehicle&&!bDead);
}
void ACRDriver::SetSteeringControls_Implementation(bool Enabled)
{
    bSteeringControls=Enabled && Vehicle && !bDead; Refresh(); ForceNetUpdate();
}
void ACRDriver::EndPlay(const EEndPlayReason::Type Reason)
{
    if(HasAuthority())
    {
        if(SideGrip.Car)ReleaseSideGrip();
        AbandonBotRepair(false);
        if(IsValid(Vehicle)&&Vehicle->Driver==this)
        {
            auto* Car=Vehicle.Get();Car->Driver=nullptr;Car->bCoasting=true;Car->bHandbrake=false;Car->SetDriveInput(0,0);
            Car->RefreshDriver();Car->ForceNetUpdate();Vehicle=nullptr;
        }
    }
    Super::EndPlay(Reason);
}
bool ACRDriver::Enter(ACRVehicle* Car)
{
    if(ActorHasTag(TEXT("CR_MeteorBoss")))return false;
    if (!HasAuthority() || bDead || Vehicle || SideGrip.Car || !IsValid(Car) || !Car->IsAvailable() || !Playing(GetWorld(),true) || FVector::DistSquared2D(GetActorLocation(),Car->GetActorLocation())>FMath::Square(340.f)) return false;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(EnterCar),false,this); Params.AddIgnoredActor(Car);
    FHitResult Hit; if(GetWorld()->LineTraceSingleByChannel(Hit,GetActorLocation(),Car->GetActorLocation()+FVector(0,0,40),ECC_Visibility,Params)) return false;
    GetCharacterMovement()->RemoveRootMotionSource(FName(TEXT("FootDash")));
    Vehicle=Car; Car->Driver=this;
    LastDrivenVehicleKind=int32(Car->Kind);
    if(!DrivenCars.Contains(Car)){DrivenCars.Add(Car);++VehiclesUsed;} GetCharacterMovement()->StopMovementImmediately();
    if(Car->UsesRigidBody())Refresh();
    SetActorLocation(Car->GetActorLocation()+FVector(0,0,102.15f-Car->WheelBottom()),false,nullptr,ETeleportType::TeleportPhysics);
    SetActorRotation(FRotator(0,Car->GetActorRotation().Yaw,0)); Car->RefreshDriver();
    if(!Car->UsesRigidBody())Refresh();
    ForceNetUpdate(); Car->ForceNetUpdate();
    UE_LOG(LogTemp,Display,TEXT("CR_ENTER type=%d"),int32(Car->Kind)); return true;
}
void ACRDriver::RequestEnter_Implementation(ACRVehicle* Car) { Enter(Car); }
void ACRDriver::Interact_Implementation()
{
    if (bDead || !Playing(GetWorld())) return;
    if(SideGrip.Car){ReleaseSideGrip();return;}
    if(Vehicle) { ExitVehicle(false); return; }
    ACRVehicle* Nearest=nullptr; double Best=FMath::Square(340.0);
    for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)
    { const double D=FVector::DistSquared2D(GetActorLocation(),It->GetActorLocation()); if(It->IsAvailable() && D<Best) { Best=D; Nearest=*It; } }
    Enter(Nearest);
}
void ACRDriver::ExitVehicle(bool bWrecked)
{
    if(Vehicle&&(Vehicle->IsPhasing()||Vehicle->IsTeleporting())&&!bWrecked)return;
    if(Vehicle&&bWrecked)Vehicle->CancelPortalTransit();
    if (!HasAuthority() || !Vehicle) return;
    auto* Car=Vehicle.Get(); const FVector Start=GetActorLocation(); const FVector Right=GetActorRightVector();
    FVector Destination=Start+Right*260;
    if(!bWrecked)
    {
        bool Found=false;
        for(const FVector& Direction : {Right,-Right,GetActorForwardVector(),-GetActorForwardVector()})
        {
            FVector Candidate=Start+Direction*290;
            FCollisionQueryParams Params(SCENE_QUERY_STAT(ExitCar),false,this); Params.AddIgnoredActor(Car);
            FHitResult Ground;
            if(!GetWorld()->LineTraceSingleByObjectType(Ground,Candidate+FVector(0,0,60),Candidate-FVector(0,0,400),FCollisionObjectQueryParams(ECC_WorldStatic),Params)||Ground.ImpactNormal.Z<.65f) continue;
            const float PersonScale=FMath::Abs(GetActorScale3D().Z),PersonRadius=34.f*PersonScale,PersonHalfHeight=(UsesImportedCharacter()?88.f:100.f)*PersonScale;
            Candidate.Z=Ground.ImpactPoint.Z+PersonHalfHeight+PersonRadius*(1.f/FMath::Max(.65f,float(Ground.ImpactNormal.Z))-1.f)+2.5f;
            FHitResult PathHit;const FCollisionShape Person=FCollisionShape::MakeCapsule(PersonRadius,PersonHalfHeight);
            if(FMath::Abs(Candidate.Z-Start.Z)>180)continue;
            // Suspension can put the seated origin below a standing capsule's
            // floor clearance. Check the path at standing height, then place
            // the full capsule on the separately verified ground position.
            FVector PathStart=Start,PathEnd=Candidate;
            PathStart.Z=PathEnd.Z=FMath::Max(Start.Z,Candidate.Z)+5.f;
            if(!GetWorld()->OverlapBlockingTestByChannel(Candidate,FQuat::Identity,ECC_Pawn,Person,Params)&&!GetWorld()->SweepSingleByChannel(PathHit,PathStart,PathEnd,FQuat::Identity,ECC_Pawn,Person,Params)) { Destination=Candidate; Found=true; break; }
        }
        if(!Found) return;
    }
    AbandonBotRepair(false);
    Car->bCoasting=true;Car->SetDriveInput(0,0);SetRecoveryHeld(false);Car->Driver=nullptr; Car->RefreshDriver(); Vehicle=nullptr; bSteeringControls=false;
    if(!bWrecked&&!Car->UsesRigidBody()) Car->ParkOnGround();
    ProtectedUntil=Time()+(bWrecked?2.5f:.5f); BoostUntil=0;
    SetActorLocation(bWrecked?Start+FVector(0,0,90):Destination,false,nullptr,ETeleportType::TeleportPhysics);
    Refresh();GetCharacterMovement()->StopMovementImmediately();GetCharacterMovement()->SetMovementMode(bWrecked?MOVE_Falling:MOVE_Walking);
    if(bWrecked)LaunchCharacter(Right*430+FVector(0,0,650),true,true);
    ForceNetUpdate(); Car->ForceNetUpdate();
}
void ACRDriver::Kill()
{
    if(!HasAuthority() || bDead || Vehicle || Time()<ProtectedUntil || !Playing(GetWorld())) return;
    if(SideGrip.Car)ReleaseSideGrip(FVector::ZeroVector,true);
    HumanHealth=0;bDead=true;EliminatedAt=Time(); GetCharacterMovement()->StopMovementImmediately(); Refresh(); ForceNetUpdate(); UE_LOG(LogTemp,Display,TEXT("CR_DRIVER_ELIMINATED"));
}
void ACRDriver::NotifyHit(UPrimitiveComponent* MyComp,AActor* Other,UPrimitiveComponent* OtherComp,bool bSelfMoved,FVector Location,FVector Normal,FVector Impulse,const FHitResult& Hit)
{
    Super::NotifyHit(MyComp,Other,OtherComp,bSelfMoved,Location,Normal,Impulse,Hit);
    if(Vehicle&&Vehicle->UsesRigidBody())return;
    if(!Vehicle)if(auto* Car=Cast<ACRVehicle>(Other)){ReceiveCarImpact(Car,Location);return;}
    if(!HasAuthority() || !Vehicle || bDead || Time()<NextImpact || Hit.bStartPenetrating || Other==Vehicle || (Other&&Other->IsA<ACRRocket>()) || Normal.Z>.45f || !Playing(GetWorld())) return;
    const float ImpactSpeed=FMath::Max(0.f,FVector::DotProduct(PreviousVelocity,-Normal));
    if(ImpactSpeed<650) return;
    // The capsule touches a bridge nose before CharacterMovement steps onto it.
    // A reachable walkable top must not count as a crash during that step.
    if(OtherComp&&OtherComp->GetCollisionObjectType()==ECC_WorldStatic)
    {
        const float Feet=GetActorLocation().Z-GetSimpleCollisionHalfHeight();
        const FVector Ahead=Location+PreviousVelocity.GetSafeNormal2D()*25;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(RampDamageContact),false,this);Q.AddIgnoredActor(Vehicle);
        FHitResult Top;const auto* Move=GetCharacterMovement();
        if(GetWorld()->LineTraceSingleByObjectType(Top,FVector(Ahead.X,Ahead.Y,Feet+Move->MaxStepHeight+3),FVector(Ahead.X,Ahead.Y,Feet-8),FCollisionObjectQueryParams(ECC_WorldStatic),Q)
            &&Top.ImpactNormal.Z>Move->GetWalkableFloorZ()&&Top.ImpactPoint.Z<=Feet+Move->MaxStepHeight&&Top.ImpactPoint.Z>=Feet-5)return;
    }
    if(auto* Scenery=Cast<ACRScenery>(Other);Scenery&&!IsA<ACRMonkey>())
        if(auto* Mode=GetWorld()->GetAuthGameMode<ACRGameMode>())Mode->TriggerTreeAmbush(Scenery->TreeIndexForHit(OtherComp,Hit.Item),Location,this);
    if(Other&&Other->ActorHasTag(TEXT("CR_AmbushTree"))&&!IsA<ACRMonkey>())
        for(const FName& Tag:Other->Tags)
            if(Tag.ToString().StartsWith(TEXT("CR_TreeID_")))
                if(auto* Mode=GetWorld()->GetAuthGameMode<ACRGameMode>())Mode->TriggerTreeAmbush(FCString::Atoi(*Tag.ToString().RightChop(10)),Other->GetActorLocation(),this);
    if(auto* OtherCar=Cast<ACRVehicle>(Other);OtherCar&&CRTrio::Allied(this,OtherCar->Driver))return;
    NextImpact=Time()+1.2f;
    LastDamageReason=TEXT("Столкновение");DamageNoticeUntil=Time()+1.8f;
    if(auto* Station=Cast<ACRArenaStation>(Other))Station->TriggerMeteor(this);
    if(Other&&!Other->IsA<ACRVehicle>()&&!Other->IsA<ACRDriver>())EnvironmentImpact(Location,Other->ActorHasTag(TEXT("CR_AmbushTree"))||Other->GetName().Contains(TEXT("Fence")));
    const float Damage=FMath::Clamp((ImpactSpeed-300)*.09f,15.f,90.f);
    auto* OwnCar=Vehicle.Get();
    if(auto* Person=Cast<ACRDriver>(Other)) { if(Person->Vehicle) Person->Vehicle->Damage(Damage,Location,true); else Person->Hurt(FMath::Clamp(ImpactSpeed*.025f,20.f,55.f),TEXT("Удар машиной")); }
    if(auto* Car=Cast<ACRVehicle>(Other)) Car->Damage(Damage,Location,true);
    if(auto* Boss=Cast<ACRBoss>(Other)) Boss->StunnedUntil=Time()+1.5f;
    OwnCar->Damage(Damage*.65f,Location,true);
}
void ACRDriver::Tick(float Delta)
{
    if(HasAuthority())UpdateRecovery();
    Super::Tick(Delta);
    if(UpdateSideGrip(Delta))return;
    if(Vehicle&&Vehicle->UsesRigidBody())
    {
        if(GetActorEnableCollision())Refresh();
        SetActorLocation(Vehicle->GetActorLocation()+FVector(0,0,102.15f-Vehicle->WheelBottom()),false,nullptr,ETeleportType::TeleportPhysics);
        SetActorRotation(FRotator(0,Vehicle->GetActorRotation().Yaw,0));
    }
    auto* Move=GetCharacterMovement();
    const bool MeteorBoss=ActorHasTag(TEXT("CR_MeteorBoss"));
    if(!MeteorBoss)Move->MaxWalkSpeed=bDead||!Playing(GetWorld())?0:Vehicle?(Vehicle->Speed()*(Time()<BoostUntil?1.65f:1)):440;
    Move->RotationRate=FRotator(0,Vehicle?200:540,0);
    if(!MeteorBoss)Move->MaxAcceleration=Vehicle?(Vehicle->Kind==ECRVehicleKind::Shield?2400:Vehicle->Kind==ECRVehicleKind::Bike?3900:3100):2200;
    Move->MaxStepHeight=Vehicle?62.f:45.f;
    Move->GroundFriction=Vehicle?(Vehicle->Kind==ECRVehicleKind::Hover?2.f:Vehicle->Kind==ECRVehicleKind::Shield?4.f:5.5f):8.f;
    Move->BrakingDecelerationWalking=Vehicle?800.f:1800.f;
    Move->GravityScale=1.f;
    Move->SetWalkableFloorAngle(Vehicle?65.f:60.f);
    Move->bMaintainHorizontalGroundVelocity=false;
    PreviousVelocity=GetVelocity();
    if(Locomotion&&!Vehicle&&!bDead)
        if(auto* Anim=GetMesh()->GetSingleNodeInstance())
        {
            const float Pace=GetVelocity().Size2D();Anim->SetBlendSpacePosition(FVector(Pace,0,0));
            if(CRCharacters::Get(ColorIndex).bHasDetailedPreview)
            {
                if(ColorIndex!=CRCharacters::MirageSelection)
                {
                    const float BlendPace=FMath::GetMappedRangeValueClamped(FVector2D(0,260),FVector2D(0,150),Pace)
                        +FMath::GetMappedRangeValueClamped(FVector2D(260,490),FVector2D(0,370),Pace);
                    Anim->SetBlendSpacePosition(FVector(BlendPace,0,0));
                }
                Anim->SetPlayRate(1.f);
            }
            else if(!IsA<ACRMonkey>())Anim->SetPlayRate(FMath::Clamp(Pace/520.f,1.f,1.25f));
        }
    if(HasAuthority())
    {
        const bool Air=Vehicle&&(Vehicle->UsesRigidBody()?Vehicle->GroundedWheels==0:Move->IsFalling());
        if(Air&&!bMeasuringJump){JumpStart=GetActorLocation();bMeasuringJump=true;}
        else if(!Air&&bMeasuringJump){if(Vehicle)LongestJump=FMath::Max(LongestJump,float(FVector::Dist2D(JumpStart,GetActorLocation())));bMeasuringJump=false;}
    }
    ThinkAI();
}
void ACRDriver::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ACRDriver,SideGrip);DOREPLIFETIME(ACRDriver,SideGripReadyAt);
    DOREPLIFETIME(ACRDriver,HumanHealth);DOREPLIFETIME(ACRDriver,StaggerUntil);DOREPLIFETIME(ACRDriver,HeldAbility);DOREPLIFETIME(ACRDriver,SecondaryAbility);DOREPLIFETIME(ACRDriver,SecondaryAbilityReady);DOREPLIFETIME(ACRDriver,SharedAbilityReady);DOREPLIFETIME(ACRDriver,RecoveryStartedAt);DOREPLIFETIME(ACRDriver,PickupNotice);DOREPLIFETIME(ACRDriver,PickupNoticeUntil);DOREPLIFETIME(ACRDriver,TreesAwakened);DOREPLIFETIME(ACRDriver,LastDamageReason);DOREPLIFETIME(ACRDriver,DamageNoticeUntil);
    DOREPLIFETIME(ACRDriver,Vehicle); DOREPLIFETIME(ACRDriver,bDead); DOREPLIFETIME(ACRDriver,ProtectedUntil);DOREPLIFETIME(ACRDriver,FootDashReadyAt);DOREPLIFETIME(ACRDriver,FootWaveReadyAt);
    DOREPLIFETIME(ACRDriver,BoostUntil); DOREPLIFETIME(ACRDriver,AbilityReady); DOREPLIFETIME(ACRDriver,ColorIndex);
    DOREPLIFETIME(ACRDriver,bBot);DOREPLIFETIME(ACRDriver,bSteeringControls);DOREPLIFETIME(ACRDriver,MinimapId);
    DOREPLIFETIME(ACRDriver,VehiclesUsed);DOREPLIFETIME(ACRDriver,LongestJump);DOREPLIFETIME(ACRDriver,AttackWindupUntil);
    DOREPLIFETIME(ACRDriver,AttackStartedAt);
    DOREPLIFETIME(ACRDriver,TertiaryAbility);
    DOREPLIFETIME(ACRDriver,TertiaryAbilityReady);
}

ACRMonkey::ACRMonkey(const FObjectInitializer& ObjectInitializer):Super(ObjectInitializer)
{
    AIControllerClass=AAIController::StaticClass();AutoPossessAI=EAutoPossessAI::PlacedInWorldOrSpawned;
    GetCapsuleComponent()->InitCapsuleSize(34.f,88.f);
    Body->SetRelativeScale3D(FVector(.65,.6,.8));
    ClayParts[1]->SetRelativeScale3D(FVector(.6,.55,.55));
    ClayParts[2]->SetRelativeScale3D(FVector(.22,.24,.86));ClayParts[2]->SetRelativeLocation(FVector(0,-43,-8));
    ClayParts[3]->SetRelativeScale3D(FVector(.22,.24,.86));ClayParts[3]->SetRelativeLocation(FVector(0,43,-8));
    const FVector ExtraLocations[]={FVector(0,-32,58),FVector(0,32,58),FVector(-38,0,-20),FVector(-62,0,5),FVector(-65,0,30)};
    for(int32 i=0;i<5;++i)
    {
        auto* Part=CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("MonkeyDetail_%d"),i));Part->SetupAttachment(GetRootComponent());
        SetupVisual(Part,i<2?FVector(.28,.2,.3):FVector(.25,.16,.38),true);Part->SetRelativeLocation(ExtraLocations[i]);ClayParts.Add(Part);
    }
}
void ACRMonkey::ApplyCharacterModel()
{
    if(GetNetMode()==NM_DedicatedServer||bUsesMonkey01Mesh)return;
    if(auto* Asset=LoadObject<USkeletalMesh>(nullptr,CRMonkeyAssets::Mesh))
    {
        const FBox Bounds=Asset->GetBounds().GetBox();
        const double Scale=CRMonkeyAssets::GroundHeight/FMath::Max(1.,Bounds.GetSize().Z);
        const FRotator Facing(0,CRMonkeyAssets::MeshYaw,0);
        const double CapsuleBottom=-GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
        const FVector Base(0,0,CapsuleBottom-Bounds.Min.Z*Scale);
        GetMesh()->EmptyOverrideMaterials();
        GetMesh()->SetSkeletalMesh(Asset);
        GetMesh()->SetRelativeTransform(FTransform(Facing,Base,FVector(Scale)));
        for(const auto& Part:ClayParts)Part->SetVisibility(false);
        CacheInitialMeshOffset(Base,Facing);
        Locomotion=nullptr;
        GroundIdle=LoadObject<UAnimSequence>(nullptr,CRMonkeyAssets::Idle);
        GroundRun=LoadObject<UAnimSequence>(nullptr,CRMonkeyAssets::Run);
        GroundFall=LoadObject<UAnimSequence>(nullptr,CRMonkeyAssets::Fall);
        GroundStrike=LoadObject<UAnimSequence>(nullptr,CRMonkeyAssets::Swipe);
        if(GroundIdle)GetMesh()->PlayAnimation(GroundIdle,true);
        bUsesMonkey01Mesh=true;
        return;
    }
    auto* Asset=LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/Characters/ManiacMonkey/SK_Monkey.SK_Monkey"));
    Locomotion=LoadObject<UBlendSpace1D>(nullptr,TEXT("/Game/Characters/ManiacMonkey/BS_Locomotion.BS_Locomotion"));
    if(!GroundStrike)GroundStrike=LoadObject<UAnimSequence>(nullptr,TEXT("/Game/Characters/ManiacMonkey/A_Attack.A_Attack"));
    if(Asset&&GetMesh()->GetSkeletalMeshAsset()!=Asset)
    {
        GetMesh()->EmptyOverrideMaterials();GetMesh()->SetSkeletalMesh(Asset);
        const FVector Base(0,0,-90.15);
        const FRotator Facing(0,-90,0);
        GetMesh()->SetRelativeLocationAndRotation(Base,Facing);
        CacheInitialMeshOffset(Base,Facing);
        if(Locomotion)GetMesh()->PlayAnimation(Locomotion,true);
    }
}
void ACRMonkey::BeginPlay()
{
    Super::BeginPlay();
    if(IsValid(LatchedCar))RefreshLatch();
}
void ACRMonkey::RefreshMeteorScale(){SetActorScale3D(FVector(bMeteorMonster?2.2:1.0));}
void ACRMonkey::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME(ACRMonkey,bMeteorMonster);DOREPLIFETIME(ACRMonkey,LatchedCar);DOREPLIFETIME(ACRMonkey,LatchSlot);DOREPLIFETIME(ACRMonkey,LatchStartedAt);
}
void ACRMonkey::Tick(float Delta)
{
    if(TickLatch(Delta))return;
    Super::Tick(Delta);
    const float Stun=FMath::Max(0.f,StaggerUntil-Time());
    const float Lean=FMath::Clamp(Stun/.25f,0.f,1.f)*FMath::Clamp((1.1f-Stun)/.15f,0.f,1.f);
    GetMesh()->SetRelativeRotation(FRotator(0,bUsesMonkey01Mesh?CRMonkeyAssets::MeshYaw:-90.f,Vehicle?0:-65*Lean));
    const float AttackTime=(Time()-AttackStartedAt)*(bUsesMonkey01Mesh?1.f:2.35f);
    const bool Swing=GroundStrike&&!Vehicle&&!bDead&&AttackTime>=0&&AttackTime<GroundStrike->GetPlayLength();
    if(Swing)
    {
        if(!bPlayingAttack)GetMesh()->PlayAnimation(GroundStrike,false);
        // Use replicated server time so late clients also see the correct strike phase.
        GetMesh()->SetPosition(AttackTime,false);bPlayingAttack=true;
    }
    else if(bUsesMonkey01Mesh&&!Vehicle&&!bDead)
    {
        const float Speed=GetVelocity().Size2D();
        UAnimSequence* Clip=GetCharacterMovement()->IsFalling()?GroundFall.Get():
            Speed>45.f?GroundRun.Get():GroundIdle.Get();
        if(Clip)
        {
            auto* Animation=GetMesh()->GetSingleNodeInstance();
            if(!Animation||Animation->GetCurrentAsset()!=Clip)GetMesh()->PlayAnimation(Clip,true);
            GetMesh()->SetPlayRate(Clip==GroundRun.Get()?FMath::Clamp(Speed/285.f,.7f,1.95f):1.f);
        }
        bPlayingAttack=false;
    }
    else if(bPlayingAttack)
    {
        if(Locomotion)GetMesh()->PlayAnimation(Locomotion,true);
        bPlayingAttack=false;
    }
    if(HasAuthority()&&bDead&&GetLifeSpan()<=0)SetLifeSpan(5);
}

void ACRGameMode::TriggerTreeAmbush(int32 TreeIndex,const FVector& TreeLocation,ACRDriver* Target)
{
    const float Now=GetWorld()->GetTimeSeconds();
    if(!HasAuthority()||!Target||Target->bDead||TreeIndex<0||Now<NextAmbush||Now<TreeCooldowns.FindRef(TreeIndex))return;
    int32 Active=0;for(TActorIterator<ACRMonkey> It(GetWorld());It;++It)Active+=!It->bDead;
    if(Active>=(GetGameState<ACRGameState>()->Phase>=2?6:3))return;
    FVector Position=TreeLocation-TreeLocation.GetSafeNormal2D()*480;
    Position=ACRBowl::ClampToArena(Position,-2350);Position.Z=ACRBowl::HeightAt(Position)+115;
    const FVector Above=Position+FVector(0,0,140);
    const FCollisionShape SweepShape=FCollisionShape::MakeCapsule(34.f,88.f);
    const FCollisionQueryParams Clearance(SCENE_QUERY_STAT(MonkeyTreeFall),false);
    const bool bClearDrop=!GetWorld()->SweepTestByChannel(Position,Above,FQuat::Identity,ECC_Pawn,SweepShape,Clearance);
    if(bClearDrop)Position=Above;
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
    if(auto* Monkey=GetWorld()->SpawnActor<ACRMonkey>(Position,FRotator::ZeroRotator,Spawn))
    {
        if(bClearDrop)Monkey->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
        ++Target->TreesAwakened;Monkey->PursuitTarget=Target;Monkey->ProtectedUntil=Now+1;
        TreeCooldowns.Add(TreeIndex,Now+40);NextAmbush=Now+3;
        UE_LOG(LogTemp,Display,TEXT("CR_MONKEY_AMBUSH tree=%d active=%d"),TreeIndex,Active+1);
    }
}

ACRBoss::ACRBoss()
{
    bReplicates=true; PrimaryActorTick.bCanEverTick=true;
    GetCapsuleComponent()->InitCapsuleSize(130,180); GetCharacterMovement()->MaxWalkSpeed=720;
    GetCharacterMovement()->SetWalkableFloorAngle(60.f); GetCharacterMovement()->bMaintainHorizontalGroundVelocity=false;
    GetCharacterMovement()->bOrientRotationToMovement=true; bUseControllerRotationYaw=false;
    AIControllerClass=AAIController::StaticClass(); AutoPossessAI=EAutoPossessAI::PlacedInWorldOrSpawned;
    Body=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BossBody")); Body->SetupAttachment(GetRootComponent()); SetupVisual(Body,FVector(2.4,2.4,3.3),true);
}
void ACRBoss::BeginPlay() { Super::BeginPlay(); Tint(Body,FLinearColor(.55,.02,.85)); }
void ACRBoss::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const { Super::GetLifetimeReplicatedProps(OutLifetimeProps); DOREPLIFETIME(ACRBoss,StunnedUntil); }
void ACRBoss::Tick(float Delta)
{
    Super::Tick(Delta); if(!HasAuthority()) return;
    auto* AI=Cast<AAIController>(GetController()); if(!AI) return;
    const float Time=GetWorld()->GetTimeSeconds();
    if(!Playing(GetWorld()) || Time<12 || Time<StunnedUntil) { AI->StopMovement(); return; }
    if(Time<NextThink) return; NextThink=Time+.3f;
    ACRDriver* Target=nullptr; double Best=DBL_MAX;
    for(TActorIterator<ACRDriver> It(GetWorld());It;++It)
    {
        double D=FVector::DistSquared2D(GetActorLocation(),It->GetActorLocation());
        if(!It->bDead && D<Best && Time>=It->ProtectedUntil) { Best=D; Target=*It; }
    }
    if(!Target) { AI->StopMovement(); return; }
    AI->MoveToActor(Target,100,false,true,true,nullptr,true);
    if(Best<FMath::Square(Target->Vehicle?290.f:210.f) && FMath::Abs(GetActorLocation().Z-Target->GetActorLocation().Z)<220 && Time>=NextAttack)
    { NextAttack=Time+1; if(Target->Vehicle) Target->Vehicle->Damage(40); else Target->Hurt(40,TEXT("Удар обезьяны")); }
}

ACRRocket::ACRRocket()
{
    bReplicates=true; SetReplicateMovement(true);PrimaryActorTick.bCanEverTick=true;
    Collision=CreateDefaultSubobject<USphereComponent>(TEXT("RocketCollision")); SetRootComponent(Collision); Collision->InitSphereRadius(22); Collision->SetCollisionProfileName(TEXT("BlockAllDynamic")); Collision->SetCanEverAffectNavigation(false);
    Visual=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Rocket")); Visual->SetupAttachment(Collision); SetupVisual(Visual,FVector(.8,.3,.3));
    // Resolve the projectile mesh with the class, before the first live shot.
    // Loading it in BeginPlay can leave a fast rocket invisible while its
    // render resources are still being prepared.
    static ConstructorHelpers::FObjectFinder<UStaticMesh> RocketMesh(TEXT("/Game/Prototype/Abilities/SM_Rocket.SM_Rocket"));
    if(RocketMesh.Succeeded()){Visual->SetStaticMesh(RocketMesh.Object);Visual->SetRelativeScale3D(FVector(1));}
    Movement=CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Projectile")); Movement->InitialSpeed=4200; Movement->MaxSpeed=6500;Movement->bForceSubStepping=true; Movement->ProjectileGravityScale=0; Movement->bRotationFollowsVelocity=true;
    Collision->OnComponentHit.AddDynamic(this,&ACRRocket::Hit);
}
void ACRRocket::BeginPlay()
{
    Super::BeginPlay();
    // ProjectileMovement supplies swept impacts. Do not also give Chaos a
    // moving rigid obstacle: that obstacle can shove its own launch vehicle.
    Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    ACRPolishFX::Burst(GetWorld(),GetActorLocation(),ACRPolishFX::Launch,1,GetActorForwardVector());
    if(GetInstigator())Collision->IgnoreActorWhenMoving(GetInstigator(),true);
    for(TActorIterator<ACRRocket> It(GetWorld());It;++It)if(*It!=this&&It->GetOwner()==GetOwner()){Collision->IgnoreActorWhenMoving(*It,true);It->Collision->IgnoreActorWhenMoving(this,true);}
    if(auto* Driver=Cast<ACRDriver>(GetInstigator());Driver&&Driver->Vehicle){LaunchVehicle=Driver->Vehicle;Collision->IgnoreActorWhenMoving(LaunchVehicle,true);}
    if(LaunchVehicle&&LaunchVehicle->Kind==ECRVehicleKind::Rocket&&!LaunchVehicle->bOnFoundryGrid)
    {
        Visual->SetRelativeScale3D(FVector(1.8));
        for(int32 i=0;i<2;++i)if(auto* Roof=LaunchVehicle->FindComponentByTag<UStaticMeshComponent>(FName(*FString::Printf(TEXT("RoofRocket%d"),i))))
        {
            Roof->SetVisibility(false);TWeakObjectPtr<UStaticMeshComponent> WeakRoof(Roof);FTimerHandle Handle;
            GetWorldTimerManager().SetTimer(Handle,[WeakRoof](){if(WeakRoof.IsValid())WeakRoof->SetVisibility(true);},6.f,false);
        }
    }
    if(GetNetMode()!=NM_DedicatedServer)
    {
        const float Scale=Visual->GetRelativeScale3D().X;
        auto* Flame=NewObject<UStaticMeshComponent>(this);Flame->SetupAttachment(Collision);Flame->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cone.Cone")));Flame->SetRelativeLocation(FVector(-.73f*100*Scale,0,0));Flame->SetRelativeRotation(FRotator(90,0,0));Flame->SetRelativeScale3D(FVector(.17,.17,.42)*Scale);Flame->SetCollisionEnabled(ECollisionEnabled::NoCollision);Flame->SetCastShadow(false);Flame->RegisterComponent();
        if(auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Abilities/M_SoftFX.M_SoftFX"))){auto* M=UMaterialInstanceDynamic::Create(Base,Flame);M->SetVectorParameterValue(TEXT("Color"),FLinearColor(5,1.7,.12));M->SetScalarParameterValue(TEXT("Opacity"),.8f);Flame->SetMaterial(0,M);}
    }
    if(HasAuthority())SetLifeSpan(5);
}
void ACRRocket::Tick(float Delta)
{
    Super::Tick(Delta);
    if(!bExploded&&GetNetMode()!=NM_DedicatedServer&&GetWorld()->GetTimeSeconds()>=NextTrail)
    {NextTrail=GetWorld()->GetTimeSeconds()+.035f;ACRFeedback::Emit(GetWorld(),GetActorLocation()-GetActorForwardVector()*(Visual->GetRelativeScale3D().X*85),3,.65f);}
}
void ACRRocket::Hit(UPrimitiveComponent*,AActor* Other,UPrimitiveComponent*,FVector,const FHitResult& Impact)
{
    if(!HasAuthority() || bExploded || Other==GetInstigator() || Other==LaunchVehicle) return;
    bExploded=true;
    // Trace cover from the exposed side before changing the ground collider.
    const FVector CoverOffset=Impact.bBlockingHit?FVector(Impact.ImpactNormal)*4.f:FVector::ZeroVector;
    if(!CRRaceWeapons::Impact(*this,Other,Impact))
        Blast(GetWorld(),Impact.bBlockingHit?FVector(Impact.ImpactPoint):GetActorLocation(),360,32.5f,Cast<ACRDriver>(GetInstigator()),LaunchVehicle,.5f,.5f,115,true,Other,CoverOffset);
    ACRRocketScar::Impact(GetWorld(),Impact,this);
    ExplodeVisual();Destroy();
}
void ACRRocket::ExplodeVisual_Implementation()
{
    if(GetNetMode()==NM_DedicatedServer) return;
    ACRPolishFX::Burst(GetWorld(),GetActorLocation(),ACRPolishFX::RocketBurst,1.f);
}
ACRMine::ACRMine()
{
    bReplicates=true;SetReplicateMovement(true);PrimaryActorTick.bCanEverTick=true;
    Visual=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mine")); SetRootComponent(Visual); SetupVisual(Visual,FVector(1));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Body(TEXT("/Game/Prototype/Abilities/ImpulseMine/SM_ImpulseMineBody.SM_ImpulseMineBody")),Lens(TEXT("/Game/Prototype/Abilities/ImpulseMine/SM_ImpulseMineLens.SM_ImpulseMineLens"));
    Visual->SetStaticMesh(Body.Object);Visual->SetCastShadow(true);
    Indicator=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MineReadyLight"));Indicator->SetupAttachment(Visual);SetupVisual(Indicator,FVector(1));Indicator->SetStaticMesh(Lens.Object);Indicator->SetRelativeLocation(FVector::ZeroVector);
}
void ACRMine::BeginPlay()
{
    Super::BeginPlay();
    if(GetNetMode()!=NM_DedicatedServer)for(int Slot=0;Slot<Indicator->GetNumMaterials();++Slot)Indicator->CreateAndSetMaterialInstanceDynamic(Slot);
    if(HasAuthority())
    {
        const auto* S=GetWorld()->GetGameState<ACRGameState>();ArmAt=(S?S->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds())+1;
        FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(MineGround),false,this);if(GetWorld()->LineTraceSingleByObjectType(H,GetActorLocation()+FVector(0,0,120),GetActorLocation()-FVector(0,0,350),FCollisionObjectQueryParams(ECC_WorldStatic),Q))SetActorLocationAndRotation(H.ImpactPoint+H.ImpactNormal*1.5f,FRotationMatrix::MakeFromZ(H.ImpactNormal).Rotator());
        SetLifeSpan(22);
    }
}
void ACRMine::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const {Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME(ACRMine,ArmAt);}
void ACRMine::ExplodeVisual_Implementation(){ACRPolishFX::Burst(GetWorld(),GetActorLocation(),ACRPolishFX::Explosion,.8f);}
void ACRMine::Tick(float Delta)
{
    Super::Tick(Delta);const auto* S=GetWorld()->GetGameState<ACRGameState>();const float Now=S?S->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();const bool Ready=ArmAt>0&&Now>=ArmAt;
    if(GetNetMode()!=NM_DedicatedServer)
    {
        if(Ready&&!bReadyFX){bReadyFX=true;ACRFeedback::Sound(GetWorld(),GetActorLocation(),TEXT("/Game/Audio/FX/SW_Arm.SW_Arm"),.25f);}
        const float Pulse=Ready?.78f+.22f*FMath::Sin(Now*4.f):.2f+.35f*FMath::Abs(FMath::Sin(Now*11.f));
        for(int Slot=0;Slot<Indicator->GetNumMaterials();++Slot)if(auto* M=Cast<UMaterialInstanceDynamic>(Indicator->GetMaterial(Slot)))M->SetScalarParameterValue(TEXT("Pulse"),Pulse);
    }
    if(!HasAuthority() || !Playing(GetWorld()) || !Ready) return;
    bool Trigger=false;for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)Trigger|=It->Health>0&&!It->IsPhasing()&&!It->IsTeleporting()&&FVector::DistSquared2D(GetActorLocation(),It->GetActorLocation())<FMath::Square(220.f)&&FMath::Abs(GetActorLocation().Z-It->GetActorLocation().Z)<200;
    for(TActorIterator<ACRDriver> It(GetWorld());It;++It)Trigger|=!It->bDead&&!It->Vehicle&&FVector::DistSquared2D(GetActorLocation(),It->GetActorLocation())<FMath::Square(150.f)&&FMath::Abs(GetActorLocation().Z-It->GetActorLocation().Z)<180;
    if(Trigger)Detonate();
}
void ACRMine::Detonate()
{
    if(!HasAuthority()||bDetonated||!Playing(GetWorld()))return;
    bDetonated=true;
    const FVector P=GetActorLocation();
    FHitResult Ground;FCollisionQueryParams Q(SCENE_QUERY_STAT(MineCrater),true,this);Q.bReturnPhysicalMaterial=true;
    if(GetWorld()->LineTraceSingleByObjectType(Ground,P+FVector(0,0,40),P-FVector(0,0,100),FCollisionObjectQueryParams(ECC_WorldStatic),Q)&&Ground.ImpactNormal.Z>.4f)
        ACRRocketScar::Impact(GetWorld(),Ground,this,1.2f);
    // Capture and launch exposed pedestrians, not their seated drivers. Use cover
    // so a mine on a bridge cannot launch someone underneath it.
    for(TActorIterator<ACRDriver> It(GetWorld());It;++It)
    {
        if(It->bDead||It->Vehicle||FVector::DistSquared(It->GetActorLocation(),P)>FMath::Square(420.f))continue;
        FHitResult Cover;FCollisionQueryParams Sight(SCENE_QUERY_STAT(MinePedestrian),false,this);Sight.AddIgnoredActor(*It);
        if(GetWorld()->LineTraceSingleByObjectType(Cover,P+FVector(0,0,35),It->GetActorLocation(),FCollisionObjectQueryParams(ECC_WorldStatic),Sight))continue;
        It->LaunchCharacter((It->GetActorLocation()-P).GetSafeNormal2D()*260+FVector(0,0,780),true,true);It->ForceNetUpdate();
    }
    // The impulse mine intentionally lifts a car clear of the road even with
    // the faster airborne gravity; ordinary driving/jumps receive no boost.
    Blast(GetWorld(),P+FVector(0,0,35),420,75,nullptr,nullptr,1.05f,1.f,950.f);
    ExplodeVisual();Destroy();
}

ACRGameMode::ACRGameMode() { PrimaryActorTick.bCanEverTick=true; DefaultPawnClass=ACRDriver::StaticClass(); PlayerControllerClass=ACRController::StaticClass(); GameStateClass=ACRGameState::StaticClass(); }
void ACRGameMode::InitGame(const FString& MapName,const FString& Options,FString& Error)
{
    bMenu=MapName.Contains(TEXT("MainMenu"))||(!UGameplayStatics::HasOption(Options,TEXT("Bots"))&&!UGameplayStatics::HasOption(Options,TEXT("Match"))&&!UGameplayStatics::HasOption(Options,TEXT("listen"))&&!IsRunningDedicatedServer()); Bots=FMath::Clamp(UGameplayStatics::GetIntOption(Options,TEXT("Bots"),14),0,14);
    bRoom=UGameplayStatics::HasOption(Options,TEXT("Room"));
    const bool Trio=CRTrio::Requested(MapName,Options);
    if(Trio){bMenu=false;Bots=CRTrio::Players-1;}
    if(bMenu)DefaultPawnClass=nullptr;
    Super::InitGame(MapName,Options,Error);
    if(GameSession)GameSession->MaxPlayers=Trio?CRTrio::Players:15;
}
void ACRGameMode::InitGameState()
{
    Super::InitGameState();if(auto* State=GetGameState<ACRGameState>()){State->bLobby=bMenu;State->GameplayFeatures=CRGameplay::ReadFeatures();
        if(CRTrio::Requested(GetWorld()->GetMapName(),OptionsString))State->GameplayFeatures|=CRTrio::ModeBit;
    }
}
void ACRGameMode::PreLogin(const FString& Options,const FString& Address,const FUniqueNetIdRepl& Id,FString& Error)
{
    Super::PreLogin(Options,Address,Id,Error); const int32 Limit=CRTrio::Active(GetWorld())?CRTrio::Players:15;
    if(Error.IsEmpty())Error=CRTrioQueue::Validate(GetWorld(),Options);
    if(Error.IsEmpty()&&UGameplayStatics::HasOption(Options,TEXT("FoundDerby")))Error=CRDerbyRooms::Validate(GetWorld());
    if(Error.IsEmpty()&&GetNumPlayers()>=Limit)Error=FString::Printf(TEXT("Room full: %d players."),Limit);
}
APawn* ACRGameMode::SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer,const FTransform& SpawnTransform)
{
    if(bMenu)return Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer,SpawnTransform);
    if(auto* Existing=ClaimMatchBot(NewPlayer))return Existing;
    // Humans waiting in the room occupy distinct starts. Bots are distributed
    // afterwards and explicitly skip those positions.
    const bool Trio=CRTrio::Active(GetWorld());
    const int Seat=Trio?CRTrioQueue::Seat(GetWorld(),NewPlayer):INDEX_NONE;
    if(Trio&&Seat==INDEX_NONE)return nullptr;
    const int32 RingSlot=Trio?CRTrio::GridSlot(Seat):NextPlayerSpawn++%CRMatchRoster::Capacity;
    if(CRWorkshopStart::Active(GetWorld()))
        if(auto* PC=Cast<ACRController>(NewPlayer);PC&&PC->PendingStartingVehicle<0)
            PC->QueueStartingVehicle(int32(CRMovingFleet::ActiveModels[RingSlot].Kind));
    auto* Pawn=Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer,PlayerStartTransform(GetWorld(),RingSlot));
    if(Trio)CRTrio::Assign(Cast<ACRDriver>(Pawn),Seat);
    return Pawn;
}
void CRDistributeParkedCars(UWorld* World,ACRVehicle* Respawn);
void ACRGameMode::SpawnCar(int32 Slot)
{
    FActorSpawnParameters Params; Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
    FVector Position=SlotPosition(Slot);
    const FVector Normal=ACRBowl::NormalAt(Position);
    Position.Z=ACRBowl::HeightAt(Position)+90/FMath::Max(.4f,float(Normal.Z));
    const FVector Heading=CRSpawnLayout::FacingCentre(Position).Vector();
    const FRotator Rotation=FRotationMatrix::MakeFromZX(Normal,Heading).Rotator();
    if(auto* Car=GetWorld()->SpawnActor<ACRVehicle>(Position,Rotation,Params))
    {
        const auto& Fleet=CRMovingFleet::ActiveModels;
        const auto Kind=FParse::Param(FCommandLine::Get(),TEXT("CRKartNetSmoke"))?ECRVehicleKind::Jumper:Fleet[Slot%UE_ARRAY_COUNT(Fleet)].Kind;
        Car->Configure(Kind);Car->ParkOnGround();
        if(PeakAlive>0)CRDistributeParkedCars(GetWorld(),Car);
    }
}
void ACRGameMode::BeginPlay()
{
    Super::BeginPlay(); if(bMenu) return;
    InitializeArenaMatch();
}
void ACRGameMode::InitializeArenaMatch()
{
    if(auto* GI=GetGameInstance())if(auto* Warmup=GI->GetSubsystem<UCRWarmup>())Warmup->PrepareMatch();
    auto* Round=GetGameState<ACRGameState>();Round->StartTime=GetWorld()->GetTimeSeconds()+(Bots>0&&GetNetMode()==NM_Standalone?3.f:0.f);Round->EndTime=Round->StartTime+240;Round->bWaitingForHost=bRoom&&!UGameplayStatics::HasOption(OptionsString,TEXT("AutoStart"));NextPressure=Round->StartTime+45;
    if(Round->bWaitingForHost)
    {
        extern void CRSetRoomIdentity(ACRGameState&,const FString&);
        CRSetRoomIdentity(*Round,UGameplayStatics::ParseOption(OptionsString,TEXT("RoomTitle")));
        CRDerbyRooms::Advertise(*this,UGameplayStatics::GetIntOption(OptionsString,TEXT("PublicDerby"),0)==1);
        CRTrioQueue::Install(*this,UGameplayStatics::GetIntOption(OptionsString,TEXT("Quick"),0)==1);
    }
    NextCar=Round->StartTime+25;
    // Older saved levels may still contain the retired bulldozer.
    for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)
    {
        if(It->Kind==ECRVehicleKind::Ram)It->Destroy();
        else if(!CRMovingFleet::IsSelectable(int32(It->Kind))){
            ECRVehicleKind Replacement=ECRVehicleKind::Muscle;
            switch(It->Kind){
            case ECRVehicleKind::Tricycle: Replacement=ECRVehicleKind::Hornet;break;
            case ECRVehicleKind::Nitro: Replacement=ECRVehicleKind::Klin;break;
            case ECRVehicleKind::Hover: Replacement=ECRVehicleKind::Virazh;break;
            case ECRVehicleKind::Jumper: Replacement=ECRVehicleKind::Forsazh;break;
            case ECRVehicleKind::Trap: Replacement=ECRVehicleKind::Klyk;break;
            case ECRVehicleKind::Magnet: Replacement=ECRVehicleKind::Bizon;break;
            default:break;
            }
            It->Configure(Replacement);
        }
    }
    int32 PlacedCars=0;for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)++PlacedCars;
    if(!PlacedCars&&CRWorkshopStart::Active(GetWorld()))CRWorkshopStart::SpawnFleet(GetWorld());
    else if(!PlacedCars&&!UsesAuthoredLayout(GetWorld()))for(int32 i=0;i<24;++i) SpawnCar(i);
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("CRKartNetSmoke")))
        for(TActorIterator<ACRVehicle> It(GetWorld());It;++It){It->Configure(ECRVehicleKind::Jumper);It->ParkOnGround();}
#endif
    for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)
        if(It->UsesRigidBody()&&!It->Driver&&It->Health>0)
        {
            It->ParkOnGround();
            It->bCoasting=false;
            It->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
            It->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
            It->Collision->SetEnableGravity(false);
            It->Collision->PutRigidBodyToSleep();
        }
    auto FitBankStarts=[this]()
    {
        if(CRConceptBowl::IsActive(GetWorld())||CRWorkshopStart::Active(GetWorld()))return;
        int32 Eligible=0,Moved=0;
        for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)
        {
            if(!It->UsesRigidBody()||It->Health<=0||It->bCoasting)continue;
            const float Edge=ACRBowl::BoundaryDistance(It->GetActorLocation());
            if(Edge>0||Edge<-ACRBowl::BankWidth-ACRBowl::ShoulderWidth)continue;
            ++Eligible;
            if(MoveBankStart(*It))
            {
                It->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
                It->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
                It->ForceNetUpdate();
                ++Moved;
            }
        }
        UE_LOG(LogTemp,Display,TEXT("CR_BANK_STARTS moved=%d eligible=%d"),Moved,Eligible);
    };
    if(TActorIterator<ACRBowl> Bowl(GetWorld());Bowl)
    {
        // GameMode BeginPlay can run before the bowl cooks its road collision.
        if(Bowl->HasActorBegunPlay())FitBankStarts();
        else GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this,FitBankStarts));
    }
    if(!Round->bWaitingForHost)SpawnMatchBots();
    CRPickups::Spawn(GetWorld());
    CRTrio::Probe(GetWorld());
    int32 CarCount=0;for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)++CarCount;
    UE_LOG(LogTemp,Display,TEXT("CR_ARENA_READY capacity=%d cars=%d bots=%d"),CRTrio::Active(GetWorld())?CRTrio::Players:15,CarCount,Bots);
}
bool ACRGameMode::StartLocalMatchInPlace(APlayerController* Player)
{
    auto* State=GetGameState<ACRGameState>();
    // PIE opened on CrashBowl already owns the complete arena. Do not duplicate it again.
    // A real MainMenu -> arena transition and listen-server creation still use travel.
    if(!bMenu||!State||!State->bLobby||!Player||Player->GetWorld()!=GetWorld()||Player->GetPawn()||
        GetNetMode()!=NM_Standalone||!GetWorld()->GetMapName().Contains(TEXT("CrashBowl")))return false;
    const double Started=FPlatformTime::Seconds();
    const int32 OldBots=Bots;const FString OldOptions=OptionsString;const auto OldPawnClass=DefaultPawnClass;
    bMenu=false;bRoom=false;Bots=14;DefaultPawnClass=ACRDriver::StaticClass();OptionsString=TEXT("?Bots=14?Match=1");NextPlayerSpawn=0;
    State->bLobby=false;RestartPlayer(Player);
    if(!Player->GetPawn())
    {
        bMenu=true;Bots=OldBots;OptionsString=OldOptions;DefaultPawnClass=OldPawnClass;NextPlayerSpawn=0;State->bLobby=true;return false;
    }
    InitializeArenaMatch();State->ForceNetUpdate();
    UE_LOG(LogTemp,Display,TEXT("CR_LOCAL_START_READY seconds=%.4f map_reloaded=0 bots=%d"),FPlatformTime::Seconds()-Started,Bots);
    return true;
}
void ACRGameMode::Tick(float Delta)
{
    Super::Tick(Delta); if(bMenu) return;
#if !UE_BUILD_SHIPPING
    extern void CRConceptBowlReview(UWorld*);
    CRConceptBowlReview(GetWorld());
#endif
    CRCombatNet(GetWorld());
    CRRecoverySmoke(GetWorld());
    CRRecoveryGallery(GetWorld());
    auto* State=GetGameState<ACRGameState>(); if(!State) return;
    const float Time=GetWorld()->GetTimeSeconds();
    State->Alive=0;State->Monkeys=0;ACRDriver* Last=nullptr;
    for(TActorIterator<ACRDriver> It(GetWorld());It;++It) if(!It->bDead&&It->GetController())
    {if(It->IsA<ACRMonkey>())++State->Monkeys;else{++State->Alive;Last=*It;}}
    if(State->bWaitingForHost)
    {
        if(State->RoomStartAt>0)
        {
            int32 ReadyPlayers=0;
            for(TActorIterator<ACRDriver> It(GetWorld());It;++It)
                if(It->IsPlayerControlled()&&It->bRoomReady)++ReadyPlayers;
            if(ReadyPlayers!=GetNumPlayers()){State->RoomStartAt=0;State->ForceNetUpdate();}
            else if(Time>=State->RoomStartAt){State->RoomStartAt=0;StartRoomMatch();}
        }
        return;
    }
    if(UGameplayStatics::HasOption(OptionsString,TEXT("TricycleTest")))return;
    // A dedicated server may be empty for minutes before the first connection.
    // Start the round clock on the first participant, not on map loading.
    if(PeakAlive==0&&!State->bOver)
    {
        if(State->Alive==0)return;
        // Seats and pending loadouts take priority over spare parking. This
        // also runs after a room starts or the first dedicated player joins.
        CRDistributeParkedCars(GetWorld(),nullptr);
        State->StartTime=FMath::Max(Time,State->StartTime);
        State->EndTime=State->StartTime+240;NextPressure=State->StartTime+45;State->ForceNetUpdate();
    }
    UpdateRoundPressure();
    UpdateFinalZone(Delta);
    PeakAlive=FMath::Max(PeakAlive,State->Alive); PeakClients=FMath::Max(PeakClients,GetNumPlayers());
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("CRNetSmoke")))
    {
        if(Time>5)for(TActorIterator<ACRDriver> It(GetWorld());It;++It)if(It->IsPlayerControlled()){It->HumanHealth=80;It->HeldAbility=ECRPickupKind::Shield;}
        if(FParse::Param(FCommandLine::Get(),TEXT("CRKartNetSmoke")))
        {
            static bool Damaged=false;
            if(Time>8&&!Damaged)
            {
                int32 Occupied=0;for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)Occupied+=It->Driver!=nullptr;
                if(Occupied>=2){Damaged=true;for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)if(It->Driver){for(int32 Hit=0;Hit<6;++Hit)It->Damage(15);}}
            }
        }
        if(Time>13 && !bSmokeWrecked)
        {
            static float BothOccupiedAt=0;
            int32 Occupied=0; for(TActorIterator<ACRDriver> It(GetWorld());It;++It) Occupied+=It->Vehicle!=nullptr;
            if(Occupied<2)BothOccupiedAt=0;else if(BothOccupiedAt==0)BothOccupiedAt=Time;
            // Let possession reach both clients before destroying their newly entered vehicles.
            if(BothOccupiedAt>0&&Time>BothOccupiedAt+2) { bSmokeWrecked=true; for(TActorIterator<ACRVehicle> It(GetWorld());It;++It) if(It->Driver) It->Damage(1000); }
        }
        if(Time>35) { UE_LOG(LogTemp,Display,TEXT("CR_NET_SERVER_OK clients=%d wrecked=%d"),PeakClients,bSmokeWrecked); FPlatformMisc::RequestExitWithStatus(false,PeakClients>=2&&bSmokeWrecked?0:1); }
        return;
    }
#endif
    CheckRoundEnd();
    extern void CRMatchSoak(UWorld*);CRMatchSoak(GetWorld());
    extern void CRBotRoadQA(UWorld*);CRBotRoadQA(GetWorld());
    extern void CRBombNetQA(ACRController*);if(auto* QAController=Cast<ACRController>(GetWorld()->GetFirstPlayerController()))CRBombNetQA(QAController);
    extern void CRRocketScarNetQA(ACRController*);if(auto* QAController=Cast<ACRController>(GetWorld()->GetFirstPlayerController()))CRRocketScarNetQA(QAController);
    extern void CRRamNetQA(ACRController*);if(auto* QAController=Cast<ACRController>(GetWorld()->GetFirstPlayerController()))CRRamNetQA(QAController);
    extern void CRDualAbilityNetQA(ACRController*);if(auto* QAController=Cast<ACRController>(GetWorld()->GetFirstPlayerController()))CRDualAbilityNetQA(QAController);
    extern void CRWorldRepairNetQA(ACRController*);if(auto* QAController=Cast<ACRController>(GetWorld()->GetFirstPlayerController()))CRWorldRepairNetQA(QAController);
    extern void CRShieldHorizonVisualQA(ACRController*);extern void CRShieldHorizonNetQA(ACRController*);if(auto* QAC=Cast<ACRController>(GetWorld()->GetFirstPlayerController())){CRShieldHorizonVisualQA(QAC);CRShieldHorizonNetQA(QAC);}
    extern void CRTeleportPickupQA(ACRController*);if(auto* QAC=Cast<ACRController>(GetWorld()->GetFirstPlayerController()))CRTeleportPickupQA(QAC);
    extern void CRPortalMineQA(ACRController*);if(auto* QAC=Cast<ACRController>(GetWorld()->GetFirstPlayerController()))CRPortalMineQA(QAC);
    extern void CRPortalFleetQA(ACRController*);if(auto* QAC=Cast<ACRController>(GetWorld()->GetFirstPlayerController()))CRPortalFleetQA(QAC);
    extern void CREMPNetQA(ACRController*);extern void CREMPQA(ACRController*);if(auto* QAC=Cast<ACRController>(GetWorld()->GetFirstPlayerController())){CREMPQA(QAC);CREMPNetQA(QAC);}
    extern void CRFootMobilityNetQA(ACRController*);if(auto* QAController=Cast<ACRController>(GetWorld()->GetFirstPlayerController()))CRFootMobilityNetQA(QAController);
    if(State->bOver && Time>=State->RestartAt)
        RestartRound();
    if(!State->bOver && Time>NextCar)
    {
        NextCar=Time+20; int32 Count=0; for(TActorIterator<ACRVehicle> It(GetWorld());It;++It) Count+=It->Health>0;
        // An authored map owns its vehicle count and positions, including removals.
        if(Count<24&&!UsesAuthoredLayout(GetWorld())) SpawnCar(FMath::RandRange(0,23));
    }
}



