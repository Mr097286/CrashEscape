#include "CRYardCarrier.h"
#include "CRGame.h"
#include "CRMovingFleetData.h"
#include "CRVehicleSize.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

namespace CRCarrier
{
    constexpr double LoadLane=565., PadX=-1310., DropTime=.19, UnloadTime=.34;
    constexpr double PushTime=.12, ThrowSpeed=1150., Stroke=PushTime*ThrowSpeed*.5;
    constexpr double JumpLength=1400., LoadLength=1570.;
    // Keep the tied-down silhouette and wheel height continuous at the handoff
    // to the normal player vehicle. The active Hornet runs at fleet scale.
    static double LoadScale(){return CRVehicleSize::Scale(int32(ECRVehicleKind::Hornet));}
    static double LoadHeight(){return 79.*LoadScale();}
    static double RamX(){return 358.-Stroke-230.*LoadScale()-14.;}
    static double StopX(){return 358.-Stroke+(130.+49.)*LoadScale()+12.;}
    const FColor Ink(24,33,48), Tyre(29,29,39), Steel(92,126,150), Deck(57,78,101);
    const FColor Blue(18,132,174), Orange(242,86,26), Gold(255,198,40), Ice(202,235,234);
    const FRotator Flat(0,0,0), Axle(0,0,90);
}

void ACRYardCarrier::BuildTruck()
{
    using namespace CRCarrier;
    // The tractor, its axles and the support legs all stay outside the jump.
    constexpr double CabY=-548.;
    Block({55,CabY,84},{2350,233,68},Ink,true);
    Block({67,CabY,145},{2380,280,54},Blue,true);
    Block({-556,CabY,187},{1118,238,32},Steel);
    Block({-310,CabY,224},{451,228,50},Ink,true);
    for(double X:{-967.,-725.,432.,686.,1100.})
    {
        for(double Side:{-1.,1.})
        {
            Round({X,CabY+Side*144.,87},{174,174,68},Tyre,false,Axle);
            Round({X,CabY+Side*179.,87},{102,102,9},Steel,false,Axle);
            Round({X,CabY+Side*185.,87},{54,54,10},Orange,false,Axle);
        }
    }
    Block({937,CabY,211},{567,333,118},Orange,true);
    Block({849,CabY,322},{330,311,147},Ink,true);
    Block({850,CabY,407},{380,352,34},Orange,true);
    Block({866,CabY,421},{294,300,8},Ice);
    // Split windscreen, side pillars and the high-visibility roof beacon.
    for(double Sign:{-1.,1.})
    {
        Block({1015,CabY+Sign*72.,332},{12,134,96},FColor(40,119,145),false,FRotator(-5,0,0));
        Block({821,CabY+Sign*156.,332},{207,10,96},FColor(42,122,151));
        Block({943,CabY+Sign*157.,330},{19,15,134},Orange);
        Block({841,CabY+Sign*168.,230},{349,6,24},Ice);
        Block({1010,CabY+Sign*191.,335},{30,58,51},Ink);
        Block({1224,CabY+Sign*124.,244},{14,65,41},Ice);
        Round({758,CabY+Sign*123.,449},{42,42,49},Gold);
        Round({579,CabY+Sign*149.,291},{34,34,253},Steel);
        Round({579,CabY+Sign*149.,421},{39,39,14},Ink);
        Block({-703,CabY+Sign*131.,212},{826,10,32},Orange);
    }
    Block({1226,CabY,218},{23,158,80},Ink);
    for(double Z:{198.,219.,240.})Block({1240,CabY,Z},{9,147,7},Steel);
    Block({1240,CabY,137},{60,364,42},Steel,true);
    // Structural beams below the high end, with no crossbar in the driving lane.
    for(double Side:{-1.,1.})
    {
        Block({979,Side*349.,134},{122,42,268},Blue,true);
        Round({1030,Side*350.,269},{69,69,62},Orange,false,Axle);
        Block({810,Side*349.,136},{384,29,34},Steel,false,FRotator(32,0,0));
        Block({-990,Side*345.,141},{56,34,282},Blue,true);
    }
    Block({-1195,CabY,219},{30,244,125},Ink);
    StopLight=Block({-1213,CabY,220},{12,196,74},Orange);
    GoLight=Block({-1213,CabY,220},{12,196,74},FColor(86,247,147));
}

