#include "CRWorkshopRack.h"
#include "CRGame.h"
#include "CRMovingFleetData.h"
#include "CRVehicleSize.h"
#include "CRPhysicsAudio.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

namespace
{
constexpr ECRVehicleKind Cars[]={ECRVehicleKind::Hornet,ECRVehicleKind::Muscle,ECRVehicleKind::Ricochet,ECRVehicleKind::Kometa};
constexpr double Starts[]={0.,.26,1.22,1.55};
float Clock(UWorld* W){const auto* S=W->GetGameState();return S?S->GetServerWorldTimeSeconds():W->GetTimeSeconds();}
}
void ACRWorkshopRack::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ACRWorkshopRack,LetGo);
    DOREPLIFETIME(ACRWorkshopRack,Gone);
}
void ACRWorkshopRack::BeginPlay()
{
    Super::BeginPlay();
    const FColor Red(197,41,23),Rust(111,29,25),Iron(49,58,68),Yellow(251,187,27);
    for(double Y:{-485.,0.,485.})
    {
        Block({-324,Y,405},{42,39,810},Rust,true);
        Block({-324,Y,34},{80,82,68},Iron);
        for(double X:{-326.,315.})
        {
            auto* Leg=Block({X,Y,98},{65,74,196},Red,true);
            if(HasAuthority())Leg->SetNotifyRigidBodyCollision(true);
            for(double H:{48.,112.,176.})Block({X+33.,Y,H},{8,74,31},Yellow,false,FRotator(0,0,-18));
        }
        auto* Front=Block({315,Y,463},{36,36,548},Red,true);
        if(HasAuthority())Front->SetNotifyRigidBodyCollision(true);
        Supports.Add(Front);
        for(double H:{210.,525.})Block({-225,Y,H},{270,25,26},Red,false,FRotator(36,0,0));
    }
    for(int I=0;I<4;++I)
    {
        const double Y=I%2?242.5:-242.5;
        auto* Deck=Pivot({-307.,Y,I<2?251.:601.});Rails.Add(Deck);
        Block({319,0,-19},{646,448,33},Iron,true,FRotator::ZeroRotator,Deck);
        for(double Side:{-1.,1.})
        {
            Block({321,Side*210.,-21},{654,25,49},Red,false,FRotator::ZeroRotator,Deck);
            Block({321,Side*113.,0},{638,62,5},Rust,false,FRotator::ZeroRotator,Deck);
        }
        Block({649,0,-20},{23,446,42},Red,false,FRotator::ZeroRotator,Deck);
        for(int K=-3;K<=3;++K)Block({662,K*61.,-20},{5,26,34},Yellow,false,FRotator(0,0,24),Deck);
        const auto* M=CRMovingFleet::Find(Cars[I]);
        const float Scale=CRVehicleSize::Scale(int(Cars[I]));
        double Height=90.;
        if(M)for(int W=0;W<M->Count;++W)if(M->Parts[W].Type==2)Height=FMath::Max(Height,(M->Parts[W].Radius-M->Parts[W].Offset.Z)*Scale);
        auto* Body=Pivot({321,0,Height+6.},Deck);
        Body->SetRelativeScale3D(FVector(Scale));Loads.Add(Body);
        if(M&&GetNetMode()!=NM_DedicatedServer)for(int K=0;K<M->Count;++K)
        {
            const auto& Part=M->Parts[K];if(Part.Type==1)continue;
            auto* Skin=NewObject<UStaticMeshComponent>(this);
            Skin->SetupAttachment(Body);Skin->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,Part.Path));
            Skin->SetRelativeLocation(Part.Offset);Skin->SetCustomPrimitiveDataFloat(31,Part.Type==2?Part.Radius:0.f);
            Skin->SetCollisionEnabled(ECollisionEnabled::NoCollision);Skin->SetCanEverAffectNavigation(false);Skin->RegisterComponent();
        }
    }
    SetActorTickEnabled(false);Animate();
}
void ACRWorkshopRack::Release()
{
    if(!HasAuthority()||LetGo>=0)return;
    LetGo=Clock(GetWorld());Animate();ForceNetUpdate();
    UCRPhysicsAudio::Cue(GetWorld(),GetActorLocation(),TEXT("MetalHeavy"),.92f,.65f);
}
void ACRWorkshopRack::NotifyHit(UPrimitiveComponent* Mine,AActor* Other,UPrimitiveComponent* OtherPart,
    bool Moved,FVector Point,FVector Normal,FVector Impulse,const FHitResult& Hit)
{
    Super::NotifyHit(Mine,Other,OtherPart,Moved,Point,Normal,Impulse,Hit);
    auto* Car=Cast<ACRVehicle>(Other);
    if(!Car||!HasAuthority()||LetGo>=0||Car->IsPhasing()||Car->IsTeleporting()||!Car->Collision)return;
    const double Speed=FMath::Max(FMath::Abs(Car->PreContactVelocity()|Normal),Impulse.Size()/FMath::Max(1.f,Car->Collision->GetMass()));
    if(Speed>475.)Release();
}
void ACRWorkshopRack::Animate()
{
    if(Rails.Num()!=4||LetGo<0)return;
    SetActorTickEnabled(Gone!=15);
    for(auto Leg:Supports)Leg->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    for(int I=0;I<4;++I)Loads[I]->SetVisibility(!(Gone&(1<<I)),true);
    if(Gone==15)
    {
        for(int I=0;I<4;++I)Rails[I]->SetRelativeRotation(FRotator(I<2?-18.:-25.,0,0));
        for(auto Leg:Supports)
        {
            Leg->SetRelativeLocation({292.,Leg->GetRelativeLocation().Y,246.});
            Leg->SetRelativeRotation(FRotator(-39,0,0));
            Leg->SetRelativeScale3D({.36,.36,1.03});
        }
    }
}
void ACRWorkshopRack::Unload(int I)
{
    FTransform T=Loads[I]->GetComponentTransform();
    T.AddToTranslation(GetActorUpVector()*14.);
    FCollisionObjectQueryParams Objects(ECC_PhysicsBody);
    Objects.AddObjectTypesToQuery(ECC_Pawn);Objects.AddObjectTypesToQuery(ECC_Vehicle);
    if(GetWorld()->OverlapAnyTestByObjectType(T.GetLocation(),T.GetRotation(),Objects,FCollisionShape::MakeBox(FVector(308,172,111)),
        FCollisionQueryParams(SCENE_QUERY_STAT(WorkshopRackSpace),false,this)))return;
    auto* Car=GetWorld()->SpawnActorDeferred<ACRVehicle>(ACRVehicle::StaticClass(),T,this,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if(!Car)return;
    Car->Kind=Cars[I];Car->FinishSpawning(T);
    if(!IsValid(Car))return;
    Car->bCoasting=true;Car->Tags.Add(TEXT("CR_RackDrop"));
    Car->Collision->SetEnableGravity(true);Car->Collision->WakeAllRigidBodies();
    const double Fall=FMath::Max(0.,(I<2?251.:601.)-Rails[I]->GetComponentTransform().TransformPosition({321,0,0}).Z+GetActorLocation().Z);
    Car->Collision->SetPhysicsLinearVelocity(Car->GetActorForwardVector()*FMath::Sqrt(1960.*Fall));
    Car->ForceNetUpdate();
    Gone|=1<<I;Animate();ForceNetUpdate();
    UE_LOG(LogTemp,Display,TEXT("CR_RACK_DROP shelf=%d releaseMask=%d"),I,Gone);
}
void ACRWorkshopRack::Tick(float Seconds)
{
    Super::Tick(Seconds);if(LetGo<0||Rails.Num()!=4)return;
    const double Age=Clock(GetWorld())-LetGo;
    const double Buckle=FMath::SmoothStep(0.,.44,Age);
    for(auto Post:Supports)
    {
        Post->SetRelativeLocation({315.-Buckle*23.,Post->GetRelativeLocation().Y,463.-Buckle*217.});
        Post->SetRelativeRotation(FRotator(-Buckle*39.,0,0));
        Post->SetRelativeScale3D({.36,.36,5.48-4.45*Buckle});
    }
    for(int I=0;I<4;++I)
    {
        const double T=Age-Starts[I];
        Rails[I]->SetRelativeRotation(FRotator((I<2?-18.:-25.)*FMath::SmoothStep(0.,.47,T),0,0));
        if(!HasAuthority()||T<.47||(Gone&(1<<I))||T<Retry[I])continue;
        Retry[I]=T+.36f;Unload(I);
    }
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorkshopRackDrop,"CrashEscape.Workshop.SalvageRack",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FWorkshopRackDrop::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);
    S->StartTime=-3;S->EndTime=1000;
    W->BeginPlay();S->HandleBeginPlay();
    auto* A=W->SpawnActor<AActor>();
    auto* Floor=NewObject<UBoxComponent>(A);A->SetRootComponent(Floor);
    Floor->SetBoxExtent(FVector(8000,8000,25));
    Floor->SetWorldLocation({0,0,-25});Floor->SetCollisionProfileName(TEXT("BlockAll"));Floor->RegisterComponent();
    auto* Rack=W->SpawnActor<ACRWorkshopRack>();
    auto Tick=[&](int N){for(int I=0;I<N;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60.f);}};
    Tick(18);
    TestTrue(TEXT("No cars release from a stationary rack"),Rack->LetGo<0&&Rack->Gone==0);
    Rack->Release();Tick(58);
    TestEqual(TEXT("Only lower cars leave first"),int(Rack->Gone),3);
    Rack->Release();Tick(132);
    TestEqual(TEXT("Both top cars now released"),int(Rack->Gone),15);
    int Total=0,Landed=0;
    for(TActorIterator<ACRVehicle> It(W);It;++It)if(It->ActorHasTag(TEXT("CR_RackDrop")))
    {
        ++Total;
        if(It->GetActorLocation().Z<270.)++Landed;
    }
    TestEqual(TEXT("Four cars, even after a second pulse"),Total,4);
    TestTrue(TEXT("The load reaches the ground"),Landed>=2);
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
