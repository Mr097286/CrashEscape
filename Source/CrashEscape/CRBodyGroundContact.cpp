#include "CRGame.h"
#include "CRManualRoll.h"
#include "CRChassisResponse.h"
#include "CRDrivingSurface.h"
#include "CRImpactLoad.h"
#include "CRPolishFX.h"
#include "CRPhysicsAudio.h"
#include "Components/BoxComponent.h"
#include "PhysicsEngine/BodyInstance.h"
#include "Engine/World.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"

namespace
{
struct FBodySurface {float Friction,Plough;};
FBodySurface BodySurface(CRSurface::EType T)
{
    switch(T)
    {
    case CRSurface::Dirt:return {.24f,.72f};
    case CRSurface::Mud:return {.22f,.94f};
    case CRSurface::Grass:return {.22f,.42f};
    case CRSurface::Rubber:return {.26f,0};
    default:return {.13f,0};
    }
}
// The inverse mass at a point includes rotational inertia. Bounding impulses by
// this value prevents friction/rebound from adding energy at low frame rates.
float PointMass(UPrimitiveComponent* C,const FVector& P,const FVector& D)
{
    const FQuat R=C->GetComponentQuat()*(C->GetBodyInstance()?C->GetBodyInstance()->GetMassSpaceLocal().GetRotation():FQuat::Identity);
    const FVector I=C->GetInertiaTensor().ComponentMax(FVector(1));
    const FVector L=R.UnrotateVector(FVector::CrossProduct(P-C->GetCenterOfMass(),D));
    return 1.f/(1.f/FMath::Max(1.f,C->GetMass())+L.X*L.X/I.X+L.Y*L.Y/I.Y+L.Z*L.Z/I.Z);
}
float ContactMass(UPrimitiveComponent* C,UPrimitiveComponent* S,const FVector& P,const FVector& D)
{
    const float Own=PointMass(C,P,D);
    return S&&S->IsSimulatingPhysics()?1.f/(1.f/Own+1.f/PointMass(S,P,D)):Own;
}
}

void UCRManualRoll::Step(ACRVehicle& Car,TConstArrayView<FHitResult> Contacts,float Dt)
{
    auto* Body=Car.Collision.Get();
    const float Now=Car.GetWorld()->GetTimeSeconds();
    const float Input=Car.SteeringInput;
    // A held steering request left over from a crash cannot right the car.
    // Require a quiet contact interval and a fresh press or direction change.
    const int32 Press=FMath::Abs(Input)>.43f?(Input>0.f?1:-1):
        (FMath::Abs(Input)<.25f?0:Previous);
    const bool Fresh=Occupant!=Car.Driver.Get()||Now-LastSample>FMath::Max(.11f,Dt*1.6f)||Now<LastSample;
    const bool Edge=!Fresh&&Press!=0&&Press!=Previous;
    if(Fresh){Settled=0.f;PulseEnd=-1.f;Occupant=Car.Driver.Get();}
    LastSample=Now;
    Previous=Press;
    const FVector Velocity=Body->GetPhysicsLinearVelocity();
    const FVector Spin=Body->GetPhysicsAngularVelocityInRadians();
    const FVector Forward=Car.GetActorForwardVector();
    const FVector Centre=Body->GetCenterOfMass();
    const double Rate=Spin|Forward;
    double Lever=-1.;
    for(const auto& H:Contacts)
    {
        const auto* Floor=H.GetComponent();
        if(!Floor||Floor->GetCollisionObjectType()!=ECC_WorldStatic||H.ImpactNormal.Z<.69)continue;
        // The load resisting a turn changes as the roof tips onto a corner.
        // Project its real support arm, rather than a fixed truck-sized kick.
        const FVector Offset=H.ImpactPoint-Centre;
        Lever=FMath::Max(Lever,FMath::Max(0.,-Press*((Offset^H.ImpactNormal)|Forward)));
    }
    const bool Contact=Lever>=0.;
    const bool Quiet=Contact&&Velocity.SizeSquared()<FMath::Square(103.)&&Spin.SizeSquared()<.47*.47;
    const bool Ongoing=Now<PulseEnd;
    if(Now-Car.LastHitTime<.38f||FMath::Abs(Forward.Z)>.56||Car.GetActorUpVector().Z>.49||
        Velocity.SizeSquared()>FMath::Square(398.)||FMath::Abs(Velocity.Z)>285.||
        Spin.SizeSquared()>FMath::Square(3.75)||Dt<=0.f||Dt>.09f)
    {
        Settled=0.f;PulseEnd=-1.f;return;
    }
    if(!Ongoing)
    {
        Settled=Quiet?FMath::Min(.4f,Settled+Dt):0.f;
        if(!Edge||Settled<.16f)return;
        PulseEnd=Now+1.85f;
        Settled=0.f;
    }
    if(!Contact||!Press)return;
    const double Demand=FMath::SmoothStep(.25,1.,double(FMath::Abs(Input)));
    const double Along=Rate*Press;
    const double Limit=1.68+.72*Demand;
    if(Along>=Limit)return;
    const double Mass=Body->GetMass();
    const auto Local=(Body->GetComponentQuat()*Body->BodyInstance.GetMassSpaceLocal().GetRotation()).UnrotateVector(Forward);
    const double RollI=(Local*Local)|Body->GetInertiaTensor();
    if(Mass<=0.||RollI<1.)return;
    const double Weight=Mass*FMath::Abs(Car.GetWorld()->GetGravityZ())*(Car.GroundedWheels?1.:1.5);
    const double Support=FMath::Min(Lever,166.);
    const double Assist=FMath::Min(15.,(Limit-Along)/FMath::Max(.085,double(Dt)));
    const double Moment=Weight*Support+Assist*(RollI+Mass*Support*Support);
    // Only signed roll torque. Never lift, reset velocity, move the body,
    // modify wheel load, repair HP, or shorten the normal rescue cooldown.
    const double MaxMoment=Weight*198.;
    const double Ease=1.-FMath::SmoothStep(.21,.49,double(Car.GetActorUpVector().Z));
    const double Torque=FMath::Min(MaxMoment,Moment)*(.56+.44*Demand)*Ease;
    if(Torque>0.)
    {
        if(!Body->IsAnyRigidBodyAwake())Body->WakeAllRigidBodies();
        Body->AddTorqueInRadians(Forward*(Press*Torque));
    }
}

