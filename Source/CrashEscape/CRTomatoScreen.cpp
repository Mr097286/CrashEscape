#include "CRTomatoScreen.h"
#include "Containers/Ticker.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"

namespace CRTomatoScreen
{
namespace
{
constexpr float Life=2.65f;
using FPoint=FVector2f;
FPoint Direction(float A){return FPoint(FMath::Cos(A),FMath::Sin(A));}
float Unit(float V){return FMath::Clamp(V,0.f,1.f);}
float Burst(float T){return 1.f-FMath::Square(1.f-Unit(T));}

// Built once per hit. All coordinates are relative to the impact on a 1600 x 900 pane.
// The sheet stretches with the pane; the centre of the fruit keeps its own aspect ratio.
struct FScatter
{
    enum class ELayer : uint8 { Juice, Fruit, Spray };
    struct FDot
    {
        FPoint P;
        FColor C;
        float Drain;
        float Sag;
        ELayer Layer;
    };
    TArray<FDot> Dots;
    TArray<SlateIndex> Indices;
    ELayer Layer=ELayer::Juice;
    float Drip=0.f;
    float Tail=0.f;
    int32 Dot(FPoint P,FColor C)
    {
        // Nearby points follow the same rivulet. The lower lip runs first.
        const float Wave=.5f+.31f*FMath::Sin(P.X*.016f)+.19f*FMath::Sin(P.X*.043f+.8f);
        const float Sag=Layer==ELayer::Fruit?31.f:Drip+Wave*Wave*43.f+Unit(P.Y/600.f+.4f)*27.f;
        const float Drain=Layer==ELayer::Fruit?0.f:Tail+Wave*.065f;
        return Dots.Add({P,C,Drain,Sag,Layer});
    }
    void Tri(int32 A,int32 B,int32 C)
    {
        Indices.Append({SlateIndex(A),SlateIndex(B),SlateIndex(C)});
    }

    // Tilted ovals, tapered seeds and splashes share the same soft silhouette.
    void Pool(FPoint P,float X,float Y,float Angle,FColor Core,FColor Rim,
              int32 Steps=16,float Uneven=0.f,float Taper=0.f)
    {
        const FPoint D=Direction(Angle),N(-D.Y,D.X);
        const float Shift=Uneven>.35f?.055f:.19f;
        const int32 Hub=Dot(P-(D*X+N*Y)*Shift,Core);
        const FColor Fade(Rim.R,Rim.G,Rim.B,0);
        const float Edge=FMath::Min(.22f,1.3f/FMath::Max(1.f,FMath::Min(X,Y)));
        for(int32 I=0;I<Steps;++I)
        {
            const float A=I*(2.f*PI/Steps);
            const FPoint R=Direction(A);
            const float Spike=FMath::Max(0.f,FMath::Sin(11*A+Angle)+.37f*FMath::Cos(19*A));
            const float Scale=1.f+Uneven*(.26f*FMath::Sin(5*A+.5f)+.17f*FMath::Cos(9*A)+
                .16f*FMath::Sin(17*A-1.f)+.08f*FMath::Sin(33*A)+.49f*FMath::Square(Spike));
            const FPoint V=(D*(R.X*X)+N*(R.Y*Y*(1.f-Taper*R.X)))*Scale;
            const int32 K=Dot(P+V*(1.f-Edge),Rim);
            Dot(P+V,Fade);
            const int32 Next=Hub+1+2*((I+1)%Steps);
            Tri(Hub,K,Next);
            Tri(K,K+1,Next);
            Tri(Next,K+1,Next+1);
        }

        // Narrow broken glints along the wet lip, lit from above and left.
        if((Steps>=128&&X<760.f)||(Layer==ELayer::Fruit&&Steps==48))
        {
            const int32 Begin=Dots.Num();
            for(int32 I=0;I<Steps;++I)
            {
                const FPoint V=Dots[Hub+2+2*I].P-P;
                const FPoint T=(Dots[Hub+2+2*((I+1)%Steps)].P-P-V).GetSafeNormal();
                const float Light=Unit(.9f*T.X-.42f*T.Y);
                const float Shine=FMath::Square(Light*Light)*(.66f+.34f*FMath::Cos(9*I*(2.f*PI/Steps)));
                const int32 K=Dot(P+V*.918f,FColor(255,123,40,0));
                Dot(P+V*.94f,FColor(255,236,164,uint8(185*Shine)));
                Dot(P+V*.955f,FColor(255,154,65,0));
                const int32 Next=Begin+3*((I+1)%Steps);
                for(int32 J=0;J<2;++J)
                {
                    Tri(K+J,K+J+1,Next+J);
                    Tri(Next+J,K+J+1,Next+J+1);
                }
            }
        }
    }

