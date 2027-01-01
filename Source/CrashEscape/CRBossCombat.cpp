#include "CRMeteorEvent.h"
#include "CRGameplayExperiments.h"
#include "CRBossEncounter.h"
#include "CRArenaFeatures.h"
#include "CRPolishFX.h"
#include "CRBowl.h"
#include "AIController.h"
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
bool BossLive(const AActor* A)
{
    const auto* S=A->GetWorld()->GetGameState<ACRGameState>();return S&&!S->bOver&&!S->bLobby&&!S->bWaitingForHost;
}
bool ClearAttack(UWorld* W,const FVector& From,const FVector& To,const AActor* Ignore)
{
    FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(BossAttackSight),false,Ignore);
    return !W->LineTraceSingleByObjectType(H,From,To,FCollisionObjectQueryParams(ECC_WorldStatic),Q);
}
FVector Ground(UWorld* W,const FVector& P,const AActor* Ignore)
{
    FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(BossWarningGround),false,Ignore);
    return W->LineTraceSingleByObjectType(H,P+FVector(0,0,200),P-FVector(0,0,800),FCollisionObjectQueryParams(ECC_WorldStatic),Q)?H.ImpactPoint+FVector(0,0,7):P-FVector(0,0,160);
}
}

void ACRMeteorBoss::ThinkAI()
{
    if(!CRGameplay::Enabled(GetWorld(),CRGameplay::BossAttacks)){Super::ThinkAI();return;}
    if(!HasAuthority()||bDead||IsEmerging()||!BossLive(this))return;
    auto* AI=Cast<AAIController>(GetController());if(!AI||BossAction)return;
    const float Now=Time();if(Now<NextBossDecision)return;NextBossDecision=Now+.12f;
    ACRDriver* Target=nullptr;float Best=FMath::Square(6500.f);
    for(TActorIterator<ACRDriver> It(GetWorld());It;++It)
    {
        if(It->bDead||It->IsA<ACRMonkey>()||!It->GetController()||Now<It->ProtectedUntil||(It->Vehicle&&It->Vehicle->IsPhasing()))continue;
        const float D=FVector::DistSquared2D(GetActorLocation(),It->GetActorLocation());if(D<Best){Best=D;Target=*It;}
    }
    if(!Target){AI->StopMovement();return;}AITarget=Target;
    if(Now<StaggerUntil){AI->StopMovement();return;}
    const float Distance=FMath::Sqrt(Best);
    if(Distance>4200||!ClearAttack(GetWorld(),GetActorLocation()+FVector(0,0,100),Target->GetActorLocation(),this))
    {GetCharacterMovement()->MaxWalkSpeed=1050;AI->MoveToActor(Target,600,false,true,true,nullptr,true);return;}
    uint8 Action=Distance<900?2:Distance<2800?1:3;
    if(Action==LastBossAttack&&Distance>1100)Action=Action==1?3:1;
    FVector Aim=Target->GetActorLocation()+Target->GetVelocity()*(Action==3?.38f:.22f);
    StartBossAttack(Action,Aim);
}
bool ACRMeteorBoss::StartBossAttack(uint8 Action,const FVector& Target)
{
    if(!HasAuthority()||bDead||IsEmerging()||BossAction||Action<1||Action>3||Target.ContainsNaN()||!BossLive(this)||!CRGameplay::Enabled(GetWorld(),CRGameplay::BossAttacks))return false;
    BossAction=Action;LastBossAttack=Action;BossActionStarted=Time();BossStrikeAt=Time()+(Action==1?.42f:Action==2?.50f:.55f);
    BossActionEnds=BossStrikeAt+(Action==1?1.05f:.12f);BossOrigin=GetActorLocation();BossAim=Target;
    if(Action==1)BossAim=BossOrigin+(Target-BossOrigin).GetSafeNormal2D()*FMath::Clamp(float(FVector::Dist2D(BossOrigin,Target))+450,900.f,2400.f);
    if(Action==2)BossAim=BossOrigin;
    PreviousChargePosition=BossOrigin;StruckActors.Reset();bBossStrikeApplied=false;
    if(auto* AI=Cast<AAIController>(GetController()))AI->StopMovement();
    GetCharacterMovement()->StopMovementImmediately();GetCharacterMovement()->bOrientRotationToMovement=false;
    if(Action!=2)SetActorRotation(FRotator(0,(BossAim-BossOrigin).Rotation().Yaw,0));
    WarnAttack();ForceNetUpdate();UE_LOG(LogTemp,Display,TEXT("CR_BOSS_TELEGRAPH action=%d windup=%.2f"),Action,BossStrikeAt-Time());return true;
}
void ACRMeteorBoss::RecoverFromAttack()
{
    BossAction=4;BossActionStarted=Time();BossActionEnds=Time()+.70f;
    GetCharacterMovement()->StopMovementImmediately();GetCharacterMovement()->MaxWalkSpeed=1050;GetCharacterMovement()->MaxAcceleration=3400;
    ForceNetUpdate();
}
void ACRMeteorBoss::Hurt(float Amount,const FString& Reason)
{
    const bool Vulnerable=CRGameplay::Enabled(GetWorld(),CRGameplay::BossAttacks)&&IsVulnerable();
    Super::Hurt(Amount*(Vulnerable?1.45f:1.f),Reason);
    if(HasAuthority()&&bDead)if(auto* Encounter=GetWorld()->GetSubsystem<UCRBossEncounter>())Encounter->Defeated(this);
}
void ACRMeteorBoss::BossAreaHit(const FVector& Start,const FVector& End,float Radius,float Damage,float Push)
{
    for(TActorIterator<ACRDriver> It(GetWorld());It;++It)
    {
        auto* D=*It;AActor* Victim=D->Vehicle?static_cast<AActor*>(D->Vehicle.Get()):D;
        if(D->bDead||D->IsA<ACRMonkey>()||StruckActors.Contains(Victim)||(D->Vehicle&&D->Vehicle->IsPhasing())||Time()<D->ProtectedUntil)continue;
        const FVector P=Victim->GetActorLocation();const float Extra=D->Vehicle?FMath::Min(160.f,float(D->Vehicle->Collision->GetScaledBoxExtent().Y)):35.f;
        if(FMath::PointDistToSegmentSquared(P*FVector(1,1,0),Start*FVector(1,1,0),End*FVector(1,1,0))>FMath::Square(Radius+Extra)||FMath::Abs(P.Z-End.Z)>290)continue;
        if(!ClearAttack(GetWorld(),End+FVector(0,0,60),P+FVector(0,0,30),this))continue;
        StruckActors.Add(Victim);const FVector Out=(P-End).GetSafeNormal2D();
        if(auto* C=D->Vehicle.Get())
        {
            const bool Shielded=Time()<C->ShieldUntil;C->Damage(Damage,P-Out*Extra);
            if(!Shielded&&C->UsesRigidBody()){C->bCoasting=true;C->Collision->AddImpulse((Out*Push+FVector(0,0,65))*C->Collision->GetMass());}
        }
        else D->Hurt(Damage*.7f,TEXT("Атака босса"));
        D->LastDamageReason=BossAction==1?TEXT("Таран босса"):TEXT("Удар босса по земле");D->DamageNoticeUntil=Time()+2;++AIActions;
    }
}
void ACRMeteorBoss::TickBossCombat(float Delta)
{
    if(!CRGameplay::Enabled(GetWorld(),CRGameplay::BossAttacks))return;
    if(!BossAction)GetCharacterMovement()->MaxWalkSpeed=1050;
    if(bDead||!BossLive(this)){if(AttackWarning)AttackWarning->SetVisibility(false);if(HasAuthority())GetCharacterMovement()->StopMovementImmediately();return;}
    const float Now=Time();
    if(HasAuthority()&&BossAction)
    {
        if(BossAction==4)
        {if(Now>=BossActionEnds){BossAction=0;NextBossDecision=Now+.10f;GetCharacterMovement()->bOrientRotationToMovement=true;ForceNetUpdate();}}
        else if(Now>=BossStrikeAt)
        {
            if(!bBossStrikeApplied)
            {
                bBossStrikeApplied=true;AttackStartedAt=Now;ForceNetUpdate();
                if(BossAction==2){BossAreaHit(BossOrigin,BossOrigin,760,44,260);BossSlamCue(BossOrigin);}
                else if(BossAction==3)
                {
                    const FVector Origin=GetActorLocation()+GetActorForwardVector()*150+FVector(0,0,140);
                    FActorSpawnParameters P;P.Owner=this;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                    if(auto* Rock=GetWorld()->SpawnActor<ACRBossRock>(Origin,FRotator::ZeroRotator,P))
                    {const float Flight=FMath::Clamp(float(FVector::Dist2D(Origin,BossAim))/2300.f,.7f,1.65f);Rock->FlightVelocity=(BossAim-Origin)/Flight+FVector(0,0,490*Flight);}
                }
            }
            if(BossAction==1)
            {
                const FVector Direction=(BossAim-BossOrigin).GetSafeNormal2D();
                GetCharacterMovement()->MaxWalkSpeed=2050;GetCharacterMovement()->MaxAcceleration=8500;AddMovementInput(Direction,1,true);
                BossAreaHit(PreviousChargePosition,GetActorLocation(),170,52,360);PreviousChargePosition=GetActorLocation();
                if(FVector::DotProduct(GetActorLocation()-BossAim,Direction)>=0)BossActionEnds=Now;
            }
            if(Now>=BossActionEnds)RecoverFromAttack();
        }
    }
    if(GetNetMode()!=NM_DedicatedServer)
    {
        if(BossAction>0&&BossAction<4&&Now<BossStrikeAt)GetMesh()->SetRelativeRotation(FRotator(-14*FMath::Clamp((Now-BossActionStarted)/(BossStrikeAt-BossActionStarted),0.f,1.f),-90,0));
        if(BossAction==4)GetMesh()->SetRelativeRotation(FRotator(12*FMath::Clamp((BossActionEnds-Now)/.70f,0.f,1.f),-90,0));
        UpdateBossWarning();
    }
}
void ACRMeteorBoss::BossSlamCue_Implementation(FVector_NetQuantize Point)
{
    ACRPolishFX::Burst(GetWorld(),Point-FVector(0,0,150),ACRPolishFX::Landing,1.5f);
    ACRFeedback::Sound(GetWorld(),Point,TEXT("/Game/Audio/FX/SW_ImpactConcrete.SW_ImpactConcrete"),.85f);
}
void ACRMeteorBoss::UpdateBossWarning()
{
    if(!AttackWarning)
    {
        AttackWarning=NewObject<UProceduralMeshComponent>(this);AttackWarning->SetupAttachment(GetRootComponent());AttackWarning->SetAbsolute(true,true,true);AttackWarning->SetWorldTransform(FTransform::Identity);
        AttackWarning->SetCollisionEnabled(ECollisionEnabled::NoCollision);AttackWarning->SetCanEverAffectNavigation(false);AttackWarning->SetCastShadow(false);AttackWarning->RegisterComponent();
        if(auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Abilities/M_CombatTelegraph.M_CombatTelegraph")))AttackWarning->SetMaterial(0,UMaterialInstanceDynamic::Create(Base,this));
    }
    const bool Warning=(BossAction>0&&BossAction<4&&Time()<BossStrikeAt)||BossAction==4;AttackWarning->SetVisibility(Warning);if(!Warning)return;
    if(auto* M=Cast<UMaterialInstanceDynamic>(AttackWarning->GetMaterial(0)))M->SetVectorParameterValue(TEXT("Color"),BossAction==4?FLinearColor(.9f,.42f,.06f):FLinearColor(.7f,.07f,.12f));
    if(Time()<NextWarningUpdate&&WarningAction==BossAction)return;NextWarningUpdate=Time()+.10f;WarningAction=BossAction;
    TArray<FVector> V;TArray<int32> I;
    auto Ribbon=[&](const FVector& A,const FVector& B,float Width)
    {
        const FVector Side=FVector::CrossProduct((B-A).GetSafeNormal2D(),FVector::UpVector)*Width;const int N=V.Num();
        V.Append({Ground(GetWorld(),A-Side,this),Ground(GetWorld(),A+Side,this),Ground(GetWorld(),B+Side,this),Ground(GetWorld(),B-Side,this)});I.Append({N,N+1,N+2,N,N+2,N+3});
    };
    if(BossAction==1)
    {
        const FVector D=(BossAim-BossOrigin).GetSafeNormal2D(),Side=FVector::CrossProduct(D,FVector::UpVector)*220;
        Ribbon(BossOrigin+Side,BossAim+Side,12);Ribbon(BossOrigin-Side,BossAim-Side,12);
        for(float Step=350;Step<FVector::Dist2D(BossOrigin,BossAim);Step+=350){const FVector P=BossOrigin+D*Step;Ribbon(P-D*70+Side*.4,P,10);Ribbon(P-D*70-Side*.4,P,10);}
    }
    else
    {
        const FVector Centre=BossAction==4?GetActorLocation():BossAction==2?BossOrigin:BossAim;const float R=BossAction==2?760.f:240.f;
        for(int K=0;K<48;++K)if(K%8!=7)
        {const float A=K*2*PI/48,B=(K+1)*2*PI/48;Ribbon(Centre+FVector(FMath::Cos(A),FMath::Sin(A),0)*R,Centre+FVector(FMath::Cos(B),FMath::Sin(B),0)*R,15);}
    }
    AttackWarning->CreateMeshSection(0,V,I,TArray<FVector>(),TArray<FVector2D>(),TArray<FColor>(),TArray<FProcMeshTangent>(),false);
}

ACRBossRock::ACRBossRock()
{
    bReplicates=true;SetReplicateMovement(true);PrimaryActorTick.bCanEverTick=true;NetUpdateFrequency=30;InitialLifeSpan=5;
    Visual=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ThrownStone"));SetRootComponent(Visual);Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);Visual->SetCanEverAffectNavigation(false);
}
void ACRBossRock::BeginPlay()
{
    Super::BeginPlay();if(GetNetMode()==NM_DedicatedServer)return;
    if(auto* Mesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Prototype/Meteor/SM_Meteor_Concept.SM_Meteor_Concept")))
    {Visual->SetStaticMesh(Mesh);Visual->SetRelativeScale3D(FVector(52.f/FMath::Max(1.f,float(Mesh->GetBounds().BoxExtent.GetMax()))));Visual->SetForcedLodModel(3);if(auto* M=Visual->CreateAndSetMaterialInstanceDynamic(0))M->SetScalarParameterValue(TEXT("HeatLevel"),.03f);}
}
void ACRBossRock::Tick(float Delta)
{
    Super::Tick(Delta);if(!HasAuthority()||bStruck)return;
    if(!BossLive(this)){Destroy();return;}
    const FVector Start=GetActorLocation(),End=Start+FlightVelocity*Delta-FVector(0,0,490*Delta*Delta);FlightVelocity.Z-=980*Delta;
    FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(BossThrownRock),false,this);Q.AddIgnoredActor(GetOwner());
    if(GetWorld()->SweepSingleByChannel(H,Start,End,FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(45),Q))Strike(H.ImpactPoint);
    else SetActorLocationAndRotation(End,GetActorRotation()+FRotator(85,120,35)*Delta);
}
void ACRBossRock::Strike(const FVector& Point)
{
    if(!HasAuthority()||bStruck)return;bStruck=true;
    for(TActorIterator<ACRDriver> It(GetWorld());It;++It)if(!It->bDead&&!It->IsA<ACRMonkey>()&&FVector::DistSquared(It->GetActorLocation(),Point)<FMath::Square(330.f)&&ClearAttack(GetWorld(),Point+FVector(0,0,50),It->GetActorLocation(),this))
    {if(It->Vehicle)It->Vehicle->Damage(34,Point);else It->Hurt(24,TEXT("Обломок босса"));}
    ImpactCue(Point);SetActorHiddenInGame(true);SetLifeSpan(.2f);
}
void ACRBossRock::ImpactCue_Implementation(FVector_NetQuantize Point)
{
    Visual->SetVisibility(false);
    ACRPolishFX::Burst(GetWorld(),Point,ACRPolishFX::Landing,.7f);ACRFeedback::Sound(GetWorld(),Point,TEXT("/Game/Audio/FX/SW_ImpactConcrete.SW_ImpactConcrete"),.6f);
}
