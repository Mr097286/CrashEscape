#include "CRWorkshopCargo.h"
#include "CRRocketScar.h"
#include "CRGame.h"
#include "CRWorkshopStart.h"
#include "CRChaosAbilities.h"
#include "CRPhysicsAudio.h"
#include "CRPolishFX.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

namespace CRWorkshopCargo
{
constexpr double Height=644.,Width=354.,Depth=274.,Tall=224.;
constexpr float Delay=.49f;
const FColor Brass(248,169,22),Ink(28,38,48),Ivory(241,225,172),Zinc(143,159,165),
    Rib(72,90,104),Scarlet(214,49,22),Blue(26,104,181),Cyan(73,228,246);
float Clock(UWorld* W)
{
    const auto* S=W->GetGameState<ACRGameState>();
    return S?S->GetServerWorldTimeSeconds():W->GetTimeSeconds();
}
FTransform Site(double Degrees,double Offset)
{
    const double A=FMath::DegreesToRadians(Degrees),X=8000.+Offset,Y=6000.+Offset;
    const FVector P(X*FMath::Cos(A),Y*FMath::Sin(A),0);
    return FTransform(FVector(-X*FMath::Sin(A),Y*FMath::Cos(A),0).Rotation(),P);
}
ACRWorkshopCargo* Spawn(UWorld* W,const FTransform& T,uint8 Kind)
{
    auto* A=W->SpawnActorDeferred<ACRWorkshopCargo>(ACRWorkshopCargo::StaticClass(),T,nullptr,nullptr,
        ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if(A){A->Station=Kind;A->FinishSpawning(T);}
    return A;
}
void Install(UWorld* W)
{
    if(!W||W->GetNetMode()==NM_Client||!CRWorkshopStart::Active(W))return;
    if(TActorIterator<ACRWorkshopCargo> Existing(W);Existing)return;
    const FTransform Base=Site(203.,4030.);
    int Count=0;
    for(double X:{-385.,385.})
    {
        auto Pose=Base;
        Pose.SetLocation(Base.TransformPosition({X,0,0}));
        if(Spawn(W,Pose,ACRWorkshopCargo::Steel))++Count;
    }
    for(double Deg:{128.,232.,300.,58.})
        if(Spawn(W,Site(Deg,4480.),(Deg==128.||Deg==300.)?ACRWorkshopCargo::Fuel:ACRWorkshopCargo::Oil))++Count;
    UE_LOG(LogTemp,Display,TEXT("CR_WORKSHOP_CARGO stations=%d/6"),Count);
}
}

ACRWorkshopDrop::ACRWorkshopDrop()
{
    bAlwaysRelevant=true;
    bStructural=true;
    PartMass=465.f;
    Mesh->SetVisibility(false);
    Mesh->SetCastShadow(false);
    SetNetUpdateFrequency(30.f);
}

void ACRWorkshopCargo::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(ACRWorkshopCargo,Station,COND_InitialOnly);
    DOREPLIFETIME(ACRWorkshopCargo,TriggerAt);
    DOREPLIFETIME(ACRWorkshopCargo,bSpent);
    DOREPLIFETIME(ACRWorkshopCargo,Loose);
    DOREPLIFETIME(ACRWorkshopCargo,Crease);
}

