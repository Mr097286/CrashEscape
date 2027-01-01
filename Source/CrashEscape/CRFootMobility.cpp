#include "CRGame.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "CRPolishFX.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "Engine/OverlapResult.h"

bool ACRDriver::CanFootDash() const
{
    const auto* State=GetWorld()->GetGameState<ACRGameState>();
    const auto* Move=GetCharacterMovement();
    return State&&!State->bOver&&!State->bWaitingForHost&&!bDead&&!Vehicle&&!SideGrip.Car&&!IsA<ACRMonkey>()
        &&Time()>=FootDashReadyAt&&Time()>=StaggerUntil&&(Move->IsMovingOnGround()||Move->IsFalling());
}
void ACRDriver::ApplyFootDash(const FVector& Direction)
{
    // Root-motion sources use CharacterMovement prediction/correction, floor
    // following and swept collision on both peers. Vertical gravity stays active.
    auto Source=MakeShared<FRootMotionSource_ConstantForce>();
    Source->InstanceName=TEXT("FootDash");Source->Priority=500;
    Source->AccumulateMode=ERootMotionAccumulateMode::Override;
    Source->Force=Direction.GetSafeNormal2D()*1250;Source->Duration=.28f;
    Source->Settings.SetFlag(ERootMotionSourceSettingsFlags::IgnoreZAccumulate);
    Source->FinishVelocityParams.Mode=ERootMotionFinishVelocityMode::ClampVelocity;
    Source->FinishVelocityParams.ClampVelocity=650;
    GetCharacterMovement()->ApplyRootMotionSource(Source);
    LaunchCharacter(FVector(0,0,FMath::Max(470.f,float(GetVelocity().Z))),false,true);
    FootDashReadyAt=Time()+3.f;
    if(HasAuthority())FootSkillCue(0);
}
void ACRDriver::StartFootDash(const FVector& Direction)
{
    if(!CanFootDash()||Direction.ContainsNaN()||Direction.IsNearlyZero())return;
    const FVector Heading=Direction.GetSafeNormal2D();if(Heading.IsNearlyZero())return;
    ApplyFootDash(Heading);
    if(!HasAuthority())ServerFootDash(Heading,++FootDashRequest);else ForceNetUpdate();
}
void ACRDriver::ServerFootDash_Implementation(FVector_NetQuantizeNormal Direction,uint8 Request)
{
    if(!CanFootDash()||Direction.ContainsNaN()||Direction.GetSafeNormal2D().IsNearlyZero())
    {RejectFootDash(Request,FootDashReadyAt);return;}
    ApplyFootDash(Direction);ForceNetUpdate();
}
void ACRDriver::RejectFootDash_Implementation(uint8 Request,float ReadyAt)
{
    if(Request!=FootDashRequest)return;
    GetCharacterMovement()->RemoveRootMotionSource(FName(TEXT("FootDash")));FootDashReadyAt=ReadyAt;
}

bool ACRDriver::CanFootWave() const
{
    const auto* S=GetWorld()->GetGameState<ACRGameState>();
    return S&&!S->bLobby&&!S->bOver&&!S->bWaitingForHost&&!bDead&&!Vehicle&&!SideGrip.Car&&!IsA<ACRMonkey>()
        &&Time()>=StaggerUntil&&Time()>=FootWaveReadyAt;
}
void ACRDriver::UseFootWave_Implementation()
{
    if(HasSideGripSkill()||!CanFootWave())return;
    FootWaveReadyAt=Time()+8.f;ForceNetUpdate();
    const FVector Origin=GetActorLocation();
    FCollisionObjectQueryParams Objects;Objects.AddObjectTypesToQuery(ECC_PhysicsBody);Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
    TArray<FOverlapResult> Hits;
    GetWorld()->OverlapMultiByObjectType(Hits,Origin,FQuat::Identity,Objects,FCollisionShape::MakeSphere(550),FCollisionQueryParams(SCENE_QUERY_STAT(FootWave),false,this));
    TSet<UPrimitiveComponent*> Pushed;
    for(const auto& H:Hits)
    {
        auto* PhysicsBody=H.GetComponent();auto* A=H.GetActor();
        if(!IsValid(PhysicsBody)||!IsValid(A)||Pushed.Contains(PhysicsBody)||!PhysicsBody->IsSimulatingPhysics()||A->IsA<ACRDriver>())continue;
        auto* Car=Cast<ACRVehicle>(A);if(Car&&(Car->IsPhasing()||Car->IsTeleporting()||Car->ShieldUntil>Time()))continue;
        const FVector Centre=PhysicsBody->GetCenterOfMass();
        FHitResult Cover;FCollisionQueryParams Q(SCENE_QUERY_STAT(FootWaveCover),false,this);Q.AddIgnoredActor(A);
        if(GetWorld()->LineTraceSingleByObjectType(Cover,Origin,Centre,FCollisionObjectQueryParams(ECC_WorldStatic),Q))continue;
        FVector Out=(Centre-Origin).GetSafeNormal2D();if(Out.IsNearlyZero())Out=GetActorForwardVector();
        const float Falloff=FMath::Clamp(1.f-float(FVector::Dist(Origin,Centre))/700.f,.2f,1.f);
        const float Mass=FMath::Max(1.f,PhysicsBody->GetMass());
        // Fixed impulse budget: heavy cars move less, light debris cannot become missiles.
        const float Speed=FMath::Clamp(310000.f/Mass,130.f,520.f)*Falloff;
        if(Car){Car->bCoasting=true;PhysicsBody->SetEnableGravity(true);Car->ForceNetUpdate();}
        PhysicsBody->WakeAllRigidBodies();PhysicsBody->AddImpulse((Out*Speed+FVector(0,0,Car?35.f:90.f))*Mass);
        Pushed.Add(PhysicsBody);
    }
    FootSkillCue(1);
}
void ACRDriver::FootSkillCue_Implementation(uint8 Skill)
{
    const FVector Feet=GetActorLocation()-FVector(0,0,GetCapsuleComponent()->GetScaledCapsuleHalfHeight()-6);
    ACRPolishFX::Burst(GetWorld(),Feet,Skill?ACRPolishFX::FootPulse:ACRPolishFX::Spring,Skill?1.f:.45f);
}
