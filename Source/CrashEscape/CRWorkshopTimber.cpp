#include "CRWorkshopTimber.h"
#include "CRBowl.h"
#include "CRGame.h"
#include "CRPhysicsAudio.h"
#include "CRPolishFX.h"
#include "CRPersistentDebris.h"
#include "CRDerbyTraces.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

namespace CRWorkshopTimber
{
    namespace
    {
        void Place(ACRBowl& B,const FTransform& T,double H,FColor Colour,bool Tower)
        {
            auto* W=B.GetWorld();
            if(!W||W->GetNetMode()==NM_Client||!B.HasAuthority())return;
            const FTransform Pose(T.GetRotation(),T.TransformPosition(FVector(0,0,H*.5)));
            auto* Prop=W->SpawnActorDeferred<ACRWorkshopTimber>(ACRWorkshopTimber::StaticClass(),
                Pose*B.GetActorTransform(),&B,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            if(!Prop)return;
            Prop->HeightCm=float(H);
            Prop->Needles=Colour;
            Prop->bFloodlight=Tower;
            Prop->FinishSpawning(Pose*B.GetActorTransform());
        }
    }

    void Pine(ACRBowl& B,FVector Base,double H,FColor Colour)
    {
        const double Azimuth=FMath::Fmod(Base.X*.041+Base.Y*.016,360.);
        Place(B,FTransform(FRotator(0,Azimuth,0),Base),H,Colour,false);
    }

    void Light(ACRBowl& B,const FTransform& T)
    {
        Place(B,T,1220.,FColor::White,true);
    }
}

ACRWorkshopTimber::ACRWorkshopTimber()
{
    bReplicates=true;
    SetReplicateMovement(true);
    SetNetCullDistanceSquared(FMath::Square(40500.f));
    SetNetUpdateFrequency(1.f);
    SetMinNetUpdateFrequency(.25f);
    PrimaryActorTick.bCanEverTick=false;
    Stem=CreateDefaultSubobject<UBoxComponent>(TEXT("Trunk"));
    SetRootComponent(Stem);
    Stem->SetMobility(EComponentMobility::Movable);
    Stem->SetCollisionObjectType(ECC_WorldStatic);
    Stem->SetCollisionResponseToAllChannels(ECR_Block);
    Stem->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Stem->SetCanEverAffectNavigation(false);
    Stem->SetGenerateOverlapEvents(false);
    Stem->ComponentTags.Add(TEXT("CR_PhaseSupport"));
}
void ACRWorkshopTimber::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(ACRWorkshopTimber,bFloodlight,COND_InitialOnly);
    DOREPLIFETIME_CONDITION(ACRWorkshopTimber,HeightCm,COND_InitialOnly);
    DOREPLIFETIME_CONDITION(ACRWorkshopTimber,Needles,COND_InitialOnly);
    DOREPLIFETIME(ACRWorkshopTimber,bFallen);
}

