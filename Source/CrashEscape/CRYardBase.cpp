#include "CRYardBase.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

ACRYardBase::ACRYardBase()
{
    bReplicates=true;
    bAlwaysRelevant=true;
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PrePhysics;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("YardOrigin")));
    RootComponent->SetMobility(EComponentMobility::Movable);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Box(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Paint(TEXT("/Game/Prototype/M_Prototype.M_Prototype"));
    YardBox=Box.Object;YardCylinder=Cylinder.Object;YardPaint=Paint.Object;
    Tags.Add(TEXT("CR_Yard"));
}

void ACRYardBase::BeginPlay(){Super::BeginPlay();}

USceneComponent* ACRYardBase::Pivot(FVector Pos,USceneComponent* Parent)
{
    auto* P=NewObject<USceneComponent>(this);
    P->SetMobility(EComponentMobility::Movable);
    P->SetupAttachment(Parent?Parent:RootComponent.Get());
    P->SetRelativeLocation(Pos);
    P->RegisterComponent();
    return P;
}

UStaticMeshComponent* ACRYardBase::Part(UStaticMesh* Mesh,FVector Pos,FVector Size,FColor Color,bool Solid,FRotator Rot,USceneComponent* Parent)
{
    auto* V=NewObject<UStaticMeshComponent>(this);
    V->SetMobility(EComponentMobility::Movable);
    V->SetupAttachment(Parent?Parent:RootComponent.Get());
    V->SetStaticMesh(Mesh);
    V->SetRelativeTransform(FTransform(Rot,Pos,Size/100.));
    V->SetCanEverAffectNavigation(false);
    V->SetGenerateOverlapEvents(false);
    V->SetCollisionObjectType(ECC_WorldStatic);
    V->SetCollisionResponseToAllChannels(ECR_Block);
    V->SetCollisionEnabled(Solid?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision);
    V->SetCastShadow(Size.GetMax()>25.&&Size.GetMin()>2.);
    if(YardPaint)
    {
        const uint32 Key=Color.ToPackedRGBA();
        auto& Shared=Paints.FindOrAdd(Key);
        if(!Shared)
        {
            auto* Dyn=UMaterialInstanceDynamic::Create(YardPaint,this);
            Dyn->SetVectorParameterValue(TEXT("Color"),FLinearColor::FromSRGBColor(Color));
            Shared=Dyn;
        }
        V->SetMaterial(0,Shared);
    }
    V->RegisterComponent();
    return V;
}

UStaticMeshComponent* ACRYardBase::Block(FVector P,FVector S,FColor C,bool Solid,FRotator R,USceneComponent* Parent)
{
    return Part(YardBox,P,S,C,Solid,R,Parent);
}
UStaticMeshComponent* ACRYardBase::Round(FVector P,FVector S,FColor C,bool Solid,FRotator R,USceneComponent* Parent)
{
    return Part(YardCylinder,P,S,C,Solid,R,Parent);
}
