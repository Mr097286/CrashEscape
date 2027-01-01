#include "CRWorkshopRails.h"
#include "CRBowl.h"
#include "CRPhysicsMeshReady.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "ProceduralMeshComponent.h"

namespace CRWorkshopRails
{
namespace
{
    ACRWorkshopRail* Place(UWorld* W,AActor* Mount,const FTransform& T,double Length,FColor Color,double Height)
    {
        if(!W||W->GetNetMode()==NM_Client||Length<6.||Height<10.)return nullptr;
        auto* Asset=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Environment/Barrier/SM_BarrierIntact.SM_BarrierIntact"));
        if(!Asset)return nullptr;
        CRReadyPhysicsMesh(Asset);
        const auto Bounds=Asset->GetBounds();
        const FVector Scale=FVector(Length+1.,62.,Height)/(2.*Bounds.BoxExtent);
        const FTransform Local(FQuat::Identity,FVector(0,0,Height*.5)-Bounds.Origin*Scale,Scale);
        const FTransform Pose=Local*T;
        auto* SegmentActor=W->SpawnActorDeferred<ACRWorkshopRail>(ACRWorkshopRail::StaticClass(),Pose,Mount,nullptr,
            ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if(!SegmentActor)return nullptr;
        SegmentActor->Paint=Color;
        SegmentActor->IntactMesh=Asset;
        SegmentActor->FinishSpawning(Pose);
        return SegmentActor;
    }

    struct FConcreteTrim
    {
        TArray<FVector> P,N;
        TArray<int32> I;
        void Tri(FVector A,FVector B,FVector C,FVector Out)
        {
            FVector Normal=FVector::CrossProduct(C-A,B-A).GetSafeNormal();
            if((Out|Normal)<0.){Swap(B,C);Normal=-Normal;}
            const int32 V=P.Num();
            P.Append({A,B,C});N.Append({Normal,Normal,Normal});I.Append({V,V+1,V+2});
        }
        void Quad(FVector A,FVector B,FVector C,FVector D,FVector Out)
        {
            Tri(A,B,C,Out);Tri(C,D,A,Out);
        }
        void Apply(UProceduralMeshComponent& M,UMaterialInterface* Material,int32 Index) const
        {
            M.CreateMeshSection(Index,P,I,N,TArray<FVector2D>(),TArray<FColor>(),TArray<FProcMeshTangent>(),false);
            M.SetMaterial(Index,Material);
        }
    };
}

void Segment(ACRBowl& Bowl,const FTransform& T,double Length,FColor Color,double Height)
{
    if(!Bowl.HasAuthority())return;
    Place(Bowl.GetWorld(),&Bowl,T*Bowl.GetActorTransform(),Length,Color,Height);
}
}

ACRWorkshopRail::ACRWorkshopRail()
{
    Kind=ECRPropKind::Concrete;
    Mesh->ComponentTags.Add(TEXT("CR_ArenaBarrier"));
    Mesh->ComponentTags.Add(TEXT("CR_PhaseSupport"));
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetCanEverAffectNavigation(false);
    PrimaryActorTick.bCanEverTick=false;
    SetNetUpdateFrequency(1.f);
    SetMinNetUpdateFrequency(.25f);
}
void ACRWorkshopRail::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(ACRWorkshopRail,Paint,COND_InitialOnly);
}
void ACRWorkshopRail::BeginPlay()
{
    Super::BeginPlay();
    // The chassis already handles impact damage and momentum retained
    // through a breach. Only adjust contact response on intact concrete.
    auto* Surface=NewObject<UPhysicalMaterial>(this);
    Surface->Friction=.34f;
    Surface->Restitution=.16f;
    Surface->bOverrideRestitutionCombineMode=true;
    Surface->RestitutionCombineMode=EFrictionCombineMode::Max;
    Mesh->SetPhysMaterialOverride(Surface);
    if(GetNetMode()==NM_DedicatedServer||DamageStage>=3)return;
    auto* Coating=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype"));
    if(!Coating)return;
    auto Tint=[&](FColor Color)
    {
        auto* M=UMaterialInstanceDynamic::Create(Coating,this);
        M->SetVectorParameterValue(TEXT("Color"),FLinearColor::FromSRGBColor(Color));
        return M;
    };
    Mesh->SetMaterial(0,Tint(Paint));
    if(DamageStage||!IntactMesh)return;

    // The full-length toe, sloped shoulder, cast cap and edge wear are a
    // single noncolliding attachment. Never leave them over a broken panel.
    Trim=NewObject<UProceduralMeshComponent>(this);
    Trim->SetupAttachment(Mesh);
    Trim->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Trim->SetGenerateOverlapEvents(false);
    Trim->SetCanEverAffectNavigation(false);
    Trim->SetCastShadow(false);
    const auto Bounds=IntactMesh->GetBounds();
    auto V=[&](double X,double Y,double Z)
    {return Bounds.Origin+Bounds.BoxExtent*FVector(X,Y,Z);};
    CRWorkshopRails::FConcreteTrim Cement,Stripe;
    FRandomStream Patina(int32(GetTypeHash(GetActorLocation())&0x7fffffffu));
    for(double Q:{-1.,1.})
    {
        const FVector Out(0,Q,0);
        Cement.Quad(V(-.997,Q*1.13,-1),V(.997,Q*1.13,-1),V(.997,Q*1.13,-.78),V(-.997,Q*1.13,-.78),Out);
        Cement.Quad(V(-.997,Q*1.13,-.78),V(.997,Q*1.13,-.78),V(.997,Q*.86,-.57),V(-.997,Q*.86,-.57),Out);
        for(double End:{-1.,1.})
            Cement.Quad(V(End*.997,Q*1.13,-1),V(End*.997,Q*1.13,-.78),V(End*.997,Q*.86,-.57),
                V(End*.997,Q*.86,-1),FVector(End,0,0));
        Stripe.Quad(V(-.985,Q*1.019,.94),V(.985,Q*1.019,.94),V(.985,Q*.875,1.027),V(-.985,Q*.875,1.027),Out);
        // Uneven splinters along the paint/aggregate boundary.
        for(int J=0;J<10;++J)
        {
            const double X=Patina.FRandRange(-.91f,.8f);
            const double W=Patina.FRandRange(.018f,.109f);
            const double Z=Patina.FRandRange(-.58f,-.19f);
            Cement.Tri(V(X,Q*1.009,-.67),V(X+W,Q*1.009,-.67),V(X+W*.36,Q*1.009,Z),Out);
        }
        const double X=.855;
        Cement.Quad(V(X-.059,Q*1.017,.29),V(X+.059,Q*1.017,.29),V(X+.059,Q*1.017,.56),V(X-.059,Q*1.017,.56),Out);
        Stripe.Quad(V(X-.042,Q*1.025,.34),V(X+.042,Q*1.025,.34),V(X+.042,Q*1.025,.50),V(X-.042,Q*1.025,.50),Out);
    }
    Stripe.Quad(V(-.985,-.875,1.027),V(.985,-.875,1.027),V(.985,.875,1.027),V(-.985,.875,1.027),FVector::UpVector);
    Cement.Apply(*Trim,Tint(FColor(117,113,106)),0);
    Stripe.Apply(*Trim,Tint(FColor(233,221,182)),1);
    Trim->RegisterComponent();
}
void ACRWorkshopRail::PostNetReceive()
{
    Super::PostNetReceive();
    // A client may miss the unreliable local chip effect. Permanent
    // visibility comes from the same authoritative replicated damage.
    if(Trim&&DamageStage)Trim->SetVisibility(false);
}
void ACRWorkshopRail::BreakCue_Implementation(FVector_NetQuantize Point,uint8 Stage,FVector_NetQuantize Incoming)
{
    if(Trim&&Stage)Trim->SetVisibility(false);
    Super::BreakCue_Implementation(Point,Stage,Incoming);
}

