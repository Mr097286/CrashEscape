#include "CRYardCrane.h"
#include "CRGame.h"
#include "CRPersistentDebris.h"
#include "CRPolishFX.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

namespace CRHoist
{
enum EMode : uint8 { Down,Upstroke,Held,Warning,Downstroke,Dropped };
constexpr float Gate=390.f,Pad=-1170.f,Travel=495.f,ReelZ=840.f;
constexpr float UpTime=.58f,ReleaseTime=1.4f,ResetTime=6.f,HoldTime=.85f,FlashTime=1.4f,DownTime=1.15f;
const FColor Gold(255,173,16),Light(255,222,72),Dark(29,38,53),Steel(72,88,107),Ice(61,205,227);
}

ACRYardWreck::ACRYardWreck()
{
    bReplicates=true;
    bAlwaysRelevant=true;
    SetReplicateMovement(true);
    SetNetUpdateFrequency(30.f);
    SetMinNetUpdateFrequency(6.f);
    Body=CreateDefaultSubobject<UBoxComponent>(TEXT("WreckBody"));
    SetRootComponent(Body);
    Body->InitBoxExtent({218.,88.5,58.5});
    Body->SetMobility(EComponentMobility::Movable);
    Body->SetCanEverAffectNavigation(false);
    Body->SetGenerateOverlapEvents(false);
    Body->SetCollisionObjectType(ECC_PhysicsBody);
    Body->SetCollisionResponseToAllChannels(ECR_Ignore);
    Body->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
    Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Body->SetUseCCD(true);
    Body->SetNotifyRigidBodyCollision(true);
    Body->BodyInstance.SetMassOverride(765.f);
    Body->SetLinearDamping(.07f);
    Body->SetAngularDamping(1.05f);
    Body->SetSimulatePhysics(true);
}

void ACRYardWreck::SetVehicleContact(bool Enabled)
{
    CRDebris::Contacts(Body,Enabled);
    Body->SetCollisionResponseToChannel(ECC_WorldDynamic,Enabled?ECR_Block:ECR_Ignore);
}

ACRYardCrane::ACRYardCrane()
{
    GroundStop=CreateDefaultSubobject<UBoxComponent>(TEXT("RestingWreck"));
    GroundStop->SetupAttachment(RootComponent);
    GroundStop->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GroundStop->SetCollisionObjectType(ECC_WorldStatic);
    GroundStop->SetCollisionResponseToAllChannels(ECR_Block);
    GroundStop->SetGenerateOverlapEvents(false);
    GroundStop->SetCanEverAffectNavigation(false);
    GroundStop->SetMobility(EComponentMobility::Movable);
}

void ACRYardCrane::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ACRYardCrane,Hoist);
}

