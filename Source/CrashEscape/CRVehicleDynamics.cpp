#include "CRGame.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "CRMovingFleetData.h"
#include "CRJumpKartData.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"

void ACRVehicle::LandingImpact(float Speed)
{
    // Suspension absorbs a landing over several frames instead of snapping the shell upright.
    SuspensionSpeed=-FMath::Clamp(Speed*.16f,0.f,140.f);
}
void ACRVehicle::UpdateChassisMotion(float Delta)
{
    const auto* Move=Driver->GetCharacterMovement();
    const bool Air=Move->IsFalling();
    const float Step=FMath::Min(Delta,.05f);
    const FVector Velocity=Driver->GetVelocity();
    const FVector Accel=bHaveChassisSample?GetActorQuat().UnrotateVector((Velocity-PreviousChassisVelocity)/FMath::Max(.001f,Delta)):FVector::ZeroVector;
    const float YawRate=bHaveChassisSample?FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(PreviousChassisYaw,Driver->GetActorRotation().Yaw))/FMath::Max(.001f,Delta):0;
    const float Forward=FVector::DotProduct(Velocity,Driver->GetActorForwardVector());
    const float Steering=FMath::Abs(Forward)>80?FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan(250.f*YawRate/Forward)),-27.f,27.f):0;
    FrontSteerAngle=FMath::FInterpTo(FrontSteerAngle,Steering,Step,10);
    // The fitted tyre plane already includes real road banking. Add only
    // the residual suspension motion for character-driven chassis.
    LoadTransfer=FMath::RInterpTo(LoadTransfer,Air?FRotator::ZeroRotator:FRotator(FMath::Clamp(Accel.X*.0016f,-3.5f,3.5f),0,FMath::Clamp(-Accel.Y*.00125f,-2.5f,2.5f)),Step,7);
    PreviousChassisVelocity=Velocity;PreviousChassisYaw=Driver->GetActorRotation().Yaw;bHaveChassisSample=true;
    FRotator Pose=VisualRoot->GetRelativeRotation();
    if(Air)
    {
        // Attitude and angular momentum survive the lip, including signed side tilt.
        if(!bChassisAirborne)
        {
            ChassisRate.Pitch=FMath::Clamp(ChassisRate.Pitch,-40.f,40.f);
            ChassisRate.Roll=FMath::Clamp(ChassisRate.Roll,-100.f,100.f);
        }
        Pose.Pitch=FMath::Clamp(Pose.Pitch+ChassisRate.Pitch*Step,-65.f,65.f);
        Pose.Roll=FMath::Clamp(Pose.Roll+ChassisRate.Roll*Step,-75.f,75.f);
        ChassisRate*=FMath::Exp(-.4f*Step);
        GroundVisualOffset=FMath::VInterpTo(GroundVisualOffset,FVector::ZeroVector,Step,6.f);
    }
    else
    {
        FVector Normal=Move->CurrentFloor.IsWalkableFloor()?Move->CurrentFloor.HitResult.ImpactNormal:FVector::UpVector;
        // Fit the support plane beneath the real wheel positions, rather than a
        // single upright character capsule. Diagonal approaches now bank naturally.
        TArray<FVector> Samples;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(ChassisSupport),false,this);Params.AddIgnoredActor(Driver);
        for(int32 i=0;i<WheelCount();++i)
        {
        if(HasJumpKartModel()?(DetachedModules&(1u<<CRJumpKart::WheelIndices[i])):IsMechanicalWheelMissing(i))continue;
            const FVector Local=HasMechanicalModel()?MechanicalContact(i):HasJumpKartModel()?JumpKartWheelContact(i):HasTrapPickupModel()?TrapPickupWheelContact(i):HasImportedVehicleModel()?ImportedVehicleContact(i):FVector(i/2? -135:135,i%2?115:-115,-WheelBottom());
            const FVector P=GetActorTransform().TransformPosition(Local);
            FHitResult Hit;
            if(GetWorld()->LineTraceSingleByObjectType(Hit,P+FVector(0,0,150),P-FVector(0,0,180),FCollisionObjectQueryParams(ECC_WorldStatic),Params)&&Hit.ImpactNormal.Z>.65f)
                Samples.Add(GetActorTransform().InverseTransformPosition(Hit.ImpactPoint));
        }
        if(Samples.Num()>=3)
        {
            FVector Mean=FVector::ZeroVector;for(const FVector& P:Samples)Mean+=P;Mean/=Samples.Num();
            double XX=0,YY=0,XY=0,XZ=0,YZ=0;
            for(FVector P:Samples){P-=Mean;XX+=P.X*P.X;YY+=P.Y*P.Y;XY+=P.X*P.Y;XZ+=P.X*P.Z;YZ+=P.Y*P.Z;}
            const double Det=XX*YY-XY*XY;
            if(Det>1)
            {
                const FVector WheelNormal=GetActorQuat().RotateVector(FVector(-(XZ*YY-YZ*XY)/Det,-(YZ*XX-XZ*XY)/Det,1).GetSafeNormal());
                if(WheelNormal.Z>.65f)Normal=WheelNormal;
            }
        }
        const FQuat WorldPose=FRotationMatrix::MakeFromZX(Normal,Driver->GetActorForwardVector()).ToQuat()*MechanicalLean().Quaternion();
        const FRotator Target=(GetActorQuat().Inverse()*WorldPose).Rotator()+LoadTransfer;
        const FRotator Before=Pose;
        Pose=FMath::RInterpTo(Pose,Target,Step,bChassisAirborne?5.f:10.f);
        const FRotator Rate=(Pose-Before).GetNormalized()*(1.f/FMath::Max(Step,.001f));
        ChassisRate=FMath::RInterpTo(ChassisRate,Rate,Step,12.f);
        VisualRoot->SetRelativeRotation(Pose);
        VisualRoot->SetRelativeLocation(GroundVisualOffset);SettleWheels(Step);
        GroundVisualOffset=VisualRoot->GetRelativeLocation();
        if(bChassisAirborne&&GetLocalRole()==ROLE_SimulatedProxy)LandingImpact(400);
    }
    // Damped spring, substepped to remain stable at low frame rates.
    for(float Left=Step;Left>0;)
    {
        const float Dt=FMath::Min(Left,1.f/120);Left-=Dt;
        SuspensionSpeed+=(-150.f*SuspensionOffset-15.f*SuspensionSpeed)*Dt;
        SuspensionOffset=FMath::Clamp(SuspensionOffset+SuspensionSpeed*Dt,-8.f,5.f);
    }
    VisualRoot->SetRelativeRotation(Pose);
    VisualRoot->SetRelativeLocation(GroundVisualOffset+FVector(0,0,SuspensionOffset));
    bChassisAirborne=Air;
}

