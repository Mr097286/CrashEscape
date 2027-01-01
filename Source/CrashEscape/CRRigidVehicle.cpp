#include "CRDriveProfiles.h"
#include "Foundry/CRFoundryBalance.h"
#include "Foundry/CRFoundryRace.h"
#include "CRTrio.h"
#include "CRDriveCharacter.h"
#include "CRChassisResponse.h"
#include "CRTyreDynamics.h"
#include "CRPassBomb.h"
#include "CRRamAbility.h"
#include "CRPairSeparation.h"
#include "CRGameplayExperiments.h"
#include "CRGame.h"
#include "CRDentCapacity.h"
#include "CRDentZones.h"
#include "CRImpactLoad.h"
#include "CRSideTrack.h"
#include "CRVehicleContactDiagnostics.h"
#include "CRRoundReplay.h"
#include "CRMovingFleetData.h"
#include "CRPhaseEcho.h"
#include "CRMovement.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "CRArenaFeatures.h"
#include "CRScenery.h"
#include "CRBowl.h"
#include "CRDestructibleProp.h"
#include "CRChaosAbilities.h"
#include "CRConceptRoute.h"
#include "CRTrackProp.h"
#include "CRPanelDebris.h"
#include "CRBombShard.h"
#include "CRYardCrane.h"
#include "CRDrivingSurface.h"
#include "ProceduralMeshComponent.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PhysicsEngine/BodySetup.h"

namespace
{
    // Chaos may return the highest corner of a long chassis box as its
    // representative point. A horizontal nose-to-nose impulse there would
    // leave the mark in the air above the bonnet. Resolve each car's own
    // contact patch on the leading surface. The actual solver impulse and
    // the replay's world-space collision remain untouched.
    FVector BodyContact(const ACRVehicle& Car,const ACRVehicle& Opponent,const FVector& WorldPoint,const FVector& Out)
    {
        const FTransform Pose=Car.GetActorTransform();
        const FVector Axis=Pose.InverseTransformVectorNoScale(Out);
        if(FMath::Abs(Axis.X)<.72||FMath::Abs(Axis.Z)>.40||!Car.HasMechanicalModel()||
            !Car.MechanicalParts[0]||!Car.MechanicalParts[0]->GetStaticMesh())return WorldPoint;
        const bool Front=Axis.X>0;
        const FVector Hit=Pose.InverseTransformPosition(WorldPoint);
        const auto Zones=CRDentZones::ForVehicle(Car,*Car.MechanicalParts[0]);
        const FBox& Box=Front?Zones.FrontBumper:Zones.RearBumper;
        const double End=Front?1.:-1.;
        // A sloped bonnet can start a horizontal chassis manifold up to
        // one bumper depth behind the trim. Low wheel hits stay local.
        // The separate cabin collision box ends well behind the trim on a
        // long coupe. Only project a near-horizontal impact on its end face;
        // roof landings, wheel contacts and side swipes remain local.
        bool UpperFace=false;
        if(const auto* Cabin=Car.CabinCollision.Get())
        {
            const FVector Local=Cabin->GetComponentTransform().InverseTransformPosition(WorldPoint);
            const FVector Half=Cabin->GetUnscaledBoxExtent();
            UpperFace=FMath::Abs(Local.X-End*Half.X)<16.&&FMath::Abs(Local.Y)<Half.Y+10.
                &&FMath::Abs(Local.Z)<Half.Z+10.&&End*Hit.X>0.;
        }
        const bool High=UpperFace||Hit.Z>Box.Max.Z+6.;
        const double Depth=High?FMath::Clamp(Box.GetSize().X,18.,32.):5.;
        if(!UpperFace&&(End*(Hit.X-Box.GetCenter().X)<-Box.GetExtent().X-Depth||
           FMath::Abs(Hit.Y-Box.GetCenter().Y)>Box.GetExtent().Y+35.||
           FMath::Abs(Hit.X-Box.GetCenter().X)>Box.GetExtent().X+65.))return WorldPoint;
        FVector Point=Box.GetClosestPointTo(Hit);
        if(High)
        {
            const double Centre=Pose.InverseTransformPosition(Opponent.GetActorLocation()).Y*.5;
            Point.Y=FMath::Lerp(Hit.Y,Centre,.62);
            Point.Z=Box.GetCenter().Z+Box.GetExtent().Z*.22;
        }
        Point.Y=FMath::Clamp(Point.Y,Box.Min.Y+1.,Box.Max.Y-1.);
        Point.X=Box.GetCenter().X+End*Box.GetExtent().X*.84;
        if(Front&&CRDentZones::OnHood(Zones.Hood,Point))
            Point.Z=FMath::Clamp(FMath::Lerp(Zones.Hood.Min.Z,Zones.Hood.Max.Z,.33)-5.,Box.Min.Z,Point.Z);
        return Pose.TransformPosition(Point);
    }

    uint8 PropSurface(const ACRDestructibleProp& Object)
    {
        if(Object.bArenaRubberFence||Object.Kind==ECRPropKind::Tyres)return 1;
        if(Object.Kind==ECRPropKind::Fence||Object.Kind==ECRPropKind::Tree)return 3;
        return Object.Kind==ECRPropKind::OilBarrel?0:2;
    }

    // Both the predictive sweep and the solver callback use the same material
    // response. A grazing blow only loses energy along the contact normal.
    float AfterBreak(float Speed,float NormalSpeed,float Mass,uint8 Material,bool Tree)
    {
        const float V=FMath::Min(Speed,NormalSpeed);
        const float Retained=Material==3?CRSurface::BreakSpeed(V,Mass,Tree):
            V*(Material==1?.88f:Material==0?.91f:.65f);
        return FMath::Sqrt(FMath::Max(0.f,Speed*Speed-V*V+Retained*Retained));
    }

    float FractureDamage(float Closing,uint8 Material,bool Tree)
    {
        const float Load=Material==1?.34f:Material==0?.52f:Material==2?1.5f:Tree?1.f:.46f;
        return FMath::Min(12.f,Closing*.006f)*Load;
    }
}

