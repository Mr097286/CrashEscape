#include "CRWorkshopStart.h"
#include "CRGame.h"
#include "CRTrio.h"
#include "CRMovingFleetData.h"
#include "CRVehicleSize.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"

namespace CRWorkshopStart
{
    namespace
    {
        int32 Closest(const FVector& Point)
        {
            double Best=DBL_MAX;
            int32 Chosen=0;
            for(int32 I=0;I<Gates;++I)
            {
                const double D=FVector::DistSquared2D(Point,Perimeter(I*Arc));
                if(D<Best){Chosen=I;Best=D;}
            }
            return Chosen;
        }
        FVector Outer(double Angle)
        {
            return FVector(11600.*FMath::Cos(Angle),9600.*FMath::Sin(Angle),0.);
        }
    }

    // Each spawn has a one-shot launch corridor. Once clear, keep the middle
    // slot committed to the bowl and let its neighbours split to either flank.
    static FName Route(int32 I){return FName(TEXT("CR_LaunchRoute"),I+1);}
    static bool Opening(int32 I,const FVector& P,ECRBotStyle Style,FVector& Aim)
    {
        const FTransform T=Gate(I/Lanes);
        const FVector Local=T.InverseTransformPosition(P);
        const double Side=I%Lanes-1;
        if(Local.X< -2200.||FMath::Abs(Local.Y-Side*Spacing)>2050.)return false;
        if(Local.X<850.)
        {
            if(FMath::Abs(Local.Y)>810.)return false;
            Aim=T.TransformPosition(FVector(1870.,Side*Spacing,0.));
            return true;
        }
        const double Radius=T.GetLocation().Size2D();
        const double Spread=Style==ECRBotStyle::Rammer?875.:Style==ECRBotStyle::Flanker?1420.:1760.;
        // The middle car commits deepest. Wing drivers can attack across
        // neighbouring approaches sooner; they never steer back to the grid.
        const double Release=Side==0.?1450.:Style==ECRBotStyle::Survivor?2490.:1910.;
        if(Radius-Local.X<Release)return false;
        Aim=T.TransformPosition({Radius-175.,Side*Spread,0.});
        return true;
    }

    bool StartDrive(ACRVehicle& V,FVector& Aim)
    {
        for(int32 I=0;I<Starters;++I)
        {
            const FName Id=Route(I);
            if(!V.ActorHasTag(Id))continue;
            if(!V.ImpactCount&&V.Driver&&Opening(I,V.GetActorLocation(),V.Driver->BotStyle,Aim)&&
                (V.GetActorForwardVector()|Gate(I/Lanes).GetRotation().GetForwardVector())>.46)return true;
            V.Tags.Remove(Id);
            break;
        }
        return false;
    }

    FTransform Reserve(int32 Index)
    {
        // Four spaces on each clear arc. Split the other two arcs around
        // the raised roads at 108 and 252 degrees, two spaces each.
        constexpr double Angles[Spares]={16,29,43,56, 90,126, 160,173,187,200, 234,270, 304,317,331,344};
        const double A=FMath::DegreesToRadians(Angles[Index]);
        const FVector Point=Perimeter(A);
        const FVector Along(-RadiusX*FMath::Sin(A),RadiusY*FMath::Cos(A),0);
        return FTransform((Index%2?Along:-Along).Rotation(),Point+Point.GetSafeNormal2D()*950.);
    }