void ACRYardCarrier::BuildBeds()
{
    using namespace CRCarrier;
    JumpBed=Pivot({1030,0,287});
    // A single, continuous top surface. The toe sinks ~11 cm into flat ground.
    // Every painted guide is visual only, including the chevrons at the lip.
    auto* Jump=Block({-JumpLength*.5,0,-13},{JumpLength,648,26},Deck,true,Flat,JumpBed);
    Jump->ComponentTags.Add(TEXT("CR_PhaseSupport"));
    Jump->ComponentTags.Add(TEXT("CR_CarrierJump"));
    for(double Side:{-1.,1.})
    {
        Block({-700,Side*314.,.8},{1395,16,1.2},Gold,false,Flat,JumpBed);
        Block({-700,Side*325.,-17},{1400,8,36},Blue,false,Flat,JumpBed);
        Block({-690,Side*160.,.8},{1330,83,1.1},Ink,false,Flat,JumpBed);
        for(double X:{-1040.,-650.,-260.})
            Block({X,Side*53.,1.7},{140,26,1.4},Ice,false,FRotator(0,-Side*50.,0),JumpBed);
    }
    // A collapsible pressure bar has no blocking face for the chassis.
    TripBar=Pivot({PadX,0,0});
    Block({0,0,44},{30,526,85},Gold,false,Flat,TripBar);
    for(int I=-3;I<=3;++I)
        Block({-16,I*71.,44},{3,30,87},Ink,false,FRotator(0,0,29),TripBar);
    for(double Side:{-1.,1.})
    {
        Block({PadX,Side*276.,40},{62,30,80},Orange);
        Block({-944,Side*292.,2},{656,16,3},Gold);
    }

    // The second bed faces back down the approach. Its toe is
    // 10 cm below the ground at full travel, avoiding a lip under the tyres.
    SideBed=Pivot({360,LoadLane,216});
    SideBed->SetRelativeRotation(FRotator(0,180,0));
    auto* Track=Block({LoadLength*.5,0,-12},{LoadLength,390,24},Deck,true,Flat,SideBed);
    Track->ComponentTags.Add(TEXT("CR_PhaseSupport"));
    for(double Side:{-1.,1.})
    {
        Block({785,Side*185.,1},{1570,14,1.8},Gold,false,Flat,SideBed);
        Block({785,Side*196.,-11},{1570,6,24},Orange,false,Flat,SideBed);
        Block({785,Side*110.,.6},{1550,69,1},Ink,false,Flat,SideBed);
        Round({255,LoadLane+Side*144.,78},{156,156,62},Tyre,false,Axle);
        Round({255,LoadLane+Side*178.,78},{94,94,12},Steel,false,Axle);
    }
    Block({255,LoadLane,122},{178,258,142},Blue,true);
    WheelStop=Pivot({StopX(),0,0},SideBed);
    Block({0,0,23},{24,320,46},Gold,false,Flat,WheelStop);
    for(int I=-2;I<=2;++I)
        Block({13,I*64.,23},{3,25,48},Ink,false,FRotator(0,0,30),WheelStop);
    // Air-powered pusher and twin guide sleeves behind the rear bumper.
    Shuttle=Pivot({RamX(),0,0},SideBed);
    Block({0,0,57},{20,248,52},Orange,false,Flat,Shuttle);
    Block({10,0,57},{8,216,39},Ink,false,Flat,Shuttle);
    for(double Side:{-1.,1.})
    {
        Round({-12,Side*76.,56},{30,30,96},Blue,false,FRotator(90,0,0),SideBed);
        Round({-42,Side*76.,56},{17,17,88},Ice,false,FRotator(90,0,0),Shuttle);
        Round({StopX(),Side*167.,5},{33,33,24},Orange,false,Axle,SideBed);
        for(double X:{775.,1110.,1445.})
            Block({X,Side*48.,1.7},{128,26,1},Gold,false,FRotator(0,-Side*50.,0),SideBed);
    }
    // The load is a skin only while tied down. No spare vehicle participates
    // in the spawn count, grabs a bot, wakes or collides on match startup.
    LoadDisplay=Pivot({358,0,LoadHeight()},SideBed);
    LoadDisplay->SetRelativeScale3D(FVector(LoadScale()));
    if(GetNetMode()!=NM_DedicatedServer&&!bUnloaded)
    {
        const auto* Model=CRMovingFleet::Find(ECRVehicleKind::Hornet);
        if(Model)for(int32 I=0;I<Model->Count;++I)
        {
            const auto& Part=Model->Parts[I];
            if(Part.Type==1)continue;
            auto* Skin=NewObject<UStaticMeshComponent>(this);
            Skin->SetupAttachment(LoadDisplay);
            Skin->SetMobility(EComponentMobility::Movable);
            Skin->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,Part.Path));
            Skin->SetRelativeLocation(Part.Offset);
            Skin->SetCustomPrimitiveDataFloat(31,Part.Type==2?Part.Radius:0.f);
            Skin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Skin->SetGenerateOverlapEvents(false);
            Skin->SetCanEverAffectNavigation(false);
            Skin->RegisterComponent();
        }
    }
}