void ACRWorkshopTimber::BeginPlay()
{
    Super::BeginPlay();
    const double H=HeightCm;
    const double Radius=bFloodlight?21.:H*.047;
    Stem->SetBoxExtent(FVector(Radius,Radius,H*.5-1.));
    Stem->SetNotifyRigidBodyCollision(HasAuthority());
    Tags.AddUnique(bFloodlight?TEXT("CR_Floodlight"):TEXT("CR_Pine"));
    if(bFloodlight||GetNetMode()!=NM_DedicatedServer)
    {
        const bool Render=GetNetMode()!=NM_DedicatedServer;
        auto* BasePaint=Render?LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype")):nullptr;
        auto Tint=[&](FColor C)
        {
            auto* Mat=BasePaint?UMaterialInstanceDynamic::Create(BasePaint,this):nullptr;
            if(Mat)Mat->SetVectorParameterValue(TEXT("Color"),FLinearColor::FromSRGBColor(C));
            return Mat;
        };
        auto Part=[&](UStaticMesh* Asset,FVector Centre,FVector Size,UMaterialInterface* Material,bool Foundation=false)
        {
            if(!Asset||(!Render&&!Foundation))return static_cast<UStaticMeshComponent*>(nullptr);
            auto* M=NewObject<UStaticMeshComponent>(this);
            M->SetupAttachment(Stem);
            M->SetMobility(EComponentMobility::Movable);
            M->SetGenerateOverlapEvents(false);
            M->SetCanEverAffectNavigation(false);
            M->SetStaticMesh(Asset);
            M->SetCollisionEnabled(Foundation?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision);
            if(Foundation)
            {
                M->SetCollisionObjectType(ECC_WorldStatic);
                M->SetCollisionResponseToAllChannels(ECR_Block);
                M->SetNotifyRigidBodyCollision(HasAuthority());
                M->ComponentTags.Add(TEXT("CR_PhaseSupport"));
            }
            const auto Bounds=Asset->GetBounds();
            const FVector Scale=Size/(Bounds.BoxExtent*2.);
            M->SetRelativeScale3D(Scale);
            M->SetRelativeLocation(Centre-FVector(0,0,H*.5)-Bounds.Origin*Scale);
            if(Material)M->SetMaterial(0,Material);
            M->RegisterComponent();
            return M;
        };
        if(!bFloodlight)
        {
            auto* PineMesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Environment/Toy/Meshes/SM_T02_Pine.SM_T02_Pine"));
            auto* Trunk=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
            Part(Trunk,{0,0,H*.19},{H*.094,H*.094,H*.38},Tint(FColor(92,64,43)));
            if(auto* Tree=Part(PineMesh,{0,0,H*.5-13.},{H*.54,H*.54,H},nullptr))
            {
                auto* Leaves=Tint(Needles);
                for(int I=0;I<PineMesh->GetStaticMaterials().Num();++I)
                    if(PineMesh->GetStaticMaterials()[I].MaterialSlotName.ToString().Contains(TEXT("pine")))
                        Tree->SetMaterial(I,Leaves);
            }
        }
        else
        {
            auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
            auto* Steel=Tint(FColor(49,62,70));
            Plinth=Part(Cube,{0,0,80},{142,142,160},Steel,true);
            Part(Cube,{0,0,605},{42,42,1180},Steel);
            Part(Cube,{0,0,203},{52,52,134},Tint(FColor(244,166,19)));
            Part(Cube,{0,0,1203},{475,60,172},Steel);
            if(Render&&Cube)
            {
                Bulbs=NewObject<UInstancedStaticMeshComponent>(this);
                Bulbs->SetupAttachment(Stem);
                Bulbs->SetMobility(EComponentMobility::Movable);
                Bulbs->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Bulbs->SetCanEverAffectNavigation(false);
                Bulbs->SetGenerateOverlapEvents(false);
                Bulbs->SetStaticMesh(Cube);
                Bulbs->SetMaterial(0,Tint(FColor(255,235,184)));
                Bulbs->SetCastShadow(false);
                for(int I=-2;I<=2;++I)for(int J=0;J<2;++J)
                    Bulbs->AddInstance(FTransform(FQuat::Identity,FVector(I*86.,34.,1163.+J*80.-H*.5),FVector(.71,.13,.65)));
                Bulbs->RegisterComponent();
            }
        }
    }
    if(bFallen)OnRep_Fallen();
}