#if WITH_DEV_AUTOMATION_TESTS
#include "CRGame.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRWorkshopConcreteTest,"CrashEscape.Workshop.Concrete",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRWorkshopConcreteTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
    State->StartTime=-3;State->EndTime=1000;
    W->BeginPlay();State->HandleBeginPlay();
    auto* Source=W->SpawnActor<AActor>();
    auto Step=[&](){for(int I=0;I<52;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60.f);}};
    int I=0;
    for(const FColor Colour:{FColor(244,166,19),FColor(235,226,194),FColor(194,47,33)})
    {
        const double H=I==2?80.:108.;
        const FTransform T(FRotator(0,37.,0),FVector(650.*I,0.,0.));
        auto* Wall=CRWorkshopRails::Place(W,nullptr,T,236.,Colour,H);
        if(!TestNotNull(TEXT("Painted concrete segment"),Wall))continue;
        TestEqual(TEXT("Authored paint retained"),Wall->Paint,Colour);
        TestTrue(TEXT("Width, ground level and height follow mount"),Wall->Mesh->Bounds.Origin.Equals(
            T.TransformPosition(FVector(0,0,H*.5)),1.)&&FMath::Abs(Wall->Mesh->Bounds.BoxExtent.Z-H*.5)<1.);
        const auto Point=T.TransformPosition(FVector(0.,0.,H*.5));
        auto Blocked=[&]()
        {
            FHitResult Hit;
            const FVector Side=T.GetRotation().GetRightVector()*185.;
            return W->LineTraceSingleByObjectType(Hit,Point-Side,Point+Side,FCollisionObjectQueryParams(ECC_WorldStatic))
                &&Hit.GetActor()==Wall;
        };
        TestTrue(TEXT("Intact mesh blocks passage"),Blocked());
        Wall->ReceiveImpact(540.f,Point,Source);
        TestTrue(TEXT("Light touch leaves paint and toe intact"),Wall->DamageStage==0&&Wall->Trim&&Wall->Trim->GetVisibleFlag());
        if(I==0)
        {
            Wall->ReceiveImpact(1190.f,Point,Source);
            TestTrue(TEXT("First concrete chip removes attached trim"),Wall->DamageStage==1&&Wall->Trim&&!Wall->Trim->GetVisibleFlag());
            Wall->ReceiveImpact(2300.f,Point,Source);
            TestEqual(TEXT("Duplicate contact is ignored"),int(Wall->DamageStage),1);
            Step();
            Wall->ReceiveImpact(1170.f,Point,Source);
            TestEqual(TEXT("Separate impact enlarges fracture"),int(Wall->DamageStage),2);
            Step();
        }
        TestTrue(TEXT("Strong impact opens a gap"),Wall->ReceiveImpact(2460.f,Point,Source));
        TestTrue(TEXT("No obstacle or floating trim remains"),!Blocked()&&!Wall->Mesh->GetVisibleFlag()
            &&Wall->Trim&&!Wall->Trim->GetVisibleFlag()&&Wall->Mesh->GetCollisionEnabled()==ECollisionEnabled::NoCollision);
        ++I;
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