void ACRVehicle::UpdateBodyGroundContact(float Delta)
{
    if(IsPhasing()||IsTeleporting()||GetActorUpVector().Z>.6f)
    {BodySoilLoad=FMath::Max(0.f,BodySoilLoad-Delta*.45f);return;}
    const auto* Match=GetWorld()->GetGameState<ACRGameState>();
    const bool Manual=HasAuthority()&&IsValid(Driver.Get())&&Driver->Vehicle.Get()==this&&
        !Driver->bBot&&!Driver->bReplacementBot&&!Driver->bDead&&Health>0.f&&!IsCritical()&&
        !bWingsDeployed&&!IsEngineDisabled()&&Match&&!Match->bOver&&!Match->bWaitingForHost&&
        !Match->bLobby&&!Match->IsStarting();
    const bool Awake=Collision->IsAnyRigidBodyAwake();
    if(!Manual&&!Awake){BodySoilLoad=FMath::Max(0.f,BodySoilLoad-Delta*.45f);return;}
    FCollisionQueryParams Q(SCENE_QUERY_STAT(BodyGroundContact),false,this);Q.bReturnPhysicalMaterial=true;
    if(Driver)Q.AddIgnoredActor(Driver);
    FCollisionObjectQueryParams Objects;Objects.AddObjectTypesToQuery(ECC_WorldStatic);Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
    TArray<FHitResult,TInlineAllocator<28>> Contacts;
    auto GroundHit=[&](FHitResult& Hit,const FVector& Start,const FVector& End)
    {
        for(int32 Attempt=0;Attempt<8;++Attempt)
        {
            if(!GetWorld()->LineTraceSingleByObjectType(Hit,Start,End,Objects,Q))return false;
            const auto* Vehicle=Cast<ACRVehicle>(Hit.GetActor());
            if(!Vehicle)return !Hit.bStartPenetrating&&Hit.ImpactNormal.Z>.3f;
            // Cars already exchange momentum through the contact belt.
            // A roof slide must not add a second ground friction impulse.
            Q.AddIgnoredActor(Vehicle);
        }
        return false;
    };
    // Probe the corners and face centres of the actual welded hull, including
    // the cabin roof. Wheels pointing skyward are never suspension supports.
    for(auto* Box:{Collision.Get(),CabinCollision.Get()})
    {
        if(!Box||Box->GetCollisionEnabled()==ECollisionEnabled::NoCollision)continue;
        const FVector E=Box->GetUnscaledBoxExtent();
        for(int I=0;I<14;++I)
        {
            FVector Local;
            if(I<8)Local=E*FVector(I&1?1:-1,I&2?1:-1,I&4?1:-1);
            else {Local=FVector::ZeroVector;Local[(I-8)/2]=E[(I-8)/2]*((I&1)?1:-1);}
            const FVector P=Box->GetComponentTransform().TransformPosition(Local);FHitResult H;
            if(GroundHit(H,P+FVector(0,0,9),P-FVector(0,0,7)))
                Contacts.Add(H);
        }
    }
    // Imported models use their own welded convex shell. Its roof and fenders
    // can lie well outside the old generic cabin box, so sample their real skin.
    if(auto* Shell=FindComponentByTag<UStaticMeshComponent>(TEXT("CR_FleetShellCollision")))
    {
        const FTransform Pose=GetActorTransform();
        for(const auto& Hull:Shell->GetStaticMesh()->GetBodySetup()->AggGeom.ConvexElems)
        for(const FVector& V:Hull.VertexData)
        {
            const FVector P=Pose.TransformPosition(Hull.GetTransform().TransformPosition(V));FHitResult H;
            if(GroundHit(H,P+FVector(0,0,10),P-FVector(0,0,10)))
            {
                if(!Contacts.ContainsByPredicate([&](const FHitResult& Other){return FVector::DistSquared(Other.ImpactPoint,H.ImpactPoint)<FMath::Square(12.f);}))Contacts.Add(H);
            }
        }
    }
    if(Manual)
    {
        auto* Roll=FindComponentByClass<UCRManualRoll>();
        if(!Roll&&!Contacts.IsEmpty())
        {
            Roll=NewObject<UCRManualRoll>(this,NAME_None,RF_Transient);
            Roll->RegisterComponent();
        }
        if(Roll)Roll->Step(*this,Contacts,Delta);
    }
    if(!Awake){BodySoilLoad=FMath::Max(0.f,BodySoilLoad-Delta*.45f);return;}
    if(Contacts.IsEmpty()){BodySoilLoad=FMath::Max(0.f,BodySoilLoad-Delta*.7f);return;}
    const float Dt=FMath::Clamp(Delta,0.f,.05f),Mass=Collision->GetMass(),G=FMath::Abs(GetWorld()->GetGravityZ());
    const float Travel=Collision->GetPhysicsLinearVelocity().Size2D()*Dt;
    bool Loose=false;float Fastest=0;FHitResult CueHit;
    for(const FHitResult& H:Contacts)Loose|=BodySurface(CRSurface::At(H)).Plough>0;
    BodySoilLoad=FMath::Clamp(BodySoilLoad+(Loose?Travel/1400.f:-Dt*.8f),0.f,1.f);
    for(const FHitResult& H:Contacts)
    {
        auto* Support=H.GetComponent();
        const FVector SV=Support&&Support->IsSimulatingPhysics()?Support->GetPhysicsLinearVelocityAtPoint(H.ImpactPoint):FVector::ZeroVector;
        const FVector V=Collision->GetPhysicsLinearVelocityAtPoint(H.ImpactPoint)-SV;
        const FVector Slide=FVector::VectorPlaneProject(V,H.ImpactNormal);const float Speed=Slide.Size();
        if(Speed<3||FVector::DotProduct(V,H.ImpactNormal)>65)continue;
        const auto R=BodySurface(CRSurface::At(H));const FVector Dir=Slide/Speed;
        const float Resistance=R.Friction+R.Plough*BodySoilLoad;
        const float J=FMath::Min(Mass*G*H.ImpactNormal.Z*Resistance*Dt,ContactMass(Collision,Support,H.ImpactPoint,Dir)*Speed*.65f)/Contacts.Num();
        // Friction below the centre of mass naturally pitches/rolls the body.
        // No scripted flip or angular-velocity reset is used on landing.
        Collision->AddImpulseAtLocation(-Dir*J,H.ImpactPoint);
        if(Support&&Support->IsSimulatingPhysics())Support->AddImpulseAtLocation(Dir*J,H.ImpactPoint);
        if(Speed>Fastest){Fastest=Speed;CueHit=H;}
    }
    const float Now=GetWorld()->GetTimeSeconds();
    if(HasAuthority()&&Fastest>130&&Now>=NextBodyGroundCue)
    {
        NextBodyGroundCue=Now+.16f;
        BodyGroundCue(CueHit.ImpactPoint,CueHit.ImpactNormal,CRSurface::At(CueHit),FMath::Clamp(Fastest/1800.f,.12f,1.f));
    }
}

