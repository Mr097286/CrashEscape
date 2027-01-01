#include "CRCombatAbilities.h"
#include "CRTrio.h"
#include "CRWorkshopStart.h"
#include "CRWorkshopRack.h"
#include "CRYardSide.h"
#include "Engine/OverlapResult.h"
#include "CRPassBomb.h"
#include "CRGameplayExperiments.h"
#include "CRPolishFX.h"
#include "CRChaosAbilities.h"
#include "CRTrackProp.h"
#include "CRDriveProfiles.h"
#include "CRArenaFeatures.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "AIController.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr float WaveRadius=850.f,SmokeRadius=800.f,SmokeHeight=550.f,SmokeDuration=9.f;
    void SmokeLobe(int32 i,float Age,FVector& Position,FVector& Scale)
    {
        const float A=i*2.39996f,R=(i%6==0?70:425)*(1+.1f*FMath::Clamp(Age/9.f,0.f,1.f));
        Position=FVector(FMath::Cos(A)*R+FMath::Sin(Age*.65f+i)*18,FMath::Sin(A)*R+FMath::Cos(Age*.45f+i)*18,(i/6-1)*210+FMath::Min(Age,4.f)*12);
        const float Breathe=1+.045f*FMath::Sin(Age*.8f+i);
        Scale=FVector(6.8,6.5,5.8)*Breathe;
    }
    float Clock(const UWorld* W){const auto* S=W->GetGameState<ACRGameState>();return S?S->GetServerWorldTimeSeconds():W->GetTimeSeconds();}
    bool Live(const UWorld* W){const auto* S=W->GetGameState<ACRGameState>();return S&&!S->bOver&&!S->bLobby&&!S->bWaitingForHost;}
    void Impulse(ACRVehicle* C,const FVector& Velocity)
    {
        C->bCoasting=true;C->Collision->SetEnableGravity(true);C->Collision->WakeAllRigidBodies();
        C->Collision->AddImpulse(Velocity,NAME_None,true);C->ForceNetUpdate();
    }
    bool Clear(UWorld* W,const FVector& A,const FVector& B,const AActor* Ignore,const AActor* Other=nullptr)
    {
        FCollisionQueryParams Q(SCENE_QUERY_STAT(CombatSight),false,Ignore);if(Other)Q.AddIgnoredActor(Other);FHitResult H;
        return !W->LineTraceSingleByObjectType(H,A,B,FCollisionObjectQueryParams(ECC_WorldStatic),Q);
    }
}
ACRCombatEffect::ACRCombatEffect()
{
    bReplicates=true;SetReplicateMovement(true);PrimaryActorTick.bCanEverTick=true;NetUpdateFrequency=20;NetCullDistanceSquared=FMath::Square(18000.f);
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("EffectRoot")));
    Lines=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("CoilsOrWave"));Lines->SetupAttachment(RootComponent);Lines->SetCollisionEnabled(ECollisionEnabled::NoCollision);Lines->SetCanEverAffectNavigation(false);
    GravityLight=CreateDefaultSubobject<UPointLightComponent>(TEXT("AmberGravityLight"));GravityLight->SetupAttachment(RootComponent);GravityLight->SetRelativeLocation(FVector(0,0,80));GravityLight->SetCastShadows(false);GravityLight->SetLightColor(FLinearColor(.5f,.14f,1));GravityLight->SetIntensity(0);GravityLight->SetAttenuationRadius(1400);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    GravityDebris=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("FloatingStones"));GravityDebris->SetupAttachment(RootComponent);GravityDebris->SetCollisionEnabled(ECollisionEnabled::NoCollision);GravityDebris->SetCanEverAffectNavigation(false);
    for(int32 i=0;i<48;++i)
    {
        auto* P=CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Piece%d"),i));P->SetupAttachment(RootComponent);P->SetStaticMesh(Cube.Object);
        P->SetCollisionEnabled(ECollisionEnabled::NoCollision);P->SetCanEverAffectNavigation(false);P->SetVisibility(false);Pieces.Add(P);
    }
}
void ACRCombatEffect::BeginPlay(){Super::BeginPlay();BuildVisual();}
float ACRCombatEffect::Age() const{return FMath::Max(0.f,Clock(GetWorld())-BornAt);}
void ACRCombatEffect::BuildVisual()
{
    if(BuiltKind==Kind||GetNetMode()==NM_DedicatedServer)return;BuiltKind=Kind;
    ACRFeedback::Sound(GetWorld(),GetActorLocation(),Kind==ECRPickupKind::Shockwave?TEXT("/Game/Audio/FX/SW_Boost.SW_Boost"):TEXT("/Game/Audio/FX/SW_Arm.SW_Arm"),.4f);
    for(auto P:Pieces)P->SetVisibility(false);Lines->ClearAllMeshSections();GravityDebris->ClearInstances();GravityGround.Reset();GravityTransforms.Reset();
    if(Kind==ECRPickupKind::Shockwave){BuildGravityVisual(Age());return;}
    auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype"));
    auto* Soft=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Abilities/M_DenseSmoke.M_DenseSmoke"));
    auto Paint=[&](UMeshComponent* P,FLinearColor Color,bool Transparent=false)
    {auto* M=UMaterialInstanceDynamic::Create(Transparent&&Soft?Soft:Base,this);M->SetVectorParameterValue(TEXT("Color"),Color);M->SetScalarParameterValue(TEXT("Opacity"),.65f);P->SetMaterial(0,M);};
    if(Kind==ECRPickupKind::Smoke)
    {
        auto* Sphere=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
        for(int32 i=0;i<18;++i)
        {
            auto* P=Pieces[i].Get();P->SetStaticMesh(Sphere);P->SetCastShadow(false);P->SetVisibility(true);
            FVector Position,Scale;SmokeLobe(i,0,Position,Scale);P->SetRelativeLocation(Position);P->SetRelativeScale3D(Scale);
            Paint(P,FLinearColor(.12f,.13f,.14f),true);
        }
        return;
    }
    if(Kind==ECRPickupKind::SpringTrap)
    {
        Pieces[0]->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Prototype/Abilities/SM_SpringFrame.SM_SpringFrame")));
        Pieces[1]->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Prototype/Abilities/SM_SpringPlate.SM_SpringPlate")));
        Pieces[0]->SetVisibility(true);Pieces[1]->SetVisibility(true);Pieces[1]->SetRelativeLocation(FVector(0,0,24.5));
        auto* Cylinder=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
        auto* Silver=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Abilities/MI_TrapSilver.MI_TrapSilver"));
        int K=0;for(int X:{-1,1})for(int Y:{-1,1}){auto* P=Pieces[16+K++].Get();P->SetStaticMesh(Cylinder);P->SetMaterial(0,Silver);P->SetVisibility(true);P->SetRelativeLocation(FVector(X*118,Y*108,18));P->SetRelativeScale3D(FVector(.075,.075,.13));}
        Lines->SetMaterial(0,Silver);BuildSpringCoils(0);
    }
}

