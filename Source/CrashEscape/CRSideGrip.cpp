#include "CRGame.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimSingleNodeInstance.h"

namespace
{
bool Live(UWorld* W){const auto* S=W->GetGameState<ACRGameState>();return S&&!S->bLobby&&!S->bOver&&!S->bWaitingForHost;}

// Fit the grip to the hull, not the outside of the tyres. The main body mesh is
// also available on dedicated servers; no render-buffer readback is needed.
FBox GripHull(const ACRVehicle* C)
{
    if(C->HasMechanicalModel()&&C->MechanicalParts.Num()&&C->MechanicalParts[0]->GetStaticMesh())
        return C->MechanicalParts[0]->GetStaticMesh()->GetBoundingBox().TransformBy(C->MechanicalParts[0]->GetComponentTransform().GetRelativeTransform(C->GetActorTransform()));
    return C->VisibleVehicleBounds().TransformBy(C->VisualRoot->GetComponentTransform().GetRelativeTransform(C->GetActorTransform()));
}
struct FGripVisual
{
    TWeakObjectPtr<ACRVehicle> Car;
    float Started=0;
    FTransform StartMesh,LastFreeMesh;
    bool bHaveFreeMesh=false;
    FBox Hull;
};
TMap<TWeakObjectPtr<ACRDriver>,FGripVisual> GripVisuals;

// Two-bone IK with an explicit bend plane prevents crossed elbows and backwards
// knees. Bone lengths are preserved, including when the target is out of reach.
void BendLimb(UPoseableMeshComponent* Pose,FName Upper,FName Lower,FName End,const FVector& Target,const FVector& Pole,float Blend)
{
    const FVector Root=Pose->GetBoneLocationByName(Upper,EBoneSpaces::WorldSpace);
    const FVector Joint=Pose->GetBoneLocationByName(Lower,EBoneSpaces::WorldSpace);
    const FVector Tip=Pose->GetBoneLocationByName(End,EBoneSpaces::WorldSpace);
    const float A=FVector::Distance(Root,Joint),B=FVector::Distance(Joint,Tip);
    if(A<1||B<1)return;
    const FVector Wanted=FMath::Lerp(Tip,Target,Blend);
    const FVector Axis=(Wanted-Root).GetSafeNormal();
    const float Length=FMath::Clamp(float(FVector::Distance(Wanted,Root)),FMath::Abs(A-B)+.2f,A+B-.2f);
    FVector Bend=(Pole-Axis*FVector::DotProduct(Pole,Axis)).GetSafeNormal();
    if(Bend.IsNearlyZero())Bend=FVector::CrossProduct(Axis,FVector::UpVector).GetSafeNormal();
    const float Along=(A*A-B*B+Length*Length)/(2*Length);
    const FVector Elbow=Root+Axis*Along+Bend*FMath::Sqrt(FMath::Max(0.f,A*A-Along*Along));
    auto Aim=[&](FName Bone,FVector From,FVector To)
    {
        const FQuat Q=FQuat::FindBetweenNormals(From.GetSafeNormal(),To.GetSafeNormal())*Pose->GetBoneRotationByName(Bone,EBoneSpaces::WorldSpace).Quaternion();
        Pose->SetBoneRotationByName(Bone,Q.Rotator(),EBoneSpaces::WorldSpace);
    };
    Aim(Upper,Joint-Root,Elbow-Root);
    const FVector NewJoint=Pose->GetBoneLocationByName(Lower,EBoneSpaces::WorldSpace);
    Aim(Lower,Pose->GetBoneLocationByName(End,EBoneSpaces::WorldSpace)-NewJoint,Root+Axis*Length-NewJoint);
}
}