void ACRVehicle::BodyGroundImpact(const FHitResult& H,UPrimitiveComponent* Support)
{
    const float Now=GetWorld()->GetTimeSeconds();const FVector N=H.ImpactNormal.GetSafeNormal();
    const FVector SV=Support&&Support->IsSimulatingPhysics()?Support->GetPhysicsLinearVelocityAtPoint(H.ImpactPoint):FVector::ZeroVector;
    const FVector Before=LastPhysicsVelocity+FVector::CrossProduct(LastPhysicsSpin,H.ImpactPoint-Collision->GetCenterOfMass())-SV;
    const float Closing=FMath::Max(0.f,float(-FVector::DotProduct(Before,N)));
    if(Closing<180)return;
    const auto Type=CRSurface::At(H);
    // Chaos has already applied the normal contact impulse. The ongoing
    // surface friction above acts at each contact patch as the body slides.
    if(Now>=NextBodyGroundCue){NextBodyGroundCue=Now+.2f;BodyGroundCue(H.ImpactPoint,N,Type|0x80,FMath::Clamp(Closing/1600.f,.15f,1.f));}
    if(Health>0&&Closing>760.f&&Now>=NextBodyGroundDamage)
    {
        NextBodyGroundDamage=Now+.7f;
        const float LandingDamage=FMath::Clamp((Closing-760.f)*.0075f,0.f,8.f);
        // Feed just the stopped normal motion to the local crush. An outer
        // corner can rotate away, and a light movable support yields as well.
        // Keep the existing HP cap and charge one manifold through Damage.
        const float MassAtHit=ContactMass(Collision,Support,H.ImpactPoint,N);
        const float Work=CRChassisResponse::LandingWork(Closing,MassAtHit);
        const float Compliance=Type==CRSurface::Rubber?.38f:Type==CRSurface::Asphalt?1.f:.74f;
        const float Bend=Compliance*FMath::SmoothStep(0.f,82000.f,Work);
        const float PanelLoad=LandingDamage+Bend*(bOnFoundryGrid?10.f:7.f);
        const auto Landing=CRImpactLoad::Resolve(*this,GetActorQuat(),N,-Before);
        TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&Landing);
        Damage(LandingDamage,H.ImpactPoint,true,2,false,PanelLoad);
    }
}

