#include "CRGame.h"
#include "CRBowl.h"
#include "CRMovingFleetData.h"
#include "CRWindingTrack.h"
#include "CRYardBase.h"
#include "CRYardBridge.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#endif

namespace CRReserveParking
{
// The winding track and its four gate connectors are painted on the bowl.
// Physics queries alone cannot distinguish this asphalt from the verge.
bool OffRoad(const FVector& P,double Radius)
{
    const double Clearance=ACRWindingTrack::HalfRoadWidth+Radius+45.;
    if(FMath::Min(FMath::Abs(P.X),FMath::Abs(P.Y))<Clearance+180.)return false;
    static const TArray<FVector> Path=[]()
    {
        TArray<FVector> Points;
        for(int I=0;I<=256;++I)Points.Add(ACRWindingTrack::CircuitPoint(I/256.f));
        return Points;
    }();
    for(int I=1;I<Path.Num();++I)
        if(FMath::PointDistToSegmentSquared(P,Path[I-1],Path[I])<FMath::Square(Clearance))return false;
    return true;
}

bool ClearBay(ACRVehicle& Car,const FVector& P,const FQuat& Yaw,const FVector& Approach)
{
    UWorld* W=Car.GetWorld();
    const auto* Model=CRMovingFleet::Find(Car.Kind);
    if(!Model)return false;
    const FVector Scale=Car.GetActorScale3D().GetAbs();
    const FVector Half=Model->Extent*Scale;
    const double D=ACRBowl::BoundaryDistance(P);
    if(D<2250.||D>ACRBowl::OuterApron-650.||!OffRoad(P,FMath::Max(300.,Half.Size2D())))return false;
    // Clear the braking area as well as the physical deck. The landing
    // corridor extends beyond the end of the last collision plate.
    for(TActorIterator<ACRYardBridge> It(W);It;++It)
    {
        const FVector L=It->GetActorTransform().InverseTransformPosition(P);
        if(L.X>2150.&&L.X<7100.&&FMath::Abs(L.Y)<510.+Half.Size2D())return false;
    }
    const FCollisionQueryParams Q(SCENE_QUERY_STAT(ReserveParking),false,&Car);
    // Include the space beside both doors and the entire column above the
    // vehicle. A bridge, approach ramp, tree, barrier or parked car vetoes it.
    if(W->OverlapBlockingTestByChannel(P+FVector(0,0,1808),Yaw,ECC_PhysicsBody,
        FCollisionShape::MakeBox(FVector(Half.X+55,FMath::Max(335.,Half.Y+115),1800)),Q))return false;
    auto FlatGround=[&](const FVector& Sample)
    {
        FHitResult H;
        const FVector Z(0,0,80);
        return W->LineTraceSingleByObjectType(H,Sample+Z,Sample-Z,FCollisionObjectQueryParams(ECC_WorldStatic),Q)
            &&H.GetActor()&&H.GetActor()->IsA<ACRBowl>()&&H.ImpactNormal.Z>.99&&FMath::Abs(H.ImpactPoint.Z)<3.;
    };
    if(!FlatGround(P))return false;
    for(int I=0;I<Car.WheelCount();++I)
        if(!FlatGround(P+Yaw.RotateVector((Car.PhysicsContact(I)*Scale)*FVector(1,1,0))))return false;
    for(double Side:{-1.,1.})
        if(!FlatGround(P+Yaw.RotateVector(FVector(0,Side*(Half.Y+65.),0))))return false;
    // A clear outward path keeps a spare reachable from the road even where
    // the fence would otherwise divide a flat patch into an enclosed pocket.
    FHitResult Block;
    const FVector Height(0,0,120);
    const FQuat Along=(Approach-P).Rotation().Quaternion();
    return !W->SweepSingleByChannel(Block,P+Height,Approach+Height,Along,ECC_PhysicsBody,
        FCollisionShape::MakeBox(FVector(32,Half.Y+25,100)),Q);
}

bool Place(ACRVehicle& Car,const TArray<ACRVehicle*>& Cars,int Index,FRandomStream& Random)
{
    for(int Attempt=0;Attempt<40;++Attempt)
    {
        const double Side=Random.RandRange(0,1)?1.:-1.;
        FVector Approach,Right;
        double Offset;
        if(Index<4&&Attempt<12)
        {
            const float Angle=Index*PI*.5f;
            Approach=ACRBowl::PointOnPerimeter(Angle,-Random.FRandRange(2280.f,2830.f));
            Right=FVector(-FMath::Sin(Angle),FMath::Cos(Angle),0);
            Offset=Random.FRandRange(1470.f,2000.f);
        }
        else
        {
            const float T=Attempt<28?((Index%4)+Random.FRandRange(.08f,.92f))*.25f:Random.FRand();
            Approach=ACRWindingTrack::CircuitPoint(T);
            Right=ACRWindingTrack::CircuitRight(T);
            Offset=(Index%2==0&&Attempt<28)?Random.FRandRange(1950.f,2680.f):Random.FRandRange(1320.f,1660.f);
        }
        const FVector P=Approach+Right*(Side*Offset);
        if(Cars.ContainsByPredicate([&](const ACRVehicle* Other)
            {return Other!=&Car&&FVector::DistSquared2D(P,Other->GetActorLocation())<FMath::Square(1550.);}))continue;
        const FQuat Yaw=FRotator(0,Right.Rotation().Yaw+Side*90.+Random.FRandRange(-19.f,19.f),0).Quaternion();
        if(!ClearBay(Car,P,Yaw,Approach))continue;
        if(!Car.SetActorLocationAndRotation(P+FVector(0,0,120),Yaw,false,nullptr,ETeleportType::TeleportPhysics))continue;
        Car.ParkOnGround();
        Car.Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
        Car.Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        Car.Collision->SetEnableGravity(false);
        Car.Collision->PutRigidBodyToSleep();
        Car.ForceNetUpdate();
        return true;
    }
    return false; // Leave the original valid position untouched.
}

void Distribute(UWorld* W,ACRVehicle* Respawn,FRandomStream& Random)
{
    TSet<ACRVehicle*> Reserved;
    for(FConstPlayerControllerIterator It=W->GetPlayerControllerIterator();It;++It)
        if(auto* PC=Cast<ACRController>(It->Get()))
            if(auto* Selected=PC->FindStartingVehicle())Reserved.Add(Selected);
    for(TActorIterator<ACRDriver> It(W);It;++It)
        if(!It->Vehicle&&It->BotTargetVehicle.IsValid())Reserved.Add(It->BotTargetVehicle.Get());
    TArray<ACRVehicle*> Cars,Free;
    int Outside=0;
    for(TActorIterator<ACRVehicle> It(W);It;++It)
    {
        Cars.Add(*It);
        if(!It->IsAvailable()||!It->UsesRigidBody()||It->bCoasting||Reserved.Contains(*It))continue;
        if(ACRBowl::BoundaryDistance(It->GetActorLocation())>0)++Outside;
        else Free.Add(*It);
    }
    // Keep at least six spares in the bowl on the full map, and keep a
    // proportionate share on smaller layouts. Never relocate an old car on refill.
    const int Target=FMath::Min(FMath::RoundToInt((Free.Num()+Outside)*.625f),Free.Num()+Outside-6);
    if(Target<=Outside)return;
    if(Respawn)
    {
        if(Free.Contains(Respawn))Place(*Respawn,Cars,Random.RandRange(0,9),Random);
        return;
    }
    Free.Sort([](const ACRVehicle& A,const ACRVehicle& B){
        const FVector P=A.GetActorLocation(),Q=B.GetActorLocation();
        return FMath::Atan2(P.Y,P.X)<FMath::Atan2(Q.Y,Q.X);
    });
    const int Count=Target-Outside,Start=Random.RandRange(0,Free.Num()-1);
    int Moved=0;
    for(int I=0;I<Count;++I)
    {
        // Evenly sample the old ring so that the reserves left behind are spread out.
        auto* Car=Free[(Start+I*Free.Num()/Count)%Free.Num()];
        if(Place(*Car,Cars,I,Random))++Moved;
    }
    UE_LOG(LogTemp,Display,TEXT("CR_RESERVE_PARKING total=%d free=%d outside=%d inside=%d"),
        Cars.Num(),Free.Num()+Outside,Outside+Moved,Free.Num()-Moved);
}
}