void ACRYardCrane::MakeGantry()
{
    using namespace CRHoist;
    // Raised, painted tread plate and the approach chevrons are visual only.
    Block({Pad,0,1.2},{350,644,2},Dark);
    for(int S:{-1,1})
    {
        Block({Pad,308.*S,2.6},{332,17,2},Light);
        Block({Pad+161.*S,0,2.7},{13,600,2},Gold);
        for(int I=-1;I<=1;++I)
            Block({Pad+I*94.,124.*S,4.},{40,258,2},I==0?Ice:Light,false,FRotator(0,14*S,0));
        Block({Gate,286.*S,1.4},{388,20,2},Gold);
        Block({Gate,309.*S,1.4},{388,8,2},Dark);
    }
    auto* Footing=Pivot({Gate,-570,0});
    auto* Pier=Pivot(FVector::ZeroVector,Footing);
    Tower=Pier;
    auto* Trolley=Pivot(FVector::ZeroVector,Pier);
    Guide=Trolley;
    auto Beam=[&](FVector A,FVector B,double Depth,FColor Paint)
    {
        const FVector D=B-A;
        Block((A+B)*.5,{D.Size(),Depth,Depth},Paint,false,D.Rotation(),Pier);
    };
    Block({0,0,43},{370,340,86},Dark,true,FRotator::ZeroRotator,Footing);
    Block({0,0,78},{378,346,26},Gold,false,FRotator::ZeroRotator,Footing);
    for(int I=-2;I<=2;++I)Block({-191,I*64.,78},{4,32,25},Dark,false,FRotator(0,0,-18),Footing);
    Round({0,0,108},{295,295,36},Steel,true,FRotator::ZeroRotator,Footing);
    Round({0,0,132},{280,280,18},Dark,false,FRotator::ZeroRotator,Pier);
    Block({38,0,184},{206,258,92},Gold,true,FRotator::ZeroRotator,Pier);
    // Glazed cab on the approach side and a vented counterweight.
    Block({-91,27,246},{133,187,209},Gold,true,FRotator::ZeroRotator,Pier);
    Block({-104,27,282},{121,192,99},Dark,false,FRotator::ZeroRotator,Pier);
    Block({-109,27,282},{116,195,81},FColor(32,101,135),false,FRotator::ZeroRotator,Pier);
    Block({-169,30,282},{6,9,92},Dark,false,FRotator::ZeroRotator,Pier);
    Block({-95,27,356},{161,211,20},Light,false,FRotator::ZeroRotator,Pier);
    for(int I=0;I<4;++I)Block({46,131,164.+15.*I},{132,6,6},Dark,false,FRotator::ZeroRotator,Pier);
    // Solid tower, with an open triangulated jib well above the gameplay volume.
    Block({36,-28,543},{105,126,665},Gold,true,FRotator::ZeroRotator,Pier);
    Block({-19,-28,586},{8,78,462},Dark,false,FRotator::ZeroRotator,Pier);
    for(int I=0;I<5;++I)
        Beam({-26,-65,355.+I*90.},{-26,9,445.+I*90.},14,Light);
    Beam({36,14,610},{36,270,874},38,Steel);
    Block({0,278,882},{128,934,49},Gold,false,FRotator::ZeroRotator,Pier);
    Block({0,278,998},{107,934,28},Light,false,FRotator::ZeroRotator,Pier);
    for(int I=0;I<10;++I)
        Beam({0,-175.+91.*I,I%2?997.:888.},{0,-84.+91.*I,I%2?888.:997.},26,Gold);
    Block({0,-112,819},{156,151,108},Steel,false,FRotator::ZeroRotator,Pier);
    Block({0,-112,814},{159,153,29},Gold,false,FRotator::ZeroRotator,Pier);
    Block({0,570,861},{163,189,62},Dark,false,FRotator::ZeroRotator,Trolley);
    Round({0,570,871},{106,106,171},Steel,false,FRotator(90,0,0),Trolley);
    Round({-90,570,871},{75,75,14},Gold,false,FRotator(90,0,0),Trolley);
    // Travelling carriage, guide wheels and alternating trolley chevrons.
    for(int S:{-1,1})
    {
        Round({90.*S,570,871},{83,83,10},Gold,false,FRotator(90,0,0),Trolley);
        Round({98.*S,570,871},{38,38,10},Dark,false,FRotator(90,0,0),Trolley);
        Round({106.*S,570,871},{18,18,8},Steel,false,FRotator(90,0,0),Trolley);
        Block({0,570.+S*78.,847},{170,28,64},Light,false,FRotator::ZeroRotator,Trolley);
        Round({-90,570.+S*78.,845},{18,18,12},Ice,false,FRotator(90,0,0),Trolley);
    }
    // Closed truss, lower pivot bracing and a suspended counterweight.
    for(int S:{-1,1})
    {
        Beam({59.*S,11,569},{59.*S,280,871},16,Gold);
        Beam({46.*S,-33,888},{46.*S,144,995},14,Steel);
        Beam({48.*S,700,888},{48.*S,735,993},17,Steel);
        Block({78.*S,-116,806},{12,24,164},Dark,false,FRotator::ZeroRotator,Pier);
    }
    for(int I=0;I<3;++I)
        Block({0,-123,713.+I*31.},{184,143,28},I==1?Steel:Dark,false,FRotator::ZeroRotator,Pier);
    for(int I=-2;I<=2;++I)
        Block({-95,-123.+I*26.,744},{8,14,54},Light,false,FRotator(0,0,-24),Pier);
    // Cabin door posts, contrasting visor, roof beacons and work lights.
    for(int S:{-1,1})
    {
        Block({-168,27.+S*86.,281},{9,12,107},Dark,false,FRotator::ZeroRotator,Pier);
        Block({-99,27.+S*99.,280},{10,8,105},Dark,false,FRotator::ZeroRotator,Pier);
        Round({-112,27.+S*70.,373},{34,34,11},Dark,false,FRotator::ZeroRotator,Pier);
        Round({-112,27.+S*70.,389},{23,23,22},FColor(255,87,16),false,FRotator::ZeroRotator,Pier);
        Round({-167,27.+S*53.,206},{30,30,18},Dark,false,FRotator(90,0,0),Pier);
        Round({-178,27.+S*53.,206},{21,21,6},FColor(255,240,172),false,FRotator(90,0,0),Pier);
    }
    Block({-175,27,343},{46,217,11},Dark,false,FRotator(11,0,0),Pier);
    Block({-171,27,235},{11,208,12},Steel,false,FRotator::ZeroRotator,Pier);
    Beam({-177,17,243},{-177,79,265},4,Dark);
    // Tie the traffic light into the mast.
    Beam({31,25,448},{-17,135,463},18,Dark);
    Beam({31,25,535},{-17,135,535},18,Dark);
    Block({-17,140,487},{25,96,238},Dark,false,FRotator::ZeroRotator,Pier);
    const FColor Lights[]={FColor(255,43,27),FColor(255,215,27),FColor(45,255,140)};
    for(int I=0;I<3;++I)
    {
        Round({-34,140,561.-I*74.},{66,66,19},Steel,false,FRotator(90,0,0),Pier);
        Signals.Add(Round({-48,140,561.-I*74.},{52,52,15},Lights[I],false,FRotator(90,0,0),Pier));
    }
}

