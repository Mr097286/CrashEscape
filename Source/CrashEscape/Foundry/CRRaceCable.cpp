#include "CRRaceCable.h"
#include "../CRGame.h"
#include "../CRPairSeparation.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"

namespace CRRaceCable
{
namespace
{
    bool Live(const ACRVehicle* Car)
    {
        return IsValid(Car)&&Car->HasAuthority()&&Car->Health>0.f&&!Car->IsHidden()&&
            !Car->IsPhasing()&&!Car->IsTeleporting()&&Car->Collision&&Car->Collision->IsSimulatingPhysics();
    }

    bool Protected(const ACRVehicle& Car)
    {
        const auto* State=Car.GetWorld()->GetGameState<ACRGameState>();
        return Car.ShieldUntil>(State?State->GetServerWorldTimeSeconds():Car.GetWorld()->GetTimeSeconds());
    }

    FVector Socket(const ACRVehicle& Car,const FVector& Aim)
    {
        const auto* Hull=Car.CabinCollision.Get();
        const FVector Centre=Hull->GetRelativeLocation(),Size=Hull->GetUnscaledBoxExtent();
        const FVector Local=Car.GetActorTransform().InverseTransformVectorNoScale(Aim);
        const double Front=Local.X>=0.?1.:-1.,Side=Local.Y>=0.?1.:-1.;
        if(Car.GetActorUpVector().Z<.42)
        {
            // Pull on the exposed outer sill. A side-on pull acts near the
            // middle pillar, a longitudinal one near a corner. Keep this
            // point in body space throughout the roll, including past 90°.
            // Use the exposed axle eye just inboard of the tyre, well
            // above the centre of mass when the vehicle is on its roof.
            FVector Eye=Centre+Size*FVector(Front*(.09+.64*FMath::Abs(Local.X)),.78*Side,-.94);
            const FVector Lower=Car.PhysicsContact(0);
            Eye.Z=FMath::Min(Eye.Z,Lower.Z*.74);
            return Eye;
        }
        if(FMath::Abs(Local.Y)>.76)
            return Centre+Size*FVector(.54*Local.X,.93*Side,-.34);
        return Centre+Size*FVector(.97*Front,.33*Local.Y,-.39);
    }

    void Pull(ACRVehicle& Car,const FVector& J,const FVector& At)
    {
        if(!Car.bCoasting)
        {
            Car.bCoasting=true;
            Car.Collision->SetEnableGravity(true);
            Car.ForceNetUpdate();
        }
        Car.Collision->AddImpulseAtLocation(J,At);
    }

