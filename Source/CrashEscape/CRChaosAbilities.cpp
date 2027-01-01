#include "CRChaosAbilities.h"
#include "CRTrio.h"
#include "CRPickups.h"
#include "CRDerbyTraces.h"
#include "CRCombatAbilities.h"
#include "CRDentZones.h"
#include "CRMonkeyAssets.h"
#include "CRPhysicsAudio.h"
#include "CRPolishFX.h"
#include "CRArenaFeatures.h"
#include "CRBowl.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundWave.h"
#include "Sound/SoundAttenuation.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/BlendSpace1D.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
namespace
{
    float Clock(UWorld* W){const auto* S=W->GetGameState();return S?S->GetServerWorldTimeSeconds():W->GetTimeSeconds();}
    bool Live(UWorld* W){const auto* S=W->GetGameState<ACRGameState>();return S&&!S->bLobby&&!S->bOver&&!S->bWaitingForHost;}
    bool Clear(UWorld* W,FVector A,FVector B,AActor* Ignore,AActor* Other)
    {FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(ChaosAbilitySight),false,Ignore);Q.AddIgnoredActor(Other);return !W->LineTraceSingleByObjectType(H,A,B,FCollisionObjectQueryParams(ECC_WorldStatic),Q);}
    void Wake(ACRVehicle* C){C->bCoasting=true;C->Collision->SetEnableGravity(true);C->Collision->WakeAllRigidBodies();C->ForceNetUpdate();}
    constexpr float MonkeyArrival=.46f;
    constexpr int32 MonkeyStrikes=2;
    FTransform SphereMonkeyPose(const ACRMonkey& Monkey,FTransform Pose)
    {
        const FVector Feet(0,0,-Monkey.GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight());
        const double NativeHeight=Monkey.GetMesh()->GetSkeletalMeshAsset()->GetBounds().GetBox().GetSize().Z;
        const double Scale=CRMonkeyAssets::SphereMeshHeight/FMath::Max(1.,NativeHeight*Pose.GetScale3D().Z);
        Pose.SetLocation(Feet+(Pose.GetLocation()-Feet)*Scale);
        Pose.SetScale3D(Pose.GetScale3D()*Scale);
        return Pose;
    }
    constexpr float PortalHumLevel=.20f;

    float StrikeTime(int32 Strike,int32 Slot)
    {
        // The FBXs are 30 fps. Use the authored contact frames for damage and FX.
        static constexpr int32 ContactFrames[2][MonkeyStrikes]={{7,32},{10,36}};
        return MonkeyArrival+ContactFrames[Slot][Strike]/30.f;
    }

    UStaticMeshComponent* VehicleBody(const ACRVehicle& Car)
    {
        if(Car.HasMechanicalModel()&&Car.MechanicalParts.Num()>0)
            return Car.MechanicalParts[0];
        if(Car.HasTrapPickupModel())return Car.TrapPickupMesh;
        if(Car.HasImportedVehicleModel())return Car.ImportedVehicleMesh;
        if(Car.HasJumpKartModel())return Car.JumpKartChassis;
        return nullptr;
    }

    double MountSurfaceHeight(const ACRVehicle& Car,const FVector& Point,UStaticMeshComponent* Body,UStaticMeshComponent* Panel)
    {
        const FTransform Frame=Car.GetActorTransform();
        const FVector From=Frame.TransformPosition(Point+FVector(0,0,80));
        const FVector To=Frame.TransformPosition(Point-FVector(0,0,54));
        FHitResult Hit;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(MonkeyMountSurface),true);
        for(auto* Component:{Panel,Body})
        {
            if(Component&&Component->LineTraceComponent(Hit,From,To,Query)
                &&FVector::DotProduct(Hit.ImpactNormal,Car.GetActorUpVector())>.38)
                return Frame.InverseTransformPosition(Hit.ImpactPoint).Z;
        }
        Query.bTraceComplex=false;
        if(auto* Shell=Car.FindComponentByTag<UStaticMeshComponent>(TEXT("CR_FleetShellCollision")))
        {
            if(Shell->LineTraceComponent(Hit,From,To,Query)&&FVector::DotProduct(Hit.ImpactNormal,Car.GetActorUpVector())>.60)
            {
                const double Z=Frame.InverseTransformPosition(Hit.ImpactPoint).Z;
                if(FMath::Abs(Z-Point.Z)<31.)return Z;
            }
        }
        return Point.Z;
    }

    FVector VehicleMount(const ACRVehicle& Car,int32 Slot)
    {
        auto* Body=VehicleBody(Car);
        const FTransform Frame=Car.GetActorTransform();
        const bool HasBody=Body&&Body->GetStaticMesh();
        const FBox Hull=HasBody
            ? Body->GetStaticMesh()->GetBoundingBox().TransformBy(Body->GetComponentTransform().GetRelativeTransform(Frame))
            : Car.VisibleVehicleBounds().TransformBy(Car.VisualRoot->GetComponentTransform().GetRelativeTransform(Frame));
        const FVector Center=Hull.GetCenter(),Extent=Hull.GetExtent();
        if(Slot==1)
        {
            // Keep to the central cabin, including low, open-cockpit vehicles.
            FVector Mount(Center.X-Extent.X*.21,Center.Y+Extent.Y*.18,Hull.Max.Z-2.);
            Mount.Z=MountSurfaceHeight(Car,Mount,Body,nullptr);
            return Mount;
        }

        FBox Hood(Center+Extent*FVector(.38,-.68,-.06),Center+Extent*FVector(.94,.68,.62));
        UStaticMeshComponent* HoodPanel=nullptr;
        if(HasBody)
        {
            const auto Zones=CRDentZones::ForVehicle(Car,*Body);
            Hood=Zones.Hood;
            if(Zones.HasSeparateHood&&!Car.IsPanelDetached(2))HoodPanel=Car.PanelComponent(2);
        }
        FVector Mount=Hood.GetCenter();
        Mount.X-=Hood.GetExtent().X*.20;
        // Leave the center clear of scoops and exposed engine parts.
        Mount.Y-=Hood.GetExtent().Y*.60;
        Mount.Z=FMath::Lerp(Hood.Min.Z,Hood.Max.Z,.79);
        // Simple collision can run below the visible hood.
        Mount.Z=FMath::Max(Mount.Z-3.,MountSurfaceHeight(Car,Mount,Body,HoodPanel));
        return Mount;
    }
}
ACRRoadTrap::ACRRoadTrap()
{
    bReplicates=true;SetReplicateMovement(true);PrimaryActorTick.bCanEverTick=true;NetUpdateFrequency=15;
    Surface=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("RoadEffect"));SetRootComponent(Surface);Surface->SetCollisionEnabled(ECollisionEnabled::NoCollision);Surface->SetCanEverAffectNavigation(false);Surface->SetCastShadow(false);
    PortalHum=CreateDefaultSubobject<UAudioComponent>(TEXT("PortalHum"));PortalHum->SetupAttachment(Surface);PortalHum->bAutoActivate=false;
}
void ACRRoadTrap::BeginPlay()
{
    Super::BeginPlay();BuildVisual();
    if(Kind==ECRPickupKind::Oil)
    {
        SetActorTickInterval(.033f);
        if(auto* History=GetWorld()->GetSubsystem<UCRDerbyTraces>())History->Watch(*this);
    }
}
void ACRRoadTrap::BuildVisual()
{
    if(GetNetMode()==NM_DedicatedServer)return;
    if(Kind==ECRPickupKind::Oil&&!OilSamples.IsEmpty()){PortalHum->Stop();BuildOilVisual();return;}
    if(Kind==ECRPickupKind::Teleport&&!PortalHum->IsPlaying())
    {
        PortalHum->SetSound(LoadObject<USoundWave>(nullptr,TEXT("/Game/Audio/FX/SW_PortalHum.SW_PortalHum")));
        PortalHum->AttenuationSettings=LoadObject<USoundAttenuation>(nullptr,TEXT("/Game/Audio/FX/SA_Portal.SA_Portal"));
        PortalHum->SetVolumeMultiplier(PortalHumLevel*CRPresentation::Current().EffectsVolume);
        PortalHum->Play();
    }
    else if(Kind!=ECRPickupKind::Teleport)PortalHum->Stop();
    TArray<FVector> V,N;TArray<int32> I;TArray<FVector2D> UV;
    const int32 Sides=Kind==ECRPickupKind::Teleport?128:96,Rings=Kind==ECRPickupKind::Teleport?12:6;
    const float Radius=Kind==ECRPickupKind::Oil?290:370;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RoadEffectConform),false,this);Query.AddIgnoredActor(GetOwner());
    auto Vertex=[&](float R,float A)
    {
        const float Edge=Kind==ECRPickupKind::Oil?1+.06f*FMath::Sin(A*5)+.025f*FMath::Sin(A*9):1;
        FVector Local(FMath::Cos(A)*R*Edge,FMath::Sin(A)*R*Edge,0),World=GetActorTransform().TransformPosition(Local);
        FHitResult H;if(GetWorld()->LineTraceSingleByObjectType(H,World+FVector(0,0,140),World-FVector(0,0,140),FCollisionObjectQueryParams(ECC_WorldStatic),Query))
        {
            const FVector Conformed=GetActorTransform().InverseTransformPosition(H.ImpactPoint+H.ImpactNormal*3.5f);
            // Follow road curvature, but never fold the portal up adjacent props.
            if(Kind==ECRPickupKind::Oil||FMath::Abs(Conformed.Z)<48)Local=Conformed;
        }
        V.Add(Local);N.Add(FVector::UpVector);UV.Add(FVector2D(.5+.5*FMath::Cos(A)*R/Radius,.5+.5*FMath::Sin(A)*R/Radius));
    };
    Vertex(0,0);
    for(int32 Ring=1;Ring<=Rings;++Ring)for(int32 j=0;j<Sides;++j)Vertex(Radius*Ring/Rings,j*2*PI/Sides);
    for(int32 j=0;j<Sides;++j)I.Append({0,1+j,1+(j+1)%Sides});
    for(int32 Ring=1;Ring<Rings;++Ring)for(int32 j=0;j<Sides;++j){int32 A=1+(Ring-1)*Sides+j,B=1+(Ring-1)*Sides+(j+1)%Sides,C=A+Sides,D=B+Sides;I.Append({A,C,B,B,C,D});}
    Surface->CreateMeshSection_LinearColor(0,V,I,N,UV,TArray<FLinearColor>(),TArray<FProcMeshTangent>(),false);
    const TCHAR* Path=Kind==ECRPickupKind::Oil?TEXT("/Game/Prototype/Abilities/M_OilSlick.M_OilSlick"):TEXT("/Game/Prototype/Abilities/M_Portal.M_Portal");
    if(auto* Base=LoadObject<UMaterialInterface>(nullptr,Path)){auto* M=UMaterialInstanceDynamic::Create(Base,this);M->SetScalarParameterValue(TEXT("Opacity"),.85f);Surface->SetMaterial(0,M);}
}
void ACRRoadTrap::TriggerCue_Implementation(FVector_NetQuantize Destination)
{ACRPolishFX::Burst(GetWorld(),GetActorLocation()+FVector(0,0,50),ACRPolishFX::Teleport,1.3f);ACRPolishFX::Burst(GetWorld(),Destination,ACRPolishFX::Teleport,1.3f);}
bool ACRRoadTrap::TryAffect(ACRVehicle* C,const FVector& Previous)
{
    const float Now=Clock(GetWorld());if(!HasAuthority()||!Live(GetWorld())||Now-BornAt<.35f||(Kind==ECRPickupKind::Teleport&&Now-BornAt>=18.f)||!C||C->Health<=0||C->IsPhasing()||C->IsTeleporting()||!C->UsesRigidBody()||!C->GroundedWheels||Now<C->ShieldUntil)return false;
    if(Kind==ECRPickupKind::Oil&&!OilSamples.IsEmpty())
    {
        if(!TouchesOil(C,Previous))return false;
        C->OilUntil=Now+2.2f;C->ForceNetUpdate();return true;
    }
    const FVector P=GetActorLocation(),A=FVector(Previous.X,Previous.Y,P.Z),B=FVector(C->GetActorLocation().X,C->GetActorLocation().Y,P.Z);
    if(FVector::DistSquared(FMath::ClosestPointOnSegment(P,A,B),P)>FMath::Square(270.f)||FMath::Abs(C->GetActorLocation().Z-P.Z)>220||!Clear(GetWorld(),P+FVector(0,0,70),C->GetActorLocation(),this,C))return false;
    if(Kind==ECRPickupKind::Oil){C->OilUntil=Now+2.2f;C->ForceNetUpdate();return true;}
    if(Now<C->TeleportImmuneUntil)return false;
    FVector Landing; if(!CRChaos::FindPortalDestination(C,P,Landing))return false;
    if(!C->StartPortalTransit(P,GetActorUpVector(),Landing))return false;
    bTriggered=true;TriggeredAt=Now;CaptureDuration=C->PortalState.Seconds;ForceNetUpdate();return true;
}
void ACRRoadTrap::Tick(float Delta)
{
    Super::Tick(Delta);const float T=Clock(GetWorld())-BornAt;
    if(HasAuthority())
    {
        if(!Live(GetWorld())||(Kind==ECRPickupKind::Oil?Clock(GetWorld())>FMath::Max(BornAt,OilStopAt)+10:T>18)){Destroy();return;}
        for(TActorIterator<ACRVehicle> It(GetWorld());It;++It){PullNearbyVehicle(*It);FVector* Previous=PreviousCars.Find(*It);TryAffect(*It,Previous?*Previous:It->GetActorLocation());PreviousCars.Add(*It,It->GetActorLocation());}
    }
    if(Kind==ECRPickupKind::Oil)TickOil(Clock(GetWorld()));
    if(Kind==ECRPickupKind::Teleport)
    {
        const float Fade=FMath::Clamp(T/.35f,0.f,1.f)*FMath::Clamp((18.f-T)/.5f,0.f,1.f);
        PortalHum->SetVolumeMultiplier(PortalHumLevel*Fade*CRPresentation::Current().EffectsVolume);
        if(auto* M=Cast<UMaterialInstanceDynamic>(Surface->GetMaterial(0)))
        {
            const float Age=bTriggered?Clock(GetWorld())-TriggeredAt:0;
            M->SetScalarParameterValue(TEXT("PortalAge"),FMath::Max(0.f,T));
            M->SetScalarParameterValue(TEXT("Opacity"),Fade);
            M->SetScalarParameterValue(TEXT("Capture"),bTriggered?FMath::Clamp(Age/.18f,0.f,1.f)*(1-FMath::Clamp((Age-CaptureDuration)/.35f,0.f,1.f)):0);
            M->SetVectorParameterValue(TEXT("PortalX"),FLinearColor(GetActorForwardVector()));
            M->SetVectorParameterValue(TEXT("PortalY"),FLinearColor(GetActorRightVector()));
            M->SetVectorParameterValue(TEXT("PortalN"),FLinearColor(GetActorUpVector()));
        }
    }
}
void ACRRoadTrap::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME(ACRRoadTrap,Kind);DOREPLIFETIME(ACRRoadTrap,BornAt);DOREPLIFETIME(ACRRoadTrap,bTriggered);DOREPLIFETIME(ACRRoadTrap,TriggeredAt);DOREPLIFETIME(ACRRoadTrap,CaptureDuration);DOREPLIFETIME(ACRRoadTrap,OilSource);DOREPLIFETIME(ACRRoadTrap,OilStopAt);DOREPLIFETIME(ACRRoadTrap,OilSamples);}
bool CRChaos::IsAbility(ECRPickupKind K){return K==ECRPickupKind::Teleport||K==ECRPickupKind::MonkeyAttack||K==ECRPickupKind::Oil;}
bool CRChaos::HasMonkey(const ACRVehicle* C){for(TActorIterator<ACRMonkey> It(C->GetWorld());It;++It)if(It->LatchedCar==C)return true;return false;}
void CRChaos::ShakeMonkeys(ACRVehicle* C){if(C&&C->HasAuthority())for(TActorIterator<ACRMonkey> It(C->GetWorld());It;++It)if(It->LatchedCar==C)It->ReleaseLatch();}
bool CRChaos::Activate(ACRDriver* D,const FVector& Aim,ECRPickupKind Selected)
{
    const auto K=Selected!=ECRPickupKind::None?Selected:D?D->HeldAbility:ECRPickupKind::None;
    if(!D||!D->HasAuthority()||!D->Vehicle||D->bDead||!Live(D->GetWorld()))return false;
    auto* W=D->GetWorld();auto* C=D->Vehicle.Get();const float Now=D->Time();
    if(K==ECRPickupKind::MonkeyAttack)
    {
        ACRVehicle* Target=nullptr;float Best=FLT_MAX;const FVector Origin=C->GetActorLocation()+FVector(0,0,100),Direction=(Aim-Origin).GetSafeNormal();
        for(TActorIterator<ACRVehicle> It(W);It;++It)
        {const FVector Offset=It->GetActorLocation()+FVector(0,0,80)-Origin;const float Distance=Offset.Size();if(*It==C||It->Health<=0||CRTrio::Allied(D,It->Driver)||It->IsPhasing()||It->IsTeleporting()||Distance>3000||Distance<200||HasMonkey(*It)||FVector::DotProduct(Direction,Offset.GetSafeNormal())<.92f||!Clear(W,Origin,It->GetActorLocation()+FVector(0,0,80),C,*It))continue;
            const float Score=FVector::DistSquared(It->GetActorLocation(),Aim);if(Score<Best){Best=Score;Target=*It;}}
        if(!Target)return false;if(Now<Target->ShieldUntil){Target->ShieldImpact(Target->GetActorLocation()+FVector(0,0,130));return true;}
        int32 Active=0;for(TActorIterator<ACRMonkey> It(W);It;++It)Active+=!It->bDead;if(Active>=10)return false;
        const FTransform Spawn(Target->GetActorLocation()+FVector(0,0,300));
        int32 Spawned=0;
        for(int32 Slot=0;Slot<2&&Active+Spawned<10;++Slot)
        {
            auto* Monkey=W->SpawnActorDeferred<ACRMonkey>(ACRMonkey::StaticClass(),Spawn,D,D,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            if(!Monkey)continue;
            Monkey->LatchStartedAt=Now;
            Monkey->FinishSpawning(Spawn);
            Monkey->Latch(Target,Slot);
            ++Spawned;
        }
        if(Spawned>0&&Target->Driver)
        {
            Target->Driver->PickupNotice=TEXT("Обезьяны на машине! Резко поверни на скорости или прыгни");
            Target->Driver->PickupNoticeUntil=Now+4;
            Target->Driver->ForceNetUpdate();
        }
        return Spawned>0;
    }
    if(!C->GroundedWheels||C->GetActorUpVector().Z<.7f)return false;
    int32 Owned=0;for(TActorIterator<ACRRoadTrap> It(W);It;++It)if(It->GetOwner()==D)++Owned;if(Owned>=3)return false;
    if(K==ECRPickupKind::Oil)
    {
        const FTransform Start(C->GetActorLocation());
        auto* Oil=W->SpawnActorDeferred<ACRRoadTrap>(ACRRoadTrap::StaticClass(),Start,D,D,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if(!Oil)return false;Oil->Kind=K;Oil->BornAt=Now;Oil->OilStopAt=Now+2.4f;Oil->OilSource=C;
        if(!Oil->AppendOilSample(C)){Oil->Destroy();return false;}
        Oil->FinishSpawning(FTransform(FVector(Oil->OilSamples[0].Center)));return true;
    }
    FTransform T;if(!FindRoadPlacement(C,D,T))return false;
    auto* Trap=W->SpawnActorDeferred<ACRRoadTrap>(ACRRoadTrap::StaticClass(),T,D,D,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);if(!Trap)return false;Trap->Kind=K;Trap->BornAt=Now;
    if(K==ECRPickupKind::Teleport)Trap->PortalDeployerInField=C;
    Trap->FinishSpawning(T);return true;
}
// Test a road-sized footprint in its tangent plane, including banked/curved tarmac.
bool CRChaos::FindRoadPlacement(ACRVehicle* C,ACRDriver* D,FTransform& Transform)
{
    if(!C)return false;auto* W=C->GetWorld();FCollisionQueryParams Q(SCENE_QUERY_STAT(RoadTrapGround),false,C);if(D)Q.AddIgnoredActor(D);
    const FVector Forward=C->GetActorForwardVector(),Right=C->GetActorRightVector();
    for(float Side:{0.f,-180.f,180.f})for(float Extra:{0.f,160.f})
    {
        const FVector P=C->GetActorLocation()-Forward*(C->Collision->GetScaledBoxExtent().X+380+Extra)+Right*Side;
        FHitResult H;if(!W->LineTraceSingleByObjectType(H,P+FVector(0,0,400),P-FVector(0,0,750),FCollisionObjectQueryParams(ECC_WorldStatic),Q)||H.ImpactNormal.Z<.76f||ACRBowl::IsWaterAt(H.ImpactPoint))continue;
        if(!Clear(W,C->GetActorLocation()+FVector(0,0,100),H.ImpactPoint+FVector(0,0,100),C,D))continue;
        const FQuat Frame=FRotationMatrix::MakeFromZX(H.ImpactNormal,Forward).ToQuat();bool Supported=true;
        for(int32 j=0;j<12&&Supported;++j)
        {
            float A=j*2*PI/12;const FVector Edge=H.ImpactPoint+Frame.RotateVector(FVector(FMath::Cos(A)*305,FMath::Sin(A)*305,0));FHitResult E;
            Supported=W->LineTraceSingleByObjectType(E,Edge+FVector(0,0,180),Edge-FVector(0,0,180),FCollisionObjectQueryParams(ECC_WorldStatic),Q)&&E.ImpactNormal.Z>.76f&&FMath::Abs(E.ImpactPoint.Z-Edge.Z)<48&&!ACRBowl::IsWaterAt(E.ImpactPoint);
        }
        if(!Supported||W->OverlapBlockingTestByChannel(H.ImpactPoint+H.ImpactNormal*110,Frame,ECC_Visibility,FCollisionShape::MakeBox(FVector(260,260,50)),Q))continue;
        Transform=FTransform(Frame,H.ImpactPoint+H.ImpactNormal*2);return true;
    }
    return false;
}
void ACRMonkey::Latch(ACRVehicle* C,int32 Slot)
{
    if(!HasAuthority()||!IsValid(C)||bDead)return;
    LatchedCar=C;
    LatchSlot=FMath::Clamp(Slot,0,1);
    LatchStartedAt=Time();
    LatchExpires=LatchStartedAt+7.f;
    LatchNextHit=LatchStartedAt+StrikeTime(0,LatchSlot);
    LatchAirTime=LatchTurnTime=0;
    LatchSlaps=0;
    RefreshLatch();
    ForceNetUpdate();
}

void ACRMonkey::RefreshLatch()
{
    const bool HadMonkeyMesh=bUsesMonkey01Mesh;
    if(IsSphereMonkey()&&!HadMonkeyMesh)ApplyCharacterModel();
    if(IsValid(LatchedCar))
    {
        if(!bLatchPoseApplied||HadMonkeyMesh!=bUsesMonkey01Mesh)
        {
            LatchMeshRest=GetMesh()->GetRelativeTransform();
            if(GetNetMode()!=NM_DedicatedServer)
            {
                LatchClayRest.Reset();
                for(const auto& Part:ClayParts)LatchClayRest.Add(Part->GetRelativeTransform());
            }
            bLatchPoseApplied=true;
        }
        if(bUsesMonkey01Mesh)
        {
            const TCHAR* Path=LatchSlot?CRMonkeyAssets::RoofStrike:CRMonkeyAssets::HoodStrike;
            LatchStrike=LoadObject<UAnimSequence>(nullptr,Path);
        }
        if(auto* AI=Cast<AAIController>(GetController()))AI->StopMovement();
        GetCharacterMovement()->StopMovementImmediately();
        GetCharacterMovement()->DisableMovement();
        SetActorEnableCollision(false);
        // The authority chooses the support point. Attachment replication carries
        // the relative pose to clients even when their body asset loads later.
        if(!HasAuthority())return;

        LatchMountPoint=VehicleMount(*LatchedCar,LatchSlot);
        AttachToActor(LatchedCar,FAttachmentTransformRules::KeepWorldTransform);
        SetActorScale3D(FVector(.7));
        const double CarScale=FMath::Max(.01,FMath::Abs(LatchedCar->GetActorScale3D().Z));
        const double FeetOffset=GetCapsuleComponent()->GetScaledCapsuleHalfHeight()/CarScale;
        SetActorRelativeLocation(LatchMountPoint+FVector(0,0,FeetOffset));
        SetActorRelativeRotation(FRotator(0,LatchSlot?-19:12,0));
        return;
    }
    if(!bLatchPoseApplied)return;

    DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    GetMesh()->SetRelativeTransform(bUsesMonkey01Mesh&&IsSphereMonkey()?SphereMonkeyPose(*this,LatchMeshRest):LatchMeshRest);
    for(int32 Part=0;Part<LatchClayRest.Num();++Part)
        ClayParts[Part]->SetRelativeTransform(LatchClayRest[Part]);
    LatchClayRest.Reset();
    if(bUsesMonkey01Mesh&&GroundIdle)GetMesh()->PlayAnimation(GroundIdle,true);
    else if(bPlayingAttack&&Locomotion)GetMesh()->PlayAnimation(Locomotion,true);
    bPlayingAttack=false;
    bLatchPoseApplied=false;
    if(!bDead)
    {
        SetActorEnableCollision(true);
        GetCharacterMovement()->SetMovementMode(MOVE_Falling);
    }
}

void ACRMonkey::ReleaseLatch()
{
    if(!HasAuthority()||!LatchedCar)return;
    auto* Car=LatchedCar.Get();
    LatchedCar=nullptr;
    RefreshLatch();
    if(IsValid(Car)&&!bDead)
    {
        const FVector Side=Car->GetActorRightVector().GetSafeNormal2D()*(LatchSlot?1.:-1.);
        const FVector Nose=Car->GetActorForwardVector().GetSafeNormal2D()*LatchMountPoint.X;
        SetActorLocation(Car->GetActorLocation()+Nose+Side*260+FVector(0,0,230),false,nullptr,ETeleportType::TeleportPhysics);
        LaunchCharacter(Car->GetVelocity()*.35+Side*300+FVector(0,0,340),true,true);
        StaggerUntil=Time()+1.5f;
        ProtectedUntil=Time()+1.8f;
    }
    SetLifeSpan(6);
    ForceNetUpdate();
}

void ACRMonkey::AnimateVehicleLatch(float Age)
{
    if(GetNetMode()==NM_DedicatedServer||!bLatchPoseApplied||!IsSphereMonkey())return;

    static const FName ChatterPlayed(TEXT("CR_MonkeyChatterPlayed"));
    // Only the lead monkey calls out. Skip the cue on clients that join after it has landed.
    if(LatchSlot==0&&Age<MonkeyArrival&&!Tags.Contains(ChatterPlayed))
    {
        Tags.Add(ChatterPlayed);
        if(auto* Audio=GetWorld()->GetSubsystem<UCRPhysicsAudio>())
            Audio->PlayFeedback(GetActorLocation(),CRMonkeyAssets::Chatter,.46f);
    }

    const float Landing=FMath::SmoothStep(0.f,MonkeyArrival,Age);
    const float Board=1.f-Landing;
    const FVector Arrival(-Board*85.f,Board*(LatchSlot?1.f:-1.f)*48.f,
        Board*112.f+FMath::Sin(PI*Landing)*46.f);

    if(bUsesMonkey01Mesh&&LatchStrike)
    {
        // Grow from the contact point so the larger visual feet keep their support.
        FTransform Pose=SphereMonkeyPose(*this,LatchMeshRest);
        Pose.AddToTranslation(Arrival);
        GetMesh()->SetRelativeTransform(Pose);
        auto* Anim=GetMesh()->GetSingleNodeInstance();
        if(!Anim||Anim->GetCurrentAsset()!=LatchStrike)
        {
            GetMesh()->PlayAnimation(LatchStrike,false);
            GetMesh()->Stop();
        }
        // The clamped final pose holds on to the car after the second strike.
        GetMesh()->SetPosition(FMath::Clamp(Age-MonkeyArrival,0.f,LatchStrike->GetPlayLength()),false);
        return;
    }

    const float Grip=FMath::SmoothStep(1.72f,2.10f,Age);
    float Slap=0.f,Windup=0.f,ActiveSlap=-1.f;
    for(int32 Hit=0;Hit<MonkeyStrikes;++Hit)
    {
        const float Beat=Age-StrikeTime(Hit,LatchSlot);
        Slap=FMath::Max(Slap,FMath::SmoothStep(-.10f,0.f,Beat)*(1.f-FMath::SmoothStep(.035f,.24f,Beat)));
        Windup=FMath::Max(Windup,FMath::SmoothStep(-.24f,-.12f,Beat)*(1.f-FMath::SmoothStep(-.12f,-.02f,Beat)));
        if(Beat>=-.20f&&Beat<.27f)ActiveSlap=Beat+.20f;
    }

    const FVector Offset=Arrival-FVector(0,0,3.f*Grip);
    const FQuat Lean(FVector::RightVector,FMath::DegreesToRadians(Landing*(21.f+Grip*18.f+Slap*17.f-Windup*11.f)));
    const FVector Pivot(0,0,-84);
    const auto Pose=[&](const FTransform& Rest)
    {
        return FTransform(Lean*Rest.GetRotation(),Pivot+Lean.RotateVector(Rest.GetLocation()-Pivot)+Offset,Rest.GetScale3D());
    };
    if(GetMesh()->GetSkeletalMeshAsset())
    {
        GetMesh()->SetRelativeTransform(Pose(LatchMeshRest));
        const float AttackTime=ActiveSlap*2.35f;
        if(GroundStrike&&AttackTime>=0&&AttackTime<GroundStrike->GetPlayLength())
        {
            if(!bPlayingAttack)GetMesh()->PlayAnimation(GroundStrike,false);
            GetMesh()->SetPosition(AttackTime,false);
            bPlayingAttack=true;
        }
        else if(bPlayingAttack)
        {
            if(Locomotion)GetMesh()->PlayAnimation(Locomotion,true);
            bPlayingAttack=false;
        }
        return;
    }

    for(int32 Part=0;Part<LatchClayRest.Num();++Part)
    {
        FTransform Bent=Pose(LatchClayRest[Part]);
        if(Part==2||Part==3)
        {
            const float Swing=(Part==(LatchSlot?3:2))?Slap:Slap*.35f;
            Bent.AddToTranslation(FVector(32.f*Swing+21.f*Grip,0,Windup*21.f-Swing*18.f));
            Bent.ConcatenateRotation(FQuat(FVector::RightVector,-.8f*Swing-.6f*Grip+.22f*Windup));
        }
        ClayParts[Part]->SetRelativeTransform(Bent);
    }
}

void ACRMonkey::LatchStrikeCue_Implementation(FVector_NetQuantize Point)
{
    const FVector Up=IsValid(LatchedCar)?LatchedCar->GetActorUpVector():FVector::UpVector;
    ACRPolishFX::Burst(GetWorld(),Point+Up*3.f,ACRPolishFX::Impact,LatchSlot?.5f:.35f,Up);
    UCRPhysicsAudio::Cue(GetWorld(),Point,LatchSlot?FName(TEXT("BodyHit")):FName(TEXT("MetalLight")),
        LatchSlot?.60f:.50f,.72f);
}

bool ACRMonkey::TickLatch(float Delta)
{
    if(!IsValid(LatchedCar))
    {
        if(bLatchPoseApplied)
        {
            LatchedCar=nullptr;
            RefreshLatch();
            if(HasAuthority())SetLifeSpan(6);
        }
        return false;
    }
    ACharacter::Tick(Delta);
    auto* Car=LatchedCar.Get();
    const float Now=Time();
    if(HasAuthority())
    {
        LatchAirTime=Car->GroundedWheels?0:LatchAirTime+Delta;
        const FVector Position=Car->GetActorLocation();
        if(!Live(GetWorld())||bDead||Car->Health<=0||Car->IsPhasing()||Car->IsTeleporting()||
            Now>=LatchExpires||Now<Car->ShieldUntil||LatchAirTime>.28f||Now<StaggerUntil||
            CRCombat::Obscured(GetWorld(),Position-FVector(500,0,0),Position+FVector(500,0,0)))
        {
            ReleaseLatch();
            return true;
        }

        if(Car->UsesRigidBody()&&Car->GroundedWheels)
        {
            const FVector Velocity=Car->GetVelocity();
            const double YawRate=FMath::Abs(FVector::DotProduct(Car->Collision->GetPhysicsAngularVelocityInRadians(),Car->GetActorUpVector()));
            const double SideSpeed=FMath::Abs(FVector::DotProduct(Velocity,Car->GetActorRightVector()));
            const bool HardTurn=Velocity.SizeSquared2D()>FMath::Square(780.f)&&YawRate>1.05&&
                (FMath::Abs(Car->SteeringInput)>.60f||SideSpeed>175.);
            LatchTurnTime=HardTurn?LatchTurnTime+Delta:0.f;
            if(LatchTurnTime>=.16f)
            {
                CRChaos::ShakeMonkeys(Car);
                if(Car->Driver)
                {
                    Car->Driver->PickupNotice=TEXT("Ты стряхнул обезьян с машины");
                    Car->Driver->PickupNoticeUntil=Now+2;
                    Car->Driver->ForceNetUpdate();
                }
                return true;
            }
        }
        else LatchTurnTime=0;

        if(LatchSlaps<MonkeyStrikes&&Now>=LatchNextHit)
        {
            const double HandSide=LatchSlot?0.:(LatchSlaps==0?-13.:13.);
            const FVector Reach=GetRootComponent()->GetRelativeRotation().RotateVector(
                FVector(27,HandSide,0)*CRMonkeyAssets::AppearanceScale);
            const FVector Scale=Car->GetActorScale3D().GetAbs().ComponentMax(FVector(.01));
            FVector Contact=LatchMountPoint+Reach/Scale;
            auto* Panel=LatchSlot==0&&!Car->IsPanelDetached(2)?Car->PanelComponent(2):nullptr;
            Contact.Z=MountSurfaceHeight(*Car,Contact,VehicleBody(*Car),Panel);
            if(!LatchSlot)Contact.Z=FMath::Max(Contact.Z,LatchMountPoint.Z-5.);
            const FVector WorldContact=Car->GetActorTransform().TransformPosition(Contact);
            ++LatchSlaps;
            if(LatchSlaps<MonkeyStrikes)LatchNextHit=LatchStartedAt+StrikeTime(LatchSlaps,LatchSlot);
            Car->Damage(6.f,WorldContact);
            LatchStrikeCue(WorldContact);
        }
    }
    AnimateVehicleLatch(FMath::Max(0.f,Now-LatchStartedAt));
    return true;
}


