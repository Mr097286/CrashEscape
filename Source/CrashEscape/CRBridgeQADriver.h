#pragma once
#include "CRGame.h"
#include "CRConceptRoute.h"
#include "CRConceptBowl.h"
#include "CRDriveProfiles.h"
#include "CRGameplayExperiments.h"
#include "CRDrivingSurface.h"
#include "Components/BoxComponent.h"

// QA navigation only: uses the same ordinary pedal/rack inputs as a driver.
// It never writes velocity, transforms, forces, collision or handling settings.
namespace CRBridgeQA
{
inline FVector Point(ACRConceptRoute* Route,float Along,bool Reverse)
{
    const float Length=Route->RouteLength();const float Distance=Reverse?Length-Along:Along;
    if(Along>=0&&Along<=Length)return Route->RoutePoint(Distance);
    const float Edge=Along<0?0:Length;const float D=Reverse?Length-Edge:Edge;
    FVector P=Route->RoutePoint(D)+Route->RouteDirection(D).GetSafeNormal2D()*(Reverse?-1:1)*(Along-Edge);
    P.Z=CRConceptBowl::HeightAt(P);return P;
}
inline float Steering(ACRVehicle* Car,const FVector& Goal)
{
    const auto& Profile=CRDriveProfiles::Get(Car->Kind);
    float Front=-FLT_MAX,Rear=FLT_MAX,FrontWidth=0,RearWidth=0,ContactZ=0;
    for(int32 I=0;I<Car->WheelCount();++I){const FVector P=Car->PhysicsContact(I);Front=FMath::Max(Front,float(P.X));Rear=FMath::Min(Rear,float(P.X));if(P.X>0)FrontWidth=FMath::Max(FrontWidth,float(FMath::Abs(P.Y)));else RearWidth=FMath::Max(RearWidth,float(FMath::Abs(P.Y)));ContactZ+=P.Z/Car->WheelCount();}
    const float Wheelbase=FMath::Max(180.f,Front-Rear),WorldWheelbase=Wheelbase*Car->GetActorScale3D().X;
    const FVector Local=Car->GetActorTransform().InverseTransformVectorNoScale(Goal-Car->GetActorLocation());
    const float DesiredRack=FMath::RadiansToDegrees(FMath::Atan(WorldWheelbase*2.f*Local.Y/FMath::Max(1.,Local.SizeSquared2D())));
    const FVector COM=Car->GetActorTransform().InverseTransformPosition(Car->Collision->GetCenterOfMass());
    const float Weight=FMath::Clamp((float(COM.X)-Rear)/Wheelbase,.25f,.75f);
    const float Rollover=Car->Kind==ECRVehicleKind::Bike?1.2f:FMath::Clamp(.90f*FMath::Lerp(RearWidth,FrontWidth,Weight)/FMath::Max(25.f,float(COM.Z)-ContactZ),.28f,1.50f);
    const float Grip=CRGameplay::SurfaceResponse(Car->GetWorld(),Car->Kind,CRSurface::EType(Car->DrivingSurface)).Grip;
    const float Forward=FVector::DotProduct(Car->GetVelocity(),Car->GetActorForwardVector()),Side=FVector::DotProduct(Car->GetVelocity(),Car->GetActorRightVector());
    const float Laden=FMath::SmoothStep(1150.f,1500.f,Profile.Mass)*FMath::SmoothStep(250.f,1050.f,FMath::Abs(Forward));
    const float Authority=Car->Kind==ECRVehicleKind::Hover?.72f:Car->Kind==ECRVehicleKind::Klin?.94f:(Car->Kind==ECRVehicleKind::Muscle||Car->Kind==ECRVehicleKind::Rocket)?.95f:1.f;
    const float Limit=Authority*(1.f-.14f*Laden)*FMath::Abs(Car->GetWorld()->GetGravityZ())*FMath::Min3(1.36f*Profile.Agility,Rollover,Grip);
    const float Lock=(Car->Kind==ECRVehicleKind::Virazh||Car->Kind==ECRVehicleKind::Forsazh)?16.f:(Car->Kind==ECRVehicleKind::Tesak||Car->Kind==ECRVehicleKind::Poloz||Car->Kind==ECRVehicleKind::Baklan)?25.f:FMath::Clamp(34.f*Profile.Agility+5.f,32.f,42.f);
    const float SafeRack=FMath::Min(Lock,FMath::RadiansToDegrees(FMath::Atan(Limit*WorldWheelbase/FMath::Max(1.f,Forward*Forward+Side*Side))));
    return FMath::Clamp(DesiredRack/FMath::Max(.1f,SafeRack),-1.f,1.f);
}
inline float Drive(ACRVehicle* Car,ACRConceptRoute* Route,float Progress,bool Reverse)
{
    const float Speed=Car->GetVelocity().Size2D();const float Lookahead=FMath::Clamp(Speed*.60f,650.f,1150.f);
    const FVector Goal=Point(Route,Progress+Lookahead,Reverse);
    const FVector A=(Point(Route,Progress+200,Reverse)-Point(Route,Progress,Reverse)).GetSafeNormal2D();
    const FVector B=(Point(Route,Progress+1000,Reverse)-Point(Route,Progress+800,Reverse)).GetSafeNormal2D();
    const float Curve=FMath::Acos(FMath::Clamp(float(FVector::DotProduct(A,B)),-1.f,1.f))/800.f;
    const float Target=FMath::Clamp(FMath::Sqrt(230.f/FMath::Max(.00001f,Curve)),850.f,1550.f);
    const float Throttle=FMath::Clamp((Target-Speed)/180.f,-.45f,1.f);
    Car->SetDriveInput(Throttle,Steering(Car,Goal));return Target;
}
}