void ACRYardCrane::MakeLoad()
{
    using namespace CRHoist;
    Hook=Pivot({Gate,0,0});
    Salvage=Pivot(FVector::ZeroVector,Hook);
    // Burnt-out long roof built from sheet, rails and bare hubs in its own local space.
    // No vehicle asset, paint, door, wheel or rig is taken from the playable fleet.
    Salvage->SetRelativeRotation(FRotator(0,53,-1.7));
    const double Roof=142.;
    const FColor Teal(40,143,145),Faded(90,183,170),Shadow(25,65,66),Rust(157,65,29),
        OrangeRust(206,107,48),Ash(57,42,38),Lead(105,107,97),Glass(50,96,98),Black(26,27,31),
        Pale(209,207,167),Red(187,46,15);
    const FRotator Flat=FRotator::ZeroRotator;
    auto Panel=[&](FVector P,FVector D,FColor C,FRotator R=FRotator::ZeroRotator)
    {return Block(P,D,C,false,R,Salvage);};
    auto Rail=[&](FVector A,FVector B,double D,FColor C)
    {const FVector L=B-A;return Panel((A+B)*.5,{L.Size()+1.,D,D},C,L.Rotation());};
    auto Disc=[&](FVector P,double R,double H,FColor C,FRotator Q)
    {return Round(P,{2.*R,2.*R,H},C,false,Q,Salvage);};
    Cargo=Panel({-6,0,16},{431,160,20},Ash);
    Panel({-36,0,33},{333,152,23},Shadow);
    Panel({-198,0,51},{55,180,51},Teal,FRotator(-7,-3,0));
    // Folded roof stations: kinked gutters and an exposed, empty greenhouse.
    const FVector Ribs[]={{-206,0,123},{-174,0,150},{-93,0,152},{-43,0,139},{8,0,143},{57,0,136},{82,0,143}};
    for(int I=0;I<6;++I)
    {
        const auto A=Ribs[I], B=Ribs[I+1];
        Panel((A+B)*.5,{(B-A).Size()+5.,162.,8.},I==0||I==3?Rust:Pale,(B-A).Rotation());
        for(double K:{-79.,79.})Rail(A+FVector(0,K,0),B+FVector(0,K,0),7,Teal);
    }
    for(double Dir:{-1.,1.})
    {
        const double Y=Dir*88.;
        Rail({-212,Y,71},{-174,Dir*79.,149},13,Rust);
        Rail({-108,Y,72},{-119,Dir*79.,151},9,Teal);
        Rail({-21,Y,71},{-39,Dir*79.,116},8,Shadow);
        Rail({-39,Dir*79.,116},{-23,Dir*79.,139},8,Rust);
        Rail({120,Y,83},{76,Dir*79.,141},11,Faded);
        Rail({-214,Y,82},{-49,Y,78},9,Teal);
        Rail({-63,Y,75},{45,Y,83},7,Rust);
        Rail({43,Y,83},{119,Y,76},8,Teal);
        Panel({-192,Y,64},{62,11,29},Teal,FRotator(-5,0,0));
        Panel({-59,Y,49},{75,9,65},Shadow,FRotator(-6,0,0));
        Panel({-55,Dir*95.,53},{71,6,54},Faded,FRotator(-13,-6*Dir,2));
        Panel({-77,Dir*99.,65},{21,5,6},Black);
        Panel({-69,Dir*99.,34},{48,4,9},Rust,FRotator(17,0,0));
        Rail({-92,Y,14},{14,Y,16},11,Rust);
        Rail({13,Y,16},{100,Y,10},10,Teal);
        for(double Ax:{-144.,143.})
        {
            // The body bridges each wheel well. Inside is a brake disc, no tyre.
            const FRotator Axis(0,0,90);
            Disc({Ax,Dir*60.,36},35,30,Black,Axis);
            Disc({Ax,Dir*76.,36},25,9,Rust,Axis);
            Disc({Ax,Dir*82.,36},16,7,Lead,Axis);
            Disc({Ax,Dir*89.,36},8,10,Ash,Axis);
            for(int J=0;J<6;++J)
            {
                const double A=PI*J/6.,B=PI*(J+1)/6.;
                const auto P=[&](double T){return FVector(Ax+49.*FMath::Cos(T),Dir*94.,29.+47.*FMath::Sin(T));};
                Rail(P(A),P(B),13,J==2||J==4?Rust:Teal);
            }
            Panel({Ax,Y,75},{83,12,17},Faded,FRotator(-3,0,0));
        }
        Panel({-222,Dir*70.,56},{12,31,25},Black);
        Panel({-229,Dir*71.,65},{5,23,11},Red);
        Panel({-150,Dir*84.,103},{37,4,31},Glass,FRotator(8,0,Dir*8.));
        Rail({-105,Dir*80.,84},{-149,Dir*81.,102},5,Ash);
        // Stripped seats and door apertures with folded window frames.
        Panel({-8,Dir*47.,72},{23,57,65},Ash,FRotator(18,0,0));
        Panel({-29,Dir*47.,109},{20,36,19},Black,FRotator(12,0,0));
        Rail({-107,Y,29},{-96,Y,71},11,OrangeRust);
        Panel({-100,Dir*70.,54},{26,29,53},Ash);
    }
    // A cocked rusty door, attached as a single piece until contact.
    auto* Door=Panel({33,105,49},{104,12,62},Teal,FRotator(6,-15,7));
    Panels.Add(Door);
    auto Child=[&](UStaticMeshComponent* Piece,UStaticMeshComponent* Root)
    {Piece->AttachToComponent(Root,FAttachmentTransformRules::KeepWorldTransform);};
    Child(Panel({27,113,36},{82,6,22},Rust,FRotator(12,-15,8)),Door);
    Child(Panel({-2,123,65},{22,6,7},Black,FRotator(0,-15,0)),Door);
    Child(Rail({-13,121,73},{-17,118,124},6,Teal),Door);
    Child(Rail({-17,118,124},{44,103,114},5,Rust),Door);
    Panel({34,-87,53},{102,11,63},Teal,FRotator(5,14,-3));
    Panel({-204,0,68},{41,173,27},Shadow,FRotator(-9,0,0));
    Panel({-235,0,34},{18,188,12},Lead,FRotator(0,5,-11));
    Panel({118,0,68},{30,160,36},Black);
    Panel({148,0,65},{65,131,43},Ash);
    // Buckled hood with asymmetric longitudinal ridges and exposed engine.
    for(int I=0;I<5;++I)
    {
        const double Y=-74.+I*36.;
        Panel({128,Y,93.+I},{63,37,8},I==3?Rust:Teal,FRotator(16.+I*4,0,0));
        Panel({176,Y,94.-I*3},{57,37,9},I%2?Rust:Faded,FRotator(-29.-I*6,3*I,6));
        Panel({206,Y,86.-I*5},{27,34,11},I==3?Teal:OrangeRust,FRotator(38,0,9));
    }
    Panel({207,0,51},{24,178,42},Black,FRotator(-6,6,-6));
    for(int J=0;J<5;++J)Panel({220.,0,39.+J*6.},{5,99,3},Lead,FRotator(0,6,-6));
    Disc({216,64,58},19,18,Black,FRotator(90,0,0));
    Disc({231,-69,62},18,9,Rust,FRotator(90,0,0));
    Disc({237,-69,62},13,5,Pale,FRotator(90,0,0));
    auto* Fender=Panel({233,10,26},{19,185,17},Lead,FRotator(0,12,-9));
    Panels.Add(Fender);
    Child(Panel({234,94,12},{64,13,16},Rust,FRotator(-11,21,0)),Fender);
    Child(Panel({245,18,24},{12,47,19},Ash,FRotator(0,12,-6)),Fender);
    ShellOrigin=Salvage->GetRelativeTransform();
    for(UStaticMeshComponent* M:Panels)PanelOrigins.Add(M->GetRelativeTransform());
    FRandomStream Patina(317);
    for(int I=0;I<34;++I)
    {
        const double X=Patina.FRandRange(-171.f,44.f),Y=Patina.FRandRange(-76.f,76.f);
        const double Z=(X<-92.?156.:X<-42.?156.-.26*(X+92.):144.+.055*(X+42.));
        Panel({X,Y,Z+1.},{Patina.FRandRange(5.f,27.f),Patina.FRandRange(3.f,15.f),2.},
            I%3?Rust:OrangeRust,FRotator(0,Patina.FRandRange(-32.f,32.f),0));
    }
    Round({0,0,Roof+3},{168,168,18},Dark,false,FRotator::ZeroRotator,Hook);
    Round({0,0,Roof+24},{151,151,29},Gold,false,FRotator::ZeroRotator,Hook);
    Round({0,0,Roof+40},{155,155,8},Ice,false,FRotator::ZeroRotator,Hook);
    Round({0,0,Roof+53},{110,110,21},Steel,false,FRotator::ZeroRotator,Hook);
    HookTop=float(Roof+62.);
    for(int Sign:{-1,1})
        Lines.Add(Round({Gate,Sign*29.,0},{7,7,100},Dark));
    CableScale=Lines[0]->GetRelativeScale3D().Z;
    GroundStop->SetRelativeLocationAndRotation({Gate,0,Roof*.48},FRotator(0,53,0));
    GroundStop->SetBoxExtent({218.,88.5,Roof*.48},false);
}