void ACRVehicle::SetVehicleExtent(const FVector& Full)
{
    if(CRMovingFleet::IsIntegrated(Kind))
    {
        // Collider dimensions follow the new shells, never the detached tyre bounds.
        const bool Low=Kind==ECRVehicleKind::Klin||Kind==ECRVehicleKind::Nitro||Kind==ECRVehicleKind::Tricycle;
        const FVector Belly(Full.X*(Kind==ECRVehicleKind::Ram?.72f:.67f),Full.Y*(Kind==ECRVehicleKind::Tricycle?.65f:.70f),Low?25.f:36.f);
        const FVector Extent=bRigidBodyReady?Belly:Full;
        if(!Collision->GetUnscaledBoxExtent().Equals(Extent,.01f))Collision->SetBoxExtent(Extent);
        if(CabinCollision)
        {
            // Flat car-to-car sides follow the supplied body, including its
            // actual height above the pivot. A fixed +/-40 cm band let cars of
            // different ride heights slide opaque bonnets through each other.
            // Terrain still uses the detailed shell; its sloping nose never
            // becomes a car-to-car ramp.
            const auto Bounds=HasMechanicalModel()?MechanicalParts[0]->GetStaticMesh()->GetBounds():FBoxSphereBounds(FVector::ZeroVector,Full,Full.Size());
            auto Hull=bRigidBodyReady&&Kind!=ECRVehicleKind::Ram
                ?FTransform(FRotator::ZeroRotator,Bounds.Origin,FVector(FMath::Max(80.,Bounds.BoxExtent.X-2),Bounds.BoxExtent.Y+1.,Bounds.BoxExtent.Z))
                :CRMovingFleet::IntegratedHull(Kind);
            if(bRigidBodyReady&&Kind==ECRVehicleKind::Rocket)
            {
                // The van's raised nose could catch only the top corner of
                // a crate and bury it under the chassis. Continue the
                // dynamic contact belt down to the belly, keeping its roof
                // and the independent ground/kerb collision unchanged.
                const double Reach=FMath::Max(0.,Hull.GetLocation().Z-Hull.GetScale3D().Z+Belly.Z);
                const FVector HalfReach(0.,0.,Reach*.5);
                Hull.SetLocation(Hull.GetLocation()-HalfReach);
                Hull.SetScale3D(Hull.GetScale3D()+HalfReach);
            }
            if(!CabinCollision->GetRelativeLocation().Equals(Hull.GetLocation(),.01f))CabinCollision->SetRelativeLocation(Hull.GetLocation());
            if(!CabinCollision->GetUnscaledBoxExtent().Equals(Hull.GetScale3D(),.01f))CabinCollision->SetBoxExtent(Hull.GetScale3D());
        }
        return;
    }
    FVector E=bRigidBodyReady?FVector(Full.X*(Kind==ECRVehicleKind::Ram?.72f:.88f),Full.Y*.92f,Kind==ECRVehicleKind::Tricycle?21:27):Full;
    if(bRigidBodyReady&&(Kind==ECRVehicleKind::Klin||Kind==ECRVehicleKind::Tricycle||Kind==ECRVehicleKind::Armored||Kind==ECRVehicleKind::Muscle)&&HasMechanicalModel())
    {
        const auto Bounds=MechanicalParts[0]->GetStaticMesh()->GetBounds();
        // The hull must still support the visible underside when suspension is
        // fully compressed or the vehicle is wrecked.
        E.Z=FMath::Max(E.Z,float(-(Bounds.Origin.Z-Bounds.BoxExtent.Z)));
        E.Y=FMath::Min(E.Y,float(Bounds.BoxExtent.Y)*.9f);
        // Keep the low belly between the axles, not under the overhanging nose.
        E.X=Full.X*(Kind==ECRVehicleKind::Muscle?.46f:Kind==ECRVehicleKind::Armored?.38f:Kind==ECRVehicleKind::Tricycle?.45f:.60f);
    }
    if(!Collision->GetUnscaledBoxExtent().Equals(E,.01f))Collision->SetBoxExtent(E);
    const FVector Cabin(Full.X*(Kind==ECRVehicleKind::Muscle?.96:Kind==ECRVehicleKind::Armored?.95:(Kind==ECRVehicleKind::Klin||Kind==ECRVehicleKind::Tricycle)?.88:.53),Full.Y*.77,Kind==ECRVehicleKind::Muscle?47:Kind==ECRVehicleKind::Armored?67:Kind==ECRVehicleKind::Tricycle?22:Kind==ECRVehicleKind::Klin?30:Kind==ECRVehicleKind::Bike?32:65);
    if(CabinCollision)CabinCollision->SetRelativeLocation(FVector(Kind==ECRVehicleKind::Tricycle?-20:0,0,Kind==ECRVehicleKind::Muscle?35:Kind==ECRVehicleKind::Armored?55:Kind==ECRVehicleKind::Tricycle?18:Kind==ECRVehicleKind::Klin?30:Kind==ECRVehicleKind::Bike?58:88));
    if(CabinCollision&&!CabinCollision->GetUnscaledBoxExtent().Equals(Cabin,.01f))CabinCollision->SetBoxExtent(Cabin);
}
void ACRVehicle::EnableRigidBody()
{
    // The trike has heavy wheels far outside its narrow shell. Its virtual
    // suspension carries their mass; include their pitch/yaw inertia as well.
    // A spawn or reset can put two hulls in initial overlap. Allow Chaos to
    // separate them without converting the full correction to launch speed.
    Collision->BodyInstance.SetMaxDepenetrationVelocity(250.f);
    Collision->BodyInstance.InertiaTensorScale=Kind==ECRVehicleKind::Tricycle?FVector(1.8f):Kind==ECRVehicleKind::Klin?FVector(1.2f):FVector::OneVector;
    if(CRMovingFleet::IsIntegrated(Kind)&&HasMechanicalModel()&&MechanicalParts[0]->GetStaticMesh()->GetBodySetup()->AggGeom.ConvexElems.Num()>0)
    {
        // The narrow suspension belly alone left the visible nose and flanks
        // without contact. Weld a convex shell measured from this exact model.
        const FName Tag(TEXT("CR_FleetShellCollision"));
        auto* Shell=FindComponentByTag<UStaticMeshComponent>(Tag);
        const bool Create=Shell==nullptr;
        if(Create)
        {
            Shell=NewObject<UStaticMeshComponent>(this,NAME_None,RF_Transient);
            Shell->ComponentTags.Add(Tag);Shell->SetupAttachment(Collision);
            Shell->SetVisibility(false);Shell->SetHiddenInGame(true);Shell->SetReceivesDecals(false);
            Shell->SetCanEverAffectNavigation(false);Shell->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Shell->RegisterComponent();
        }
        UStaticMesh* Mesh=MechanicalParts[0]->GetStaticMesh();
        const bool Rebuild=Create||Shell->GetStaticMesh()!=Mesh;
        if(Rebuild)
        {
            Shell->UnWeldFromParent();Shell->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Shell->SetStaticMesh(Mesh);Shell->SetRelativeTransform(FTransform::Identity);
        }
        CabinCollision->UnWeldFromParent();CabinCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        const FVector Full=CRMovingFleet::Find(Kind)->Extent;
        bRigidBodyReady=true;SetVehicleExtent(Full);
        auto* Material=Collision->BodyInstance.GetSimplePhysicalMaterial();
        if(!Material||!Material->IsIn(this))Material=NewObject<UPhysicalMaterial>(this);
        Material->Friction=.14f;Material->Restitution=.025f;
        Material->bOverrideFrictionCombineMode=true;Material->FrictionCombineMode=EFrictionCombineMode::Min;
        Material->bOverrideRestitutionCombineMode=true;Material->RestitutionCombineMode=EFrictionCombineMode::Min;
        for(UPrimitiveComponent* Part:{static_cast<UPrimitiveComponent*>(Collision.Get()),static_cast<UPrimitiveComponent*>(Shell),static_cast<UPrimitiveComponent*>(CabinCollision.Get())})
        {
            // The dozer already has a vertical blade; its original convex hull
            // provides the contact face without an extra welded box.
            if(Part==CabinCollision.Get()&&Kind==ECRVehicleKind::Ram)continue;
            Part->SetCollisionObjectType(ECC_PhysicsBody);Part->SetCollisionResponseToAllChannels(ECR_Block);
            Part->SetCollisionResponseToChannel(ECC_Camera,ECR_Ignore);Part->SetUseCCD(true);
            Part->SetNotifyRigidBodyCollision(true);Part->OnComponentHit.AddUniqueDynamic(this,&ACRVehicle::PhysicsHit);
            Part->SetPhysMaterialOverride(Material);Part->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        }
        CabinCollision->SetCollisionResponseToAllChannels(ECR_Ignore);
        CabinCollision->SetCollisionResponseToChannel(ECC_PhysicsBody,ECR_Block);
        // Against other physics bodies the low belt carries the contact.
        // The sloping mesh hull otherwise adds a second collision normal
        // that lifts a neighbour onto the bonnet in a tight pile-up.
        if(Kind!=ECRVehicleKind::Ram)
            Shell->SetCollisionResponseToChannel(ECC_PhysicsBody,ECR_Ignore);
        const float Mass=CRDriveProfiles::Get(Kind).Mass;
        Shell->BodyInstance.SetMassOverride(Mass*.14f,true);
        // This belt represents material already included in the shell mass.
        // A minimal mass avoids moving the COM/inertia when adding contact shapes.
        CabinCollision->BodyInstance.SetMassOverride(.001f,true);
        if(!Collision->IsSimulatingPhysics())Collision->SetSimulatePhysics(true);
        if(Rebuild||!Shell->IsWelded())Shell->WeldTo(Collision);
        if(Kind!=ECRVehicleKind::Ram)CabinCollision->WeldTo(Collision);
        Collision->SetMassOverrideInKg(NAME_None,Mass*.86f,true);
        Collision->SetCenterOfMass(FVector(Kind==ECRVehicleKind::Muscle?4.f:Kind==ECRVehicleKind::Armored?-9.6f:Kind==ECRVehicleKind::Tricycle?5.72f:0,0,CRTyreDynamics::COMOffset(Kind)));
        Collision->SetLinearDamping(.12f);Collision->SetAngularDamping(.9f);Collision->SetPhysicsMaxAngularVelocityInDegrees(240);
        NetUpdateFrequency=60;MinNetUpdateFrequency=30;VisualRoot->SetRelativeTransform(FTransform::Identity);
        return;
    }
    if(auto* Shell=FindComponentByTag<UStaticMeshComponent>(TEXT("CR_FleetShellCollision"))){Shell->UnWeldFromParent();Shell->DestroyComponent();}
    // Chaos sums each welded shape group. Reserve part of the declared mass
    // for the cabin instead of adding its automatically computed mass on top.
    CabinCollision->BodyInstance.SetMassOverride(CRDriveProfiles::Get(Kind).Mass*.14f,true);
    if(bRigidBodyReady){
        if(auto* Material=Collision->BodyInstance.GetSimplePhysicalMaterial())
        {
            Material->Restitution=.01f;Material->Friction=.14f;Material->bOverrideFrictionCombineMode=true;Material->FrictionCombineMode=EFrictionCombineMode::Min;
    Material->bOverrideRestitutionCombineMode=true;
    Material->RestitutionCombineMode=EFrictionCombineMode::Min;
            Collision->SetPhysMaterialOverride(Material);CabinCollision->SetPhysMaterialOverride(Material);
        }
        Collision->SetMassOverrideInKg(NAME_None,CRDriveProfiles::Get(Kind).Mass*.86f,true);Collision->SetCenterOfMass(FVector(Kind==ECRVehicleKind::Muscle?4.f:Kind==ECRVehicleKind::Armored?-9.6f:Kind==ECRVehicleKind::Tricycle?5.72f:0,0,CRTyreDynamics::COMOffset(Kind)));return;}
    const FVector Full=Collision->GetUnscaledBoxExtent();bRigidBodyReady=true;SetVehicleExtent(Full);
    Collision->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Collision->SetCollisionObjectType(ECC_PhysicsBody);Collision->SetUseCCD(true);
    Collision->SetNotifyRigidBodyCollision(true);Collision->OnComponentHit.AddDynamic(this,&ACRVehicle::PhysicsHit);
    CabinCollision->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    CabinCollision->SetCollisionObjectType(ECC_PhysicsBody);
    CabinCollision->SetNotifyRigidBodyCollision(true);CabinCollision->OnComponentHit.AddDynamic(this,&ACRVehicle::PhysicsHit);
    auto* Material=NewObject<UPhysicalMaterial>(this);Material->Friction=.25f;Material->Restitution=.01f;Material->Friction=.14f;Material->bOverrideFrictionCombineMode=true;Material->FrictionCombineMode=EFrictionCombineMode::Min;
    Material->bOverrideRestitutionCombineMode=true;
    Material->RestitutionCombineMode=EFrictionCombineMode::Min;
    Collision->SetPhysMaterialOverride(Material);CabinCollision->SetPhysMaterialOverride(Material);
    Collision->SetSimulatePhysics(true);CabinCollision->WeldTo(Collision);
    Collision->SetMassOverrideInKg(NAME_None,CRDriveProfiles::Get(Kind).Mass*.86f,true);
    Collision->SetCenterOfMass(FVector(Kind==ECRVehicleKind::Muscle?4.f:Kind==ECRVehicleKind::Armored?-9.6f:Kind==ECRVehicleKind::Tricycle?5.72f:0,0,CRTyreDynamics::COMOffset(Kind)));Collision->SetLinearDamping(.12f);Collision->SetAngularDamping(.9f);
    Collision->SetPhysicsMaxAngularVelocityInDegrees(240);NetUpdateFrequency=60;MinNetUpdateFrequency=30;
    VisualRoot->SetRelativeTransform(FTransform::Identity);
}
FVector ACRVehicle::PhysicsContact(int32 Wheel) const
{
    if(Kind==ECRVehicleKind::Hover)return FVector(Wheel/2?-135:135,Wheel%2?105:-105,-WheelBottom());
    if(HasMechanicalModel())return MechanicalContact(Wheel);
    if(HasJumpKartModel())return JumpKartWheelContact(Wheel);
    if(HasImportedVehicleModel())return ImportedVehicleContact(Wheel);
    if(Kind==ECRVehicleKind::Bike)return FVector(Wheel?-125:125,0,-WheelBottom());
    return FVector(Wheel/2?-135:135,Wheel%2?115:-115,-WheelBottom());
}
void ACRVehicle::SetDriveInput(float Throttle,float Steering)
{
    if(!FMath::IsFinite(Throttle)||!FMath::IsFinite(Steering))return;
    ThrottleInput=FMath::Clamp(Throttle,-1.f,1.f);SteeringInput=FMath::Clamp(Steering,-1.f,1.f);LastDriveInput=GetWorld()->GetTimeSeconds();
}
void ACRVehicle::DriveToward(const FVector& Direction)
{
    if(Direction.IsNearlyZero()){SetDriveInput(0,0);return;}
    const FVector Goal=GetActorQuat().UnrotateVector(Direction.GetSafeNormal2D());
    const float Angle=FMath::Atan2(Goal.Y,Goal.X);
    const bool Reverse=FMath::Abs(Angle)>2.2f;
    const float SteerAngle=Reverse?-FMath::Atan2(-Goal.Y,-Goal.X):Angle;
    SetDriveInput(Reverse?-.65f:FMath::Clamp(1.f-FMath::Abs(Angle)*.3f,.4f,1.f),FMath::Clamp(SteerAngle*1.5f,-1.f,1.f));
}
void ACRVehicle::PhysicsDrive(float Delta)
{
    if(!bRigidBodyReady||!Collision->IsSimulatingPhysics())return;
    const auto* State=GetWorld()->GetGameState<ACRGameState>();
    if(State&&(State->bLobby||State->IsStarting()))
    {
        if(Collision->IsGravityEnabled())
        {
            Collision->SetEnableGravity(false);
            Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
            Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
            Collision->PutRigidBodyToSleep();
        }
        return;
    }
    if(RestoreToArenaIfNeeded(Delta))return;
    // A car that has never been driven is parked, even on a bank. Leaving a
    // driven car keeps its momentum; impacts and abilities release this brake.
    bool LostSupport=false;
    if(!Driver&&!bCoasting&&Health>0&&GetWorld()->GetTimeSeconds()>=NextParkingSupportCheck)
    {
        // Parking can hold a car on a bank, but cannot suspend it above a hole,
        // a removed platform or a loose prop. Recheck sleeping cars at 10 Hz.
        NextParkingSupportCheck=GetWorld()->GetTimeSeconds()+.1f;
        FCollisionQueryParams ParkingQuery(SCENE_QUERY_STAT(ParkingSupport),false,this);
        const FVector Up=GetActorUpVector();uint8 Supported=0;bool Front=false,Rear=false;
        const float Reach=38.f*FMath::Max(.01f,FMath::Abs(GetActorScale3D().Z));
        for(int i=0;i<WheelCount();++i)
        {
            if(Kind!=ECRVehicleKind::Hover&&(HasJumpKartModel()?(DetachedModules&(1u<<(i+2)))!=0:IsMechanicalWheelMissing(i)))continue;
            const FVector Local=PhysicsContact(i),Foot=GetActorTransform().TransformPosition(Local);FHitResult Ground;
            if(GetWorld()->LineTraceSingleByObjectType(Ground,Foot+Up*12,Foot-Up*Reach,FCollisionObjectQueryParams(ECC_WorldStatic),ParkingQuery)&&FVector::DotProduct(Ground.ImpactNormal,Up)>.65f)
            {++Supported;Front|=Local.X>0;Rear|=Local.X<0;}
        }
        GroundedWheels=Supported;LostSupport=Supported<2||!Front||!Rear;
    }
    const bool Disturbed=LostSupport||GetActorUpVector().Z<.75f||Collision->GetPhysicsLinearVelocity().SizeSquared()>FMath::Square(8.f)||Collision->GetPhysicsAngularVelocityInRadians().SizeSquared()>.0025f;
    if(!Driver&&!bCoasting&&Disturbed)
    {bCoasting=true;Collision->WakeAllRigidBodies();if(HasAuthority())ForceNetUpdate();}
    const bool Parked=!Driver&&!bCoasting&&Health>0;
    const bool ParkingWasActive=!Collision->IsGravityEnabled();
    if(ParkingWasActive!=Parked)Collision->SetEnableGravity(!Parked);
    if(Parked)
    {
        // Sleep only when initially applying parking. Re-sleeping every frame
        // discards queued Chaos impulses before their velocity can be observed.
        if(!ParkingWasActive)Collision->PutRigidBodyToSleep();
        LastPhysicsVelocity=FVector::ZeroVector;UpdateTransmission(Delta,0,false);return;
    }
    const bool Shielded=(State?State->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds())<ShieldUntil;
    const bool Oily=State&&State->GetServerWorldTimeSeconds()<OilUntil&&!Shielded;
    const float OilFilm=Oily?FMath::SmoothStep(0.f,.8f,float(OilUntil-State->GetServerWorldTimeSeconds())):0.f;
    const bool Control=Driver&&(Health>0||IsCritical())&&State&&!State->bOver&&!State->bWaitingForHost;
    if(HasAuthority()&&(!Control||GetWorld()->GetTimeSeconds()-LastDriveInput>.65f)){ThrottleInput=0;SteeringInput=0;bHandbrake=false;}
    // Let an impact slide/rotate the car briefly, then restore tyre control smoothly.
    const auto& Handling=CRDriveProfiles::Handling(Kind);
    const float Recovery=Shielded?1.f:1.f-FMath::Clamp((ImpactRecoveryUntil-GetWorld()->GetTimeSeconds())/Handling.Recovery,0.f,1.f);
    const float Mass=Collision->GetMass(),Gravity=FMath::Max(1.f,FMath::Abs(GetWorld()->GetGravityZ()));
    const float ExtraStep=FMath::Clamp(Delta-1.f/120,0.f,.1f);
    const bool StiffPickup=Kind==ECRVehicleKind::Tesak||Kind==ECRVehicleKind::Poloz;
    const bool NeedsContactInertia=ExtraStep>0||StiffPickup;
    const FVector CentreOfMass=Collision->GetCenterOfMass();
    const FVector Inertia=NeedsContactInertia?Collision->GetInertiaTensor().ComponentMax(FVector(1)):FVector::OneVector;
    const FQuat MassRotation=GetActorQuat()*(NeedsContactInertia?Collision->BodyInstance.GetMassSpaceLocal().GetRotation():FQuat::Identity);
    const FVector Up=GetActorUpVector(),Forward=GetActorForwardVector();
    const FVector Velocity=Collision->GetPhysicsLinearVelocity();LastPhysicsVelocity=Velocity;LastPhysicsSpin=Collision->GetPhysicsAngularVelocityInRadians();
    // Let a side impact finish naturally. Restore the road cap only once
    // spin has already fallen below it. Never set angular velocity here.
    if(Collision->BodyInstance.MaxAngularVelocity>439.f&&Recovery>=1.f&&
        LastPhysicsSpin.SizeSquared()<FMath::Square(FMath::DegreesToRadians(235.)))
        Collision->SetPhysicsMaxAngularVelocityInDegrees(240.f);
    if(HasAuthority()&&!PairImpactCooldowns.IsEmpty())
    {
        // A rolling pair can separate and meet again before the heavy-hit
        // cooldown expires. Only retire that receipt between solver steps
        // after a real gap. Welded callbacks in one step remain one blow.
        const float Stamp=GetWorld()->GetTimeSeconds();
        for(auto It=PairImpactCooldowns.CreateIterator();It;++It)
        {
            ACRVehicle* Across=It.Key().Get();
            if(!Across||It.Value()<=Stamp){It.RemoveCurrent();continue;}
            if(Up.Z>.55&&Across->GetActorUpVector().Z>.55)continue;
            if(!Collision->BodyInstance.GetBodyBounds().ExpandBy(25.).Intersect(Across->Collision->BodyInstance.GetBodyBounds()))
            {
                Across->PairImpactCooldowns.Remove(this);
                It.RemoveCurrent();
            }
        }
    }
    const float SpeedForward=FVector::DotProduct(Velocity,Forward);
    const float SpeedSide=FVector::DotProduct(Velocity,GetActorRightVector());
    // A sliding, unoccupied car has no steering correction. Let its tyres
    // recover progressively instead of arresting a sideways shunt at once.
    const float Skid=!Driver&&bCoasting&&Recovery<1.f?
        FMath::SmoothStep(260.f,1000.f,FMath::Abs(SpeedSide)):0.f;
    const float ImpactGrip=FMath::Lerp(FMath::Lerp(.72f,.52f,Skid),1.f,Recovery);
    const bool EngineOff=IsEngineDisabled()||IsCritical();
    UpdateTransmission(Delta,SpeedForward,Control&&!EngineOff);
    const auto& Engine=CRDriveProfiles::Engine(Kind);
    const bool OppositeGear=Control&&ThrottleInput*CurrentGear<0.f&&FMath::Abs(ThrottleInput)>.05f;
    const float RequestedThrottle=Control&&!EngineOff?ThrottleInput:0.f;
    const auto Tune=CRDriveCharacter::For(Kind);
    const float PedalRate=Engine.ThrottleRate*(RequestedThrottle>0.f&&CurrentGear>=0?Tune.Spool:1.f);
    CRChassisResponse::Pedals(DriveThrottle,ServicePressure,RequestedThrottle,OppositeGear&&!EngineOff,
        PedalRate,FMath::Abs(SpeedForward),Delta,bOnFoundryGrid);
    // CharacterMovement may consume the contact before Chaos emits a hit event.
    // Sweep the actual chassis over this frame's travel so fast and coasting cars still hit pedestrians.
    if(!IsPhasing()&&HasAuthority()&&Velocity.SizeSquared2D()>FMath::Square(220.f))
    {
        TArray<FHitResult> Hits;FCollisionQueryParams People(SCENE_QUERY_STAT(CarPedestrians),false,this);if(Driver)People.AddIgnoredActor(Driver);
        GetWorld()->SweepMultiByObjectType(Hits,GetActorLocation(),GetActorLocation()+Velocity*Delta,GetActorQuat(),FCollisionObjectQueryParams(ECC_Pawn),FCollisionShape::MakeBox(Collision->GetScaledBoxExtent()+FVector(10,10,25)),People);
        for(const FHitResult& H:Hits)if(auto* Person=Cast<ACRDriver>(H.GetActor());Person&&!Person->Vehicle)Person->ReceiveCarImpact(this,H.ImpactPoint);
    }
    // Fracture wood just before this frame's chassis contact. Otherwise Chaos
    // first solves it as an immovable wall and removes almost all momentum.
    if(!IsPhasing()&&HasAuthority()&&State&&!State->bLobby&&!State->bOver&&!State->bWaitingForHost&&Velocity.SizeSquared2D()>FMath::Square(300.f))
    {
        TArray<FHitResult> Hits;FCollisionQueryParams Query(SCENE_QUERY_STAT(FractureAhead),false,this);if(Driver)Query.AddIgnoredActor(Driver);
        const FVector Travel=Velocity*FMath::Min(Delta,.05f);
        FVector BreakExtent=Collision->GetScaledBoxExtent();
        // Integrated cars weld a separate convex nose/body to the narrow belly.
        // Its real bounds must be included before Chaos contacts the wooden rail.
        if(HasMechanicalModel()&&MechanicalParts.Num()>0&&MechanicalParts[0]->GetStaticMesh())
        {
            const auto Bounds=MechanicalParts[0]->GetStaticMesh()->GetBounds();
            BreakExtent=BreakExtent.ComponentMax((Bounds.Origin.GetAbs()+Bounds.BoxExtent)*GetActorScale3D().GetAbs());
        }
        // A wheel is much narrower across the axle than its rolling radius.
        // Avoid striking the neighbouring rail with an imaginary wide tyre.
        if(const auto* Model=HasMechanicalModel()?CRMovingFleet::Find(Kind):nullptr)
            for(int I=0;I<Model->Count;++I)if(Model->Parts[I].Type==2&&!(DetachedMechanical&(1u<<I)))
            {
                const auto& Part=Model->Parts[I];const FVector S=GetActorScale3D().GetAbs();
                const UStaticMesh* Tyre=MechanicalParts.IsValidIndex(I)&&MechanicalParts[I]?MechanicalParts[I]->GetStaticMesh():nullptr;
                const double Width=Tyre?Tyre->GetBounds().BoxExtent.Y:Part.Radius*.5;
                BreakExtent.X=FMath::Max(BreakExtent.X,(FMath::Abs(Part.Offset.X)+Part.Radius)*S.X);
                BreakExtent.Y=FMath::Max(BreakExtent.Y,(FMath::Abs(Part.Offset.Y)+Width)*S.Y);
                BreakExtent.Z=FMath::Max(BreakExtent.Z,(FMath::Abs(Part.Offset.Z)+Part.Radius)*S.Z);
            }
        GetWorld()->SweepMultiByObjectType(Hits,GetActorLocation(),GetActorLocation()+Travel,GetActorQuat(),FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionShape::MakeBox(BreakExtent),Query);
        float Speed=Velocity.Size2D();const float Before=Speed;TSet<AActor*> Broken;
        for(const auto& H:Hits)if(auto* Prop=Cast<ACRDestructibleProp>(H.GetActor());Prop&&!Broken.Contains(Prop)&&!H.bStartPenetrating&&H.ImpactNormal.Z<.55f&&PropSurface(*Prop)!=2)
        {
            const float Closing=FMath::Max(0.f,float(FVector::DotProduct(Velocity,-H.ImpactNormal)));
            if(Prop->ReceiveImpact(Closing,H.ImpactPoint,this))
            {
                const uint8 Material=PropSurface(*Prop);
                const bool Tree=Prop->Kind==ECRPropKind::Tree;
                Broken.Add(Prop);Speed=AfterBreak(Speed,Closing,Mass,Material,Tree);
                Damage(FractureDamage(Closing,Material,Tree),H.ImpactPoint,true,Material);
                if(bBombShattered)return;
            }
        }
        if(Speed<Before)Collision->AddImpulse(Velocity.GetSafeNormal2D()*(Speed-Before)*Mass);
    }
    const bool Compact=Kind==ECRVehicleKind::Klin||Kind==ECRVehicleKind::Tricycle||Kind==ECRVehicleKind::Armored||Kind==ECRVehicleKind::Muscle;
    const bool Integrated=CRMovingFleet::IsIntegrated(Kind);
    const float Droop=Integrated?(Kind==ECRVehicleKind::Jumper?24.f:14.f):(Compact?14.f:22.f);
    const float Bump=Integrated?(Kind==ECRVehicleKind::Jumper?22.f:12.f):(Compact?12.f:28.f);
    const auto SmoothTravel=[&](float Current,float Target){return FMath::Lerp(Current,Target,1.f-FMath::Exp(-14.f*Delta));};
    const float SuspensionScale=FMath::Max(.01f,FMath::Abs(GetActorScale3D().Z));
    const int32 Count=WheelCount();
    const int32 SupportingCount=FMath::Max(1,Count-MissingMechanicalWheels());
    float Front=-FLT_MAX,Rear=FLT_MAX;
    for(int32 i=0;i<Count;++i){const float X=PhysicsContact(i).X;Front=FMath::Max(Front,X);Rear=FMath::Min(Rear,X);}
    const float Wheelbase=FMath::Max(180.f,Front-Rear);
    // Tyre positions/Ackermann use model space; speed and yaw use world space.
    // Mixing them oversteers enlarged vehicles (notably the 1.5x tricycle).
    const float WorldWheelbase=Wheelbase*FMath::Max(.01f,float(FMath::Abs(GetActorScale3D().X)));
    // Limit cornering acceleration at speed rather than allowing a full-lock tyre to trip the chassis.
    const auto& DriveProfile=CRDriveProfiles::Get(Kind);
    const auto Circuit=bOnFoundryGrid?CRFoundryBalance::Tune(int32(Kind)):CRFoundryBalance::FCharacter{0,1,1,1,1};
    auto TyreSetup=CRTyreDynamics::Setup(Kind);
    if(Tune.Front>=0.f)TyreSetup.FrontDrive=Tune.Front;
    const float RoadSpeed=FMath::Abs(SpeedForward);
    // Boost augments positive torque at driven contact patches. The engine
    // stays in its current gear and lifting the accelerator still coasts.
    const float BaseCeiling=Speed();
    const float BoostTime=Driver?Driver->BoostUntil-Driver->Time():0.f;
    const float BoostEnvelope=FMath::SmoothStep(0.f,.44f,BoostTime);
    const float Spool=bOnFoundryGrid?FMath::SmoothStep(0.f,.095f,3.8f-BoostTime):1.f;
    const float BoostPower=BoostEnvelope*Spool*(CurrentGear>0&&!bHandbrake&&ThrottleInput>.05f?1.f:0.f);
    // Short gears favour launch, longer ratios keep more reserve for passing.
    const float TopEnd=FMath::SmoothStep(140.f,151.f,Circuit.Top);
    const float PullBlend=FMath::SmoothStep(1100.f,3100.f,RoadSpeed);
    const float DriveGain=bOnFoundryGrid&&CurrentGear>0?
        FMath::Lerp(1.13f-.06f*TopEnd,1.055f+.105f*TopEnd,PullBlend):1.f;
    const float BoostGain=1.f+BoostPower*(bOnFoundryGrid?
        FMath::Lerp(.40f,.69f+.14f*TopEnd,FMath::SmoothStep(170.f,1590.f,RoadSpeed)):
        FMath::Lerp(.16f,.49f,FMath::SmoothStep(360.f,2450.f,RoadSpeed)));
    const float WheelCeiling=BaseCeiling*(1.f+(bOnFoundryGrid?.40f:.65f)*BoostEnvelope);
    const float MidDrive=CurrentGear>0?CRDriveCharacter::TorqueScale(Tune,RoadSpeed,Speed(),float(Forward.Z)):1.f;
    const float RoadBlend=FMath::SmoothStep(340.f,1550.f,RoadSpeed);
    // Reserve lateral grip for the cross-bank load. The narrow Barracuda
    // needs it throughout the turn. On the quick-rack Vector only taper
    // the last part of the steering range, before a crest unloads the
    // inside wheels. This limits requested curvature, never chassis spin.
    const float BankReserve=Kind==ECRVehicleKind::Barracuda?.23f:
        Kind==ECRVehicleKind::Vector?.13f*FMath::SmoothStep(.60f,1.f,FMath::Abs(SteeringInput)):0.f;
    const float CrossSlope=BankReserve>0.f?
        FMath::SmoothStep(.08f,.33f,float(FMath::Abs(GetActorRightVector().Z))):0.f;
    const float TurnBudget=FMath::Lerp(1.f,Tune.Arc*(1.f-BankReserve*CrossSlope),RoadBlend);
    const float Agility=DriveProfile.Agility;
    float FrontWidth=0,RearWidth=0,ContactZ=0;
    for(int J=0;J<Count;++J){const FVector P=PhysicsContact(J);if(P.X>0)FrontWidth=FMath::Max(FrontWidth,float(FMath::Abs(P.Y)));else RearWidth=FMath::Max(RearWidth,float(FMath::Abs(P.Y)));ContactZ+=P.Z/Count;}
    const FVector LocalCOM=GetActorTransform().InverseTransformPosition(CentreOfMass);
    const float FrontWeight=FMath::Clamp((float(LocalCOM.X)-Rear)/Wheelbase,.25f,.75f);
    const float SupportWidth=FMath::Lerp(RearWidth,FrontWidth,FrontWeight);
    const float RolloverLimit=Kind==ECRVehicleKind::Bike?1.2f:FMath::Clamp(.90f*SupportWidth/FMath::Max(25.f,float(LocalCOM.Z)-ContactZ),.28f,1.50f);
    const float SurfaceGrip=LoadedRoadGrip>0.f?LoadedRoadGrip:CRGameplay::SurfaceResponse(GetWorld(),Kind,CRSurface::EType(DrivingSurface)).Grip;
    // The enlarged Mirage sustains a wider arc under power. Leave parking
    // lock unchanged while keeping the rack within the road tyre budget.
    const bool WideArc=Kind==ECRVehicleKind::Muscle||Kind==ECRVehicleKind::MirageCar;
    const float CornerAuthority=Kind==ECRVehicleKind::Hover?.72f:Kind==ECRVehicleKind::Klin?.94f:WideArc?.90f:Kind==ECRVehicleKind::Rocket?.95f:1.f;
    // At road speed a laden truck or heavy coupe takes a wider arc. Blend
    // out at walking speed so drivers can still manoeuvre out of contact.
    const float Laden=FMath::SmoothStep(1150.f,1500.f,DriveProfile.Mass)
        *FMath::SmoothStep(250.f,1050.f,FMath::Abs(SpeedForward));
    const float HandbrakeTurn=bHandbrake&&Control
        ?FMath::Abs(SteeringInput)*FMath::SmoothStep(180.f,700.f,FMath::Abs(SpeedForward)):0.f;
    // A deliberate handbrake turn lets the rear slide, with a shallower
    // envelope under a tall vehicle. Normal braking keeps full lateral grip.
    const float SlipDegrees=FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(SpeedSide),FMath::Max(200.f,RoadSpeed)));
    const float SlideLimit=FMath::Lerp(4.f,6.8f,FMath::SmoothStep(.82f,1.14f,Agility));
    const bool CanSlide=Control&&Count==4&&GroundedWheels>=3&&SupportingCount==4&&
        Kind!=ECRVehicleKind::Ram&&Kind!=ECRVehicleKind::Hover&&Up.Z>.83f&&!Oily&&!EngineOff;
    const float Slide=CanSlide&&bHandbrake?Recovery*FMath::SmoothStep(.16f,.74f,FMath::Abs(SteeringInput))*
        FMath::SmoothStep(660.f,1370.f,SpeedForward)*(1.f-FMath::SmoothStep(SlideLimit*.65f,SlideLimit*1.35f,SlipDegrees)):0.f;
    const float RoadTurn=bOnFoundryGrid?1.f+RoadBlend*(.09f+.07f*(1.f-TopEnd)):1.f;
    const float LateralLimit=Circuit.Tyre*CornerAuthority*TurnBudget*(1.f-(bOnFoundryGrid?.07f:.14f)*Laden)*Gravity*
        FMath::Min3(1.36f*Agility*RoadTurn,RolloverLimit*RoadTurn,SurfaceGrip);
    // Parking lock is distinct from the safe cornering limit at speed. Long,
    // heavy chassis can manoeuvre without giving them sports-car lateral grip.
    // Virazh: a 16-degree rack angle leaves the inner front wheel within its 18-degree arch clearance.
    const float ParkingLock=(Kind==ECRVehicleKind::Virazh||Kind==ECRVehicleKind::Forsazh)?16.f:(Kind==ECRVehicleKind::Tesak||Kind==ECRVehicleKind::Poloz||Kind==ECRVehicleKind::Baklan)?25.f:FMath::Clamp(34.f*Agility+5.f,32.f,42.f);
    // A sliding chassis still carries its lateral kinetic energy. Using only
    // its forward projection widens the rack as sideslip grows and feeds the
    // slide. Limit curvature using the complete speed in the chassis plane.
    const float CornerSpeedSquared=SpeedForward*SpeedForward+SpeedSide*SpeedSide;
    const float SteerLimit=FMath::Min(ParkingLock,FMath::RadiansToDegrees(FMath::Atan(LateralLimit*WorldWheelbase/FMath::Max(1.f,CornerSpeedSquared))));
    // Exponential rack response eases into the requested angle instead of
    // crossing the tiny high-speed lock range at a constant rate. A bounded
    // rack speed retains each vehicle's weight at parking speed. Release and
    // direction reversal respond faster, without overshooting the target.
    const float BodyYaw=FVector::DotProduct(Collision->GetPhysicsAngularVelocityInRadians(),Up);
    const bool CatchSlide=Control&&!Oily&&!bHandbrake&&GroundedWheels>=2&&FMath::Abs(SpeedForward)>290.f&&
        SteeringInput*FMath::Sign(SpeedForward)*BodyYaw<-.085f;
    const bool Countersteering=SteeringInput*FrontSteerAngle<-.1f||CatchSlide;
    const bool Returning=FMath::Abs(SteeringInput)<.05f;
    const bool Armored=Kind==ECRVehicleKind::Armored;
    const float RackResponse=Returning?(Armored?2.05f:1.48f):Countersteering?(CatchSlide?1.94f:Armored?1.75f:1.46f):
        CRChassisResponse::EntryRate(RoadSpeed,bOnFoundryGrid);
    const float SpeedBlend=FMath::SmoothStep(900.f,2500.f,FMath::Abs(SpeedForward));
    const float RackTime=Circuit.Rack*FMath::Lerp(Armored?.032f:.034f,Armored?.065f:.078f,SpeedBlend)*(26.f/DriveProfile.SteeringResponse)*(1.f+.21f*Laden);
    // A heavier rack eases into a bend, but must never delay recovery or
    // countersteering. Preserve each vehicle's calibration and parking lock.
    const float TurnIn=(Returning||Countersteering)?FMath::Min(1.f,Tune.Rack):Tune.Rack;
    const float SoftCentre=.04f+Tune.Curve*(.35f+.65f*RoadBlend);
    const float SteerRequest=CRChassisResponse::RackDemand(SteeringInput,SoftCentre,RoadSpeed,bOnFoundryGrid);
    const float SteerTarget=SteerRequest*SteerLimit;
    const float RackStep=CRChassisResponse::RackTravel(SteerTarget-FrontSteerAngle,SteerLimit,
        RoadSpeed,Delta*RackResponse/(RackTime*TurnIn),Returning||Countersteering||
        FMath::Abs(SteerTarget)<FMath::Abs(FrontSteerAngle));
    const float MaxRackStep=TyreSetup.SteeringRate*(Armored?2.05f:2.00f)*RackResponse*Delta/TurnIn;
    FrontSteerAngle+=FMath::Clamp(RackStep,-MaxRackStep,MaxRackStep);
    float BikeContactRollTorque=0;
    float LeftLoad=0.f,RightLoad=0.f;
    double LateralRollTorque=0.;
    bool LoadedSupport=false;
    CRChassisResponse::FRoadContact RoadContact;
    uint8 Contacts=0;FVector SupportNormal=FVector::ZeroVector;float Slip=0;uint8 SurfaceCounts[5]={0,0,0,0,0};
    FCollisionQueryParams Q(SCENE_QUERY_STAT(PhysicalSuspension),false,this);Q.bReturnPhysicalMaterial=true;if(Driver)Q.AddIgnoredActor(Driver);
    FCollisionObjectQueryParams Objects;Objects.AddObjectTypesToQuery(ECC_WorldStatic);Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
    for(int32 i=0;i<Count;++i)
    {
        const bool Missing=HasJumpKartModel()?(DetachedModules&(1u<<(i+2)))!=0:IsMechanicalWheelMissing(i);
        if((Health<=0&&!IsCritical())||(Kind!=ECRVehicleKind::Hover&&Missing)){WheelTravel[i]=-22;continue;}
        const FVector Local=PhysicsContact(i);const FVector Foot=GetActorTransform().TransformPosition(Local);
        FHitResult Hit;
        FVector Probe=Foot;float ProbeRadius=0;
        // Sweep the tyre volume so raised edges and sloping road surfaces are
        // detected before the visible tyre enters them.
        if(HasMechanicalModel()&&(Compact||CRMovingFleet::IsIntegrated(Kind)))
        {
            const auto* M=CRMovingFleet::Find(Kind);int32 Slot=0;
            for(int32 Part=0;Part<M->Count;++Part)if(M->Parts[Part].Type==2&&Slot++==i)
            {
                Probe=GetActorTransform().TransformPosition(M->Parts[Part].Offset);
                ProbeRadius=M->Parts[Part].Radius*FMath::Max(FMath::Abs(GetActorScale3D().X),FMath::Abs(GetActorScale3D().Z));break;
            }
        }
        if(Integrated&&Kind==ECRVehicleKind::Ram)
        {
            // The track has finite-radius end rollers too. A zero-width ray
            // only saw each bump after the track crossed its edge, producing
            // a sharp suspension load step at 30/60 Hz.
            ProbeRadius=35.f*SuspensionScale;Probe=Foot+Up*ProbeRadius;
        }
#if !UE_BUILD_SHIPPING
        FVector TraceQueryStart=FVector::ZeroVector,TraceQueryEnd=FVector::ZeroVector;
        float TraceQueryRadius=0;int32 TraceSupportCalls=0;
#endif
        auto FindSupport=[&](const FVector& Start,const FVector& End,float Radius)
        {
#if !UE_BUILD_SHIPPING
            if(ActorHasTag(TEXT("CR_RampTrace")))
            {TraceQueryStart=Start;TraceQueryEnd=End;TraceQueryRadius=Radius;++TraceSupportCalls;}
#endif
            FCollisionQueryParams Query(Q);
            for(int Retry=0;Retry<24;++Retry)
            {
                const bool Found=Radius>0
                    ?GetWorld()->SweepSingleByObjectType(Hit,Start,End,FQuat::Identity,Objects,FCollisionShape::MakeSphere(Radius),Query)
                    :GetWorld()->LineTraceSingleByObjectType(Hit,Start,End,Objects,Query);
                if(!Found)return false;
                if(const auto* Component=Hit.GetComponent();Component&&Component->ComponentHasTag(TEXT("CR_ArenaBarrier")))
                {
                    // The retaining wall blocks the hull but cannot act as a road for the suspension.
                    Query.AddIgnoredComponent(Component);
                    continue;
                }
                const auto* Actor=Hit.GetActor();
                if(Actor)
                {
                    const auto* Panel=Cast<ACRPanelDebris>(Actor);
                    const auto* Prop=Cast<ACRDestructibleProp>(Actor);
                    // Car hulls and small fragments can block the body. They
                    // cannot bear its weight through the tyre springs.
                    if(Actor->IsA<ACRVehicle>()||Actor->IsA<ACRBombShard>()||(Panel&&!Panel->bStructural)
                        ||(Prop&&(Prop->Kind==ECRPropKind::Tree||Prop->Kind==ECRPropKind::Fence)))
                    {Query.AddIgnoredActor(Actor);continue;}
                }
                if(!IsPhasing()||UCRPhaseEcho::IsSupport(Hit.GetComponent()))return true;
                if(!Hit.GetComponent())return false;
                Query.AddIgnoredComponent(Hit.GetComponent());
            }
            return false;
        };
        auto IsRoadContact=[&](){return !Hit.bStartPenetrating&&Hit.ImpactNormal.Z>=.28f&&FVector::DotProduct(Hit.ImpactNormal,Up)>=.42f;};
        bool Supported=false;
        if(Up.Z>=.15f)
        {
            const float Reach=ProbeRadius>0?(Integrated?Droop:Compact?14.f:38.f)*SuspensionScale:38.f;
            Supported=FindSupport(Probe+Up*60.f,Probe-Up*Reach,ProbeRadius);
            if(Supported&&ProbeRadius>0&&!IsRoadContact())
            {
                // A tyre sweep can begin inside a seam or the edge of a deck.
                // The shorter line starts above the tread and measures road
                // height without converting initial overlap into spring load.
                const float Raise=Bump*SuspensionScale+8.f;
                Supported=FindSupport(Foot+Up*Raise,Foot-Up*(Droop*SuspensionScale),0.f);
                if(Supported)Hit.Distance+=60.f-Raise;
            }
        }
#if !UE_BUILD_SHIPPING
        // Opt-in automation tags record the actual suspension query before Chaos.
        if(ActorHasTag(TEXT("CR_RampTrace")))
            UE_LOG(LogTemp,Display,TEXT("RAMP_CONTACT kind=%d global=%llu time=%.6f dt=%.6f wheel=%d x=%.3f z=%.3f vz=%.3f foot_x=%.3f foot_z=%.3f primary_probe_x=%.3f primary_probe_z=%.3f primary_radius=%.3f support_calls=%d line_fallback=%d query_radius=%.3f query_start_x=%.3f query_start_y=%.3f query_start_z=%.3f query_end_x=%.3f query_end_y=%.3f query_end_z=%.3f query_hit=%d accepted=%d penetrating=%d hit_x=%.3f hit_z=%.3f normal_z=%.6f distance=%.3f travel=%.3f actor=%s component=%s"),
                int32(Kind),GFrameCounter,GetWorld()->GetTimeSeconds(),Delta,i,GetActorLocation().X,GetActorLocation().Z,Velocity.Z,Foot.X,Foot.Z,Probe.X,Probe.Z,ProbeRadius,TraceSupportCalls,TraceSupportCalls>1,TraceQueryRadius,TraceQueryStart.X,TraceQueryStart.Y,TraceQueryStart.Z,TraceQueryEnd.X,TraceQueryEnd.Y,TraceQueryEnd.Z,Supported,Supported&&IsRoadContact(),Hit.bStartPenetrating,Hit.ImpactPoint.X,Hit.ImpactPoint.Z,Hit.ImpactNormal.Z,Hit.Distance,WheelTravel[i],*GetNameSafe(Hit.GetActor()),*GetNameSafe(Hit.GetComponent()));
#endif
        if(!Supported||!IsRoadContact())
        {WheelTravel[i]=SmoothTravel(WheelTravel[i],-Droop);continue;}
        ++Contacts;SupportNormal+=Hit.ImpactNormal;
        const float Compression=FMath::Min(60.f-Hit.Distance,(Bump+9.f)*SuspensionScale);
        const float TargetTravel=FMath::Clamp(Compression/SuspensionScale,-Droop,Bump);
        WheelTravel[i]=SmoothTravel(WheelTravel[i],TargetTravel);
        auto* Support=Hit.GetComponent();auto* Rubber=Cast<ACRTrackProp>(Hit.GetActor());
        const FVector SupportVelocity=Support&&Support->IsSimulatingPhysics()?Support->GetPhysicsLinearVelocityAtPoint(Hit.ImpactPoint):FVector::ZeroVector;
        const FVector PointVelocity=Collision->GetPhysicsLinearVelocityAtPoint(Foot)-SupportVelocity;
        const auto Surface=CRSurface::At(Hit);const auto Response=CRGameplay::SurfaceResponse(GetWorld(),Kind,Surface);++SurfaceCounts[Surface];
        // Static axle load follows the actual COM. A lost wheel no longer magically
        // receives extra engine torque or redistributes preload to every other wheel.
        const float COMX=GetActorTransform().InverseTransformPosition(CentreOfMass).X;
        const float FrontShare=FMath::Clamp((COMX-Rear)/Wheelbase,.25f,.75f);
        int AxleCount=0;for(int J=0;J<Count;++J)if((PhysicsContact(J).X>0)==(Local.X>0))++AxleCount;
        const float Share=(Local.X>0?FrontShare:1.f-FrontShare)/FMath::Max(1,AxleCount);
        const float CornerDamage=SuspensionDamage(i);
        // Progressive bump stop keeps the chassis from resting below the
        // available wheel-well travel on banks, without increasing idle bounce.
        const float Spring=Mass*Gravity*Share/(TyreSetup.Sag*SuspensionScale)*(1.f-.12f*CornerDamage);
        const float NormalSpeed=FVector::DotProduct(PointVelocity,Hit.ImpactNormal);
        // The damper's compression valve yields on a sharp landing, while the
        // rebound circuit controls the return stroke. Low-speed body roll
        // still uses the full damping rate and actual contact-patch forces.
        const float BumpValve=FMath::Lerp(1.f,.80f,FMath::SmoothStep(160.f,600.f,-NormalSpeed));
        const bool BrakingPitch=Control&&(bHandbrake||ThrottleInput*SpeedForward<-80.f);
        const float DampingRatio=(NormalSpeed<0?TyreSetup.BumpDamping*BumpValve:TyreSetup.ReboundDamping)
            *(BrakingPitch?1.14f:1.f);
        const float Damper=2*DampingRatio*FMath::Sqrt(Spring*Mass*Share)*(1.f-.32f*CornerDamage);
        const float Overtravel=FMath::Max(0.f,Compression-Bump*SuspensionScale);
        const float StopTravel=FMath::Max(0.f,Compression-Bump*SuspensionScale*.60f);
        const float BumpForce=Spring*(Overtravel*(1.f+Overtravel/(Bump*SuspensionScale))
            +.65f*StopTravel*StopTravel/(Bump*SuspensionScale));
        // Chaos substeps keep the force from this game-frame sample. At low FPS
        // an explicit spring can overshoot and repeatedly unload the tyres.
        // Implicitly integrate the extra sample interval beyond the tuned 120 Hz;
        // preserve the original response at 120+ Hz and the static ride height.
        const FVector Lever=MassRotation.UnrotateVector(FVector::CrossProduct(Foot-CentreOfMass,Hit.ImpactNormal));
        const float PointMass=NeedsContactInertia?1.f/(1.f/Mass+Lever.X*Lever.X/Inertia.X+Lever.Y*Lever.Y/Inertia.Y+Lever.Z*Lever.Z/Inertia.Z):Mass*Share;
        const float CornerMass=FMath::Min(Mass*Share,PointMass);
        // A held contact force feeds back through the whole axle during a long frame.
        // The two short-bed pickups have stiff rebound valves and a light
        // rear axle. Integrate its damper over the full held-force interval;
        // a fixed 5 ms step left a persistent roll oscillation at 120 Hz.
        const float PickupStep=StiffPickup?Delta:0.f;
        const float RawSuspensionStep=FMath::Max(ExtraStep,PickupStep)+FMath::Max(0.f,Delta-1.f/60)*1.75f;
        // The implicit predictor cannot exceed the interval for which this
        // sampled force is held. Larger values softened and under-damped the
        // suspension at low FPS, letting long noses scrape smooth road.
        const float SuspensionStep=FMath::Min(Delta,RawSuspensionStep);
        float SpringCorrection=(Spring*Compression+BumpForce-(Damper+Spring*SuspensionStep)*NormalSpeed)
            /(1.f+(Damper*SuspensionStep+Spring*SuspensionStep*SuspensionStep)/FMath::Max(1.f,CornerMass));
        if(Delta>1.f/60)
        {
            // Keep the calibrated 60 Hz elastic response under sustained tyre
            // moments; retain the actual held-step damping at lower frame rates.
            const float ReferenceStep=StiffPickup?1.f/60:1.f/120;
            const float ReferenceDenom=1.f+(Damper*ReferenceStep+Spring*ReferenceStep*ReferenceStep)/FMath::Max(1.f,CornerMass);
            const float ActualDenom=1.f+(Damper*SuspensionStep+Spring*SuspensionStep*SuspensionStep)/FMath::Max(1.f,CornerMass);
            SpringCorrection=(Spring*Compression+BumpForce)/ReferenceDenom-(Damper+Spring*SuspensionStep)*NormalSpeed/ActualDenom;
        }
        float Load=FMath::Clamp(Mass*Gravity*Share+SpringCorrection,0.f,Mass*Gravity*(Compact?2.2f:3.f)*Share);
        // Unload continuously at full extension: a tyre reaching the end of
        // its droop must not keep pushing the body upward over a crest.
        Load*=1.f-FMath::SmoothStep(Droop*.45f,Droop,-Compression/SuspensionScale);
        if(Rubber)
        {
            Load=FMath::Min(Load,Gravity*FMath::Max(40.f,Rubber->MassKg)*5.f);
            if(Rubber->bRubber&&FMath::Abs(SpeedForward)>200)
            {
                // A loose tyre shifts under one wheel. Apply a small lateral
                // contact force at that wheel, with the opposite reaction on rubber.
                const FVector Right=GetActorRightVector();
                const float Side=FMath::Clamp(float(FVector::DotProduct(Foot-Rubber->GetActorLocation(),Right))/70.f,-1.f,1.f);
                const FVector Scrub=Right*(-Side*FMath::Min(220.f,FMath::Abs(SpeedForward)*.12f)*Mass/SupportingCount);
                Collision->AddForceAtLocation(Scrub,Foot);if(Support&&Support->IsSimulatingPhysics())Support->AddForceAtLocation(-Scrub,Hit.ImpactPoint);
            }
            if(Rubber->bRubber)Rubber->Compress(FMath::Clamp(Load/(Mass*Gravity)*.24f,0.f,.16f),Hit.ImpactNormal);
        }
        if(Support&&Support->IsSimulatingPhysics()&&!Cast<ACRVehicle>(Hit.GetActor())&&!Rubber)
            Load=FMath::Min(Load,Gravity*FMath::Max(1.f,Support->GetMass())*5.f);
        RoadContact.Add(Load,Response.Grip,Response.SideGrip);
        LoadedSupport|=Load>Mass*Gravity*Share*.02f;
        if(Local.Y<0.)LeftLoad+=Load;
        else if(Local.Y>0.)RightLoad+=Load;
        FVector Patch=Hit.ImpactPoint;
        if(Kind==ECRVehicleKind::Tricycle&&Local.X<0&&Load>1.f)
        {
            // The wide rear tyre supports roll over a finite tread patch, not a
            // zero-width ball. Spring/damper pressure shifts within its real width.
            float HalfWidth=0;const auto* M=CRMovingFleet::Find(Kind);int Slot=0;
            for(int Part=0;Part<M->Count;++Part)if(M->Parts[Part].Type==2&&Slot++==i)
                HalfWidth=MechanicalParts[Part]->GetStaticMesh()->GetBounds().BoxExtent.Y*.8f*SuspensionScale;
            const FVector Axle=GetActorRightVector();
            const float Camber=FVector::DotProduct(Axle,Hit.ImpactNormal);
            const float RollSpeed=FVector::DotProduct(Collision->GetPhysicsAngularVelocityInRadians(),Forward);
            const float Shift=FMath::Clamp(-(Spring*Camber+Damper*.5f*RollSpeed)*HalfWidth*HalfWidth/Load,-HalfWidth,HalfWidth);
            Patch+=FVector::VectorPlaneProject(Axle,Hit.ImpactNormal).GetSafeNormal()*Shift;
        }
        Collision->AddForceAtLocation(Hit.ImpactNormal*Load,Patch);
        const FVector TyreForward=FRotator(0,CRTyreDynamics::Steering(FrontSteerAngle,Local,Wheelbase)+(Local.Y>0?1:-1)*CornerDamage*1.8f,0).Vector();
        const FVector F=FVector::VectorPlaneProject(GetActorQuat().RotateVector(TyreForward),Hit.ImpactNormal).GetSafeNormal();
        const FVector Side=FVector::CrossProduct(Hit.ImpactNormal,F).GetSafeNormal();
        const FVector GripPoint=Patch; // Contact-patch forces produce real pitch and roll load transfer.
        // A tyre also rotates the body around its centre of mass. Account for
        // that leverage in held-frame damping, especially on light compact cars.
        const auto ContactResponse=[&](float Rate,const FVector& Axis)
        {
            const FVector Arm=MassRotation.UnrotateVector(FVector::CrossProduct(GripPoint-CentreOfMass,Axis));
            // Stiff pickup dampers couple tyre-patch motion to chassis roll.
            // Resolve that held contact interval at 120 Hz as well; otherwise
            // its lateral damper fights the springs in an explicit limit cycle.
            const float ContactStep=StiffPickup?FMath::Max(ExtraStep,Delta):ExtraStep;
            const float Leverage=ContactStep>0?1.f+Mass*(Arm.X*Arm.X/Inertia.X+Arm.Y*Arm.Y/Inertia.Y+Arm.Z*Arm.Z/Inertia.Z):1.f;
            return Rate/(1.f+Rate*Leverage*ContactStep);
        };
        const FVector TyreVelocity=Collision->GetPhysicsLinearVelocityAtPoint(GripPoint)-SupportVelocity;
        const float Lateral=FVector::DotProduct(TyreVelocity,Side),Long=FVector::DotProduct(TyreVelocity,F);
        const float Max=WheelCeiling;
        float Accel=0;
        if(Control&&FMath::Abs(ThrottleInput)>.05f)
        {
            const bool Braking=OppositeGear||(EngineOff&&ThrottleInput*Long<-30);
            // First-gear torque converter supplies launch torque under load.
            // Forces still act through supported tyres and their grip limit.
            const float Uphill=CurrentGear<0?-F.Z:F.Z;
            const float HillLaunch=(CurrentGear==1||CurrentGear<0)?1.f+(CurrentGear<0?.72f:.18f)*FMath::SmoothStep(.08f,.32f,Uphill)*(1.f-FMath::SmoothStep(160.f,650.f,FMath::Abs(SpeedForward))):1.f;
            // Sustain fifth-gear drive up to this vehicle's own speed governor;
            // low-speed launch torque and hill assistance remain independent.
            const float Launch=FMath::Lerp(DriveProfile.Launch,Engine.HighSpeedPull,FMath::SmoothStep(BaseCeiling*.55f,BaseCeiling*.80f,RoadSpeed));
            // Restore low-speed pull without raising the top-speed governor or
            // overpowering tyres in the higher gears.
            const float LaunchGain=FMath::Lerp(1.18f,1.05f,FMath::SmoothStep(850.f,1800.f,FMath::Abs(SpeedForward)));
            // Keep useful wheel torque in sustained climbs, not just below 6 km/h.
            // Grade compensation uses supported tyre forces and their existing
            // traction limit; it does not change velocity or aid airborne cars.
            const float GradePull=Gravity*FMath::Max(0.f,Uphill)*.65f*FMath::Min(1.f,TransmissionTorque()*1.5f);
            // Meter first-gear torque on the fastest cars, retaining full hill and reverse pull.
            const float RoadLaunch=DriveProfile.MaxKmh>=132.f&&CurrentGear>0?FMath::Lerp(.78f,1.f,FMath::Max(FMath::SmoothStep(3100.f,3600.f,FMath::Abs(SpeedForward)),FMath::SmoothStep(.04f,.18f,Uphill))):1.f;
            const float Power=Circuit.Pull*(1.f+CRFoundryBalance::DraftPull*DraftStrength)*(RoadLaunch*Launch*LaunchGain*MidDrive*TransmissionTorque()*HillLaunch*DriveGain*BoostGain+GradePull)*FMath::Square(PhaseDriveMultiplier());
            const float Limit=ThrottleInput<0?BaseCeiling*.40f:Max;
            const float Governor=1.f-FMath::SmoothStep(Limit*.90f,Limit*1.04f,FMath::Abs(Long));
            // Drive comes from gear-dependent wheel force, not a velocity servo.
            float Driven=(Local.X>0?TyreSetup.FrontDrive:1.f-TyreSetup.FrontDrive)/(FMath::Max(.01f,Share)*FMath::Max(1,AxleCount));
            // The short armored AWD chassis squats strongly at launch. Its
            // centre differential sends more torque to supported tyres instead
            // of wasting half the engine force on the unloaded front axle.
            if(Kind==ECRVehicleKind::Armored)
                Driven*=FMath::Clamp(Load/FMath::Max(1.f,Mass*Gravity*Share),.25f,1.75f);
            // A viscous brake alone equilibrates with downhill gravity at a
            // nonzero crawl, so the transmission never reaches its reverse
            // threshold. Cancel only the downhill component during braking;
            // actual tyre load/friction still limits this holding force.
            const float DownhillBrake=Long*F.Z<0?Gravity*F.Z:0.f;
            const float ServiceBrake=Circuit.Brake*DriveProfile.Brake*(bOnFoundryGrid?.50f:.44f)*FMath::Lerp(1.f,Tune.Brake,RoadBlend)*(Surface==CRSurface::Dirt?.93f:Surface==CRSurface::Mud?.91f:1.f)*FMath::Clamp(Response.Grip/1.30f,.45f,1.f);
            const float Pressure=Armored||EngineOff?1.f:ServicePressure;
            const float BrakeLimit=ServiceBrake*FMath::SmoothStep(0.f,1.f,Pressure);
            Accel=Braking?FMath::Clamp(-Long*ContactResponse(8.f,F),-BrakeLimit,BrakeLimit)+DownhillBrake:EngineOff?0.f:DriveThrottle*Power*Governor*Driven;
            // Blend a stationary hill brake out while the throttle engages;
            // this prevents a backwards lurch during the first quarter-second.
            if(!Braking&&!EngineOff&&!Oily&&GroundedWheels>=2&&FMath::Abs(SpeedForward)<90&&ThrottleInput*F.Z>0)
                Accel+=Gravity*F.Z*(1.f-FMath::Min(1.f,FMath::Abs(DriveThrottle)*2.f));
        }
        else if(EngineOff)Accel=0; // Roll freely while power is cut; tyre drag still applies below.
        else if(!Driver&&bCoasting&&State&&!State->bOver&&!State->bWaitingForHost)Accel=FMath::Clamp(-Long*1.2f,-85.f,85.f); // Initially parked cars keep their brakes until driven.
        else if(Control&&FMath::Abs(Long)>90)Accel=FMath::Clamp(-Long*(Engine.CoastDrag+.10f)*Tune.Drag,-260.f,260.f); // Engine braking gives lift-off a perceptible response.
        else
        {
            Accel=FMath::Clamp(-Long*ContactResponse(16.f,F),-1550.f,1550.f);
            if(Control&&!Oily&&GroundedWheels>=2)Accel+=Gravity*F.Z;
        }
        const bool RearLock=bHandbrake&&Control&&Local.X<0;
        // The front tyres retain steering while the rear axle does most of the braking.
        // At parking speed both axles still hold the slope.
        if(bHandbrake&&Control)
        {
            const float BrakeLimit=RearLock?4200.f:FMath::Lerp(2400.f,850.f,HandbrakeTurn);
            const float BrakeResponse=RearLock?18.f:FMath::Lerp(12.f,4.5f,HandbrakeTurn);
            Accel=FMath::Clamp(-Long*ContactResponse(BrakeResponse,F),-BrakeLimit,BrakeLimit);
            // At walking speed the locked contact also balances the slope.
            Accel+=Gravity*F.Z*(1.f-FMath::SmoothStep(30.f,180.f,FMath::Abs(Long)));
        }
        if(FMath::Abs(Long)>20)Accel-=FMath::Sign(Long)*(Response.Rolling+FenderDrag(i));
        // The wide driven rear tyres have a higher dry traction budget. This
        // matters when reversing uphill unloads the rear of the RWD cars.
        const float Compound=Local.X<0&&(Kind==ECRVehicleKind::Muscle||Kind==ECRVehicleKind::Tricycle)?1.18f:1.f;
        const float Grip=FMath::Lerp(Circuit.Tyre*Response.Grip*Compound*CRDriveProfiles::TyreGrip(Kind),.16f,OilFilm)*ImpactGrip*(1.f-.15f*CornerDamage);
        // Rear compliance affects turn-in under normal steering. Taper it
        // out in a slide. Oil, handbrake and airborne behaviour stay separate.
        const float Balance=Control&&!bHandbrake&&!Oily?
            FMath::Lerp(1.f,Tune.Rear,RoadBlend*(1.f-FMath::SmoothStep(160.f,520.f,FMath::Abs(SpeedSide)))):1.f;
        const float AxleGrip=Local.X<0?FMath::Max(1.04f,Handling.Rear)*Balance:1.f;
        // Space keeps most lateral authority. A locked-rear friction collapse
        // made keyboard braking send the whole car sideways across the road.
        const float BrakeSide=RearLock?FMath::Lerp(.82f+.15f*Handling.HandbrakeGrip,.60f,HandbrakeTurn):1.f;
        const float CatchGrip=CanSlide&&!bHandbrake&&Local.X<0&&SpeedForward>500.f&&(Countersteering||Returning)?
            .14f*Recovery*FMath::SmoothStep(2.f,9.f,SlipDegrees):0.f;
        const float RecoveryGrip=(Countersteering?1.18f:1.f)+CatchGrip;
        const float DrySideGrip=Response.SideGrip*Handling.Lateral*AxleGrip*1.60f*BrakeSide*RecoveryGrip*(FMath::Abs(ThrottleInput)<.05f?1.14f:1.f);
        const float SideGrip=FMath::Lerp(DrySideGrip,2.2f,OilFilm);
        // Locked rear tyres glide across the road. Bound lateral response
        // in seconds rather than reducing a frame-dependent damper by a percentage.
        const float SideResponse=RearLock?FMath::Lerp(ContactResponse(SideGrip,Side),
            FMath::Min(ContactResponse(SideGrip,Side),1.6f),Slide):ContactResponse(SideGrip,Side);
        // Share the available grip between braking/drive and cornering.
        const float HoldSide=bHandbrake&&Control?Gravity*Side.Z*(1.f-FMath::SmoothStep(30.f,180.f,float(TyreVelocity.Size2D()))):0.f;
        const float CornerForce=Mass*Share*(HoldSide-Lateral*SideResponse*(1.f-.18f*CornerDamage));
        const FVector Demand=F*(Mass*Accel*Share)+Side*CornerForce;
        const float LoadRatio=FMath::Clamp(Load/FMath::Max(1.f,Mass*Gravity*Share),.3f,3.f);
        const float LoadGrip=FMath::Pow(LoadRatio,-TyreSetup.LoadSensitivity);
        // A modest, continuous falloff past the tyre's peak slip angle makes
        // loss and recovery of grip readable. Avoid an abrupt static/kinetic
        // switch; near rest the same law remains stable and cannot divide by 0.
        const float SlipAngle=FMath::Atan2(FMath::Abs(Lateral),FMath::Max(300.f,FMath::Abs(Long)));
        const bool NormalTyre=Kind!=ECRVehicleKind::Hover&&Kind!=ECRVehicleKind::Ram&&!RearLock&&OilFilm<.25f;
        const float SlidingGrip=NormalTyre?FMath::Lerp(1.f,.90f,FMath::SmoothStep(.14f,.40f,SlipAngle)):1.f;
        const float GripLimit=Load*Grip*LoadGrip*SlidingGrip;
        const bool ActiveBrake=Control&&(bHandbrake||(ThrottleInput>0&&CurrentGear<0)||(ThrottleInput<0&&CurrentGear>0));
        const FVector Traction=OilFilm>.25f
            ?CRTyreDynamics::CombinedForce(Demand,GripLimit)
            :ActiveBrake?CRTyreDynamics::BrakeForce(F,Side,Mass*Accel*Share,CornerForce,GripLimit)
            :CRTyreDynamics::ControlledForce(F,Side,Mass*Accel*Share,CornerForce,GripLimit);
        // Torque being limited by traction control is NOT actual wheelspin.
        // This value drives skid audio; rolling visuals use each contact's travel.
        Slip=FMath::Max(Slip,FMath::Clamp((FMath::Abs(Lateral)-180.f)/700.f,0.f,1.f));
        if(OilFilm>.25f&&Control&&FMath::Abs(DriveThrottle)>.35f)Slip=FMath::Max(Slip,OilFilm*.65f);
        if(RearLock&&FMath::Abs(Long)>150)Slip=FMath::Max(Slip,FMath::Clamp(FMath::Abs(Long)/1000.f,0.f,1.f));
        // Equal support reaction prevents dynamic tyres from becoming floating platforms.
        if(Support&&Support->IsSimulatingPhysics())Support->AddForceAtLocation(-Hit.ImpactNormal*Load-Traction,Patch);
        Collision->AddForceAtLocation(Traction,GripPoint);
        const FVector LateralForce=Side*FVector::DotProduct(Traction,Side);
        LateralRollTorque+=FVector::DotProduct(FVector::CrossProduct(GripPoint-CentreOfMass,LateralForce),Forward);
        if(Kind==ECRVehicleKind::Bike)
            BikeContactRollTorque+=FVector::DotProduct(FVector::CrossProduct(GripPoint-CentreOfMass,Traction+Hit.ImpactNormal*Load),Forward);
    }
    GroundedWheels=Contacts;
    LoadedRoadGrip=RoadContact.Grip(LoadedRoadGrip,Delta);
    UpdateBodyGroundContact(Delta);
    WheelSlip=FMath::FInterpTo(WheelSlip,Contacts?Slip:0.f,Delta,10.f);
    if(HasAuthority())TyreMud=FMath::Clamp(TyreMud+Delta*(Contacts&&SurfaceCounts[CRSurface::Mud]>0?.65f:-.055f),0.f,1.f);
    DrivingSurface=0;for(int I=1;I<5;++I)if(SurfaceCounts[I]>SurfaceCounts[DrivingSurface])DrivingSurface=I;
    // A brief, ballistic flight with little drag; avoid the parachute-like
    // slowdown near the apex. Wing lift remains an explicit vehicle ability.
    const float LinearDamping=Contacts?.018f:.025f;
    if(Collision->GetLinearDamping()!=LinearDamping)Collision->SetLinearDamping(LinearDamping);
    // The tracked ram has a long front overhang. Dampen its launch rotation at
    // lower approach speeds without adding any airborne self-righting torque.
    const float Clock=State?State->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();
    const bool SpringFlight=Clock<SpringFlightUntil;
    // Keep the tuned response for upright tyres navigating a small curb.
    // During a rollover, a droop probe alone cannot arrest the chassis spin.
    const bool Rolling=Up.Z<=.60f||FMath::Abs(FVector::DotProduct(LastPhysicsSpin,Forward))>1.f;
    const float AngularDamping=Rolling?(LoadedSupport?.45f:.06f):(Contacts?.45f:.22f);
    if(Collision->GetAngularDamping()!=AngularDamping)Collision->SetAngularDamping(AngularDamping);
    // Additional airborne weight shortens ordinary ballistic arcs, without
    // changing tyre load/acceleration on the road or the explicit wing glide.
    if(!Contacts&&!Parked&&!bWingsDeployed)
        Collision->AddForce(FVector(0,0,-Mass*Gravity*(SpringFlight?.35f:.50f)));
    // Air drag acts on the whole body in contact and in flight.
    const float CdArea=Kind==ECRVehicleKind::Rocket?2.1f:Kind==ECRVehicleKind::Magnet?2.f:Kind==ECRVehicleKind::Ram?2.4f:Kind==ECRVehicleKind::Klin?.85f:1.25f;
    Collision->AddForce(-Velocity.GetSafeNormal()*float(.006125f*CdArea*Velocity.SizeSquared()));
    if(HasAuthority()&&TeleportDropExpires>0)
    {
        TeleportFallSpeed=FMath::Max(TeleportFallSpeed,float(-Velocity.Z));
        if(!Contacts)bTeleportAirborne=true;
        if(Contacts&&bTeleportAirborne)
        {
            if(TeleportFallSpeed>300){Damage(MaxHealth()*.07f,GetActorLocation()-Up*WheelBottom());if(Driver){Driver->LastDamageReason=TEXT("Приземление после телепорта");Driver->DamageNoticeUntil=Driver->Time()+2;}}
            TeleportDropExpires=0;
        }
        if(GetWorld()->GetTimeSeconds()>TeleportDropExpires)TeleportDropExpires=0;
    }
    if(HasAuthority()&&bWingsDeployed&&(Contacts||!Driver||Health<=0||Kind!=ECRVehicleKind::Wing||SpeedForward<500))
    {bWingsDeployed=false;ForceNetUpdate();}
    if(bWingsDeployed&&!Contacts&&Driver&&Health>0)
    {
        // A finite glide: retain gravity and forward drag, never hover or climb
        // indefinitely. Lift reaches 52% of weight at sufficient airspeed.
        const float Lift=FMath::Clamp((SpeedForward-500)/1200.f,0.f,1.f)*.52f*WingBlend;
        Collision->AddForce(FVector::UpVector*(Mass*Gravity*Lift));
        const FVector Spin=Collision->GetPhysicsAngularVelocityInRadians();
        const FVector Level=FVector::CrossProduct(Up,FVector::UpVector)*4.f-Spin*2.f+FVector::UpVector*SteeringInput*.7f;
        Collision->AddTorqueInRadians(Level*WingBlend,NAME_None,true);
        Collision->AddForce(-Velocity*Mass*.11f*WingBlend);
    }
    // Grounded stability follows the road bank; it never levels the vehicle while airborne.
    if(Contacts>=2&&LoadedSupport&&Health>0&&Up.Z>.60f)
    {
        // A two-wheel vehicle needs rider balance: cancel contact-induced roll,
        // while retaining pitch, yaw and external collision impulses. This is
        // disabled without both tyres supported, or once the bike has fallen.
        if(Kind==ECRVehicleKind::Bike)
            Collision->AddTorqueInRadians(-Forward*BikeContactRollTorque*Recovery);
        const FVector Normal=SupportNormal.GetSafeNormal();
        const FVector Spin=Collision->GetPhysicsAngularVelocityInRadians();
        const float RollError=FVector::DotProduct(FVector::CrossProduct(Up,Normal),Forward);
        const float RollRate=FVector::DotProduct(Spin,Forward);
        const float Stability=FMath::Min(1.f,float(Contacts)/Count)*FMath::Lerp(CatchSlide?.68f:.2f,1.f,Recovery);
        // The roll centre lies above the tread. Return part of the tyre
        // moment through the supported suspension, leaving collision torque,
        // the road bank, yaw, and the total force on the chassis intact.
        if(Control&&Contacts>=3&&Count==4&&SupportingCount==4&&!SpringFlight&&!Oily&&!bHandbrake)
        {
            const float Weight=FMath::Max(Mass*Gravity,1.f);
            const float Share=CRChassisResponse::RollShare(LeftLoad/Weight,RightLoad/Weight,
                RoadSpeed,RollError,RollRate,Slip,Recovery,bOnFoundryGrid);
            // A short suspension stroke on the Tesak unloads the inner wheels
            // on trail braking. Keep the roll centre at a finite height
            // when load shifts off one axle, until the car actually tumbles.
            const float Transfer=FMath::SmoothStep(500.f,1600.f,RoadSpeed)*Recovery*
                (1.f-FMath::SmoothStep(.18f,.42f,FMath::Abs(RollError)))*
                (1.f-FMath::SmoothStep(.75f,1.65f,FMath::Abs(RollRate)));
            const float ThroughBar=FMath::Max(Share,(Kind==ECRVehicleKind::Tesak?.52f:.32f)*Transfer);
            if(ThroughBar>0.f)Collision->AddTorqueInRadians(-Forward*(LateralRollTorque*ThroughBar));
        }
        // Held-frame roll damping must be implicit too, just like the springs
        // and yaw response. Otherwise it fights the suspension at 20 FPS.
        const float RollAccel=FMath::Clamp((RollError*(Kind==ECRVehicleKind::Bike?110.f:85.f)-RollRate*16.f)/(1.f+16.f*ExtraStep),-35.f,35.f);
        // A continuous caterpillar distributes load across more than our four
        // probe points. Its grounded roll resistance follows the road bank;
        // it cannot self-right the dozer after it loses support.
        // Mild anti-roll assistance lets road cars use the stronger tyre grip.
        // Keep real bank/load transfer and disable this without wheel support.
        // A progressive anti-roll bar acts only under tyre load and only
        // against body roll relative to the road. It cannot right a jump.
        const float CoupeBar=Kind==ECRVehicleKind::Barracuda&&LoadedSupport?
            .46f*FMath::SmoothStep(.045f,.17f,FMath::Abs(RollError)):0.f;
        const float AntiRoll=Kind==ECRVehicleKind::Bike||Kind==ECRVehicleKind::Ram?1.f:Kind==ECRVehicleKind::Hover?.20f:.38f+CoupeBar;
        // Restore damping during wheel-supported scrapes; keep real launches and high-energy rolls.
        const float BarLoad=LoadedSupport&&Contacts>=2&&Count==4&&!SpringFlight?
            (1.f-FMath::SmoothStep(.20f,.57f,FMath::Abs(RollError)))*(1.f-FMath::SmoothStep(1.2f,2.9f,FMath::Abs(RollRate))):0.f;
        const float WideLoad=Kind==ECRVehicleKind::Tesak?.58f:.12f;
        const float SupportedBar=AntiRoll*Stability+BarLoad*(.22f+.16f*(1.f-Recovery)+WideLoad);
        Collision->AddTorqueInRadians(Forward*RollAccel*SupportedBar,NAME_None,true);
        if(Kind==ECRVehicleKind::Tesak||Kind==ECRVehicleKind::Poloz||Kind==ECRVehicleKind::Baklan)
        {
            const FVector Axle=GetActorRightVector();
            const float PitchSpeed=FVector::DotProduct(Spin,Axle);
            const float PitchDamping=6.f*(1.f-FMath::SmoothStep(500.f,1500.f,FMath::Abs(SpeedForward)));
            Collision->AddTorqueInRadians(-Axle*(PitchSpeed*PitchDamping*Stability/(1.f+PitchDamping*ExtraStep)),NAME_None,true);
        }
        // Damped yaw response removes the long sideways drift after countersteering.
        const float RackYaw=SpeedForward/WorldWheelbase*FMath::Tan(FMath::DegreesToRadians(FrontSteerAngle));
        // Add rotation only while the driver steers into the turn. The
        // existing torque limit and load/roll guards remain in control.
        const float Flick=Slide*FMath::Clamp(RackYaw*2.f,-1.f,1.f)*.20f;
        const float TargetYaw=Control?FMath::Clamp(RackYaw+Flick,-2.3f,2.3f):0.f;
        const float ActualYaw=FVector::DotProduct(Spin,Normal);
        const float YawError=TargetYaw-ActualYaw;
        const bool Unwinding=Returning||Countersteering||TargetYaw*ActualYaw<-.01f;
        const bool Special=Kind==ECRVehicleKind::Bike||Kind==ECRVehicleKind::Hover||Kind==ECRVehicleKind::Ram;
        // Grounded stability assistance prevents a keyboard direction change
        // from leaving the chassis rotating the old way while tyres recover.
        // It fades out at walking speed, in oil, after a hit and with missing
        // contact. Steering has no authority in flight or at a standstill.
        const float YawRate=Handling.Yaw*(Special?1.f:.96f)*(Unwinding?1.25f:1.f);
        const float YawAccelLimit=Special?14.f:CatchSlide?10.f:Unwinding?7.f:5.5f;
        const float YawResponse=YawRate/(1.f+YawRate*ExtraStep);
        const float Assist=Special?1.f:Control?FMath::SmoothStep(90.f,400.f,FMath::Abs(SpeedForward))*.75f:0.f;
        // A rack target assumes the tyres can redirect the velocity instantly.
        // Once they saturate, extra yaw away from the travel direction only
        // increases sideslip. Keep full assistance for the correcting direction
        // and let the supported tyres recover before adding more rotation.
        const float BodySlip=SlipDegrees;
        const bool WideningSlip=YawError*SpeedSide*FMath::Sign(SpeedForward)<0.f;
        const float SlipAuthority=!Special&&WideningSlip&&!CatchSlide?FMath::Lerp(1.f,.20f,FMath::SmoothStep(6.f,14.f,BodySlip)):1.f;
        const float SurfaceAuthority=FMath::Lerp(FMath::Lerp(1.f,1.22f,HandbrakeTurn)*
            RoadContact.SteeringAuthority(),.04f,OilFilm);
#if !UE_BUILD_SHIPPING
        if(ActorHasTag(TEXT("CR_CoupeTrace")))
        {
            const float RawYawAccel=YawError*YawResponse;
            const float CappedYawAccel=FMath::Clamp(RawYawAccel,-YawAccelLimit,YawAccelLimit);
            UE_LOG(LogTemp,Display,TEXT("COUPE_FORCE kind=%d global=%llu time=%.6f dt=%.6f forward=%.6f side=%.6f slip=%.6f rack=%.6f rack_target=%.6f steer_limit=%.6f wheelbase=%.6f target_yaw=%.6f actual_yaw=%.6f yaw_error=%.6f yaw_rate=%.6f yaw_response=%.6f raw_yaw_accel=%.6f accel_limit=%.6f capped_yaw_accel=%.6f saturated=%d assist=%.6f slip_authority=%.6f stability=%.6f surface_authority=%.6f applied_assist_accel=%.6f agility_budget=%.6f rollover_budget=%.6f grip_budget=%.6f lateral_limit=%.6f laden=%.6f contacts=%d"),
                int32(Kind),GFrameCounter,GetWorld()->GetTimeSeconds(),Delta,SpeedForward,SpeedSide,BodySlip,FrontSteerAngle,SteerTarget,SteerLimit,WorldWheelbase,TargetYaw,ActualYaw,YawError,YawRate,YawResponse,RawYawAccel,YawAccelLimit,CappedYawAccel,FMath::Abs(RawYawAccel)>YawAccelLimit,Assist,SlipAuthority,Stability,SurfaceAuthority,CappedYawAccel*Assist*SlipAuthority*Stability*SurfaceAuthority,1.36f*Agility,RolloverLimit,SurfaceGrip,LateralLimit,Laden,Contacts);
        }
#endif
        Collision->AddTorqueInRadians(Normal*FMath::Clamp(YawError*YawResponse,-YawAccelLimit,YawAccelLimit)*Assist*SlipAuthority*Stability*SurfaceAuthority,NAME_None,true);
    }
    if(Driver&&HasAuthority()&&Health>0&&Velocity.SizeSquared2D()>10000)Damage(Delta*(Driver->Time()<Driver->BoostUntil?.06f:.012f));
}
void ACRVehicle::PhysicsHit(UPrimitiveComponent* ContactComponent,AActor* Other,UPrimitiveComponent* OtherComponent,FVector Impulse,const FHitResult& Hit)
{
#if !UE_BUILD_SHIPPING
    CRVehicleContactDiagnostics::Record(this,ContactComponent,Other,OtherComponent,Impulse,Hit,LastPhysicsVelocity);
    if(FParse::Param(FCommandLine::Get(),TEXT("CRPhysicsDebug"))&&Impulse.Size()>150000)
    {
        UE_LOG(LogTemp,Display,TEXT("CR_PHYSICS_HIT car=%s kind=%d point=%s normal=%s impulse=%.0f mass=%.0f pre=%s post=%s penetrating=%d other=%s part=%s source=%s"),
            *GetName(),int32(Kind),*Hit.ImpactPoint.ToString(),*Hit.ImpactNormal.ToString(),Impulse.Size(),Collision->GetMass(),
            *LastPhysicsVelocity.ToString(),*GetVelocity().ToString(),Hit.bStartPenetrating,*GetNameSafe(Other),*GetNameSafe(OtherComponent),*GetNameSafe(ContactComponent));
    }
#endif
    const auto* Round=GetWorld()->GetGameState<ACRGameState>();
    if(Round&&(Round->bLobby||Round->IsStarting()))return;
    auto* OtherCar=Cast<ACRVehicle>(Other);
    if(IsPhasing()||(OtherCar&&OtherCar->IsPhasing())||!HasAuthority()||!Other||Other==Driver||Hit.bStartPenetrating||Other->IsA<ACRRocket>())return;
    if(Impulse.ContainsNaN()||Hit.ImpactPoint.ContainsNaN()||Hit.ImpactNormal.ContainsNaN())return;
    if(bOnFoundryGrid&&OtherComponent&&OtherComponent->ComponentHasTag(TEXT("CR_MachineHead")))
        if(auto* Course=Cast<ACRFoundryRace>(Other);Course&&Course->MachineContact(*this,OtherComponent,Hit.ImpactPoint,LastPhysicsVelocity))return;
    if(bOnFoundryGrid&&OtherComponent&&OtherComponent->ComponentHasTag(TEXT("CR_FrozenDeck"))&&
        Hit.ImpactNormal.Z>.72&&GetActorUpVector().Z<.64){
        const auto Incoming=LastPhysicsVelocity+(LastPhysicsSpin^(Hit.ImpactPoint-Collision->GetCenterOfMass()));
        if(auto* Course=Cast<ACRFoundryRace>(Other))
            Course->IceImpact(*this,OtherComponent,-FVector::DotProduct(Incoming,Hit.ImpactNormal));
    }
    const double Alignment=FVector::DotProduct(GetActorUpVector(),Hit.ImpactNormal);
    // A tilted landing can strike the outer sill or the nose before either
    // axle carries the car. A bank beneath upright tyres remains road.
    const bool CornerFirst=GroundedWheels<2&&Alignment<.74&&GetActorUpVector().Z<.78&&
        Hit.ImpactNormal.Z>.76&&LastPhysicsVelocity.Z<-600.&&OtherComponent&&
        OtherComponent->GetCollisionObjectType()==ECC_WorldStatic;
    if(!OtherCar&&Hit.ImpactNormal.Z>.50f&&((GetActorUpVector().Z<.55f&&Alignment<.55f)||CornerFirst))
    {
        BodyGroundImpact(Hit,OtherComponent);
        return;
    }
    if(Health<=0&&!IsCritical())return;
    // Triangle seams under a long blade can report a nearly horizontal solver
    // normal on a driveable hill. Classify that surface using a short road
    // trace instead of treating the seam as a concrete wall. Rails and steep
    // crater walls are excluded; Chaos still resolves the physical contact.
    if(auto* Bowl=Cast<ACRBowl>(Other);Bowl&&(OtherComponent==Bowl->Surface||Bowl->CraterCollisionTiles.ContainsByPredicate([&](const auto& Tile){return Tile==OtherComponent;}))&&GetActorUpVector().Z>.6f)
    {
        FHitResult Road;FCollisionQueryParams Q(SCENE_QUERY_STAT(ImpactRoadNormal),false,this);
        if(Bowl->TraceSurface(Road,Hit.ImpactPoint+FVector(0,0,30),Hit.ImpactPoint-FVector(0,0,30),Q)
            &&Road.ImpactNormal.Z>.70f&&FMath::Abs(Road.ImpactPoint.Z-Hit.ImpactPoint.Z)<12.f)return;
    }
    if(ACRRamAbility::ResolveContact(this,Other,Hit))
    {
        const float Now=GetWorld()->GetTimeSeconds();
        if(OtherCar)
        {
            // The projected bumper may have fired before either chassis.
            // Neither the mirrored callback nor another contact on the same
            // manifold is a second strike, or a fresh loss of steering.
            if(const auto* Lock=PairImpactCooldowns.Find(OtherCar);Lock&&*Lock>Now)return;
            PairImpactCooldowns.Add(OtherCar,Now+1.2f);
            OtherCar->PairImpactCooldowns.Add(this,Now+1.2f);
            for(auto* Car:{this,OtherCar})
            {
                const auto* Charge=ACRRamAbility::ForCar(Car);
                if(Now>=Car->ShieldUntil&&(!Charge||Charge->HitAt<0.f))Car->ImpactRecoveryUntil=Now+.45f;
            }
        }
        else if(Now>=ShieldUntil)ImpactRecoveryUntil=Now+.45f;
        return;
    }
    const bool TeamContact=OtherCar&&CRTrio::Allied(Driver,OtherCar->Driver);
    if(OtherCar&&!TeamContact)ACRPassBomb::Contact(this,OtherCar);
    if(!Driver&&!bCoasting&&OtherCar&&(OtherCar->GetVelocity().Size()>8||Impulse.Size()>Collision->GetMass()*8))
    {bCoasting=true;Collision->SetEnableGravity(true);Collision->WakeAllRigidBodies();ForceNetUpdate();}
    // Use pre-solver velocity at the struck panel, including body rotation.
    // Centre velocity alone misclassifies glancing contacts during a spin.
    const FVector OwnContactVelocity=LastPhysicsVelocity+FVector::CrossProduct(LastPhysicsSpin,Hit.ImpactPoint-Collision->GetCenterOfMass());
    const FVector OtherVelocity=OtherCar
        ?OtherCar->LastPhysicsVelocity+FVector::CrossProduct(OtherCar->LastPhysicsSpin,Hit.ImpactPoint-OtherCar->Collision->GetCenterOfMass())
        :OtherComponent&&OtherComponent->IsSimulatingPhysics()?OtherComponent->GetPhysicsLinearVelocityAtPoint(Hit.ImpactPoint):Other->GetVelocity();
    const float PreClosing=FMath::Max(0.f,float(FVector::DotProduct(OwnContactVelocity-OtherVelocity,-Hit.ImpactNormal)));
    float Closing=PreClosing;
    if(auto* Person=Cast<ACRDriver>(Other);Person&&!Person->Vehicle){Person->ReceiveCarImpact(this,Hit.ImpactPoint);return;}
    const auto* Loose=Cast<ACRTrackProp>(Other);
    const auto* Panel=Cast<ACRPanelDebris>(Other);
    const auto* Shard=Cast<ACRBombShard>(Other);
    const bool Trunk=Other->ActorHasTag(TEXT("CR_PropDebris"));
    const bool Wreck=(Shard&&Shard->bCharredHull)||Other->IsA<ACRYardWreck>();
    // Unclassified free bodies also carry finite mass. Do not treat
    // a movable crate as a static wall or add a second solver impulse.
    const bool FreeBody=!OtherCar&&!Loose&&!Panel&&!Shard&&!Trunk&&!Wreck&&
        OtherComponent&&OtherComponent->GetCollisionObjectType()==ECC_PhysicsBody&&
        OtherComponent->IsSimulatingPhysics()&&!Other->IsA<ACRDestructibleProp>();
    if(Loose||Panel||Shard||Trunk||Wreck||FreeBody)
    {
        if(!OtherComponent||!OtherComponent->IsSimulatingPhysics()||Hit.ImpactNormal.Z>.55f)return;
        // The second body already has its post-solve velocity. Recover the
        // normal approach from the impulse, including a falling object hitting
        // a stationary car. Never apply the momentum exchange twice.
        const float CarMass=FMath::Max(1.f,Collision->GetMass());
        const float ObjectMass=FMath::Max(1.f,OtherComponent->GetMass());
        const float ReducedMass=CarMass*ObjectMass/(CarMass+ObjectMass);
        const float J=FMath::Abs(FVector::DotProduct(Impulse,Hit.ImpactNormal));
        // A slab rotates about the first corner that touches the roof. Its
        // velocity at that point can be zero while the centre is still falling.
        // Undo only the reported impulse at the other body's centre. Bound
        // this estimate by transferred impulse so a skim stays a skim.
        const float TransferSpeed=J/ReducedMass;
        const float CentreApproach=FVector::DotProduct(OtherComponent->GetPhysicsLinearVelocity()-OwnContactVelocity,Hit.ImpactNormal)+J/ObjectMass;
        const float Recovered=FMath::Min(CentreApproach,3.f*TransferSpeed);
        // A rolling wreck is a finite mass, never a concrete wall. Its
        // transferred momentum limits the load even on a spinning corner.
        const float ImpactSpeed=FMath::Min(4000.f,(Wreck||FreeBody)?FMath::Min(TransferSpeed,FMath::Max(Closing,Recovered)):
            FMath::Max3(Closing,TransferSpeed,Recovered));
        const bool Structural=Panel&&Panel->bStructural;
        const bool Rubber=Loose&&Loose->bRubber;
        const uint8 Surface=Trunk?3:Structural?2:Rubber?1:0;
        const float Now=GetWorld()->GetTimeSeconds();
        // Ignore the short interval while a new trunk separates from the car
        // that felled it. Loose trim remains harmless even at high spin.
        if(Trunk&&Other->GetGameTimeSinceCreation()<.25f)return;
        if(Wreck&&J/CarMass>60.f)
        {
            if(!Driver&&!bCoasting)
            {
                bCoasting=true;Collision->SetEnableGravity(true);Collision->WakeAllRigidBodies();ForceNetUpdate();
            }
            if(Now>=ShieldUntil&&ImpactSpeed>=750.f)
                ImpactRecoveryUntil=FMath::Max(ImpactRecoveryUntil,Now+CRDriveProfiles::Handling(Kind).Recovery*
                    FMath::Clamp(ImpactSpeed/1800.f,.55f,1.f));
        }
        if((Structural||Trunk||Wreck||Loose||FreeBody)&&ImpactSpeed>350.f&&J/CarMass>(Loose?22.f:60.f))
        {
            const float Energy=.5f*ReducedMass*FMath::Square(ImpactSpeed*.01f);
            const float Transfer=Rubber?.14f:Loose?.48f:Trunk?.70f:1.f;
            const float Limit=Rubber?1.5f:Loose?5.f:Trunk?22.f:Wreck?38.f:55.f;
            const float Dose=FMath::Min(Limit,Energy/4500.f*Transfer*FMath::SmoothStep(350.f,850.f,ImpactSpeed));
            if(Dose>=1.f)
            {
                // Match the normal speed used for energy. Adding the entire
                // impulse to a pre-solver car velocity counted its part twice.
                const FVector Slide=FVector::VectorPlaneProject(OtherVelocity-OwnContactVelocity,Hit.ImpactNormal);
                auto DebrisLoad=CRImpactLoad::Resolve(*this,GetActorQuat(),Hit.ImpactNormal,
                    Slide+Hit.ImpactNormal*ImpactSpeed);
                DebrisLoad.LatchTransfer=CRImpactLoad::LatchTransfer(J/CarMass,ImpactSpeed);
                TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&DebrisLoad);
                Damage(Dose,Hit.ImpactPoint,true,Surface);
                if(Dose>=MaxHealth()*.04f||bBombShattered)return;
            }
        }
        if(ImpactSpeed>200&&J/CarMass>4.f&&Now>NextLightFeedback)
        {
            NextLightFeedback=Now+.5f;
            ImpactFeedback(Hit.ImpactPoint,FMath::Clamp(J/CarMass/550.f,.10f,Rubber?.14f:.24f),Surface);
        }
        return;
    }
    const auto* Obstacle=Cast<ACRDestructibleProp>(Other);
    if(Obstacle&&Obstacle->DamageStage>=3)return;
    const uint8 HitMaterial=Obstacle?PropSurface(*Obstacle):OtherCar?0:2;
    const float M1=FMath::Max(1.f,Collision->GetMass());
    const float M2=OtherCar?FMath::Max(1.f,OtherCar->Collision->GetMass()):M1;
    // Sliding paint is continuous even while the pair is on damage cooldown.
    // The marker never applies an impulse, charges health or allocates a dent.
    if(OtherCar&&!TeamContact&&FMath::Abs(Hit.ImpactNormal.Z)<.4)
    {
        const FVector Relative=OtherVelocity-OwnContactVelocity;
        UCRSideTrack::Touch(*this,*OtherCar,Hit.ImpactPoint,-Hit.ImpactNormal,Relative);
        UCRSideTrack::Touch(*OtherCar,*this,Hit.ImpactPoint,Hit.ImpactNormal,-Relative);
    }
    // Either chassis may report the first callback, including when one lands
    // on the other. Both use the same test for a significant pair impulse.
    if((!OtherCar&&Hit.ImpactNormal.Z>.55f)||Impulse.Size()/FMath::Min(M1,M2)<60)return;
    if(OtherCar&&PreClosing<750.f&&FMath::Abs(Hit.ImpactNormal.Z)<.4f&&
        !IsTeleporting()&&!OtherCar->IsTeleporting()&&Collision->IsSimulatingPhysics()&&OtherCar->Collision->IsSimulatingPhysics())
    {
        // The middle car may already have hit its neighbour before the next
        // velocity snapshot. Measure the relay at this actual contact only.
        const FVector Axis=-Hit.ImpactNormal.GetSafeNormal2D();
        const double J=FMath::Abs(Impulse|Axis);
        if(J*(1./M1+1./M2)>=750.)
        {
            const double DeltaA=(Collision->GetPhysicsLinearVelocity()-LastPhysicsVelocity)|Axis;
            const double DeltaB=(OtherCar->Collision->GetPhysicsLinearVelocity()-OtherCar->LastPhysicsVelocity)|Axis;
            const double Relay=CRPairSeparation::RelaySpeed(M1,M2,DeltaA,DeltaB,J);
            if(Relay>=750.)Closing=float(FMath::Min(4000.,Relay));
        }
    }
    // First, separate a stopped panel from a fast glancing scrape.
    // The shallow mark has its own cooldown and never consumes a real ram.
    const auto LightContact=[&](float Tangential)
    {
        const float Now=GetWorld()->GetTimeSeconds();
        const bool Scrape=Tangential>550.f;
        const float NormalJ=FMath::Abs(float(Impulse|Hit.ImpactNormal));
        const bool Solid=OtherCar||(HitMaterial==2&&OtherComponent&&
            OtherComponent->GetCollisionObjectType()==ECC_WorldStatic);
        const float OwnCrease=Solid?CRChassisResponse::LightCrease(PreClosing,NormalJ/M1):0.f;
        const float OtherCrease=OtherCar?CRChassisResponse::LightCrease(PreClosing,NormalJ/M2):0.f;
        if((Scrape||OwnCrease>0.f||OtherCrease>0.f)&&Now>=NextScrapeFeedback&&
            (!OtherCar||Now>=OtherCar->NextScrapeFeedback))
        {
            NextScrapeFeedback=Now+.45f;
            if(OtherCar)OtherCar->NextScrapeFeedback=NextScrapeFeedback;
            if(Scrape)ScrapeFeedback(Hit.ImpactPoint,FMath::Clamp(Tangential/2200.f,.15f,.65f),HitMaterial);
            // Both bodies report the same contact. Record one mark per side.
            const float* PairUntil=OtherCar?PairImpactCooldowns.Find(OtherCar):nullptr;
            if(!TeamContact&&FMath::Abs(Hit.ImpactNormal.Z)<.5&&HitMaterial!=1&&
                (OtherCar?(!PairUntil||Now>=*PairUntil):Now>=NextCollisionDamage))
            {
                const float Scuff=Scrape?FMath::GetMappedRangeValueClamped(FVector2f(550,2100),FVector2f(2.5f,3.2f),Tangential):0.f;
                auto Mark=[&](ACRVehicle& Car,const ACRVehicle* Across,const FVector& Out,float Crease)
                {
                    if((!Scrape&&Crease<=0.f)||Car.Health<=0||Now<Car.ShieldUntil||Car.IsTeleporting())return;
                    const FVector Point=Across?BodyContact(Car,*Across,Hit.ImpactPoint,Out):FVector(Hit.ImpactPoint);
                    const FVector Local=Car.GetActorTransform().InverseTransformPosition(Point);
                    // Continuous rubbing can scratch fresh paint, but cannot
                    // deepen a previous fold or evict a real impact.
                    if(Car.Dents.Num()>=CRDentCapacity::History||Car.Dents.ContainsByPredicate([&](const FCRDent& D){
                        return FVector::DistSquared(Local,D.Point)<FMath::Square(85.);
                    }))return;
                    TGuardValue<bool> Fold(Car.bCrushingContact,Crease>Scuff);
                    Car.AddDent(Point,FMath::Max(Scuff,Crease));
                };
                Mark(*this,OtherCar,-Hit.ImpactNormal,OwnCrease);
                if(OtherCar)Mark(*OtherCar,this,Hit.ImpactNormal,OtherCrease);
            }
            return Scrape;
        }
        return false;
    };
    if(Closing<750.f)
    {
        const float Tangential=FVector::VectorPlaneProject(OwnContactVelocity-OtherVelocity,Hit.ImpactNormal).Size();
        const float Now=GetWorld()->GetTimeSeconds();
        const bool AudibleSlide=LightContact(Tangential);
        if(!AudibleSlide&&Closing>180&&Now>NextLightFeedback){NextLightFeedback=Now+.6f;ImpactFeedback(Hit.ImpactPoint,.15f,HitMaterial);}
        return;
    }
    if(OtherCar)
    {
        if(OtherCar->Health<=0&&!OtherCar->IsCritical())return;
        const float Now=GetWorld()->GetTimeSeconds();
        for(auto It=PairImpactCooldowns.CreateIterator();It;++It)if(!It.Key().IsValid()||It.Value()<=Now)It.RemoveCurrent();
        if(const float* Until=PairImpactCooldowns.Find(OtherCar);Until&&Now<*Until)return;
        const float Energy=.5f*(M1*M2/(M1+M2))*FMath::Square(Closing*.01f);
        const float Base=FMath::Clamp(Energy/4500.f*FMath::SmoothStep(750.f,1450.f,Closing),0.f,55.f);
        // A grazing manifold point often precedes the real hit from the same
        // pair. Don't spend their damage cooldown or HP on the first tap.
        if(Base<2.5f)
        {
            LightContact(0.f);
            if(Now>NextLightFeedback&&Now>OtherCar->NextLightFeedback)
            {
                NextLightFeedback=OtherCar->NextLightFeedback=Now+.28f;
                ImpactFeedback(Hit.ImpactPoint,.15f,HitMaterial);
            }
            return;
        }
        const float Until=Now+FMath::Lerp(.16f,.60f,FMath::SmoothStep(3.f,18.f,Base));
        PairImpactCooldowns.Add(OtherCar,Until);OtherCar->PairImpactCooldowns.Add(this,Until);
        const bool Vertical=FMath::Abs(Hit.ImpactNormal.Z)>.55f;
        const FVector Toward=-Hit.ImpactNormal.GetSafeNormal2D();
        if(Collision->IsSimulatingPhysics()&&OtherCar->Collision->IsSimulatingPhysics())
        {
            // Charge only the missing normal restitution after Chaos has
            // compressed the two bodies. No correction for roofs or landings.
            for(auto* C:{this,OtherCar})
            {
                C->bCoasting=true;
                if(Now>=C->ShieldUntil)
                    C->ImpactRecoveryUntil=FMath::Max(C->ImpactRecoveryUntil,Now+CRDriveProfiles::Handling(C->Kind).Recovery*
                        FMath::SmoothStep(670.f,2650.f,Closing)*(Vertical?.55f:1.f));
                C->Collision->SetEnableGravity(true);
                C->Collision->WakeAllRigidBodies();
                C->ForceNetUpdate();
            }
        }
        // For a same-step relay the solver has already done the transfer.
        // Leave the original approach for ram credit and hood latches.
        if(Closing==PreClosing&&!Vertical&&!IsTeleporting()&&!OtherCar->IsTeleporting())
            CRPairSeparation::Apply(*Collision,*OtherCar->Collision,Toward,Hit.ImpactPoint,
                OwnContactVelocity-OtherVelocity,FMath::Abs(Impulse|Toward));
        // Preserve the actual separation and velocity, then stop before
        // scoring a ram, assigning a combat target or damaging either car.
        if(TeamContact){ImpactFeedback(Hit.ImpactPoint,.16f,HitMaterial);return;}
        const float OwnApproach=FMath::Max(0.f,float(FVector::DotProduct(LastPhysicsVelocity,Toward)));
        const float OtherApproach=FMath::Max(0.f,float(FVector::DotProduct(OtherCar->LastPhysicsVelocity,-Toward)));
        const bool OwnNose=!Vertical&&OwnApproach>450.f&&FVector::DotProduct(GetActorForwardVector(),Toward)>.65f;
        const bool OtherNose=!Vertical&&OtherApproach>450.f&&FVector::DotProduct(OtherCar->GetActorForwardVector(),-Toward)>.65f;
        if(OwnNose&&Driver)++Driver->RamHits;
        if(OtherNose&&OtherCar->Driver)++OtherCar->Driver->RamHits;
        // An approaching nose alone does not make both drivers equal
        // attackers. Credit the one contributing most of the closing speed.
        const bool A=OwnNose&&OwnApproach>OtherApproach*1.55f;
        const bool B=OtherNose&&OtherApproach>OwnApproach*1.55f;
        if(Closing>=850.f&&((OwnNose&&Driver)||(OtherNose&&OtherCar->Driver)))
            if(auto* Replay=GetWorld()->GetSubsystem<UCRRoundReplay>())
            {
                const bool bOtherFirst=OtherNose&&OtherCar->Driver&&(!OwnNose||!Driver||OtherApproach>OwnApproach);
                Replay->ConsiderImpact(bOtherFirst?*OtherCar:*this,bOtherFirst?*this:*OtherCar,Hit.ImpactPoint,Energy);
            }
        // Small taps fade into minor panel damage instead of crossing a
        // hard minimum-damage threshold. A severe hit still scales with the
        // two masses and normal closing energy, with the existing damage caps.
        const float OwnShare=FMath::Clamp(2.f*M2/(M1+M2),.65f,1.35f);
        const float OtherShare=FMath::Clamp(2.f*M1/(M1+M2),.65f,1.35f);
        const float OwnScale=(A&&!B?.47f:B&&!A?1.80f:1.f)*OwnShare;
        const float OtherScale=(B&&!A?.47f:A&&!B?1.80f:1.f)*OtherShare;
        const float OwnCap=Vertical?.04f:A&&!B?.060f:B&&!A?.17f:.12f;
        const float OtherCap=Vertical?.04f:B&&!A?.060f:A&&!B?.17f:.12f;
        // One authoritative pair resolution also covers the second body's hit callback.
        CRChaos::ShakeMonkeys(this);CRChaos::ShakeMonkeys(OtherCar);
        for(auto* C:{this,OtherCar})if(C->Driver)
        {
            C->Driver->LastDamageReason=Now<C->ShieldUntil?TEXT("Щит поглотил удар"):Vertical?TEXT("Удар при приземлении"):TEXT("Таран машины");
            C->Driver->DamageNoticeUntil=Now+2;
            if(Base>=2.f&&!Vertical&&Now>=C->ShieldUntil)
                if(auto* PC=Cast<ACRController>(C->Driver->GetController()))
                    PC->ClientCombatContact(C==this?OtherCar:this);
        }
        const float Bodywork=Base*(Vertical?.55f:1.f);
        const auto SheetLoad=[&](const ACRVehicle& Car,float Share,const FVector& Out)
        {
            const float Front=FMath::SmoothStep(.52f,.95f,float(Car.GetActorForwardVector()|Out));
            const float Yield=Vertical?0.f:Front*FMath::SmoothStep(1050.f,1600.f,Closing);
            return FMath::Min(Bodywork*FMath::Lerp(.80f,1.27f,Share*.65f)*(1.f+Yield),Car.MaxHealth()*.25f);
        };
        const float OwnBodywork=SheetLoad(*this,OwnShare,-Hit.ImpactNormal);
        const float OtherBodywork=SheetLoad(*OtherCar,OtherShare,Hit.ImpactNormal);
        // Crumple zones take the visible load before the chassis loses HP.
        const float ChassisLoad=Base*(Vertical?.15f:.52f);
        const float OwnDamage=ChassisLoad*OwnScale*(Vertical?1.f:CRGameplay::RamMultiplier(GetWorld(),OtherCar->Kind));
        const float OtherDamage=ChassisLoad*OtherScale*(Vertical?1.f:CRGameplay::RamMultiplier(GetWorld(),Kind));
        const FVector OwnHit=BodyContact(*this,*OtherCar,Hit.ImpactPoint,-Hit.ImpactNormal);
        const FVector TheirHit=BodyContact(*OtherCar,*this,Hit.ImpactPoint,Hit.ImpactNormal);
        FVector Relative=OtherVelocity-OwnContactVelocity;
        if(Closing>PreClosing)
            Relative=FVector::VectorPlaneProject(Relative,Hit.ImpactNormal)+Hit.ImpactNormal*Closing;
        auto OwnLoad=CRImpactLoad::Resolve(*this,GetActorQuat(),Hit.ImpactNormal,Relative);
        auto OtherLoad=CRImpactLoad::Resolve(*OtherCar,OtherCar->GetActorQuat(),-Hit.ImpactNormal,-Relative);
        // Two slow oncoming cars can have a large combined closing speed.
        // Require a committed approach from at least one of the two, and
        // evaluate the impulse delivered to each body separately.
        const float NormalJ=FMath::Abs(float(Impulse|Hit.ImpactNormal));
        const float Approach=FMath::Max(OwnApproach,OtherApproach);
        OwnLoad.Across=OtherCar;
        OtherLoad.Across=this;
        OwnLoad.LatchTransfer=CRImpactLoad::LatchTransfer(NormalJ/M1,Approach);
        OtherLoad.LatchTransfer=CRImpactLoad::LatchTransfer(NormalJ/M2,Approach);
        {
            TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&OwnLoad);
            Damage(FMath::Min(OwnDamage,MaxHealth()*OwnCap),OwnHit,false,0,false,OwnBodywork);
        }
        {
            TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&OtherLoad);
            OtherCar->Damage(FMath::Min(OtherDamage,OtherCar->MaxHealth()*OtherCap),TheirHit,false,0,false,OtherBodywork);
        }
        return;
    }
    auto WallLoad=CRImpactLoad::Resolve(*this,GetActorQuat(),Hit.ImpactNormal,OtherVelocity-OwnContactVelocity);
    const float WallDeltaV=FMath::Abs(float(Impulse|Hit.ImpactNormal))/M1;
    WallLoad.LatchTransfer=CRImpactLoad::LatchTransfer(WallDeltaV,Closing);
    TGuardValue<const CRImpactLoad::FSample*> WallScope(CRImpactLoad::Current,&WallLoad);
    auto RetainMomentum=[&](float Fraction)
    {
        const FVector Direction=LastPhysicsVelocity.GetSafeNormal2D();
        const float Before=FMath::Max(0.f,float(FVector::DotProduct(LastPhysicsVelocity,Direction)));
        const FVector Solved=Collision->GetPhysicsLinearVelocity();
        const float After=FVector::DotProduct(Solved,Direction);
        const float SideSq=FMath::Max(0.f,float(Solved.SizeSquared2D())-After*After);
        const float Available=Before*Before*Fraction*Fraction-SideSq;
        if(Available>0.f&&After<FMath::Sqrt(Available))
            Collision->AddImpulse(Direction*(FMath::Sqrt(Available)-After)*Collision->GetMass());
    };
    if(auto* Route=Cast<ACRConceptRoute>(Other);Route&&Route->BreakRail(Hit.ImpactPoint,Closing,this))
    {RetainMomentum(.78f);Damage(FMath::Clamp(Closing*.004f,3.f,10.f),Hit.ImpactPoint,true,2);return;}
    if(auto* Prop=Cast<ACRDestructibleProp>(Other);Prop&&Prop->ReceiveImpact(Closing,Hit.ImpactPoint,this))
    {
        const bool Tree=Prop->Kind==ECRPropKind::Tree;
        const float Before=LastPhysicsVelocity.Size2D();
        RetainMomentum(AfterBreak(Before,Closing,M1,HitMaterial,Tree)/FMath::Max(1.f,Before));
        Damage(FractureDamage(Closing,HitMaterial,Tree),Hit.ImpactPoint,true,HitMaterial);return;
    }
    if(auto* Bowl=Cast<ACRBowl>(Other);Bowl&&Bowl->HitBarrier(Hit.ImpactPoint,Closing*FMath::Sqrt(FMath::Clamp(M1/1100.f,.55f,1.8f)),this))
        RetainMomentum(.55f);
    CRChaos::ShakeMonkeys(this);
    if(Driver){Driver->LastDamageReason=TEXT("Столкновение");Driver->DamageNoticeUntil=Driver->Time()+1.5f;}
    if(auto* Station=Cast<ACRArenaStation>(Other);Station&&Driver)Station->TriggerMeteor(Driver);
    if(Driver&&Other->ActorHasTag(TEXT("CR_AmbushTree")))for(const FName& Tag:Other->Tags)if(Tag.ToString().StartsWith(TEXT("CR_TreeID_")))
        if(auto* Mode=GetWorld()->GetAuthGameMode<ACRGameMode>())Mode->TriggerTreeAmbush(FCString::Atoi(*Tag.ToString().RightChop(10)),Other->GetActorLocation(),Driver);
    if(auto* Scenery=Cast<ACRScenery>(Other);Scenery&&Driver)if(auto* Mode=GetWorld()->GetAuthGameMode<ACRGameMode>())Mode->TriggerTreeAmbush(Scenery->TreeIndexForHit(OtherComponent,Hit.Item),Hit.ImpactPoint,Driver);
    if(auto* Person=Cast<ACRDriver>(Other);Person&&!Person->Vehicle)Person->Hurt(FMath::Clamp(Closing*.025f,20.f,55.f),TEXT("Удар машиной"));
    if(Kind==ECRVehicleKind::Tricycle||Kind==ECRVehicleKind::Klin)UE_LOG(LogTemp,Display,TEXT("COMPACT_IMPACT kind=%d other=%s component=%s normal=%s point=%s closing=%.1f"),int(Kind),*GetNameSafe(Other),*GetNameSafe(OtherComponent),*Hit.ImpactNormal.ToString(),*Hit.ImpactPoint.ToString(),Closing);
    const float WallEnergy=.5f*Collision->GetMass()*FMath::Square(Closing*.01f);
    const float WallDamage=WallEnergy/6000.f*FMath::SmoothStep(750.f,1550.f,Closing);
    if(WallDamage<2.5f)LightContact(0.f);
    Damage(FMath::Clamp(WallDamage,0.f,FMath::Min(55.f,MaxHealth()*.24f)),Hit.ImpactPoint,true,HitMaterial);
}
FVector ACRDriver::GetVelocity() const{return SideGrip.Car?SideGrip.Car->GetVelocity():Vehicle&&Vehicle->UsesRigidBody()?Vehicle->GetVelocity():Super::GetVelocity();}
void ACRDriver::DriveVehicle_Implementation(float Throttle,float Steering,bool Handbrake){if(Vehicle&&!bDead){Vehicle->SetDriveInput(Throttle,Steering);Vehicle->bHandbrake=Handbrake;}}
void UCRMovement::TickComponent(float Delta,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction)
{
    if(auto* D=Cast<ACRDriver>(CharacterOwner))
    {
        const auto* State=GetWorld()->GetGameState<ACRGameState>();
        if(D->bDead||D->Vehicle||!State||State->bOver||State->bWaitingForHost||D->Time()<D->StaggerUntil)
            RemoveRootMotionSource(FName(TEXT("FootDash")));
    }
    if(auto* D=Cast<ACRDriver>(CharacterOwner);D&&D->Vehicle&&D->Vehicle->UsesRigidBody())
    {
        const FVector Input=ConsumeInputVector();if(D->HasAuthority()&&!Input.IsNearlyZero())D->Vehicle->DriveToward(Input);
        Velocity=D->Vehicle->GetVelocity();return;
    }
    Super::TickComponent(Delta,TickType,ThisTickFunction);
}
void UCRMovement::RequestDirectMove(const FVector& MoveVelocity,bool ForceMaxSpeed)
{
    if(auto* D=Cast<ACRDriver>(CharacterOwner);D&&D->Vehicle&&D->Vehicle->UsesRigidBody()){D->Vehicle->DriveToward(MoveVelocity);return;}
    Super::RequestDirectMove(MoveVelocity,ForceMaxSpeed);
}
void UCRMovement::RequestPathMove(const FVector& MoveInput)
{
    if(auto* D=Cast<ACRDriver>(CharacterOwner);D&&D->Vehicle&&D->Vehicle->UsesRigidBody()){D->Vehicle->DriveToward(MoveInput);return;}
    Super::RequestPathMove(MoveInput);
}