#include "CRYardBridge.h"
#include "CRGame.h"
#include "CRBowl.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

namespace CRBridge
{
    constexpr double AxleZ=186., HalfDeck=800., HalfWidth=490., Approach=1080.;
    constexpr float Stop=11.6f, Limit=42.f, BalanceMass=490.f;
    // Piecewise eased profile. Each leaf has a fixed ground toe and a live
    // inner hinge. The shallow end sections protect long bumper overhangs.
    constexpr int Sections=5;
    constexpr double Rise[]={0.,.11,.36,.64,.89,1.};
    constexpr double Segment=Approach/Sections;
    static void Integrate(float Load,float Dt,float& Angle,float& Speed)
    {
        const float Goal=Stop*FMath::Clamp(-Load/BalanceMass,-1.f,1.f);
        // Slightly underdamped counterweight. Load is signed torque from BOTH
        // lanes. No timers, velocity overrides or scripted launches on cars.
        const int Steps=FMath::Clamp(FMath::CeilToInt(Dt*120.f),1,12);
        const float H=FMath::Min(Dt,.1f)/Steps;
        for(int I=0;I<Steps;++I)
        {
            Speed=FMath::Clamp(Speed+H*(108.f*(Goal-Angle)-13.f*Speed),-Limit,Limit);
            Angle=FMath::Clamp(Angle+Speed*H,-Stop,Stop);
            if(FMath::Abs(Angle)>=Stop&&Angle*Speed>0.f)Speed=0.f;
        }
        if(FMath::Abs(Angle-Goal)<.003f&&FMath::Abs(Speed)<.02f){Angle=Goal;Speed=0.f;}
    }
}

ACRYardBridge::ACRYardBridge()
{
    Tags.Add(TEXT("CR_PhaseSupport"));
    SetNetUpdateFrequency(20.f);
    SetMinNetUpdateFrequency(5.f);
}

void ACRYardBridge::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ACRYardBridge,Tilt);
}

void ACRYardBridge::BeginPlay()
{
    Super::BeginPlay();
    Deck=Pivot(FVector(0,0,CRBridge::AxleZ));
    West=Pivot(FVector::ZeroVector);
    East=Pivot(FVector::ZeroVector);
    // Initial replication may precede the creation of these local parts.
    Pitch=Tilt*.01f;
    BuildRoad();
    Pose(Pitch);
    if(!HasAuthority())SetActorTickEnabled(false);
}

void ACRYardBridge::Pose(float Degrees)
{
    using namespace CRBridge;
    const FRotator Rotation(Degrees,0,0);
    Deck->SetRelativeRotation(Rotation);
    for(const double Side:{-1.,1.})
    {
        USceneComponent* Bank=(Side<0?West:East).Get();
        const FVector Hinge=FVector(0,0,AxleZ)+Rotation.RotateVector(FVector(Side*HalfDeck,0,0));
        Bank->SetRelativeLocation(Hinge);
        const double DX=(HalfDeck+Approach-FMath::Abs(Hinge.X))/Sections;
        for(int I=0;I<Sections;++I)
        {
            const double DZ=-(Hinge.Z+1.)*(Rise[I+1]-Rise[I]);
            const double Slope=Side*FMath::RadiansToDegrees(FMath::Atan2(DZ,DX));
            const FVector Offset(Side*DX*I,0,-(Hinge.Z+1.)*Rise[I]);
            const double Stretch=FMath::Sqrt(DX*DX+DZ*DZ)/Segment;
            Bank->GetChildComponent(I)->SetRelativeTransform(FTransform(FRotator(Slope,0,0),Offset,FVector(Stretch,1,1)));
        }
    }
}