float ACRYardCrane::ServerClock() const
{
    const auto* State=GetWorld()->GetGameState();
    return State?State->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();
}

float ACRYardCrane::HeightAt(float Now) const
{
    using namespace CRHoist;
    const float Elapsed=FMath::Max(Now-Hoist.At,0.f);
    switch(Hoist.Mode)
    {
    case Upstroke:return FMath::Lerp(Hoist.From,Travel,FMath::SmoothStep(0.f,UpTime,Elapsed));
    case Held:case Warning:case Dropped:return Travel;
    case Downstroke:return Travel*(1.f-FMath::SmoothStep(0.f,DownTime,Elapsed));
    default:return 0.f;
    }
}

bool ACRYardCrane::Occupied(bool Strip) const
{
    using namespace CRHoist;
    const FTransform& Frame=GetActorTransform();
    const FVector Centre=Strip?FVector(Pad,0,100):FVector(Gate,0,360);
    const FVector Half=Strip?FVector(175,322,115):FVector(495,310,380);
    FCollisionObjectQueryParams Objects;
    for(auto C:{ECC_PhysicsBody,ECC_Vehicle,ECC_Pawn,ECC_WorldDynamic})Objects.AddObjectTypesToQuery(C);
    TArray<FOverlapResult> Hits;
    GetWorld()->OverlapMultiByObjectType(Hits,Frame.TransformPosition(Centre),Frame.GetRotation(),Objects,
        FCollisionShape::MakeBox(Half*Frame.GetScale3D().GetAbs()),FCollisionQueryParams(SCENE_QUERY_STAT(YardMagnet),false,this));
    for(const auto& H:Hits)
    {
        const auto* Car=Cast<ACRVehicle>(H.GetActor());
        if(!Strip)
        {
            // The broadphase also contains sleeping vehicles and loose props.
            // Neither triggers nor return strokes apply impulses to them.
            if(Car||Cast<APawn>(H.GetActor()))return true;
            const auto* Comp=H.GetComponent();
            if(Comp&&Comp->IsSimulatingPhysics()&&Comp->GetMass()>100.f)return true;
            continue;
        }
        if(!Car||!IsValid(Car->Driver.Get())||Car->Driver->Vehicle.Get()!=Car||Car->Health<=0||
            Car->Driver->bDead||Car->IsTeleporting()||Car->IsPhasing())continue;
        const FVector P=Frame.InverseTransformPosition(Car->GetActorLocation());
        if(FMath::Abs(P.Y)>322.||P.X<Pad-20.||P.X>Pad+175.||P.Z<0.||P.Z>193.)continue;
        const FVector V=Car->UsesRigidBody()?Car->Collision->GetPhysicsLinearVelocity():Car->GetVelocity();
        if((V|GetActorForwardVector())>95.)return true;
    }
    return false;
}