void ACRYardCarrier::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ACRYardCarrier,ReleasedAt);
    DOREPLIFETIME(ACRYardCarrier,bUnloaded);
}

double ACRYardCarrier::Clock() const
{
    const auto* State=GetWorld()->GetGameState<AGameStateBase>();
    return State?State->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();
}

void ACRYardCarrier::BeginPlay()
{
    Super::BeginPlay();
    BuildTruck();
    BuildBeds();
    OnRep_Carrier();
}

void ACRYardCarrier::OnRep_Carrier()
{
    if(!JumpBed)return; // Replication may arrive before the first BeginPlay.
    const double Age=bUnloaded?CRCarrier::UnloadTime:IsDeployed()?FMath::Max(0.,Clock()-ReleasedAt):-1.;
    ApplyPose(Age);
    SetActorTickInterval(IsDeployed()?0.f:.025f);
    SetActorTickEnabled(!bUnloaded&&(HasAuthority()||(IsDeployed()&&Age<CRCarrier::UnloadTime)));
}

void ACRYardCarrier::ApplyPose(double Age)
{
    using namespace CRCarrier;
    const double Jump=FMath::SmoothStep(0.,DropTime,Age);
    const double Unfold=FMath::SmoothStep(.015,.23,Age);
    const double Unlock=FMath::SmoothStep(.115,.215,Age);
    // The bed has reached its stop before the pusher transfers the car.
    // Constant acceleration over the stroke matches the launch speed.
    const double Charge=FMath::Clamp((Age-UnloadTime+PushTime)/PushTime,0.,1.);
    const double StrokeX=Stroke*Charge*Charge;
    JumpBed->SetRelativeRotation(FRotator(12.3*Jump,0,0));
    SideBed->SetRelativeRotation(FRotator(-8.3*Unfold,180,0));
    Shuttle->SetRelativeLocation(FVector(RamX()+StrokeX,0,0));
    LoadDisplay->SetRelativeLocation(FVector(358.-Stroke+StrokeX,0,LoadHeight()));
    TripBar->SetRelativeRotation(FRotator(-88.*FMath::SmoothStep(0.,.065,Age),0,0));
    TripBar->SetRelativeLocation(FVector(PadX,0,-18.*FMath::SmoothStep(0.,.065,Age)));
    StopLight->SetVisibility(Age<DropTime);
    GoLight->SetVisibility(Age>=DropTime);
    LoadDisplay->SetHiddenInGame(bUnloaded,true);
    WheelStop->SetRelativeRotation(FRotator(-90.*Unlock,0,0));
    WheelStop->SetRelativeLocation(FVector(StopX(),0,-15.*Unlock));
}

