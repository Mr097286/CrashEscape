#include "CRRaceWeapons.h"
#include "../CRGame.h"
#include "../CRChaosAbilities.h"
#include "../CRImpactLoad.h"
#include "../CRPairSeparation.h"
#include "../CRTrio.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "GameFramework/ProjectileMovementComponent.h"

namespace CRRaceWeapons
{
namespace
{
    const FName ShotTag(TEXT("CR_CircuitRocket"));
    bool CanUse(const ACRVehicle& Car)
    {
        const auto* State=Car.GetWorld()->GetGameState<ACRGameState>();
        return Car.bOnFoundryGrid&&Car.HasAuthority()&&Car.Health>0.f&&Car.Driver&&!Car.Driver->bDead&&
            Car.Driver->Vehicle.Get()==&Car&&!Car.IsPhasing()&&!Car.IsTeleporting()&&!Car.IsHidden()&&
            State&&!State->bOver&&!State->bLobby&&!State->bWaitingForHost&&!State->IsStarting();
    }
}

bool Fire(ACRVehicle& Source)
{
    if(!CanUse(Source)||Source.GetActorUpVector().Z<.42)return false;
    const FVector Direction=Source.GetActorForwardVector();
    const FVector Initial=Direction*4200.+Source.Collision->GetPhysicsLinearVelocity();
    if(Initial.ContainsNaN()||(Initial|Direction)<350.)return false;
    // Shared bumper launcher for all classes. A horizontal shot from the
    // van's roof would fly over every coupe. Keep its two roof rails intact.
    const auto* Shell=Source.CabinCollision.Get();
    const double Nose=Shell->GetRelativeLocation().X+Shell->GetUnscaledBoxExtent().X;
    const FVector Origin=Source.GetActorLocation()+Source.GetActorUpVector()*8.;
    const FVector Muzzle=Origin+Direction*(FMath::Max(Nose*Source.GetActorScale3D().X,
        Source.Collision->GetScaledBoxExtent().X)+40.);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(CircuitMuzzle),false,&Source);
    Query.AddIgnoredActor(Source.Driver.Get());
    FHitResult Block;
    auto* W=Source.GetWorld();
    // Prevent skipping a car already touching the nose or shooting through
    // a barrier when the visible exit is on its far side.
    const bool Blocked=W->SweepSingleByChannel(Block,Origin,Muzzle,FQuat::Identity,ECC_Visibility,
        FCollisionShape::MakeSphere(22.f),Query);
    if(Blocked&&Block.bStartPenetrating)return false;
    const FVector Start=Blocked?Block.Location-Direction*4.:Muzzle;
    const FTransform Pose(Direction.Rotation(),Start);
    auto* Shot=W->SpawnActorDeferred<ACRRocket>(ACRRocket::StaticClass(),Pose,Source.Driver.Get(),Source.Driver.Get(),
        ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if(!Shot)return false;
    Shot->Tags.Add(ShotTag);
    Shot->LaunchVehicle=&Source;
    Shot->FinishSpawning(Pose);
    Shot->Movement->MaxSpeed=FMath::Max(6500.f,float(Initial.Size())+1.f);
    Shot->Movement->Velocity=Initial;
    Shot->Movement->UpdateComponentVelocity();
    return true;
}

bool Spill(ACRVehicle& Source)
{
    return CanUse(Source)&&CRChaos::Activate(Source.Driver.Get(),Source.GetActorLocation(),ECRPickupKind::Oil);
}

bool Impact(ACRRocket& Shot,AActor* Other,const FHitResult& Hit)
{
    if(!Shot.ActorHasTag(ShotTag))return false;
    auto* Car=Cast<ACRVehicle>(Other);
    // The circuit projectile is a direct hit. A miss still plays the native
    // blast and leaves a scorch, but never damages through a rail.
    auto* D=Cast<ACRDriver>(Shot.GetInstigator());
    if(!IsValid(Car)||!Car->bOnFoundryGrid||Car==Shot.LaunchVehicle.Get()||(D&&Car->Driver==D)||
        Car->Health<=0||Car->IsPhasing()||Car->IsTeleporting()||CRTrio::Allied(D,Car->Driver.Get()))return true;
    const auto* State=Car->GetWorld()->GetGameState<ACRGameState>();
    if(!State||State->bOver||State->bLobby)return true;
    const FVector P=Hit.bBlockingHit?FVector(Hit.ImpactPoint):Shot.GetActorLocation();
    if(State->GetServerWorldTimeSeconds()<Car->ShieldUntil){Car->ShieldImpact(P);return true;}
    auto& Body=*Car->Collision;
    if(!Body.IsSimulatingPhysics()||P.ContainsNaN())return true;
    const FVector Relative=Shot.Movement->Velocity-Body.GetPhysicsLinearVelocityAtPoint(P);
    const FVector Axis=Relative.GetSafeNormal();
    if(Axis.IsNearlyZero()||Relative.ContainsNaN())return true;
    const FVector Inward=-Hit.ImpactNormal.GetSafeNormal(1.e-6,-Axis);
    const double Approach=FMath::Max(0.,Relative|Inward);
    const double Speed=FMath::Clamp(Relative.Size(),0.,9500.);
    const double Incidence=FMath::Clamp(Axis|Inward,0.,1.);
    // Kinetic transfer at the struck panel. An oblique edge transmits less
    // compression and spends more of it rotating the body. An axial impact
    // only pushes along the line of flight. No prescribed yaw or flip.
    const FVector Push=(Axis*.75+Inward*.25).GetSafeNormal();
    const double InverseMass=CRPairSeparation::Mobility(Body,P-Body.GetCenterOfMass(),Push);
    const double ProjectileKg=105.;
    const double J=FMath::Min(720000.,Speed*(.32+.68*Incidence)/(1./ProjectileKg+InverseMass));
    if(!FMath::IsFinite(J)||J<=0.)return true;
    Car->bCoasting=true;Body.SetEnableGravity(true);Body.WakeAllRigidBodies();
    Body.AddImpulseAtLocation(Push*J,P);
    Car->ForceNetUpdate();
    if(Car->Driver)
    {
        Car->Driver->LastDamageReason=TEXT("Попадание ракеты");
        Car->Driver->DamageNoticeUntil=Car->Driver->Time()+2.f;
    }
    const float Damage=FMath::Clamp(float(13.+.0046*Approach),13.f,39.f);
    const auto Load=CRImpactLoad::Resolve(*Car,Car->GetActorQuat(),Inward,Relative);
    TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&Load);
    Car->Damage(Damage,P);
    return true;
}
}
