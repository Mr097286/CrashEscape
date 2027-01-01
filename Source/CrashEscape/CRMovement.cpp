#include "CRMovement.h"
#include "CRGame.h"
#include "CRCharacters.h"
#include "CRMeteorEvent.h"
#include "CRGameplayExperiments.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"

namespace
{
    float RampRise(const FVector& Normal,const FVector& Velocity)
    {return -(Normal.X*Velocity.X+Normal.Y*Velocity.Y)/FMath::Max(.4,Normal.Z);}
}
bool UCRMovement::ShouldCatchAir(const FFindFloorResult& OldFloor,const FFindFloorResult& NewFloor)
{
    const auto* D=Cast<ACRDriver>(CharacterOwner);
    if(D&&D->Vehicle&&OldFloor.IsWalkableFloor()&&NewFloor.IsWalkableFloor()&&Velocity.SizeSquared2D()>FMath::Square(350.f))
    {
        const float Rise=RampRise(OldFloor.HitResult.ImpactNormal,Velocity);
        // A sharp convex lip releases the suspension; gentle terrain seams do not.
        if(Rise>100.f&&Rise-RampRise(NewFloor.HitResult.ImpactNormal,Velocity)>80.f)return true;
    }
    return Super::ShouldCatchAir(OldFloor,NewFloor);
}
void UCRMovement::HandleWalkingOffLedge(const FVector& FloorNormal,const FVector& ContactNormal,const FVector& PreviousLocation,float TimeDelta)
{
    if(const auto* D=Cast<ACRDriver>(CharacterOwner);D&&D->Vehicle)
    {
        // Walking discards Z velocity every step. Restore the ramp tangent before
        // StartFalling integrates gravity, retaining forward momentum at the lip.
        Velocity.Z=RampRise(FloorNormal,Velocity);
    }
    Super::HandleWalkingOffLedge(FloorNormal,ContactNormal,PreviousLocation,TimeDelta);
}
void UCRMovement::PhysFalling(float DeltaTime,int32 Iterations)
{
    const auto* D=Cast<ACRDriver>(CharacterOwner);
    if(!D||!D->Vehicle){Super::PhysFalling(DeltaTime,Iterations);return;}
    const FVector SavedAcceleration=Acceleration;const float SavedControl=AirControl,SavedFriction=FallingLateralFriction;
    Acceleration=FVector::ZeroVector;AirControl=0;FallingLateralFriction=0;
    Super::PhysFalling(DeltaTime,Iterations);
    Acceleration=SavedAcceleration;AirControl=SavedControl;FallingLateralFriction=SavedFriction;
}
void UCRMovement::PhysicsRotation(float DeltaTime)
{
    if(const auto* D=Cast<ACRDriver>(CharacterOwner);D&&D->Vehicle&&IsFalling())return;
    Super::PhysicsRotation(DeltaTime);
}
void UCRMovement::ProcessLanded(const FHitResult& Hit,float RemainingTime,int32 Iterations)
{
    if(const auto* D=Cast<ACRDriver>(CharacterOwner);D&&D->Vehicle)
        D->Vehicle->LandingImpact(FMath::Max(0.f,float(-FVector::DotProduct(Velocity,Hit.ImpactNormal))));
    Super::ProcessLanded(Hit,RemainingTime,Iterations);
}