void ACRYardBridge::BuildRoad()
{
    using namespace CRBridge;
    const FColor Asphalt(58,67,81),Steel(36,51,70),Blue(36,112,171),Gold(255,191,22);
    const FColor Chalk(255,244,208),Teal(51,216,221),Dark(24,34,49),Rim(165,186,202);
    const FColor Red(224,45,33);
    const FRotator Flat=FRotator::ZeroRotator;
    // At the bowl rim the fixed toes sit over the barrier. Join them to the
    // bank and the take-off with fixed plates, leaving the rocker independent.
    const bool Raised=GetActorLocation().Z>650.;
    if(Raised)
    {
        const double Level=GetActorLocation().Z;
        const double Toe=HalfDeck+Approach;
        // The bridge is skewed relative to the rim. Use the high side of the
        // bank to keep both tyre paths above it, including mid-panel crests.
        const FTransform Mount=GetActorTransform();
        auto Bank=[&](double X,double Y)
        {
            return double(ACRBowl::HeightAt(Mount.TransformPosition({X,Y,0})));
        };
        auto BankTop=[&](double X)
        {
            double Z=-10000.;
            for(int Lane=-5;Lane<=5;++Lane)
                Z=FMath::Max(Z,Bank(X,HalfWidth*Lane/5.));
            return Z;
        };
        TArray<FVector> Inlet;
        constexpr double Nominal[]={2.,33.,88.,157.,236.,319.,400.,480.,555.,620.,666.};
        for(int I=0;I<int(UE_ARRAY_COUNT(Nominal));++I)
        {
            const double X=-4100.+200.*I;
            Inlet.Emplace(X,0.,FMath::Max(Nominal[I],BankTop(X)+4.)-Level);
        }
        Inlet.Emplace(-Toe,0.,-1.);
        UMaterialInterface* RoadMaterial=nullptr;
        UMaterialInterface* EdgeMaterial=nullptr;
        const FVector Lip[]={{Toe,0,-1},{1970,0,-2},{2090,0,8},{2230,0,36},{2440,0,97}};
        auto Plate=[&](FVector A,FVector B,bool Arrow,bool End)
        {
            const FRotator Grade=(B-A).Rotation();
            const double Length=(B-A).Size();
            const FVector Mid=(A+B)*.5;
            auto Point=[&](double X,double Y,double Z){return Mid+Grade.RotateVector({X,Y,Z});};
            // Use an analytic box instead of the triangle seams of the
            // engine cube. A vertical tyre trace can land on its shared edge.
            auto* Slab=NewObject<UBoxComponent>(this);
            Slab->SetupAttachment(RootComponent);
            Slab->SetRelativeLocationAndRotation(Point(0,0,-8),Grade);
            Slab->InitBoxExtent({Length*.5+.8,HalfWidth,8.});
            Slab->SetCanEverAffectNavigation(false);
            Slab->SetGenerateOverlapEvents(false);
            Slab->SetCollisionObjectType(ECC_WorldStatic);
            Slab->SetCollisionResponseToAllChannels(ECR_Block);
            Slab->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            Slab->RegisterComponent();
            RoadMaterial=Block(Point(0,0,-8),{Length+1.6,2.*HalfWidth,16},Asphalt,false,Grade)->GetMaterial(0);
            if(GetNetMode()==NM_DedicatedServer)return;
            for(double Side:{-1.,1.})
            {
                EdgeMaterial=Block(Point(0,Side*480.,-20.),{Length+2.,23,38},Blue,false,Grade)->GetMaterial(0);
                Block(Point(0,Side*464.,.3),{Length,32,.6},Gold,false,Grade);
                Block(Point(0,Side*427.,.3),{Length,7,.6},Chalk,false,Grade);
                if(Arrow)for(double Wing:{-1.,1.})
                {
                    const FRotator Chevron=(Grade.Quaternion()*FRotator(0,-Wing*56.,0).Quaternion()).Rotator();
                    Block(Point(0,Side*212.+Wing*58.,.6),{151,30,1.2},Teal,false,Chevron);
                }
            }
            Block(Point(0,0,.4),{Length*.55,10,.8},Chalk,false,Grade);
            if(End)
            {
                Block(Point(Length*.5-16.,0,1.1),{31,885,2.2},Gold,false,Grade);
                Block(Point(Length*.5-12.,0,-25.),{24,980,49},Red,false,Grade);
            }
        };
        for(int I=1;I<Inlet.Num();++I)Plate(Inlet[I-1],Inlet[I],I==2||I==4||I==5||I==7,false);
        for(int I=1;I<int(UE_ARRAY_COUNT(Lip));++I)Plate(Lip[I-1],Lip[I],I>=3,I==int(UE_ARRAY_COUNT(Lip))-1);
        // The first four metres adapt laterally as well as longitudinally.
        // One continuous strip shares its visible triangles with wheel traces.
        auto* Apron=NewObject<UProceduralMeshComponent>(this);
        Apron->SetupAttachment(RootComponent);
        Apron->SetCanEverAffectNavigation(false);
        Apron->SetGenerateOverlapEvents(false);
        Apron->bUseComplexAsSimpleCollision=true;
        Apron->bUseAsyncCooking=false;
        Apron->SetCollisionObjectType(ECC_WorldStatic);
        Apron->SetCollisionResponseToAllChannels(ECR_Block);
        Apron->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Apron->RegisterComponent();
        TArray<FVector> Points,Normals;
        TArray<FVector2D> UV;
        TArray<int32> Tri;
        constexpr int Across=12, Rows=8;
        for(int R=0;R<=Rows;++R)
        {
            const double U=double(R)/Rows;
            const double X=FMath::Lerp(-4500.,Inlet[0].X,U);
            for(int I=0;I<=Across;++I)
            {
                const double Y=HalfWidth*(2.*I/Across-1.);
                const double Z0=Bank(-4500.,Y)+1.2-Level;
                const double Z=FMath::Max(Bank(X,Y)+1.2-Level,FMath::Lerp(Z0,Inlet[0].Z,U));
                const int32 A=Points.Num();
                Points.Add({X,Y,Z});Normals.Add(FVector::UpVector);UV.Add({U,double(I)/Across});
                if(I<Across&&R<Rows)
                {
                    const int32 B=A+Across+1;
                    Tri.Append({A,A+1,B+1,A,B+1,B});
                }
            }
        }
        Apron->CreateMeshSection(0,Points,Tri,Normals,UV,TArray<FColor>(),TArray<FProcMeshTangent>(),true);
        Apron->SetMaterial(0,RoadMaterial);
        if(GetNetMode()!=NM_DedicatedServer)
        {
            // Follow the crossfall all the way to the start of the entry.
            // These are painted strips only. They never add a wheel contact.
            auto Stripe=[&](double Y,double Width,FColor Paint,int From,int To)
            {
                const double Lane=(Y+HalfWidth)*Across/(2.*HalfWidth);
                const int32 I=FMath::Clamp(FMath::FloorToInt(Lane),0,Across-1);
                auto OnRoad=[&](int R)
                {
                    const int32 A=R*(Across+1)+I;
                    return FMath::Lerp(Points[A],Points[A+1],Lane-I);
                };
                for(int R=From;R<To;++R)
                {
                    const FVector A=OnRoad(R),B=OnRoad(R+1);
                    Block((A+B)*.5+FVector(0,0,.56),{(B-A).Size()+.1,Width,.8},Paint,false,(B-A).Rotation());
                }
            };
            for(double Side:{-1.,1.})
            {
                Stripe(Side*464.,32.,Gold,0,Rows);
                Stripe(Side*427.,7.,Chalk,0,Rows);
            }
            Stripe(0.,10.,Chalk,1,3);
            Stripe(0.,10.,Chalk,5,7);
            // Close the two different heights of the exposed bank with thin
            // side sheets. They stop before the wall and never block a wheel.
            const auto RoadPoints=MoveTemp(Points);
            Normals.Reset();Tri.Reset();UV.Reset();
            for(double Side:{-1.,1.})
            {
                const double Y=Side*(HalfWidth-2.);
                auto Edge=[&](double X,double Z,bool Start)
                {
                    const int32 A=Points.Num();
                    Points.Add({X,Y,Z-.9});Points.Add({X,Y,FMath::Min(Z-1.,Bank(X,Y)-Level-2.)});
                    Normals.Add({0,Side,0});Normals.Add({0,Side,0});
                    UV.Add({X/400.,0});UV.Add({X/400.,1});
                    if(!Start)
                    {
                        if(Side>0.)Tri.Append({A-2,A-1,A+1,A-2,A+1,A});
                        else Tri.Append({A-2,A+1,A-1,A-2,A,A+1});
                    }
                };
                for(int R=0;R<Rows;++R)
                {
                    const FVector& P=RoadPoints[R*(Across+1)+(Side>0.?Across:0)];
                    Edge(P.X,P.Z,R==0);
                }
                for(const auto& P:Inlet)Edge(P.X,P.Z,false);
            }
            Apron->CreateMeshSection(1,Points,Tri,Normals,UV,TArray<FColor>(),TArray<FProcMeshTangent>(),false);
            Apron->SetMaterial(1,EdgeMaterial);
            // The girder underside is at 6.48 m, above the 6.30 m wall.
            // Diagonals end outside the rim. Each pier sits on its own pad.
            for(double Side:{-1.,1.})
            {
                const double Y=Side*540.;
                const double Foot=Bank(0,Y)-Level;
                Block({0,Y,(Foot-32.)*.5},{182,98,-Foot-32.},Steel);
                Block({0,Y,Foot+12.},{238,128,30},Dark);
                Block({0,Y,-39.},{218,117,43},Gold);
                // The inboard end of each stringer bears on a steel shoe
                // anchored into the bowl shoulder, entirely before the barrier.
                const double SeatX=-2070.;
                const double SeatY=Side*554.;
                const double Bed=Bank(SeatX,SeatY)-Level;
                const double Cap=-42.;
                const double Base=Bed+23.;
                const double Head=Cap-30.;
                Block({58.,Y,-24.},{4460.,54.,36.},Blue);
                Block({SeatX,SeatY,Bed+7.},{178,118,22},Rim);
                Block({SeatX,SeatY,Bed+21.},{153,112,10},Steel);
                Block({SeatX,SeatY,(Base+Head)*.5},{86,74,Head-Base+2.},Blue);
                for(double End:{-1.,1.})
                {
                    Block({SeatX+End*43.,SeatY,(Base+Head)*.5},{13,92,Head-Base+2.},Steel);
                    for(double Face:{-1.,1.})
                        Round({SeatX+End*62.,SeatY+Face*39.,Bed+29.},{13,13,9},Gold);
                }
                // Visible knees transmit the load into the shoe. Only the
                // road slab carries collision, so the trim cannot catch a car.
                for(double End:{-1.,1.})
                {
                    const FVector P(SeatX+End*32.,SeatY,Base+13.);
                    const FVector Q(SeatX+End*94.,SeatY,Head+4.);
                    Block((P+Q)*.5,{(Q-P).Size()+6.,38,20},Blue,false,(Q-P).Rotation());
                }
                Block({SeatX,SeatY,Head+5.},{230,104,14},Dark);
                Block({SeatX,SeatY,Cap-10.},{186,100,20},Gold);
                Block({SeatX,Side*509.,-32.},{102,65,21},Steel);
                Block({SeatX,SeatY+Side*43.,-24.},{119,14,46},Steel);
                for(double End:{-1.,1.})for(double Line:{-1.,1.})
                    Round({SeatX+End*42.,SeatY+Side*53.,-24.+Line*12.},{12,12,10},Chalk,false,FRotator(0,0,90));

                for(double D:{-1.,1.})
                {
                    const FVector P(0,Y,Foot+94.),Q(D*835.,Y,-40.);
                    Block((P+Q)*.5,{(Q-P).Size(),41,41},Steel,false,(Q-P).Rotation());
                    Block({D*Toe,Y,-12.},{72,123,30},Gold);
                }
            }
        }
    }
    Block({0,0,-8},{2.*HalfDeck+1.6,2.*HalfWidth,16},Asphalt,true,Flat,Deck);
    for(const double S:{-1.,1.})
    {
        USceneComponent* Bank=(S<0?West:East).Get();
        for(int I=0;I<Sections;++I)
        {
            USceneComponent* Plate=Pivot(FVector::ZeroVector,Bank);
            const double Mid=S*Segment*.5;
            Block({Mid,0,-8},{Segment+1.4,2.*HalfWidth,16},Asphalt,true,Flat,Plate);
            if(GetNetMode()==NM_DedicatedServer)continue;
            for(const double Lane:{-1.,1.})
            {
                Block({Mid,Lane*482,-14},{Segment,25,26},Blue,false,Flat,Plate);
                Block({Mid,Lane*464,.3},{Segment,32,.6},Gold,false,Flat,Plate);
                Block({Mid,Lane*427,.3},{Segment,7,.6},Chalk,false,Flat,Plate);
                if(I>=1&&I<=3)for(const double Wing:{-1.,1.})
                    Block({Mid,Lane*212+Wing*57,.35},{146,27,.7},I==1?Chalk:Teal,
                        false,FRotator(0,(Raised?-1.:S)*Wing*56.,0),Plate);
            }
            if(I==0)Block({S*12,0,.4},{16,880,.8},Rim,false,Flat,Plate);
            Block({Mid,0,.3},{118,10,.6},Chalk,false,Flat,Plate);
        }
    }
    if(GetNetMode()==NM_DedicatedServer)return;
    for(const double S:{-1.,1.})
    {
        // Painted I-beams, kick stripes and the riveted bearing at the pivot.
        Block({0,S*486,-17},{1596,23,30},Blue,false,Flat,Deck);
        Block({0,S*486,-30},{1540,31,6},Steel,false,Flat,Deck);
        Block({0,S*464,.3},{1596,32,.6},Gold,false,Flat,Deck);
        Block({0,S*427,.3},{1596,7,.6},Chalk,false,Flat,Deck);
        for(int I=-3;I<=3;++I)
            Block({I*217.,S*464,.85},{19,36,.5},Steel,false,FRotator(0,32*S,0),Deck);
        for(int I=0;I<4;++I)
            Block({S*(100+I*200),0,.3},{114,10,.6},Chalk,false,Flat,Deck);
        // Reinforced trestle and a sector gauge visible from either side.
        Block({0,S*540,10},{420,126,20},Dark);
        Block({0,S*540,34},{354,103,30},Red);
        for(const double Brace:{-1.,1.})
        {
            Block({Brace*88,S*540,103},{198,70,37},Gold,false,FRotator(-Brace*47.,0,0));
            Block({Brace*88,S*579,103},{194,10,14},Steel,false,FRotator(-Brace*47.,0,0));
        }
        const FRotator Axle(0,0,90);
        Round({0,S*541,AxleZ},{169,169,100},Steel,false,Axle);
        Round({0,S*593,AxleZ},{151,151,9},Gold,false,Axle);
        Round({0,S*600,AxleZ},{120,120,7},Red,false,Axle);
        for(const double X:{-33.,33.})for(const double Z:{-33.,33.})
            Round({X,S*606,AxleZ+Z},{14,14,7},Rim,false,Axle);
        for(int I=-3;I<=3;++I)
        {
            const FRotator R(I*4.,0,0);
            const FVector Loc=FVector(0,0,AxleZ)+R.RotateVector(FVector(0,S*592,-133));
            Block(Loc,{7,11,I==0?49.:32.},FMath::Abs(I)==3?Red:Chalk,false,R);
        }
        Block({0,S*610,-69},{15,8,147},Red,false,Flat,Deck);
        Block({0,S*615,-126},{10,5,34},Gold,false,Flat,Deck);
        Round({0,S*611,AxleZ},{51,51,13},Dark,false,Axle);
        Round({0,S*618,AxleZ},{33,33,4},Gold,false,Axle);
        for(const double Sign:{-1.,1.})
        {
            Block({Sign*368,S*483,-48},{698,36,45},Red,false,Flat,Deck);
            Block({Sign*368,S*483,-68},{698,43,9},Gold,false,Flat,Deck);
            for(int T=0;T<7;++T)
                Block({Sign*(100.+T*91.),S*505,-45},{21,9,38},Gold,false,FRotator(30*Sign,0,0),Deck);
        }
    }
    Round({0,0,AxleZ-45},{46,46,1020},Steel,false,FRotator(0,0,90));
}

