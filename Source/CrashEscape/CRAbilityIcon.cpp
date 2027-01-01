#include "CRAbilityIcon.h"

namespace CRPosterOrb
{
    // Canvas units match orbRenderer and orb-guide.js. The world pickup mesh
    // faces a camera in +X, but a HUD path already has screen-space handedness.
    constexpr float Radius=57.5f;
    using FPath=TArray<FVector2f>;
    FLinearColor ColorForOrb(uint32 RGB,float Alpha=1.f)
    {
        auto C=FLinearColor::FromSRGBColor(FColor(uint8(RGB>>16),uint8(RGB>>8),uint8(RGB)));
        C.A=Alpha;
        return C;
    }

    struct FMark
    {
        TArray<FPath> Paths;
        TArray<FVector2f> Solid;
        TArray<int32> Indices;
        float Width=0;
        FMark& Move(float X,float Y){Paths.AddDefaulted_GetRef().Emplace(X,Y);return *this;}
        FMark& Line(float X,float Y){Paths.Last().Emplace(X,Y);return *this;}
        FMark& Close()
        {
            FPath& P=Paths.Last();
            if(!P.Last().Equals(P[0],.001f)){const auto First=P[0];P.Add(First);}
            return *this;
        }
        FMark& Quad(float X,float Y,float X1,float Y1)
        {
            const FVector2f Start=Paths.Last().Last();
            for(int32 I=1;I<=8;I++)
            {
                const float T=I/8.f,S=1.f-T;
                Paths.Last().Add(Start*(S*S)+FVector2f(X,Y)*(2.f*S*T)+FVector2f(X1,Y1)*(T*T));
            }
            return *this;
        }
        FMark& Cubic(float X,float Y,float A,float B,float X1,float Y1)
        {
            const FVector2f Start=Paths.Last().Last();
            for(int32 I=1;I<=12;I++)
            {
                const float T=I/12.f,S=1.f-T;
                Paths.Last().Add(Start*(S*S*S)+FVector2f(X,Y)*(3.f*S*S*T)+FVector2f(A,B)*(3.f*S*T*T)+FVector2f(X1,Y1)*(T*T*T));
            }
            return *this;
        }
        FMark& Arc(float W,float H,float X,float Y,bool Reverse=false)
        {
            const FVector2f End(X,Y),Start=Paths.Last().Last(),Mid=(Start+End)*.5f;
            const float Angle=FMath::Atan2(Start.Y-Mid.Y,Start.X-Mid.X);
            for(int32 I=1;I<16;I++)
            {
                const float A=Angle+(Reverse?-1.f:1.f)*PI*(I/16.f);
                Paths.Last().Add(Mid+FVector2f(W*FMath::Cos(A),H*FMath::Sin(A)));
            }
            Paths.Last().Add(End);
            return *this;
        }
        void FillFrom(FVector2f Centre)
        {
            Solid.Add(Centre);
            Solid.Append(Paths.Last());
            for(int32 I=1;I+1<Solid.Num();I++)Indices.Append({0,I,I+1});
        }
    };