bool ACRDriver::TrySideGrip(ACRVehicle* C)
{
    if(!HasAuthority())return false;
    auto Reject=[&](const FString& Reason)
    {
        PickupNotice=TEXT("Зацеп: ")+Reason;PickupNoticeUntil=Time()+2.5f;ForceNetUpdate();
        return false;
    };
    if(!HasSideGripSkill())return Reject(TEXT("приём доступен Панку"));
    if(bDead||!Live(GetWorld()))return Reject(TEXT("доступен во время матча"));
    if(Vehicle)return Reject(TEXT("сначала выйди из машины — E"));
    if(SideGrip.Car)return Reject(TEXT("F — спрыгнуть"));
    if(Time()<SideGripReadyAt)return Reject(FString::Printf(TEXT("перезарядка · %.1f с"),SideGripReadyAt-Time()));
    if(Time()<StaggerUntil)return Reject(TEXT("сначала дождись конца оглушения"));
    if(!IsValid(C))return Reject(TEXT("подойди к борту машины и нажми F"));
    if(C->Health<=0||C->bBombShattered)return Reject(TEXT("машина разбита"));
    if(C->IsPhasing()||C->IsTeleporting())return Reject(TEXT("дождись выхода машины из телепорта"));
    if(C->ShieldUntil>Time())return Reject(TEXT("машину защищает щит"));
    if(C->GetActorUpVector().Z<.65f)return Reject(TEXT("машина перевёрнута"));
    const FVector Local=C->GetActorTransform().InverseTransformPosition(GetActorLocation());
    const float Side=Local.Y>=0?1.f:-1.f;
    const FBox B=GripHull(C);
    const float Width=Side>0?B.Max.Y:-B.Min.Y;
    // The chassis collider is intentionally shortened between the axles. Using
    // it as the interaction zone excluded most of the visible door on compact cars.
    if(FMath::Abs(Local.X-B.GetCenter().X)>B.GetExtent().X*.72f||FMath::Abs(Local.Y)<Width*.65f)
        return Reject(TEXT("подойди сбоку, к двери или борту"));
    const float RailHeight=FMath::Clamp(float(B.Max.Z)-4.f,65.f,155.f);
    // Keep the capsule outside the hull for a safe release. The posed body can
    // lean inward without overlapping the car's collision when F is pressed again.
    const FVector Anchor(FMath::Clamp(float(Local.X),-60.f,60.f),Side*(Width+40),FMath::Max(35.f,RailHeight-34));
    if(FVector::DistSquared(Local,Anchor)>FMath::Square(180.f))return Reject(TEXT("подойди ближе к борту машины"));
    const FVector Point=C->GetActorTransform().TransformPosition(Anchor);
    FCollisionQueryParams Q(SCENE_QUERY_STAT(SideGripReach),false,this);Q.AddIgnoredActor(C);if(C->Driver)Q.AddIgnoredActor(C->Driver);
    FHitResult Hit;const auto Shape=FCollisionShape::MakeCapsule(32,80);
    const FVector Handhold=C->GetActorTransform().TransformPosition(Anchor+FVector(0,-Side*48,35));
    if(GetWorld()->LineTraceSingleByChannel(Hit,GetActorLocation()+FVector(0,0,35),Handhold,ECC_Visibility,Q))return Reject(TEXT("между тобой и машиной препятствие"));
    if(GetWorld()->SweepSingleByChannel(Hit,GetActorLocation(),Point,FQuat::Identity,ECC_Pawn,Shape,Q)
        ||GetWorld()->OverlapBlockingTestByChannel(Point,FQuat::Identity,ECC_Pawn,Shape,Q))return Reject(TEXT("с этой стороны недостаточно места"));
    // A side moving into the pedestrian is still a collision, not a free rescue.
    if(FVector::DotProduct(C->GetVelocity()-Super::GetVelocity(),C->GetActorRightVector()*Side)>450)return Reject(TEXT("машина движется прямо на тебя"));
    for(TActorIterator<ACRDriver> It(GetWorld());It;++It)
        if(It->SideGrip.Car==C&&It->SideGrip.Anchor.Y*Side>0)return Reject(TEXT("этот борт уже занят — попробуй другой"));
    SideGrip.Car=C;SideGrip.Anchor=Anchor;SideGrip.Until=Time()+2.f;
    GripPreviousVelocity=C->GetVelocity();GripHardTurnTime=0;
    RefreshSideGrip();SetActorLocation(Point,false,nullptr,ETeleportType::TeleportPhysics);UpdateSideGripPose();ForceNetUpdate();
    PickupNotice=TEXT("Зацеп · F или E — спрыгнуть");PickupNoticeUntil=SideGrip.Until;
    if(IsPlayerControlled())UE_LOG(LogTemp,Display,TEXT("CR_SIDE_GRIP_BEGIN kind=%d occupied=%d"),int(C->Kind),C->Driver?1:0);
    if(C->Driver){C->Driver->PickupNotice=TEXT("Соперник зацепился сбоку! Резкий поворот — стряхнуть");C->Driver->PickupNoticeUntil=SideGrip.Until;C->Driver->ForceNetUpdate();}
    return true;
}

