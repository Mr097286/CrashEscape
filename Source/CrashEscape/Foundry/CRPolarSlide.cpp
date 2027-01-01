#include "CRPolarSlide.h"
#include "CRPolarPort.h"
#include "../CRGame.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#if !UE_BUILD_SHIPPING
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#endif
#include "ProceduralMeshComponent.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#endif

namespace CRPolarSlide
{
namespace Detail
{
using CRPolarPort::Point;
using CRPolarPort::Length;
using CRPolarPort::Rotation;

constexpr float WatchTime=8.f;
constexpr float ResetDelay=11.f;
constexpr double FootTime=1.21;
constexpr double CrestTime=1.69;
constexpr double EndTime=2.61;
constexpr double PlateHalf=177.;
constexpr double HalfRun=619.;
constexpr double Rail=-1226.;
constexpr double Reach=84.;

// A single fixed trajectory is used for both mesh movement and contact.
// After release no part of the snow reads a driver's position or velocity.
double Front(double Age)
{
    if(Age<FootTime)
    {
        const double U=FMath::Clamp(Age/FootTime,0.,1.);
        return FMath::Lerp(-3800.,Rail,U*(.42+.58*U));
    }
    const double U=FMath::Clamp((Age-FootTime)/(CrestTime-FootTime),0.,1.);
    return FMath::Lerp(Rail,Reach,U*(1.34-.34*U));
}

double Settle(double Age){return 1.-FMath::SmoothStep(2.03,EndTime,Age);}
double Surface(double Side){return FMath::Max(0.,-.684*(Side+1235.));}
double Back(double Age)
{
    return FMath::Max(Rail,Front(Age-.328)-422.*FMath::SmoothStep(1.59,1.99,Age)-296.);
}

bool SwitchCrossing(FVector From,FVector To,double Width,bool Grounded)
{
    if(!Grounded||From.X>=0.||To.X<0.||To.X-From.X<.01)return false;
    const auto Where=FMath::Lerp(From,To,-From.X/(To.X-From.X));
    return FMath::Abs(Where.Y)<=PlateHalf+Width&&Where.Z>=-12.&&Where.Z<=184.;
}

bool Approach(double Distance,double Speed,double Side,double LateralSpeed,double Width)
{
    // Reject a vehicle already passing, travelling away, passing on the
    // safe side, or clearly steering out. Don't require a constant speed
    // guess far in advance: sample again as the vehicle approaches.
    if(Speed<360.||Distance<450.||Side-Width>Reach||Side+Width<Rail)return false;
    const double ETA=Distance/Speed;
    if(ETA<1.38||ETA>1.92)return false;
    const double Estimated=Side+FMath::Clamp(LateralSpeed*.45,-330.,330.);
    // A car hugging the mountain reaches the back of the slide sooner
    // than a car near the road centre. Wait for the wave to cover its
    // actual lane at arrival; always give the driver time to steer clear.
    return Estimated-Width<Front(ETA)&&Estimated>Back(ETA)+44.;
}

bool Ready(const FState& S,float Now){return S.ArmTime<0.f&&S.ReleaseTime<0.f&&Now>=S.ReadyAt;}
bool Arm(FState& S,float Now)
{
    if(!Ready(S,Now))return false;
    S.ArmTime=Now;
    return true;
}
bool Release(FState& S,float Now,bool HasApproach)
{
    if(S.ArmTime<0.f||S.ReleaseTime>=0.f)return false;
    if(Now-S.ArmTime>=WatchTime)
    {
        S.ArmTime=-1.f;
        S.ReadyAt=Now+1.6f;
        return false;
    }
    if(!HasApproach)return false;
    S.ReleaseTime=Now;
    S.ReadyAt=Now+ResetDelay;
    S.ArmTime=-1.f;
    ++S.Serial;
    return true;
}

struct FImpact
{
    double Strength=0.;
    FVector Location=FVector::ZeroVector;
};

// Sweep a moving box against the front in space and time, including brief
// low-FPS frames. The concrete right lane and the air above the snow stay clear.
FImpact Intersect(FVector A,FVector B,FVector H,double OldAge,double Age)
{
    if(Age<FootTime||OldAge>=EndTime||Age<OldAge)return {};
    const double Dt=Age-OldAge;
    const int32 Count=FMath::Clamp(FMath::CeilToInt(FMath::Max(Dt*60.,(B-A).Size()/82.)),1,32);
    FImpact Contact;
    for(int32 I=0;I<=Count;++I)
    {
        const double U=double(I)/Count,T=OldAge+Dt*U;
        if(T<FootTime||T>=EndTime)continue;
        const FVector C=FMath::Lerp(A,B,U);
        const double X=FMath::Max(0.,FMath::Abs(C.X)-H.X);
        const double Spread=1.-FMath::SmoothStep(HalfRun*.66,HalfRun,X);
        const double Edge=Front(T)-101.*(1.-Spread);
        const double Tail=Back(T);
        if(Spread<=0.||C.Y-H.Y>Edge||C.Y+H.Y<Tail)continue;
        const double Height=(124.+98.*Spread)*Settle(T);
        if(C.Z-H.Z>Height||C.Z+H.Z<0.)continue;
        const double Depth=FMath::Min(C.Y+H.Y-Tail,Edge-(C.Y-H.Y));
        const double Weight=Spread*Settle(T)*FMath::Clamp(.48+Depth/204.,.48,1.);
        if(Weight>Contact.Strength)
        {
            Contact.Strength=Weight;
            Contact.Location={FMath::Clamp(-C.X,-H.X,H.X),FMath::Clamp(Edge-C.Y,-H.Y,H.Y),0.};
        }
    }
    return Contact;
}

FVector Impulse(FVector Velocity,double Weight,double Mass)
{
    const double Response=FMath::Clamp(1430./FMath::Max(Mass,550.),.78,1.15);
    const double Loss=FMath::Clamp((.30+.24*Weight)*Response,.20,.63);
    return {-Velocity.X*Loss,(335.+397.*Weight)*Response-Velocity.Y*.20,35.*Weight};
}

bool Live(const ACRVehicle* V)
{
    return IsValid(V)&&V->bOnFoundryGrid&&!V->IsHidden()&&V->Health>0.f&&!V->bBombShattered&&
           !V->IsTeleporting()&&!V->IsPhasing()&&IsValid(V->Collision.Get())&&
           V->Collision->IsSimulatingPhysics()&&IsValid(V->Driver.Get());
}

bool Impact(ACRVehicle& V,const FQuat& Frame,const FImpact& Contact)
{
    const float Clock=V.Driver->Time();
    auto* Body=V.Collision.Get();
    const auto Hit=Body->GetComponentLocation()+Frame.RotateVector(Contact.Location);
    if(Clock<V.ShieldUntil)
    {
        V.ShieldImpact(Hit);
        return false;
    }
    const FVector Speed=Frame.UnrotateVector(Body->GetPhysicsLinearVelocity());
    const double Amount=Contact.Strength;
    const double Mass=Body->GetMass();
    const FVector Delta=Frame.RotateVector(Impulse(Speed,Amount,Mass));
    // Take most of the deceleration through the mass centre. The smaller
    // off-axis portion makes a glancing blow yaw without launching the car.
    const auto Arm=(Hit-Body->GetCenterOfMass()).GetClampedToMaxSize(143.);
    Body->AddImpulseAtLocation(Delta*Mass,Body->GetCenterOfMass()+Arm*.22);
    // Use the ordinary drivetrain's clutch ramp. Engine-off implies an EMP
    // and would incorrectly add electrical flashes to a snow impact.
    V.GearShiftUntil=FMath::Max(V.GearShiftUntil,Clock+.36f);
    const float Damage=float((8.+15.*Amount)*FMath::Clamp(.65+FMath::Abs(Speed.X)/6700.,.65,1.28));
    V.Damage(Damage,Hit);
    return true;
}

FColor Tone(uint32 RGB,double Gain=1.,double Opacity=1.)
{
    auto C=FLinearColor::FromSRGBColor(FColor(uint8(RGB>>16),uint8(RGB>>8),uint8(RGB)))*float(Gain);
    C.A=float(Opacity);
    return C.ToFColor(false);
}

struct FBatch : FProcMeshSection
{
    uint32 Add(FVector P,FVector N,FColor Dye)
    {
        const uint32 K=ProcVertexBuffer.AddDefaulted();
        auto& V=ProcVertexBuffer[K];
        V.Position=P;V.Normal=N;V.Color=Dye;
        const auto Ref=FMath::Abs(N.Z)<.9?FVector::UpVector:FVector::RightVector;
        V.Tangent=FProcMeshTangent((Ref^N).GetSafeNormal(),false);
        SectionLocalBox+=P;
        return K;
    }
    void Face(FVector P,FVector A,FVector B,uint32 RGB)
    {
        const FVector N=(A^B).GetSafeNormal();
        const auto C=Tone(RGB);
        const uint32 K=Add(P-A-B,N,C);
        Add(P-A+B,N,C);Add(P+A+B,N,C);Add(P+A-B,N,C);
        ProcIndexBuffer.Append({K,K+1,K+2,K,K+2,K+3});
    }
    void Box(FVector P,FVector Extent,uint32 Colour)
    {
        FVector X(Extent.X,0,0),Y(0,Extent.Y,0),Z(0,0,Extent.Z);
        Face(P+X,Y,Z,Colour);Face(P-X,Z,Y,Colour);
        Face(P+Y,Z,X,Colour);Face(P-Y,X,Z,Colour);
        Face(P+Z,X,Y,Colour);Face(P-Z,Y,X,Colour);
    }
    void Clump(FVector P,FVector Size,uint32 RGB,double Seed,int32 Sides=10)
    {
        // Irregular, soft snow lobes or smaller tumbling slate chips.
        constexpr int32 Bands=6;
        for(int32 J=0;J<=Bands;J++)
        {
            const double Phi=UE_DOUBLE_PI*(double(J)/Bands-.5);
            const double Z=FMath::Sin(Phi),R=FMath::Cos(Phi);
            for(int32 I=0;I<=Sides;I++)
            {
                const double T=2.*UE_DOUBLE_PI*I/Sides;
                const double Ripple=FMath::Sin(3.*T+Seed)*FMath::Cos(4.*Phi+Seed);
                const FVector Unit(R*FMath::Cos(T),R*FMath::Sin(T),Z);
                const FVector Normal=(Unit/Size).GetSafeNormal();
                const uint32 K=Add(P+Size*Unit*(1.+.081*Ripple),Normal,Tone(RGB,.83+.17*Z+.05*Ripple));
                if(I&&J)
                {
                    const uint32 A=K-Sides-2;
                    if(J>1)ProcIndexBuffer.Append({A,K-1,A+1});
                    if(J<Bands)ProcIndexBuffer.Append({A+1,K-1,K});
                }
            }
        }
    }