    FMark BuildMark(ECRPickupKind Kind)
    {
        FMark G;
        switch(Kind)
        {
            case ECRPickupKind::Boost:
                G.Width=10;
                G.Move(-23,26).Line(-2,0).Line(-23,-26);
                G.Move(1,26).Line(22,0).Line(1,-26);
                break;
            case ECRPickupKind::Shield:
                G.Width=8;
                G.Move(0,-29).Line(24,-19).Line(20,7).Line(11,23).Line(0,32).Line(-11,23).Line(-20,7).Line(-24,-19).Close();
                break;
            case ECRPickupKind::Banana:
                G.Width=7;
                G.Move(-25,-24).Quad(-30,6,-14,20).Quad(-2,30,18,21).Quad(30,15,30,-9).Quad(15,12,0,7).Quad(-16,0,-25,-24).Close();
                break;
            case ECRPickupKind::Rocket:
                G.Width=6;
                G.Move(-8,18).Line(-10,-9).Quad(-6,-26,0,-32).Quad(6,-26,10,-9).Line(8,18).Close();
                G.Move(-10,0).Line(-23,22).Line(-8,17);
                G.Move(10,0).Line(23,22).Line(8,17);
                G.Move(0,22).Line(0,33);
                break;
            case ECRPickupKind::Mine:
                G.Width=6;
                G.Move(-27,10).Arc(27,13,27,10).Arc(27,13,-27,10).Close();
                G.Move(-21,3).Quad(0,-37,21,3);
                G.Move(0,-16).Line(0,-29);
                G.Move(-18,-10).Line(-26,-23);
                G.Move(18,-10).Line(26,-23);
                break;
            case ECRPickupKind::Jump:
                G.Width=7;
                G.Move(0,19).Line(0,-28);
                G.Move(-23,-7).Line(0,-29).Line(23,-7);
                G.Move(-25,31).Line(25,31);
                break;
            case ECRPickupKind::Magnet:
                G.Width=9;
                G.Move(-23,-27).Line(-23,9).Quad(-23,31,0,31).Quad(23,31,23,9).Line(23,-27);
                G.Move(-28,-16).Line(-18,-16);
                G.Move(18,-16).Line(28,-16);
                break;
            case ECRPickupKind::Shockwave:
                G.Width=5;
                G.Move(0,-11).Arc(21,21,0,31).Arc(21,21,0,-11).Close();
                G.Move(0,1).Arc(9,9,0,19).Arc(9,9,0,1).Close();
                G.Move(-12,-18).Line(0,-26).Line(12,-18);
                G.Move(-10,-29).Line(0,-36).Line(10,-29);
                break;
            case ECRPickupKind::SpringTrap:
                G.Width=6;
                G.Move(-24,31).Line(24,31);
                G.Move(-21,-28).Line(21,-28);
                G.Move(14,24).Line(-17,15).Line(17,3).Line(-17,-10).Line(14,-23);
                break;
            case ECRPickupKind::Smoke:
                G.Width=6;
                G.Move(-22,15).Quad(-38,7,-26,-7).Quad(-20,-13,-10,-12).Quad(-5,-33,12,-28).Quad(23,-24,23,-11).Quad(42,-3,25,15).Close();
                G.Move(-20,27).Quad(0,22,23,27);
                break;
            case ECRPickupKind::Repair:
                G.Width=7;
                G.Move(-7,-30).Quad(-21,-16,-11,-4).Quad(-4,3,8,-3).Quad(23,-10,19,-27).Line(9,-16).Line(-2,-18).Close();
                G.Move(-2,-3).Line(-19,17).Quad(-26,26,-14,30).Line(9,3);
                break;
            case ECRPickupKind::Teleport:
                G.Width=6;
                G.Move(0,-29).Arc(19,29,0,29).Arc(19,29,0,-29).Close();
                G.Move(-26,20).Quad(-41,0,-25,-18);
                G.Move(26,-20).Quad(41,0,25,18);
                break;
            case ECRPickupKind::MonkeyAttack:
                G.Width=5;
                G.Move(-17,-13).Quad(-35,-20,-31,0).Quad(-30,7,-19,6);
                G.Move(17,-13).Quad(35,-20,31,0).Quad(30,7,19,6);
                G.Move(0,-23).Quad(-23,-23,-18,12).Quad(0,44,18,12).Quad(23,-23,0,-23).Close();
                G.Move(-11,-3).Quad(-6,-10,0,0).Quad(6,-10,11,-3);
                G.Move(-7,14).Quad(0,22,7,14);
                break;
            case ECRPickupKind::PhaseEcho:
                G.Width=5;
                G.Move(-31,19).Line(-31,-10).Quad(-31,-26,-15,-24);
                G.Move(-17,24).Line(-17,-9).Quad(-17,-25,-2,-23);
                G.Move(-3,25).Line(-3,-9).Quad(-3,-26,13,-26).Quad(31,-26,31,-9).Line(31,25).Close();
                G.Move(0,-5).Line(28,-5);
                break;
            case ECRPickupKind::PassBomb:
                G.Width=8;
                G.Move(-19,-16).Quad(-15,-34,3,-32).Cubic(24,-32,29,-15,12,-4).Quad(0,2,0,12);
                G.Move(-1,28).Line(1,28);
                break;
            case ECRPickupKind::Oil:
                G.Move(0,-35).Cubic(-4,-22,-23,-6,-23,10).Arc(23,23,23,10,true).Cubic(23,-6,4,-22,0,-35);
                G.FillFrom(FVector2f(0,7));
                break;
            case ECRPickupKind::Tomato:
                G.Move(0,-20).Cubic(11,-26,30,-19,30,1).Cubic(30,17,20,33,0,30)
                 .Cubic(-16,34,-30,20,-30,1).Cubic(-30,-18,-14,-26,0,-20);
                G.FillFrom(FVector2f(0,4));
                G.Move(0,-22).Line(4,-35).Line(9,-33).Line(5,-23).Line(18,-25).Line(10,-20)
                 .Line(22,-13).Line(6,-16).Line(-1,-7).Line(-5,-16).Line(-21,-12).Line(-11,-20).Line(-18,-26).Close();
                G.Move(-18,-5).Quad(-16,-10,-10,-11);
                break;
            case ECRPickupKind::EMP:
            case ECRPickupKind::Ram:
            case ECRPickupKind::MirageDecoys:
            {
                // Use the original filled lightning bolt, rhino and three cars.
                // The rhino geometry already compensates for the world icon's X flip.
                TArray<FVector> P;
                CRAbilityIcons::Build(Kind,P,G.Indices);
                for(const auto& Point:P)G.Solid.Emplace(float(Kind==ECRPickupKind::Ram?-Point.Y:Point.Y),float(-Point.Z));
                break;
            }
            default:break;
        }
        return G;
    }

