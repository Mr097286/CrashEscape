#pragma once
#include "CRGame.h"
namespace CRAbilityIcons
{
// UV.x follows the ribbon; UV.y spans its soft edges. Shared by world and HUD.
inline void Build(ECRPickupKind Kind,TArray<FVector>& Vertices,TArray<int32>& Triangles,TArray<FVector2D>* UV=nullptr)
{
    Vertices.Reset();Triangles.Reset();if(UV)UV->Reset();int32 Stroke=0;
    auto Ribbon=[&](std::initializer_list<FVector2D> Input,float Width=7.f,bool Closed=false)
    {
        TArray<FVector2D> P;for(auto V:Input)P.Add(V);const int32 Count=P.Num();if(Count<2)return;
        auto At=[&](int32 I){return P[Closed?(I+Count)%Count:FMath::Clamp(I,0,Count-1)];};
        TArray<FVector2D> Curve;const int32 Steps=(Closed?Count:Count-1)*8;
        for(int32 I=0;I<=Steps;++I)
        {
            const int32 S=FMath::Min(I/8,(Closed?Count:Count-1)-1);const float T=(I-S*8)/8.f;
            const FVector2D A=At(S),B=At(S+1),M=(B-At(S-1))*.38,N=(At(S+2)-A)*.38;
            Curve.Add((2*T*T*T-3*T*T+1)*A+(T*T*T-2*T*T+T)*M+(-2*T*T*T+3*T*T)*B+(T*T*T-T*T)*N);
        }
        const int32 Base=Vertices.Num();float Distance=0;
        for(int32 I=0;I<Curve.Num();++I)
        {
            if(I)Distance+=FVector2D::Distance(Curve[I],Curve[I-1]);
            const FVector2D Tangent=(Curve[I==Steps?(Closed?1:Steps):I+1]-Curve[I==0?(Closed?Steps-1:0):I-1]).GetSafeNormal();
            const FVector2D Side(-Tangent.Y,Tangent.X);
            const float End=Closed?1.f:FMath::Lerp(.14f,1.f,FMath::SmoothStep(0.f,.16f,FMath::Min(float(I)/Steps,1.f-float(I)/Steps)));
            for(float Across:{-1.f,-.65f,0.f,.65f,1.f})
            {
                const FVector2D V=Curve[I]+Side*(Width*.5f*Across*End);Vertices.Add(FVector(0,V.X,V.Y));
                if(UV)UV->Add(FVector2D(Distance/95.f+Stroke*.27f,Across*.5f+.5f));
            }
            if(I)for(int32 Lane=0;Lane<4;++Lane)
            {
                const int32 A=Base+(I-1)*5+Lane,B=Base+I*5+Lane;
                auto Triangle=[&](int32 X,int32 Y,int32 Z)
                {
                    // A taper can converge at a tight bend. Omit sub-pixel slivers.
                    if(FVector::CrossProduct(Vertices[Y]-Vertices[X],Vertices[Z]-Vertices[X]).SizeSquared()>KINDA_SMALL_NUMBER)Triangles.Append({X,Y,Z});
                };
                Triangle(A,B+1,B);Triangle(A,A+1,B+1);
            }
        }
        ++Stroke;
    };
    auto Ring=[&](float X,float Y,float RX,float RY,float Width=6.f)
    {Ribbon({{X+RX,Y},{X+RX*.707,Y+RY*.707},{X,Y+RY},{X-RX*.707,Y+RY*.707},{X-RX,Y},{X-RX*.707,Y-RY*.707},{X,Y-RY},{X+RX*.707,Y-RY*.707}},Width,true);};
    switch(Kind)
    {
    case ECRPickupKind::Ram:
    {
        // A filled rhino profile shared by the pickup and the HUD.
        auto Polygon=[&](std::initializer_list<FVector2D> In)
        {
            TArray<FVector2D> P;for(auto A:In)P.Add(A);
            float Area=0;for(int I=0;I<P.Num();++I)Area+=FVector2D::CrossProduct(P[I],P[(I+1)%P.Num()]);
            const float Sign=Area>0?1.f:-1.f;const int Base=Vertices.Num();TArray<int> Left;
            for(int I=0;I<P.Num();++I){Vertices.Add(FVector(0,-P[I].X,P[I].Y));if(UV)UV->Add(FVector2D((P[I].X+40)/80,(P[I].Y+35)/70));Left.Add(I);}
            while(Left.Num()>2)
            {
                bool Found=false;
                for(int I=0;I<Left.Num();++I)
                {
                    int A=Left[(I+Left.Num()-1)%Left.Num()],B=Left[I],C=Left[(I+1)%Left.Num()];
                    auto Cross=[&](int X,int Y,int Z){return FVector2D::CrossProduct(P[Y]-P[X],P[Z]-P[X])*Sign;};
                    if(Cross(A,B,C)<=.001)continue;bool Inside=false;
                    for(int J:Left)if(J!=A&&J!=B&&J!=C&&Cross(A,B,J)>=0&&Cross(B,C,J)>=0&&Cross(C,A,J)>=0){Inside=true;break;}
                    if(Inside)continue;Triangles.Append({Base+A,Base+B,Base+C});Left.RemoveAt(I);Found=true;break;
                }
                if(!Found)break;
            }
        };
        Polygon({{-33,-25},{-33,6},{-20,29},{-6,22},{-1,12},{12,3},{18,4},{22,-12},{28,-19},{20,-30},{7,-28},{-10,-16},{-16,-30},{-21,-13},{-25,-22}});
        Polygon({{-11,21},{-1,32},{2,34},{0,14}});
        Polygon({{10,-10},{20,-5},{29,6},{35,27},{38,31},{38,13},{33,-7},{25,-22},{16,-22}});
        Polygon({{4,-2},{10,12},{13,14},{13,-9}});
        break;
    }
    case ECRPickupKind::Boost:
        Ribbon({{-27,-26},{-6,0},{-27,26}},10);Ribbon({{-3,-26},{18,0},{-3,26}},10);break;
    case ECRPickupKind::Shield:
        Ribbon({{0,29},{24,19},{20,-7},{11,-23},{0,-32},{-11,-23},{-20,-7},{-24,19}},8,true);break;
    case ECRPickupKind::Banana:
        Ribbon({{-24,24},{-24,-3},{-9,-24},{13,-25},{28,-12},{30,8},{19,-6},{0,-8},{-15,5}},8);break;
    case ECRPickupKind::Rocket:
        Ribbon({{-8,-18},{-10,9},{0,32},{10,9},{8,-18}},8);Ribbon({{-10,0},{-23,-22},{-8,-17}},6);Ribbon({{10,0},{23,-22},{8,-17}},6);Ribbon({{0,-19},{-2,-28},{0,-34}},6);break;
    case ECRPickupKind::PassBomb:
        Ribbon({{19,18},{14,29},{0,32},{-15,27},{-20,16},{-15,6},{-3,-2},{0,-12}},10);
        Ring(0,-28,3,3,6);break;
    case ECRPickupKind::Mine:
        Ring(0,-10,27,13,7);Ribbon({{-21,-3},{-14,13},{0,18},{14,13},{21,-3}},7);Ribbon({{0,18},{0,28}},6);Ribbon({{-19,12},{-25,23}},5);Ribbon({{19,12},{25,23}},5);break;
    case ECRPickupKind::Repair:
        Ribbon({{-7,30},{-16,18},{-10,4},{5,2},{18,12},{19,27}},7);Ribbon({{-2,3},{-18,-17},{-22,-27},{-13,-30},{9,-3}},8);break;
    case ECRPickupKind::PhaseEcho:
        Ribbon({{-31,-19},{-31,10},{-24,24},{-13,24}},5);
        Ribbon({{-17,-24},{-17,9},{-10,23},{1,23}},6);
        Ribbon({{-3,-25},{-3,9},{5,26},{22,26},{31,9},{31,-25}},7,true);
        Ribbon({{0,5},{28,5}},4);break;
    case ECRPickupKind::Tomato:
    {
        // A squat lobed fruit with a pointed calyx, curved stem and highlight.
        // The world silhouette is solid. HUD colours share the same UVs.
        constexpr int32 Sides=36;
        Vertices.Add(FVector(0,7,3));
        if(UV)UV->Add(FVector2D(.59,.5));
        for(int32 I=0;I<Sides;++I)
        {
            const float A=I*(2.f*PI/Sides);
            const float X=FMath::Cos(A),Z=FMath::Sin(A);
            Vertices.Add(FVector(0,31*X*(1+.07f*Z),-6+Z*(24-3*FMath::Cos(4*A))));
            if(UV)UV->Add(FVector2D(.18+.16*Z,.5));
            Triangles.Append({0,1+I,1+(I+1)%Sides});
        }
        const int32 Leaf=Vertices.Num();
        const FVector2D Calyx[]={{0,15},{-24,24},{-6,21},{-2,28},{5,20},{24,23},
                                {11,15},{16,7},{3,11},{-2,3},{-6,12},{-19,9},{-12,16}};
        for(auto P:Calyx)
        {
            Vertices.Add(FVector(0,P.X,P.Y));
            if(UV)UV->Add(FVector2D(.8,.5));
        }
        for(int32 I=1;I<UE_ARRAY_COUNT(Calyx);++I)
            Triangles.Append({Leaf,Leaf+(I==UE_ARRAY_COUNT(Calyx)-1?1:I+1),Leaf+I});
        int32 First=Vertices.Num();
        Ribbon({{1,15},{0,26},{-10,32}},7);
        if(UV)for(int32 I=First;I<Vertices.Num();++I)(*UV)[I].X=.8;
        First=Vertices.Num();
        Ribbon({{22,-10},{21,0},{15,5}},5);
        if(UV)for(int32 I=First;I<Vertices.Num();++I)(*UV)[I].X=1.;
        break;
    }
    case ECRPickupKind::MirageDecoys:
    {
        // Front-facing cars with open windshields and distinct wheel silhouettes.
        const FVector2D CarOutline[]={
            {-17,-7},{17,-7},{16,0},{12,2},{9,9},{-9,9},{-12,2},{-16,0},
            {-7,5},{7,5},{9,0},{-9,0},
            {-13,-12},{-8,-12},{-8,-7},{-13,-7},
            {8,-12},{13,-12},{13,-7},{8,-7}
        };
        const int32 CarTriangles[]={
            0,1,2, 0,2,10, 0,10,11, 0,11,7,
            7,11,6, 6,11,8, 6,8,5,
            2,3,10, 3,9,10, 3,4,9,
            8,9,4, 8,4,5,
            12,13,14, 12,14,15, 16,17,18, 16,18,19
        };
        auto Car=[&](float X,float Y,float Scale)
        {
            const int32 Base=Vertices.Num();
            for(const FVector2D& Point:CarOutline)
            {
                Vertices.Add(FVector(0,X+Point.X*Scale,Y+Point.Y*Scale));
                if(UV)UV->Add(FVector2D((Point.X+17)/34,.5));
            }
            for(int32 Index:CarTriangles)Triangles.Add(Base+Index);
        };
        Car(0,15,1.08f);
        Car(-20,-12,.91f);
        Car(20,-12,.91f);
        break;
    }
    case ECRPickupKind::Teleport:
        Ring(0,0,19,29,6);Ribbon({{-26,-20},{-34,-1},{-25,18}},5);Ribbon({{26,20},{34,1},{25,-18}},5);break;
    case ECRPickupKind::Oil:
    {
        // Filled oil drop: radial UVs carry the hot amber rim in world and HUD.
        constexpr int Sides=64;Vertices.Add(FVector(0,0,-8));if(UV)UV->Add(FVector2D(0,0));
        for(float R:{.50f,.82f,.94f,1.f})for(int J=0;J<=Sides;++J)
        {
            const float A=J*2*PI/Sides;const FVector Edge(0,FMath::Sin(A)*(1-FMath::Cos(A))*16,32*FMath::Cos(A));
            Vertices.Add(FMath::Lerp(FVector(0,0,-8),Edge,R));if(UV)UV->Add(FVector2D(float(J)/Sides,R));
        }
        for(int J=0;J<Sides;++J)Triangles.Append({0,1+J,2+J});
        for(int Band=1;Band<4;++Band)for(int J=0;J<Sides;++J){const int A=1+(Band-1)*(Sides+1)+J,B=A+Sides+1;Triangles.Append({A,B,A+1,A+1,B,B+1});}
        break;
    }
    case ECRPickupKind::MonkeyAttack:
        Ribbon({{-17,13},{-30,13},{-31,0},{-19,-6}},6);Ribbon({{17,13},{30,13},{31,0},{19,-6}},6);Ribbon({{0,23},{-16,17},{-18,-12},{0,-29},{18,-12},{16,17}},7,true);Ribbon({{-11,3},{-5,6},{0,0},{5,6},{11,3}},5);Ribbon({{-7,-14},{0,-18},{7,-14}},4);break;
    case ECRPickupKind::Jump:
        Ribbon({{0,-23},{0,28}},8);Ribbon({{-23,7},{0,29},{23,7}},8);Ribbon({{-25,-31},{0,-28},{25,-31}},5);break;
    case ECRPickupKind::Magnet:
        Ribbon({{-23,27},{-23,-9},{-15,-27},{0,-31},{15,-27},{23,-9},{23,27}},10);Ribbon({{-28,16},{-18,16}},3);Ribbon({{18,16},{28,16}},3);break;
    case ECRPickupKind::EMP:
    {
        // Filled six-point lightning silhouette shared by the orb and HUD.
        const int Base=Vertices.Num();
        for(FVector2D P:{FVector2D(12,34),FVector2D(-24,-4),FVector2D(-4,-4),FVector2D(-12,-34),FVector2D(24,7),FVector2D(4,7)})
        {Vertices.Add(FVector(0,P.X,P.Y));if(UV)UV->Add(FVector2D((P.X+24)/48,.5f));}
        for(int Index:{0,1,2,0,2,5,2,3,4,2,4,5})Triangles.Add(Base+Index);
        break;
    }
    case ECRPickupKind::Shockwave:
        Ring(0,-10,21,21,5);Ring(0,-10,9,9,5);Ribbon({{-12,18},{0,26},{12,18}},5);Ribbon({{-10,29},{0,36},{10,29}},4);break;
    case ECRPickupKind::SpringTrap:
        Ribbon({{-24,-31},{24,-31}},6);Ribbon({{-21,28},{21,28}},6);Ribbon({{14,-24},{-17,-15},{17,-3},{-17,10},{14,23}},7);break;
    case ECRPickupKind::Smoke:
        Ribbon({{-22,-15},{-31,-3},{-23,11},{-9,12},{0,29},{17,26},{23,11},{33,1},{24,-15},{-22,-15}},7);Ribbon({{-20,-27},{0,-24},{23,-27}},5);break;
    default:break;
    }
}
}