void ACRDriver::UseSideGrip_Implementation(FVector_NetQuantizeNormal Direction)
{
    if(Direction.ContainsNaN())return;
    if(SideGrip.Car){ReleaseSideGrip(Direction);return;}
    if(!HasSideGripSkill()||bDead||Vehicle||!Live(GetWorld())||Time()<SideGripReadyAt||Time()<StaggerUntil){TrySideGrip(nullptr);return;}
    TArray<ACRVehicle*> Candidates;
    for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)
    {
        if(FVector::DistSquared(It->GetActorLocation(),GetActorLocation())<FMath::Square(650.f))Candidates.Add(*It);
    }
    if(Candidates.IsEmpty()){TrySideGrip(nullptr);return;}
    Candidates.Sort([&](const ACRVehicle& A,const ACRVehicle& B){return FVector::DistSquared(A.GetActorLocation(),GetActorLocation())<FVector::DistSquared(B.GetActorLocation(),GetActorLocation());});
    FString NearestReason;
    for(auto* C:Candidates)
    {
        if(TrySideGrip(C))return;
        if(NearestReason.IsEmpty())NearestReason=PickupNotice;
    }
    PickupNotice=NearestReason;PickupNoticeUntil=Time()+2.5f;ForceNetUpdate();
}

void ACRDriver::RefreshSideGrip()
{
    if(IsValid(SideGrip.Car))
    {
        if(!bSideGripApplied)
        {
            for(auto It=GripVisuals.CreateIterator();It;++It)if(!It.Key().IsValid())It.RemoveCurrent();
            auto& V=GripVisuals.FindOrAdd(this);V.Car=SideGrip.Car;V.Started=GetWorld()->GetTimeSeconds();
            V.StartMesh=V.bHaveFreeMesh?V.LastFreeMesh:GetMesh()->GetComponentTransform();V.Hull=GripHull(SideGrip.Car);
        }
        if(auto* AI=Cast<AAIController>(GetController()))AI->StopMovement();
        GetCharacterMovement()->RemoveRootMotionSource(FName(TEXT("FootDash")));
        GetCharacterMovement()->StopMovementImmediately();GetCharacterMovement()->DisableMovement();
        GetCapsuleComponent()->IgnoreActorWhenMoving(SideGrip.Car,true);
        AddTickPrerequisiteActor(SideGrip.Car);bSideGripApplied=true;
        if(GetNetMode()!=NM_DedicatedServer&&GetMesh()->GetSkeletalMeshAsset())
        {
            if(!SideGripPose)
            {
                SideGripPose=NewObject<UPoseableMeshComponent>(this,TEXT("SideGripPose"));
                SideGripPose->SetupAttachment(GetRootComponent());SideGripPose->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                SideGripPose->SetCanEverAffectNavigation(false);SideGripPose->SetReceivesDecals(false);SideGripPose->RegisterComponent();
            }
            SideGripPose->SetSkeletalMesh(GetMesh()->GetSkeletalMeshAsset());
            SideGripPose->SetRelativeTransform(GetMesh()->GetRelativeTransform());
            for(int I=0;I<GetMesh()->GetNumMaterials();++I)SideGripPose->SetMaterial(I,GetMesh()->GetMaterial(I));
            SideGripPose->CopyPoseFromSkeletalComponent(GetMesh());SideGripPose->SetVisibility(true);GetMesh()->SetVisibility(false);
            if(auto* Anim=GetMesh()->GetSingleNodeInstance())Anim->SetBlendSpacePosition(FVector::ZeroVector);
        }
    }
    else if(bSideGripApplied)
    {
        bSideGripApplied=false;
        GripVisuals.Remove(this);
        if(SideGripPose)SideGripPose->SetVisibility(false);
        GetCapsuleComponent()->ClearMoveIgnoreActors();
        if(!bDead&&!Vehicle)GetCharacterMovement()->SetMovementMode(MOVE_Falling);
        Refresh();
    }
}