    // Broken plates have a dark shear plane, a blue core and a rough snow cap.
    void Slab(FVector P,double W,double D,double H,double Seed)
    {
        constexpr int N=13;
        auto Rim=[&](int I,double Scale,double Height){
            const double A=2.*UE_DOUBLE_PI*I/N;
            const double K=Scale*(.96+.12*FMath::Cos(3.*A+Seed)+.08*FMath::Sin(5.*A-Seed));
            return P+FVector(W*K*FMath::Cos(A),D*K*FMath::Sin(A),
                         H*(Height+.15*FMath::Sin(A+Seed)+.07*FMath::Cos(4.*A)));
        };
        auto Tri=[&](FVector A,FVector B,FVector C,uint32 RGB){
            const auto Normal=((B-A)^(C-A)).GetSafeNormal();
            const auto Colour=Tone(RGB,.94+.06*FMath::Sin(Seed+Normal.Y));
            const auto K=Add(A,Normal,Colour);Add(B,Normal,Colour);Add(C,Normal,Colour);
            ProcIndexBuffer.Append({K,K+2,K+1});
        };
        for(int I=0;I<N;++I){
            const auto A=Rim(I,1.,-.7),B=Rim(I+1,1.,-.7),C=Rim(I+1,.97,.56),D0=Rim(I,.97,.56);
            const auto E=Rim(I,.86,.82),F=Rim(I+1,.86,.82);
            Tri(A,B,C,0x5983a3);Tri(A,C,D0,0x819fb4);
            Tri(D0,C,F,0xc0d9eb);Tri(D0,F,E,0xc0d9eb);
            Tri(E,F,P+FVector(0,0,H),0xf0faff);
        }
    }