bool UCRMovement::MoveUpdatedComponentImpl(const FVector& Delta,const FQuat& NewRotation,bool bSweep,FHitResult* OutHit,ETeleportType Teleport)
{
    auto* Driver=Cast<ACRDriver>(CharacterOwner);
    auto* Car=Driver?Driver->Vehicle.Get():nullptr;
    if(!Car||!UpdatedComponent||Teleport!=ETeleportType::None)
        return Super::MoveUpdatedComponentImpl(Delta,NewRotation,bSweep,OutHit,Teleport);

    // CharacterMovement sweeps only its root capsule. Sweep the complete attached
    // chassis as well so occupied cars keep their real footprint on server and client.
    FCollisionQueryParams Params(SCENE_QUERY_STAT(VehicleHull),false,Driver);Params.AddIgnoredActor(Car);
    FCollisionResponseParams Responses;Responses.CollisionResponse.SetResponse(ECC_WorldStatic,ECR_Ignore);Responses.CollisionResponse.SetResponse(ECC_Pawn,ECR_Ignore);
    const FVector Start=UpdatedComponent->GetComponentLocation();
    const FVector HullStart=Start+FVector(0,0,Car->WheelBottom()-102.15f);
    const FCollisionShape Shape=FCollisionShape::MakeBox(Car->Collision->GetScaledBoxExtent());
    FQuat Rotation=NewRotation;
    if(!Rotation.Equals(UpdatedComponent->GetComponentQuat(),.0001f)&&
       GetWorld()->OverlapBlockingTestByChannel(HullStart,Rotation,ECC_GameTraceChannel1,Shape,Params,Responses))
        Rotation=UpdatedComponent->GetComponentQuat();

    FHitResult HullHit;
    bool Blocked=bSweep&&!Delta.IsNearlyZero()&&GetWorld()->SweepSingleByChannel(HullHit,HullStart,HullStart+Delta,Rotation,ECC_GameTraceChannel1,Shape,Params,Responses);
    if(bSweep&&!Delta.IsNearlyZero())
    {
        // Gather static touches without stopping at the ground. A vertical garage
        // wall blocks the complete bumper, while a ramp remains a driveable floor.
        FCollisionResponseParams StaticResponses(ECR_Ignore);StaticResponses.CollisionResponse.SetResponse(ECC_WorldStatic,ECR_Overlap);
        TArray<FHitResult> Touches;
        const FVector Raised=HullStart+FVector(0,0,30);
        GetWorld()->SweepMultiByChannel(Touches,Raised,Raised+Delta,Rotation,ECC_Visibility,Shape,Params,StaticResponses);
        for(FHitResult Hit:Touches)
            if(Hit.ImpactNormal.Z<.5f&&Hit.ImpactNormal.Z>-.5f&&!Hit.bStartPenetrating&&FVector::DotProduct(Delta,Hit.Normal)<-.01f&&(!Blocked||Hit.Time<HullHit.Time))
            {
                // A low ramp/bridge nose is a step, not a bumper wall. Test its top;
                // tall walls and undersides remain blocking for the full hull.
                const float Feet=Start.Z-Driver->GetSimpleCollisionHalfHeight();
                const FVector Ahead=Hit.ImpactPoint+Delta.GetSafeNormal2D()*25;
                FHitResult Top;
                const bool LowTop=GetWorld()->LineTraceSingleByObjectType(Top,FVector(Ahead.X,Ahead.Y,Feet+MaxStepHeight+3),FVector(Ahead.X,Ahead.Y,Feet-8),FCollisionObjectQueryParams(ECC_WorldStatic),Params)
                    &&Top.ImpactNormal.Z>GetWalkableFloorZ()&&Top.ImpactPoint.Z<=Feet+MaxStepHeight&&Top.ImpactPoint.Z>=Feet-5;
                if(LowTop)continue;
                Hit.bBlockingHit=true;HullHit=Hit;Blocked=true;
            }
    }
    if(Blocked&&!(HullHit.bStartPenetrating&&FVector::DotProduct(Delta,HullHit.Normal)>0))
    {
        const float Fraction=FMath::Max(0.f,HullHit.Time-1.f/FMath::Max(1.f,float(Delta.Size())));
        FHitResult CapsuleHit;
        const bool Moved=Super::MoveUpdatedComponentImpl(Delta*Fraction,Rotation,bSweep,&CapsuleHit,Teleport);
        if(CapsuleHit.bBlockingHit){CapsuleHit.Time*=Fraction;if(OutHit)*OutHit=CapsuleHit;return Moved;}
        // Movement routines expect the swept root's position, not the attached box center.
        HullHit.Time=Fraction;HullHit.Location=Start+Delta*Fraction;HullHit.TraceStart=Start;HullHit.TraceEnd=Start+Delta;
        if(OutHit)*OutHit=HullHit;
        Driver->NotifyHit(UpdatedPrimitive,HullHit.GetActor(),HullHit.GetComponent(),true,HullHit.ImpactPoint,HullHit.ImpactNormal,FVector::ZeroVector,HullHit);
        return Moved;
    }
    return Super::MoveUpdatedComponentImpl(Delta,Rotation,bSweep,OutHit,Teleport);
}

