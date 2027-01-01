#include "CRMovingFleetData.h"
#include "CRGame.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/SpringArmComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"

void ACRVehicle::CreateSpecialMotion()
{
    TrackLinks=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("TrackLinks"));TrackLinks->SetupAttachment(VisualRoot);TrackLinks->SetCollisionEnabled(ECollisionEnabled::NoCollision);TrackLinks->SetCanEverAffectNavigation(false);TrackLinks->SetVisibility(false);
    for(int I=0;I<4;++I){auto* C=CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("TrackRoller_%d"),I));C->SetupAttachment(VisualRoot);C->SetCollisionEnabled(ECollisionEnabled::NoCollision);C->SetCanEverAffectNavigation(false);C->SetVisibility(false);TrackRollers.Add(C);}
    for(int32 i=0;i<2;++i){auto* C=CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("FoldingWing%d"),i));C->SetupAttachment(VisualRoot);C->SetCollisionEnabled(ECollisionEnabled::NoCollision);C->SetCanEverAffectNavigation(false);C->SetVisibility(false);FoldingWings.Add(C);}
}
void ACRVehicle::RefreshSpecialMotion()
{
    const bool Tracks=Kind==ECRVehicleKind::Ram;
    while(TrackRollers.Num()<4){auto* C=NewObject<UStaticMeshComponent>(this);AddInstanceComponent(C);C->SetupAttachment(VisualRoot);C->SetCollisionEnabled(ECollisionEnabled::NoCollision);C->SetCanEverAffectNavigation(false);C->RegisterComponent();TrackRollers.Add(C);}
    for(int I=0;I<4;++I){auto* C=TrackRollers[I].Get();const bool Show=Tracks&&CRMovingFleet::IsIntegrated(Kind);C->SetVisibility(Show);if(Show){C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,I%2?TEXT("/Game/Vehicles/OriginalMotion/RamDozer/SM_RamIdlerHub.SM_RamIdlerHub"):TEXT("/Game/Vehicles/OriginalMotion/RamDozer/SM_RamDriveRoller.SM_RamDriveRoller")));C->SetReceivesDecals(false);}}
    TrackLinks->SetVisibility(Tracks);
    if(!Tracks)TrackLinks->ClearInstances();
    if(Tracks)
    {
        if(!CRMovingFleet::IsIntegrated(Kind))if(auto* Body=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Prototype/MotionUpgrade/SM_RamBody.SM_RamBody")))ImportedVehicleMesh->SetStaticMesh(Body);
        const bool Integrated=CRMovingFleet::IsIntegrated(Kind);
        auto* Link=LoadObject<UStaticMesh>(nullptr,Integrated?TEXT("/Game/Vehicles/OriginalMotion/RamDozer/SM_ArticulatedLink.SM_ArticulatedLink"):TEXT("/Game/Prototype/MotionUpgrade/SM_TrackLink.SM_TrackLink"));
        TrackLinks->SetStaticMesh(Link);TrackLinks->SetMobility(EComponentMobility::Movable);
        const int32 Count=64;
        if(TrackLinks->GetInstanceCount()!=Count){TrackLinks->ClearInstances();for(int32 i=0;i<Count;++i)TrackLinks->AddInstance(FTransform::Identity);}

    }
    for(int32 i=0;i<2;++i)
    {
        auto* C=FoldingWings[i].Get();C->SetVisibility(Kind==ECRVehicleKind::Wing&&WingBlend>.01f);
        if(Kind==ECRVehicleKind::Wing&&!C->GetStaticMesh())C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,i?TEXT("/Game/Prototype/MotionUpgrade/SM_Wing_R.SM_Wing_R"):TEXT("/Game/Prototype/MotionUpgrade/SM_Wing_L.SM_Wing_L")));
    }
    AnimateSpecialMotion(0);
}
bool ACRVehicle::ToggleWings()
{
    const auto* S=GetWorld()->GetGameState<ACRGameState>();
    if(!HasAuthority()||Kind!=ECRVehicleKind::Wing||!Driver||Driver->bDead||Health<=0||!S||S->bOver||S->bWaitingForHost)return false;
    if(bWingsDeployed){bWingsDeployed=false;ForceNetUpdate();return true;}
    if(GroundedWheels||FVector::DotProduct(GetVelocity(),GetActorForwardVector())<850)return false;
    bWingsDeployed=true;ForceNetUpdate();return true;
}
void ACRDriver::DeployWings_Implementation()
{
    if(!Vehicle||bDead||Vehicle->Kind!=ECRVehicleKind::Wing)return;
    const bool Changed=Vehicle->ToggleWings();
    PickupNotice=Changed?(Vehicle->bWingsDeployed?TEXT("Крылья раскрыты · F — сложить"):TEXT("Крылья сложены")):TEXT("Крылья: разгонись и взлети с трамплина");PickupNoticeUntil=Time()+2;
}
void ACRController::WingsPressed()
{
    if(Menu.IsValid()||bUICursor)return;
    if(auto* D=Cast<ACRDriver>(GetPawn())){if(D->Vehicle){if(D->Vehicle->Kind==ECRVehicleKind::Wing)D->DeployWings();else if(D->HasSideGripSkill())D->UseSideGrip(FVector::ZeroVector);}else if(D->HasSideGripSkill())
        {
            const FRotationMatrix Basis(FRotator(0,D->Boom->GetComponentRotation().Yaw,0));
            D->UseSideGrip((Basis.GetUnitAxis(EAxis::X)*ForwardInput+Basis.GetUnitAxis(EAxis::Y)*RightInput).GetSafeNormal2D());
        }
        else D->UseFootWave();}
}
void ACRVehicle::AnimateSpecialMotion(float Delta)
{
    if(Kind==ECRVehicleKind::Ram&&CRMovingFleet::IsIntegrated(Kind)&&HasMechanicalModel())
    {
        const auto* Model=CRMovingFleet::Find(Kind);
        for(int32 I=0;I<Model->Count;++I)if(Model->Parts[I].Type==4)MechanicalParts[I]->SetVisibility(false);
        const float A=-176.89156f,B=65.46381f,Z=-16.137f,R=53.48532f,L=B-A,Length=2*L+2*PI*R;
        if(TrackLinks->GetInstanceCount()==64)for(int32 Side=0;Side<2;++Side)
        {
            const float Y=Side?97.5f:-97.5f;
            const FVector Centre=VisualRoot->GetComponentTransform().TransformPosition(FVector((A+B)*.5f,Y,Z));
            const FVector V=UsesRigidBody()?Collision->GetPhysicsLinearVelocityAtPoint(Centre):GetVelocity();
            const float Scale=FMath::Max(.01f,float(VisualRoot->GetComponentTransform().GetScale3D().X));
            const float Travel=FVector::DotProduct(V,GetActorForwardVector())*Delta/Scale;
            TrackPhase[Side]=FMath::Fmod(TrackPhase[Side]+Travel,Length);
            // Roller rotation has its own accumulator: wrapping a belt loop is
            // not an integer number of wheel revolutions.
            TrackRollerAngle[Side]=FMath::Fmod(TrackRollerAngle[Side]-Travel/47.6f,2*PI);
            for(int J=0;J<2;++J){auto* Wheel=TrackRollers[Side*2+J].Get();const FQuat Spin=FRotator(FMath::RadiansToDegrees(TrackRollerAngle[Side]),0,0).Quaternion();const FQuat Outward=Side?FQuat::Identity:FQuat(FVector::UpVector,PI);Wheel->SetRelativeTransform(FTransform(Spin*Outward,FVector(J?B:A,Side?116.5f:-116.5f,Z)));}

            for(int I=0;I<32;++I)
            {
                const float T=FMath::Fmod(I*Length/32+TrackPhase[Side]+Length*2,Length);float X,H,Angle;
                if(T<L){X=A+T;H=Z+R;Angle=0;}
                else if(T<L+PI*R){const float Q=(T-L)/R;X=B+R*FMath::Sin(Q);H=Z+R*FMath::Cos(Q);Angle=-Q;}
                else if(T<2*L+PI*R){X=B-(T-L-PI*R);H=Z-R;Angle=-PI;}
                else{const float Q=(T-2*L-PI*R)/R;X=A-R*FMath::Sin(Q);H=Z-R*FMath::Cos(Q);Angle=-PI-Q;}
                TrackLinks->UpdateInstanceTransform(Side*32+I,FTransform(FRotator(FMath::RadiansToDegrees(Angle),0,0),FVector(X,Y,H)),false,false,true);
            }
        }
        TrackLinks->MarkRenderStateDirty();
    }
    else if(Kind==ECRVehicleKind::Ram&&TrackLinks->GetInstanceCount()==64)
    {
        const bool New=CRMovingFleet::IsIntegrated(Kind);const float R=New?53.f:43.f,A=New?-61.3f:-47.5f,B=New?161.6f:140.f,Zc=New?-15.f:-26.f,Yc=New?97.5f:82.f;const float Straight=B-A,Length=2*Straight+2*PI*R;
        for(int32 Side=0;Side<2;++Side)
        {
            const float Y=Side?Yc:-Yc;
            const FVector V=UsesRigidBody()?Collision->GetPhysicsLinearVelocityAtPoint(GetActorTransform().TransformPosition(FVector(0,Y,-26))):GetVelocity();
            TrackPhase[Side]=FMath::Fmod(TrackPhase[Side]-FVector::DotProduct(V,GetActorForwardVector())*Delta,Length);
            for(int32 i=0;i<32;++i)
            {
                float S=FMath::Fmod(i*Length/32+TrackPhase[Side]+Length*2,Length),X,Z,Angle;
                if(S<Straight){X=A+S;Z=Zc+R;Angle=0;}
                else if(S<Straight+PI*R){const float Arc=PI/2-(S-Straight)/R;X=B+R*FMath::Cos(Arc);Z=Zc+R*FMath::Sin(Arc);Angle=PI/2-Arc;}
                else if(S<2*Straight+PI*R){X=B-(S-Straight-PI*R);Z=Zc-R;Angle=PI;}
                else{const float Arc=-PI/2-(S-2*Straight-PI*R)/R;X=A+R*FMath::Cos(Arc);Z=Zc+R*FMath::Sin(Arc);Angle=PI/2-Arc;}
                TrackLinks->UpdateInstanceTransform(Side*32+i,FTransform(FRotator(FMath::RadiansToDegrees(Angle),0,0),FVector(-X,Y,Z)),false,false,true);
            }
        }
        TrackLinks->MarkRenderStateDirty();
    }
    WingBlend=FMath::FInterpConstantTo(WingBlend,bWingsDeployed?1.f:0.f,Delta,2.8f);
    for(int32 i=0;i<2;++i)
    {
        auto* C=FoldingWings[i].Get();const float Side=i?1.f:-1.f;C->SetVisibility(Kind==ECRVehicleKind::Wing&&WingBlend>.01f);
        C->SetRelativeLocation(FVector(0,Side*102,3));C->SetRelativeRotation(FRotator(0,Side*70*(1-WingBlend),0));C->SetRelativeScale3D(FVector(1,FMath::Max(.01f,WingBlend),1));
    }
}



