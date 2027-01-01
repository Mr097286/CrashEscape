#include "CRGame.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "CRBowl.h"
#include "CRConceptBowl.h"
#include "CRWorkshopStart.h"
#include "EngineUtils.h"

bool ACRVehicle::RestoreToArenaIfNeeded(float Delta)
{
    if(bOnFoundryGrid||!HasAuthority()||Health<=0||!UsesRigidBody())return false;
    const FVector Start=GetActorLocation();const float D=ACRBowl::BoundaryDistance(Start);
    const bool Concept=CRConceptBowl::IsActive(GetWorld());
    const bool Workshop=CRWorkshopStart::Active(GetWorld());
    auto GroundHeight=[Workshop,Concept](const FVector& P){return Workshop?0.f:Concept?CRConceptBowl::HeightAt(P):ACRBowl::HeightAt(P);};
    const bool Below=Start.Z<GroundHeight(Start)-500;
    OutsideArenaTime=D>ACRBowl::OuterApron+2000?OutsideArenaTime+Delta:0;
    if(!Below&&OutsideArenaTime<2)return false;
    // Test worlds and vehicle previews have no arena and must keep their own bounds.
    if(!TActorIterator<ACRBowl>(GetWorld()))return false;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(ArenaSafetyReturn),false,this);if(Driver)Q.AddIgnoredActor(Driver);
    const FCollisionObjectQueryParams GroundObjects(ECC_WorldStatic);
    const FVector Centre=ACRBowl::ClampToArena(Start,-(ACRBowl::OuterApron-800));
    for(int32 Attempt=0;Attempt<25;++Attempt)
    {
        const float Angle=(Attempt-1)*PI/4,Radius=Attempt==0?0:450.f*(1+(Attempt-1)/8);
        FVector P=Centre+FVector(FMath::Cos(Angle),FMath::Sin(Angle),0)*Radius;
        if(ACRBowl::BoundaryDistance(P)>ACRBowl::OuterApron-400)continue;
        const float Z=GroundHeight(P);FHitResult H;
        if(!GetWorld()->LineTraceSingleByObjectType(H,FVector(P.X,P.Y,Z+150),FVector(P.X,P.Y,Z-150),GroundObjects,Q)||H.ImpactNormal.Z<.8f)continue;
        P=H.ImpactPoint+FVector(0,0,WheelBottom()+12);
        const FQuat Rotation=FRotationMatrix::MakeFromZX(H.ImpactNormal,FRotator(0,GetActorRotation().Yaw,0).Vector()).ToQuat();
        if(GetWorld()->OverlapBlockingTestByChannel(P,Rotation,ECC_PhysicsBody,FCollisionShape::MakeBox(Collision->GetScaledBoxExtent()+FVector(5)),Q))continue;
        if(GetWorld()->OverlapBlockingTestByChannel(P+Rotation.RotateVector(CabinCollision->GetRelativeLocation()),Rotation,ECC_PhysicsBody,FCollisionShape::MakeBox(CabinCollision->GetScaledBoxExtent()+FVector(5)),Q))continue;
        Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        SetActorLocationAndRotation(P,Rotation,false,nullptr,ETeleportType::TeleportPhysics);
        SetDriveInput(0,0);LastPhysicsVelocity=FVector::ZeroVector;OutsideArenaTime=0;
        TeleportDropExpires=0;TeleportFallSpeed=0;bTeleportAirborne=false;
        if(Driver){Driver->PickupNotice=TEXT("Возврат на трассу");Driver->PickupNoticeUntil=Driver->Time()+2;}
        ForceNetUpdate();return true;
    }
    return false;
}