bool ACRYardCarrier::Struck() const
{
    // Physics bodies need not generate overlap delegates. Sample the swept
    // depth of the bar at 40 Hz, filtering parked, retreating and phased cars.
    TArray<FOverlapResult> Hits;
    GetWorld()->OverlapMultiByObjectType(Hits,GetActorTransform().TransformPosition({CRCarrier::PadX,0,58}),
        GetActorQuat(),FCollisionObjectQueryParams(ECC_PhysicsBody),FCollisionShape::MakeBox(FVector(74,261,53)),
        FCollisionQueryParams(SCENE_QUERY_STAT(CarrierStop),false,this));
    for(const auto& H:Hits)
    {
        const auto* Car=Cast<ACRVehicle>(H.GetActor());
        if(Car&&Car->Health>0&&!Car->IsPhasing()&&!Car->IsTeleporting()&&
            FVector::DotProduct(Car->GetVelocity(),GetActorForwardVector())>=350.)return true;
    }
    return false;
}

bool ACRYardCarrier::LaneClear(FVector Center,FVector HalfSize) const
{
    FCollisionObjectQueryParams Objects(ECC_PhysicsBody);
    Objects.AddObjectTypesToQuery(ECC_Pawn);
    Objects.AddObjectTypesToQuery(ECC_GameTraceChannel1); // Phased cars still use the moving ramps.
    TArray<FOverlapResult> Hits;
    GetWorld()->OverlapMultiByObjectType(Hits,GetActorTransform().TransformPosition(Center),GetActorQuat(),
        Objects,FCollisionShape::MakeBox(HalfSize),FCollisionQueryParams(SCENE_QUERY_STAT(CarrierClear),false,this));
    for(const auto& H:Hits)
        if(Cast<ACRVehicle>(H.GetActor())||Cast<ACRDriver>(H.GetActor()))return false;
    return true;
}