void ACRVehicle::BodyGroundCue_Implementation(FVector_NetQuantize Point,FVector_NetQuantizeNormal Normal,uint8 Surface,float Strength)
{
    if(!ACRPolishFX::NearView(GetWorld(),Point,3500))return;
    // The first touch is a panel slap. Later callbacks describe sliding.
    const bool Strike=(Surface&0x80)!=0;
    Surface&=0x7f;
    const bool Loose=Surface==CRSurface::Dirt||Surface==CRSurface::Mud||Surface==CRSurface::Grass;
    const FVector V=Collision->GetPhysicsLinearVelocity();
    ACRPolishFX::Trail(GetWorld(),Point+Normal*4,-V*.10f+Normal*65,Loose?ACRPolishFX::Dust:ACRPolishFX::Spark,.45f+Strength*.8f);
    const FName Bank=Surface==CRSurface::Rubber?TEXT("Rubber"):
        Loose?(Strike?TEXT("SoftLand"):TEXT("FootDirt")):
        Strike?(Strength>=.72f?TEXT("MetalHeavy"):TEXT("Metal")):TEXT("Grind");
    UCRPhysicsAudio::Cue(GetWorld(),Point,Bank,Strength,Strike?.89f:.36f);
    if(Loose&&V.Size2D()>130)
        if(auto* FX=ACRPolishFX::Get(GetWorld()))FX->Mark(Point-V.GetSafeNormal2D()*30,Point,Normal,45,Strength*.6f,true);
}
