#include "CRWorkshopBoundary.h"
#include "CRGame.h"
#include "CRWorkshopStart.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"
#if !UE_BUILD_SHIPPING
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
namespace CRWorkshopBoundary {void BounceProof(UWorld* W);}
#endif

namespace CRWorkshopBoundary
{
    // Match FYard::Walls. The 36 cm half-depth leaves the contact face 13 cm
    // inside the visible rail including along the edge between adjacent chords.
    constexpr int32 Sectors=208;
    constexpr double RadiusX=18400.,RadiusY=15700.,HalfDepth=36.;
    constexpr double Lower=-500.,Upper=32000.,Lifetime=.85;
    FVector Rim(double A){return FVector(RadiusX*FMath::Cos(A),RadiusY*FMath::Sin(A),0.);}
    FVector Outward(const FVector& P)
    {
        return FVector(P.X/(RadiusX*RadiusX),P.Y/(RadiusY*RadiusY),0.).GetSafeNormal(1.e-16);
    }
    void Install(UWorld* W)
    {
        if(!W||W->GetNetMode()==NM_Client||!CRWorkshopStart::Active(W))return;
        if(TActorIterator<ACRWorkshopBoundary> It(W);It)return;
        W->SpawnActor<ACRWorkshopBoundary>();
#if !UE_BUILD_SHIPPING
        FString CaptureFolder;
        if(FParse::Value(FCommandLine::Get(),TEXT("CRWorkshopBounce="),CaptureFolder)&&!CaptureFolder.IsEmpty())
            BounceProof(W);
#endif
    }
}

ACRWorkshopBoundary::ACRWorkshopBoundary()
{
    bReplicates=true;
    bAlwaysRelevant=true;
    SetReplicateMovement(false);
    SetNetUpdateFrequency(5.f);
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.bStartWithTickEnabled=false;
    PrimaryActorTick.TickGroup=TG_PostPhysics;
    auto* Base=CreateDefaultSubobject<USceneComponent>(TEXT("FenceOrigin"));
    Base->SetMobility(EComponentMobility::Static);
    SetRootComponent(Base);
    Light=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("ContactWaves"));
    Light->SetupAttachment(Base);
    Light->SetCanEverAffectNavigation(false);
    Light->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Light->SetGenerateOverlapEvents(false);
    Light->SetCastShadow(false);
    Light->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Line(
        TEXT("/Game/Prototype/Selected/Abilities/M_EMPFilaments.M_EMPFilaments"));
    if(Line.Succeeded())Light->SetMaterial(0,Line.Object);
}

void ACRWorkshopBoundary::BeginPlay()
{
    Super::BeginPlay();
    using namespace CRWorkshopBoundary;
    for(int32 I=0;I<Sectors;++I)
    {
        const FVector A=Rim(2.*UE_DOUBLE_PI*I/Sectors);
        const FVector B=Rim(2.*UE_DOUBLE_PI*(I+1)/Sectors);
        auto* Wall=NewObject<UBoxComponent>(this);
        Wall->SetupAttachment(GetRootComponent());
        Wall->SetMobility(EComponentMobility::Static);
        Wall->SetRelativeLocation((A+B)*.5+FVector(0,0,(Upper+Lower)*.5));
        Wall->SetRelativeRotation((B-A).Rotation());
        Wall->SetBoxExtent(FVector((B-A).Size()*.5+4.,HalfDepth,(Upper-Lower)*.5));
        Wall->SetCanEverAffectNavigation(false);
        Wall->SetGenerateOverlapEvents(false);
        Wall->SetCollisionProfileName(TEXT("BlockAll"));
        Wall->SetCollisionResponseToChannel(ECC_Camera,ECR_Ignore);
        Wall->SetCollisionResponseToChannel(ECC_GameTraceChannel1,ECR_Block);
        Wall->ComponentTags.Add(TEXT("CR_PhaseSupport"));
        if(HasAuthority())
        {
            Wall->SetNotifyRigidBodyCollision(true);
            Wall->OnComponentHit.AddDynamic(this,&ACRWorkshopBoundary::WallContact);
        }
        Wall->RegisterComponent();
    }
}