    void Seed(FPoint P,float S,float A)
    {
        Pool(P+FPoint(2.f*S,4.f*S),18*S,10*S,A,FColor(151,38,7,206),FColor(180,42,2,0),12);
        Pool(P,14*S,7*S,A,FColor(255,244,155),FColor(238,148,34,237),14,0.f,.46f);
        Pool(P+FPoint(-S,-2*S),8*S,2.4f*S,A,FColor(255,255,226,223),FColor(255,247,189,40),10);
    }

    void Drop(FPoint P,float R,float Angle)
    {
        Pool(P,R*1.35f,R,Angle,FColor(255,66,8,232),FColor(183,7,1,190),16,0.f,-.29f);
        Pool(P-FPoint(.22f*R,.49f*R),R*.55f,R*.23f,-.5f,FColor(255,251,198,231),FColor(255,158,73,4),10);
    }

    void Build(int32 Salt)
    {
        Dots.Reset(24000);
        Indices.Reset(92000);
        FRandomStream Noise(Salt);
        const auto Rand=[&](float A,float B){return Noise.FRandRange(A,B);};
        Layer=ELayer::Juice;Tail=0.f;Drip=0.f;
        const FPoint Zero(0.f,0.f);
        // Thin transparent fringe, broad dark skin, bright broken pulp.
        Pool(Zero,907,583,-.035f,FColor(255,93,26,118),FColor(255,77,2,41),288,.48f);
        Pool(Zero,770,509,.028f,FColor(180,5,1,249),FColor(151,8,3,155),288,.42f);
        Pool(Zero,735,481,.028f,FColor(255,58,8,246),FColor(233,23,4,198),288,.41f);
        for(int32 I=0;I<34;++I)
        {
            const float A=I*2.4f+Rand(-.15f,.15f);
            const FPoint V=Direction(A);
            const FPoint P=FPoint(V.X*646,V.Y*420)*Rand(.32f,1.1f);
            const float R=Rand(53.f,220.f);
            Pool(P,R,R*Rand(.18f,.79f),A,FColor(255,108,27,105),FColor(222,20,1,8),48,.25f,.2f);
            Pool(P-V*R*.32f,R*.58f,R*.036f,A,FColor(255,201,97,135),FColor(255,170,41,0));
        }

        // Secondary strings draw down unevenly while the rest is still stuck.
        for(int32 I=0;I<19;++I)
        {
            const FPoint P(-780.f+86*I+Rand(-30,30),Rand(-390,215));
            const float R=Rand(6,23);
            const float Run=Rand(72,249);
            Drip=0.f;
            const int32 Base=Dots.Num();
            for(int32 J=0;J<=8;++J)
            {
                const float F=J/8.f;
                const float Width=R*(.61f+.49f*FMath::Cos(5.8f*F));
                Drip=Run*FMath::Square(F);
                const FPoint Along=P+FPoint(4.f*FMath::Sin(7*F),R*F*3.f);
                Dot(Along-FPoint(Width,0),FColor(255,97,34,0));
                Dot(Along,FColor(255,85,9,147));
                Dot(Along+FPoint(Width,0),FColor(184,6,1,36));
                if(J)for(int32 K=0;K<2;++K)
                {
                    const int32 B=Base+J*3+K;
                    Tri(B-3,B-2,B);Tri(B-2,B+1,B);
                }
            }
            Drop(P+FPoint(2.6f,R*3.f),R,PI*.5f);
        }
        Drip=0.f;

        // A torn, flattened tomato. Each fleshy pocket has its own seeds and gel.
        Layer=ELayer::Fruit;
        Pool(FPoint(0.f,14.f),331,267,-.23f,FColor(144,8,0,180),FColor(106,0,2,0),128,.18f);
        Pool(Zero,315,249,-.23f,FColor(255,146,60),FColor(185,8,2),128,.17f);
        Pool(Zero,294,228,-.23f,FColor(255,199,83),FColor(255,61,9),128,.15f);
        for(int32 I=0;I<5;++I)
        {
            const float A=I*(2.f*PI/5.f)+.32f+Rand(-.13f,.13f);
            const FPoint D=Direction(A),N(-D.Y,D.X);
            const FPoint P(D.X*155,D.Y*127);
            const float R=Rand(83,103);
            Pool(P,R,R*1.14f,A,FColor(160,6,2),FColor(255,115,19),48,.11f,-.35f);
            Pool(P+D*8.f,R*.84f,R,A,FColor(255,80,4,180),FColor(177,14,0,185),48,.10f,-.35f);
            for(int32 J=0;J<7;++J)
            {
                const float T=(J-3.f)/3.f;
                const FPoint Q=P+N*(T*R*.63f)+D*(FMath::Square(T)*R*.42f+Rand(-38,32));
                Seed(Q,Rand(.5f,1.37f),A+T*.82f);
            }
            Pool(P+D*R*1.02f,R*.32f,5.f,A+1.57f,FColor(255,226,142,146),FColor(255,105,6,0));
        }
        Pool(FPoint(-6,-9),58,41,-.49f,FColor(255,221,135,182),FColor(255,109,18,4),54,.42f);

        // A curled green calyx breaks the red silhouette at the upper edge.
        const FPoint Crown(-125.f,-193.f);
        Pool(Crown+FPoint(5,12),105,53,-.42f,FColor(85,26,0,196),FColor(136,29,0,0));
        for(int32 I=0;I<5;++I)
        {
            const float A=I*1.257f+.48f;
            const float S=Rand(67,119);
            const FPoint D=Direction(A),P=Crown+D*(S*.54f);
            Pool(P,S*.63f,23,A,FColor(92,151,7),FColor(25,75,1,234),24,.10f,.83f);
            Pool(P-FPoint(4,4),S*.52f,4,A,FColor(202,225,62,220),FColor(172,231,74,0));
        }
        Pool(Crown+FPoint(24,-41),61,13,-1.03f,FColor(173,209,46),FColor(35,97,8),24,0.f,.39f);

        Layer=ELayer::Spray;
        for(int32 I=0;I<118;++I)
        {
            const float A=Rand(-PI,PI);
            const FPoint D=Direction(A);
            const FPoint P=FPoint(D.X*883,D.Y*550)*Rand(.38f,1.36f);
            Tail=Rand(.08f,.28f);
            Drip=Rand(0,89);
            if(I%5==1)Seed(P,Rand(.48f,1.2f),A+Rand(-.5f,.5f));
            else Drop(P,Rand(3,19),A);
        }
        check(Dots.Num()<65535);
    }
};

class STomato final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(STomato){} SLATE_END_ARGS()
    void Construct(const FArguments&,UWorld* W)
    {
        SetVisibility(EVisibility::HitTestInvisible);
        SetCanTick(false);
        ForceVolatile(true);
        ResetHit(W);
    }
    void ResetHit(UWorld* W)
    {
        World=W;
        Start=W->GetTimeSeconds();
        Mesh.Build(int32(Start*41.f)^0x215da);
    }
    FVector2D ComputeDesiredSize(float) const override{return FVector2D::ZeroVector;}
    float Age() const
    {
        const auto* W=World.Get();
        return W?float(W->GetTimeSeconds()-Start):Life;
    }
    bool ActiveIn(const UGameViewportClient* View) const
    {
        return View&&World.IsValid()&&View->GetWorld()==World.Get()&&Age()<Life;
    }
    int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& E,
        int32 L,const FWidgetStyle& Style,bool) const override
    {
        const float T=Age();
        if(T>=Life||T<0.f)return L;
        const FPoint Size(G.GetLocalSize());
        const FPoint Centre(Size.X*.499f,Size.Y*.455f);
        const FPoint XY(Size.X/1600.f,Size.Y/900.f);
        const float Short=FMath::Min(XY.X,XY.Y);
        const float Expand=Burst((T+.009f)/.117f);
        const float Recoil=FMath::Sin(T*32.f)*FMath::Exp(-T*12.f);
        const float Creep=FMath::SmoothStep(.11f,1.98f,T);
        const float Fruit=Burst((T+.01f)/.093f)*Short;
        const FPoint Zoom[]={
            XY*(Expand*(1.22f+.17f*Recoil)),
            FPoint(Fruit*(1.f+.35f*Recoil),Fruit*(1.f-.28f*Recoil)),
            XY*Burst((T+.003f)/.256f)};
        const auto& Transform=G.GetAccumulatedRenderTransform();
        const float Opacity=Style.GetColorAndOpacityTint().A;
        TArray<FSlateVertex> V;
        V.Reserve(Mesh.Dots.Num());
        for(const auto& Dot:Mesh.Dots)
        {
            FPoint P=Centre+Dot.P*Zoom[int32(Dot.Layer)];
            // Independent paths release at different times. Droplets and seeds linger.
            const float Slide=Unit((T-1.82f-Dot.Drain)/.54f);
            P.Y+=XY.Y*(Dot.Sag*Creep+1530.f*Slide*Slide);
            FColor Color=Dot.C;
            Color.A=uint8(Color.A*Opacity*(1.f-FMath::SmoothStep(2.09f+Dot.Drain,Life,T)));
            V.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform,P,FPoint(.5f,.5f),Color));
        }
        const auto White=FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
        FSlateDrawElement::MakeCustomVerts(E,L,White,V,Mesh.Indices,nullptr,0,0);
        return L;
    }