void ACRWorkshopCargo::Gantry()
{
    using namespace CRWorkshopCargo;
    // The local positive Y axis points toward the inside of the ring.
    // Only the two feet on the grass are solid, never the warning paint.
    Block({0,-681,41},{429,221,82},Rib,true);
    Block({0,-681,86},{432,224,14},Brass);
    Block({0,0,2.1},{302,428,3},Ink);
    for(double S:{-1.,1.})
    {
        Block({S*157,-681,501},{55,75,825},Rib,true);
        Block({S*157,-641,480},{33,12,739},Brass);
        Block({S*157,-236,931},{64,1001,62},Ink);
        Block({S*157,-236,964},{66,1014,14},Brass);
        Block({S*157,-236,897},{42,1001,16},Zinc);
        const FVector A(S*157,-648,609),B(S*157,-331,903);
        Block((A+B)*.5,{(B-A).Size(),29,38},Brass,false,(B-A).Rotation());
        Block({S*157,-681,202},{66,87,172},Ink);
        for(int I=0;I<3;++I)Block({S*157,-681,148.+I*51.},{70,89,20},Brass,false,FRotator(0,0,16));
        Block({S*179,0,2.7},{35,433,3},Brass);
        for(int I=-2;I<=2;++I)Block({S*179,I*79.,4.7},{36,36,2},Ink,false,FRotator(0,29,0));
        Block({0,S*210,4},{320,13,2},Brass);
        for(int I=0;I<3;++I)
            Block({S*(515.+I*117.),0,2.9},{35,406,3},Brass,false,FRotator(0,12.*S,0));
    }
    Block({0,0,925},{352,175,82},Brass);
    Block({0,0,870},{280,90,46},Ink);
    Round({0,0,862},{70,70,224},Zinc,false,FRotator(90,0,0));
    Cables=Pivot(FVector::ZeroVector);
    Lamps=Pivot(FVector::ZeroVector);
    for(double X:{-99.,99.})for(double Y:{-118.,118.})
    {
        const FVector A(X*.76,Y*.31,862.),B(X,Y,Height+Tall*.5);
        Block((A+B)*.5,{(A-B).Size(),6,6},Ink,false,(A-B).Rotation(),Cables);
        Round({X,Y,Height+Tall*.5+7},{25,25,18},Brass,false,FRotator::ZeroRotator,Cables);
        Round({X*1.6,Y*1.3,883},{56,56,20},Ink);
        Round({X*1.6,Y*1.3,861},{42,42,37},Scarlet,false,FRotator::ZeroRotator,Lamps);
    }
    // Both approaches can see the flash and the projected drop footprint.
    for(double S:{-1.,1.})
    {
        Block({0,S*191,4.5},{340,17,3},Scarlet,false,FRotator::ZeroRotator,Lamps);
        Block({0,0,4.8},{348,23,2},Scarlet,false,FRotator(0,53*S,0),Lamps);
    }
    Load=Pivot({0,0,Height});
    const auto Skin=[&](FVector P,FVector D,FColor C,FRotator R=FRotator::ZeroRotator)
    {
        auto* Face=Block(P,D,C,false,R,Load);
        Folds.Add(Face);
        Rest.Add(Face->GetRelativeTransform());
    };
    Block({0,0,0},{202,282,172},Ink,false,FRotator::ZeroRotator,Load);
    for(double S:{-1.,1.})
    {
        Skin({0,0,102*S},{259,341,17},Rib);
        for(int I=-3;I<=3;++I)
        {
            Skin({125*S,44.*I,0},{15,43,188},I%2?Rib:Zinc);
            Skin({34.*I,164*S,0},{33,17,188},I%2?Rib:Zinc);
        }
        for(double K:{-1.,1.})
        {
            Skin({S*126,0,101*K},{21,354,22},Brass);
            Skin({0,S*166,101*K},{242,22,22},Brass);
            Skin({S*125,K*166,0},{21,21,184},Ink);
            Skin({S*138,K*38,4},{8,104,18},Ivory,FRotator(0,0,44*K));
            Skin({S*139,K*125,0},{6,11,166},Ink);
        }
    }
}

void ACRWorkshopCargo::Barrel()
{
    using namespace CRWorkshopCargo;
    Load=Pivot(FVector::ZeroVector);
    const auto Tin=Station==Oil?Blue:Scarlet;
    const auto Band=Station==Oil?Cyan:Brass;
    const FRotator Flat=FRotator::ZeroRotator;
    Round({0,0,75},{109,109,145},Tin,false,Flat,Load);
    for(double Z:{6.,43.,107.,145.})
    {
        Round({0,0,Z},{116,116,8},Ink,false,Flat,Load);
        Round({0,0,Z+3},{117,117,3},Zinc,false,Flat,Load);
    }
    Round({0,0,148},{102,102,4},Rib,false,Flat,Load);
    Round({25,0,152},{23,23,7},Band,false,Flat,Load);
    for(double Z:{35.,115.})Round({0,0,Z},{110,110,9},Band,false,Flat,Load);
    for(double S:{-1.,1.})
    {
        Block({S*55,0,76},{4,42,42},Band,false,FRotator(0,0,45),Load);
        if(Station==Oil)
        {
            Round({S*58,0,72},{20,20,5},Ink,false,FRotator(90,0,0),Load);
            Block({S*58,0,80},{5,14,14},Ink,false,FRotator(0,0,45),Load);
        }
        else
        {
            Block({S*58,0,83},{5,8,21},Ink,false,Flat,Load);
            Block({S*58,0,64},{5,8,7},Ink,false,Flat,Load);
        }
    }
}

