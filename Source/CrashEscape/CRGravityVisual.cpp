#include "CRCombatAbilities.h"
#include "ProceduralMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/PlayerController.h"

void ACRCombatEffect::BuildGravityVisual(float Time)
{
    if(GetNetMode()==NM_DedicatedServer)return;
    const float T=FMath::Clamp(Time,0.f,CRGravity::Duration);
    const float Fade=FMath::SmoothStep(0.f,.06f,T)*(1-FMath::SmoothStep(.58f,CRGravity::WaveDuration,T));
    GravityLight->SetIntensity(18000.f*Fade);
    if(GravityGround.IsEmpty())
    {
        Lines->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Selected/Abilities/M_GravityPressure.M_GravityPressure")));
        Lines->SetMaterial(1,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Selected/Abilities/M_GravityVeins.M_GravityVeins")));
        Lines->SetMaterial(2,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Abilities/M_GravityDust.M_GravityDust")));
        Lines->SetCastShadow(false);Lines->SetReceivesDecals(false);
        GravityDebris->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Prototype/Abilities/SM_GravityStone.SM_GravityStone")));
        GravityDebris->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Abilities/M_GravityStone.M_GravityStone")));
        GravityDebris->SetReceivesDecals(false);
        // Sample the support once on a polar grid, instead of tracing every mote.
        float Heights[3][16];
        for(int R=0;R<3;++R)for(int A=0;A<16;++A)
        {
            const float Angle=A*2*PI/16;
            const FVector P=GetActorLocation()+FVector(FMath::Cos(Angle),FMath::Sin(Angle),0)*(150+R*340);
            FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(GravityGround),false,this);
            Heights[R][A]=GetWorld()->LineTraceSingleByObjectType(H,P+FVector(0,0,150),P-FVector(0,0,450),FCollisionObjectQueryParams(ECC_WorldStatic),Q)?H.ImpactPoint.Z-GetActorLocation().Z:-75;
        }
        FRandomStream Rand(17891);
        for(int K=0;K<96;++K)
        {
            const float A=Rand.FRandRange(0.f,2*PI),R=Rand.FRandRange(180.f,830.f),Radial=FMath::Clamp((R-150)/340,0.f,1.999f),Angular=A*16/(2*PI);
            const int RI=int(Radial),AI=int(Angular)%16;
            const float Z=FMath::Lerp(FMath::Lerp(Heights[RI][AI],Heights[RI][(AI+1)%16],FMath::Frac(Angular)),FMath::Lerp(Heights[RI+1][AI],Heights[RI+1][(AI+1)%16],FMath::Frac(Angular)),FMath::Frac(Radial));
            GravityGround.Add(FVector(FMath::Cos(A)*R,FMath::Sin(A)*R,Z));GravityTransforms.Add(FTransform::Identity);
        }
        GravityDebris->AddInstances(GravityTransforms,false,false,false);
        GravityVertices.Reserve(9000);GravityNormals.Reserve(9000);GravityUV.Reserve(9000);GravityColors.Reserve(9000);GravityIndices.Reserve(50000);
    }
    float Ground=0;for(const auto& P:GravityGround)Ground+=P.Z;Ground/=FMath::Max(1,GravityGround.Num());
    auto& V=GravityVertices;auto& N=GravityNormals;auto& UV=GravityUV;auto& C=GravityColors;auto& I=GravityIndices;
    auto Reset=[&](){V.Reset();N.Reset();UV.Reset();C.Reset();I.Reset();};
    auto Upload=[&](int Section)
    {
        if(!Lines->GetProcMeshSection(Section))Lines->CreateMeshSection_LinearColor(Section,V,I,N,UV,C,TArray<FProcMeshTangent>(),false);
        else Lines->UpdateMeshSection_LinearColor(Section,V,N,UV,C,TArray<FProcMeshTangent>(),false);
    };
    // A low leading pressure curl and a softer trailing wake. Keep the road
    // readable from the driving camera; opacity is broken into narrow wisps.
    Reset();const bool ShellTopology=!Lines->GetProcMeshSection(0);
    constexpr int Segments=144,Rows=13;
    for(int Layer=0;Layer<2;++Layer)
    {
        const int Base=V.Num();const float Radius=CRGravity::Front(T-Layer*.055f);
        for(int A=0;A<=Segments;++A)for(int J=0;J<Rows;++J)
        {
            const float Angle=A*2*PI/Segments,U=float(J)/(Rows-1),B=U*PI;
            const float Curl=FMath::Sin(Angle*5+Layer*2-T*7)*18+FMath::Sin(Angle*11+U*5+T*9)*7;
            const float R=Radius+FMath::Cos(B)*FMath::Min(Radius*.55f,80.f+Layer*25.f)+Curl*FMath::Sin(B);
            const float H=Ground+5+FMath::Sin(B)*FMath::Min(Radius*.58f,105-Layer*42.f+12*FMath::Sin(Angle*5+Layer-T*5));
            V.Add(FVector(FMath::Cos(Angle)*R,FMath::Sin(Angle)*R,H));N.Add(FVector(FMath::Cos(Angle)*FMath::Cos(B),FMath::Sin(Angle)*FMath::Cos(B),FMath::Sin(B)));
            const float Wisps=FMath::SmoothStep(-.3f,.8f,FMath::Sin(Angle*9+U*5-T*10)*.6f+FMath::Sin(Angle*17-U*8+T*11)*.4f);
            UV.Add(FVector2D(float(A)/Segments+Layer*.157f,U));C.Add(FLinearColor(1,1,1,Fade*.52f*(1-Layer*.60f)*(.50f+.50f*Wisps)));
            if(ShellTopology&&A&&J){const int K=Base+A*Rows+J;I.Append({K-Rows-1,K-1,K,K-Rows-1,K,K-Rows});}
        }
    }
    Upload(0);
    // Fine silver pressure crests and broad, faint wakes. No jagged lightning,
    // solid disk or uniform luminous torus: these are flowing air filaments.
    Reset();const bool ArcTopology=!Lines->GetProcMeshSection(1);
    for(int Arc=0;Arc<10;++Arc)
    {
        FRandomStream Rand(Arc*713+95);
        const float Begin=Rand.FRandRange(0.f,2*PI)+T*(Arc%2?.45f:-.32f);
        const float Span=Arc==0?2*PI:Rand.FRandRange(.7f,2.2f);
        const float Layer=Arc<3?1.f-Arc*.23f:Rand.FRandRange(.42f,1.02f);
        const float Height=Arc<3?18+Arc*30.f:Rand.FRandRange(30.f,130.f);
        for(int Halo=0;Halo<2;++Halo)
        {
            const int Base=V.Num();const float Width=Halo?1.6f:20.f;
            for(int J=0;J<=96;++J)for(int Edge=0;Edge<3;++Edge)
            {
                const float U=J/96.f,A=Begin+Span*U;
                const float R=CRGravity::Front(T)*Layer+17*FMath::Sin(A*3+Arc+T*3)+9*FMath::Sin(A*7-Arc-T*4);
                const float Z=Ground+Height*FMath::SmoothStep(0.f,.18f,T)+22*FMath::Sin(A*4+Arc+T*3)+8*FMath::Sin(A*9-Arc);
                const FVector Radial(FMath::Cos(A),FMath::Sin(A),0),Across=(Radial*.5f+FVector::UpVector*.86f);
                V.Add(Radial*R+FVector(0,0,Z)+Across*((Edge-1)*Width));N.Add(Radial);UV.Add(FVector2D(U*Span,Edge*.5f));
                const float End=Arc==0?1.f:FMath::Pow(FMath::Max(0.f,FMath::Sin(U*PI)),.7f);
                C.Add(FLinearColor(1.f,.82f,1.f,Fade*End*(Halo?.85f:.20f)*(Arc<3?1.f:.50f)));
                if(ArcTopology&&J&&Edge){const int K=Base+J*3+Edge;I.Append({K-4,K-1,K,K-4,K,K-3});}
            }
        }
    }
    Upload(1);
    // Soft depth-faded dust vortices, distributed around the rising pressure
    // crests. Camera-facing wisps stay volumetric as the observer moves.
    Reset();const bool DustTopology=!Lines->GetProcMeshSection(2);
    FVector Camera=GetActorLocation()+FVector(-1000,-1000,700);FRotator View;
    if(auto* PC=GetWorld()->GetFirstPlayerController())PC->GetPlayerViewPoint(Camera,View);
    const FVector LocalCamera=Camera-GetActorLocation();
    for(int K=0;K<36;++K)
    {
        FRandomStream Rand(K*977+311);const float A=K*2.39996f+T*.42f,R=CRGravity::Front(T)*Rand.FRandRange(.62f,1.07f);
        const float Lift=Rand.FRandRange(12.f,75.f)*FMath::SmoothStep(0.f,.32f,T);
        const FVector P(FMath::Cos(A)*R,FMath::Sin(A)*R,Ground+Lift);
        const FVector Normal=(LocalCamera-P).GetSafeNormal(),Right=FVector::CrossProduct(FVector::UpVector,Normal).GetSafeNormal(),Up=FVector::CrossProduct(Normal,Right);
        const float Size=Rand.FRandRange(45.f,105.f)*(1+T*.4f),Rotation=A+T*2,Co=FMath::Cos(Rotation),Si=FMath::Sin(Rotation);
        const FVector X=Right*Co+Up*Si,Y=-Right*Si+Up*Co;const int Base=V.Num();
        for(int J=0;J<4;++J){const float Xs=J==0||J==3?-1.f:1.f,Ys=J<2?-1.f:1.f;V.Add(P+(X*Xs+Y*Ys)*Size);N.Add(Normal);UV.Add(FVector2D((Xs+1)*.5f,(Ys+1)*.5f));C.Add(FLinearColor(.075f,.070f,.062f,Fade*.22f));}
        if(DustTopology)I.Append({Base,Base+1,Base+2,Base,Base+2,Base+3});
    }
    Upload(2);
    const float MeshSize=GravityDebris->GetStaticMesh()?GravityDebris->GetStaticMesh()->GetBounds().BoxExtent.GetMax()*2:100;
    for(int K=0;K<GravityGround.Num();++K)
    {
        FRandomStream Rand(K*739+119);const FVector Start=GravityGround[K],Dir=Start.GetSafeNormal2D();
        const float Arrival=.04f+FMath::Clamp((Start.Size2D()-24.f)/(CRGravity::Radius-24.f),0.f,1.f)*(CRGravity::Travel-.04f);
        const float LocalTime=FMath::Max(0.f,T-Arrival),Speed=Rand.FRandRange(380.f,540.f),Flight=2*Speed/980.f;
        const float Lift=FMath::Max(0.f,Speed*LocalTime-490.f*LocalTime*LocalTime);
        const float Spread=FMath::Min(LocalTime,Flight)*Rand.FRandRange(45.f,115.f);
        const float Visible=FMath::SmoothStep(0.f,.045f,T-Arrival)*(1-FMath::SmoothStep(Flight+.10f,Flight+.34f,LocalTime));
        const float Scale=Rand.FRandRange(K%4==0?18.f:3.f,K%4==0?38.f:8.f)/FMath::Max(1.f,MeshSize)*Visible;
        GravityTransforms[K]=FTransform(FRotator(K*33+FMath::Min(LocalTime,Flight)*120,K*17+LocalTime*60,K*57),Start+Dir*Spread+FVector(0,0,Lift+Scale*MeshSize*.35f),FVector(Scale,Scale*.76f,Scale*1.13f));
    }
    GravityDebris->BatchUpdateInstancesTransforms(0,GravityTransforms,false,true,true);
}
