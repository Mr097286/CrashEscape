#include "Materials/MaterialInterface.h"

// Roots are already in the same centimetre frame as the driving surface.
// Only ornamental geometry lives in this batch. The tile split lets the
// renderer discard whole patches behind the camera or beyond the verge.
static void CRInstallDaisies(AActor* Owner,const TArray<FVector>& Roots)
{
    if(!Owner||!Owner->GetRootComponent()||Roots.IsEmpty()||!FApp::CanEverRender())return;
    auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_Surface.M_Surface"));
    if(!Material)
    {
        UE_LOG(LogTemp,Warning,TEXT("Meadow daisies missing M_Surface"));
        return;
    }
    TMap<FIntPoint,TArray<FVector>> Patches;
    for(const FVector& P:Roots)
    {
        const FIntPoint Tile(FMath::FloorToInt32(P.X/4500.),FMath::FloorToInt32(P.Y/4500.));
        Patches.FindOrAdd(Tile).Add(P);
    }

    const FVector Up=FVector::UpVector;
    const auto Radial=[](double A){return FVector(FMath::Cos(A),FMath::Sin(A),0.);};
    for(const auto& Patch:Patches)
    {
        FProcMeshSection Mesh;
        Mesh.bEnableCollision=false;
        Mesh.ProcVertexBuffer.Reserve(184*Patch.Value.Num());
        Mesh.ProcIndexBuffer.Reserve(516*Patch.Value.Num());
        auto Add=[&](FVector P,FVector Normal,uint32 RGB)
        {
            const uint32 K=Mesh.ProcVertexBuffer.Num();
            auto& V=Mesh.ProcVertexBuffer.AddDefaulted_GetRef();
            V.Position=P;
            V.Normal=Normal.GetSafeNormal(1.e-8,Up);
            const FVector Basis=FMath::Abs(V.Normal.Z)<.9?Up:FVector::RightVector;
            V.Tangent=FProcMeshTangent((Basis^V.Normal).GetSafeNormal(),false);
            V.Color=FLinearColor::FromSRGBColor(FColor(uint8(RGB>>16),uint8(RGB>>8),uint8(RGB))).ToFColor(false);
            Mesh.SectionLocalBox+=P;
            return K;
        };
        // Clockwise triangle winding for a given pair of increasing axes.
        auto Quad=[&](uint32 A,uint32 B,uint32 C,uint32 D)
        {
            Mesh.ProcIndexBuffer.Append({A,D,C,A,C,B});
        };
        for(const FVector& Root:Patch.Value)
        {
            FRandomStream Seed(int32(GetTypeHash(Root)&0x7fffffffu));
            const auto Next=[&](){return double(Seed.GetFraction());};
            const double Height=46.+32.*Next(),Radius=5.1+1.32*Next();
            const double Azimuth=UE_DOUBLE_TWO_PI*Next();
            const FVector Lean=Radial(Azimuth);
            const FVector Bow=(Up^Lean)*(6.*Next()-3.);
            const FVector Drift=Lean*(Height*(.046+.217*Next()));
            auto Stalk=[&](double T)
            {
                return Root+Up*(Height*T)+Drift*(T*(1.68-.68*T))+Bow*(4.*T*(1.-T));
            };
            // Tapered stalk and four alternate lanceolate leaves.
            const uint32 Stem=Mesh.ProcVertexBuffer.Num();
            for(int32 I=0;I<5;++I)
            {
                const double T=I==0?-.042:I*.25;
                for(uint32 J=0;J<3;++J)
                {
                    const FVector N=Radial(Azimuth+UE_DOUBLE_TWO_PI*J/3.);
                    const uint32 K=Add(Stalk(T)+N*(.34-.136*T),N,I==0?0x324924:0x709445);
                    const uint32 L=Stem+uint32(I)*3+(J+1)%3;
                    if(I)Quad(K-3,L-3,L,K);
                }
            }
            for(int32 I=0;I<4;++I)
            {
                const FVector Base=Stalk(.16+.152*I+.034*Next());
                const FVector Long=Radial(Azimuth+2.4*I+.41*Next());
                const FVector Side=Up^Long;
                const double Size=(16.-1.6*I)*(.78+.36*Next());
                const FVector Rib=Base+(Long*.55+Up*.44)*Size;
                const FVector Normal=Up-Long*.44;
                const uint32 K=Add(Base,Normal,0x405923);
                Add(Rib-Side*Size*.102,Normal-Side*.42,0x689135);
                Add(Rib+Up*.68,Normal,0x91ac45);
                Add(Rib+Side*Size*.102,Normal+Side*.42,0x628432);
                Add(Base+(Long+Up*(.14+.43*Next()))*Size,Up+Long*.25,0x9cad50);
                Mesh.ProcIndexBuffer.Append({K,K+2,K+1,K,K+3,K+2,K+1,K+2,K+4,K+2,K+3,K+4});
            }

            // Offset the cut of each ray petal and let the outer ends droop
            // independently. The warm bases sit under the florets.
            const double Tilt=.24+.84*Next();
            const FVector Incline=Radial(Azimuth+1.67*Next()-.83);
            const FVector N=Up*FMath::Cos(Tilt)+Incline*FMath::Sin(Tilt);
            const FVector X=Up^Incline,Y=N^X;
            const FVector Head=Stalk(1.);
            const int32 Count=Seed.RandRange(13,17);
            const double Curl=Next()*.24-.19;
            for(int32 J=0;J<Count;++J)
            {
                const double A=UE_DOUBLE_TWO_PI*(J+.16*Next())/Count;
                const FVector D=X*FMath::Cos(A)+Y*FMath::Sin(A),S=N^D;
                const double Length=Radius*(.905+.114*Next());
                const double W=Length*2.39/Count;
                const double Arch=Curl+.13*Next()-.065;
                const FVector Middle=Head+(D*.664+N*(.057+.35*Arch))*Length;
                const FVector End=Head+(D*.95+N*Arch)*Length+S*(W*(.52*Next()-.26));
                const FVector TipNormal=N+D*(.2-Arch);
                const uint32 K=Add(Head+D*(.153*Length),N-D*.27,0xdac27a);
                Add(Middle-S*W,N+S*.218,0xf5f2e3);
                Add(Middle+S*W,N-S*.218,0xfffcf4);
                Add(End-S*(W*.72),TipNormal+S*.16,0xf3f2ed);
                Add(End+S*(W*.72),TipNormal-S*.16,0xfdfdf8);
                Add(End+D*(.061*Length),TipNormal,0xfffdfb);
                Mesh.ProcIndexBuffer.Append({K,K+2,K+1,K+3,K+4,K+5});
                Quad(K+1,K+3,K+4,K+2);
            }
            // A rounded ochre rim, irregular golden florets and a pollen dome.
            constexpr uint32 Segments=12;
            const uint32 Calyx=Add(Stalk(1.-.19*Radius/Height),-N,0x557227);
            const uint32 Top=Add(Head+N*(Radius*.231),N,0xffdb3d);
            for(uint32 I=0;I<Segments;++I)
            {
                const double A=UE_DOUBLE_TWO_PI*I/Segments;
                const FVector D=X*FMath::Cos(A)+Y*FMath::Sin(A);
                const uint32 K=Add(Head+(N*.154+D*.204)*Radius,N+D*.68,
                    (I%3)==0?0xf9a914:0xffc113);
                Add(Head+(N*.019+D*.31)*Radius,D+N*.4,0xc5780a);
                const uint32 L=Top+1+2*((I+1)%Segments);
                Mesh.ProcIndexBuffer.Append({Top,L,K,Calyx,K+1,L+1});
                Quad(K,K+1,L+1,L);
            }
        }
        auto* Part=NewObject<UProceduralMeshComponent>(Owner,NAME_None,RF_Transient);
        Part->SetMobility(Owner->GetRootComponent()->Mobility);
        Part->SetupAttachment(Owner->GetRootComponent());
        Part->SetCollisionProfileName(TEXT("NoCollision"));
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false);
        Part->SetCastShadow(false);
        Part->SetReceivesDecals(false);
        Part->bAffectDistanceFieldLighting=false;
        Part->bAffectDynamicIndirectLighting=false;
        // Keep every head within 45 m, even on the edge of a wide tile.
        Part->SetCullDistance(4500.f+float(Mesh.SectionLocalBox.GetExtent().Size()));
        Part->SetMaterial(0,Material);
        Part->SetProcMeshSection(0,Mesh);
        Part->RegisterComponent();
    }
    UE_LOG(LogTemp,Display,TEXT("Meadow daisies: %d heads in %d patches"),Roots.Num(),Patches.Num());
}