void ACRYardCrane::SwitchTo(uint8 Next,float Now)
{
    Hoist.From=HeightAt(Now);
    Hoist.Mode=Next;
    Hoist.At=Now;
    FlushNetDormancy();
    ForceNetUpdate();
    SyncLoad();
    PoseHoist(Now);
}

void ACRYardCrane::StepHoist(float Now)
{
    using namespace CRHoist;
    const float Age=Now-Hoist.At;
    const float SinceTrigger=Now-Hoist.CycleAt;
    switch(Hoist.Mode)
    {
    case Down:
        if(Occupied(true))
        {
            Hoist.CycleAt=Now;
            SwitchTo(Upstroke,Now);
        }
        break;
    case Upstroke:
        if(Age>=UpTime)SwitchTo(Held,Now);
        break;
    case Held:
        if(Hoist.CycleAt>=0.f)
        {
            if(SinceTrigger>=.72f)SwitchTo(Warning,Now);
        }
        else if(Age>=HoldTime&&!Occupied(false))SwitchTo(Warning,Now);
        break;
    case Warning:
        if(Hoist.CycleAt>=0.f)
        {
            // The first pass lifts the load. A closely following driver or a
            // pedestrian under the magnet can delay the release indefinitely.
            if(SinceTrigger>=ReleaseTime&&!Occupied(false))ReleaseLoad(Now);
        }
        else if(Occupied(false)||Occupied(true))SwitchTo(Held,Now);
        else if(Age>=FlashTime)SwitchTo(Downstroke,Now);
        break;
    case Dropped:
        if(!IsValid(Hoist.Wreck.Get())||Age>=ResetTime)
        {
            ResetLoad(Now);
        }
        else if(!Hoist.bSolid&&bLanded&&ContactClear())
        {
            Hoist.bSolid=true;
            Hoist.Wreck->SetVehicleContact(true);
            ForceNetUpdate();
        }
        break;
    case Downstroke:
        if(Occupied(false)||Occupied(true))SwitchTo(Upstroke,Now);
        else if(Age>=DownTime)SwitchTo(Down,Now);
        break;
    }
}

void ACRYardCrane::PoseHoist(float Now)
{
    using namespace CRHoist;
    if(!Cargo)return;
    const float Lift=HeightAt(Now);
    const bool Locked=Hoist.Mode==Down;
    const auto Blocking=Locked?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision;
    if(GroundStop->GetCollisionEnabled()!=Blocking)GroundStop->SetCollisionEnabled(Blocking);
    // Keep the parked blocker stationary. Only the cosmetic salvage moves.
    const bool Released=Hoist.Mode==Dropped;
    const float T=Hoist.CycleAt<0.f?0.f:FMath::Max(0.f,Now-Hoist.CycleAt);
    // A turntable slews the entire tower. The carriage follows the rail
    // out to the chase lane while the load trails the jib by 48 ms.
    const double Snap=Released?FMath::Max(0.,double(Now-Hoist.At)):FMath::Max(0.,double(T)-1.4);
    const double Recoil=Released?FMath::Exp(-3.2*Snap)*FMath::Sin(10.*Snap):0.;
    const auto Slew=[](double Age)
    {
        return -35.*FMath::SmoothStep(.11,.72,Age)*(1.-FMath::SmoothStep(.77,1.32,Age));
    };
    const auto Extension=[](double Age)
    {
        return 70.*FMath::SmoothStep(.52,1.29,Age)*(1.-FMath::SmoothStep(1.47,2.4,Age));
    };
    if(Tower)Tower->SetRelativeRotation(FRotator(0,Slew(T)+3.6*Recoil,0));
    if(Guide)Guide->SetRelativeLocation(FVector(0,Extension(T),0));
    const double Delayed=double(T)-.048;
    const double Heading=Slew(Delayed)+5.6*Recoil;
    const double Swing=FMath::SmoothStep(.12,.6,double(T))*FMath::Exp(-1.6*Snap);
    const double Height=Lift-33.*FMath::SmoothStep(.64,1.4,double(T))+
        (Released?34.*(1.-FMath::Exp(-4.*Snap)*FMath::Cos(12.*Snap)):0.);
    const FVector Centre=FVector(Gate,-570,Height)+
        FRotator(0,Heading,0).RotateVector(FVector(0,570.+Extension(Delayed),0));
    Hook->SetRelativeLocationAndRotation(Centre,
        FRotator(2.8*Swing*FMath::Sin(6.732*T),4.4*Swing*FMath::Cos(4.5*T),
            Heading+4.8*Swing*FMath::Sin(5.5*T)));
    for(int I=0;I<Lines.Num();++I)
    {
        auto& Line=Lines[I];
        const double Y=I==0?-29.:29.;
        const FVector Upper=Guide?GetActorTransform().InverseTransformPosition(
            Guide->GetComponentTransform().TransformPosition(FVector(0,570.+Y,ReelZ))):FVector(Gate,Y,ReelZ);
        const FVector Lower=Hook->GetRelativeTransform().TransformPosition(FVector(0,Y,HookTop));
        const FVector Span=Upper-Lower;
        FVector Scale=Line->GetRelativeScale3D();
        Scale.Z=CableScale*Span.Size()/100.;
        Line->SetRelativeTransform(FTransform(FQuat::FindBetweenNormals(FVector::UpVector,Span.GetSafeNormal()),
            (Upper+Lower)*.5,Scale));
    }
    const int32 Lamp=Released?0:Locked?0:Hoist.Mode==Held&&T<1.f?2:
        (FMath::FloorToInt(FMath::Max(0.f,Now-Hoist.At)*7.f)%2?INDEX_NONE:1);
    if(Lit!=Lamp)
    {
        Lit=Lamp;
        for(int I=0;I<Signals.Num();++I)Signals[I]->SetVisibility(I==Lit);
    }
}