private:
    TWeakObjectPtr<UWorld> World;
    double Start=0.;
    FScatter Mesh;
};
}

void Splash(UWorld* W)
{
    if(!W||W->GetNetMode()==NM_DedicatedServer||!FSlateApplication::IsInitialized())return;
    UGameViewportClient* View=W->GetGameViewport();
    if(!View)return;

    // One layer and one cleanup callback per viewport, even with repeated hits
    // or multiple Play-In-Editor windows. No Slate tree mutations during paint.
    static TMap<TWeakObjectPtr<UGameViewportClient>,TWeakPtr<STomato>> Screens;
    const TWeakObjectPtr<UGameViewportClient> Key(View);
    if(auto Prev=Screens.FindRef(Key).Pin())
    {
        Prev->ResetHit(W);
        return;
    }
    const auto Panel=SNew(STomato,W);
    const TWeakPtr<STomato> Weak=Panel;
    Screens.Add(Key,Weak);
    View->AddViewportWidgetContent(Panel,12);
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Key,Weak](float)
    {
        auto* V=Key.Get();
        const auto Current=Weak.Pin();
        if(Current&&Current->ActiveIn(V))return true;
        if(Current&&V)V->RemoveViewportWidgetContent(Current.ToSharedRef());
        if(Screens.FindRef(Key).Pin()==Current)Screens.Remove(Key);
        return false;
    }));
}
}