void ACRWorkshopTimber::NotifyHit(UPrimitiveComponent* Mine,AActor* Other,UPrimitiveComponent* OtherComp,bool Moved,
    FVector HitLocation,FVector HitNormal,FVector Impulse,const FHitResult& Hit)
{
    Super::NotifyHit(Mine,Other,OtherComp,Moved,HitLocation,HitNormal,Impulse,Hit);
    if(!HasAuthority()||bPendingFall||!Other||!OtherComp||Hit.bStartPenetrating||Impulse.ContainsNaN())return;
    if(bFallen)
    {
        if(!bLanded&&OtherComp->GetCollisionObjectType()==ECC_WorldStatic&&FMath::Abs(GetActorUpVector().Z)<.62&&
            Impulse.Size()>Stem->GetMass()*95.)
        {
            bLanded=true;
            SnapCue(HitLocation,FVector::UpVector,true);
            Stem->SetNotifyRigidBodyCollision(false);
        }
        return;
    }
    const auto* Car=Cast<ACRVehicle>(Other);
    if(!Car||!Car->UsesRigidBody()||Car->IsTeleporting()||Car->IsPhasing()||FMath::Abs(HitNormal.Z)>.72)return;
    const FVector Velocity=Car->PreContactVelocity();
    const FVector Normal=HitNormal.GetSafeNormal2D();
    const double NormalSpeed=FMath::Abs(Velocity|Normal);
    const double Mass=FMath::Max(1.,double(Car->Collision->GetMass()));
    const double Arrest=FMath::Abs(Impulse|Normal)/Mass;
    // A sliding fender and a genuine head-on hit can have the same road
    // speed. Require measurable momentum transfer along the contact normal.
    const double Threshold=bFloodlight?1120.:735.+.15*HeightCm;
    if(Arrest<135.||FMath::Max(Arrest,NormalSpeed)*FMath::Sqrt(FMath::Clamp(Mass/1100.,.55,1.9))<Threshold)return;
    FVector Toward=Normal*((Normal|Velocity)>=0.?1.:-1.);
    Toward=(Toward*.76+Velocity.GetSafeNormal2D()*.24).GetSafeNormal2D();
    if(Toward.IsNearlyZero())return;
    bPendingFall=true;
    GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this,[this,HitLocation,Toward,NormalSpeed]()
    {
        Tip(HitLocation,Toward,NormalSpeed);
    }));
}
void ACRWorkshopTimber::Tip(FVector Point,FVector Direction,double Closing)
{
    bPendingFall=false;
    if(!HasAuthority()||bFallen)return;
    bFallen=true;
    SetNetUpdateFrequency(14.f);
    SetMinNetUpdateFrequency(2.f);
    OnRep_Fallen();
    // Matching the velocity of the centre to omega x r initially holds
    // the foot near its anchor. Gravity and contacts take over immediately.
    const double Omega=FMath::Clamp((1.17+.00026*Closing)*FMath::Sqrt(1000./HeightCm),1.08,2.4);
    Stem->SetPhysicsAngularVelocityInRadians((FVector::UpVector^Direction)*Omega);
    Stem->SetPhysicsLinearVelocity(Direction*(Omega*HeightCm*.55)+FVector(0,0,48));
    SnapCue(Point,Direction,false);
    ForceNetUpdate();
    CRDebris::Schedule(this,40.f);
}
void ACRWorkshopTimber::OnRep_Fallen()
{
    if(!bFallen)return;
    if(auto* History=GetWorld()->GetSubsystem<UCRDerbyTraces>())History->Watch(*this);
    if(Bulbs)Bulbs->SetVisibility(false);
    if(Plinth){Plinth->SetVisibility(false);Plinth->SetCollisionEnabled(ECollisionEnabled::NoCollision);}
    Stem->ComponentTags.Remove(TEXT("CR_PhaseSupport"));
    Stem->SetCollisionObjectType(ECC_PhysicsBody);
    Stem->SetCollisionResponseToAllChannels(ECR_Ignore);
    Stem->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
    Stem->SetMassOverrideInKg(NAME_None,bFloodlight?124.f:HeightCm*.085f,true);
    Stem->SetLinearDamping(.27f);
    Stem->SetAngularDamping(.95f);
    Stem->SetUseCCD(true);
    Stem->SetSimulatePhysics(true);
    // Allow the original bumper to separate before the fallen piece
    // becomes a lightweight obstruction to following cars.
    FTimerHandle Separate;
    GetWorldTimerManager().SetTimer(Separate,FTimerDelegate::CreateWeakLambda(this,[this]()
    {CRDebris::Contacts(Stem,true);}),.38f,false);
}

