#include "CRRaceTyreRail.inl"
// Cross-section of the service gutter and rumble kerb. Reuses deck stations
// so the joints line up even across the loop seam and on banked approaches.
namespace CRKerb
{
static void Build(AActor* Owner,const FCRTrack& T,int32 Rows,double Radius)
{
    auto* Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CourseSteel.M_CourseSteel"));
    if(!Mat)return;
    CRRaceTyreRail::Install(Owner,T,Mat);
    auto* Slab=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CourseConcrete.M_CourseConcrete"));
    const double L=T.Length(),Step=L/Rows;
    const FVector Z=FVector::UpVector;
    const FColor Sand(135,130,111),White(185,180,156),Rust(142,27,19),Ink(11,17,26),Silver(81,99,115);
    const FColor Paint=Rust;
    // The paint is broken into long solid slabs. Slot detail is restricted to
    // service grates. No extra physics sections or one-component-per-bolt work.
    constexpr int32 Sector=192;
    for(int32 Begin=0;Begin<Rows;Begin+=Sector)
    {
        FProcMeshSection S;
        S.bEnableCollision=false;
        for(int32 Side:{-1,1})for(int32 I=Begin;I<FMath::Min(Rows,Begin+Sector);++I)
        {
            const double U=(I+.5)/Rows;
            if(CRTrackFork::Opening(T.Polar,T.River,U,L)==Side)continue;
            const FVector O=T.Point(I*Step),N=T.Point((I+1)*Step);
            const FVector R=(T.Point(I*Step,Side*100.)-O).GetSafeNormal2D();
            const FVector Q=(T.Point((I+1)*Step,Side*100.)-N).GetSafeNormal2D();
            auto P=[&](double Offset,double H,double Alpha){
                return FMath::Lerp(O+R*(Radius-Offset),N+Q*(Radius-Offset),Alpha)+Z*H;
            };
            auto Skin=[&](double X,double H,double Y,double K,FColor C,double From=0.,double To=1.){
                const FVector V0=P(X,H,From),V1=P(Y,K,From),V2=P(Y,K,To),V3=P(X,H,To);
                const FVector Normal=(((V1-V0)^(V3-V0))*double(Side)).GetSafeNormal();
                uint32 Base=S.ProcVertexBuffer.Num();
                for(const FVector& V:{V0,V1,V2,V3}){
                    auto& B=S.ProcVertexBuffer.AddDefaulted_GetRef();B.Position=V;B.Normal=Normal;
                    B.Tangent=FProcMeshTangent((V3-V0).GetSafeNormal(),false);B.Color=C;
                    S.SectionLocalBox+=V;
                }
                if(Side>0)S.ProcIndexBuffer.Append({Base,Base+2,Base+1,Base,Base+3,Base+2});
                else S.ProcIndexBuffer.Append({Base,Base+1,Base+2,Base,Base+2,Base+3});
            };
            const bool Drain=T.Polar||I%13<5;
            const FColor Edge=(I/2)%2==0?Paint:White;
            // The harbour uses wide 0.53 m modules and an exposed slot
            // drain, with deck, chamfer, and border paint on separate bands.
            const double In=T.Polar?96.:78.;
            Skin(23.,4.1,39.,4.1,Drain?Ink:Silver);
            if(Drain){
                for(int32 J=0;J<6;++J)Skin(24.,4.5,38.,4.5,Silver,J/6.,(J+.35)/6.);
            }
            Skin(39.,4.1,43.,5.4,(I%4)?Sand:Silver);
            Skin(43.,5.4,48.,7.,Edge);
            Skin(48.,7.,In-7.,7.,Edge);
            Skin(In-7.,7.,In-3.,5.,Edge);
            Skin(In-3.,5.,In,.42,Edge);
            if(I%2==0){
                Skin(42.,7.17,In-5.,7.17,Ink,0.,T.Polar?.043:.024);
                Skin(46.,7.22,In-6.,7.22,Sand,T.Polar?.043:.024,T.Polar?.06:.036);
            }
            if(T.Polar)Skin(39.,7.05,43.,7.05,Ink);
        }
        if(S.ProcIndexBuffer.IsEmpty())continue;
        auto* M=NewObject<UProceduralMeshComponent>(Owner,NAME_None,RF_Transient);
        M->SetupAttachment(Owner->GetRootComponent());M->SetMobility(Owner->GetRootComponent()->Mobility);
        M->SetCanEverAffectNavigation(false);M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        M->SetGenerateOverlapEvents(false);M->SetCastShadow(false);M->SetReceivesDecals(false);
        M->SetMaterial(0,Slab?Slab:Mat);M->SetProcMeshSection(0,S);M->SetCullDistance(18500.f);M->RegisterComponent();
    }
}
}
