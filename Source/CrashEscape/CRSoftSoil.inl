#pragma once
#include "CRSoftFloor.h"
// Shallow, continuous soil relief. The cover and the bed share the very
// same world-space material and tangent field, even at their intersection.
static void CRWorkshopSoil(ACRBowl* B)
{
    TArray<FVector> P,N;
    TArray<FVector2D> UV;
    TArray<int32> I;
    const auto Soft=[](double A,double B,double V){return FMath::SmoothStep(A,B,V);};
    const auto Noise=[](double X,double Y,double Scale){return double(FMath::PerlinNoise2D(FVector2D((X+127.1)/Scale,(Y+16.9)/Scale)));};
    // Retain only vertices used by the raised areas, grouped into separate beds.
    const auto Bed=[&](double X,double Y,double HalfX,double HalfY,double Cell,FVector2D Pivot,double Radius,double Ecc,FVector2D Wet,FVector2D Drift)
    {
        const int W=FMath::CeilToInt(HalfX*2./Cell)+1,H=FMath::CeilToInt(HalfY*2./Cell)+1;
        const int Base=0;
        P.Reset();N.Reset();UV.Reset();I.Reset();
        FRandomStream R(45153);
        const FVector2D Axis=Drift.GetSafeNormal(),Across(-Axis.Y,Axis.X);
        struct FDrop{FVector2D At;double Wide,H;};
        TArray<FDrop> Clods;
        for(int J=0;J<29;++J){
            FVector2D At=Wet+Axis*R.FRandRange(-129.f,129.f)+Across*R.FRandRange(-58.f,58.f);
            const double Width=R.FRandRange(4.f,17.f);
            Clods.Add({At,Width,Width*R.FRandRange(.095f,.27f)});
        }
        for(int V=0;V<H;++V)
        for(int U=0;U<W;++U)
        {
            const double A=X-HalfX+U*Cell,C=Y-HalfY+V*Cell;
            FVector2D Site(A,C);
            const auto D=Site-Pivot;
            const double Dist=FMath::Abs(FMath::Sqrt(D.X*D.X+D.Y*D.Y*Ecc*Ecc)-Radius)-84.;
            const double Z1=Noise(A,C,41.),Z2=Noise(A,C,14.),Z3=Noise(A,C,6.1);
            const double Side=FMath::Abs(Dist+Z1*4.4+Z2*1.14);
            const double Gap=Soft(-.49,.37,Noise(A-37.,C+312.,83.)+.24*Z2);
            const double Lip=FMath::Exp(-FMath::Square((Side-16.-4.*Z2)/(7.7+Z1*3.1)));
            const double Sta=FMath::Exp(-FMath::Square((Side-24.)/24.));
            const double Floor=CRSoftFloor::Z(A,C);
            const double Track=(1.9*Lip+.85*Sta)*(.16+.96*Gap)*(1.+Z2*.54+.24*Z3);
            const auto From=Site-Wet;
            const double Spot=FMath::Square((From|Axis)/119.)+FMath::Square((From|Across)/52.);
            const double Clay=(1.-Soft(.14,1.58,Spot-.42*Z1-.15*Z2))*FMath::Max(.16,1.38+1.32*Z1+.95*Z2+.29*Z3);
            double At=0.;
            if(Spot<5.)for(const FDrop& Lump:Clods){
                const double Q=(Lump.At-Site).SizeSquared()/(Lump.Wide*Lump.Wide);
                if(Q<1.)At+=Lump.H*FMath::Square(1.-Q);
            }
            const double Envelope=Soft(0.,23.,FMath::Min(FMath::Min(U,W-U-1),FMath::Min(V,H-V-1))*Cell);
            const double Inner=1.-FMath::Sqrt(FMath::Square(A/6760.)+FMath::Square(C/5070.));
            double Z=FMath::Min(6.7,At+.9*Clay+Track)*Envelope*Soft(0.,.014,Inner);
            const double Height=Floor+Z-.20;
            P.Add(FVector(A,C,Height));N.Add(FVector::UpVector);UV.Add(Site/1200.);
        }
        for(int V=0;V<H;++V)
        for(int U=0;U<W;++U)
        {
            const int Q=Base+V*W+U;
            if(U>0&&V>0&&U<W-1&&V<H-1){
                const double DX=P[Q-1].Z-P[Q+1].Z,DY=P[Q-W].Z-P[Q+W].Z;
                N[Q]=FVector(.85*DX,.85*DY,2.*Cell).GetSafeNormal();
            }
            if(U==W-1||V==H-1)continue;
            const auto Visible=[&](int K){return P[K].Z>CRSoftFloor::Z(P[K].X,P[K].Y)-.15;};
            if(Visible(Q)||Visible(Q+1)||Visible(Q+W)||Visible(Q+W+1))
                I.Append({Q,Q+W,Q+1,Q+W,Q+W+1,Q+1});
        }
        if(I.IsEmpty())return;
        TArray<int32> Remap;Remap.Init(INDEX_NONE,P.Num());
        for(int32 Id:I)Remap[Id]=0;
        int32 Used=0;
        for(int32 J=0;J<Remap.Num();++J)if(Remap[J]!=INDEX_NONE)
        {
            P[Used]=P[J];N[Used]=N[J];UV[Used]=UV[J];Remap[J]=Used++;
        }
        for(int32& Id:I)Id=Remap[Id];
        P.SetNum(Used);N.SetNum(Used);UV.SetNum(Used);
        auto* M=NewObject<UProceduralMeshComponent>(B);
        M->SetupAttachment(B->Surface.Get());
        M->ComponentTags.Add(TEXT("CR_WorkshopCover"));
        M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        M->SetGenerateOverlapEvents(false);M->SetCanEverAffectNavigation(false);M->SetCastShadow(false);
        M->SetMaterial(0,B->Surface->GetMaterial(0));
        M->CreateMeshSection_LinearColor(0,P,I,N,UV,TArray<FLinearColor>(),TArray<FProcMeshTangent>(),false,false);
        M->SetCullDistance(7400.f);
        M->RegisterComponent();
    };
    Bed(-3130,-596,271,476,2.,{-1800.,-805.},1350.,1.,{-3174.,-470.},{.30,.954});
    Bed(-6294,-1230,331,544,2.4,{-17.,-78.},6490.,1.33,{-6336.,-1273.},{-.37,.929});
    Bed(-1680,-1393,519,265,2.4,{-1610.,-4310.},3000.,1.,{-1690.,-1434.},{1.,.08});

}