void ACRYardCrane::OnRep_Hoist()
{
    if(!Cargo)return;
    SyncLoad();
    const bool Idle=Hoist.Mode==CRHoist::Down||(Hoist.Mode==CRHoist::Held&&Hoist.CycleAt<0.f);
    SetActorTickInterval(0.f);
    SetActorTickEnabled(HasAuthority()||!Idle);
    PoseHoist(ServerClock());
}

void ACRYardCrane::BeginPlay()
{
    Super::BeginPlay();
    MakeGantry();
    MakeLoad();
    if(!Cargo){SetActorTickEnabled(false);return;}
    Lit=-2;
    if(HasAuthority()&&Occupied(false))SwitchTo(CRHoist::Held,ServerClock());
    else OnRep_Hoist();
}

void ACRYardCrane::ReleaseLoad(float Now)
{
    PoseHoist(Now);
    const auto BasePose=Salvage->GetComponentTransform();
    FActorSpawnParameters S;
    S.Owner=this;
    S.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Wreck=GetWorld()->SpawnActor<ACRYardWreck>(BasePose.TransformPosition({-6,0,60}),BasePose.Rotator(),S);
    if(!Wreck||!Wreck->Body->IsSimulatingPhysics())
    {
        if(Wreck)Wreck->Destroy();
        Hoist.CycleAt=-1.f;
        SwitchTo(CRHoist::Held,Now);
        return;
    }
    const FQuat Q=GetActorQuat();
    Wreck->Body->SetPhysicsLinearVelocity(Q.RotateVector(FVector(13,-11,-180)));
    Wreck->Body->SetPhysicsAngularVelocityInDegrees(Q.RotateVector(FVector(8,-5,9)));
    Wreck->Body->OnComponentHit.AddDynamic(this,&ACRYardCrane::CargoHit);
    Hoist.Wreck=Wreck;
    SwitchTo(CRHoist::Dropped,Now);
    ACRPolishFX::Contact(GetWorld(),Hook->GetComponentTransform().TransformPosition(FVector(0,0,HookTop-57)),
        GetActorUpVector(),GetActorRightVector()*190.,.67f,0,2);
}

// The free-falling load only sees the ground. A late arrival in the landing
// zone must clear its actual footprint before vehicle contacts switch on.
bool ACRYardCrane::ContactClear() const
{
    const auto* Box=Hoist.Wreck->Body.Get();
    FCollisionObjectQueryParams Types;
    for(auto C:{ECC_PhysicsBody,ECC_Vehicle,ECC_Pawn,ECC_WorldDynamic})Types.AddObjectTypesToQuery(C);
    TArray<FOverlapResult> Hits;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(YardLanding),false,this);
    Query.AddIgnoredActor(Hoist.Wreck.Get());
    GetWorld()->OverlapMultiByObjectType(Hits,Box->GetComponentLocation(),Box->GetComponentQuat(),Types,
        FCollisionShape::MakeBox(Box->GetScaledBoxExtent()+FVector(8)),Query);
    for(const auto& H:Hits)if(Cast<ACRVehicle>(H.GetActor())||Cast<APawn>(H.GetActor()))return false;
    return true;
}

void ACRYardCrane::ResetLoad(float Now)
{
    auto* Old=Hoist.Wreck.Get();
    Hoist.Wreck=nullptr;
    Hoist.CycleAt=-1.f;
    Hoist.bCaught=Hoist.bSolid=bLanded=false;
    SwitchTo(CRHoist::Held,Now);
    if(IsValid(Old))Old->Destroy();
}