float ACRYardBridge::WheelLever(const FVector& WorldFoot,float Scale) const
{
    using namespace CRBridge;
    const FVector Local=GetActorTransform().InverseTransformPosition(WorldFoot);
    if(FMath::Abs(Local.Y)>HalfWidth||FMath::Abs(Local.X)>HalfDeck+Approach)return 0.f;
    const double Side=Local.X<0.?-1.:1.;
    const USceneComponent* Bank=(Side<0.?West:East).Get();
    const double Start=FMath::Abs(Bank->GetRelativeLocation().X);
    double Arm=Local.X/Start;
    const USceneComponent* Surface=Deck.Get();
    if(FMath::Abs(Arm)>1.)
    {
        const double U=(FMath::Abs(Local.X)-Start)/(HalfDeck+Approach-Start);
        Surface=Bank->GetChildComponent(FMath::Min(Sections-1,FMath::FloorToInt(U*Sections)));
        Arm=Side*(1.-U);
    }
    const double Height=Surface->GetComponentTransform().InverseTransformPosition(WorldFoot).Z;
    const float Distance=FMath::Abs(float(Height))/FMath::Max(.1f,Scale);
    return float(Arm)*(1.f-FMath::SmoothStep(16.f,36.f,Distance));
}

float ACRYardBridge::LoadMoment(TArray<ACRVehicle*,TInlineAllocator<4>>& Resting) const
{
    float Total=0.f;
    // Wheel contacts are virtual in CRRigidVehicle. An overlap of the chassis
    // with an upright trigger would miss parked cars and count airborne ones.
    for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)
    {
        ACRVehicle* Car=*It;
        const FVector Local=GetActorTransform().InverseTransformPosition(Car->GetActorLocation());
        if(FMath::Abs(Local.X)>2500.||FMath::Abs(Local.Y)>1100.||FMath::Abs(Local.Z)>680.)continue;
        if(!Car->UsesRigidBody()||!Car->Collision||!Car->Collision->IsSimulatingPhysics()||
           Car->bBombShattered||Car->IsTeleporting()||Car->IsPhasing())continue;

        const bool Parked=!Car->Driver&&!Car->bCoasting&&Car->Health>0;
        const bool Awake=Car->Collision->IsAnyRigidBodyAwake();
        if(!Car->GroundedWheels&&!Parked&&Awake)continue;
        const float Scale=float(FMath::Abs(Car->GetActorScale3D().Z));
        float Arm=0.f;
        int32 Wheels=0;
        for(int32 I=0;I<Car->WheelCount();++I)
        {
            if(Car->Kind!=ECRVehicleKind::Hover&&(Car->HasJumpKartModel()?
               (Car->DetachedModules&(1u<<(I+2)))!=0:Car->IsMechanicalWheelMissing(I)))continue;
            const FVector Foot=Car->GetActorTransform().TransformPosition(Car->PhysicsContact(I));
            Arm+=WheelLever(Foot,Scale);
            ++Wheels;
        }
        if(!Wheels||FMath::IsNearlyZero(Arm))continue;
        Total+=Car->Collision->GetMass()*(Arm/Wheels);
        if(Parked||!Awake)Resting.Add(Car);
    }
    return Total;
}

