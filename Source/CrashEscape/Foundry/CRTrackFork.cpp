#include "CRTrackFork.h"
#include "CRRiverCourse.h"
#include "CRFoundryRoad.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/Actor.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

namespace CRTrackFork
{
namespace
{
    // Distance along a branch follows the same centreline station as the
    // main road. Both paths therefore share gates, timing and return points.
    struct FSection { double Edge,Height; };
    FSection Profile(double S,double L,double Radius,double LeadIn=0.,double RunOut=0.)
    {
        const double Open=FMath::SmoothStep(-LeadIn,4900.,S)*FMath::SmoothStep(-RunOut,6000.,L-S);
        const double Edge=Radius+1270.*Open;
        constexpr double Lip=7150., Catch=7950.;
        const double U=FMath::Clamp((S-5060.)/(Lip-5060.),0.,1.);
        const double Rise=285.*U*U;
        const double Fall=FMath::SmoothStep(6100.,11900.,L-S);
        // Keep the launch tangent and original landing height. A falling
        // apron connects them without the old open 2.85 m wall in reverse.
        const double Runout=FMath::Clamp((S-Lip)/(Catch-Lip),0.,1.);
        const double Landing=234.+51.*FMath::Square(1.-Runout)+504.*FMath::SmoothStep(Catch,13600.,S);
        const double Height=(S<=Lip?Rise:Landing)*Fall;
        return {Edge,Height};
    }
    struct FBatch
    {
        TArray<FVector> P,N;
        TArray<FVector2D> UV;
        TArray<FColor> C;
        TArray<int32> I;
        void Quad(FVector A,FVector B,FVector D,FVector E,FColor Ink,double Start=0.,double End=1.,bool Invert=false)
        {
            const int32 V=P.Num();
            if(Invert){Swap(A,B);Swap(D,E);}
            const FVector Normal=((D-A)^(B-A)).GetSafeNormal();
            if(Normal.IsNearlyZero())return;
            P.Append({A,B,D,E});
            for(int32 J=0;J<4;J++){N.Add(Normal);C.Add(Ink);}
            UV.Append({FVector2D(0,Start),FVector2D(1,Start),FVector2D(0,End),FVector2D(1,End)});
            I.Append({V,V+1,V+2,V+1,V+3,V+2});
        }
        // Open ends terminate in a plate or another member. Use a single
        // batch for lattice webs, railing and chord seams.
        void Rod(FVector Start,FVector End,double Size,FColor Ink,int32 Segments=6)
        {
            const FVector Along=(End-Start).GetSafeNormal();
            const auto Right=((FMath::Abs(Along.Z)>.91?FVector::ForwardVector:FVector::UpVector)^Along).GetSafeNormal();
            const auto Normal=Along^Right;
            const int32 First=P.Num();
            for(int32 J=0;J<Segments;++J)
            {
                const double Angle=2.*UE_DOUBLE_PI*J/Segments;
                const auto Dir=Right*FMath::Cos(Angle)+Normal*FMath::Sin(Angle);
                P.Append({Start+Dir*Size,End+Dir*Size});N.Append({Dir,Dir});
                UV.Append({FVector2D(0.,0.),FVector2D(0.,1.)});C.Append({Ink,Ink});
                const int32 A=First+J*2,B=First+2*((J+1)%Segments);
                I.Append({A,B+1,B,A,A+1,B+1});
                if(J>0&&J<Segments-1)I.Append({First,A,B,First+1,B+1,A+1});
            }
        }
        void Send(AActor* Owner,UMaterialInterface* Material,bool Solid,bool Shadow=false)
        {
            if(P.IsEmpty())return;
            auto* Mesh=NewObject<UProceduralMeshComponent>(Owner);
            Mesh->SetMobility(EComponentMobility::Static);
            Mesh->SetupAttachment(Owner->GetRootComponent());
            Mesh->SetCollisionProfileName(Solid?TEXT("BlockAll"):TEXT("NoCollision"));
            Mesh->SetCollisionEnabled(Solid?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision);
            Mesh->SetCollisionResponseToChannel(ECC_Camera,ECR_Ignore);
            Mesh->SetCanEverAffectNavigation(false);
            Mesh->bUseComplexAsSimpleCollision=true;
            Mesh->SetCastShadow(Shadow);
            Mesh->RegisterComponent();
            Mesh->CreateMeshSection(0,P,I,N,UV,C,TArray<FProcMeshTangent>(),Solid);
            if(Material)Mesh->SetMaterial(0,Material);
        }
    };
}
void Build(const FCRTrack& Track,AActor* Owner,UMaterialInterface* Asphalt)
{
    const double L=Track.Length(),R=Track.River?1200.:1226.;
    auto* Surface=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CourseSurface.M_CourseSurface"));
    auto* Worn=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CircuitPaint.M_CircuitPaint"));
    auto* Decal=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_Decal.M_Decal"));
    auto* Trim=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CourseSteel.M_CourseSteel"));
    for(int Fork=0;Fork<(Track.River?2:1);Fork++)
    {
        const auto [D,Span,Side]=Path(Track.River,Fork,L);
        const double LeadIn=Lead(Track.River,Side),RunOut=Tail(Track.River,Side);
        auto Section=[&](double X){return Profile(X,Span,R,LeadIn,RunOut);};
        FBatch Deck,Wall,Detail,Paint,Lines,Concrete;
        auto* ConcreteMat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CourseConcrete.M_CourseConcrete"));
        const FColor Steel(61,74,90),Silver(127,149,164),Yellow(251,164,27),Cream(253,232,177),Dark(27,39,58);
        const FColor Galvanized(168,181,189),Rubber(12,19,30),Lamp=Track.River?FColor(255,155,42):FColor(255,207,102);
        // Widen the elevated bends gradually once the decks have separated.
        // One projection for pavement, lines, bridge structure and collision.
        auto P=[&](double X,double Y,double Z){
            const double Gap=Track.River?Separation(X,Span):0.;
            const double Extra=FMath::SmoothStep(0.,1260.,Gap)*415.;
            return Track.Point(D+X,Side*(Y+Gap+Extra*((Y-1835.)/635.)),Z);
        };
        auto Lower=[&](double X,double Y,double Z){return Track.Point(D+X,Side*Y,Z);};
        auto Strip=[&](FBatch& M,double X,double YY,double Z,double Next,double NY,double NZ,double H,FColor Ink,bool Flip=false)
        {
            M.Quad(P(X,YY,Z),P(X,YY,Z+H),P(Next,NY,NZ),P(Next,NY,NZ+H),Ink,0,1,(Side<0)!=Flip);
        };
        auto Road=[&](double S,double Next,double Inside,double Outer,double A,double NA,double EndOuter)
        {
            // The branch is one lane. Do not squeeze an entire main-road
            // texture (including two curbs and three lanes) into its tip.
            const int32 V=Deck.UV.Num();
            if(FMath::Max(Outer,EndOuter)<=Inside)return;
            Deck.Quad(P(S,Inside,A),P(S,FMath::Max(Outer,Inside+.1),A),
                P(Next,Inside,NA),P(Next,FMath::Max(EndOuter,Inside+.1),NA),FColor::White,
                1.-S/2925.,1.-Next/2925.,Side<0);
            if(Deck.UV.Num()==V+4)
            {
                Deck.UV[V+(Side<0?1:0)].X=Bare(0.);
                Deck.UV[V+(Side<0?0:1)].X=Bare(Outer-Inside);
                Deck.UV[V+(Side<0?3:2)].X=Bare(0.);
                Deck.UV[V+(Side<0?2:3)].X=Bare(EndOuter-Inside);
            }
        };
        for(int I=-FMath::RoundToInt(LeadIn/50.);I*50.<Span+RunOut;I++)
        {
            const double S=I*50.,Next=FMath::Min(Span+RunOut,S+50.);
            const auto A=Section(S),B=Section(Next);
            const double Z=A.Height,NZ=B.Height;
            // Both the runout and the fences follow the same surface.
            const bool Ramp=S>=5050.&&S<7950.;
            const bool Landing=S>=7950.&&Span-S>6100.;
            // A single deck matches the road seam at both ends. Duplicated
            // undersides previously let vehicles drive beneath the ramp.
            auto Lift=[&](double X){return -.9+2.5*FMath::SmoothStep(5050.,5550.,X)*FMath::SmoothStep(6100.,6600.,Span-X);};
            Road(S,Next,R+5.,A.Edge,Z+Lift(S),NZ+Lift(Next),B.Edge);
            if(Ramp||Landing)
            {
                Strip(Detail,S,R+10.,Z-43,Next,R+10.,NZ-43,43,Steel,true);
                Strip(Detail,S,A.Edge,Z-39,Next,B.Edge,NZ-39,39,Steel);
                {
                    for(double Dir:{-1.,1.}){
                        const double Girder=R+640.+Dir*268.;
                        Strip(Detail,S,Girder+Dir*41.,Z-30.,Next,Girder+Dir*41.,NZ-30.,29.,Dark,Dir<0.);
                        Detail.Quad(P(S,Girder-56.,Z-30.),P(S,Girder+56.,Z-30.),
                            P(Next,Girder-56.,NZ-30.),P(Next,Girder+56.,NZ-30.),Steel,0.,1.,Side>0.);
                    }
                }
                // Weathering steel and open triangular webs below the edge
                // beams. Each bay is measured along the actual curved branch.
                if(Track.River&&Landing&&Z>338.&&I%4==0&&Span-S>6300.)
                {
                    for(double Dir:{-1.,1.})
                    {
                        auto At=[&](double X,double H,double Inset=0.){
                            return P(X,R+640.+Dir*(573.-Inset),Section(X).Height+H);
                        };
                        const FColor Teal(14,47,51),Iron(26,42,49),Rim(73,116,122),Gold(198,107,9);
                        const double End=S+200.;
                        Detail.Rod(At(S,-36.),At(End,-36.),16.,Teal,8);
                        Detail.Rod(At(S,-155.),At(End,-155.),14.,Teal,8);
                        Detail.Rod(At(S,-170.),At(End,-170.),5.,Rim);
                        Detail.Rod(At(S,-42.),At(S,-151.),11.,Iron);
                        Detail.Rod(At(S,-145.),At(S+100.,-42.),9.,Rim);
                        Detail.Rod(At(S+100.,-42.),At(End,-145.),9.,Rim);
                        Detail.Rod(At(S,-146.,-14.),At(S,-146.,-22.),15.,Iron,8);
                        Detail.Rod(At(S,-146.,-22.),At(S,-146.,-25.),6.,Galvanized);
                        // Outboard pedestrian handrail mounts just beyond
                        // the carriageway, beside the continuous crash rail.
                        for(double H:{50.,113.})Detail.Rod(At(S,H,-69.),At(End,H,-69.),4.,Gold);
                        if(I%8==0)Detail.Rod(At(S,-28.,-69.),At(S,117.,-69.),5.,Gold);
                    }
                }
                if(Landing&&I%26==0&&Z>160.)
                {
                    // The pier is a rigid casting. Orient in the local deck
                    // frame and keep the bottom horizontal at the riverbed.
                    const FVector Bearing=P(S,R+640.,Z-50.);
                    const FVector Axis=(P(S,R+840.,Z)-P(S,R+640.,Z)).GetSafeNormal2D();
                    const FVector Up=FVector::UpVector,F=(Axis^Up).GetSafeNormal();
                    // Footings emerge just above the local pool. The two
                    // basins are at different levels along the shortcut.
                    const double Water=Track.River?CRRiverCourse::WaterHeightCM(Bearing):0.;
                    const double Depth=Track.River?FMath::Max(455.,Bearing.Z-Water+95.):Z+290.;
                    auto M=[&](double X,double Y,double H){return Bearing+F*X+Axis*Y+Up*H;};
                    const FColor Dry(144,132,110),Stone(117,105,90),Damp(65,67,61),Edge(173,164,143);
                    struct FBand{double H,A,B;FColor C;};
                    const double Plinth=FMath::Min(Depth*.38,162.);
                    const FBand Bands[]={{-Depth,193.,267.,Damp},{-Depth+Plinth-31.,193.,267.,Damp},
                        {-Depth+Plinth-20.,186.,259.,Stone},{-Depth+Plinth-16.,168.,230.,Edge},
                        {-Depth+Plinth+16.,168.,230.,Stone},{-Depth+Plinth+22.,148.,193.,Dry},
                        {-Depth*.58,113.,144.,Dry},{-Depth*.54,112.,143.,Stone},
                        {-Depth*.54+4.,111.,142.,Dry},{-182.,95.,128.,Stone},
                        {-146.,98.,139.,Dry},{-110.,102.,176.,Dry},{-74.,107.,255.,Edge},
                        {-55.,119.,347.,Stone},{-49.,123.,377.,Dry},{-22.,123.,377.,Edge},
                        {-14.,112.,361.,Stone},{-14.,.01,.01,Stone}};
                    constexpr int Pieces=24;
                    auto Perimeter=[&](const FBand& B,int J){
                        const double T=J*2.*UE_DOUBLE_PI/Pieces,U=FMath::Cos(T),V=FMath::Sin(T);
                        const double Rho=1./FMath::Sqrt(FMath::Sqrt(U*U*U*U+V*V*V*V));
                        return M(B.A*U*Rho,B.B*V*Rho,B.H);};
                    for(int J=0;J<Pieces;J++)for(int K=1;K<UE_ARRAY_COUNT(Bands);++K){
                        auto& Bottom=Bands[K-1];auto& Top=Bands[K];
                        Concrete.Quad(Perimeter(Bottom,J),Perimeter(Top,J),
                            Perimeter(Bottom,J+1),Perimeter(Top,J+1),Bottom.C);
                    }
                    // Pair of elastomeric bearings under the continuous
                    // stringers. The dark layers sit between steel plates.
                    for(double Y:{-268.,268.})for(int J=0;J<10;J++){
                        auto Seat=[&](int K,double H,double Size){
                            const double T=K*.2*UE_DOUBLE_PI;return M(Size*FMath::Cos(T),Y+Size*FMath::Sin(T),H);};
                        for(int K=0;K<4;K++){
                            const double H=-14.+K*9.,Size=K==0||K==3?77.:63.;
                            Detail.Quad(Seat(J,H,Size),Seat(J,H+9.,Size),Seat(J+1,H,Size),Seat(J+1,H+9.,Size),K==0||K==3?Steel:Rubber);
                        }
                    }
                }
            }
            const double Left=Z,Right=NZ;
            auto Fence=[&](double Y,double NY,bool Inner)
            {
                const double Bottom=Inner||Track.River?Left-20.:-39., Bottom2=Inner||Track.River?Right-20.:-39.;
                const double Top=Left+97.,Top2=Right+97.;
                Wall.Quad(P(S,Y,Bottom),P(S,Y,Top),P(Next,NY,Bottom2),P(Next,NY,Top2),Dark,0,1,(Side<0)!=Inner);
                // Rolled steel corrugations and a bevelled concrete toe. Only
                // the continuous original wall participates in contact.
                const double Face=Inner?1.:-1.;
                auto A0=[&](double Depth,double H){return P(S,Y+Face*Depth,Left+H);};
                auto A1=[&](double Depth,double H){return P(Next,NY+Face*Depth,Right+H);};
                auto Skin=[&](double X0,double H0,double X1,double H1,FColor Tint){
                    Detail.Quad(A0(X0,H0),A0(X1,H1),A1(X0,H0),A1(X1,H1),Tint,0.,1.,(Side<0)!=Inner);
                };
                Skin(13.,0.,13.,16.,Steel);
                Skin(13.,16.,3.,23.,Silver);
                Skin(3.,23.,1.,38.,Dark);
                Skin(1.,38.,9.,45.,Steel);
                Skin(9.,45.,9.,61.,Silver);
                Skin(9.,61.,3.,68.,Galvanized);
                Skin(3.,68.,6.,72.,Steel);
                Skin(6.,72.,10.,76.,Silver);
                Skin(10.,76.,10.,91.,Silver);
                Skin(10.,91.,6.,97.,Galvanized);
                Skin(6.,97.,-4.,97.,Silver);
                Skin(-4.,97.,-4.,0.,Steel);
                if(Ramp){
                    // The edge strip is folded over the shoulder and runs
                    // continuously around both sides of the launch.
                    const FColor RailInk=(I/4)%2?FColor(166,28,12):FColor(198,180,138);
                    const auto Crown=[&](int K,bool Far){
                        const double Angle=K*UE_DOUBLE_PI*.2;
                        const double X=4.+16.*FMath::Cos(Angle),H=86.+16.*FMath::Sin(Angle);
                        return Far?A1(X,H):A0(X,H);
                    };
                    for(int32 K=0;K<10;++K)
                        Detail.Quad(Crown(K,false),Crown(K+1,false),Crown(K,true),Crown(K+1,true),
                            (I%16==3||I%16==4)?FColor(144,17,9):K==2?Galvanized:Silver,0.,1.,Face*Side>0.);
                    Skin(15.,13.,13.,26.,RailInk);
                    Skin(13.,26.,2.,32.,RailInk);
                    Skin(2.,32.,1.,35.,Steel);
                    Skin(43.,2.,38.,6.5,RailInk);
                    Skin(38.,6.5,17.,6.5,RailInk);
                    Skin(17.,6.5,14.,1.,Steel);
                }
                if(I%8==1){
                    const double T=FMath::Lerp(S,Next,.34);
                    auto Post=[&](double X,double H){return P(T,FMath::Lerp(Y,NY,.34)+Face*X,FMath::Lerp(Left,Right,.34)+H);};
                    Detail.Quad(A0(12.,18.),A0(12.,103.),Post(12.,18.),Post(12.,103.),Rubber,0.,1.,(Side<0)!=Inner);
                    Detail.Quad(A0(-4.,18.),A0(-4.,103.),A0(12.,18.),A0(12.,103.),Steel,0.,1.,(Side<0)!=Inner);
                    Detail.Quad(Post(-4.,18.),Post(12.,18.),Post(-4.,103.),Post(12.,103.),Steel,0.,1.,(Side<0)!=Inner);
                    Detail.Quad(A0(12.,103.),A0(-4.,103.),Post(12.,103.),Post(-4.,103.),Silver,0.,1.,(Side<0)!=Inner);
                    Paint.Quad(A0(13.,73.),A0(13.,91.),Post(13.,73.),Post(13.,91.),Lamp,0.,1.,(Side<0)!=Inner);
                }
                if(Ramp){
                    // Modulated edge stripes and a recessed tread strip
                    // stay below the arrows and follow the real crest.
                    Detail.Quad(A0(19.,3.),A0(101.,3.),A1(19.,3.),A1(101.,3.),Rubber,0.,1.,Face*Side<0.);
                    Paint.Quad(A0(46.,4.),A0(55.,4.),A1(46.,4.),A1(55.,4.),Lamp,0.,1.,Face*Side<0.);
                    if(I%2==0){
                        const FVector K=A1(85.,4.7)-A0(60.,4.7);
                        const FVector W=A0(82.,4.7)-A0(60.,4.7);
                        const FVector O=A0(60.,4.7);
                        Paint.Quad(O,O+W,O+K*.70,O+K*.70+W,Yellow,0.,1.,Face*Side<0.);
                    }
                }
            };
            Fence(A.Edge,B.Edge,false);
            if(S>=5000.&&Span-Next>6040.)Fence(R+10.,R+10.,true);
            if(S>=5000.&&Span-Next>6040.)
            {
                Wall.Quad(Lower(S,R+5.,-18.),Lower(S,R+5.,117.),Lower(Next,R+5.,-18.),Lower(Next,R+5.,117.),
                    Dark,0,1,Side<0);
                Detail.Quad(Lower(S,R+4.,116.),Lower(S,R-8.,116.),Lower(Next,R+4.,116.),Lower(Next,R-8.,116.),Silver,0.,1.,Side>0);
                Detail.Quad(Lower(S,R-8.,39.),Lower(S,R-8.,116.),Lower(Next,R-8.,39.),Lower(Next,R-8.,116.),Steel,0.,1.,Side<0);
                if(I%4<2)Detail.Quad(Lower(S,R-9.,44.),Lower(S+42.,R-9.,109.),Lower(Next,R-9.,44.),Lower(Next+42.,R-9.,109.),Yellow,0.,1.,Side<0);
                if(!Track.River)
                {
                    // The lane at the cascade sits on a retaining wall, with
                    // one rolling surface per side. Seal the gap above the
                    // lower barrier up to the underside of the raised lane.
                    auto Course=[&](double X,double H){return Lower(X,R+3.,H);};
                    if(FMath::Max(Left,Right)>106.){
                        const double H=FMath::Max(108.,Left+4.),K=FMath::Max(108.,Right+4.);
                        Concrete.Quad(Course(S,106.),Course(S,H),Course(Next,106.),Course(Next,K),
                            (I/9)%2?FColor(107,99,88):FColor(98,92,83),0,1,Side<0);
                        if(I%9==0){
                            Detail.Quad(Lower(S,R-1.,106.),Lower(S,R-1.,H),
                                Lower(S+16.,R-1.,106.),Lower(S+16.,R-1.,H),Steel,0,1,Side<0);
                        }
                        // Sloping buttress feet sit behind the solid crash
                        // rail. Horizontal band joints follow the height change.
                        if(FMath::Min(H,K)>198.){
                            auto FaceP=[&](double U,double Height,double Setback){
                                return Lower(S+50.*U,R-Setback,Height);
                            };
                            for(double Level=222.;Level<FMath::Min(H,K)-27.;Level+=124.)
                                Detail.Quad(FaceP(0.,Level,.5),FaceP(0.,Level+3.,.5),
                                    FaceP(1.,Level,.5),FaceP(1.,Level+3.,.5),Rubber,0.,1.,Side<0);
                            if(I%14==3){
                                const double Spans[]={-.39,-.27,1.27,1.39};
                                const double Depths[]={-3.,18.,18.,-3.};
                                for(int32 J=0;J<3;J++){
                                    auto Rib=[&](int32 W,bool Head){
                                        double U=Spans[W];
                                        const double Inset=Head?FMath::Lerp(.50,U,.58):U;
                                        return FaceP(Inset,Head?FMath::Lerp(H,K,Inset)-21.:109.,Head?Depths[W]*.24:Depths[W]);};
                                    Detail.Quad(Rib(J,false),Rib(J,true),Rib(J+1,false),Rib(J+1,true),J==1?FColor(132,116,94):Silver,0.,1.,Side<0.);
                                }
                            }
                            // A drainage chase and paired dark inlets cut into the
                            // foot of the wall above the old bumper line.
                            Detail.Quad(FaceP(0.,114.,2.),FaceP(0.,129.,2.),
                                        FaceP(1.,114.,2.),FaceP(1.,129.,2.),Steel,0.,1.,Side<0);
                            for(int Vent=0;Vent<3;++Vent)
                            {
                                const double V0=Vent/3.;
                                Detail.Quad(FaceP(V0,116.,3.),FaceP(V0,127.,3.),
                                    FaceP(V0+.21,116.,3.),FaceP(V0+.21,127.,3.),Rubber,0.,1.,Side<0);
                            }
                            // Yellow balustrade on the raised deck above the retaining wall.
                            for(double Above:{67.,124.})
                                Detail.Rod(Course(S,H+Above),Course(Next,K+Above),4.4,FColor(217,118,12));
                            if(I%4==0)Detail.Rod(Course(S,H-14.),Course(S,H+127.),5.3,FColor(198,107,9));
                            if(I%7==5||I%7==6){
                                auto Outlet=[&](int J,double F,double Depth){const double T=J*.2*UE_DOUBLE_PI;
                                    return FaceP(.5+F*.02*FMath::Cos(T),153.+F*FMath::Sin(T),Depth);};
                                for(int J=0;J<10;++J){
                                    Detail.Quad(Outlet(J,12.,1.),Outlet(J,8.,3.),Outlet(J+1,12.,1.),Outlet(J+1,8.,3.),Galvanized);
                                    Detail.Quad(Outlet(J,8.,2.),Outlet(J,.02,2.),Outlet(J+1,8.,2.),Outlet(J+1,.02,2.),Rubber);
                                }
                            }
                        }
                        Detail.Quad(Lower(S,R-4.,H-18.),Lower(S,R-4.,H),
                            Lower(Next,R-4.,K-18.),Lower(Next,R-4.,K),Dark,0,1,Side<0);
                    }
                }
                if(Track.River)
                {
                    if(!Ramp)Lines.Quad(P(S,R+38.,Left+4.),P(S,R+54.,Left+4.),P(Next,R+38.,Right+4.),P(Next,R+54.,Right+4.),Cream,0,1,Side<0);
                    if(I%20==0)for(double Y:{R+16.,R+1250.})
                    {
                        Strip(Detail,S,Y,Left+64.,Next,Y,Right+64.,63.,Dark,Y<R+50.);
                        Strip(Paint,S,Y-2.,Left+90.,Next,Y-2.,Right+90.,29.,Yellow,Y<R+50.);
                    }
                }
            }
            // Short strokes allow a crossing at either merge. A bright
            // diverging wedge marks the actual steel splitter in advance.
            const double Gap=FMath::Max(5000.-S,6040.-(Span-Next));
            if(Gap>0.&&Gap<1500.)
            {
                auto Mark=[&](double X,double Along,double Y){
                    return Lower(X,R+Y*FMath::SmoothStep(0.,1500.,1500.-Along),2.6);
                };
                const double EndGap=Gap+(S<5000.?S-Next:Next-S);
                for(double Y:{-1.,1.})
                    Lines.Quad(Mark(S,Gap,Y*91.),Mark(S,Gap,Y*109.),
                        Mark(Next,EndGap,Y*91.),Mark(Next,EndGap,Y*109.),Cream,0,1,Y*Side<0.);
                if(I%5==0)Lines.Quad(Mark(S,Gap,-87.),Mark(S,Gap,87.),
                    Mark(Next,EndGap,-87.),Mark(Next,EndGap,87.),Track.River?FColor(66,197,196):Yellow,0,1,Side<0.);
            }
            else if(Gap>1500.&&(I+900)%9<4&&A.Edge>R+95.)
                Lines.Quad(Lower(S,R-21.,2.),Lower(S,R-3.,2.),Lower(Next,R-21.,2.),Lower(Next,R-3.,2.),Cream,0,1,Side<0.);
            if(!Ramp&&FMath::Min(A.Edge,B.Edge)>R+60.)
            {
                Lines.Quad(P(S,A.Edge-52,Z+4),P(S,A.Edge-38,Z+4),
                    P(Next,B.Edge-52,NZ+4),P(Next,B.Edge-38,NZ+4),Cream,0,1,Side<0);
            }
        }
        // Retroreflective raised pavement markers set into the painted outer
        // border. They belong to the decorative sections, never the deck.
        for(double X=3080.;X<Span-3350.;X+=525.)
        {
            if(X>4850.&&X<8020.)continue;
            auto Puck=[&](double U,double V,double H){
                const auto Seat=Section(X+U);
                return P(X+U,Seat.Edge-45.+V,Seat.Height+H);
            };
            const auto Bezel=[&](double A,double B,double WA,double WB,double H,double K,FColor C)
            {
                Detail.Quad(Puck(A,-WA,H),Puck(A,WA,H),Puck(B,-WB,K),Puck(B,WB,K),C,0.,1.,Side<0.);
            };
            Bezel(-12.,-7.,11.,9.,4.1,7.8,Rubber);
            Bezel(-7.,6.,9.,9.,7.8,7.8,Steel);
            Bezel(6.,12.,9.,11.,7.8,4.1,Rubber);
            for(double Half:{-1.,1.})
                Detail.Quad(Puck(-12.,Half*11.,4.1),Puck(-7.,Half*9.,7.8),
                            Puck(12.,Half*11.,4.1),Puck(6.,Half*9.,7.8),Steel,0.,1.,Side*Half<0.);
            Paint.Quad(Puck(-11.9,-7.,4.7),Puck(-11.9,7.,4.7),Puck(-7.3,-7.,8.1),Puck(-7.3,7.,8.1),
                       Lamp,0.,1.,Side<0.);
        }
        // Twin chevrons on the narrowing return lane. A separate stroke
        // follows the shrinking outer edge while pointing at the main line.
        for(double X:{Span-4750.,Span-3760.,Span-2860.})
        {
            const double Width=Section(X).Edge-R;
            auto Ink=[&](double A,double V){
                return P(X+A,R+Width*.52+V,Section(X+A).Height+4.8);};
            for(double Dir:{-1.,1.})
            {
                const double Start=-86.+Dir*127.,StartY=Dir*151.+88.;
                const double DX=124.-Start,DY=-104.-StartY;
                const double Scale=18./FMath::Sqrt(DX*DX+DY*DY);
                const double U=-DY*Scale,V=DX*Scale;
                Lines.Quad(Ink(Start-U,StartY-V),Ink(Start+U,StartY+V),
                           Ink(124.-U,-104.-V),Ink(124.+U,-104.+V),Yellow,0.,1.,Side<0.);
            }
        }
        // Riveted expansion plate at the take-off edge, below the marked path.
        for(int J=0;J<10;++J){
            const double U=R+145.+J*98.;
            auto Plate=[&](double X,double Y){return P(X,U+Y,Section(X).Height+3.1);};
            Detail.Quad(Plate(7090.,0.),Plate(7090.,95.),Plate(7148.,0.),Plate(7148.,95.),Steel,0.,1.,Side<0);
            for(double Y:{5.,78.}){
                const FVector H=FVector::UpVector*1.1;
                Detail.Quad(Plate(7100.,Y)+H,Plate(7100.,Y+10.)+H,Plate(7110.,Y)+H,Plate(7110.,Y+10.)+H,Galvanized,0.,1.,Side<0);
            }
        }
        for(const double D0:{5350.,6000.,6640.})
        {
            const double Mid=R+FMath::Min(635.,(Section(D0).Edge-R)*.54);
            const auto Mark=[&](double Along,double Across){return P(Along,Mid+Across,Profile(Along,Span,R).Height+6.);};
            for(double Half:{-1.,1.})for(int K=0;K<6;++K)
            {
                auto V=[&](double J,double Shift){return Mark(D0+221.*J/6.+Shift,Half*365.*(1.-J/6.));};
                Detail.Quad(V(K,0.),V(K+1,0.),V(K,158.),V(K+1,158.),FColor(220,88,6),0.,1.,Half*Side>0.);
                Lines.Quad(V(K,158.),V(K+1,158.),V(K,178.),V(K+1,178.),Yellow,0.,1.,Half*Side>0.);
            }
        }
        if(Track.River)
        {
            // Paint follows the rise of the landing apron, with a matching trigger width.
            const FColor Aqua(51,233,247);
            auto Pad=[&](double X,double Y){return P(X,R+635.+Y,Section(X).Height+6.);};
            for(double X=PadStart;X<PadEnd;X+=100.)for(double Half:{-1.,1.})
                Paint.Quad(Pad(X,Half*494.),Pad(X,Half*520.),Pad(X+100.,Half*494.),Pad(X+100.,Half*520.),Aqua,0.,1.,Half*Side<0);
            for(double X=PadStart;X<PadEnd;X+=400.)for(double Half:{-1.,1.})
                Paint.Quad(Pad(X,Half*456.),Pad(X+210.,0.),Pad(X+122.,Half*456.),Pad(X+332.,0.),Aqua,0.,1.,Half*Side>0);
        }
        Deck.Send(Owner,Asphalt,true);
        Wall.Send(Owner,ConcreteMat?ConcreteMat:Surface,true,true);
        Detail.Send(Owner,Trim?Trim:Surface,false,true);
        Concrete.Send(Owner,ConcreteMat?ConcreteMat:Surface,false,true);
        Paint.Send(Owner,Decal?Decal:Surface,false);
        Lines.Send(Owner,Worn?Worn:Surface,false);
    }
}
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FForkContinuity,"CrashEscape.Foundry.Forks",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FForkContinuity::RunTest(const FString&)
{
    for(bool River:{false,true})
    {
        const FCRTrack Road(River);
        const double L=Road.Length(),R=River?1200.:1226.;
        for(int Index=0;Index<(River?2:1);++Index)
        {
            const auto Fork=Path(River,Index,L);
            const double Span=Fork.Span;
            TestEqual(TEXT("Merge is level"),Profile(Span,Span,R).Height,0.);
            TestEqual(TEXT("Tarmac at the jump lip"),Profile(7150.,Span,R).Height,285.);
            TestEqual(TEXT("Runout rejoins the landing"),Profile(7950.,Span,R).Height,234.);
            for(double S=7150.;S<7950.;S+=50.)
            {
                const double Drop=Profile(S,Span,R).Height-Profile(S+50.,Span,R).Height;
                TestTrue(TEXT("No reverse-facing cliff behind the jump"),Drop>=0.&&Drop<7.);
            }
            double MaxError=0.;
            for(double S=5000.;S<Span-6040.;S+=100.)
            {
                const auto State=Profile(S,Span,R);
                TestTrue(TEXT("The upper deck fits a truck"),State.Edge>R+1050.);
                for(const double Offset:{R+160.,R+635.,R+1065.})
                {
                    double Lane=0.;
                    const FVector P=Road.Point(Fork.Start+S,Fork.Sign*(Offset+(River?Separation(S,Span):0.)),State.Height+105.);
                    const double D=Road.Project(P,Lane);
                    MaxError=FMath::Max(MaxError,FMath::Abs(D-Fork.Start-S));
                    TestTrue(TEXT("Both routes keep the same gate index"),Road.InBranch(D/L,Lane));
                }
            }
            TestTrue(TEXT("No jump to a different segment"),MaxError<100.);
            if(River)
            {
                const double Mid=PadStart+600.,Y=Separation(Mid,Span)+1835.;
                TestTrue(TEXT("Pad follows landing lane"),OnBoostPad(Mid,Y,Span));
                TestFalse(TEXT("Lower road cannot trigger pad"),OnBoostPad(Mid,1050.,Span));
                TestFalse(TEXT("Ramp cannot trigger pad"),OnBoostPad(7000.,1835.,Span));
                double Length=0.;FVector Last=Road.Point(Fork.Start);
                for(double S=50.;S<=Span;S+=50.)
                {
                    const double Shift=Separation(S,Span)+1835.*FMath::SmoothStep(0.,5100.,S)*FMath::SmoothStep(0.,6050.,Span-S);
                    const auto P=Road.Point(Fork.Start+S,Fork.Sign*Shift,Profile(S,Span,R).Height);
                    Length+=FVector::Dist(P,Last);Last=P;
                }
                Length+=FVector::Dist(Last,Road.Point(Fork.Start+Span));
                AddInfo(FString::Printf(TEXT("CR_SPUR index=%d main=%.1fm branch=%.1fm"),Index+1,Span*.01,Length*.01));
                TestTrue(TEXT("Shortcut saves distance despite the ramp"),Length+850.<Span);
                TestTrue(TEXT("Daylight between river bridges"),Separation(.50*Span,Span)>2600.);
            }
        }
    }
    return true;
}
#endif
}