bool ACRVehicle::RecoverUpright(bool Quick)
{
    // Circuit bots must not inherit derby AI's unstuck teleport. The race
    // owns any off-course return. Manual player recovery remains available.
    if(bOnFoundryGrid&&Driver&&Driver->bBot)return false;
    const auto* State=GetWorld()->GetGameState<ACRGameState>();
    const float Now=GetWorld()->GetTimeSeconds();
    if(!HasAuthority()||!Driver||Driver->bDead||Health<=0||IsPhasing()||IsTeleporting()||!UsesRigidBody()||!Collision->IsSimulatingPhysics()
        ||!State||State->bOver||State->bWaitingForHost||State->bLobby||State->IsStarting()||Now<RecoveryReadyAt)return false;
    const FVector Velocity=GetVelocity();
    if(Velocity.Size()>(Quick?350.f:150.f))return false;
    if(Quick&&(GetActorUpVector().Z>.60f||FMath::Abs(Velocity.Z)>135.f||Collision->GetPhysicsAngularVelocityInRadians().Size()>1.6f))return false;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(RecoverVehicle),false,this);Q.AddIgnoredActor(Driver);
    FCollisionObjectQueryParams GroundObjects(ECC_WorldStatic);
    const FVector Start=GetActorLocation();
    const FVector Scale=GetActorScale3D();
    const FVector Facing=FRotator(0,GetActorRotation().Yaw,0).Vector();
    const auto* Shell=FindComponentByTag<UStaticMeshComponent>(TEXT("CR_FleetShellCollision"));
    double QuickGroundZ=0;
    if(Quick)
    {
        // Do not pull a tumbling car out of its jump. Its hull must already be
        // near static ground, and the recovered pose must have wheel support.
        double Bottom=Collision->Bounds.GetBox().Min.Z;
        if(CabinCollision->GetCollisionEnabled()!=ECollisionEnabled::NoCollision)
            Bottom=FMath::Min(Bottom,CabinCollision->Bounds.GetBox().Min.Z);
        if(Shell)Bottom=FMath::Min(Bottom,Shell->Bounds.GetBox().Min.Z);
        FHitResult Beneath;
        if(!GetWorld()->LineTraceSingleByObjectType(Beneath,Start,FVector(Start.X,Start.Y,Bottom-35.),GroundObjects,Q)
            ||Beneath.bStartPenetrating||Beneath.ImpactNormal.Z<.72f)return false;
        QuickGroundZ=Beneath.ImpactPoint.Z;
    }
    const bool NeedsClearance=!Quick&&Driver->bBot&&GetActorUpVector().Z>.65f;
    constexpr int32 Candidates=17;
    for(int32 Attempt=0;Attempt<Candidates;++Attempt)
    {
        // A bot stalled upright should try moving clear first. A rollover can
        // still recover in place, as can the player's manual return.
        const int32 Index=NeedsClearance?(Attempt+1)%Candidates:Attempt;
        const float Angle=(Index-1)*PI/4;
        const float Radius=Index==0?0.f:Quick?(Index<=8?95.f:170.f):(Index<=8?450.f:750.f);
        FVector Point=Start+FVector(FMath::Cos(Angle),FMath::Sin(Angle),0)*Radius;
        FHitResult Ground;
        const FVector TraceTop=Quick?FVector(Point.X,Point.Y,QuickGroundZ+60.):Point+FVector(0,0,150);
        const FVector TraceBottom=Quick?FVector(Point.X,Point.Y,QuickGroundZ-85.):Point-FVector(0,0,500);
        if(!GetWorld()->LineTraceSingleByObjectType(Ground,TraceTop,TraceBottom,GroundObjects,Q)
            ||Ground.bStartPenetrating||Ground.ImpactNormal.Z<.82f)continue;
        Point=Ground.ImpactPoint+FVector(0,0,WheelBottom()*FMath::Abs(Scale.Z)/Ground.ImpactNormal.Z);
        if(FMath::Abs(Point.Z-Start.Z)>(Quick?180.f:250.f))continue;
        const FVector Heading=NeedsClearance&&Radius>0?(Point-Start).GetSafeNormal2D():Facing;
        const FQuat Rotation=FRotationMatrix::MakeFromZX(Ground.ImpactNormal,Heading).ToQuat();
        const FTransform Pose(Rotation,Point,Scale);
        bool Supported=true;
        double Lift=-70;
        for(int32 i=0;i<WheelCount();++i)
        {
            const FVector Foot=Pose.TransformPosition(PhysicsContact(i));FHitResult Support;
            if(!GetWorld()->LineTraceSingleByObjectType(Support,Foot+FVector(0,0,70),Foot-FVector(0,0,70),GroundObjects,Q)||Support.ImpactNormal.Z<.8f){Supported=false;break;}
            Lift=FMath::Max(Lift,Support.ImpactPoint.Z-Foot.Z);
        }
        if(!Supported)continue;
        Point.Z+=Lift+3.f;
        const FVector Cabin=Point+Rotation.RotateVector(CabinCollision->GetRelativeLocation()*Scale);
        if(GetWorld()->OverlapBlockingTestByChannel(Point,Rotation,ECC_PhysicsBody,FCollisionShape::MakeBox(Collision->GetScaledBoxExtent()+FVector(5)),Q))continue;
        if(GetWorld()->OverlapBlockingTestByChannel(Cabin,Rotation,ECC_PhysicsBody,FCollisionShape::MakeBox(CabinCollision->GetScaledBoxExtent()+FVector(5)),Q))continue;
        if(Quick&&Shell&&Shell->GetStaticMesh())
        {
            // The integrated hull extends beyond the suspension belly box.
            const FBox Bounds=Shell->GetStaticMesh()->GetBoundingBox();
            const FVector Centre=Point+Rotation.RotateVector(Bounds.GetCenter()*Scale);
            if(GetWorld()->OverlapBlockingTestByChannel(Centre,Rotation,ECC_PhysicsBody,
                FCollisionShape::MakeBox(Bounds.GetExtent()*Scale.GetAbs()+FVector(3)),Q))continue;
        }
        if(Radius>0)
        {
            // Sweep from clear space. A sweep starting inside a rail reports
            // penetration for every exit, even when the next position is free.
            const FVector Probe(0,0,60);
            FHitResult Wall;
            if(GetWorld()->SweepSingleByObjectType(Wall,Point+Probe,Start+Probe,FQuat::Identity,GroundObjects,FCollisionShape::MakeSphere(30),Q))
            {
                const FVector Away=(Point-Start).GetSafeNormal2D();
                if(FVector::DistSquared2D(Wall.Location,Start)>FMath::Square(72.f)||FVector::DotProduct(Wall.ImpactNormal,Away)<.45f)continue;
            }
        }
        SetDriveInput(0,0);
        if(Quick)bHandbrake=false;
        Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        SetActorLocationAndRotation(Point,Rotation,false,nullptr,ETeleportType::TeleportPhysics);
        LastPhysicsVelocity=LastPhysicsSpin=FVector::ZeroVector;
        Collision->WakeAllRigidBodies();
        RecoveryReadyAt=Now+15;ForceNetUpdate();return true;
    }
    return false;
}
void ACRDriver::SetRecoveryHeld_Implementation(bool Held)
{
    if(!Held){RecoveryStartedAt=-1;RecoveryCar.Reset();return;}
    if(RecoveryStartedAt>=0||!Vehicle||bDead||Vehicle->IsPhasing()||Vehicle->IsTeleporting()||Vehicle->Health<=0||Time()<Vehicle->RecoveryReadyAt||Vehicle->GetVelocity().Size()>150)return;
    RecoveryCar=Vehicle;RecoveryStartedAt=Time();ForceNetUpdate();
}
void ACRDriver::RequestQuickRecovery_Implementation()
{
    if(!Vehicle||bDead||Vehicle->Driver!=this||Vehicle->GetActorUpVector().Z>.60f||Time()<Vehicle->RecoveryReadyAt||Time()<NextQuickRecoveryRequest)return;
    NextQuickRecoveryRequest=Time()+.35;
    if(!Vehicle->RecoverUpright(true))return;
    SetRecoveryHeld(false);
    PickupNotice=TEXT("Машина перевёрнута на колёса");
    PickupNoticeUntil=Time()+2.5f;
    ForceNetUpdate();
}
void ACRDriver::UpdateRecovery()
{
    if(RecoveryStartedAt<0)return;
    const auto* State=GetWorld()->GetGameState<ACRGameState>();
    if(!Vehicle||Vehicle!=RecoveryCar.Get()||bDead||!State||State->bOver||State->bWaitingForHost||Vehicle->GetVelocity().Size()>150||FMath::Abs(Vehicle->ThrottleInput)>.05f)
    {SetRecoveryHeld(false);return;}
    if(Time()-RecoveryStartedAt<2)return;
    const bool Recovered=Vehicle->RecoverUpright();SetRecoveryHeld(false);
    PickupNotice=Recovered?TEXT("Машина возвращена · Прочность сохранена"):TEXT("Недостаточно места для возврата машины");PickupNoticeUntil=Time()+2.5f;ForceNetUpdate();
}
void ACRController::QuickRecoveryPressed()
{
    if(Menu.IsValid()||bUICursor)return;
    if(auto* Driver=Cast<ACRDriver>(GetPawn());Driver&&Driver->Vehicle&&!Driver->bDead)
        Driver->RequestQuickRecovery();
}
void ACRController::UpdateMatchCues()
{
    auto* D=Cast<ACRDriver>(GetPawn());
    const bool Held=D&&!D->bDead&&D->Vehicle&&!Menu.IsValid()&&!bUICursor&&IsInputKeyDown(EKeys::R);
    if(Held!=bRecoveryKeyHeld){bRecoveryKeyHeld=Held;if(D)D->SetRecoveryHeld(Held);}
    const auto* State=GetWorld()->GetGameState<ACRGameState>();
    const bool Finale=!bMenuMap&&State&&State->FinalThreeAt>0&&!State->bOver;
    if(Finale!=bFinalMusic)
    {
        bFinalMusic=Finale;
        if(Finale){MenuMusic->SetPitchMultiplier(1.1f);MenuMusic->FadeIn(1.f,.65f);}
        else if(!bMenuMap)MenuMusic->FadeOut(1.f,0);
    }
}