void ACRDriver::ReleaseSideGrip(FVector Direction,bool Knocked)
{
    if(!HasAuthority()||!SideGrip.Car)return;
    auto* C=SideGrip.Car.Get();const float Side=SideGrip.Anchor.Y>=0?1.f:-1.f;
    FVector Out=IsValid(C)?C->GetActorRightVector()*Side:GetActorForwardVector();Out=Out.GetSafeNormal2D();
    FVector Heading=Direction.GetSafeNormal2D();
    // No input, or steering into the chassis, always releases to the safe outer side.
    if(Heading.IsNearlyZero())Heading=Out;
    else Heading=(Heading-Out*FMath::Min(0.f,float(FVector::DotProduct(Heading,Out)))+Out*.55f).GetSafeNormal2D();
    const FVector Travel=IsValid(C)?C->GetVelocity().GetClampedToMaxSize2D(1600)*.65f:FVector::ZeroVector;
    const FVector Velocity=Travel+Heading*(Knocked?270.f:650.f)+FVector(0,0,Knocked?260.f:420.f);
    const FVector P=GetActorLocation();
    if(IsValid(C))RemoveTickPrerequisiteActor(C);
    SideGrip=FCRSideGrip{};SideGripReadyAt=Time()+6.f;RefreshSideGrip();
    SideGripReleased(P,Velocity);ForceNetUpdate();
}

void ACRDriver::SideGripReleased_Implementation(FVector_NetQuantize Point,FVector_NetQuantize Velocity)
{
    // Explicit release reaches the owning client too; walking prediction must not
    // leave it in MOVE_None after the server has already jumped off.
    SideGrip=FCRSideGrip{};RefreshSideGrip();
    SetActorLocation(Point,false,nullptr,ETeleportType::TeleportPhysics);
    if(!bDead&&!Vehicle){GetCharacterMovement()->SetMovementMode(MOVE_Falling);LaunchCharacter(Velocity,true,true);}
}

bool ACRDriver::UpdateSideGrip(float Delta)
{
    auto* C=SideGrip.Car.Get();
    if(!IsValid(C))
    {
        if(bSideGripApplied){SideGrip=FCRSideGrip{};RefreshSideGrip();}
        if(HasSideGripSkill()&&!bDead&&!Vehicle&&GetNetMode()!=NM_DedicatedServer)
        {auto& V=GripVisuals.FindOrAdd(this);V.LastFreeMesh=GetMesh()->GetComponentTransform();V.bHaveFreeMesh=true;}
        return false;
    }
    if(!bSideGripApplied)RefreshSideGrip();
    const FVector Next=C->GetActorTransform().TransformPosition(SideGrip.Anchor);
    if(HasAuthority())
    {
        const FVector V=C->GetVelocity();
        const bool HardTurn=C->UsesRigidBody()&&FMath::Abs(C->Collision->GetPhysicsAngularVelocityInRadians().Z)>1.2f&&V.Size2D()>550;
        GripHardTurnTime=HardTurn?GripHardTurnTime+Delta:0;
        const bool Impact=(V-GripPreviousVelocity).Size()>460;GripPreviousVelocity=V;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(SideGripRide),false,this);Q.AddIgnoredActor(C);if(C->Driver)Q.AddIgnoredActor(C->Driver);
        FHitResult H;const bool Obstacle=GetWorld()->SweepSingleByChannel(H,GetActorLocation(),Next,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(32,80),Q);
        if(bDead||!Live(GetWorld())||Time()>=SideGrip.Until||C->Health<=0||C->IsPhasing()||C->IsTeleporting()||C->GetActorUpVector().Z<.5f||Impact||GripHardTurnTime>.12f||Obstacle)
        {ReleaseSideGrip(FVector::ZeroVector,Impact||GripHardTurnTime>.12f||Obstacle);return false;}
    }
    SetActorLocationAndRotation(Next,FRotator(0,C->GetActorRotation().Yaw+(SideGrip.Anchor.Y>0?-90:90),0),false,nullptr,ETeleportType::TeleportPhysics);
    UpdateSideGripPose();return true;
}