void ACRYardBridge::OnRep_Tilt()
{
    if(Deck)SetActorTickEnabled(true);
}

void ACRYardBridge::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if(!Deck||DeltaSeconds<=0.f)return;
    if(!HasAuthority())
    {
        const float Goal=Tilt*.01f;
        Pitch=FMath::FInterpConstantTo(Pitch,Goal,DeltaSeconds,CRBridge::Limit*1.6f);
        Pose(Pitch);
        if(Pitch==Goal)SetActorTickEnabled(false);
        return;
    }
    const auto* State=GetWorld()->GetGameState<ACRGameState>();
    if(State&&(State->bOver||State->bLobby||State->bWaitingForHost||State->IsStarting()))return;

    TArray<ACRVehicle*,TInlineAllocator<4>> Resting;
    CRBridge::Integrate(LoadMoment(Resting),DeltaSeconds,Pitch,Rate);
    const int16 Next=int16(FMath::RoundToInt(Pitch*100.f));
    if(Next==Tilt)return;
    Tilt=Next;
    Pose(Tilt*.01f);
    // Parking disables gravity. Return control to the actual wheel springs
    // when the bearing moves, without injecting an artificial impulse.
    for(ACRVehicle* Car:Resting)
    {
        if(!Car->Driver&&!Car->bCoasting)
        {
            Car->bCoasting=true;
            Car->Collision->SetEnableGravity(true);
            Car->ForceNetUpdate();
        }
        Car->Collision->WakeAllRigidBodies();
    }
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRYardBridgeTest,"CrashEscape.Yard.Bridge",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRYardBridgeTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("YardBridge")));
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();
    W->SetGameState(State);
    State->EndTime=10000.f;
    State->StartTime=-10.f;
    W->BeginPlay();
    State->HandleBeginPlay();
    auto* Ground=W->SpawnActor<AActor>();
    auto* Box=NewObject<UBoxComponent>(Ground);
    Ground->SetRootComponent(Box);
    Box->SetBoxExtent(FVector(6000,3000,10));
    Box->SetWorldLocation(FVector(0,0,-10));
    Box->SetCollisionProfileName(TEXT("BlockAll"));
    Box->RegisterComponent();
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* B=W->SpawnActor<ACRYardBridge>(FVector::ZeroVector,FRotator::ZeroRotator,Spawn);
    const auto Step=[W](){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60.f);};

    for(const float A:{-CRBridge::Stop,CRBridge::Stop,0.f})
    {
        B->Pose(A);
        bool Continuous=true;
        double Last=0.;
        for(int X=-1920;X<=1920;X+=5)
        {
            FHitResult Hit;
            if(!W->LineTraceSingleByObjectType(Hit,FVector(X,0,480),FVector(X,0,-15),FCollisionObjectQueryParams(ECC_WorldStatic))
                ||Hit.ImpactNormal.Z<.84||FMath::Abs(Hit.ImpactPoint.Z-Last)>3.2)
            {
                AddError(FString::Printf(TEXT("Deck discontinuity pitch %.2f x=%d z=%.2f previous=%.2f"),A,X,Hit.ImpactPoint.Z,Last));
                Continuous=false;
                break;
            }
            Last=Hit.ImpactPoint.Z;
        }
        TestTrue(TEXT("Both approaches stay flush with the road and deck"),Continuous);
    }
    const float East=B->WheelLever(FVector(600,0,186),1.f);
    const float West=B->WheelLever(FVector(-600,0,186),1.f);
    TestTrue(TEXT("Opposite wheel loads balance"),East>.7f&&FMath::IsNearlyZero(East+West));
    TestEqual(TEXT("An airborne wheel exerts no load"),B->WheelLever(FVector(600,0,425),1.f),0.f);
    TestEqual(TEXT("A wheel on the bypass contributes no torque"),B->WheelLever(FVector(-600,700,186),1.f),0.f);
    for(const int32 Fps:{30,60,120})
    {
        float Angle=0.f,Rate=0.f;
        for(int32 I=0;I<Fps;++I)CRBridge::Integrate(1600.f*East,1.f/Fps,Angle,Rate);
        TestTrue(TEXT("Heavy load stays within the mechanical stop"),Angle< -10.f&&Angle>=-CRBridge::Stop);
        for(int32 I=0;I<2*Fps;++I)CRBridge::Integrate(0.f,1.f/Fps,Angle,Rate);
        TestEqual(TEXT("Load removal restores the deck at each frame rate"),Angle,0.f);
    }
    float Light=0.f,Heavy=0.f,VL=0.f,VH=0.f;
    for(int I=0;I<90;++I)
    {
        CRBridge::Integrate(350.f*East,1.f/60.f,Light,VL);
        CRBridge::Integrate(1600.f*East,1.f/60.f,Heavy,VH);
    }
    TestTrue(TEXT("Heavier car pushes the same end farther down"),Heavy<Light-.5f&&Light<0.f);
    for(const int Direction:{-1,1})
    {
        auto* Car=W->SpawnActor<ACRVehicle>(FVector(-Direction*2400,Direction*175,85),FRotator(0,Direction<0?180:0,0),Spawn);
        Car->Configure(ECRVehicleKind::Hornet);
        Car->ParkOnGround();
        Car->bCoasting=true;
        Car->Collision->SetEnableGravity(true);
        Car->Collision->SetPhysicsLinearVelocity(FVector(Direction*1600,0,0));
        float Near=0.f,Far=0.f,Climb=0.f;
        for(int I=0;I<300&&Car->GetActorLocation().X*Direction<2250.;++I)
        {
            Step();
            Near=FMath::Max(Near,Direction*B->Pitch);
            Far=FMath::Min(Far,Direction*B->Pitch);
            Climb=FMath::Max(Climb,float(Car->GetVelocity().Z));
        }
        AddInfo(FString::Printf(TEXT("Bridge dir=%d x=%.1f pitch=%.2f..%.2f maxVz=%.1f"),Direction,Car->GetActorLocation().X,Far,Near,Climb));
        TestTrue(TEXT("Car rolls clear of both approaches"),Car->GetActorLocation().X*Direction>=2250.);
        TestTrue(TEXT("The load changes ends across the axle"),Near>.12f&&Far<-.12f);
        TestTrue(TEXT("Car stays upright and launch speed is bounded"),Car->GetActorUpVector().Z>.85f&&Climb<1050.f);
        Car->Destroy();
        for(int I=0;I<110;++I)Step();
        TestTrue(TEXT("Unloaded bridge returns to level"),B->Tilt==0);
    }
    W->EndPlay(EEndPlayReason::Quit);
    GEngine->DestroyWorldContext(W);
    W->DestroyWorld(false);
    return true;
}
#endif