void ACRWorkshopBoundary::WallContact(UPrimitiveComponent*,AActor* Other,UPrimitiveComponent*,
    FVector NormalImpulse,const FHitResult& Hit)
{
    using namespace CRWorkshopBoundary;
    auto* Vehicle=Cast<ACRVehicle>(Other);
    if(!HasAuthority()||!IsValid(Vehicle)||Vehicle->IsTeleporting()||Vehicle->bBombShattered||
       !Vehicle->Collision||!Vehicle->Collision->IsSimulatingPhysics()||
       Hit.ImpactPoint.ContainsNaN()||NormalImpulse.ContainsNaN())return;
    const double Now=GetWorld()->GetTimeSeconds();
    if(const double* Until=NextImpact.Find(Vehicle);Until&&*Until>Now)return;
    const FVector Normal=Outward(Hit.ImpactPoint);
    if(Normal.IsNearlyZero())return;
    const double Mass=FMath::Max(1.,double(Vehicle->Collision->GetMass()));
    const double Solved=Vehicle->Collision->GetPhysicsLinearVelocity()|Normal;
    const double Approach=FMath::Max(Vehicle->PreContactVelocity()|Normal,
        FMath::Min(4000.,FMath::Abs(NormalImpulse|Normal)/Mass+Solved));
    if(Approach<95.)return;
    for(auto It=NextImpact.CreateIterator();It;++It)
        if(!It.Key().IsValid()||It.Value()<=Now)It.RemoveCurrent();
    NextImpact.Add(Vehicle,Now+.32);
    // Chaos has stopped the chassis. Restore only missing outward-to-inward
    // rebound, preserving vertical speed and the motion parallel to the fence.
    const double Restitution=FMath::Lerp(.12,.31,FMath::SmoothStep(350.,2450.,Approach));
    const double Release=FMath::Min(950.,Approach*Restitution);
    const double Delta=FMath::Clamp(Release+FMath::Min(0.,Solved),0.,950.);
    if(Delta>1.)Vehicle->Collision->AddImpulse(-Normal*(Delta*Mass));
    Vehicle->ForceNetUpdate();
    Propagate(Hit.ImpactPoint,uint8(FMath::Clamp(Approach*.10,28.,255.)));
}

void ACRWorkshopBoundary::Propagate_Implementation(FVector_NetQuantize Contact,uint8 Strength)
{
    using namespace CRWorkshopBoundary;
    if(GetNetMode()==NM_DedicatedServer||!Light)return;
    if(Waves.Num()>=6)Waves.RemoveAt(0,1,EAllowShrinking::No);
    const double Now=GetWorld()->GetTimeSeconds();
    Waves.Add(FWave{FMath::Atan2(Contact.Y/RadiusY,Contact.X/RadiusX),FMath::Max(12.,double(Contact.Z)),
        .48+.52*double(Strength)/255.,Now});
    DrawWaves(Now);
    Light->SetVisibility(true);
    SetActorTickEnabled(true);
}

void ACRWorkshopBoundary::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const double Now=GetWorld()->GetTimeSeconds();
    Waves.RemoveAll([Now](const FWave& Wave){return Now-Wave.At>=CRWorkshopBoundary::Lifetime;});
    if(Waves.IsEmpty())
    {
        Light->SetVisibility(false);
        SetActorTickEnabled(false);
        return;
    }
    DrawWaves(Now);
}