float UCRMovement::GetMaxSpeed() const
{
    const auto* Driver=Cast<ACRDriver>(CharacterOwner);
    if(!Driver)return Super::GetMaxSpeed();
    const auto* State=GetWorld()->GetGameState<ACRGameState>();
    if(Driver->bDead||!State||State->bOver||State->bWaitingForHost)return 0;
    if(Driver->Vehicle)return Driver->Vehicle->Speed()*(Driver->Time()<Driver->BoostUntil?1.65f:1.f);
    if(const auto* Boss=Cast<ACRMeteorBoss>(Driver);Boss&&CRGameplay::Enabled(GetWorld(),CRGameplay::BossAttacks))
    {
        if(Boss->IsEmerging())return 0;
        if(Boss->BossAction==1)return Driver->Time()>=Boss->BossStrikeAt?2050.f:0.f;
        if(Boss->BossAction)return 0;
        return 780.f;
    }
    if(Driver->IsA<ACRMonkey>())return State->Phase>=2?560.f:480.f;
    if(Driver->ColorIndex==CRCharacters::MirageSelection)
        return bWantsSprint?CRCharacters::MirageRunSpeed:CRCharacters::MirageWalkSpeed;
    if(CRCharacters::Get(Driver->ColorIndex).bHasDetailedPreview)return bWantsSprint?490.f:260.f;
    return bWantsSprint?650.f:360.f;
}
void UCRMovement::UpdateFromCompressedFlags(uint8 Flags)
{
    Super::UpdateFromCompressedFlags(Flags);bWantsSprint=(Flags&FSavedMove_Character::FLAG_Custom_0)!=0;
}
class FCRPredictionData : public FNetworkPredictionData_Client_Character
{
public:
    explicit FCRPredictionData(const UCharacterMovementComponent& Movement):FNetworkPredictionData_Client_Character(Movement){}
    virtual FSavedMovePtr AllocateNewMove() override { return FSavedMovePtr(new FCRSavedMove()); }
};
FNetworkPredictionData_Client* UCRMovement::GetPredictionData_Client() const
{
    if(!ClientPredictionData)const_cast<UCRMovement*>(this)->ClientPredictionData=new FCRPredictionData(*this);
    return ClientPredictionData;
}
void FCRSavedMove::Clear(){Super::Clear();bSavedSprint=false;}
uint8 FCRSavedMove::GetCompressedFlags() const{return Super::GetCompressedFlags()|(bSavedSprint?FLAG_Custom_0:0);}
bool FCRSavedMove::CanCombineWith(const FSavedMovePtr& Other,ACharacter* Character,float MaxDelta) const
{
    return bSavedSprint==static_cast<const FCRSavedMove*>(Other.Get())->bSavedSprint&&Super::CanCombineWith(Other,Character,MaxDelta);
}
void FCRSavedMove::SetMoveFor(ACharacter* Character,float Delta,FVector const& InAcceleration,FNetworkPredictionData_Client_Character& Client)
{
    Super::SetMoveFor(Character,Delta,InAcceleration,Client);bSavedSprint=CastChecked<UCRMovement>(Character->GetCharacterMovement())->bWantsSprint;
}
void FCRSavedMove::PrepMoveFor(ACharacter* Character)
{
    Super::PrepMoveFor(Character);CastChecked<UCRMovement>(Character->GetCharacterMovement())->bWantsSprint=bSavedSprint;
}