    void Powder(FVector P,FVector Axis,double R)
    {
        constexpr int32 N=14;
        const FVector Z(0,0,R);
        const FVector Normal=(Axis^Z).GetSafeNormal();
        const uint32 C=Add(P,Normal,Tone(0xc8e5ff,1.,.155));
        for(int32 I=0;I<=N;I++)
        {
            const double T=2.*UE_DOUBLE_PI*I/N;
            const auto Q=Add(P+R*Axis*FMath::Cos(T)+Z*FMath::Sin(T),Normal,Tone(0xe1eaff,1.,0.));
            if(I)ProcIndexBuffer.Append({C,Q,Q-1});
        }
    }

    UProceduralMeshComponent* Install(AActor& Owner,const TCHAR* Kind,FName ID,FTransform Pose,bool Show=true)
    {
        const FString Path=FString::Printf(TEXT("/Game/Foundry/Scenery/M_%s.M_%s"),Kind,Kind);
        auto* Material=LoadObject<UMaterialInterface>(nullptr,*Path);
        if(!Material)return nullptr;
        auto* Part=NewObject<UProceduralMeshComponent>(&Owner,ID,RF_Transient);
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetupAttachment(Owner.GetRootComponent());
        Part->SetAbsolute(true,true,true);
        Part->SetRelativeTransform(Pose);
        Part->SetCollisionProfileName(TEXT("NoCollision"));
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false);
        Part->SetReceivesDecals(false);
        Part->SetCastShadow(false);
        Part->bAffectDistanceFieldLighting=false;
        Part->bAffectDynamicIndirectLighting=false;
        Part->SetCullDistance(22800.f);
        bEnableCollision=false;
        Part->SetMaterial(0,Material);
        Part->SetProcMeshSection(0,*this);
        Part->SetVisibility(Show);
        Part->RegisterComponent();
        return Part;
    }
};

FTransform Pose(double Fraction,double Side=0.,double Up=0.)
{
    const double S=Fraction*Length();
    return FTransform(Rotation(S),Point(S,Side,Up));
}

void Signage(AActor& Owner,FState& State)
{
    constexpr uint32 Edge=0x536d8b,Iron=0x14283a,Safety=0xfc9b21,White=0xf8f8dd;
    FBatch Plate,ReadyLights,Frame,ArmedLights,Red;
    // A recessed chequer plate with an inlaid mountain and falling ice.
    Plate.Box({0,0,2},{224,PlateHalf+9.,1.5},Edge);
    Plate.Box({0,0,4},{212,PlateHalf,1.},Iron);
    for(double Sign:{-1.,1.})
    {
        Plate.Box({Sign*199.,0,5.6},{9,173,1},Safety);
        Plate.Box({0,Sign*162.,5.6},{190,8,1},Safety);
        for(int I=-3;I<=3;I++)
        {
            Plate.Face({I*46.,Sign*135.,6.},{11.,8.,0.},{-9.,12.,0.},Edge);
            ReadyLights.Box({I*48.,Sign*162.,7.1},{15.,6.,.8},0x50eefa);
        }
        // Mountain icon seen from the driver's side of the pad.
        Plate.Face({9.,Sign*53.,7.},{72.,-Sign*53.,0.},{Sign*8.,11.,0.},White);
        Plate.Face({-64.,Sign*49.,7.},{9,0,0},{0,54,0},White);
    }
    for(int I=0;I<3;++I)
        Plate.Face({66.-I*32.,73.+I*3.,7.},{12,6,0},{-6,12,0},Safety);
    const auto Pad=Pose(SwitchFraction,SwitchSide);
    State.Plate=Plate.Install(Owner,TEXT("CircuitPiston"),TEXT("Ice_PressurePlate"),Pad);
    State.Ready=ReadyLights.Install(Owner,TEXT("Decal"),TEXT("Ice_PlateReady"),Pad);

    // Repeater beacons at the leading and trailing edges with an escape
    // chevron facing oncoming traffic. All posts behind the existing rail.
    for(double X:{-777.,0.,777.})
    {
        constexpr double Y=-1320.;
        Frame.Box({X,Y,121.},{27.,23.,142.},Iron);
        Frame.Box({X,Y,58.},{41.,40.,70.},Edge);
        for(double Z:{152.,201.,253.})Frame.Box({X,Y,Z},{29.,25.,9.},Safety);
        Frame.Box({X,Y,291.},{40.,37.,31.},Edge);
        Frame.Box({X,Y,356.},{48.,44.,11.},Iron);
        Frame.Box({X,Y,370.},{48.,44.,5.},0xd2e6ff);
        ArmedLights.Box({X,Y,334.},{36.,31.,16.},0xffaf2b);
        Frame.Box({X,Y,333.},{34.,29.,14.},0xaa4727);
        Red.Box({X,Y,333.},{38.,33.,18.},0xff3624);
        for(double Sign:{-1.,1.})
            Red.Face({X-42.,Y+Sign*27.,333.},{0.,17.,Sign*15.},{0.,-Sign*4.,6.},0xffcf55);
    }
    for(double X:{-984.,688.})
    {
        Frame.Box({X,-1370.,202.},{24.,116.,82.},Iron);
        Frame.Box({X+24.,-1408.,133.},{16.,14.,140.},Edge);
        // Inactive signs must not suggest a right bend before the left
        // hairpin. The escape arrow replaces the warning during a slide.
        for(double D:{-1.,1.})
            Frame.Face({X-25.,-1370.+D*41.,202.},{0.,-D*41.,60.},{0.,12.,D*7.},Safety);
        Frame.Face({X-25.5,-1370.,145.},{0.,-89.,0.},{0.,0.,9.},Safety);
        Frame.Face({X-26.,-1370.,206.},{0.,-10.,0.},{0.,0.,26.},White);
        Frame.Face({X-26.,-1370.,170.},{0.,-10.,0.},{0.,0.,7.},White);
        Red.Face({X-27.,-1370.,202.},{0.,-102.,0.},{0.,0.,73.},Iron);
        for(double Y:{-1428.,-1331.})for(double D:{-1.,1.})
            Red.Face({X-28.,Y,202.+D*26.},{0.,-27.,D*27.},{0.,D*11.,11.},Safety);
    }
    const auto Chute=Pose(ChuteFraction);
    Frame.Install(Owner,TEXT("CourseSteel"),TEXT("Ice_BeaconPosts"),Chute);
    State.Armed=ArmedLights.Install(Owner,TEXT("Decal"),TEXT("Ice_Amber"),Chute,false);
    State.Beacon=Red.Install(Owner,TEXT("Decal"),TEXT("Ice_Red"),Chute,false);
}

void Snowfield(AActor& Owner,FState& State)
{
    FRandomStream RNG(51794);
    FBatch Powder,Chips;
    for(int32 Row=0;Row<3;Row++)
    {
        FBatch Mass;
        for(int32 I=-4;I<=4;I++)
        {
            const double X=I*133.;
            const double K=1.-FMath::Abs(I)*.068;
            Mass.Clump({X,-133.+RNG.FRandRange(-24.f,9.f),59.*K},{153.,157.*K,131.*K},0xb5cddd,I+.8*Row);
            Mass.Clump({X-42.,-89.,108.*K},{93.,112.*K,107.*K},0xe2f3ff,I-Row*.63);
            for(int32 J=0;J<2;J++)
            {
                const double R=RNG.FRandRange(43.f,89.f);
                Mass.Clump({X+RNG.FRandRange(-82.f,86.f),-R+19.,R*.51},{R,R,R*.76},0xd4eaff,R,7);
            }
        }
        for(int I=-5;I<=5;++I){
            const double H=RNG.FRandRange(91.f,172.f);
            // The following material fills the space between breaking fronts.
            // Vary depth across the chute so the three sheets overlap.
            const double Depth=RNG.FRandRange(128.f,239.f);
            const double X=I*100.+RNG.FRandRange(-37.f,37.f);
            const double Cap=H*(1.-FMath::Square(I/6.)*.53);
            Mass.Slab(FVector(X,-Depth-39.*Row,Cap*.69),RNG.FRandRange(68.f,145.f),Depth,Cap,Row*2.+I);
            if(Row<2){
                const double Lift=RNG.FRandRange(46.f,109.f);
                Mass.Clump(FVector(X,-387.,Lift*.55),FVector(145.,241.,Lift),0x90b5d5,Depth);
                Mass.Slab(FVector(X,-381.,Lift),132.,184.,Lift*.72,Row+Depth);
            }
            for(int J=0;J<6;++J){
                const double W=RNG.FRandRange(12.f,53.f);
                Mass.Slab(FVector(I*99.+RNG.FRandRange(-50.f,50.f),RNG.FRandRange(-74.f,-14.f),RNG.FRandRange(10.f,106.f)),W,W*.87,W*.68,W);
            }
        }
        const FName ID(*FString::Printf(TEXT("Ice_Wave_%d"),Row));
        State.Snow[Row]=Mass.Install(Owner,TEXT("FieldSnowMoving"),ID,Pose(ChuteFraction,-3800.,1800.),false);
    }
    for(int32 I=0;I<80;I++)
    {
        const double X=RNG.FRandRange(-632.f,636.f);
        const double R=RNG.FRandRange(7.f,28.f);
        Chips.Clump({X,RNG.FRandRange(-202.f,36.f),RNG.FRandRange(0.f,220.f)},
                   {R,R*.64,R*.84},I%3?0xb7d8f9:0x465775,X,7);
        if(I>=29)continue;
        const FVector Cloud(X,RNG.FRandRange(-580.f,-190.f),RNG.FRandRange(145.f,338.f));
        const double W=RNG.FRandRange(92.f,204.f);
        Powder.Powder(Cloud,{.76,.65,0},W);
        Powder.Powder(Cloud,{-.65,.76,0},W*.76);
    }
    const auto Origin=Pose(ChuteFraction,-3800.,1800.);
    State.Stones=Chips.Install(Owner,TEXT("FieldSnowMoving"),TEXT("Ice_Slate"),Origin,false);
    State.Spray=Powder.Install(Owner,TEXT("Fade"),TEXT("Ice_Spindrift"),Origin,false);
}

void Visible(UProceduralMeshComponent* P,bool Show)
{
    if(P&&Show!=P->IsVisible())P->SetVisibility(Show);
}

void Animate(FState& S,float Now)
{
    const bool RaisedGoal=Ready(S,Now);
    if(auto* Pad=S.Plate.Get())
    {
        const bool Raised=S.Ready.IsValid()&&S.Ready->IsVisible();
        if(Raised!=RaisedGoal)
        {
            Pad->SetWorldLocation(Point(SwitchFraction*Length(),SwitchSide,RaisedGoal?0.:-1.6));
            Visible(S.Ready.Get(),RaisedGoal);
        }
    }
    const bool Running=S.ReleaseTime>=0.f;
    const double Age=Now-S.ReleaseTime;
    const bool Blink=Running&&FMath::Frac(Age*3.1)<.54;
    Visible(S.Armed.Get(),(S.ArmTime>=0.f||Running)&&!Blink);
    Visible(S.Beacon.Get(),Blink);
    auto Place=[&](UProceduralMeshComponent* Component,double T,double Bob,double Drift)
    {
        if(!Component)return;
        const bool Show=Running&&T>=0.&&Age<EndTime;
        Visible(Component,Show);
        if(!Show)return;
        const double Falling=Front(T);
        const double Z=Surface(Falling)+.025*FMath::Max(0.,-Falling-1190.)+
                   91.*FMath::Max(0.,1.-FMath::Abs(Falling-Rail)/403.)+Bob;
        const double Strength=FMath::Max(.015,Settle(Age));
        const double Distance=ChuteFraction*Length()+Drift;
        const FTransform Location(Rotation(Distance),Point(Distance,Falling,Z),FVector(1.,1.,Strength));
        const double Slope=1.-FMath::SmoothStep(Rail-490.,Rail+90.,Falling);
        const double Spread=FMath::SmoothStep(.04,1.44,T);
        FTransform Wave=Location;
        Wave.SetRotation(Location.GetRotation()*FQuat(FVector::ForwardVector,-Slope*.59));
        Wave.SetScale3D(FVector(.76+.24*Spread,.78+.22*Spread,Strength*(1.+.21*Slope)));
        Component->SetWorldTransform(Wave);
    };
    for(int32 I=0;I<3;I++)
    {
        const double Delay=I*.164;
        const double T=Age-Delay;
        const double Shift=FMath::Sin(T*11.+I*3.2)*Settle(Age);
        // Keep the rear lobes spread along the road after the crest stops.
        const double Rest=FMath::SmoothStep(1.59,1.99,Age);
        auto* Part=S.Snow[I].Get();
        Place(Part,T,23.*Shift,36.*Shift);
        if(Part&&Part->IsVisible()&&I&&Rest>0.)
            Part->AddWorldOffset(Part->GetRightVector()*(-211.*I*Rest));
    }
    Place(S.Spray.Get(),Age-.14,28.*FMath::Sin(Age*9.),59.*FMath::Sin(Age*5.));
    Place(S.Stones.Get(),Age,88.*FMath::Abs(FMath::Sin(Age*8.)),68.*FMath::Sin(Age*8.));
}

struct FCandidate
{
    ACRVehicle* Car;
    FVector Center,Prior,Half;
    int32 Trail;
    bool Approaching;
    double Dt;
};

bool Consume(FTrail& Trail,int32 Serial)
{
    if(Trail.LastSlide==Serial)return false;
    Trail.LastSlide=Serial;
    return true;
}
}

