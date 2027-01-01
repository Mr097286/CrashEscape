#include "CRStuntRamp.h"
#include "ProceduralMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "KismetProceduralMeshLibrary.h"

ACRStuntRamp::ACRStuntRamp()
{
    Surface=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Ramp"));SetRootComponent(Surface);
    Surface->SetMobility(EComponentMobility::Static);Surface->SetCollisionProfileName(TEXT("BlockAll"));Surface->bUseComplexAsSimpleCollision=true;
    Surface->SetCanEverAffectNavigation(true);
    Sign=CreateDefaultSubobject<UTextRenderComponent>(TEXT("Route"));Sign->SetupAttachment(Surface);Sign->SetHorizontalAlignment(EHTA_Center);Sign->SetWorldSize(65);Sign->SetTextRenderColor(FColor(255,209,58));
}
float ACRStuntRamp::SurfaceHeight(float X) const
{
    const float T=FMath::Clamp(X/FMath::Max(Length,1.f),0.f,1.f);
    return Height*FMath::Square(bLanding?1-T:T);
}
void ACRStuntRamp::OnConstruction(const FTransform& Transform){Super::OnConstruction(Transform);Rebuild();}
void ACRStuntRamp::Rebuild()
{
    Length=FMath::Clamp(Length,1000.f,4000.f);Width=FMath::Clamp(Width,700.f,2400.f);Height=FMath::Clamp(Height,100.f,FMath::Min(1100.f,Length*.38f));
    Surface->ClearAllMeshSections();Surface->ClearCollisionConvexMeshes();
    Surface->bUseComplexAsSimpleCollision=true;
    TArray<FVector> V[3];TArray<int32> I[3];TArray<FVector2D> UV[3];
    auto Quad=[&](int32 S,FVector A,FVector B,FVector C,FVector D){const int32 N=V[S].Num();V[S].Append({A,B,C,D});I[S].Append({N,N+2,N+1,N,N+3,N+2});UV[S].Append({FVector2D(0,0),FVector2D(1,0),FVector2D(1,1),FVector2D(0,1)});};
    const int32 Segments=32;const float Half=Width*.5f;
    for(int32 S=0;S<Segments;++S)
    {
        const float A=Length*S/Segments,B=Length*(S+1)/Segments,ZA=SurfaceHeight(A),ZB=SurfaceHeight(B);
        // Shared top vertices form one continuous collision surface. Individual
        // wedge hulls expose internal vertical faces to the chassis at seams.
        if(S==0){V[0].Append({FVector(A,-Half,ZA),FVector(A,Half,ZA)});UV[0].Append({FVector2D(0,0),FVector2D(0,1)});}
        V[0].Append({FVector(B,-Half,ZB),FVector(B,Half,ZB)});UV[0].Append({FVector2D(float(S+1)/Segments,0),FVector2D(float(S+1)/Segments,1)});
        const int32 N=S*2;I[0].Append({N,N+3,N+2,N,N+1,N+3});
        Quad(1,{A,-Half,-25},{B,-Half,-25},{B,-Half,ZB},{A,-Half,ZA});
        Quad(1,{A,Half,ZA},{B,Half,ZB},{B,Half,-25},{A,Half,-25});
        for(float Y:{-Half+12,Half-45})Quad(2,{A,Y,ZA+1},{B,Y,ZB+1},{B,Y+33,ZB+1},{A,Y+33,ZA+1});
        if(S%8==2)Quad(2,{A,-Half+75,ZA+1},{B,-Half+75,ZB+1},{B,Half-75,ZB+1},{A,Half-75,ZA+1});
    }
    Quad(1,{Length,-Half,-25},{Length,Half,-25},{Length,Half,SurfaceHeight(Length)},{Length,-Half,SurfaceHeight(Length)});
    Quad(1,{0,-Half,SurfaceHeight(0)},{0,Half,SurfaceHeight(0)},{0,Half,-25},{0,-Half,-25});
    const FLinearColor Colors[]={FLinearColor(.13,.18,.21),FLinearColor(.015,.18,.4),FLinearColor(1,.64,.025)};
    for(int32 S=0;S<3;++S)
    {
        TArray<FVector> N;TArray<FProcMeshTangent> T;UKismetProceduralMeshLibrary::CalculateTangentsForMesh(V[S],I[S],UV[S],N,T);
        Surface->CreateMeshSection_LinearColor(S,V[S],I[S],N,UV[S],TArray<FLinearColor>(),T,S<2);
        auto* Base=LoadObject<UMaterialInterface>(nullptr,S==0?TEXT("/Game/Environment/Materials/M_TrackAsphalt.M_TrackAsphalt"):TEXT("/Game/Prototype/M_Prototype.M_Prototype"));
        if(!Base)Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype"));if(Base){auto* M=UMaterialInstanceDynamic::Create(Base,this);M->SetVectorParameterValue(TEXT("Color"),Colors[S]);Surface->SetMaterial(S,M);}
    }
    if(Sign&&GetNetMode()!=NM_DedicatedServer){Sign->SetText(FText::FromString(RouteName));Sign->SetRelativeLocation(FVector(Length*.82f,-Half-3,Height*.24f));Sign->SetRelativeRotation(FRotator(0,-90,0));}
}
