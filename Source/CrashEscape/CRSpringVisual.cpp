#include "CRCombatAbilities.h"
#include "ProceduralMeshComponent.h"
void ACRCombatEffect::BuildSpringCoils(float Lift)
{
    auto& V=GravityVertices;auto& N=GravityNormals;auto& Indices=GravityIndices;auto& UV=GravityUV;
    V.Reset();N.Reset();Indices.Reset();UV.Reset();const bool First=!Lines->GetProcMeshSection(0);
    constexpr int Steps=96,Sides=10;int Coil=0;
    for(int X:{-1,1})for(int Y:{-1,1})
    {
        const int Base=V.Num();
        for(int I=0;I<=Steps;++I)
        {
            const float U=float(I)/Steps,A=U*8*PI;
            const FVector P(X*83+FMath::Cos(A)*19,Y*73+FMath::Sin(A)*19,9+U*(10+Lift));
            const FVector Tangent(-FMath::Sin(A)*19*8*PI,FMath::Cos(A)*19*8*PI,10+Lift);
            const FVector Radial(FMath::Cos(A),FMath::Sin(A),0),B=FVector::CrossProduct(Tangent.GetSafeNormal(),Radial).GetSafeNormal();
            for(int J=0;J<Sides;++J)
            {
                const float Angle=J*2*PI/Sides;const FVector Normal=Radial*FMath::Cos(Angle)+B*FMath::Sin(Angle);
                V.Add(P+Normal*2.6);N.Add(Normal);UV.Add(FVector2D(U,J/float(Sides)));
                if(First&&I){const int K=Base+I*Sides+J,Next=Base+I*Sides+(J+1)%Sides;Indices.Append({K-Sides,K,Next, K-Sides,Next,Next-Sides});}
            }
        }
        ++Coil;
    }
    // Rebuild the centreline rather than stretching the steel wire vertically.
    if(!Lines->GetProcMeshSection(0))Lines->CreateMeshSection_LinearColor(0,V,Indices,N,UV,TArray<FLinearColor>(),TArray<FProcMeshTangent>(),false);
    else Lines->UpdateMeshSection_LinearColor(0,V,N,UV,TArray<FLinearColor>(),TArray<FProcMeshTangent>(),false);
}