void ACRYardCarrier::Unload()
{
    // Never spawn through a vehicle. Beyond this envelope the approaching
    // pursuer and the released car are both ordinary Chaos bodies.
    if(!HasAuthority()||bUnloaded||!LaneClear({-5,CRCarrier::LoadLane,250},{298,170,155}))return;
    const FTransform Pose=LoadDisplay->GetComponentTransform();
    auto* Car=GetWorld()->SpawnActorDeferred<ACRVehicle>(ACRVehicle::StaticClass(),Pose,this,nullptr,
        ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if(!Car)return;
    Car->Kind=ECRVehicleKind::Hornet;
    Car->FinishSpawning(Pose);
    if(!IsValid(Car))return;
    Car->bCoasting=true;
    Car->Collision->SetEnableGravity(true);
    Car->Collision->WakeAllRigidBodies();
    Car->Collision->SetPhysicsLinearVelocity(Car->GetActorForwardVector()*CRCarrier::ThrowSpeed);
    UE_LOG(LogTemp,Display,TEXT("CR_CARRIER_RELEASE vehicle=%s age=%.3f x=%.1f yaw=%.1f"),
        *Car->GetName(),Clock()-ReleasedAt,GetActorTransform().InverseTransformPosition(Car->GetActorLocation()).X,
        GetActorTransform().InverseTransformRotation(Car->GetActorQuat()).Rotator().Yaw);
    Car->ForceNetUpdate();
    bUnloaded=true;
    OnRep_Carrier();
    ForceNetUpdate();
}

void ACRYardCarrier::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if(bUnloaded||!JumpBed)return;
    if(!IsDeployed())
    {
        if(!HasAuthority())return;
        if(const auto* State=GetWorld()->GetGameState<ACRGameState>();State&&
            (State->bOver||State->bLobby||State->bWaitingForHost||State->IsStarting()))return;
        if(!Struck()||!LaneClear({330,0,150},{709,320,149})||
            !LaneClear({-430,CRCarrier::LoadLane,160},{789,182,155}))return;
        ReleasedAt=Clock();
        OnRep_Carrier();
        ForceNetUpdate();
        return;
    }
    const double Age=FMath::Max(0.,Clock()-ReleasedAt);
    ApplyPose(Age);
    if(Age>=CRCarrier::UnloadTime)
    {
        if(!HasAuthority()){SetActorTickEnabled(false);return;}
        Unload();
        if(!bUnloaded)SetActorTickInterval(.25f);
    }
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRYardCarrierTest,"CrashEscape.Yard.Carrier",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRYardCarrierTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
    State->EndTime=1000.f;
    W->BeginPlay();State->HandleBeginPlay();
    State->StartTime=-1.f;State->bOver=State->bLobby=State->bWaitingForHost=false;
    auto* Floor=W->SpawnActor<AActor>();
    auto* Ground=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Ground);
    Ground->SetBoxExtent(FVector(8000,8000,30));Ground->SetWorldLocation(FVector(0,0,-30));
    Ground->SetCollisionProfileName(TEXT("BlockAll"));Ground->RegisterComponent();
    FActorSpawnParameters S;S.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const FRotator Yaw(0,29,0);
    auto* Truck=W->SpawnActor<ACRYardCarrier>(FVector::ZeroVector,Yaw,S);
    auto At=[&](double X,double Y,double Z){return Yaw.RotateVector(FVector(X,Y,Z));};
    auto Step=[&](int32 Count){for(int32 I=0;I<Count;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60.f);}};
    auto* Car=W->SpawnActor<ACRVehicle>(At(-1490,0,110),Yaw,S);
    Car->Configure(ECRVehicleKind::Vector);Car->ParkOnGround();
    Step(15);
    TestFalse(TEXT("Parked car cannot release the carrier"),Truck->IsDeployed());
    int32 Initial=0;
    for(TActorIterator<ACRVehicle> It(W);It;++It)++Initial;
    TestEqual(TEXT("Secured load is not an active bot target"),Initial,1);
    Car->bCoasting=true;Car->Collision->SetEnableGravity(true);Car->Collision->WakeAllRigidBodies();
    Car->Collision->SetPhysicsLinearVelocity(At(2350,0,0));
    bool Cleared=false;
    for(int32 I=0;I<135;++I)
    {
        Step(1);
        const FVector P=Yaw.UnrotateVector(Car->GetActorLocation());
        if(P.X>1050&&P.Z>280&&Car->GroundedWheels==0)Cleared=true;
    }
    TestTrue(TEXT("Front contact lowers both beds"),Truck->IsDeployed());
    TestTrue(TEXT("Uninterrupted run clears the launch lip"),Cleared);
    TestTrue(TEXT("A clean launch costs no health"),Car->Health>=Car->MaxHealth()-.01f);
    TestTrue(TEXT("Cargo released and mechanism at rest"),Truck->HasReleasedCargo()&&!Truck->IsActorTickEnabled());
    int32 Cargo=0;
    ACRVehicle* Spare=nullptr;
    for(TActorIterator<ACRVehicle> It(W);It;++It)if(*It!=Car)
    {
        ++Cargo;Spare=*It;
        const FVector P=Yaw.UnrotateVector(It->GetActorLocation());
        TestTrue(TEXT("Free cargo rolls down its own lane"),It->Kind==ECRVehicleKind::Hornet&&It->bCoasting&&
            !It->Driver&&P.X<-1190.&&P.Y>415.&&P.Y<730.);
    }
    TestEqual(TEXT("Only one car released"),Cargo,1);
    if(Spare)
    {
        const FVector Beside=Spare->GetActorLocation()+Spare->GetActorRightVector()*243.+FVector(0,0,25);
        auto* Driver=W->SpawnActor<ACRDriver>(Beside,Yaw,S);
        TestTrue(TEXT("Released car is driveable with a full health bar"),
            Spare->UsesRigidBody()&&Spare->IsAvailable()&&Spare->Health>=Spare->MaxHealth()-.01f);
        TestTrue(TEXT("A driver can take the released Hornet"),Driver&&Driver->Enter(Spare)&&Spare->Driver==Driver);
    }
    W->EndPlay(EEndPlayReason::Quit);
    GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    return true;
}
#endif