void ACRWorkshopCargo::BeginPlay()
{
    Super::BeginPlay();
    if(Station==Steel)Gantry();else Barrel();
    Sync();
}

void ACRWorkshopCargo::Sync()
{
    using namespace CRWorkshopCargo;
    if(!Load)return;
    const bool Falling=Station==Steel&&bSpent&&IsValid(Loose.Get());
    if(Falling)
    {
        if(Load->GetAttachParent()!=Loose->Mesh.Get())
        {
            Load->SetAbsolute(false,false,true);
            Load->AttachToComponent(Loose->Mesh,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
            Load->SetWorldScale3D(FVector::OneVector);
        }
    }
    else if(Load->GetAttachParent()!=GetRootComponent())
    {
        Load->AttachToComponent(GetRootComponent(),FAttachmentTransformRules::KeepRelativeTransform);
        Load->SetAbsolute(false,false,false);
        Load->SetRelativeTransform(FTransform(FVector(0,0,Height)));
    }
    Load->SetVisibility(!bSpent||Falling,true);
    if(Cables)Cables->SetVisibility(!bSpent,true);
    if(Lamps)Lamps->SetVisibility(TriggerAt>=0.f&&!bSpent,true);
    const bool Creased=Falling&&!Crease.IsNearlyZero();
    for(int I=0;I<Folds.Num();++I)
    {
        FTransform T=Rest[I];
        if(Creased)
        {
            const FVector Local=T.GetLocation();
            const double Power=1.-FMath::SmoothStep(30.,258.,FVector::Dist(Local,Crease));
            const FVector Normal=FVector(Crease).GetSafeNormal();
            T.AddToTranslation(-Normal*(29.*Power));
            T.SetRotation(FRotator(Power*12.*FMath::Sign(Local.X),Power*7.*FMath::Sign(Local.Y),Power*9.).Quaternion()*T.GetRotation());
        }
        Folds[I]->SetRelativeTransform(T);
    }
    SetActorTickInterval(TriggerAt<0.f?.04f:bSpent?.08f:0.f);
    SetActorTickEnabled(HasAuthority()||(TriggerAt>=0.f&&!bSpent));
}

// Proximity is read on the server. Nothing solid is added across the bypass.
ACRVehicle* ACRWorkshopCargo::Contact() const
{
    const bool GantrySite=Station==Steel;
    const auto Shape=GantrySite?FCollisionShape::MakeBox(FVector(1650,302,181)):
        FCollisionShape::MakeCapsule(56.f,78.f);
    TArray<FOverlapResult> Hits;
    GetWorld()->OverlapMultiByObjectType(Hits,GetActorLocation()+FVector(0,0,GantrySite?113.:76.),GetActorQuat(),
        FCollisionObjectQueryParams(ECC_PhysicsBody),Shape,FCollisionQueryParams(SCENE_QUERY_STAT(WorkshopCargo),false,this));
    for(auto& H:Hits)
    {
        auto* Car=Cast<ACRVehicle>(H.GetActor());
        if(!Car||Car->Health<=0||Car->IsPhasing()||Car->IsTeleporting()||!Car->UsesRigidBody())continue;
        const FVector V=Car->Collision->GetPhysicsLinearVelocity();
        if(!GantrySite)
        {
            if(bSpent||V.SizeSquared2D()>FMath::Square(250.))return Car;
            continue;
        }
        if(!Car->Driver||Car->Driver->bDead)continue;
        const FVector P=GetActorTransform().InverseTransformPosition(Car->GetActorLocation());
        const double Forward=V|GetActorForwardVector();
        if(FMath::Abs(P.Y)>302.||P.Z>280.||P.X*Forward>=0.||FMath::Abs(Forward)<350.)continue;
        // Less lead on slow approaches. Fast drivers can beat the falling crate.
        if(FMath::Abs(P.X)<=FMath::Clamp(FMath::Abs(Forward)*1.02,810.,1650.))return Car;
    }
    return nullptr;
}

void ACRWorkshopCargo::Signal_Implementation(uint8 Event,FVector_NetQuantize Where)
{
    if(GetNetMode()==NM_DedicatedServer)return;
    switch(Event)
    {
    case 0:UCRPhysicsAudio::Cue(GetWorld(),Where,TEXT("Rattle"),.42f,1.f);break;
    case 1:UCRPhysicsAudio::Cue(GetWorld(),Where,TEXT("MetalHeavy"),.62f,.9f);break;
    case 2:ACRPolishFX::Burst(GetWorld(),Where,ACRPolishFX::FuelBurst,1.f);break;
    case 3:
        ACRPolishFX::Contact(GetWorld(),Where,FVector::UpVector,GetActorForwardVector()*260.,.73f,2);
        UCRPhysicsAudio::Cue(GetWorld(),Where,TEXT("Canister"),.68f,.9f);
        break;
    default:break;
    }
}

void ACRWorkshopCargo::Drop()
{
    using namespace CRWorkshopCargo;
    if(!HasAuthority()||bSpent)return;
    const FVector P=GetActorLocation()+FVector(0,0,Height);
    const FTransform T(GetActorQuat(),P,FVector(Depth,Width,Tall)/100.);
    auto* Box=GetWorld()->SpawnActorDeferred<ACRWorkshopDrop>(ACRWorkshopDrop::StaticClass(),T,this,nullptr,
        ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if(!Box){ResetStation();return;}
    Box->PanelMesh=Folds[0]->GetStaticMesh();
    Box->FinishSpawning(T);
    Box->RefreshPanel();
    Box->Mesh->SetNotifyRigidBodyCollision(true);
    Box->Mesh->OnComponentHit.AddDynamic(this,&ACRWorkshopCargo::Strike);
    Box->Mesh->SetPhysicsLinearVelocity(FVector(0,0,-66));
    Box->Mesh->SetPhysicsAngularVelocityInDegrees(GetActorRightVector()*7.);
    Loose=Box;
    bSpent=true;
    Sync();ForceNetUpdate();
    Signal(1,P);
}

void ACRWorkshopCargo::Strike(UPrimitiveComponent* Mine,AActor* Other,UPrimitiveComponent* OtherPart,
    FVector Impulse,const FHitResult& Hit)
{
    if(!HasAuthority()||!IsValid(Loose.Get())||Mine!=Loose->Mesh.Get()||!Crease.IsNearlyZero()||
       Impulse.SizeSquared()<FMath::Square(34000.)||Hit.ImpactPoint.ContainsNaN())return;
    auto* Car=Cast<ACRVehicle>(Other);
    if(!Car||Car->IsPhasing()||Car->IsTeleporting())return;
    // The vehicle already processes this exact contact through PhysicsHit's
    // structural panel branch. Only fold the load here, never charge twice.
    const FVector P=Loose->GetActorQuat().UnrotateVector(Hit.ImpactPoint-Loose->GetActorLocation());
    Crease=P.GetClampedToMaxSize(272.);
    Sync();ForceNetUpdate();
    Signal(1,Hit.ImpactPoint);
}

void ACRWorkshopCargo::BurstDrum(ACRVehicle& Car,float Now)
{
    if(!HasAuthority()||bSpent||Station==Steel)return;
    const FVector P=GetActorLocation();
    const FVector At=P+FVector(0,0,78);
    bSpent=true;
    TriggerAt=Now;
    Sync();ForceNetUpdate();
    if(Station==Oil)
    {
        // The native slick owns its fading material, lifetime, shield check,
        // tyre contact and grip timer. The impact itself arms the spill.
        const FVector Spill=P+(Car.GetActorLocation()-P).GetSafeNormal2D()*125.+FVector(0,0,4);
        const FTransform T(GetActorQuat(),Spill);
        auto* Pool=GetWorld()->SpawnActorDeferred<ACRRoadTrap>(ACRRoadTrap::StaticClass(),T,this,nullptr,
            ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if(Pool)
        {
            Pool->Kind=ECRPickupKind::Oil;
            Pool->BornAt=Now-.36f;
            Pool->OilStopAt=Now;
            Pool->FinishSpawning(T);
            Pool->TryAffect(&Car,Car.GetActorLocation());
        }
        Signal(3,At);
        return;
    }
    Signal(2,At);
    // Mark only the supporting surface directly underneath the drum.
    FHitResult Bed;
    FCollisionQueryParams GroundCheck(SCENE_QUERY_STAT(DrumFoot),true,this);
    GroundCheck.bReturnPhysicalMaterial=true;
    if(GetWorld()->LineTraceSingleByObjectType(Bed,At,P-FVector(0,0,72),FCollisionObjectQueryParams(ECC_WorldStatic),GroundCheck)&&Bed.ImpactNormal.Z>.62)
        ACRRocketScar::Impact(GetWorld(),Bed,this,.79f);
    for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)
    {
        if(It->Health<=0||It->IsPhasing()||It->IsTeleporting()||!It->UsesRigidBody())continue;
        const FVector Delta=It->GetActorLocation()-At;
        const double Distance=Delta.Size();
        if(Distance>590.)continue;
        FHitResult H;
        if(GetWorld()->LineTraceSingleByObjectType(H,At,It->GetActorLocation(),FCollisionObjectQueryParams(ECC_WorldStatic),
            FCollisionQueryParams(SCENE_QUERY_STAT(WorkshopDrum),false,this)))continue;
        if(It->ShieldUntil>Now){It->ShieldImpact(At);continue;}
        const float Intensity=float(1.-FMath::SmoothStep(130.,590.,Distance));
        const FVector Push=Delta.GetSafeNormal2D();
        const FVector Point=It->GetActorLocation()-Push*It->Collision->GetScaledBoxExtent().Y;
        It->Damage(It->MaxHealth()*.062f*Intensity,Point);
        if(It->Health>0)
            It->Collision->AddImpulse((Push*310.+FVector(0,0,104.))*Intensity,NAME_None,true);
    }
}

void ACRWorkshopCargo::ResetStation()
{
    auto* Previous=Loose.Get();
    Loose=nullptr;
    TriggerAt=-1.f;
    bSpent=false;
    Crease=FVector::ZeroVector;
    Sync();ForceNetUpdate();
    if(IsValid(Previous))Previous->Destroy();
}

void ACRWorkshopCargo::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    using namespace CRWorkshopCargo;
    const float Now=Clock(GetWorld());
    if(HasAuthority())
    {
        if(bSpent)
        {
            const float Age=Now-TriggerAt;
            if(Station==Steel)
            {
                if(IsValid(Loose.Get()))
                {
                    const FVector P=GetActorTransform().InverseTransformPosition(Loose->GetActorLocation());
                    // Clear a loose box before it can roll across the centre line.
                    if(Age>6.5f||P.Y>175.||P.SizeSquared2D()>FMath::Square(990.)||P.Z< -180.)
                    {
                        auto* Previous=Loose.Get();
                        Loose=nullptr;
                        Sync();ForceNetUpdate();
                        Previous->Destroy();
                    }
                }
                if(Age>13.f)ResetStation();
            }
            else if(Age>20.f&&!Contact())ResetStation();
            return;
        }
        const auto* State=GetWorld()->GetGameState<ACRGameState>();
        if(!State||State->bOver||State->bLobby||State->bWaitingForHost||State->IsStarting())return;
        if(TriggerAt<0.f)
        {
            if(auto* Car=Contact())
            {
                if(Station!=Steel){BurstDrum(*Car,Now);return;}
                TriggerAt=Now;
                Sync();ForceNetUpdate();
                Signal(0,GetActorLocation()+FVector(0,0,Height));
            }
        }
        else if(Now-TriggerAt>=Delay){Drop();return;}
    }
    if(Lamps&&TriggerAt>=0.f&&!bSpent)
    {
        const double Age=FMath::Max(0.,double(Now-TriggerAt));
        Lamps->SetVisibility((FMath::FloorToInt(Age*10.)%2)==0,true);
        Load->SetRelativeRotation(FRotator(2.2*FMath::Sin(18.*Age),0,1.3*FMath::Sin(12.*Age)));
    }
}

void ACRWorkshopCargo::EndPlay(const EEndPlayReason::Type Reason)
{
    if(HasAuthority()&&IsValid(Loose.Get()))Loose->Destroy();
    Super::EndPlay(Reason);
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRWorkshopCargoTest,"CrashEscape.Workshop.Cargo",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRWorkshopCargoTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);
    S->StartTime=-10.f;S->EndTime=1000.f;
    W->BeginPlay();S->HandleBeginPlay();
    AActor* Base=W->SpawnActor<AActor>();
    auto* Floor=NewObject<UBoxComponent>(Base);
    Base->SetRootComponent(Floor);
    Floor->SetBoxExtent(FVector(10000,10000,25));
    Floor->SetWorldLocation({0,0,-25});
    Floor->SetCollisionProfileName(TEXT("BlockAll"));
    Floor->SetMobility(EComponentMobility::Static);
    Floor->RegisterComponent();
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const auto Tick=[&](int N)
    {
        for(int I=0;I<N;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60.f);}
    };
    auto* Car=W->SpawnActor<ACRVehicle>(FVector(-1150,770,120),FRotator::ZeroRotator,P);
    Car->Configure(ECRVehicleKind::Muscle);
    Car->ParkOnGround();
    auto* Driver=W->SpawnActor<ACRDriver>(Car->GetActorLocation()+FVector(0,275,45),FRotator::ZeroRotator,P);
    TestTrue(TEXT("Driver starts in car"),Driver->Enter(Car));
    const auto Place=[&](double X,double Y,double Speed)
    {
        Car->SetActorLocationAndRotation({X,Y,105.},FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);
        Car->Collision->SetPhysicsLinearVelocity({Speed,0,0});
        Car->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        Car->Collision->SetEnableGravity(true);
        Car->GroundedWheels=4;
    };
    auto* Gantry=CRWorkshopCargo::Spawn(W,FTransform::Identity,ACRWorkshopCargo::Steel);
    Place(-1150,770,1500);
    TestNull(TEXT("Inner lane bypasses the hoist"),Gantry->Contact());
    Place(-1150,0,-1500);
    TestNull(TEXT("Departing car cannot arm the load"),Gantry->Contact());
    Place(-1150,0,1500);
    TestTrue(TEXT("Approach is detected in outer lane"),Gantry->Contact()==Car);
    Tick(5);
    TestTrue(TEXT("The warning precedes a real release"),Gantry->TriggerAt>=0&&!Gantry->bSpent&&!Gantry->Loose);
    Place(0,0,0);
    Tick(32);
    TestTrue(TEXT("Structural load falls under physics"),IsValid(Gantry->Loose.Get())&&
        Gantry->Loose->Mesh->IsSimulatingPhysics()&&Gantry->Loose->GetActorLocation().Z<CRWorkshopCargo::Height);
    Tick(65);
    TestTrue(TEXT("Steel folds at actual contact"),!Gantry->Crease.IsNearlyZero());
    TestTrue(TEXT("The impact went through the vehicle dent solver"),!Car->Dents.IsEmpty()&&Car->Health<Car->MaxHealth());
    Gantry->ResetStation();
    TestTrue(TEXT("Crate frame resets without a hidden blocker"),!Gantry->Loose&&!Gantry->bSpent&&
        Gantry->Load->GetAttachParent()==Gantry->GetRootComponent()&&Gantry->Crease.IsNearlyZero());
    auto* Red=CRWorkshopCargo::Spawn(W,FTransform(FVector(3200,0,0)),ACRWorkshopCargo::Fuel);
    auto* Blue=CRWorkshopCargo::Spawn(W,FTransform(FVector(-3400,0,0)),ACRWorkshopCargo::Oil);
    Car->RepairAtGarage();
    Place(2960,0,1050);
    const float Before=Car->Health;
    Tick(6);
    TestTrue(TEXT("Red drum triggers only on contact and delivers bounded damage"),
        Red->bSpent&&Car->Health<Before&&Car->Health>Before*.90f);
    Place(-3640,0,1050);
    Tick(6);
    const float Now=CRWorkshopCargo::Clock(W);
    int Pools=0;
    for(TActorIterator<ACRRoadTrap> It(W);It;++It)if(It->Kind==ECRPickupKind::Oil)++Pools;
    TestTrue(TEXT("Blue drum spills exactly one native oil patch"),Blue->bSpent&&Pools==1&&Car->OilUntil>Now);
    W->EndPlay(EEndPlayReason::Quit);
    GEngine->DestroyWorldContext(W);
    W->DestroyWorld(false);
    return true;
}
#endif