void ACRDriver::UpdateSideGripPose()
{
    if(!SideGripPose||!SideGrip.Car)return;
    GetMesh()->SetVisibility(false);SideGripPose->SetVisibility(true);
    auto* V=GripVisuals.Find(this);if(!V)return;
    auto* C=SideGrip.Car.Get();const float Side=SideGrip.Anchor.Y>0?1.f:-1.f;
    const float Age=GetWorld()->GetTimeSeconds()-V->Started;
    const float Arrive=FMath::SmoothStep(0.f,.22f,Age);
    const float Hands=FMath::SmoothStep(0.f,.18f,Age),Feet=FMath::SmoothStep(.06f,.30f,Age);
    const FQuat Facing=C->GetActorQuat()*FRotator(-8,Side>0?-90:90,0).Quaternion();
    const FTransform BodyPose(Facing,GetActorLocation()-C->GetActorRightVector()*Side*28);
    // CharacterMovement may still smooth the hidden source mesh after replication.
    // The held pose uses its bind offset so those corrections cannot slide hands.
    const FTransform BindOffset(FRotator(0,-90,0),FVector(0,0,-90.15f),GetMesh()->GetRelativeScale3D());
    const FTransform Desired=BindOffset*BodyPose;
    FTransform Visual;
    Visual.Blend(V->StartMesh,Desired,Arrive);
    SideGripPose->SetWorldTransform(Visual);
    SideGripPose->CopyPoseFromSkeletalComponent(GetMesh());
    const float Width=Side>0?V->Hull.Max.Y:-V->Hull.Min.Y;
    const float RailHeight=FMath::Clamp(float(V->Hull.Max.Z)-4.f,65.f,155.f);
    const auto& Ref=GetMesh()->GetSkeletalMeshAsset()->GetRefSkeleton();
    for(int I=0;I<Ref.GetNum();++I)
    {
        const FString Name=Ref.GetBoneName(I).ToString().ToLower();
        const bool Foot=Name==TEXT("foot_l")||Name==TEXT("foot_r")||Name.EndsWith(TEXT("leftfoot"))||Name.EndsWith(TEXT("rightfoot"));
        if(!(Foot||Name.EndsWith(TEXT("lefthand"))||Name.EndsWith(TEXT("righthand"))||Name==TEXT("hand_l")||Name==TEXT("hand_r")))continue;
        const int Lower=Ref.GetParentIndex(I),Upper=Lower>=0?Ref.GetParentIndex(Lower):-1;if(Upper<0)continue;
        const bool Left=Name.Contains(TEXT("left"))||Name.EndsWith(TEXT("_l"));
        const float Across=(Left?-1.f:1.f)*Side;
        const FVector Target=C->GetActorTransform().TransformPosition(FVector(SideGrip.Anchor.X+Across*(Foot?18:24),Foot?Side*(Width+(Left?0:12)):Side*Width*.75f,Foot?RailHeight-(Left?88:103):RailHeight+2));
        const FVector Pole=C->GetActorTransform().TransformVectorNoScale(Foot?FVector(Across*35,Side*12,-15):FVector(Across*24,Side*25,-55));
        BendLimb(SideGripPose,Ref.GetBoneName(Upper),Ref.GetBoneName(Lower),Ref.GetBoneName(I),Target,Pole,Foot?Feet:Hands);
        if(I+1<Ref.GetNum()&&Ref.GetParentIndex(I+1)==I)
        {
            const FName Bone=Ref.GetBoneName(I);
            const FVector Tip=SideGripPose->GetBoneLocationByName(Ref.GetBoneName(I+1),EBoneSpaces::WorldSpace)-SideGripPose->GetBoneLocationByName(Bone,EBoneSpaces::WorldSpace);
            const FVector AlongRail=C->GetActorTransform().TransformVectorNoScale(FVector(0,-Side,Foot?-.1f:-.05f));
            const FQuat Rotation=SideGripPose->GetBoneRotationByName(Bone,EBoneSpaces::WorldSpace).Quaternion();
            const FQuat Adjust=FQuat::FindBetweenNormals(Tip.GetSafeNormal(),AlongRail.GetSafeNormal());
            SideGripPose->SetBoneRotationByName(Bone,FQuat::Slerp(Rotation,Adjust*Rotation,Foot?Feet:Hands).Rotator(),EBoneSpaces::WorldSpace);
        }
    }
}
