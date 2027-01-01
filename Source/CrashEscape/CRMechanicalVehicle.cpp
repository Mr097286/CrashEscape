#include "CRVehicleSize.h"
#include "CRTyreDynamics.h"
#include "CRVehicleVisualPolicy.h"
#include "CRVehicleUnderbody.h"
#include "CRPanelDebris.h"
#include "CRGame.h"
#include "CRMovingFleetData.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

void ACRVehicle::CreateMechanicalParts()
{
    for(int32 i=0;i<12;++i)
    {
        auto* P=CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("WheelJoint_%d"),i));
        P->SetupAttachment(VisualRoot);P->SetCollisionEnabled(ECollisionEnabled::NoCollision);P->SetCanEverAffectNavigation(false);P->SetVisibility(false);WheelJoints.Add(P);
    }
    for(int32 i=0;i<8;++i)
    {
        auto* Brake=CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Brake_%d"),i));
        Brake->SetupAttachment(VisualRoot);
        Brake->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Brake->SetCanEverAffectNavigation(false);
        Brake->SetVisibility(false);
        Brake->SetCastShadow(false);
        Brake->SetCullDistance(2200);
        WheelBrakes.Add(Brake);
    }
    for(int32 i=0;i<16;++i)
    {
        auto* P=CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Mechanical_%d"),i));
        P->SetupAttachment(VisualRoot);P->SetCollisionEnabled(ECollisionEnabled::NoCollision);P->SetCanEverAffectNavigation(false);P->SetVisibility(false);MechanicalParts.Add(P);
    }
}
void ACRVehicle::RefreshMechanicalParts()
{
    // Old map actors can deserialize the previous nine-element component array.
    while(MechanicalParts.Num()<16)
    {
        auto* P=NewObject<UStaticMeshComponent>(this);
        AddInstanceComponent(P);P->SetupAttachment(VisualRoot);
        P->SetCollisionEnabled(ECollisionEnabled::NoCollision);P->SetCanEverAffectNavigation(false);
        P->SetVisibility(false);P->RegisterComponent();MechanicalParts.Add(P);
    }
    // Each refitted wheel can be torn off again even while another is missing.
    SpawnedMechanicalDebris&=DetachedMechanical;
    const auto* Model=CRMovingFleet::Find(Kind);
    if(Model&&(!bMechanicalLoaded||MechanicalKind!=uint8(Kind)||!MechanicalParts[0]->GetStaticMesh()||MechanicalParts[0]->GetStaticMesh()->GetPathName()!=Model->Parts[0].Path))
    {
        bMechanicalLoaded=true;MechanicalKind=uint8(Kind);
        for(int32 i=0;i<Model->Count;++i)
        {
            auto* P=MechanicalParts[i].Get();P->EmptyOverrideMaterials();P->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,Model->Parts[i].Path));
            P->SetCustomPrimitiveDataFloat(31,Model->Parts[i].Type==2?Model->Parts[i].Radius:0.f);
            P->SetRelativeLocation(Model->Parts[i].Offset);P->SetRelativeRotation(FRotator::ZeroRotator);P->SetRelativeScale3D(FVector::OneVector);
            bMechanicalLoaded&=P->GetStaticMesh()!=nullptr;
        }
    }
    const bool Show=Model&&HasMechanicalModel();
    for(int32 i=0;i<MechanicalParts.Num();++i)MechanicalParts[i]->SetVisibility(Show&&i<Model->Count&&Model->Parts[i].Type!=1&&CRVehicleVisualPolicy::ShowPart(Kind,Model->Parts[i].Type)&&!(DetachedMechanical&(1u<<i)));
    if(Show)
    {
        for(const auto& P:Parts)P->SetVisibility(false);
        ImportedVehicleMesh->SetVisibility(false);TrapPickupMesh->SetVisibility(false);SetVehicleExtent(Model->Extent);
        if(Kind==ECRVehicleKind::Rocket&&!CRMovingFleet::IsIntegrated(Kind))
        {
            if(auto* Mount=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Prototype/Abilities/SM_RocketVanMount.SM_RocketVanMount")))MechanicalParts[0]->SetStaticMesh(Mount);
            for(int32 i=0;i<2;++i)
            {
                const FName Tag(*FString::Printf(TEXT("RoofRocket%d"),i));
                if(!FindComponentByTag<UStaticMeshComponent>(Tag))
                {
                    auto* R=NewObject<UStaticMeshComponent>(this);R->ComponentTags.Add(Tag);R->SetupAttachment(VisualRoot);R->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Prototype/Abilities/SM_Rocket.SM_Rocket")));R->SetRelativeLocation(FVector(-45,i?48:-48,183));R->SetRelativeScale3D(FVector(1.8));R->SetCollisionEnabled(ECollisionEnabled::NoCollision);R->SetCanEverAffectNavigation(false);R->RegisterComponent();
                }
            }
        }
    }
    else if(Kind==ECRVehicleKind::Nitro||Kind==ECRVehicleKind::Bike)
    {
        // Replace the unmarked placeholder spheres with complete tyres and visible hubs.
        auto* Wheel=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Vehicles/MovingFleet/TrapPickup/MF_Wheel_0.MF_Wheel_0"));
        for(int32 i=8;i<12;++i)if(Wheel){Parts[i]->SetStaticMesh(Wheel);Parts[i]->EmptyOverrideMaterials();Parts[i]->SetRelativeScale3D(FVector(45.f/53.4f));}
        for(int32 i=0;i<Parts.Num();++i)if(DetachedMechanical&(1u<<i))Parts[i]->SetVisibility(false);
    }
    if(Kind!=ECRVehicleKind::Rocket||CRMovingFleet::IsIntegrated(Kind))for(int32 i=0;i<2;++i)if(auto* R=FindComponentByTag<UStaticMeshComponent>(FName(*FString::Printf(TEXT("RoofRocket%d"),i))))R->DestroyComponent();
    UpdateWheelJoints();
    TInlineComponentArray<UPrimitiveComponent*> Visuals(this);for(auto* Part:Visuals)Part->SetReceivesDecals(false);
    CRVehicleUnderbody::RefreshCritical(*this);
}
bool ACRVehicle::IsMechanicalWheelMissing(int32 Wheel) const
{
    if(bBombShattered)return Wheel>=0&&Wheel<WheelCount();
    if(HasMechanicalModel())
    {
        const auto* M=CRMovingFleet::Find(Kind);int32 N=0;
        for(int32 i=0;i<M->Count;++i)if(M->Parts[i].Type==2){if(N++==Wheel)return (DetachedMechanical&(1u<<i))!=0;}
        return false;
    }
    const int32 Index=Kind==ECRVehicleKind::Bike?(Wheel==0?8:10):8+Wheel;
    return (DetachedMechanical&(1u<<Index))!=0;
}
FVector ACRVehicle::MechanicalContact(int32 Wheel) const
{
    if(const auto* M=CRMovingFleet::Find(Kind))return M->Contacts[FMath::Clamp(Wheel,0,3)];
    return FVector::ZeroVector;
}
int32 ACRVehicle::MissingMechanicalWheels() const
{
    if(HasJumpKartModel())return MissingKartWheels();
    if(Kind==ECRVehicleKind::Hover)return 0;
    int32 Count=0;for(int32 i=0;i<WheelCount();++i)Count+=IsMechanicalWheelMissing(i);return Count;
}
float ACRVehicle::MechanicalSpeedMultiplier() const
{
    if(HasJumpKartModel())return 1.f;
    if(Kind==ECRVehicleKind::Hover)return (DetachedMechanical&(1u<<1))?.6f:1.f;
    return FMath::Max(.55f,1.f-.18f*MissingMechanicalWheels());
}
FRotator ACRVehicle::MechanicalLean() const
{
    if(HasJumpKartModel())return KartDamageLean();
    if(!HasMechanicalModel()||Kind==ECRVehicleKind::Hover)return FRotator::ZeroRotator;
    float Pitch=0,Roll=0;
    for(int32 i=0;i<WheelCount();++i)if(IsMechanicalWheelMissing(i)){const FVector P=MechanicalContact(i);Pitch+=P.X>0?-2.f:2.f;Roll+=FMath::IsNearlyZero(P.Y,.01)?0:P.Y>0?3.f:-3.f;}
    return FRotator(Pitch,0,Roll);
}
void ACRVehicle::AnimateMechanicalParts(float Delta)
{
    // Static parked assemblies already have their transforms from Refresh.
    // Keep animation live for moving, damaged, occupied or spinning vehicles.
    if(UsesRigidBody()&&!Driver&&Health>0&&RotorSpeed<.01f&&!Collision->IsAnyRigidBodyAwake())return;
    const float ForwardSpeed=FVector::DotProduct(UsesRigidBody()?GetVelocity():(Driver?Driver->GetVelocity():GetVelocity()),GetActorForwardVector());
    // Accumulate travelled distance; reverse motion reverses the wheel rotation.
    float Front=-FLT_MAX,Rear=FLT_MAX;for(int J=0;J<WheelCount();++J){Front=FMath::Max(Front,PhysicsContact(J).X);Rear=FMath::Min(Rear,PhysicsContact(J).X);}
    const float Wheelbase=FMath::Max(180.f,Front-Rear);
    MechanicalWheelAngle=FMath::Fmod(MechanicalWheelAngle-ForwardSpeed*Delta,100000.f);
    RotorSpeed=FMath::FInterpTo(RotorSpeed,Driver&&Health>0?480.f+FMath::Abs(ForwardSpeed)*.7f:0.f,Delta,3.f);
    RotorAngle=FMath::Fmod(RotorAngle+RotorSpeed*Delta,360.f);
    if(const auto* M=CRMovingFleet::Find(Kind);M&&HasMechanicalModel())
    {
        int32 WheelIndex=0;
        for(int32 i=0;i<M->Count;++i)if(!(DetachedMechanical&(1u<<i)))
        {
            if(M->Parts[i].Type==2)
            {
                auto* Wheel=MechanicalParts[i].Get();const auto& Part=M->Parts[i];
                // Count every wheel, including detached ones, to retain the
                // authored suspension order after a corner is torn away.
                WheelIndex=0;for(int32 J=0;J<i;++J)WheelIndex+=M->Parts[J].Type==2;
                const float Damage=SuspensionDamage(WheelIndex),Side=Part.Offset.Y>=0?1.f:-1.f;
                const float Steer=CRTyreDynamics::Steering(FrontSteerAngle,Part.Offset,Wheelbase)+Side*Damage*1.8f;
                const FQuat Turn=FRotator(0,Steer,Side*Damage*7.f).Quaternion();
                // Extract the previous roll twist independently of steering.
                // Inner/outer wheels roll by their individual contact travel.
                const FQuat Previous=Wheel->GetRelativeRotation().Quaternion();
                const FVector OldAxle=Previous.RotateVector(FVector::RightVector);
                const FQuat OldFrame=FRotator(0,FMath::RadiansToDegrees(FMath::Atan2(-OldAxle.X,OldAxle.Y)),-FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(OldAxle.Z,-1.,1.)))).Quaternion();
                const FQuat Twist=OldFrame.Inverse()*Previous;
                const float OldRoll=2.f*FMath::Atan2(Twist.Y,Twist.W);
                const FVector V=UsesRigidBody()?Collision->GetPhysicsLinearVelocityAtPoint(Wheel->GetComponentLocation()):GetVelocity();
                float Travel=FVector::DotProduct(V,GetActorQuat().RotateVector(Turn.RotateVector(FVector::ForwardVector)))*Delta;
                if(bHandbrake&&Part.Offset.X<0)Travel=0;
                const float Roll=FMath::UnwindRadians(OldRoll+Travel/FMath::Max(1.f,Part.Radius*FMath::Abs(GetActorScale3D().Z)));
                Wheel->SetRelativeRotation(Turn*FQuat(FVector::RightVector,Roll));
            }
            if(M->Parts[i].Type==3)MechanicalParts[i]->SetRelativeRotation(FRotator(0,0,RotorAngle));
            if(M->Parts[i].Type==5)MechanicalParts[i]->SetRelativeRotation(FRotator(0,0,-FrontSteerAngle*2.4f));
        }
    }
    else if(Kind==ECRVehicleKind::Nitro||Kind==ECRVehicleKind::Bike)
        for(int32 i=8;i<12;++i)if(!(DetachedMechanical&(1u<<i)))Parts[i]->SetRelativeRotation(FRotator(MechanicalWheelAngle/45.f*180.f/PI,0,0));
    if(!UsesRigidBody())UpdateWheelJoints();
}
void ACRVehicle::UpdateWheelJoints()
{
    const auto* Model=CRMovingFleet::Find(Kind);
    uint16 Visible=0;
    uint8 BrakesVisible=0;
    if(Model&&HasMechanicalModel()&&!bBombShattered&&CRVehicleVisualPolicy::ShowWheels(Kind))
    {
        const auto* Body=MechanicalParts[0].Get();
        const FBox Hull=Body->GetStaticMesh()->GetBoundingBox().TransformBy(Body->GetRelativeTransform());
        int32 Slot=0;
        for(int32 I=0;I<Model->Count;++I)
        {
            const auto& Part=Model->Parts[I];
            if(Part.Type!=2)continue;
            const int32 Joint=3*Slot;
            const int32 Brake=2*Slot++;
            const auto* Wheel=MechanicalParts[I].Get();
            if(Joint+2>=WheelJoints.Num()||Brake+1>=WheelBrakes.Num()||!Wheel->GetStaticMesh())continue;
            const FBox Bounds=Wheel->GetStaticMesh()->GetBoundingBox();
            const FVector Centre=Wheel->GetRelativeLocation();
            const FVector Axis=Wheel->GetRelativeRotation().RotateVector(FVector::RightVector);
            const bool Centred=FMath::Abs(Part.Offset.Y)<1.f;
            const double Side=Part.Offset.Y>=0?1.:-1.;
            const double Inboard=Side>0?Bounds.Min.Y:Bounds.Max.Y;
            const double HubHalfLength=FMath::Clamp(double(Part.Radius)*.24,7.,14.);
            const FVector HubPosition=Centred?Centre:Centre+Axis*(Inboard+Side*2.);
            const double Radius=FMath::Clamp(double(Part.Radius)*.20,6.,11.);
            auto* Hub=WheelJoints[Joint].Get();
            if(!Hub->GetStaticMesh())Hub->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Vehicles/WheelJoints/SM_Hub.SM_Hub")));
            Hub->SetRelativeTransform(FTransform(FRotationMatrix::MakeFromZ(Axis).ToQuat(),HubPosition,FVector(Radius,Radius,HubHalfLength*2)));
            for(int32 LinkIndex=0;LinkIndex<2;++LinkIndex)
            {
                const FVector Anchor(
                    FMath::Clamp(Part.Offset.X+(Centred?45.:LinkIndex?16.:-16.),Hull.Min.X+10.,Hull.Max.X-10.),
                    Centred?(LinkIndex?24.:-24.):Part.Offset.Y*.38,
                    FMath::Clamp(Part.Offset.Z+9.,Hull.Min.Z+8.,Hull.Max.Z-8.));
                const FVector End=Centred?Centre+Axis*(LinkIndex?Bounds.Max.Y-2.:Bounds.Min.Y+2.):HubPosition;
                const FVector LinkVector=End-Anchor;
                auto* Link=WheelJoints[Joint+LinkIndex+1].Get();
                if(!Link->GetStaticMesh())Link->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Vehicles/WheelJoints/SM_Link.SM_Link")));
                Link->SetRelativeTransform(FTransform(FRotationMatrix::MakeFromZ(LinkVector).ToQuat(),(Anchor+End)*.5,FVector(4,4,LinkVector.Size()+6.)));
            }
            Visible|=uint16(7u<<Joint);
            const double BrakeRadius=Part.Radius*.53;
            const FVector DiscPosition=HubPosition-Axis*Side*2.8;
            auto* Disc=WheelBrakes[Brake].Get();
            auto* Caliper=WheelBrakes[Brake+1].Get();
            if(!Disc->GetStaticMesh())
            {
                Disc->SetStaticMesh(Hub->GetStaticMesh());
                Caliper->SetStaticMesh(WheelJoints[Joint+1]->GetStaticMesh());
            }
            const FQuat Axle=FRotationMatrix::MakeFromZ(Axis).ToQuat();
            Disc->SetRelativeTransform(FTransform(Axle,DiscPosition,FVector(BrakeRadius,BrakeRadius,2.8)));
            const FVector CaliperPosition=DiscPosition+FVector::CrossProduct(Axis,FVector::UpVector)*(BrakeRadius*.83);
            Caliper->SetRelativeTransform(FTransform(Axle,CaliperPosition,FVector(BrakeRadius*.38,BrakeRadius*.28,7.5)));
            BrakesVisible|=uint8(3u<<Brake);
        }
    }
    for(int32 I=0;I<WheelJoints.Num();++I)WheelJoints[I]->SetVisibility((Visible&(1u<<I))!=0);
    for(int32 I=0;I<WheelBrakes.Num();++I)WheelBrakes[I]->SetVisibility((BrakesVisible&(1u<<I))!=0);
}
void ACRVehicle::DamageMechanicalParts(TOptional<FVector> ImpactPoint)
{
    if(HasJumpKartModel())return;
    const auto* M=HasMechanicalModel()?CRMovingFleet::Find(Kind):nullptr;
    if(!M&&Kind!=ECRVehicleKind::Nitro&&Kind!=ECRVehicleKind::Bike)return;
    TArray<int32,TInlineAllocator<8>> Trim,Major;
    if(M){for(int32 i=0;i<M->Count;++i)if(M->Parts[i].Type==2||M->Parts[i].Type==3)Major.Add(i);}
    else if(Kind==ECRVehicleKind::Bike){Trim={1,2};Major={8,10};}
    else{Trim={6,7,12};Major={8,9,10,11};}
    const uint8 Stage=uint8(FMath::Max(int32(ImpactCount),FMath::FloorToInt((1.f-Health/MaxHealth())*6.f)));
    uint32 Target=DetachedMechanical;
    auto RemoveOne=[&](const auto& Indices,bool MajorPart)
    {
        int32 Selected=INDEX_NONE,Wheel=INDEX_NONE;double Best=DBL_MAX;
        const FVector Hit=GetActorTransform().InverseTransformPosition(ImpactPoint.Get(GetActorLocation()));
        for(int32 I:Indices)
        {
            const bool Tyre=MajorPart&&(!M||M->Parts[I].Type==2);
            // Count missing wheels too. Suspension indices follow the original
            // tyre order, not the remaining visible pieces or the mesh index.
            if(Tyre)++Wheel;
            if(Target&(1u<<I))continue;
            const FVector Pivot=M?M->Parts[I].Offset:Parts[I]->GetRelativeLocation();
            if(Tyre)
            {
                if(!ImpactPoint.IsSet())continue;
                // In vehicle space the axle runs along Y. Allow small contact
                // offsets at the tread, and a wider arch on a failed mount only.
                // Crossing a health threshold elsewhere cannot shear this hub.
                const double Radius=M?M->Parts[I].Radius:45.;
                const bool Loose=SuspensionDamage(Wheel)>=.55f;
                const FVector Delta=Hit-Pivot;
                const double Reach=Radius*(Loose?1.35:1.)+8.;
                const double HalfWidth=Radius*(Loose?.80:.55)+8.;
                if(FMath::Abs(Delta.Y)>HalfWidth||
                   FMath::Square(Delta.X)+FMath::Square(Delta.Z)>FMath::Square(Reach))continue;
            }
            const double D=ImpactPoint.IsSet()?FVector::DistSquared(Hit,Pivot):0.;
            if(D<Best){Selected=I;Best=D;}
        }
        if(Selected==INDEX_NONE)return false;
        Target|=1u<<Selected;
        return true;
    };
    if(Health<=0){for(int32 i:Trim)Target|=1u<<i;for(int32 i:Major)Target|=1u<<i;}
    else if(Stage>LastDamageStage)
    {
        // Progression can permit a release, but the contact selects the part.
        if((Stage>=7||Kind==ECRVehicleKind::Klin||Kind==ECRVehicleKind::Tricycle||Kind==ECRVehicleKind::Armored||Kind==ECRVehicleKind::Muscle)&&Health<MaxHealth()*(MissingMechanicalWheels()==0?.25f:.12f)&&(Kind==ECRVehicleKind::Hover||MissingMechanicalWheels()<(Kind==ECRVehicleKind::Bike?1:2)))
        {if(!RemoveOne(Major,true))RemoveOne(Trim,false);}
        else if(Stage>=5&&!PanelDamageEnabled())RemoveOne(Trim,false);
    }
    LastDamageStage=Stage;const uint32 New=Target&~DetachedMechanical;
    if(New){DetachedMechanical=Target;BreakMechanicalParts(New,Driver?Driver->GetVelocity():GetVelocity());}
}
void ACRVehicle::BreakMechanicalParts_Implementation(uint32 Mask,FVector_NetQuantize Velocity)
{
    const auto* M=HasMechanicalModel()?CRMovingFleet::Find(Kind):nullptr;
    const auto& Components=M?MechanicalParts:Parts;
    const int32 Count=FMath::Min(M?M->Count:Components.Num(),31);
    Mask&=(1u<<Count)-1u;
    // Each exposed spring belongs to its adjacent wheel. Release the assembly
    // together so a broken wheel cannot leave its spring hanging in mid-air.
    if(M)for(int32 S=0;S<Count;++S)if(M->Parts[S].Type==6)
    {
        int32 Wheel=INDEX_NONE;float Best=MAX_flt;
        for(int32 I=0;I<Count;++I)if(M->Parts[I].Type==2)
        {const float D=FVector::DistSquared2D(M->Parts[I].Offset,M->Parts[S].Offset);if(D<Best){Best=D;Wheel=I;}}
        if(Wheel!=INDEX_NONE&&(Mask&(1u<<Wheel)))Mask|=1u<<S;
    }
    DetachedMechanical|=Mask;RefreshMechanicalParts();RefreshFleetPanels();
    Mask&=~SpawnedMechanicalDebris;SpawnedMechanicalDebris|=Mask;
    if(!HasAuthority())return;
    bool CueSent=false;
    for(int32 i=0;i<Count;++i)if(Mask&(1u<<i))
    {
        auto* Source=Components[i].Get();if(!Source->GetStaticMesh()||(M&&(M->Parts[i].Type==1||!CRVehicleVisualPolicy::ShowPart(Kind,M->Parts[i].Type))))continue;
        if(!CueSent&&Health>0){PanelTearFeedback(Source->GetComponentLocation());CueSent=true;}
        FActorSpawnParameters Spawn;Spawn.Owner=this;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Chunk=GetWorld()->SpawnActor<ACRPanelDebris>(Source->GetComponentLocation(),Source->GetComponentRotation(),Spawn);if(!Chunk)continue;
        Chunk->Tags.Add(TEXT("CR_MechanicalDebris"));Chunk->SetActorScale3D(Source->GetComponentScale());
        const bool Major=M?M->Parts[i].Type>=2:i>=8;Chunk->PartMass=Major?16.f:3.f;
        const bool Tyre=M&&M->Parts[i].Type==2;
        const FVector Out=(Source->GetComponentLocation()-GetActorLocation()).GetSafeNormal2D();
        const FVector AtPart=UsesRigidBody()?Collision->GetPhysicsLinearVelocityAtPoint(Source->GetComponentLocation()):FVector(Velocity);
        const FVector Launch=AtPart*(Tyre?.84f:.65f)+Out*(Major?200.f:130.f)+FVector(0,0,90);
        Chunk->LaunchPanel(Source->GetStaticMesh(),Launch,Kind==ECRVehicleKind::Bike,Color());
        if(Tyre)
        {
            const FVector Axle=Source->GetRightVector();
            const float Radius=FMath::Max(1.f,M->Parts[i].Radius*float(FMath::Abs(GetActorScale3D().Z)));
            const double Rate=FVector::DotProduct(AtPart,FVector::CrossProduct(Axle,GetActorUpVector()))/Radius;
            Chunk->Mesh->SetPhysicsAngularVelocityInRadians(Axle*FMath::Clamp(Rate,-32.,32.)+Out*1.7);
        }
        else Chunk->Mesh->SetPhysicsAngularVelocityInDegrees(Major?GetActorRightVector()*320.f:FMath::VRand()*160.f);
        Source->SetVisibility(false);
    }
}

