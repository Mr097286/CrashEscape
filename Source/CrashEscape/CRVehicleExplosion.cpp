#include "CRGame.h"
#include "CRPolishFX.h"
#include "CRRocketScar.h"
#include "CRDrivingSurface.h"
#include "CRDestructibleProp.h"
#include "Components/BoxComponent.h"
#include "Engine/OverlapResult.h"

void ACRVehicle::ExplodeWreck()
{
    if(!HasAuthority()||bWreckBlastApplied)return;
    bWreckBlastApplied=true;
    if(!bBombShattered&&PanelDamageEnabled())
        for(int Slot=0;Slot<7;++Slot)
        {
            if(!PanelComponent(Slot)||IsPanelDetached(Slot))continue;
            // Strip the existing detachable outer panels, retaining the real
            // chassis. The fuse bomb already spawned its complete broken mesh.
            const FVector Hit=GetActorTransform().TransformPosition(PanelHitPoint(Slot));
            for(int Dose=0;Dose<3&&!IsPanelDetached(Slot);++Dose)DamagePanels(MaxHealth(),Hit);
        }
    const FVector P=GetActorLocation();
    const float Scale=FMath::Clamp(float(Collision->GetUnscaledBoxExtent().GetMax())/190.f,.8f,1.2f);
    // A wreck's blast also moves nearby physical objects. The departing parts
    // already have their own launch impulse; do not accelerate them twice.
    TArray<FOverlapResult> Bodies;
    FCollisionQueryParams BlastQuery(SCENE_QUERY_STAT(WreckBlast),false,this);
    GetWorld()->OverlapMultiByObjectType(Bodies,P,FQuat::Identity,FCollisionObjectQueryParams(ECC_PhysicsBody),FCollisionShape::MakeSphere(750.f*Scale),BlastQuery);
    TSet<UPrimitiveComponent*> Affected;
    for(const auto& Overlap:Bodies)
    {
        auto* Actor=Overlap.GetActor();auto* Body=Overlap.GetComponent();
        if(!Actor||Actor==this||Actor->GetOwner()==this||!Body)continue;
        auto* Car=Cast<ACRVehicle>(Actor);
        if(Car)
        {
            if(Car->IsPhasing()||Car->IsTeleporting()||Car->Health<=0||GetWorld()->GetTimeSeconds()<Car->ShieldUntil)continue;
            Body=Car->Collision;
        }
        if(Affected.Contains(Body)||!Body->IsSimulatingPhysics())continue;
        Affected.Add(Body);
        const FVector Center=Body->GetCenterOfMass(),Offset=Center-P;
        const float Range=Offset.Size()/(750.f*Scale);if(Range>=1)continue;
        FHitResult Cover;FCollisionQueryParams Sight(SCENE_QUERY_STAT(WreckBlastCover),false,this);Sight.AddIgnoredActor(Actor);
        if(GetWorld()->LineTraceSingleByObjectType(Cover,P,Center,FCollisionObjectQueryParams(ECC_WorldStatic),Sight))continue;
        const float Mass=FMath::Max(1.f,Body->GetMass());
        const float Speed=FMath::Lerp(480.f,70.f,Range)*FMath::Clamp(FMath::Sqrt(1000.f/Mass),.6f,1.8f);
        if(Car)
        {
            Car->bCoasting=true;Body->SetEnableGravity(true);
            FVector Contact=Center;
            Body->GetClosestPointOnCollision(P,Contact);
            // Apply bodywork damage at the exposed side, not at the blast centre.
            Car->Damage(FMath::Lerp(42.f,5.f,Range),Contact,false,0,false);
        }
        Body->WakeAllRigidBodies();Body->AddImpulse((Offset.GetSafeNormal2D()+FVector(0,0,.45f))*Speed*Mass);Actor->ForceNetUpdate();
    }
    // Break nearby scenery after resolving cover for all the bodies above.
    // Released tyres and falling trunks must not receive the blast twice.
    ACRDestructibleProp::Blast(GetWorld(),P,510.f*Scale,35.f,this);
    // Only a blast close to the supporting surface makes a pothole. An airborne
    // wreck must not punch a hole through a bridge to the road beneath it.
    FCollisionQueryParams Q(SCENE_QUERY_STAT(CarBlastGround),true,this);Q.bReturnPhysicalMaterial=true;
    if(Driver)Q.AddIgnoredActor(Driver);
    FHitResult Ground;
    const FVector Bottom=P-FVector(0,0,WheelBottom());
    if(GetWorld()->LineTraceSingleByObjectType(Ground,Bottom+FVector(0,0,100),Bottom-FVector(0,0,150),FCollisionObjectQueryParams(ECC_WorldStatic),Q)&&Ground.ImpactNormal.Z>.4f)
    {
        const auto Type=CRSurface::At(Ground);
        const bool Soft=Type==CRSurface::Dirt||Type==CRSurface::Mud||Type==CRSurface::Grass;
        // Wrecks leave a broad driveable bowl. Map the real chassis span
        // independently of the blast impulse (which saturates on long cars).
        // Staying under 330 cm retains a shallow 34 cm ground depression.
        // The lower collision box ends at the axles, roughly two thirds
        // of a car. The companion box spans the actual rigid shell.
        const float HalfLength=FMath::Max(float(Collision->GetUnscaledBoxExtent().X),
            CabinCollision?float(CabinCollision->GetUnscaledBoxExtent().X):0.f);
        const float ScarRadius=FMath::GetMappedRangeValueClamped(
            FVector2f(200.f,250.f),FVector2f(250.f,300.f),HalfLength);
        ACRRocketScar::Impact(GetWorld(),Ground,this,ScarRadius/(Soft?240.f:185.f));
    }
    WreckExplosion(P+FVector(0,0,55),Scale);
}
void ACRVehicle::WreckExplosion_Implementation(FVector_NetQuantize Point,float Strength)
{
    ACRPolishFX::Burst(GetWorld(),Point,ACRPolishFX::VehicleExplosion,Strength);
}