    void SpawnFleet(UWorld* W)
    {
        if(!W||W->GetNetMode()==NM_Client)return;
        for(TActorIterator<ACRVehicle> It(W);It;++It)if(It->ActorHasTag(GridTag))return;
        constexpr int FleetSize=UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);
        int32 Ready=0,Parked=0;
        for(int32 Index=0;Index<Starters+Spares;++Index)
        {
            const bool Grid=Index<Starters;
            if(Grid&&CRTrio::Active(W)&&Index/Lanes!=0&&Index/Lanes!=2)continue;
            FTransform Place=Grid?Slot(Index):Reserve(Index-Starters);
            const auto& Model=CRMovingFleet::ActiveModels[Index%FleetSize];
            if(!Grid)
            {
                // Check the whole parked body and allow room on each side to enter.
                // A fixed search order keeps the free cars in the same sector.
                const FVector Base=Place.GetLocation();
                const FVector Radial=Base.GetSafeNormal2D();
                const FVector Lateral=Place.GetRotation().GetForwardVector();
                const FVector Half=Model.Extent*CRVehicleSize::Scale(int32(Model.Kind));
                bool Found=false;
                for(double Offset:{0.,-210.,240.,430.})
                {
                    for(double Along:{0.,260.,-260.,480.,-480.})
                    {
                        const FVector P=Base+Radial*Offset+Lateral*Along;
                        if(FMath::Abs(Gate(Closest(P)).InverseTransformPosition(P).Y)<1430.)continue;
                        const double Angle=FMath::Abs(FMath::RadiansToDegrees(FMath::Atan2(P.Y/RadiusY,P.X/RadiusX)));
                        if(FMath::Abs(Angle-108.)<13.)continue;
                        if(W->OverlapBlockingTestByChannel(P+FVector(0,0,142),Place.GetRotation(),ECC_PhysicsBody,
                            FCollisionShape::MakeBox(FVector(Half.X+50.,Half.Y+82.,130.))))continue;
                        Place.SetLocation(P);Found=true;break;
                    }
                    if(Found)break;
                }
                if(!Found)
                {
                    UE_LOG(LogTemp,Warning,TEXT("CR_WORKSHOP no clear verge at bay %d"),Index-Starters);
                    continue;
                }
            }
            Place.AddToTranslation(FVector(0,0,144));
            auto* V=W->SpawnActorDeferred<ACRVehicle>(ACRVehicle::StaticClass(),Place,nullptr,nullptr,
                ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding);
            if(!V)continue;
            V->Kind=Model.Kind;
            V->Tags.Add(Grid?GridTag:FName(TEXT("CR_WorkshopReserve")));
            if(Grid)V->Tags.Add(Route(Index));
            V->FinishSpawning(Place);
            if(!IsValid(V))continue;
            V->ParkOnGround();
            if(Grid)++Ready;else ++Parked;
        }
        UE_LOG(LogTemp,Display,TEXT("CR_WORKSHOP_GRID starts=%d spares=%d"),Ready,Parked);
    }

    double Edge(const FVector& P)
    {
        const double R=FMath::Sqrt(FMath::Square(P.X/RadiusX)+FMath::Square(P.Y/RadiusY));
        return R>.0001?P.Size2D()*(1.-1./R):-RadiusY;
    }

    bool EntryTarget(const FVector& P,FVector& Aim)
    {
        const FTransform Portal=Gate(Closest(P));
        const FVector Local=Portal.InverseTransformPosition(P);
        if(Local.X< -2200.||Local.X>850.||FMath::Abs(Local.Y)>810.)return false;
        // Hold all three parallel lanes until the whole chassis has passed the posts.
        const double Y=FMath::Clamp(FMath::RoundToDouble(Local.Y/Spacing),-1.,1.)*Spacing;
        Aim=Portal.TransformPosition(FVector(1870.,Y,0.));
        return true;
    }

    bool Crossing(const FVector& P,const FVector& Goal,FVector& Aim)
    {
        const double From=Edge(P),To=Edge(Goal);
        if((From>=0.)==(To>=0.))
        {
            // A straight chord between two outside targets can run through the wall.
            if(From<0.||FVector::DistSquared2D(P,Goal)<FMath::Square(2200.))return false;
            const FVector2D A(P.X/RadiusX,P.Y/RadiusY),B(Goal.X/RadiusX,Goal.Y/RadiusY);
            const FVector2D Span=B-A;
            const double T=FMath::Clamp(-FVector2D::DotProduct(A,Span)/Span.SizeSquared(),0.,1.);
            if((A+Span*T).SizeSquared()>1.13)return false;
            const double Start=FMath::Atan2(P.Y/9600.,P.X/11600.);
            const double Turn=FMath::FindDeltaAngleRadians(Start,FMath::Atan2(Goal.Y/9600.,Goal.X/11600.));
            Aim=Outer(Start+FMath::Clamp(Turn,-.21,.21));
            return true;
        }
        const bool Inbound=From>=0.;
        const FTransform Portal=Gate(Closest(Inbound?P:Goal));
        const FVector Local=Portal.InverseTransformPosition(P);
        const double Sign=Inbound?1.:-1.;
        // First line up outside the posts. Commit past the gate once centred.
        const double X=FMath::Abs(Local.Y)>545.?-Sign*1230.:Sign*1250.;
        Aim=Portal.TransformPosition(FVector(X,Sign*175.,0));
        return true;
    }

    void PlanTour(const FVector& P,int32 Direction,TArray<FVector>& Waypoints,bool ReturnJump)
    {
        const bool Outside=Edge(P)>0.;
        const int32 StartGate=Closest(P);
        const double From=Outside?FMath::Atan2(P.Y/9600.,P.X/11600.):StartGate*Arc;
        const int32 Exit=Outside?FMath::RoundToInt(From/Arc):StartGate+Direction;
        const double To=Exit*Arc;
        if(!Outside)
        {
            const FTransform Portal=Gate(StartGate);
            for(double X:{1420.,0.,-1450.})Waypoints.Add(Portal.TransformPosition(FVector(X,-175.,0)));
        }
        // Drivers who approach the north return from either side can rejoin
        // over the kicker. The rest keep the level, bidirectional gate route.
        const double LaunchAngle=FMath::DegreesToRadians(108.);
        const bool Across=(From-LaunchAngle)*(To-LaunchAngle)<0.;
        if(ReturnJump&&!Outside&&Across)
        {
            const FVector Lip=Perimeter(LaunchAngle),Out= Lip.GetSafeNormal2D();
            const FVector AcrossRoad=FVector(-Out.Y,Out.X,0.)*Direction;
            const double Turn=LaunchAngle-.22*Direction;
            const int32 Steps=FMath::Max(1,FMath::CeilToInt(FMath::Abs(Turn-From)/.115));
            for(int32 I=0;I<=Steps;++I)
                Waypoints.Add(Outer(FMath::Lerp(From,Turn,double(I)/Steps)));
            Waypoints.Add(Lip+Out*3500.-AcrossRoad*1240.);
            Waypoints.Add(Lip+Out*3180.-AcrossRoad*520.);
            Waypoints.Add(Lip+Out*2570.);
            Waypoints.Add(Lip+Out*1650.);
            Waypoints.Add(Lip-Out*2850.);
            return;
        }
        if(!Outside||FMath::Abs(To-From)>.14)
        {
            const int32 Steps=FMath::Max(1,FMath::CeilToInt(FMath::Abs(To-From)/.115));
            for(int32 I=0;I<=Steps;++I)
                Waypoints.Add(Outer(FMath::Lerp(From,To,double(I)/Steps)));
        }
        const FTransform Back=Gate(Exit);
        for(double X:{-1450.,0.,1550.})Waypoints.Add(Back.TransformPosition(FVector(X,175.,0)));
    }
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRWorkshopGrid,"CrashEscape.Workshop.StartGrid",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRWorkshopGrid::RunTest(const FString&)
{
    using namespace CRWorkshopStart;
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
    State->StartTime=-3;State->EndTime=1000;
    W->BeginPlay();State->HandleBeginPlay();
    auto* Ground=W->SpawnActor<AActor>();
    auto* Surface=NewObject<UBoxComponent>(Ground);Ground->SetRootComponent(Surface);
    Surface->SetBoxExtent(FVector(14500,12500,10));Surface->SetWorldLocation(FVector(0,0,-10));
    Surface->SetCollisionProfileName(TEXT("BlockAll"));Surface->RegisterComponent();
    SpawnFleet(W);SpawnFleet(W);
    int32 Ready=0,Parked=0;
    for(TActorIterator<ACRVehicle> It(W);It;++It)
    {
        if(It->ActorHasTag(GridTag))++Ready;else ++Parked;
        TestTrue(TEXT("Car usable at ground level"),It->IsAvailable()&&It->GetActorLocation().Z>0.&&It->GetActorLocation().Z<145.);
    }
    TestEqual(TEXT("One grid of fifteen"),Ready,Starters);
    TestEqual(TEXT("Sixteen roadside cars"),Parked,Spares);
    for(int32 I=0;I<Starters;++I)
    {
        const FTransform Start=Slot(I),Portal=Gate(I/Lanes);
        const FVector P=Start.GetLocation();
        FVector Aim=FVector::ZeroVector;
        TestTrue(TEXT("Grid car enters its own clear lane"),EntryTarget(P,Aim)&&Edge(P)>0.&&Edge(Aim)<0.&&
            FVector::DotProduct((Aim-P).GetSafeNormal2D(),Start.GetRotation().GetForwardVector())>.9999&&
            FMath::Abs(Portal.InverseTransformPosition(Aim).Y)<600.);
        for(auto Style:{ECRBotStyle::Rammer,ECRBotStyle::Flanker,ECRBotStyle::Survivor})
        {
            FVector OpeningAim;
            TestTrue(TEXT("Launch never crosses a neighbouring lane"),Opening(I,P,Style,OpeningAim)&&OpeningAim.Equals(Aim,.01));
            const FVector Past=Portal.TransformPosition(FVector(980.,(I%3-1)*Spacing,0.));
            TestTrue(TEXT("Continue to central battle after clearing posts"),Opening(I,Past,Style,OpeningAim)&&
                OpeningAim.Size2D()<1850.&&FVector::DotProduct(OpeningAim-Past,Start.GetRotation().GetForwardVector())>3000.);
            const double TargetY=Portal.InverseTransformPosition(OpeningAim).Y;
            TestTrue(TEXT("Wing slots fan out without crossing the middle car"),I%3==1?FMath::Abs(TargetY)<.1:TargetY*(I%3-1)>Spacing);
            TestFalse(TEXT("Open steering relinquished in combat"),Opening(I,OpeningAim,Style,Aim));
        }
        int32 Cars=0;
        for(TActorIterator<ACRVehicle> It(W);It;++It)
            if(FVector::DistSquared2D(It->GetActorLocation(),P)<FMath::Square(60.))++Cars;
        TestEqual(TEXT("One car at each painted slot"),Cars,1);
        for(int32 J=0;J<Spares;++J)
        {
            const FVector Bay=Reserve(J).GetLocation();
            TestTrue(TEXT("No spare in a radial launch corridor"),
                FMath::PointDistToSegmentSquared(Bay,P,Aim)>FMath::Square(710.));
        }
    }
    for(int32 I=0;I<Gates;++I)
    for(int Dir:{-1,1})
    {
        TArray<FVector> Path;
        PlanTour(Gate(I).TransformPosition(FVector(1500,0,0)),Dir,Path);
        const auto* Road=Path.FindByPredicate([](const FVector& P){return Edge(P)>2500.;});
        TestTrue(TEXT("A loop reaches the ring then returns through the next portal"),Road&&
            Gate(I+Dir).InverseTransformPosition(Path.Last()).Equals(FVector(1550,175,0),.1));
    }
    for(int Dir:{-1,1})
    {
        TArray<FVector> Jump;
        PlanTour(Gate(Dir<0?2:1).TransformPosition(FVector(1500,0,0)),Dir,Jump,true);
        const FVector Lip=Perimeter(FMath::DegreesToRadians(108.));
        TestTrue(TEXT("Both directions have a centred approach to the kicker and an in-bowl landing"),
            Jump.Num()>3&&Edge(Jump.Last())< -2400.&&
            FMath::PointDistToSegmentSquared(Lip,Jump.Last(2),Jump.Last())<1.);
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    return true;
}
#endif