void CRDistributeParkedCars(UWorld* World,ACRVehicle* Respawn)
{
    if(World->GetNetMode()==NM_Client||!World->GetMapName().EndsWith(TEXT("CrashBowl")))return;
    if(!Respawn)CRYard::Install(World);
    FRandomStream Random{int32(FPlatformTime::Cycles())};
    CRReserveParking::Distribute(World,Respawn,Random);
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRReserveParking,"CrashEscape.Arena.ReserveParking",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRReserveParking::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
    State->StartTime=-10.f;State->EndTime=1000.f;
    W->BeginPlay();State->HandleBeginPlay();
    W->SpawnActor<ACRBowl>();
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    TArray<ACRVehicle*> Cars;
    TArray<FTransform> Initial;
    for(int I=0;I<31;++I)
    {
        const FVector P=ACRBowl::PointOnPerimeter(2*PI*I/31,2900)+FVector(0,0,120);
        auto* Car=W->SpawnActor<ACRVehicle>(P,FRotator::ZeroRotator,Spawn);
        Car->Configure(CRMovingFleet::ActiveModels[I%UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)].Kind);
        Car->ParkOnGround();
        Cars.Add(Car);Initial.Add(Car->GetActorTransform());
        if(I<30&&I%2==0)
        {
            auto* Driver=W->SpawnActor<ACRDriver>(P+FVector(0,0,180),FRotator::ZeroRotator,Spawn);
            Driver->bBot=I!=0;
            TestTrue(TEXT("Driver takes a start seat"),Driver->Enter(Car));
        }
    }
    FRandomStream Random(61457);
    CRReserveParking::Distribute(W,nullptr,Random);
    int Outside=0,Inside=0,Occupied=0;
    TSet<int32> Sectors;
    ACRVehicle* Spare=nullptr;
    for(int I=0;I<Cars.Num();++I)
    {
        auto* Car=Cars[I];
        if(Car->Driver)
        {
            ++Occupied;
            TestTrue(TEXT("Occupied start remains in place"),Initial[I].Equals(Car->GetActorTransform(),.001));
            continue;
        }
        const FVector P=Car->GetActorLocation();
        if(ACRBowl::BoundaryDistance(P)<=0.){++Inside;continue;}
        ++Outside;Spare=Car;
        Sectors.Add((P.X>=0?1:0)+(P.Y>=0?2:0));
        TestTrue(TEXT("Spare parked off the driving lanes"),CRReserveParking::OffRoad(P*FVector(1,1,0),300.));
        TestTrue(TEXT("Stationary until occupied"),!Car->Collision->IsGravityEnabled()&&!Car->bCoasting);
        const FCollisionQueryParams Q(SCENE_QUERY_STAT(ReserveParkingTest),false,Car);
        for(int J=0;J<Car->WheelCount();++J)
        {
            const FVector Foot=Car->GetActorTransform().TransformPosition(Car->PhysicsContact(J));
            FHitResult H;
            TestTrue(TEXT("Each tyre has real supporting ground"),
                W->LineTraceSingleByObjectType(H,Foot+FVector(0,0,25),Foot-FVector(0,0,25),FCollisionObjectQueryParams(ECC_WorldStatic),Q)
                &&H.GetActor()&&H.GetActor()->IsA<ACRBowl>()&&H.ImpactNormal.Z>.99);
        }
        const FVector Door=P+Car->GetActorRightVector()*270.;
        auto* Pedestrian=W->SpawnActor<ACRDriver>(Door,FRotator::ZeroRotator,Spawn);
        TestTrue(TEXT("Driver can reach and enter from the verge"),Pedestrian->Enter(Car));
        Pedestrian->ExitVehicle(false);
        TestNull(TEXT("Driver can leave through an unobstructed door"),Car->Driver.Get());
        Pedestrian->Destroy();
    }
    TestEqual(TEXT("All drivers retained"),Occupied,15);
    TestEqual(TEXT("Nearby spares retained"),Inside,6);
    TestEqual(TEXT("External spares distributed"),Outside,10);
    TestTrue(TEXT("Several sides of the map served"),Sectors.Num()>=3);
    if(Spare)
    {
        const FVector Entry=ACRBowl::PointOnPerimeter(0,2900)+FVector(0,0,125);
        Spare->SetActorLocation(Entry,false,nullptr,ETeleportType::TeleportPhysics);
        Spare->bCoasting=false;
        TArray<FVector> Before;
        for(auto* Car:Cars){Before.Add(Car->GetActorLocation());if(!Car->Driver)Car->bCoasting=false;}
        CRReserveParking::Distribute(W,Spare,Random);
        TestTrue(TEXT("Refill restores an open exterior slot"),ACRBowl::BoundaryDistance(Spare->GetActorLocation())>0.);
        for(int I=0;I<Cars.Num();++I)if(Cars[I]!=Spare)
            TestTrue(TEXT("Refill never relocates another car"),Cars[I]->GetActorLocation().Equals(Before[I],.001));
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    return true;
}
#endif