void ACRWorkshopBoundary::DrawWaves(double Now)
{
    using namespace CRWorkshopBoundary;
    // Keep a single dynamic, non-colliding section. Each wave is a pair of
    // bright narrow crests with a wider translucent halo. Lay the geometry
    // back onto the ellipse instead of letting the ends sink into the fence.
    constexpr int32 Steps=56,Bands=5,WavePulseLayers=2;
    constexpr float Profile[Bands]={0.f,.12f,1.f,.12f,0.f};
    constexpr double Distance[Bands]={-1.,-.20,0.,.20,1.};
    const int32 Count=Waves.Num()*WavePulseLayers*(Steps+1)*Bands;
    const auto* Existing=Light->GetProcMeshSection(0);
    const bool Rebuild=!Existing||Existing->ProcVertexBuffer.Num()!=Count;
    TArray<FVector> P,N;
    TArray<FVector2D> UV;
    TArray<FLinearColor> C;
    TArray<int32> I;
    P.Reserve(Count);N.Reserve(Count);UV.Reserve(Count);C.Reserve(Count);
    if(Rebuild)I.Reserve(Waves.Num()*WavePulseLayers*Steps*(Bands-1)*6);
    for(const FWave& Wave:Waves)
    {
        const double Age=Now-Wave.At;
        const double ArcSpeed=FVector(RadiusX*FMath::Sin(Wave.Angle),RadiusY*FMath::Cos(Wave.Angle),0.).Size();
        for(int Layer=0;Layer<WavePulseLayers;++Layer)
        {
            const double Progress=FMath::Clamp((Age-.125*Layer)/(Lifetime-.125*Layer),0.,1.);
            const double Size=(55.+1050.*Wave.RadiusScale*(1.-FMath::Square(1.-Progress)))*(Layer?.73:1.);
            const double Width=FMath::Min(Size*.64,(Layer?28.:48.)*(1.-Progress*.58));
            const double Fade=(1.-FMath::SmoothStep(.38,1.,Progress))*(Layer?FMath::SmoothStep(0.,.06,Progress)*.72:1.);
            for(int32 Step=0;Step<=Steps;++Step)
            {
                const double U=double(Step)/Steps;
                const double X=FMath::Cos(2.*UE_DOUBLE_PI*U),Y=FMath::Sin(2.*UE_DOUBLE_PI*U);
                for(int32 Band=0;Band<Bands;++Band)
                {
                    const double Radius=Size+Distance[Band]*Width;
                    const double Angle=Wave.Angle+Radius*X/ArcSpeed;
                    const FVector Q=Rim(Angle),In=-Outward(Q);
                    const double Height=Wave.Height+Radius*Y*.71;
                    const float Alpha=float(Fade*FMath::SmoothStep(-6.,30.,Height))*Profile[Band];
                    const int32 Index=P.Add(Q+In*(HalfDepth+10.+Layer*2.)+FVector(0,0,Height));
                    N.Add(In);
                    UV.Emplace(U,.5+Distance[Band]*.5);
                    C.Add(Layer?FLinearColor(.29f,.22f,1.f,Alpha):FLinearColor(.07f,.82f,1.f,Alpha));
                    if(Rebuild&&Step&&Band)I.Append({Index-Bands-1,Index,Index-1,Index-Bands-1,Index-Bands,Index});
                }
            }
        }
    }
    if(Rebuild)Light->CreateMeshSection_LinearColor(0,P,I,N,UV,C,TArray<FProcMeshTangent>(),false,false);
    else Light->UpdateMeshSection_LinearColor(0,P,N,UV,C,TArray<FProcMeshTangent>(),false);
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRWorkshopWallTest,"CrashEscape.Workshop.Perimeter",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRWorkshopWallTest::RunTest(const FString&)
{
    using namespace CRWorkshopBoundary;
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);
    S->StartTime=-3;S->EndTime=1000;
    W->BeginPlay();S->HandleBeginPlay();
    auto* Wall=W->SpawnActor<ACRWorkshopBoundary>();
    auto Step=[W](){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60.f);};
    bool Closed=true;
    for(int32 I=0;I<Sectors*2;++I)
    {
        const FVector P=Rim(UE_DOUBLE_PI*I/Sectors);
        const FVector D=Outward(P);
        for(double Z:{72.,5700.})
        {
            FHitResult H;
            const FVector Edge=P+FVector(0,0,Z);
            Closed&=W->LineTraceSingleByChannel(H,Edge-D*500.,Edge+D*125.,ECC_PhysicsBody)&&
                H.GetActor()==Wall&&FVector::Dist2D(H.ImpactPoint,P)<47.;
        }
    }
    TestTrue(TEXT("All chords and seams contain ground and airborne cars"),Closed);
    TestFalse(TEXT("No animation cost without contact"),Wall->IsActorTickEnabled());
    for(int32 J=0;J<CRWorkshopStart::Gates;++J)
    {
        FHitResult H;
        const FVector P=CRWorkshopStart::Gate(J).GetLocation();
        TestFalse(TEXT("Interior routes stay open"),W->LineTraceSingleByChannel(H,FVector(0,0,90),
            P+P.GetSafeNormal2D()*4900.+FVector(0,0,90),ECC_PhysicsBody));
    }
    auto* Base=W->SpawnActor<AActor>();
    auto* Floor=NewObject<UBoxComponent>(Base);
    Base->SetRootComponent(Floor);
    Floor->SetBoxExtent(FVector(3400,3800,10));Floor->SetWorldLocation({16300,0,-10});
    Floor->SetCollisionProfileName(TEXT("BlockAll"));Floor->RegisterComponent();
    FActorSpawnParameters Options;Options.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* V=W->SpawnActor<ACRVehicle>(FVector(16900,0,150),FRotator::ZeroRotator,Options);
    V->Configure(ECRVehicleKind::Ricochet);V->ParkOnGround();
    V->bCoasting=true;V->Collision->SetEnableGravity(true);V->Collision->WakeAllRigidBodies();
    V->Collision->SetPhysicsLinearVelocity(FVector(1900,135,0));
    bool Pulse=false,Returned=false;
    double MaxX=0.,MaxZ=0.;
    for(int32 I=0;I<165;++I)
    {
        Step();
        MaxX=FMath::Max(MaxX,V->GetActorLocation().X);
        MaxZ=FMath::Max(MaxZ,V->GetActorLocation().Z);
        Pulse|=!Wall->Waves.IsEmpty()&&Wall->Light->IsVisible()&&Wall->Light->GetNumSections()>0;
        Returned|=V->GetVelocity().X< -100.;
    }
    AddInfo(FString::Printf(TEXT("Workshop fence x=%.1f peak=%.1f pulse=%d rebound=%d"),MaxX,MaxZ,Pulse,Returned));
    TestTrue(TEXT("Real car rebounds inside the outer rail without launch"),MaxX<RadiusX&&MaxZ<270.&&Returned);
    TestTrue(TEXT("A wave is visible at contact"),Pulse);
    TestTrue(TEXT("Wave fades and animation sleeps"),Wall->Waves.IsEmpty()&&!Wall->Light->IsVisible()&&!Wall->IsActorTickEnabled());
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    return true;
}
#endif