    const FMark& GetMark(ECRPickupKind Kind)
    {
        static const TArray<FMark> Library=[]()
        {
            TArray<FMark> Marks;
            for(int32 I=0;I<=int32(ECRPickupKind::Tomato);I++)Marks.Add(BuildMark(ECRPickupKind(I)));
            return Marks;
        }();
        return Library[Library.IsValidIndex(int32(Kind))?int32(Kind):0];
    }
}

int32 SCRAbilityIcon::OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,
    FSlateWindowElementList& E,int32 L,const FWidgetStyle& Style,bool) const
{
    using namespace CRPosterOrb;
    const ECRPickupKind K=Kind.Get(ECRPickupKind::None);
    const FVector2f Size(G.GetLocalSize()),Center=Size*.5f;
    const float Unit=FMath::Min(Size.X,Size.Y)/125.f;
    if(Unit<=0.f)return L;
    const FLinearColor Tint=Style.GetColorAndOpacityTint();
    const float Pixels=FMath::Max(.01f,Unit*G.GetAccumulatedLayoutTransform().GetScale());
    const bool Magnet=K==ECRPickupKind::Magnet;
    const double Now=FSlateApplication::Get().GetCurrentTime();
    const float Amount=FMath::Clamp(Motion.Get(CRPresentation::Current().OrbMotion),0.f,1.f);
    Elapsed+=FMath::Clamp(Now-PreviousPaint,0.,.1)*double(Amount);
    PreviousPaint=Now;
    const double Time=Elapsed;
    auto Pt=[&](FVector2f V){return Center+V*Unit;};
    const auto Handle=FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
    auto Vertex=[&](FVector2f P,FLinearColor C){
        return FSlateVertex::Make<ESlateVertexRounding::Disabled>(G.GetAccumulatedRenderTransform(),P,FVector2f(.5f,.5f),(C*Tint).ToFColor(true));
    };
    auto Circle=[&](FVector2f Mid,float W,float H,float Angle)
    {
        FPath P;P.Reserve(65);
        const FVector2f U(FMath::Cos(Angle),FMath::Sin(Angle)),V(-U.Y,U.X);
        for(int32 I=0;I<=64;I++)
        {
            const float A=2.f*PI*(I/64.f);
            P.Add(Mid+U*(W*FMath::Cos(A))+V*(H*FMath::Sin(A)));
        }
        return P;
    };
    auto Stroke=[&](int32 Layer,const FPath& Path,float Width,FLinearColor Color)
    {
        FPath Line;Line.Reserve(Path.Num());
        for(const auto& P:Path)Line.Add(Pt(P));
        FSlateDrawElement::MakeLines(E,Layer,G.ToPaintGeometry(),MoveTemp(Line),ESlateDrawEffect::None,Color*Tint,true,Width*Pixels);
    };
    if(K==ECRPickupKind::None)
    {
        Stroke(L,Circle(FVector2f::ZeroVector,48,48,0),3.7f,ColorForOrb(0xa6aec0,.5f));
        return L;
    }

    // Concentric rings reproduce the glass gradient and the fine inner edge.
    const FPath Ring=Circle(FVector2f::ZeroVector,1,1,0);
    TArray<FSlateVertex> Glass;TArray<SlateIndex> GlassIndices;
    auto Band=[&](float R,FLinearColor Color)
    {
        const int32 Count=Ring.Num();
        const int32 Base=Glass.Num();
        for(int32 I=0;I<Count;I++)
        {
            Glass.Add(Vertex(Pt(Ring[I]*R),Color));
            if(!Base||!I)continue;
            const auto A=SlateIndex(Base+I-1),B=SlateIndex(A-Count);
            GlassIndices.Append({A,B,SlateIndex(A+1),B,SlateIndex(B+1),SlateIndex(A+1)});
        }
    };
    // Orb 7 uses the browser guide's teal hue treatment.
    Band(0.f,ColorForOrb(Magnet?0x001a04:0x210418));
    Band(37.16f,ColorForOrb(Magnet?0x00321f:0x490722));
    Band(52.415f,ColorForOrb(Magnet?0x004f44:0x72112d));
    Band(Radius-.85f,ColorForOrb(Magnet?0x006f6d:0x9b203b));
    Band(Radius,ColorForOrb(Magnet?0x009d9c:0xc14560));
    Band(Radius+.55f,ColorForOrb(Magnet?0x009d9c:0xc14560));
    Band(Radius+.85f+.67f/Pixels,ColorForOrb(Magnet?0x009d9c:0xc14560,0));
    FSlateDrawElement::MakeCustomVerts(E,L,Handle,Glass,GlassIndices,nullptr,0,0);
    TArray<FSlateVertex> Light;TArray<SlateIndex> LightIndices;
    auto Ribbon=[&](const TArray<FVector2f>& Path,const TArray<float>& Energy,float Width,FLinearColor Color)
    {
        for(int32 I=0;I<Path.Num();++I)
        {
            const FVector2f Tangent=(Path[FMath::Min(I+1,Path.Num()-1)]-Path[FMath::Max(0,I-1)]).GetSafeNormal();
            const FVector2f Normal(-Tangent.Y,Tangent.X);const int32 Base=Light.Num();
            FLinearColor C=FMath::Lerp(Color,Magnet?FLinearColor(.78f,1.f,.98f,Color.A):FLinearColor(1.f,.72f,.67f,Color.A),Energy[I]*Energy[I]*.7f);
            C.A*=Energy[I];
            Light.Add(Vertex(Pt(Path[I]+Normal*Width*.5f),C));Light.Add(Vertex(Pt(Path[I]-Normal*Width*.5f),C));
            if(I>0)LightIndices.Append({SlateIndex(Base-2),SlateIndex(Base-1),SlateIndex(Base),SlateIndex(Base),SlateIndex(Base-1),SlateIndex(Base+1)});
        }
    };
    // Independent discharge events: a fast leader travels down a jagged
    // path, feeds its forks, and leaves a soft afterglow. Subsequent
    // events vary in position, direction, length, strength and timing.
    auto Hash=[](uint32 S)
    {
        S^=S>>16;S*=0x7feb352du;S^=S>>15;S*=0x846ca68bu;S^=S>>16;
        return float(S&0x00ffffffu)/16777216.f;
    };
    const double Phase=Hash(uint32(K)*9013u+37u)*7.0+3.0;
    const double DischargeTime=Time*2.0+Phase;

    auto DrawBolt=[&](const TArray<FVector2f>& Path,const TArray<float>& Energy,float Width)
    {
        if(!Energy.ContainsByPredicate([](float V){return V>.014f;}))return;
        Ribbon(Path,Energy,Width*8.9f,ColorForOrb(Magnet?0x00a191:0xff114e,.22f));
        Ribbon(Path,Energy,Width*3.2f,ColorForOrb(Magnet?0x00c1ca:0xff4869,.62f));
        Ribbon(Path,Energy,Width*1.35f,ColorForOrb(Magnet?0xffffff:0xffe2d6));
    };
    for(int32 Stream=0;Stream<2;++Stream)
    {
        const double Clock=DischargeTime+Stream*.311;
        const int64 Current=FMath::FloorToInt64(Clock/.64);
        for(int32 Previous=0;Previous<3;++Previous)
        {
            const int64 Event=Current-Previous;
            const uint32 Seed=uint32(Event)*17431u+uint32(Stream)*62143u+uint32(K)*3571u;
            const double Age=Clock-(double(Event)*.64+Hash(Seed+3)*.40);
            if(Age<0||Age>1.45)continue;
            const float Start=Hash(Seed+5)*2*PI;
            const float Direction=Hash(Seed+7)<.5f?-1.f:1.f;
            const float Span=1.25f+Hash(Seed+11)*1.65f;
            const float Travel=.16f+Hash(Seed+13)*.25f;
            const float Decay=6.f+Hash(Seed+17)*5.f;
            const float Strength=.65f+Hash(Seed+19)*.35f;
            auto EnergyAt=[&](float Distance)
            {
                auto Pulse=[&](double Delay)
                {
                    const double D=Age-Distance*Travel-Delay;
                    if(D<=0)return 0.f;
                    return FMath::SmoothStep(0.f,.022f,float(D))*float(FMath::Exp(-D*Decay));
                };
                const float Restrike=Hash(Seed+23)>.58f?Pulse(.10+Hash(Seed+29)*.14)*.50f:0.f;
                return FMath::Clamp((Pulse(0)+Restrike)*Strength,0.f,1.f);
            };
            TArray<FVector2f> Arc;TArray<float> Energy;
            Arc.Reserve(29);Energy.Reserve(29);
            for(int32 I=0;I<=28;++I)
            {
                const float P=I/28.f;
                const float A=Start+Direction*(P*Span+(Hash(Seed+uint32(I)*113u+31u)-.5f)*.035f);
                const float Bend=.06f*FMath::Sin(P*PI*2+Hash(Seed+41)*2*PI);
                const float R=Radius*(.81f+Bend+(Hash(Seed+uint32(I)*179u+43u)-.5f)*.11f);
                Arc.Add(FVector2f(FMath::Cos(A),FMath::Sin(A))*R);
                Energy.Add(EnergyAt(P));
            }
            DrawBolt(Arc,Energy,1.f);
            for(int32 Fork=0;Fork<2;++Fork)
            {
                const int32 Root=7+Fork*10+int32(Hash(Seed+59+Fork)*4);
                const FVector2f Out=Arc[Root].GetSafeNormal();
                const FVector2f Along(-Out.Y*Direction,Out.X*Direction);
                TArray<FVector2f> Branch;TArray<float> BranchEnergy;
                Branch.Reserve(7);BranchEnergy.Reserve(7);
                for(int32 I=0;I<=6;++I)
                {
                    const float P=I/6.f;
                    const float Kink=I==0?0.f:(Hash(Seed+uint32(I)*197u+uint32(Fork)*101u)-.5f)*Radius*.065f;
                    Branch.Add(Arc[Root]-Out*(Radius*P*(.18f+Hash(Seed+67+Fork)*.12f))+Along*(Radius*P*.13f+Kink));
                    BranchEnergy.Add(EnergyAt(Root/28.f+P*.28f)*(1-P*.42f));
                }
                DrawBolt(Branch,BranchEnergy,.72f);
            }
        }
    }
    if(!LightIndices.IsEmpty())FSlateDrawElement::MakeCustomVerts(E,L+1,Handle,Light,LightIndices,nullptr,0,0);

    const auto& Mark=GetMark(K);
    if(Mark.Width>0)
    {
        for(const auto& Path:Mark.Paths)Stroke(L+2,Path,Mark.Width+6.f,ColorForOrb(Magnet?0x96ff8b:0xdca5ff,.224f));
        for(const auto& Path:Mark.Paths)Stroke(L+3,Path,Mark.Width+1.f,ColorForOrb(Magnet?0xf1ffff:0xffdade,.612f));
        for(const auto& Path:Mark.Paths)
        {
            if(K==ECRPickupKind::Shockwave){Stroke(L+4,Path,Mark.Width*.76f,ColorForOrb(0xffcb59));continue;}
            Stroke(L+4,Path,Mark.Width*.75f,ColorForOrb(Magnet?0xffffff:0xfff9e9));
            // Nine bright units travel along each 95-unit path interval.
            float U=float(FMath::Fmod(Time*31.75+Phase,95.));
            if(U>86.f)U-=95.f;
            float S=0.f;
            for(int32 I=1;I<Path.Num();I++)
            {
                const FVector2f A=Path[I-1],D=Path[I]-A;
                const float Length=D.Size();
                if(Length<.001f)continue;
                if(S>U+9.f)U+=95.f;
                const float Start=FMath::Max(S,U),End=FMath::Min(S+Length,U+9.f);
                if(End-Start>.05f)
                    Stroke(L+5,{A+D*((Start-S)/Length),A+D*((End-S)/Length)},Mark.Width*.65f,FLinearColor::White);
                S+=Length;
            }
        }
    }

    auto Highlight=[&](int32 Layer,FVector2f Mid,float W,float H,float Angle,FLinearColor Color)
    {
        const auto Boundary=Circle(Mid,W,H,Angle);
        TArray<FSlateVertex> V;TArray<SlateIndex> I;
        V.Reserve(Boundary.Num()+1);I.Reserve((Boundary.Num()-1)*3);
        V.Add(Vertex(Pt(Mid),Color));
        for(const auto& P:Boundary)
        {
            const int32 J=V.Add(Vertex(Pt(P),Color));
            if(J>1)I.Append({0,SlateIndex(J-1),SlateIndex(J)});
        }
        FSlateDrawElement::MakeCustomVerts(E,Layer,Handle,V,I,nullptr,0,0);
    };
    Highlight(L+6,FVector2f(-18,-38),15,3.8f,-.4f,ColorForOrb(Magnet?0xf9ffff:0xffdee5,.2f));
    if(!Mark.Indices.IsEmpty())
    {
        const bool Tomato=K==ECRPickupKind::Tomato;
        const bool Oil=K==ECRPickupKind::Oil;
        const bool Ram=K==ECRPickupKind::Ram;
        const bool EMP=K==ECRPickupKind::EMP;
        const auto Top=ColorForOrb(Tomato?0xff7052:Oil?0xfff3a1:Ram?0xffe4a3:EMP?0xe4faff:0xfffff8);
        const auto Bottom=ColorForOrb(Tomato?0xe20722:Oil?0xffa800:Ram?0xfe9221:EMP?0x46b4ff:0xfff5dc);
        if(Oil||Tomato)Stroke(L+6,Mark.Paths[0],1.5f,Tomato?ColorForOrb(0xff8b65):ColorForOrb(0xffedd6,.5f));
        TArray<FSlateVertex> V;TArray<SlateIndex> I;V.Reserve(Mark.Solid.Num()+16);I.Reserve(Mark.Indices.Num()+42);
        for(const auto& P:Mark.Solid)
        {
            const float F=FMath::Clamp(((P.X+8.f)*16.f+(P.Y+25.f)*55.f)/3281.f,0.f,1.f);
            V.Add(Vertex(Pt(P),FMath::Lerp(Top,Bottom,F)));
        }
        for(const auto Index:Mark.Indices)I.Add(SlateIndex(Index));
        if(Tomato)
        {
            const auto Leaf=ColorForOrb(0x92e143);
            const auto Root=SlateIndex(V.Add(Vertex(Pt(FVector2f(0,-20)),Leaf)));
            for(const auto& P:Mark.Paths[1])
            {
                const int32 J=V.Add(Vertex(Pt(P),Leaf));
                if(J>int32(Root)+1)I.Append({Root,SlateIndex(J-1),SlateIndex(J)});
            }
            Stroke(L+8,Mark.Paths[2],3.6f,ColorForOrb(0xffd2aa));
        }
        FSlateDrawElement::MakeCustomVerts(E,L+7,Handle,V,I,nullptr,0,0);
        if(Oil)Highlight(L+8,FVector2f(-11,5),3.8f,8.f,.35f,ColorForOrb(0xfff9ce));
    }
    return L+8;
}