    // The line meets a projected hull, not a point at its centre. Relative
    // speed sweeps over the preceding step, including the moving cable.
    bool Trip(FLink& Link,TConstArrayView<ACRVehicle*> Cars,const FVector& A,const FVector& B,
              const FVector& VA,const FVector& VB,double Dt)
    {
        const FVector Span=B-A;
        const double L2=Span.SizeSquared2D();
        if(L2<400.*400.)return false;
        const FVector Normal=FVector(-Span.Y,Span.X,0.).GetSafeNormal();
        for(ACRVehicle* Car:Cars)
        {
            if(Car==Link.Source.Get()||Car==Link.Target.Get()||!Live(Car)||Car->GroundedWheels<2||
                Car->GetActorUpVector().Z<.6||Protected(*Car))continue;
            auto* Body=Car->Collision.Get();
            const FVector P=Body->GetCenterOfMass(),Delta=P-A;
            const double T=(Delta.X*Span.X+Delta.Y*Span.Y)/L2;
            if(T<=.035||T>=.965)continue;
            const FVector Line=A+Span*T;
            const FVector Relative=Body->GetPhysicsLinearVelocity()-FMath::Lerp(VA,VB,T);
            const double Speed=Relative|Normal;
            if(FMath::Abs(Speed)<320.)continue;
            const FVector Facing=Car->GetActorForwardVector(),Right=Car->GetActorRightVector();
            const FVector Extent=Car->CabinCollision->GetScaledBoxExtent();
            const double Radius=.90*(Extent.X*FMath::Abs(Facing|Normal)+Extent.Y*FMath::Abs(Right|Normal));
            const double Gap=(P-Line)|Normal;
            if(FMath::Abs(Gap)>Radius&&FMath::Abs(Gap-Speed*Dt)>Radius&&Gap*(Gap-Speed*Dt)>0.)continue;
            if(Gap*Speed>0.&&FMath::Abs(Gap)>FMath::Abs(Speed)*Dt)continue;
            const auto Box=Car->CabinCollision->Bounds.GetBox();
            if(Line.Z<Box.Min.Z-10.||Line.Z>Box.Max.Z+6.)continue;
            const FVector Out=Normal*FMath::Sign(Speed);
            // The first loaded corner catches. A square hit stays straight.
            const FVector Corner=P+Facing*(Extent.X*.89*FMath::Clamp((Facing|Out)*1.6,-1.,1.))
                +Right*(Extent.Y*.74*(Right|Out));
            const double Catch=FMath::Clamp(((Corner-A).X*Span.X+(Corner-A).Y*Span.Y)/L2,.01,.99);
            const FVector Arm=Corner-P;
            const double Approach=(Body->GetPhysicsLinearVelocityAtPoint(Corner)-FMath::Lerp(VA,VB,Catch))|Out;
            if(Approach<=0.)continue;
            auto& Left=*Link.Source.Get();auto& RightCar=*Link.Target.Get();
            const double Inv=CRPairSeparation::Mobility(*Body,Arm,Out)
                +FMath::Square(1.-Catch)*CRPairSeparation::Mobility(*Left.Collision,A-Left.Collision->GetCenterOfMass(),Out)
                +Catch*Catch*CRPairSeparation::Mobility(*RightCar.Collision,B-RightCar.Collision->GetCenterOfMass(),Out);
            const FVector J=Out*FMath::Min(475000.,Approach*.52/Inv);
            Pull(*Car,-J,Corner);
            Pull(Left,J*(1.-Catch),A);
            Pull(RightCar,J*Catch,B);
            Link.BreakPoint=A+Span*Catch;
            Link.bCrossed=true;
            return true;
        }
        return false;
    }
}

FVector Anchor(const ACRVehicle& Car,bool Source)
{
    return Car.GetActorTransform().TransformPosition(Socket(Car,Car.GetActorForwardVector()*(Source?1.:-1.)));
}

FVector Anchor(const FLink& Link,bool Source)
{
    const auto* Car=Source?Link.Source.Get():Link.Target.Get();
    return Car?Car->GetActorTransform().TransformPosition(Source?Link.LocalA:Link.LocalB):Link.BreakPoint;
}

bool Attach(FLink& Link,ACRVehicle* Source,ACRVehicle* Target)
{
    if(Source==Target||!Live(Source)||!Live(Target)||Source->GetWorld()!=Target->GetWorld()||Protected(*Target))return false;
    const FVector Offset=Target->GetActorLocation()-Source->GetActorLocation();
    if(Offset.ContainsNaN()||Offset.SizeSquared()<500.*500.||Offset.SizeSquared()>3500.*3500.)return false;
    FLink New;
    New.Source=Source;New.Target=Target;
    const FVector Aim=Offset.GetSafeNormal();
    New.LocalA=Socket(*Source,Aim);New.LocalB=Socket(*Target,-Aim);
    New.PreviousA=Anchor(New,true);New.PreviousB=Anchor(New,false);
    New.BreakPoint=(New.PreviousA+New.PreviousB)*.5;
    New.Length=FVector::Dist(New.PreviousA,New.PreviousB);
    if(New.Length<40.||!FMath::IsFinite(New.Length))return false;
    Link=New;
    return true;
}

EState Step(FLink& Link,TConstArrayView<ACRVehicle*> Cars,float Dt,bool Reel)
{
    auto* Source=Link.Source.Get();
    auto* Target=Link.Target.Get();
    Link.Tension=0.;
    auto Break=[&](){Link.bBroken=true;return EState::Broken;};
    if(Link.bBroken||Link.bCrossed||!Live(Source)||!Live(Target)||Source==Target||
        Protected(*Target)||!FMath::IsFinite(Dt)||Dt<0.f)return Break();
    if(Dt==0.f)return EState::Slack;
    Link.Age+=Dt;
    const FVector A=Anchor(Link,true),B=Anchor(Link,false);
    const FVector D=B-A;
    const double Distance=D.Size();
    if(!FMath::IsFinite(Distance))return Break();
    Link.BreakPoint=(A+B)*.5;
    const double H=FMath::Min(.05,double(Dt));
    const double Jump=180.+8800.*H;
    if(Link.Age>=3.-1.e-6||Distance<35.||Distance>3750.||
        FVector::DistSquared(A,Link.PreviousA)>Jump*Jump||FVector::DistSquared(B,Link.PreviousB)>Jump*Jump)return Break();
    Link.PreviousA=A;Link.PreviousB=B;
    auto& BodyA=*Source->Collision;
    auto& BodyB=*Target->Collision;
    const FVector Axis=D/Distance;
    const FVector VA=BodyA.GetPhysicsLinearVelocityAtPoint(A),VB=BodyB.GetPhysicsLinearVelocityAtPoint(B);
    const double Opening=(VB-VA)|Axis;
    const double OldLength=Link.Length;
    const bool Recovery=Source->GetActorUpVector().Z<.42||Target->GetActorUpVector().Z<.42;
    // The spool stalls under tension. Only a genuine external snatch can
    // exceed the extension limit, not winding against a heavy vehicle.
    const double Spool=1.-FMath::SmoothStep(55.,142.,Distance-OldLength);
    if(Reel)Link.Length=FMath::Min(OldLength,FMath::Max(125.,OldLength-H*1050.*Spool));
    const double Stretch=Distance-Link.Length;
    const double StrainRate=Opening+(OldLength-Link.Length)/H;
    // A one-sided implicit spring. A shortening slack line never pushes;
    // an abrupt separation parts the cable before delivering a wild kick.
    if(Stretch<-.1)return EState::Slack;
    if(Opening>2450.||Stretch>310.)return Break();
    const double K=95.,C=12.;
    const double Correction=H*(K*Stretch+(C+K*H)*StrainRate)/(1.+H*(C+H*K));
    if(Correction<=0.)return EState::Slack;
    const double Inv=CRPairSeparation::Mobility(BodyA,A-BodyA.GetCenterOfMass(),Axis)+
        CRPairSeparation::Mobility(BodyB,B-BodyB.GetCenterOfMass(),Axis);
    const double MaxPull=Recovery?5100000.:2350000.;
    // A towing eye loads its bush progressively; the same impulse goes to both ends.
    // Preserve the full lever for an overturned car, and let a sideways snatch slip.
    const double Across=FMath::Max(FMath::Abs(Axis|Source->GetActorRightVector()),FMath::Abs(Axis|Target->GetActorRightVector()));
    const double SideLoad=FMath::SmoothStep(.23,.89,Across);
    const double Engagement=Recovery?1.:FMath::Lerp(.26,1.,FMath::SmoothStep(0.,.20,Link.Age))*(1.-.39*SideLoad);
    const double J=FMath::Min(Correction/Inv,MaxPull*H)*Engagement;
    if(!FMath::IsFinite(J)||J<=0.)return Break();
    Link.Tension=J/(MaxPull*H);
    if(Link.Tension>.045&&Trip(Link,Cars,A,B,VA,VB,H))return EState::Crossed;
    Pull(*Source,Axis*J,A);
    Pull(*Target,-Axis*J,B);
    return EState::Taut;
}
}