void ACRYardCrane::SyncLoad()
{
    const bool Free=Hoist.Mode==CRHoist::Dropped;
    const bool BodyReady=Free&&IsValid(Hoist.Wreck.Get());
    if(BodyReady)
    {
        Hoist.Wreck->SetVehicleContact(Hoist.bSolid);
        if(Salvage->GetAttachParent()!=Hoist.Wreck->Body.Get())
        {
            Salvage->AttachToComponent(Hoist.Wreck->Body,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
            Salvage->SetRelativeLocation({6,0,-60});
        }
    }
    else if(!Free)
    {
        Salvage->AttachToComponent(Hook,FAttachmentTransformRules::KeepRelativeTransform);
        Salvage->SetRelativeTransform(ShellOrigin);
    }
    // A joining client can receive the crane before the replicated body.
    Salvage->SetVisibility(!Free||BodyReady,true);
    const bool Scatter=BodyReady&&Hoist.bCaught;
    if(Scatter==bPanelsOff)return;
    bPanelsOff=Scatter;
    const FQuat Frame=GetActorQuat();
    for(int I=0;I<Panels.Num();++I)
    {
        auto* M=Panels[I].Get();
        if(!Scatter)
        {
            M->SetSimulatePhysics(false);
            M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            M->AttachToComponent(Salvage,FAttachmentTransformRules::KeepRelativeTransform);
            M->SetRelativeTransform(PanelOrigins[I]);
            M->SetVisibility(!Free,true);
            continue;
        }
        // Cosmetic pieces bounce off scenery only. Both are reused at reset.
        M->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
        M->SetCollisionObjectType(ECC_PhysicsBody);
        M->SetCollisionResponseToAllChannels(ECR_Ignore);
        M->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
        M->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        M->SetSimulatePhysics(true);
        M->SetMassOverrideInKg(NAME_None,I?22.f:31.f,true);
        M->SetPhysicsLinearVelocity(Frame.RotateVector(I?FVector(772,251,307):FVector(235,435,388)));
        M->SetPhysicsAngularVelocityInDegrees(Frame.RotateVector(I?FVector(-31,431,243):FVector(146,-321,67)));
    }
}

void ACRYardCrane::CargoHit(UPrimitiveComponent* Mine,AActor* Other,UPrimitiveComponent* Their,
                           FVector Impulse,const FHitResult& Hit)
{
    if(!HasAuthority()||!IsValid(Hoist.Wreck.Get())||Mine!=Hoist.Wreck->Body.Get()||
        !Other||Other==this||!Their||Impulse.SizeSquared()<FMath::Square(14000.))return;
    if(auto* Pursuer=Cast<ACRVehicle>(Other))
    {
        if(!Hoist.bSolid||Hoist.bCaught)return;
        Hoist.bCaught=true;
        ForceNetUpdate();
        ACRPolishFX::Burst(GetWorld(),Hit.ImpactPoint,ACRPolishFX::Impact,.95f,Hit.ImpactNormal);
        ACRPolishFX::Contact(GetWorld(),Hit.ImpactPoint,Hit.ImpactNormal,Pursuer->GetVelocity(),.96f,0,2);
    }
    else if(!bLanded&&FMath::Abs(Hit.ImpactNormal.Z)>.5)
    {
        bLanded=true;
        ACRPolishFX::Burst(GetWorld(),Hit.ImpactPoint,ACRPolishFX::Landing,.74f,GetActorUpVector());
        ACRPolishFX::Contact(GetWorld(),Hit.ImpactPoint,GetActorUpVector(),GetActorForwardVector()*300.,.65f,0);
    }
}

void ACRYardCrane::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const float Now=ServerClock();
    if(HasAuthority())
    {
        StepHoist(Now);
        // Keep physics callbacks restricted to state changes.
        if(Hoist.bCaught&&!bPanelsOff)SyncLoad();
    }
    if(Hoist.Mode!=CRHoist::Down)PoseHoist(Now);
}