void ACRWorkshopTimber::SnapCue_Implementation(FVector_NetQuantize Point,FVector_NetQuantizeNormal Toward,bool Ground)
{
    if(GetNetMode()==NM_DedicatedServer||!ACRPolishFX::NearView(GetWorld(),Point,7800))return;
    UCRPhysicsAudio::Cue(GetWorld(),Point,bFloodlight?TEXT("MetalHeavy"):TEXT("WoodBreak"),Ground?.57f:.91f);
    if(bFloodlight)ACRPolishFX::Contact(GetWorld(),Point,Toward,Toward*480.,Ground?.48f:.91f,2,2);
    ACRPolishFX::Trail(GetWorld(),Point,Toward*150.+FVector(0,0,65),ACRPolishFX::Dust,Ground?1.35f:.82f);
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRWorkshopTimberTest,"CrashEscape.Workshop.Timber",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRWorkshopTimberTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
    State->StartTime=-3;State->EndTime=1000;
    W->BeginPlay();State->HandleBeginPlay();
    auto* Floor=W->SpawnActor<AActor>();
    auto* Ground=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Ground);
    Ground->SetBoxExtent(FVector(5400,5000,30));Ground->SetWorldLocation(FVector(0,0,-30));
    Ground->SetCollisionProfileName(TEXT("BlockAll"));Ground->RegisterComponent();
    FActorSpawnParameters Opt;Opt.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto Frames=[&](int N){for(int I=0;I<N;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60.f);}};
    for(bool Light:{false,true})
    {
        const double H=Light?1220.:890.,Y=Light?1750.:-1750.;
        const FTransform T(FRotator(0,36.,0),FVector(0,Y,H*.5));
        auto* Obj=W->SpawnActorDeferred<ACRWorkshopTimber>(ACRWorkshopTimber::StaticClass(),T,nullptr,nullptr,
            ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        Obj->bFloodlight=Light;Obj->HeightCm=float(H);Obj->FinishSpawning(T);
        const FString Id=Light?TEXT("floodlight "):TEXT("pine ");
        TestFalse(Id+TEXT("stationary uses no tick"),Obj->IsActorTickEnabled());
        auto Launch=[&](double X,double Speed)
        {
            auto* V=W->SpawnActor<ACRVehicle>(FVector(X,Y,150),FRotator::ZeroRotator,Opt);
            V->Configure(ECRVehicleKind::Hornet);V->ParkOnGround();
            V->bCoasting=true;V->Collision->SetEnableGravity(true);V->Collision->WakeAllRigidBodies();
            V->Collision->SetPhysicsLinearVelocity(FVector(Speed,0,0));
            return V;
        };
        auto* Slow=Launch(-495.,435.);
        Frames(53);
        TestTrue(Id+TEXT("light contact leaves support intact"),!Obj->bFallen&&!Obj->Stem->IsSimulatingPhysics());
        Slow->Destroy();Frames(2);
        auto* Fast=Launch(-1290.,2220.);
        Frames(47);
        TestTrue(Id+TEXT("strong impact releases support"),Obj->bFallen&&Obj->Stem->IsSimulatingPhysics());
        TestTrue(Id+TEXT("falls in impact direction"),Obj->GetActorUpVector().X>.07);
        Frames(95);
        TestTrue(Id+TEXT("body comes down on the ground"),Obj->GetActorLocation().Z<H*.32&&
            FMath::Abs(Obj->GetActorUpVector().Z)<.52);
        TestTrue(Id+TEXT("released prop interacts with other cars"),
            Obj->Stem->GetCollisionResponseToChannel(ECC_PhysicsBody)==ECR_Block&&
            Obj->Stem->GetCollisionResponseToChannel(ECC_Pawn)==ECR_Ignore);
        Fast->Destroy();Obj->Destroy();
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    return true;
}
#endif
