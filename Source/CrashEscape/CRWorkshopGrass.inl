#pragma once
#include "CRBowl.h"
#include "CRWorkshopStart.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"

// Local geometry on the completed workshop terrain. Nothing spawns on a
// dedicated server, and repeated setup never creates a second set of tufts.
static void CRWorkshopGrass(ACRBowl* B)
{
    static const FName Tag(TEXT("CR_WorkshopGrass"));
    if(!IsValid(B)||!B->Surface||B->GetNetMode()==NM_DedicatedServer||
        B->FindComponentByTag<UProceduralMeshComponent>(Tag))return;
    const auto* Links=B->Surface->GetProcMeshSection(10);
    const auto* Apron=B->Surface->GetProcMeshSection(11);
    if(!Links||!Apron)return;
    auto* GrassMaterial=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/SurfaceLook/M_Sprig.M_Sprig"));
    auto* ShadeMaterial=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/SurfaceLook/M_SprigContact.M_SprigContact"));
    if(!GrassMaterial||!ShadeMaterial)
    {
        UE_LOG(LogTemp,Warning,TEXT("CR_WORKSHOP_GRASS missing grass or contact material"));
        return;
    }
    struct FPart
    {
        TArray<FVector> P,N;
        TArray<FVector2D> UV;
        TArray<int32> I;
        TArray<FLinearColor> C;
        int32 V(FVector Q,FLinearColor Color)
        {
            N.Add(FVector::UpVector);UV.Add(FVector2D(Q.X*.01,Q.Y*.01));C.Add(Color);return P.Add(Q);
        }
        void Apply(UProceduralMeshComponent* Mesh,int32 Slot,UMaterialInterface* Material)
        {
            Mesh->SetMaterial(Slot,Material);
            Mesh->CreateMeshSection_LinearColor(Slot,P,I,N,UV,C,TArray<FProcMeshTangent>(),false,false);
        }
    };
    // Keep both passes of each tuft together. A sector can be culled without
    // drawing its soft ground contact after the blades disappear.
    constexpr int32 Gates=CRWorkshopStart::Gates;
    struct FSector { FPart Blades,Soft; };
    FSector Sectors[2*Gates];
    FRandomStream R(35834);
    const auto Color=[](int A,int D,int E){return FLinearColor::FromSRGBColor(FColor(A,D,E));};
    constexpr double Tau=2.*UE_DOUBLE_PI;
    const auto Polar=[](double A){return FVector(FMath::Cos(A),FMath::Sin(A),0.);};
    // Keep roots off service aprons, the five lanes and both circular roads.
    const auto IsGrass=[&](FVector Q,double Margin)
    {
        auto Outside=[&](double X,double Y){return FMath::Square(Q.X/X)+FMath::Square(Q.Y/Y)>1.;};
        if(!Outside(8000.+Margin,6000.+Margin)||Outside(10700.-Margin,8700.-Margin))return false;
        for(const auto* S:{Links,Apron})
        {
            const auto& V=S->ProcVertexBuffer;
            for(int K=0;K+3<V.Num();K+=4)
            {
                if(FVector::DistSquared2D(Q,V[K].Position)>FMath::Square(S==Links?7800.:1800.))continue;
                bool Positive=false,Negative=false;
                for(int J=0;J<4;++J)
                {
                    const FVector A=V[K+J].Position,D=V[K+(J+1)%4].Position-A;
                    const double F=D.X*(Q.Y-A.Y)-D.Y*(Q.X-A.X), L=D.Size2D()*Margin;
                    Positive|=F>L;Negative|=F<-L;
                }
                if(!(Positive&&Negative))return false;
            }
        }
        return true;
    };
    int Num=0;
    auto Tuft=[&](int32 Sector,FVector Base,double H,bool Thick)
    {
        if(!IsGrass(Base,H*.95+5.))return;
        ++Num;
        FPart& Blades=Sectors[Sector].Blades;
        FPart& Soft=Sectors[Sector].Soft;
        const double A=R.FRandRange(0.f,float(Tau));
        const int Count=Thick?R.RandRange(6,10):R.RandRange(3,5);
        const double Tint=R.FRand();
        const FLinearColor Root=FMath::Lerp(Color(43,82,28),Color(71,102,24),Tint);
        const FLinearColor Green=FMath::Lerp(Color(78,133,33),Color(153,170,41),Tint);
        const FLinearColor Tip=FMath::Lerp(Color(138,180,51),Color(198,199,66),Tint);
        Base.Z=-.65;
        const FVector Wind=FVector(.11,.06,0.)*H;
        for(int J=0;J<Count;++J)
        {
            const double Phi=A+J*2.39996+R.FRandRange(-.26f,.26f);
            const FVector Aim=Polar(Phi),Edge=Polar(Phi+UE_DOUBLE_PI*.5+R.FRandRange(-.54f,.54f));
            const double L=H*R.FRandRange(.59f,1.18f);
            const bool Heart=J<2;
            const FVector Start=Base+Aim*H*(Heart?.038:R.FRandRange(.085f,.255f));
            const double Bend=L*(Heart?.21:R.FRandRange(.31f,.68f));
            const FVector Top=Start+Aim*Bend+Wind+FVector::UpVector*L*(Heart?1.06:.86);
            const FVector Mid=Start+Aim*(Bend*.29)+Wind*.34+FVector::UpVector*L*(Heart?.57:.47);
            const double W=FMath::Clamp(L*R.FRandRange(.093f,.184f),.86,5.45);
            const double Gain=R.FRandRange(.72f,1.07f);
            const int32 O=Blades.V(Start-Edge*W,Root*Gain);
            Blades.V(Start+Edge*W,Root*(Gain*.92));
            Blades.V(Mid-Edge*W*.76,Green*Gain);
            Blades.V(Mid+Edge*W*.76,Green*(Gain*.78));
            Blades.V(Mid-Aim*W*.26,Green*(Gain*1.14));
            Blades.V(Top,Tip*Gain);
            Blades.I.Append({O,O+2,O+4,O,O+4,O+1,O+1,O+4,O+3,O+2,O+5,O+4,O+4,O+5,O+3});
        }
        const FVector Foot=FVector(Base.X,Base.Y,.45)+Wind*.44;
        const int C=Soft.V(Foot,FLinearColor(.028f,.055f,.006f,Thick?.48f:.33f));
        for(int J=0;J<8;++J)
            Soft.V(Foot+Polar(A+J*Tau/8.)*FVector(1.,.86,0.)*(H*.84+4.),FLinearColor(.035f,.055f,.01f,0.f));
        for(int J=0;J<8;++J)Soft.I.Append({C,C+1+J,C+1+((J+1)%8)});
    };
    for(int I=0;I<Gates;++I)
    {
        const auto T=CRWorkshopStart::Gate(I);
        for(double Side:{-1.,1.})
        {
            // Vary the width of the verge, keeping low blades nearest the tyre line.
            for(int J=0;J<122;++J)
            {
                const double Setback=R.FRandRange(166.f,2580.f);
                const double Rim=979.+241.*(Setback+520.)/3580.;
                const double In=R.FRandRange(32.f,894.f);
                const FVector Hub=T.TransformPosition(FVector(-Setback,Side*(Rim+In),0.));
                const bool Full=R.FRand()<.31&&In>65.;
                const int N=Full?R.RandRange(4,9):R.RandRange(1,4);
                const double H=R.FRandRange(8.f,16.f)*(Full?1.54:1.)*1.19;
                for(int K=0;K<N;++K)
                {
                    const FVector P=Hub+Polar(R.FRand()*Tau)*R.FRandRange(0.f,Full?72.f:40.f);
                    const int Seed=R.GetCurrentSeed();
                    Tuft(I,P,H*(K==0?1.:R.FRandRange(.45f,.97f)),Full||K==0);
                    R.Initialize(Seed);
                }
            }
        }
    }
    for(int J=0;J<1250;++J)
    {
        const double Angle=R.FRand()*Tau;
        const double Off=R.FRandRange(1400.f,2640.f);
        const FVector P=Polar(Angle)*FVector(8000.+Off,6000.+Off,0.);
        const int32 Sector=FMath::Min(Gates-1,int32(Angle*(Gates/Tau)));
        Tuft(Gates+Sector,P,24.,true);
    }
    {
        // Irregular islands of mixed-height growth. Use a second stream for
        // placement so individual blade choices never move the next island.
        FRandomStream Spread(781203);
        auto Unit=[&](){return double(Spread.FRand());};
        constexpr double Scale=1.19;
        for(int I=0;I<Gates;++I)
        {
            const auto Road=CRWorkshopStart::Gate(I);
            for(double Side:{-1.,1.})
            {
                for(int J=0;J<122;++J)
                {
                    const double X=124.+Unit()*2480.;
                    const double Border=979.+241.*(X+520.)/3580.;
                    const double Back=29.+Unit()*856.;
                    const FVector Hub=Road.TransformPosition({-X,Side*(Border+Back),0.});
                    const double Lush=FMath::Clamp(.51+1.12*FMath::PerlinNoise2D(FVector2D(Hub.X*.0025,Hub.Y*.0036)),.03,1.);
                    const double Angle=Road.Rotator().Yaw*UE_DOUBLE_PI/180.+(Unit()-.5)*1.47;
                    const FVector Along=Polar(Angle),Across=Polar(Angle+UE_DOUBLE_PI*.5);
                    const int Count=5+int((14.+Unit()*14.)*Lush);
                    const double Tall=(9.+7.*Unit()+5.*Lush)*Scale;
                    for(int K=0;K<Count;++K)
                    {
                        const double Radius=FMath::Sqrt(Unit());
                        const double Dir=Tau*Unit(),Keep=Unit();
                        const FVector P=Hub+Along*(FMath::Cos(Dir)*Radius*147.)+Across*(FMath::Sin(Dir)*Radius*73.);
                        const double Height=Tall*(.44+Unit()*.73)*(1.13-.27*Radius);
                        const bool Bush=Unit()<.4;
                        if(Keep>.39+.72*Lush)continue;
                        Tuft(I,P,Height,Bush);
                    }
                }
            }
        }
    }
    int32 Parts=0,Triangles=0;
    for(int32 I=0;I<2*Gates;++I)
    {
        auto& Sector=Sectors[I];
        if(Sector.Blades.I.IsEmpty())continue;
        auto* Mesh=NewObject<UProceduralMeshComponent>(B,NAME_None,RF_Transient);
        Mesh->ComponentTags.Add(Tag);
        Mesh->SetupAttachment(B->Surface);
        Mesh->SetMobility(B->Surface->GetMobility());
        Mesh->PrimaryComponentTick.bCanEverTick=false;
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetCastShadow(false);
        // The circular verge sectors are wider than the approach islands.
        Mesh->SetCullDistance(I<Gates?11000.f:14200.f);
        Sector.Blades.Apply(Mesh,0,GrassMaterial);
        Sector.Soft.Apply(Mesh,1,ShadeMaterial);
        Mesh->RegisterComponent();
        ++Parts;
        Triangles+=Sector.Blades.I.Num()/3;
        Sector=FSector{};
    }
    UE_LOG(LogTemp,Display,TEXT("CR_WORKSHOP_GRASS groups=%d tris=%d sections=%d"),Num,Triangles,Parts);
}