void ACRYardCrane::EndPlay(const EEndPlayReason::Type Reason)
{
    if(HasAuthority()&&IsValid(Hoist.Wreck.Get()))Hoist.Wreck->Destroy();
    Super::EndPlay(Reason);
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRYardCraneTest,"CrashEscape.Yard.Crane",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FCRYardCraneTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
    State->StartTime=-10.f;State->EndTime=10000.f;
    W->BeginPlay();State->HandleBeginPlay();
    FActorSpawnParameters S;S.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const FRotator Yaw(0,37,0);
    auto* Crane=W->SpawnActor<ACRYardCrane>(FVector(800,200,600),Yaw,S);
    if(TestTrue(TEXT("Own empty salvage and two ropes"),Crane&&Crane->Cargo&&Crane->Lines.Num()==2))
    {
        const auto At=[&](double X,double Y,double Z){return Crane->GetActorTransform().TransformPosition({X,Y,Z});};
        auto* Car=W->SpawnActor<ACRVehicle>(At(CRHoist::Pad,0,95),Yaw,S);
        Car->Configure(ECRVehicleKind::Hornet);
        const auto Stop=[&](){return Crane->GroundStop->GetCollisionEnabled()!=ECollisionEnabled::NoCollision;};
        auto Drive=[&](){Car->Collision->SetPhysicsLinearVelocity(Crane->GetActorForwardVector()*2100.);};
        Drive();Crane->StepHoist(1.f);
        TestTrue(TEXT("Unoccupied moving cars cannot request lift"),Stop());
        auto* Driver=W->SpawnActor<ACRDriver>(At(CRHoist::Pad,-245,95),Yaw,S);
        TestTrue(TEXT("Physical driver enters trigger car"),Driver->Enter(Car));
        Drive();Crane->StepHoist(2.f);Crane->PoseHoist(2.29f);
        TestTrue(TEXT("Strip opens crossing and winch is moving"),!Stop()&&
            FMath::IsNearlyEqual(Crane->Hook->GetRelativeLocation().Z,247.5,1.));
        const double Rope=Crane->Lines[0]->GetRelativeScale3D().Z;
        Crane->StepHoist(2.61f);
        TestTrue(TEXT("Open passage and wound cable"),Crane->Hoist.Mode==CRHoist::Held&&
            Crane->Hook->GetRelativeLocation().Z>=490.&&Crane->Lines[0]->GetRelativeScale3D().Z<Rope);
        Car->SetActorLocation(At(1350,0,95),false,nullptr,ETeleportType::TeleportPhysics);
        auto* Parked=W->SpawnActor<ACRVehicle>(At(CRHoist::Gate,0,95),Yaw,S);
        Parked->Configure(ECRVehicleKind::Muscle);
        Parked->Collision->PutRigidBodyToSleep();
        const auto Before=Parked->GetActorTransform();
        Crane->StepHoist(2.85f);
        Crane->StepHoist(3.55f);
        TestTrue(TEXT("Sleeping car holds the warning without being moved"),Crane->Hoist.Mode==CRHoist::Warning&&
            !Crane->Hoist.Wreck&&Parked->GetActorTransform().Equals(Before)&&!Parked->GetAttachParentActor()&&!Stop());
        Parked->SetActorLocation(At(0,1200,95),false,nullptr,ETeleportType::TeleportPhysics);
        Crane->StepHoist(3.6f);
        auto* Wreck=Crane->Hoist.Wreck.Get();
        if(TestTrue(TEXT("Only the scrap chassis is released"),Wreck&&Crane->Hoist.Mode==CRHoist::Dropped&&
            Crane->Salvage->GetAttachParent()==Wreck->Body.Get()&&Wreck->Body->IsSimulatingPhysics()&&
            Wreck->Body->GetCollisionResponseToChannel(ECC_PhysicsBody)==ECR_Ignore))
        {
            FHitResult H;
            H.ImpactPoint=Wreck->GetActorLocation();
            H.ImpactNormal=FVector::UpVector;
            Crane->CargoHit(Wreck->Body,Car,Car->Collision,FVector(200000,0,0),H);
            TestFalse(TEXT("No car impact while airborne"),Crane->Hoist.bCaught);
            Crane->bLanded=true;
            Parked->SetActorLocation(H.ImpactPoint,false,nullptr,ETeleportType::TeleportPhysics);
            Crane->StepHoist(4.3f);
            TestFalse(TEXT("Late vehicle cannot be trapped in the hull"),Crane->Hoist.bSolid);
            Parked->SetActorLocation(At(0,1200,95),false,nullptr,ETeleportType::TeleportPhysics);
            Crane->StepHoist(4.4f);
            TestTrue(TEXT("Landed wreck reacts to the next vehicle"),Crane->Hoist.bSolid&&
                Wreck->Body->GetCollisionResponseToChannel(ECC_PhysicsBody)==ECR_Block);
            Crane->CargoHit(Wreck->Body,Car,Car->Collision,FVector(200000,0,0),H);
            Crane->SyncLoad();
            TestTrue(TEXT("Impact frees both cosmetic panels"),Crane->Hoist.bCaught&&Crane->Panels.Num()==2&&
                Crane->Panels[0]->IsSimulatingPhysics()&&Crane->Panels[1]->IsSimulatingPhysics());
        }
        Crane->StepHoist(10.f);
        TestTrue(TEXT("Route cleared and both pieces recovered without extra actors"),!IsValid(Wreck)&&
            Crane->Salvage->GetAttachParent()==Crane->Hook.Get()&&!Crane->bPanelsOff&&!Stop());
        for(int I=0;I<Crane->Panels.Num();++I)
        {
            const auto* M=Crane->Panels[I].Get();
            TestTrue(TEXT("Panel returned to original mount"),M->GetAttachParent()==Crane->Salvage.Get()&&
                M->GetRelativeTransform().Equals(Crane->PanelOrigins[I],.01)&&!M->IsSimulatingPhysics());
        }
        Crane->StepHoist(11.f);
        TestTrue(TEXT("Warning precedes descent"),Crane->Hoist.Mode==CRHoist::Warning&&!Stop());
        Crane->StepHoist(12.5f);Crane->PoseHoist(12.9f);
        const double Partial=Crane->Hook->GetRelativeLocation().Z;
        TestTrue(TEXT("Controlled descent"),Partial>0.&&Partial<490.&&!Stop());
        auto* Walker=W->SpawnActor<ACRDriver>(At(CRHoist::Gate,0,105),Yaw,S);
        Crane->StepHoist(12.9f);
        TestTrue(TEXT("Late pedestrian reverses descent without snapping"),Crane->Hoist.Mode==CRHoist::Upstroke&&
            FMath::IsNearlyEqual(Crane->Hook->GetRelativeLocation().Z,Partial,.1)&&!Stop());
        Walker->SetActorLocation(At(0,1300,105),false,nullptr,ETeleportType::TeleportPhysics);
        Crane->StepHoist(13.6f);Crane->StepHoist(14.6f);Crane->StepHoist(16.1f);Crane->StepHoist(17.5f);
        TestTrue(TEXT("Empty lane closes once grounded"),Stop()&&Crane->Hoist.Mode==CRHoist::Down);
        Car->SetActorLocation(At(CRHoist::Pad,0,95),false,nullptr,ETeleportType::TeleportPhysics);
        Drive();Crane->StepHoist(18.f);
        TestTrue(TEXT("Repeatable, no vehicle was captured"),!Stop()&&Car->Driver==Driver&&
            Car->Health==Car->MaxHealth()&&Parked->Health==Parked->MaxHealth()&&!Car->GetAttachParentActor());
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    return true;
}
#endif
