#include "CRScenery.h"
#include "CRSavedGeometry.h"
#include "CRBowl.h"
#include "CRSpawnLayout.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "ProceduralMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

float ACRScenery::TerrainHeight(const FVector& P)
{
    const float D=ACRBowl::BoundaryDistance(P);
    if(D<=ACRBowl::OuterApron+200)return -15;
    const float T=FMath::Clamp((D-ACRBowl::OuterApron-200)/8500.f,0.f,1.f);
    const float Waves=1050+600*FMath::Sin(P.X/6800)+550*FMath::Cos(P.Y/7500)+300*FMath::Sin((P.X+P.Y)/3400);
    return -15+T*T*(3-2*T)*Waves;
}
ACRScenery::ACRScenery()
{
    Ground=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("RollingLandscape"));SetRootComponent(Ground);
    Ground->SetMobility(EComponentMobility::Static);Ground->SetCollisionProfileName(TEXT("BlockAll"));Ground->SetCanEverAffectNavigation(false);
    Ground->bUseComplexAsSimpleCollision=true;Ground->bUseAsyncCooking=false;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto Group=[&](const TCHAR* Name,UStaticMesh* Mesh)
    {
        auto* Part=CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);Part->SetupAttachment(Ground);
        Part->SetMobility(EComponentMobility::Static);Part->SetStaticMesh(Mesh);Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);return Part;
    };
    Trunks=Group(TEXT("TreeTrunks"),Cube.Object);Leaves=Group(TEXT("TreeCrowns"),Sphere.Object);
    Rocks=Group(TEXT("DistantRocks"),Sphere.Object);Fence=Group(TEXT("ForestFence"),Cube.Object);
    Trunks->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);Trunks->SetCollisionObjectType(ECC_WorldStatic);Trunks->SetCollisionResponseToAllChannels(ECR_Block);Trunks->SetCanEverAffectNavigation(true);
    Leaves->SetCollisionEnabled(ECollisionEnabled::QueryOnly);Leaves->SetCollisionObjectType(ECC_WorldDynamic);Leaves->SetCollisionResponseToAllChannels(ECR_Ignore);Leaves->SetCollisionResponseToChannel(ECC_Camera,ECR_Block);
    auto ToyGroup=[&](const FString& Name,bool Collision)
    {
        auto* Part=CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(*Name);Part->SetupAttachment(Ground);
        Part->SetMobility(EComponentMobility::Static);Part->SetCollisionEnabled(Collision?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision);
        Part->SetCollisionObjectType(ECC_WorldStatic);Part->SetCollisionResponseToAllChannels(ECR_Block);
        Part->SetCanEverAffectNavigation(Collision);Part->SetGenerateOverlapEvents(false);
        Part->SetCullDistances(40000,55000);return Part;
    };
    for(int32 i=0;i<6;++i)
    {
        ToyTrees.Add(ToyGroup(FString::Printf(TEXT("ToyTree%d"),i),true));
        DistantTrees.Add(ToyGroup(FString::Printf(TEXT("DistantToyTree%d"),i),false));
        ToyProps.Add(ToyGroup(FString::Printf(TEXT("ToyProp%d"),i),i!=4));
    }
}
void ACRScenery::OnConstruction(const FTransform& Transform){Super::OnConstruction(Transform);if(!CRReuseSavedGeometry(this,Ground))Build();}
void ACRScenery::BeginPlay(){Super::BeginPlay();if(!Ground->GetProcMeshSection(0)||!Ground->GetProcMeshSection(0)->bEnableCollision)BuildGround();Ground->SetCollisionProfileName(TEXT("BlockAll"));Materials();}
void ACRScenery::BuildGround()
{
    // Start outside the bowl: a solid grid underneath it would cover its puddles.
    TArray<FVector> V,N;TArray<FVector2D> UV;TArray<int32> I;
    constexpr int32 Segments=192,Rings=96;constexpr float Extent=60000;
    for(int32 R=0;R<=Rings;++R)for(int32 S=0;S<Segments;++S)
    {
        const float A=2*PI*S/Segments;const FVector Ray(FMath::Cos(A),FMath::Sin(A),0);
        const FVector Edge=ACRBowl::PointOnPerimeter(A,-ACRBowl::OuterApron);
        const float End=Extent/FMath::Max(FMath::Abs(Ray.X),FMath::Abs(Ray.Y));
        const float T=float(R)/Rings;FVector P=Ray*FMath::Lerp(float(Edge.Size2D()),End,T*T);
        const float Blend=FMath::Clamp((ACRBowl::BoundaryDistance(P)-ACRBowl::OuterApron)/200.f,0.f,1.f);
        P.Z=TerrainHeight(P)*Blend*Blend*(3-2*Blend);V.Add(P);
        N.Add(FVector(-(TerrainHeight(P+FVector(20,0,0))-TerrainHeight(P-FVector(20,0,0)))/40,-(TerrainHeight(P+FVector(0,20,0))-TerrainHeight(P-FVector(0,20,0)))/40,1).GetSafeNormal());UV.Add(FVector2D(P.X,P.Y)/650);
    }
    for(int32 R=0;R<Rings;++R)for(int32 S=0;S<Segments;++S)
    {
        const int32 A=R*Segments+S,B=R*Segments+(S+1)%Segments,C=A+Segments,D=B+Segments;
        I.Append({A,B,D,A,D,C});
    }
    Ground->ClearAllMeshSections();Ground->bUseComplexAsSimpleCollision=true;Ground->bUseAsyncCooking=false;
    Ground->SetCollisionProfileName(TEXT("BlockAll"));Ground->CreateMeshSection(0,V,I,N,UV,TArray<FColor>(),TArray<FProcMeshTangent>(),true);
}
int32 ACRScenery::TreeIndexForHit(const UPrimitiveComponent* Component,int32 Instance) const
{
    if(Instance<0)return INDEX_NONE;
    for(int32 i=0;i<ToyTrees.Num();++i)if(Component==ToyTrees[i])return i*10000+Instance;
    return INDEX_NONE;
}
void ACRScenery::Build()
{
    Ground->ClearAllMeshSections();Trunks->ClearInstances();Leaves->ClearInstances();Rocks->ClearInstances();Fence->ClearInstances();
    for(auto* Legacy:{Trunks.Get(),Leaves.Get(),Rocks.Get(),Fence.Get()}){Legacy->SetCollisionEnabled(ECollisionEnabled::NoCollision);Legacy->SetVisibility(false);}
    const TCHAR* Trees[]={TEXT("T01_Oak"),TEXT("T02_Pine"),TEXT("T03_MonkeyHideout"),TEXT("T04_TyreSwing"),TEXT("T05_Palm"),TEXT("T06_ProtectedTree")};
    const TCHAR* Props[]={TEXT("P01_Rocks"),TEXT("P02_RampAndStump"),TEXT("P03_Fence"),TEXT("P04_TyreBarrier"),TEXT("P05_PuddleTile"),TEXT("P06_Garage")};
    auto LoadMesh=[](const TCHAR* Name)
    {
        auto* Mesh=LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/Environment/Toy/Meshes/SM_%s.SM_%s"),Name,Name));
        // Reimported meshes can still be compiling when the first instances are created.
        if(Mesh)if(auto* Body=Mesh->GetBodySetup())Body->CreatePhysicsMeshes();
        return Mesh;
    };
    for(int32 i=0;i<6;++i)
    {
        ToyTrees[i]->ClearInstances();DistantTrees[i]->ClearInstances();ToyProps[i]->ClearInstances();
        auto Assign=[](UStaticMeshComponent* C,UStaticMesh* Mesh)
        {
            if(C->GetStaticMesh()==Mesh)return;
            const bool Registered=C->IsRegistered();if(Registered)C->UnregisterComponent();
            C->SetStaticMesh(Mesh);if(Registered)C->RegisterComponent();
        };
        Assign(ToyTrees[i],LoadMesh(Trees[i]));Assign(DistantTrees[i],ToyTrees[i]->GetStaticMesh());Assign(ToyProps[i],LoadMesh(Props[i]));
        ToyTrees[i]->SetCollisionProfileName(TEXT("BlockAll"));
        ToyProps[i]->SetCollisionProfileName(i==4?TEXT("NoCollision"):TEXT("BlockAll"));
        ToyTrees[i]->CanCharacterStepUpOn=ECB_No;
        ToyTrees[i]->SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Unwalkable,0));
        if(i!=1&&i!=4)
        {
            ToyProps[i]->CanCharacterStepUpOn=ECB_No;
            ToyProps[i]->SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Unwalkable,0));
        }
        DistantTrees[i]->SetCollisionProfileName(TEXT("NoCollision"));
    }
    BuildGround();
    if(bEditableLayout){Materials();return;}
    FRandomStream Random(4071);
    auto PropSpace=[](const FVector& P)
    {
        for(int32 Side:{-1,1})
            for(const auto& Centre:{FVector(Side*10200,Side*2600,0),FVector(Side*10000,-Side*4000,0),FVector(Side*3000,Side*2100,0),FVector(Side*4000,Side*2300,0)})
                if(FVector::Dist2D(P,Centre)<850)return true;
        return false;
    };
    auto Tree=[&](FVector P,bool Distant=false)
    {
        const int32 Kind=Random.RandRange(0,5);const float Scale=Random.FRandRange(Distant?1.7f:1.15f,Distant?2.8f:1.65f);
        P.Z=(ACRBowl::BoundaryDistance(P)<2600?ACRBowl::HeightAt(P):TerrainHeight(P))-4;
        auto* Group=Distant?DistantTrees[Kind].Get():ToyTrees[Kind].Get();
        Group->AddInstance(FTransform(FRotator(0,Random.FRandRange(0,360),0),P,FVector(Scale)));
    };
    for(int32 Index=0;Index<76;++Index)
    {
        FVector P=ACRBowl::PointOnPerimeter(2*PI*Index/76,-Random.FRandRange(1850,2350));
        if(FMath::Abs(P.X)>1700&&FMath::Abs(P.Y)>1700&&!PropSpace(P))Tree(P);
    }
    // Keep the four main driving lanes, spawn line and all 24 vehicle slots clear.
    TArray<FVector> Interior;
    for(int32 Attempt=0;Attempt<220&&Interior.Num()<12;++Attempt)
    {
        FVector P(Random.FRandRange(-4400,4400),Random.FRandRange(-3200,3200),0);
        if(FMath::Abs(P.X)<650||FMath::Abs(P.Y)<650||PropSpace(P))continue;
        bool Clear=true;
        for(int32 Slot=0;Slot<24;++Slot)
        {
            if(FVector::Dist2D(P,CRSpawnLayout::Car(Slot))<750)Clear=false;
        }
        // Preserve the entire walking ring, including future player starts.
        if(FMath::Abs(P.Size2D()-CRSpawnLayout::PlayerRadius)<600)Clear=false;
        for(const auto& Other:Interior)if(FVector::Dist2D(P,Other)<1200)Clear=false;
        if(Clear){Tree(P);Interior.Add(P);}
    }
    for(int32 Index=0;Index<340;++Index)
    {
        const FVector P(Random.FRandRange(-47000,47000),Random.FRandRange(-47000,47000),0);
        if(ACRBowl::BoundaryDistance(P)<3600)continue;
        Tree(P,true);
    }
    auto Prop=[&](int32 Kind,FVector P,float Yaw,float Scale=1.f)
    {
        P.Z=ACRBowl::HeightAt(P)-(Kind==4?30*Scale:2);
        ToyProps[Kind]->AddInstance(FTransform(FRotator(0,Yaw,0),P,FVector(Scale)));
    };
    for(int32 Index=0;Index<112;++Index)
    {
        const FVector A=ACRBowl::PointOnPerimeter(2*PI*Index/112,-2660),B=ACRBowl::PointOnPerimeter(2*PI*(Index+1)/112,-2660);
        FVector P=(A+B)*.5;P.Z=-12;
        ToyProps[2]->AddInstance(FTransform((B-A).Rotation(),P,FVector(FVector::Dist2D(A,B)/400,.9,1.4)));
    }
    for(int32 Side:{-1,1})
    {
        Prop(5,FVector(Side*10200,Side*2600,0),Side>0?90:-90,1.1);
        Prop(0,FVector(Side*10000,-Side*4000,0),Side*30,.9);
        Prop(3,FVector(Side*4000,Side*2300,0),Side*15,.85);
        Prop(1,FVector(Side*3000,Side*2100,0),Side>0?0:180,.9);
        Prop(4,FVector(Side*9500,-Side*2100,0),Side*25,1.7);
    }
    int32 Count=0;for(const auto& Group:ToyTrees)Count+=Group->GetInstanceCount();for(const auto& Group:DistantTrees)Count+=Group->GetInstanceCount();
    UE_LOG(LogTemp,Display,TEXT("CR_TOY_SCENERY_READY trees=%d interior=%d meshes=12 instanced=1"),Count,Interior.Num());
    Materials();
}
void ACRScenery::Materials()
{
    auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype"));if(!Base)return;
    auto Tint=[&](UMeshComponent* Part,FLinearColor Color){auto* M=UMaterialInstanceDynamic::Create(Base,this);M->SetVectorParameterValue(TEXT("Color"),Color);Part->SetMaterial(0,M);};
    Tint(Ground,FLinearColor(.12f,.2f,.075f));Tint(Trunks,FLinearColor(.19f,.09f,.035f));Tint(Leaves,FLinearColor(.075f,.24f,.12f));Tint(Rocks,FLinearColor(.25f,.29f,.28f));Tint(Fence,FLinearColor(.38f,.25f,.12f));
    if(auto* Grass=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/Selected/M_TrackGrass.M_TrackGrass"))){auto* M=UMaterialInstanceDynamic::Create(Grass,this);M->SetVectorParameterValue(TEXT("Color"),FLinearColor(.12f,.2f,.075f));Ground->SetMaterial(0,M);}
}