bool ACRCombatEffect::BlocksSight(const FVector& A,const FVector& B) const
{
    if(Kind!=ECRPickupKind::Smoke||Age()>=SmokeDuration||!Live(GetWorld()))return false;
    const FVector Center=GetActorLocation()+FVector(0,0,FMath::Min(Age(),4.f)*12);
    const FVector Scale(SmokeRadius,SmokeRadius,SmokeHeight),P=(A-Center)/Scale,Q=(B-Center)/Scale;
    return FMath::ClosestPointOnSegment(FVector::ZeroVector,P,Q).SizeSquared()<1;
}
bool CRCombat::Obscured(UWorld* W,const FVector& A,const FVector& B)
{for(TActorIterator<ACRCombatEffect> It(W);It;++It)if(It->BlocksSight(A,B))return true;return false;}
void ACRCombatEffect::ApplyWave(ACRDriver* Source)
{
    if(!HasAuthority()||!Source||!Live(GetWorld()))return;
    if(!WaveSource.IsValid()){WaveSource=Source;WaveSourceCar=Source->Vehicle;}
    const FVector Origin=GetActorLocation();const float Time=FMath::Min(Age(),CRGravity::Travel);
    const float Front=CRGravity::Front(Time),OldFront=CRGravity::Front(PreviousWaveAge);
    auto Reached=[&](AActor* Actor,float Extent)
    {
        const FVector P=Actor->GetActorLocation(),Offset=P-Origin;
        const FVector* Old=PreviousWavePositions.Find(Actor);const float OldDistance=Old?FVector::Dist2D(*Old,Origin):Offset.Size2D();
        PreviousWavePositions.Add(Actor,P);
        return !WaveHit.Contains(Actor)&&FMath::Abs(Offset.Z)<260&&Offset.Size2D()-Extent<=Front&&FMath::Max(float(Offset.Size2D()),OldDistance)+Extent>=OldFront;
    };
    if(CRWorkshopStart::Active(GetWorld()))
    {
        for(TActorIterator<ACRWorkshopRack> It(GetWorld());It;++It)
            if(Reached(*It,330.f)&&Clear(GetWorld(),Origin,It->GetActorLocation()+FVector(0,0,110),WaveSourceCar.Get(),*It))
            {WaveHit.Add(*It);It->Release();}
        for(TActorIterator<ACRYardTyres> It(GetWorld());It;++It)
            if(Reached(*It,175.f)&&Clear(GetWorld(),Origin,It->GetActorLocation()+FVector(0,0,100),WaveSourceCar.Get(),*It))
            {WaveHit.Add(*It);It->ReleaseByWave();}
    }
    for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)
    {
        auto* C=*It;const FVector Offset=C->GetActorLocation()-Origin;
        if(C==WaveSourceCar.Get()||C->IsPhasing()||C->IsTeleporting()||C->Health<=0||!C->UsesRigidBody()||!Reached(C,FMath::Min(160.f,float(C->Collision->GetScaledBoxExtent().Size2D()))))continue;
        WaveHit.Add(C);
        if(!Clear(GetWorld(),Origin,C->GetActorLocation(),WaveSourceCar.Get(),C))continue;
        if(Clock(GetWorld())<C->ShieldUntil){C->ShieldImpact(Origin);continue;}
        const float Distance=Offset.Size2D(),MassResponse=FMath::Clamp(FMath::Sqrt(1100.f/FMath::Max(1.f,C->Collision->GetMass())),.84f,1.16f);
        // An upward pulse gives a real ballistic flight, followed by normal
        // gravity and suspension contact. It never pins a vehicle in the air.
        // Keep the heavy-car launch above the road with ordinary airborne gravity.
        constexpr float LaunchSpeed = 720.f;
        const float Lift=FMath::Max(0.f,LaunchSpeed*MassResponse-C->GetVelocity().Z);
#if !UE_BUILD_SHIPPING
        if(C->ActorHasTag(TEXT("CR_GravityTrace")))
            UE_LOG(LogTemp,Display,TEXT("GRAVITY_PULSE kind=%d global=%llu time=%.6f age=%.6f front=%.6f old_front=%.6f distance=%.6f mass=%.6f mass_response=%.6f z=%.6f vz_before=%.6f lift_delta=%.6f target_vz=%.6f contacts=%d coasting=%d"),
                int32(C->Kind),GFrameCounter,GetWorld()->GetTimeSeconds(),Age(),Front,OldFront,Distance,C->Collision->GetMass(),MassResponse,C->GetActorLocation().Z,C->GetVelocity().Z,Lift,LaunchSpeed*MassResponse,C->GroundedWheels,C->bCoasting);
#endif
        Impulse(C,Offset.GetSafeNormal2D()*FMath::Lerp(310.f,170.f,FMath::Clamp(Distance/WaveRadius,0.f,1.f))*MassResponse+FVector(0,0,Lift));
    }
    // Include detached panels and scenery bodies, not just the tyre actor class.
    TArray<FOverlapResult> Bodies;FCollisionObjectQueryParams Types;Types.AddObjectTypesToQuery(ECC_PhysicsBody);Types.AddObjectTypesToQuery(ECC_WorldDynamic);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(GravityLooseBodies),false,this);Query.AddIgnoredActor(Source);Query.AddIgnoredActor(WaveSourceCar.Get());
    GetWorld()->OverlapMultiByObjectType(Bodies,Origin,FQuat::Identity,Types,FCollisionShape::MakeSphere(Front+180),Query);
    for(const auto& Hit:Bodies)
    {
        auto* Body=Hit.GetComponent();auto* Actor=Hit.GetActor();
        if(!Body||!Actor||Actor->IsA<ACRVehicle>()||Actor->IsA<ACRDriver>()||!Body->IsSimulatingPhysics()||!Reached(Actor,FMath::Min(90.f,float(Body->Bounds.SphereRadius))))continue;
        WaveHit.Add(Actor);if(!Clear(GetWorld(),Origin,Body->Bounds.Origin,WaveSourceCar.Get(),Actor))continue;
        const FVector Offset=Body->GetComponentLocation()-Origin;const float Response=FMath::Clamp(FMath::Sqrt(65.f/FMath::Max(1.f,Body->GetMass())),.70f,1.2f);
        const float Lift=FMath::Max(0.f,600.f*Response-Body->GetPhysicsLinearVelocity().Z);
        Body->WakeAllRigidBodies();Body->AddImpulse(Offset.GetSafeNormal2D()*200.f*Response+FVector(0,0,Lift),NAME_None,true);Actor->ForceNetUpdate();
    }
    for(TActorIterator<ACRDriver> It(GetWorld());It;++It)
    {
        auto* D=*It;const FVector Offset=D->GetActorLocation()-Origin;
        if(D==Source||D->bDead||D->Vehicle||D->Time()<D->ProtectedUntil||!Reached(D,35)||!Clear(GetWorld(),Origin,D->GetActorLocation(),WaveSourceCar.Get(),D))continue;
        WaveHit.Add(D);D->StaggerUntil=D->Time()+1.1f;D->AttackWindupUntil=0;D->AttackStartedAt=-100;
        if(auto* AI=Cast<AAIController>(D->GetController()))AI->StopMovement();
        D->LaunchCharacter(Offset.GetSafeNormal2D()*400+FVector(0,0,420),true,true);D->HitReaction();D->ForceNetUpdate();
    }
    PreviousWaveAge=Time;
}
void ACRCombatEffect::Tick(float Delta)
{
    Super::Tick(Delta);const float T=Age();
    if(HasAuthority())
    {
        if(!Live(GetWorld())||T>(Kind==ECRPickupKind::Smoke?SmokeDuration:Kind==ECRPickupKind::SpringTrap?18.f:CRGravity::Duration)||(TriggeredAt>=0&&Clock(GetWorld())-TriggeredAt>1)) {Destroy();return;}
        // The push arrives with the visible front and affects each body only once.
        if(Kind==ECRPickupKind::Shockwave&&WaveSource.IsValid()&&T<=CRGravity::Travel+Delta)ApplyWave(WaveSource.Get());
        if(Kind==ECRPickupKind::SpringTrap&&TriggeredAt<0)
            for(TActorIterator<ACRVehicle> It(GetWorld());It;++It){auto* C=*It;const FVector P=C->GetActorLocation();const FVector* Last=PreviousCars.Find(C);TrySpring(C,Last?*Last:P);PreviousCars.Add(C,P);}
    }
    if(GetNetMode()==NM_DedicatedServer)return;
    if(BuiltKind!=Kind)BuildVisual();
    if(Kind==ECRPickupKind::Shockwave)
    {
        BuildGravityVisual(T);
    }
    if(Kind==ECRPickupKind::Smoke)
    {
        const float Fade=FMath::Min(FMath::Clamp(T/.18f,0.f,1.f),FMath::Clamp((SmokeDuration-T)/1.5f,0.f,1.f));
        for(int32 i=0;i<18;++i){auto* P=Pieces[i].Get();FVector Position,Scale;SmokeLobe(i,T,Position,Scale);P->SetRelativeLocation(Position);P->SetRelativeScale3D(Scale);if(auto* M=Cast<UMaterialInstanceDynamic>(P->GetMaterial(0)))M->SetScalarParameterValue(TEXT("Opacity"),Fade*.96f);}
    }
    if(Kind==ECRPickupKind::SpringTrap)
    {
        if(T>=.35f&&!bReadyCue){bReadyCue=true;ACRFeedback::Sound(GetWorld(),GetActorLocation(),TEXT("/Game/Audio/FX/SW_Arm.SW_Arm"),.3f);}
        if(TriggeredAt>=0&&!bTriggerCue){bTriggerCue=true;ACRPolishFX::Burst(GetWorld(),GetActorLocation()+FVector(0,0,45),ACRPolishFX::Spring);}
        const float Since=Clock(GetWorld())-TriggeredAt;
        const float Launch=TriggeredAt<0?0:73*FMath::SmoothStep(0.f,.065f,Since)*(1-FMath::SmoothStep(.16f,.5f,Since));
        Pieces[1]->SetRelativeLocation(FVector(0,0,24.5+Launch));
        if(TriggeredAt>=0&&Since<.55f)BuildSpringCoils(Launch);
        for(int K=0;K<4;++K){auto* Guide=Pieces[16+K].Get();auto P=Guide->GetRelativeLocation();P.Z=18+Launch*.5;Guide->SetRelativeLocation(P);Guide->SetRelativeScale3D(FVector(.075,.075,(13+Launch)/100));}

    }
}
void ACRCombatEffect::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME(ACRCombatEffect,Kind);DOREPLIFETIME(ACRCombatEffect,BornAt);DOREPLIFETIME(ACRCombatEffect,TriggeredAt);}
bool CRCombat::IsAbility(ECRPickupKind K){return K==ECRPickupKind::Shockwave||K==ECRPickupKind::SpringTrap||K==ECRPickupKind::Smoke;}
bool CRCombat::Activate(ACRDriver* D,ECRPickupKind Selected)
{
    const auto K=Selected!=ECRPickupKind::None?Selected:D?D->HeldAbility:ECRPickupKind::None;
    if(!D||!D->HasAuthority()||!D->Vehicle||D->bDead||!Live(D->GetWorld())||!IsAbility(K))return false;
    auto* C=D->Vehicle.Get();auto* W=D->GetWorld();FVector P=C->GetActorLocation();FRotator Rotation=FRotator::ZeroRotator;
    if(K==ECRPickupKind::SpringTrap)
    {
        if(!C->GroundedWheels||C->GetActorUpVector().Z<.65f)return false;
        P-=C->GetActorForwardVector().GetSafeNormal2D()*(C->Collision->GetScaledBoxExtent().X+230);
        FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(SpringPlacement),false,C);Q.AddIgnoredActor(D);
        if(!Clear(W,C->GetActorLocation(),P,C,D)||!W->LineTraceSingleByObjectType(H,P+FVector(0,0,160),P-FVector(0,0,240),FCollisionObjectQueryParams(ECC_WorldStatic),Q)||H.ImpactNormal.Z<.85f)return false;
        P=H.ImpactPoint+H.ImpactNormal*2;Rotation=FRotationMatrix::MakeFromZX(H.ImpactNormal,C->GetActorForwardVector()).Rotator();
        // Check the whole footprint: never place a floating platform over a ledge or inside scenery.
        for(int32 X:{-1,1})for(int32 Y:{-1,1})
        {
            const FVector Corner=P+Rotation.RotateVector(FVector(X*135,Y*125,0));FHitResult Hit;
            if(!W->LineTraceSingleByObjectType(Hit,Corner+FVector(0,0,70),Corner-FVector(0,0,80),FCollisionObjectQueryParams(ECC_WorldStatic),Q)||FMath::Abs(Hit.ImpactPoint.Z-Corner.Z)>18||Hit.ImpactNormal.Z<.85f)return false;
        }
        if(W->OverlapBlockingTestByChannel(P+Rotation.RotateVector(FVector(0,0,33)),Rotation.Quaternion(),ECC_Pawn,FCollisionShape::MakeBox(FVector(139,129,24)),Q))return false;
        for(TActorIterator<ACRCombatEffect> It(W);It;++It)if(It->Kind==ECRPickupKind::SpringTrap&&FVector::Dist(P,It->GetActorLocation())<330)return false;
    }
    if(K==ECRPickupKind::Smoke){P+=FVector(0,0,350)-C->GetActorForwardVector().GetSafeNormal2D()*340;CRChaos::ShakeMonkeys(C);}
    const FTransform Transform(Rotation,P);
    auto* Effect=W->SpawnActorDeferred<ACRCombatEffect>(ACRCombatEffect::StaticClass(),Transform,D,D,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);if(!Effect)return false;
    Effect->Kind=K;Effect->BornAt=D->Time();Effect->FinishSpawning(Transform);
    if(K==ECRPickupKind::Shockwave)Effect->ApplyWave(D);
    return true;
}
bool CRCombat::ShouldBotUse(const ACRDriver* D,const ACRDriver* Target,ECRPickupKind Selected)
{
    if(!D||!D->Vehicle||D->bDead||D->Vehicle->IsPhasing())return false;
    const auto K=Selected!=ECRPickupKind::None?Selected:D->HeldAbility;
    if(K==ECRPickupKind::None)return false;
    if(K==ECRPickupKind::Repair)return D->Vehicle->Health<D->Vehicle->MaxHealth()*.68f||D->Vehicle->DetachedMechanical||D->Vehicle->DetachedModules;
    if(!Target||Target->bDead||CRTrio::Allied(D,Target))return false;
    const FVector Offset=Target->GetActorLocation()-D->GetActorLocation();const float Distance=Offset.Size2D();
    if(K==ECRPickupKind::PassBomb)return Target->Vehicle&&!ACRPassBomb::ForCar(D->Vehicle)&&!ACRPassBomb::ForCar(Target->Vehicle)&&D->Time()>=D->Vehicle->ShieldUntil&&D->Time()>=Target->Vehicle->ShieldUntil&&Distance<1800;
    if(K==ECRPickupKind::PhaseEcho)return !D->Vehicle->IsPhasing()&&Distance<1800&&D->Vehicle->GetVelocity().Size2D()>450;
    if(K==ECRPickupKind::Tomato)return Target->Vehicle&&Distance<3600&&Target->TomatoUntil<=D->Time()&&Target->Vehicle->ShieldUntil<=D->Time();
    if(K==ECRPickupKind::MirageDecoys)return Target->Vehicle&&Distance<1600&&D->Vehicle->GetVelocity().Size2D()>400;
    if(K==ECRPickupKind::MonkeyAttack)return Target->Vehicle&&Distance<2800&&!CRChaos::HasMonkey(Target->Vehicle);
    if(K==ECRPickupKind::Oil||K==ECRPickupKind::Teleport)return Target->Vehicle&&Distance<1800&&D->Vehicle->GroundedWheels&&FVector::DotProduct(D->Vehicle->GetActorForwardVector(),Offset.GetSafeNormal2D())<-.45f;
    if(K==ECRPickupKind::Ram)return Target->Vehicle&&Distance<1400&&FMath::Abs(Offset.Z)<180&&FVector::DotProduct(D->Vehicle->GetActorForwardVector(),Offset.GetSafeNormal2D())>.8f&&FVector::DotProduct(D->Vehicle->GetVelocity(),D->Vehicle->GetActorForwardVector())>350;
    if(K==ECRPickupKind::EMP)return Target->Vehicle&&!Target->Vehicle->IsEngineDisabled()&&D->Time()>=Target->Vehicle->ShieldUntil&&Distance<900&&FMath::Abs(Offset.Z)<180;
    if(K==ECRPickupKind::Shockwave)return Distance<740&&FMath::Abs(Offset.Z)<350;
    if(K==ECRPickupKind::Smoke)return Distance<1400;
    if(K==ECRPickupKind::SpringTrap)return Target->Vehicle&&Distance<1900&&D->Vehicle->GroundedWheels&&D->Vehicle->GetVelocity().Size2D()>350&&FVector::DotProduct(D->Vehicle->GetActorForwardVector(),Offset.GetSafeNormal2D())<-.45f;
    if(CRGameplay::Enabled(D->GetWorld(),CRGameplay::CombatAI))
    {
        const float Front=FVector::DotProduct(D->Vehicle->GetActorForwardVector(),Offset.GetSafeNormal2D());
        switch(K)
        {
        case ECRPickupKind::Rocket:return Distance>350&&Distance<3200&&Front>.10f;
        case ECRPickupKind::Shield:return Distance<1200&&D->Time()>=D->Vehicle->ShieldUntil;
        case ECRPickupKind::Boost:return Distance>1000&&Front>.65f&&D->GetVelocity().Size2D()>200;
        case ECRPickupKind::Mine:return Distance<1200&&Front<-.25f;
        case ECRPickupKind::Magnet:return Target->Vehicle&&Distance>550&&Distance<1350&&Front>.45f;
        case ECRPickupKind::Jump:return Distance<1000&&D->Vehicle->GroundedWheels&&D->GetVelocity().Size2D()>350;
        case ECRPickupKind::Banana:return Target->IsA<ACRMonkey>()&&Distance<1800;
        default:break;
        }
    }
    return true;
}

FVector CRCombat::InterceptAim(const FVector& Origin,const FVector& ShooterVelocity,const FVector& Target,const FVector& TargetVelocity,float ProjectileSpeed)
{
    if(Origin.ContainsNaN()||ShooterVelocity.ContainsNaN()||Target.ContainsNaN()||TargetVelocity.ContainsNaN()||!FMath::IsFinite(ProjectileSpeed)||ProjectileSpeed<=1)return Target;
    const FVector P=Target-Origin,V=TargetVelocity-ShooterVelocity;
    const double A=V.SizeSquared()-FMath::Square(ProjectileSpeed),B=2*FVector::DotProduct(P,V),C=P.SizeSquared();
    double T=P.Size()/ProjectileSpeed;
    if(FMath::Abs(A)<.001){if(B<-.001)T=-C/B;}
    else if(const double Disc=B*B-4*A*C;Disc>=0)
    {
        const double Root=FMath::Sqrt(Disc),T1=(-B-Root)/(2*A),T2=(-B+Root)/(2*A);
        if(T1>0&&T2>0)T=FMath::Min(T1,T2);else if(T1>0)T=T1;else if(T2>0)T=T2;
    }
    return Target+V*FMath::Clamp(T,0.,1.5);
}
