#include "CRPortSnowmen.h"
#include "CRPolarPort.h"
#include "../CRGame.h"
#include "../CRMovingFleetData.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace CRPortSnowmen
{
namespace
{
    constexpr double Tau=6.283185307179586;
    constexpr float Windup=.47f,Air=.68f;
    constexpr double LaunchSide=4020.,IceHeight=120.;
    constexpr double Flag[]={.181,.224};
    constexpr double Arrival[]={.211,.244};

    // Local +X faces traffic, local right is the throwing shoulder.
    struct FSculpt : FProcMeshSection
    {
        uint32 Add(FVector P,FVector Normal,FColor Ink)
        {
            FProcMeshVertex& Out=ProcVertexBuffer.AddDefaulted_GetRef();
            Out.Position=P;Out.Normal=Normal;Out.Color=Ink;
            Out.Tangent=FProcMeshTangent(((FMath::Abs(Normal.Z)<.88?FVector::UpVector:FVector::RightVector)^Normal).GetSafeNormal(),false);
            SectionLocalBox+=P;
            return uint32(ProcVertexBuffer.Num()-1);
        }
        void Link(uint32 A,uint32 B)
        {
            ProcIndexBuffer.Append({A,B,A+1,A+1,B,B+1});
        }
        void Ball(FVector P,FVector Scale,FColor Tint,int32 M=20)
        {
            const int32 Rows=M/2;
            for(int32 I=0;I<=Rows;++I)
            {
                const double U=Tau*(I/double(Rows)-.5)*.5;
                const double H=FMath::Sin(U),D=FMath::Cos(U);
                for(int32 J=0;J<=M;++J)
                {
                    const double A=Tau*J/M;
                    const FVector N(D*FMath::Cos(A),D*FMath::Sin(A),H);
                    const uint32 K=Add(P+Scale*N,N,Tint);
                    if(I&&J)Link(K-M-2,K-1);
                }
            }
        }
        void Cone(FVector Base,FVector End,double B,double E,FColor Ink,int32 M=14)
        {
            const FVector Z=(End-Base).GetSafeNormal();
            const FVector X=((FMath::Abs(Z.Z)<.91?FVector::UpVector:FVector::RightVector)^Z).GetSafeNormal();
            const FVector Y=Z^X;
            for(int32 J=0;J<=M;++J)
            {
                const double A=Tau*J/M;
                const FVector N=X*FMath::Cos(A)+Y*FMath::Sin(A);
                const uint32 K=Add(Base+N*B,N,Ink);Add(End+N*E,N,Ink);
                if(J)Link(K-2,K);
            }
            const uint32 K=Add(End,Z,Ink);
            for(int32 J=0;J<=M;++J)
            {
                const double A=Tau*J/M;
                const uint32 Q=Add(End+(X*FMath::Cos(A)+Y*FMath::Sin(A))*E,Z,Ink);
                if(J)ProcIndexBuffer.Append({K,Q,Q-1});
            }
        }
        UProceduralMeshComponent* Spawn(AActor& Owner,FVector P,FQuat Frame,UMaterialInterface* Material,bool Moving=false)
        {
            auto* M=NewObject<UProceduralMeshComponent>(&Owner,NAME_None,RF_Transient);
            M->SetupAttachment(Owner.GetRootComponent());
            M->SetMobility(EComponentMobility::Movable);
            M->SetRelativeTransform(FTransform(Frame,P).GetRelativeTransform(Owner.GetActorTransform()));
            M->SetCollisionProfileName(TEXT("NoCollision"));
            M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            M->SetGenerateOverlapEvents(false);M->SetCanEverAffectNavigation(false);
            M->SetCastShadow(!Moving);M->SetCullDistance(Moving?17000.f:24200.f);
            M->bAffectDistanceFieldLighting=false;M->bAffectDynamicIndirectLighting=false;
            M->SetMaterial(0,Material);M->SetProcMeshSection(0,*this);M->RegisterComponent();
            return M;
        }
    };
    const FColor Snow(217,235,255),Ice(66,153,225),
        Coal(2,3,7),Carrot(255,67,6),Cherry(195,10,8),Blue(3,68,158),Birch(92,36,11);
    const FVector Hand(0,176.,0);
    FQuat Swing(const FThrower& A,double Phase)
    {
        const double Angle=FMath::DegreesToRadians(-15.+Phase*104.);
        return A.Frame*FQuat(FVector::ForwardVector,Angle);
    }
    void Sculpt(AActor& Owner,FThrower& Crew,int32 Index,FVector Base,UMaterialInterface* Surface)
    {
        auto* PowderFinish=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_FieldSnowMoving.M_FieldSnowMoving"));
        if(!PowderFinish)PowderFinish=Surface;
        const FColor Scarf=Index?Blue:Cherry;
        const FVector Z(0,0,1);
        FSculpt Body,Stick,Ball,Spray;
        Body.Ball(FVector(0,0,-Base.Z*.52),FVector(218.,218.,Base.Z*.55),Ice,24);
        Body.Ball(FVector(0,0,-48.),FVector(219.,223.,78.),Snow,24);
        Body.Ball(FVector(0,0,104.),FVector(144.,144.,126.),Snow,26);
        Body.Ball(FVector(0,0,260.),FVector(108.,108.,102.),Snow,26);
        Body.Ball(FVector(0,0,409.),FVector(91.,91.,86.),Snow,26);
        for(double Side:{-1.,1.})
        {
            Body.Ball(FVector(85.,27.*Side,423.),FVector(11,10,13),Coal,12);
            Body.Ball(FVector(94.,28.*Side,428.),FVector(3.2),Snow,8);
            Body.Cone(FVector(81.,38.*Side,447.),FVector(84.,17.*Side,440.),5.,5.,Coal,8);
        }
        for(int32 J=-2;J<=2;++J)
            Body.Ball(FVector(84.-J*1.22,J*14.,376.+J*J*2.9),FVector(5.2),Coal,8);
        Body.Cone(FVector(80,0,406),FVector(163,0,411),14.,2.,Carrot);
        Body.Ball(FVector(0,0,337),FVector(91.,91.,22.),Scarf);
        Body.Cone(FVector(62,-58,338),FVector(91,-84,239),15.,19.,Scarf);
        for(int32 K=0;K<3;++K)Body.Ball(FVector(K==2?140.:107.,0.,K==2?123.:297.-K*45.),FVector(12.),Coal,10);
        Body.Ball(FVector(-8.,0.,473.),FVector(83.,86.,69.),Scarf,24);
        Body.Cone(Z*460.,Z*483.,88.,87.,Scarf,24);
        Body.Cone(Z*474.,Z*482.,88.,87.,Snow,24);
        Body.Ball(FVector(-16.,0.,542.),FVector(25.),Snow,16);
        Body.Cone(FVector(0,-82,264),FVector(43,-185,318),12.,8.,Birch);
        Body.Cone(FVector(43,-185,318),FVector(99,-209,363),8.,6.,Birch);
        Body.Ball(FVector(105,-213,366),FVector(29.,26.,28.),Scarf);
        Body.Spawn(Owner,Base,Crew.Frame,PowderFinish);
        Stick.Cone(FVector::ZeroVector,FVector(0,95.,-13.),12.,9.,Birch);
        Stick.Cone(FVector(0,95.,-13.),Hand,9.,8.,Birch);
        Stick.Ball(Hand,FVector(33.,29.,29.),Scarf);
        Stick.Ball(Hand+FVector(24,-7,14),FVector(13.),Scarf,10);
        Crew.Arm=Stick.Spawn(Owner,Crew.Shoulder,Swing(Crew,0.),Surface,true);
        Ball.Ball(FVector::ZeroVector,FVector(43.),Snow,16);
        Crew.Shot=Ball.Spawn(Owner,Crew.Shoulder+Swing(Crew,0.).RotateVector(Hand),FQuat::Identity,PowderFinish,true);
        FRandomStream Stream(8324+Index);
        for(int32 I=0;I<24;++I)
            Spray.Ball(Stream.VRand()*Stream.FRandRange(38.f,170.f),FVector(Stream.FRandRange(5.f,27.f)),I%5?Snow:Ice,6);
        Crew.Powder=Spray.Spawn(Owner,Base,FQuat::Identity,PowderFinish,true);
        Crew.Powder->SetVisibility(false);
    }
}

void Build(AActor& Owner,FState& State)
{
    if(State.bBuilt)return;
    const bool Visual=Owner.GetNetMode()!=NM_DedicatedServer&&!IsRunningCommandlet();
    auto* Surface=Visual?LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CourseSurface.M_CourseSurface")):nullptr;
    for(int32 I=0;I<2;++I)
    {
        auto& A=State.Crew[I];
        const double Station=Flag[I]*CRPolarPort::Length();
        FVector Base=CRPolarPort::Point(Station,LaunchSide);
        Base.Z=I?IceHeight:600.;
        const FRotator Heading(0,CRPolarPort::Rotation(Station).Yaw+(I?-130.:-88.),0.);
        A.Frame=Heading.Quaternion();
        A.Shoulder=Base+A.Frame.RotateVector(FVector(0,76,275));
        if(Surface&&Owner.GetRootComponent())Sculpt(Owner,A,I,Base,Surface);
    }
    State.bBuilt=true;
}

namespace
{
    constexpr double NearSide=1260.,FarSide=3650.;
    bool Eligible(ACRVehicle* Car)
    {
        return IsValid(Car)&&IsValid(Car->Collision.Get())&&Car->Driver&&!Car->IsHidden()&&
            Car->Health>0.f&&!Car->bBombShattered&&!Car->IsTeleporting()&&!Car->IsPhasing();
    }
    struct FPoint
    {
        ACRVehicle* Car=nullptr;
        double Station=0.,Right=0.,Speed=0.,Across=0.;
    };
    void AimAt(FThrower& A,const FPoint& P,float Time)
    {
        const double Lag=Air+FMath::Max(0.f,A.WindupAt+Windup-Time);
        const double Side=FMath::Clamp(P.Right+P.Across*Lag*.48,NearSide+80.,FarSide-80.);
        const double D=FMath::Clamp(P.Station+P.Speed*Lag,.194*CRPolarPort::Length(),.253*CRPolarPort::Length());
        A.Aim=CRPolarPort::Point(D,Side);
        A.Aim.Z=IceHeight+85.;
    }
    FVector BallPosition(const FThrower& A,double T)
    {
        return FMath::Lerp(A.Release,A.Aim,T)+FVector(0.,0.,T*(1.-T)*1250.);
    }
    void ShowImpact(FThrower& A,FVector Point,float Time)
    {
        A.Burst=Point;A.BurstAt=Time;A.ReadyAt=Time+2.18f;
        A.FlightAt=-1.f;A.Target.Reset();
        if(A.Shot.IsValid())A.Shot->SetVisibility(false);
        if(A.Powder.IsValid())
        {
            A.Powder->SetWorldLocation(Point);A.Powder->SetWorldScale3D(FVector(.26));
            A.Powder->SetVisibility(true);
        }
    }
}

void Tick(AActor& Owner,FState& State,TConstArrayView<ACRVehicle*> Cars,float Time)
{
    if(!State.bBuilt||!Owner.HasAuthority()||Time<=0.f)return;
    const double L=CRPolarPort::Length();
    TArray<FPoint,TInlineAllocator<16>> Field;
    for(ACRVehicle* Car:Cars)
    {
        if(!Eligible(Car))continue;
        const FVector Position=Car->GetActorLocation();
        if(FVector::DistSquared2D(State.Crew[0].Shoulder,Position)>FMath::Square(10300.))continue;
        double Right=0.;
        const double D=CRPolarPort::Project(Position,Right);
        if(D<.151*L||D>.251*L||Right<NearSide||Right>FarSide)continue;
        const FVector V=CRPolarPort::Rotation(D).UnrotateVector(Car->Collision->GetPhysicsLinearVelocity());
        // The inside lane is shorter than the centreline. Predict travel in
        // station coordinates, without affecting the car or steering the shot.
        const double Scale=FVector::Dist2D(CRPolarPort::Point(D-300.,Right),CRPolarPort::Point(D+300.,Right))/600.;
        Field.Add(FPoint{Car,D,Right,V.X/FMath::Clamp(Scale,.62,1.12),V.Y});
    }
    for(int32 I=0;I<2;++I)
    {
        FThrower& A=State.Crew[I];
        if(A.BurstAt>=0.f)
        {
            const float Age=(Time-A.BurstAt)/.38f;
            if(Age>=1.f){if(A.Powder.IsValid())A.Powder->SetVisibility(false);A.BurstAt=-1.f;}
            else if(A.Powder.IsValid())
            {
                A.Powder->SetWorldLocation(A.Burst+FVector(0,0,124.*Age-275.*Age*Age));
                A.Powder->SetWorldScale3D(FVector(.26+Age*1.6));
            }
        }
        if(Time<A.ReadyAt)continue;
        if(A.FlightAt<0.f&&A.WindupAt<0.f)
        {
            double Best=MAX_dbl;
            for(const FPoint& P:Field)
            {
                if(P.Speed<350.)continue;
                const double Future=P.Station+P.Speed*(Air+Windup);
                const double Delta=FMath::Abs(Future-Arrival[I]*L);
                if(Delta>435.||Future<.194*L||Future>.253*L||Delta>=Best)continue;
                if(I&&State.Crew[0].Target.Get()==P.Car&&Field.Num()>1)continue;
                A.Target=P.Car;Best=Delta;
            }
            if(A.Shot.IsValid())A.Shot->SetVisibility(true);
            if(A.Target.IsValid()){
                A.WindupAt=Time;
                // Commit to a point as the arm rises. Changing lane now dodges the shot.
                for(const FPoint& P:Field)if(P.Car==A.Target.Get()){AimAt(A,P,Time);break;}
            }
        }
        if(A.FlightAt<0.f)
        {
            const FPoint* P=Field.FindByPredicate([&A](const FPoint& Item){return Item.Car==A.Target.Get();});
            if(!P){A.WindupAt=-1.f;A.Target.Reset();}

            const double T=P?FMath::Clamp(double(Time-A.WindupAt)/Windup,0.,1.):0.;
            const double Phase=FMath::SmoothStep(0.,.77,T)-.39*FMath::SmoothStep(.77,1.,T);
            const FQuat SwingPose=Swing(A,Phase);
            if(A.Arm.IsValid())A.Arm->SetWorldRotation(SwingPose);
            const FVector Grip=A.Shoulder+SwingPose.RotateVector(Hand+FVector(36,23,21));
            if(A.Shot.IsValid())A.Shot->SetWorldLocation(Grip);
            if(!P||T<1.)continue;
            A.FlightAt=Time;A.WindupAt=-1.f;A.Release=Grip;
            A.LastFraction=0.;A.PreviousVehicle=P->Car->GetActorLocation();
        }
        const double T=FMath::Clamp(double(Time-A.FlightAt)/Air,0.,1.);
        const FVector Shot=BallPosition(A,T);
        if(A.Shot.IsValid())A.Shot->SetWorldLocation(Shot);
        if(A.Arm.IsValid())A.Arm->SetWorldRotation(Swing(A,.61*(1.-FMath::SmoothStep(0.,.58,T))));
        bool Hit=false;
        for(const FPoint& P:Field)
        {
            if(P.Station<.191*L||P.Station>.255*L||P.Car->GetActorLocation().Z>IceHeight+258.)continue;
            // Relative swept segment against the body in its local frame.
            // A fast car can travel farther than the ball diameter in one frame.
            const FTransform Pose=P.Car->GetActorTransform();
            const auto* Model=CRMovingFleet::Find(P.Car->Kind);
            const FVector Box=(Model?Model->Extent:FVector(215,135,94))+FVector(41.,41.,52.);
            const FVector Previous=BallPosition(A,A.LastFraction);
            const FVector Advance=P.Car->GetActorLocation()-
                (P.Car==A.Target.Get()?A.PreviousVehicle:P.Car->GetActorLocation()-P.Car->GetVelocity()*((T-A.LastFraction)*Air));
            const FVector Start=Pose.InverseTransformPosition(Previous+Advance),End=Pose.InverseTransformPosition(Shot);
            if(!FMath::LineBoxIntersection(FBox(-Box,Box),Start,End,End-Start))continue;
            if(P.Car->ShieldUntil>P.Car->Driver->Time())P.Car->ShieldImpact(Shot);
            else
            {
                const FRotator Road=CRPolarPort::Rotation(P.Station);
                const double Push=FMath::Clamp(FVector::DotProduct((A.Aim-A.Release).GetSafeNormal2D(),Road.RotateVector(FVector::RightVector)),-1.,1.);
                P.Car->Collision->AddImpulse(Road.RotateVector(FVector(-118.,Push*226.,13.)),NAME_None,true);
            }
            Hit=true;break;
        }
        if(A.Target.IsValid())A.PreviousVehicle=A.Target->GetActorLocation();
        A.LastFraction=T;
        if(Hit||T>=1.)ShowImpact(A,Shot,Time);
    }
}
}