void ACRVehicle::UpdateWheelSuspension(float Delta)
{
    if(Kind==ECRVehicleKind::Hover||(Health<=0&&!IsCritical()))return;
    const bool Air=Driver&&Driver->GetCharacterMovement()->IsFalling();
    const auto* Model=HasMechanicalModel()?CRMovingFleet::Find(Kind):nullptr;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(WheelSuspension),false,this);if(Driver)Q.AddIgnoredActor(Driver);
    int32 Wheel=0;
    for(int32 i=0;i<(Model?Model->Count:HasJumpKartModel()?4:WheelCount());++i)
    {
        if(Model&&Model->Parts[i].Type!=2)continue;
        const int32 Slot=Wheel++;
        if(Slot>=4)break;
        UStaticMeshComponent* Part=nullptr;FVector Base,Contact;
        if(Model){Part=MechanicalParts[i];Base=Model->Parts[i].Offset;Contact=Model->Contacts[Slot];}
        else if(HasJumpKartModel())
        {
            const int32 Index=CRJumpKart::WheelIndices[i];Part=JumpKartParts[Index];Base=CRJumpKart::Parts[Index].Offset;
            Base.Z=-75.f-CRJumpKart::Parts[Index].MinZ;Contact=JumpKartWheelContact(i);
        }
        else
        {
            const int32 Index=Kind==ECRVehicleKind::Bike?(i?10:8):8+i;Part=Parts[Index];
            Base=FVector((Kind==ECRVehicleKind::Bike?(i?-125:125):(i/2?-135:135)),Kind==ECRVehicleKind::Bike?0:(i%2?115:-115),Kind==ECRVehicleKind::Bike?-25:-30);
            Contact=FVector(Base.X,Base.Y,-WheelBottom());
        }
        float Travel=0;
        if(UsesRigidBody())Travel=WheelTravel[Slot];
        else if(Driver)
        {
            Travel=-10;
            if(!Air)
            {
                const FTransform T=VisualRoot->GetComponentTransform();const FVector P=T.TransformPosition(Contact);FHitResult Hit;
                if(GetWorld()->LineTraceSingleByObjectType(Hit,P+FVector(0,0,45),P-FVector(0,0,60),FCollisionObjectQueryParams(ECC_WorldStatic),Q)&&Hit.ImpactNormal.Z>.65f)
                    Travel=FMath::Clamp(float(T.InverseTransformPosition(Hit.ImpactPoint).Z-Contact.Z),-12.f,HasJumpKartModel()?14.f:6.f);
            }
        }
        // Contact responds quickly; the shell carries the slower damped spring motion.
        if(!UsesRigidBody())WheelTravel[Slot]=FMath::FInterpTo(WheelTravel[Slot],Travel,Delta,Air?7.f:35.f);
        float PoseTravel=WheelTravel[Slot];
        if(UsesRigidBody()&&Model&&CRMovingFleet::IsIntegrated(Kind)&&Part->GetStaticMesh())
        {
            const double Bump=Kind==ECRVehicleKind::Jumper?22.:12.;
            const double Droop=Kind==ECRVehicleKind::Jumper?24.:14.;
            PoseTravel=FMath::Clamp(double(PoseTravel),-Droop,Bump);
            if(IsMechanicalWheelMissing(Slot))
            {
                // Keep the remaining hub at its last suspension position.
                PoseTravel=FMath::Clamp(Part->GetRelativeLocation().Z-Base.Z,-Droop,Bump);
            }
            else if(const FVector Up=GetActorUpVector();Up.Z>.25f)
            {
                // Re-evaluate contact in the completed Chaos pose. Probe the
                // tyre's stroke below the axle, where the actual road must be.
                const FTransform T=VisualRoot->GetComponentTransform();
                const double Scale=FMath::Max(.01,FMath::Abs(T.GetScale3D().Z));
                const double Radius=Model->Parts[i].Radius;
                const FVector Centre=T.TransformPosition(Base);
                const FVector Tread=Centre-Up*(Radius*Scale);
                const FVector Start=Tread+Up*(FMath::Min(Radius,Bump+12.)*Scale);
                const FVector End=Tread-Up*((Droop+8.)*Scale);
                FHitResult Hit;
                FCollisionQueryParams RoadQuery(Q);
                const FCollisionObjectQueryParams RoadObjects(ECC_WorldStatic);
                bool OnRoad=GetWorld()->LineTraceSingleByObjectType(Hit,Start,End,RoadObjects,RoadQuery);
                for(int32 Retry=0;OnRoad&&Retry<3;++Retry)
                {
                    const auto* Surface=Hit.GetComponent();
                    if(!Surface||!Surface->ComponentHasTag(TEXT("CR_ArenaBarrier")))break;
                    RoadQuery.AddIgnoredComponent(Surface);
                    OnRoad=GetWorld()->LineTraceSingleByObjectType(Hit,Start,End,RoadObjects,RoadQuery);
                }
                if(OnRoad&&!Hit.bStartPenetrating&&Hit.ImpactNormal.Z>.28f)
                {
                    const double AlongUp=FVector::DotProduct(Hit.ImpactNormal,Up);
                    if(AlongUp>.45)
                    {
                        const double Axial=FMath::Abs(FVector::DotProduct(Hit.ImpactNormal,Part->GetComponentQuat().GetAxisY()));
                        const double Radial=FMath::Sqrt(FMath::Max(0.,1.-Axial*Axial));
                        const double HalfWidth=Part->GetStaticMesh()->GetBoundingBox().GetExtent().Y;
                        const double Shoulder=FMath::Min(Radius,HalfWidth)*.25;
                        const double Support=Scale*((Radius-Shoulder)*Radial+(HalfWidth-Shoulder)*Axial+Shoulder);
                        const double Required=(Support-FVector::DotProduct(Centre-Hit.ImpactPoint,Hit.ImpactNormal))/(AlongUp*Scale);
                        PoseTravel=FMath::Clamp(Required,-Droop,Bump);
                    }
                }
            }
        }
        Part->SetRelativeLocation(Base+FVector(0,0,PoseTravel));
        if(Model&&Kind==ECRVehicleKind::Jumper&&CRMovingFleet::IsIntegrated(Kind))
        {
            int32 SpringSlot=0;
            for(int32 J=0;J<Model->Count;++J)if(Model->Parts[J].Type==6)
            {
                if(SpringSlot++!=Slot)continue;
                const float H=FMath::Max(10.f,Model->Parts[J].Radius);
                MechanicalParts[J]->SetRelativeScale3D(FVector(1,1,FMath::Clamp(1-PoseTravel/H,.25f,1.8f)));
                MechanicalParts[J]->SetRelativeLocation(Model->Parts[J].Offset+FVector(0,0,PoseTravel*.5f));
                MechanicalParts[J]->SetVisibility(!IsMechanicalWheelMissing(Slot));
            }
        }
        if(HasJumpKartModel())
        {
            const int32 Spring=i+6;const float Extension=WheelTravel[Slot];
            JumpKartParts[Spring]->SetRelativeScale3D(FVector(1,1,1-Extension/110.f));
            JumpKartParts[Spring]->SetRelativeLocation(CRJumpKart::Parts[Spring].Offset+FVector(0,0,Extension*.5f));
        }
    }
    // The rotor, caliper and hub share the visible wheel's completed pose.
    // Updating them during the drive tick leaves a full frame of separation.
    if(Model&&UsesRigidBody())UpdateWheelJoints();
}