void Build(AActor& Owner,FState& State)
{
    if(State.bBuilt)return;
    State.bBuilt=true;
    State.Trails.Reserve(16);
    if(!Owner.GetRootComponent()||Owner.GetNetMode()==NM_DedicatedServer||
       IsRunningCommandlet()||!FApp::CanEverRender())return;
    Detail::Signage(Owner,State);
    Detail::Snowfield(Owner,State);
#if !UE_BUILD_SHIPPING
    // A frozen VFX pose for the non-driving course camera only. Never arm
    // the actual trigger state or synthesize contacts in this view.
    if(FParse::Param(FCommandLine::Get(),TEXT("CRSlideQA"))&&
       FParse::Param(FCommandLine::Get(),TEXT("CRCourseViews"))&&
       FParse::Param(FCommandLine::Get(),TEXT("CRFoundryQA")))
    {
        FState Preview=State;
        Preview.ReleaseTime=0.f;
        float PoseTime=1.61f;
        FParse::Value(FCommandLine::Get(),TEXT("CRSnowTime="),PoseTime);
        Detail::Animate(Preview,PoseTime);
        State.bInspectPose=true;
    }
#endif
}

FString Tick(AActor& Owner,FState& State,TConstArrayView<ACRVehicle*> Cars,ACRVehicle* Human,float Time)
{
    using namespace Detail;
    FString Alert;
    if(!Owner.HasAuthority()||!FMath::IsFinite(Time)||Time<0.f)return Alert;
#if !UE_BUILD_SHIPPING
    if(State.bInspectPose)return Alert;
#endif
    // The restart lock clears every between-lap trail; a car parked on
    // the plate at the end of cooldown cannot count as a fresh crossing.
    if(State.ReleaseTime<0.f&&Time<State.ReadyAt)
    {
        if(!State.Trails.IsEmpty())State.Trails.Reset();
        return Time<State.NoticeUntil?State.Notice:Alert;
    }
    const auto Pad=Pose(SwitchFraction,SwitchSide),Chute=Pose(ChuteFraction);
    const double L=Length(),Run=ChuteFraction*L;
    State.Trails.RemoveAllSwap([](const FTrail& Trail){return !Trail.Car.IsValid();},EAllowShrinking::No);
    TArray<FCandidate,TInlineAllocator<16>> Field;
    bool Incoming=false,JustArmed=false;
    for(ACRVehicle* V:Cars)
    {
        if(!Live(V))continue;
        const FVector P=V->Collision->GetComponentLocation();
        const FVector Speed=V->Collision->GetPhysicsLinearVelocity();
        if(P.ContainsNaN()||Speed.ContainsNaN()||FVector::DistSquared(P,Chute.GetLocation())>FMath::Square(15500.))continue;

        int32 Index=State.Trails.IndexOfByPredicate([V](const FTrail& E){return E.Car.Get()==V;});
        if(Index==INDEX_NONE)
        {
            Index=State.Trails.AddDefaulted();
            State.Trails[Index].Car=V;
        }
        auto& Path=State.Trails[Index];
        const double Dt=Time-Path.At;
        const bool Continuous=Path.At>=0.f&&Dt>0.&&Dt<=.26&&
            FVector::DistSquared(P,Path.Previous)<FMath::Square(85.+Dt*(Speed.Size()+1800.));
        const FVector Previous=Continuous?Path.Previous:P;
        Path.At=Time;Path.Previous=P;
        const FVector Half=V->Collision->GetScaledBoxExtent();
        const FQuat Shape=Chute.GetRotation().Inverse()*V->Collision->GetComponentQuat();
        const FVector Extent=Shape.GetAxisX().GetAbs()*Half.X+
                             Shape.GetAxisY().GetAbs()*Half.Y+Shape.GetAxisZ().GetAbs()*Half.Z;
        if(Ready(State,Time)&&Continuous&&SwitchCrossing(Pad.InverseTransformPosition(Previous),
            Pad.InverseTransformPosition(P),Half.Y,V->GroundedWheels>=2)&&Arm(State,Time))
        {
            JustArmed=V==Human;
        }

        double Side=0.;
        const double S=CRPolarPort::Project(P,Side);
        const double Height=P.Z-Point(S).Z;
        const auto Motion=Rotation(S).UnrotateVector(Speed);
        const bool CanTrip=Continuous&&S<Run&&Height>-24.&&Height<185.&&V->GroundedWheels>=2&&
                Approach(Run-S,Motion.X,Side,Motion.Y,Half.Y);
        Incoming|=CanTrip;
        const FVector Local=Chute.InverseTransformPosition(P);
        Field.Add(FCandidate{V,Local,Chute.InverseTransformPosition(Previous),Extent,Index,
                              S>Run-13600.&&S<Run+768.&&Motion.X> -150.,Continuous?Dt:0.});
    }
    // A pressure event never releases on its own. Scan all approaches
    // first so field order cannot change who is affected.
    Release(State,Time,Incoming);
    const bool Running=State.ReleaseTime>=0.f;
    const double Age=Time-State.ReleaseTime;
    for(const FCandidate& C:Field)
    {
        auto& Path=State.Trails[C.Trail];
        if(!Live(C.Car))continue;
        if(C.Car==Human&&C.Approaching&&Path.LastSlide!=State.Serial&&Running&&Age<EndTime)
            Alert=TEXT("Лавина слева  •  Правее →");
        if(!Running||Path.LastSlide==State.Serial||FMath::Abs(C.Center.X)>4010.)continue;
        const double OldAge=Age-C.Dt;
        const auto Contact=Intersect(C.Prior,C.Center,C.Half,OldAge,Age);
        if(Contact.Strength<.045||!Consume(Path,State.Serial))continue;
        const bool Struck=Impact(*C.Car,Chute.GetRotation(),Contact);
        if(C.Car==Human)
        {
            State.Notice=Struck?TEXT("Лавина сбила машину с курса"):TEXT("Щит сдержал лавину");
            State.NoticeUntil=Time+1.15f;
            Alert=State.Notice;
        }
    }
    if(Running&&Age>=EndTime)State.ReleaseTime=-1.f;
    Animate(State,Time);
    if(JustArmed)
    {
        State.Notice=TEXT("Плита нажата  •  Правее →");
        State.NoticeUntil=Time+1.2f;
    }
    if(!Alert.IsEmpty())return Alert;
    return Time<State.NoticeUntil?State.Notice:Alert;
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPolarSlideTest,"CrashEscape.Foundry.Avalanche",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPolarSlideTest::RunTest(const FString& Parameters)
{
    using namespace Detail;
    const double Gap=(ChuteFraction-SwitchFraction)*Length();
    TestTrue(TEXT("Plate 85 to 105 m before the snow"),Gap>=8500.&&Gap<=10500.);
    TestTrue(TEXT("Grounded forward sweep arms"),SwitchCrossing({-210,160,91},{207,165,90},84,true));
    TestFalse(TEXT("Stationary car cannot rearm"),SwitchCrossing({0,0,90},{0,0,90},84,true));
    TestFalse(TEXT("Reverse cannot arm"),SwitchCrossing({170,60,90},{-40,60,90},84,true));
    TestFalse(TEXT("Jump avoids pad"),SwitchCrossing({-60,1,345},{50,10,366},84,false));
    TestFalse(TEXT("Other lane avoids pad"),SwitchCrossing({-90,675,85},{80,682,84},95,true));
    FState S;
    TestTrue(TEXT("Plate arms exactly once"),Arm(S,2.f)&&!Arm(S,2.1f));
    TestFalse(TEXT("Empty road never releases"),Release(S,5.f,false)||Release(S,10.03f,false));
    TestTrue(TEXT("Idle plate resets"),S.ReleaseTime<0.f&&S.Serial==0&&Arm(S,12.f));
    TestFalse(TEXT("Distant slow vehicle"),Approach(6400.,850.,-665.,0.,80.));
    TestFalse(TEXT("Retreating vehicle"),Approach(5100.,-2950.,-580.,0.,80.));
    TestFalse(TEXT("Safe approach"),Approach(5100.,2950.,733.,0.,80.));
    TestFalse(TEXT("Insufficient notice"),Approach(1460.,2910.,-500.,0.,80.));
    TestTrue(TEXT("Fast approach fires from farther away"),Approach(6720.,3710.,-335.,11.,83.));
    TestTrue(TEXT("Kerb lane waits for the trailing edge"),
             !Approach(5700.,3000.,-1035.,0.,80.)&&Approach(4710.,3000.,-1035.,0.,80.));
    TestTrue(TEXT("Near slow vehicle can trigger too"),Approach(1980.,1190.,-401.,9.,83.));
    TestTrue(TEXT("Single release on approach"),Release(S,13.f,true)&&!Release(S,13.01f,true));
    TestFalse(TEXT("No repeated activation mid-slide"),Arm(S,13.05f));
    const auto A=Front(1.33);
    Release(S,13.24f,false);
    TestTrue(TEXT("Slide stays on fixed clock"),S.ReleaseTime==13.f&&Front(1.33)==A);
    const auto Hit=[](double Side,double Z,double Age)
    {
        return Intersect({-965,Side,Z},{965,Side,Z},{190,116,48},Age-.2,Age).Strength;
    };
    TestTrue(TEXT("Swept contact across skipped frames"),Hit(-500.,84.,1.95)>.25);
    TestTrue(TEXT("Safe lane stays open"),Hit(510.,75.,1.96)==0.);
    TestTrue(TEXT("Airborne driver clears crest"),Hit(-400.,501.,1.95)==0.);
    TestTrue(TEXT("Before reaching road"),Hit(-830.,85.,1.)==0.);
    TestTrue(TEXT("After dispersal"),Hit(-530.,85.,3.)==0.);
    FTrail Shielded,Next;
    TestTrue(TEXT("Shield and impact consume only their own contact"),
        Consume(Shielded,S.Serial)&&!Consume(Shielded,S.Serial)&&Consume(Next,S.Serial));
    const FVector Kick=Impulse({2800,0,0},.86,1410.);
    TestTrue(TEXT("Loss of speed plus lateral drift"),Kick.X<-1000.&&Kick.X>-2100.&&Kick.Y>415.&&Kick.Z<60.);

    // Drive the real entry points in an isolated test world. A car on
    // the plate without a target only arms it. A second vehicle arrives
    // 1.76 s from the crossing, diverts or stays to receive one dose.
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* Match=W->SpawnActor<ACRGameState>();W->SetGameState(Match);
    Match->StartTime=-3;Match->EndTime=1000;
    W->BeginPlay();Match->HandleBeginPlay();
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const auto Start=Pose(SwitchFraction,SwitchSide,93.);
    auto* Car=W->SpawnActor<ACRVehicle>(Start.GetLocation(),Start.Rotator(),Spawn);
    auto* Driver=W->SpawnActor<ACRDriver>(Start.GetLocation()+FVector(0,263,20),Start.Rotator(),Spawn);
    if(TestNotNull(TEXT("Vehicle"),Car)&&TestNotNull(TEXT("Driver"),Driver))
    {
        Car->bOnFoundryGrid=true;
        Car->Configure(ECRVehicleKind::Baklan);
        const bool Entered=Driver->Enter(Car);
        TestTrue(TEXT("Live entry"),Entered);
        if(Entered)
        {
            FState Probe;
            TArray<ACRVehicle*> Field={Car};
            auto At=[&](float Time,double Distance,double Side,double Speed)
            {
                const auto Q=Rotation(Distance);
                Car->SetActorLocationAndRotation(Point(Distance,Side,93.),Q,false,nullptr,ETeleportType::TeleportPhysics);
                Car->Collision->SetPhysicsLinearVelocity(Q.Vector()*Speed);
                Car->GroundedWheels=4;
                return Tick(*Match,Probe,Field,Car,Time);
            };
            const double Plate=SwitchFraction*Length(),Bank=ChuteFraction*Length();
            const auto Trial=[&](float T)
            {
                At(T,Plate-90.,SwitchSide,1900.);
                At(T+.1f,Plate+100.,SwitchSide,1900.);
                TestTrue(TEXT("Crossing only arms"),Probe.ArmTime>0.f&&Probe.ReleaseTime<0.f);
                At(T+1.f,Bank-5670.,-430.,3100.);
                At(T+1.06f,Bank-5484.,-430.,3100.);
                TestTrue(TEXT("Release follows measured ETA"),Probe.ReleaseTime>0.f);
            };
            const float StartHP=Car->Health;
            Trial(1.f);
            At(3.84f,Bank,570.,3080.);
            TestTrue(TEXT("Changing lane avoids a released slide"),Car->Health==StartHP);
            Car->ShieldUntil=Driver->Time()+2.f;
            At(3.92f,Bank,-321.,3080.);
            Car->ShieldUntil=0;
            At(4.f,Bank,-321.,3080.);
            TestTrue(TEXT("Shield covers the whole passing crest"),Car->Health==StartHP&&
                    Probe.Trails.Num()==1&&Probe.Trails[0].LastSlide==1);
            Tick(*Match,Probe,Field,Car,5.f);
            Tick(*Match,Probe,Field,Car,6.f);
            Trial(16.f);
            At(18.84f,Bank,-250.,3080.);
            const float Damaged=Car->Health;
            TestTrue(TEXT("Contact reduces HP and briefly unloads drivetrain"),Damaged<StartHP&&Car->GearShiftUntil>Driver->Time());
            At(18.91f,Bank,-245.,3080.);
            TestTrue(TEXT("No repeated damage from the same slide"),Car->Health==Damaged);
            Car->Destroy();
            Tick(*Match,Probe,Field,nullptr,19.01f);
            TestTrue(TEXT("Destroyed actors release their trails"),Probe.Trails.IsEmpty());
        }
    }
    W->EndPlay(EEndPlayReason::Quit);
    GEngine->DestroyWorldContext(W);
    W->DestroyWorld(false);
    return true;
}
#endif
}