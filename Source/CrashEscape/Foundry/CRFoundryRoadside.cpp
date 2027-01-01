#include "CRFoundryRoadside.h"
#include "CRStreetLamps.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/App.h"
#include "CRTrackFork.h"
#include "CRRaceTyreRail.h"
#include "CRMountainUV.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "CRFoundryRoad.h"
#include "CRFoundryRules.h"
#include "../CRGame.h"
#include "../CRMovingFleetData.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "TimerManager.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

namespace CRFoundryRoadside
{
namespace Detail
{
const FVector Plan(PlanScale,PlanScale,1.);
FVector Source(double S,double Side,double Up=0.)
{
    return CRFoundryRoad::Point(S,Side*PlanScale,Up)/Plan;
}
using CRFoundryRoad::Length;
constexpr uint32 Iron=0x202c40, Steel=0x465b70, Zinc=0x8c9aaa, Copper=0xb45230;
constexpr uint32 Ochre=0xffac2a, Ivory=0xffedc8, Rubber=0x22232c, Orange=0xff571a;

// All positions are in centimetres. X along the track, Y right, Z up.
// Batch a whole facade in one section with the baked scenery's vertex material.
struct FBatch
{
    FProcMeshSection Section;

    int32 Vertex(FVector P,FVector N,FColor Color)
    {
        const int32 Index=Section.ProcVertexBuffer.AddDefaulted();
        auto& V=Section.ProcVertexBuffer[Index];
        V.Position=P;
        V.Normal=N;
        V.Color=Color;
        const FVector Axis=FMath::Abs(N.Z)<.9?FVector::UpVector:FVector::RightVector;
        V.Tangent=FProcMeshTangent((Axis^N).GetSafeNormal(),false);
        Section.SectionLocalBox+=P;
        return Index;
    }
    static FColor Tint(uint32 Paint)
    {
        return FLinearColor::FromSRGBColor(FColor(uint8(Paint>>16),uint8(Paint>>8),uint8(Paint))).ToFColor(false);
    }
    // X and Y are half sides; their cross product is the outside normal.
    void Quad(FVector P,FVector X,FVector Y,uint32 Paint)
    {
        const FVector N=(X^Y).GetSafeNormal();
        const FColor C=Tint(Paint);
        const uint32 I=Vertex(P-X-Y,N,C);
        Vertex(P-X+Y,N,C);Vertex(P+X+Y,N,C);Vertex(P+X-Y,N,C);
        Section.ProcIndexBuffer.Append({I,I+1,I+2,I,I+2,I+3});
    }
    void Box(FVector P,FVector Size,uint32 Paint,FQuat Q=FQuat::Identity)
    {
        const FVector X=Q.GetAxisX()*(Size.X*.5),Y=Q.GetAxisY()*(Size.Y*.5),Z=Q.GetAxisZ()*(Size.Z*.5);
        Quad(P+X,Y,Z,Paint);Quad(P-X,Z,Y,Paint);
        Quad(P+Y,Z,X,Paint);Quad(P-Y,X,Z,Paint);
        Quad(P+Z,X,Y,Paint);Quad(P-Z,Y,X,Paint);
    }
    // Extrude an octagonal cross section with flat faces and chamfered
    // corners. The axis follows the two ends even on a graded shoulder.
    void Column(FVector A,FVector B,FVector Across,double X,double Y,double Trim,uint32 Ink)
    {
        const FVector Axis=(B-A).GetSafeNormal();
        const FVector V=(Axis^Across).GetSafeNormal(),U=V^Axis;
        const double Cut=FMath::Min(Trim,.8*FMath::Min(X,Y));
        const FVector2D Edge[]={{X-Cut,Y},{-X+Cut,Y},{-X,Y-Cut},{-X,-Y+Cut},
            {-X+Cut,-Y},{X-Cut,-Y},{X,-Y+Cut},{X,Y-Cut}};
        auto P=[&](int I){return U*Edge[I].X+V*Edge[I].Y;};
        const FColor Color=Tint(Ink);
        const uint32 Start=Section.ProcVertexBuffer.Num();
        for(int I=0;I<8;++I)
        {
            Vertex(A+P(I),-Axis,Color);Vertex(B+P(I),Axis,Color);
            const uint32 L=Start+2*I;
            if(I>1)Section.ProcIndexBuffer.Append({Start,L-2,L,Start+1,L+1,L-1});
        }
        for(int I=0;I<8;++I)
        {
            const FVector X0=P(I),X1=P((I+1)%8);
            Quad((A+B+X0+X1)*.5,(X1-X0)*.5,(B-A)*.5,Ink);
        }
    }

    void Beam(FVector A,FVector B,double Width,uint32 Paint)
    {
        Box((A+B)*.5,{(B-A).Size(),Width,Width},Paint,(B-A).ToOrientationQuat());
    }
    void Tube(FVector A,FVector B,double R,uint32 Paint,double EndRadius=0.,int32 Sides=10)
    {
        const FVector Axis=(B-A).GetSafeNormal();
        FVector U,V;
        Axis.FindBestAxisVectors(U,V);
        V=Axis^U;
        if(!EndRadius)EndRadius=R;
        const uint32 Start=Vertex(A,-Axis,Tint(Paint));
        Vertex(B,Axis,Tint(Paint));
        const double Slope=(R-EndRadius)/(B-A).Size();
        const FColor Color=Tint(Paint);
        for(int32 I=0;I<Sides;++I)
        {
            const double T=(2.*PI*I)/Sides;
            const FVector Normal=U*FMath::Cos(T)+V*FMath::Sin(T);
            const FVector N=(Normal+Axis*Slope).GetSafeNormal();
            const uint32 J=Vertex(A+Normal*R,N,Color);
            Vertex(B+Normal*EndRadius,N,Color);
            Vertex(A+Normal*R,-Axis,Color);Vertex(B+Normal*EndRadius,Axis,Color);
            const uint32 K=Start+2+4*((I+1)%Sides);
            Section.ProcIndexBuffer.Append({J,J+1,K+1,J,K+1,K,Start,J+2,K+2,Start+1,K+3,J+3});
        }
    }

    UProceduralMeshComponent* Install(AActor* Owner,UMaterialInterface* Material,FName Label,
                        const FTransform& Pose,float Distance,bool bLoose=false)
    {
        auto* Mesh=NewObject<UProceduralMeshComponent>(Owner,Label,RF_Transient);
        Mesh->SetMobility(bLoose?EComponentMobility::Movable:Owner->GetRootComponent()->Mobility.GetValue());
        Mesh->SetupAttachment(Owner->GetRootComponent());
        Mesh->SetRelativeTransform(Pose);
        Mesh->SetCollisionProfileName(TEXT("NoCollision"));
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->BodyInstance.bAutoWeld=false;
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetReceivesDecals(false);
        Mesh->SetCullDistance(Distance);
        Mesh->bAffectDistanceFieldLighting=false;
        Mesh->bAffectDynamicIndirectLighting=false;
        Mesh->SetCastShadow(true);
        Mesh->SetMaterial(0,Material);
        Section.bEnableCollision=false;
        Mesh->SetProcMeshSection(0,Section);
        Mesh->RegisterComponent();
        return Mesh;
    }
};

// Buildings in the original pit and rolling-mill sets are upright even on a grade.
// Derive the frame from the same road normal used by the baked buildings.
FTransform Building(double S,double Side=0.)
{
    const FVector Origin=Source(S,Side);
    const FVector Forward=(Source(S,Side+100.)-Origin)^FVector::UpVector;
    return FTransform(Forward.ToOrientationQuat(),Origin*Plan,Plan);
}

// The original pipe rails sit behind the physical road edge. Add a continuous
// folded steel face and a concrete shoe, sharing stations with the collision strip.
// A short section per batch keeps the far side of the pass out of the draw list.
void PassRails(AActor* Owner,UMaterialInterface* Mat,const FCRTrack& Road)
{
    const bool Scanned=Owner->ActorHasTag(CRRaceTyreRail::ScanTag);
    constexpr int32 Rows=2060,Chunk=103;
    const double Step=Road.Length()/Rows;
    for(int32 First=0;First<Rows;First+=Chunk)
    {
        FBatch Rail,Fasteners;
        for(int32 I=First;I<First+Chunk;++I)
        {
            const double T=(I+.5)/Rows,D=I*Step;
            const bool Tunnel=T>.625&&T<.706;
            const bool Pits=T<.066||T>.966;
            for(int32 Side:{-1,1})
            {
                if(CRTrackFork::Opening(false,false,T,Road.Length())==Side)continue;
                auto P=[&](double S,double R,double Z){return Road.Point(S,Side*R,Z);};
                auto Fold=[&](double R0,double Z0,double R1,double Z1,uint32 Color)
                {
                    const FVector A=P(D,R0,Z0),B=P(D,R1,Z1),C=P(D+Step,R1,Z1),E=P(D+Step,R0,Z0);
                    const FVector N=(((C-A)^(B-A))*double(Side)).GetSafeNormal();
                    const auto Tint=FBatch::Tint(Color);
                    const uint32 K=Rail.Vertex(A,N,Tint);
                    Rail.Vertex(Side>0?B:E,N,Tint);Rail.Vertex(C,N,Tint);Rail.Vertex(Side>0?E:B,N,Tint);
                    Rail.Section.ProcIndexBuffer.Append({K,K+1,K+2,K,K+2,K+3});
                };
                Fold(1226.,-31.,1226.,14.,I%16<8?0x554f49:0x5d5652);
                Fold(1226.,14.,1235.,24.,0xafa596);
                Fold(1235.,24.,1289.,24.,0x908679);
                Fold(1289.,24.,1289.,-31.,0x524f4e);
                if(Tunnel||(Scanned?!CRRaceTyreRail::PitOrTunnel(T):CRRaceTyreRail::Bay(CRRaceTyreRail::ETrack::Pass,I,Side)))continue;
                const FVector Forward=Road.Rotation(D).Vector().GetSafeNormal2D();
                const FVector R=FVector::UpVector^Forward;
                auto Open=[&](double Fraction)
                {
                    if(Fraction>.625&&Fraction<.706)return true;
                    return CRTrackFork::Opening(false,false,Fraction,Road.Length())==Side;
                };
                const bool End=Open(T+1./Rows),Start=Open(T-1./Rows);
                if(Start||End)
                {
                    const double At=End?D+Step-10.:D+10.;
                    Rail.Column(P(At,1257.,-29.),P(At,1257.,28.),R,29.,13.,8.,0x918a7f);
                    Rail.Tube(P(At,1257.,26.),P(At,1257.,100.),29.,Steel,29.,14);
                    Rail.Tube(P(At,1257.,49.),P(At,1257.,78.),30.,Ochre,30.,14);
                    Rail.Tube(P(At,1257.,96.),P(At,1257.,104.),30.,Zinc,28.,14);
                    Rail.Tube(P(At,1257.,104.),P(At,1257.,105.),22.,Iron,22.,14);
                }
                // Continuous rolled cap at the same elevation as the physical rail.
                Fold(1260.,91.,1234.,95.,Iron);
                Fold(1234.,95.,1234.,101.,Steel);
                Fold(1234.,101.,1241.,104.,Zinc);
                Fold(1241.,104.,1260.,104.,Steel);
                Fold(1260.,104.,1260.,91.,Iron);
                if(Pits)
                {
                    if(I%4==0)
                    {
                        Rail.Column(P(D,1249.,54.),P(D,1249.,95.),Forward,9.,12.,4.,Iron);
                        Rail.Box(P(D,1249.,60.),{31.,24.,7.},Steel,Forward.ToOrientationQuat());
                    }
                    Fold(1235.,24.,1235.,52.,0x797977);
                    Fold(1235.,52.,1242.,58.,0xbab5a8);
                    Fold(1242.,58.,1290.,58.,0xaaa59c);
                    Fold(1290.,58.,1290.,24.,0x545353);
                    continue;
                }
                // W-shaped rail. The two horizontal folds catch the sunset.
                Fold(1248.,36.,1232.,40.,0x384459);
                Fold(1232.,40.,1228.,44.,0x607286);
                Fold(1228.,44.,1228.,53.,0x94a1a7);
                Fold(1228.,53.,1241.,59.,0xc4c8c6);
                Fold(1241.,59.,1241.,63.,0x5c6978);
                Fold(1241.,63.,1232.,66.,0x495767);
                Fold(1232.,66.,1228.,70.,0x566981);
                Fold(1228.,70.,1228.,79.,0x9caab5);
                Fold(1228.,79.,1249.,86.,0xd0cdc0);
                Fold(1249.,86.,1248.,36.,0x394252);
                if(I%4==0)
                {
                    const FQuat Q=Forward.ToOrientationQuat();
                    Rail.Column(P(D,1258.,24.),P(D,1258.,98.),Forward,11.,13.,4.,Iron);
                    // Chamfered short concrete plinth with a steel sole plate.
                    const auto Base=P(D,1260.,24.);
                    auto Corner=[&](int K,double Size,double H){
                        return Base+Forward*((K==0||K==3)?Size:-Size)+R*(K<2?Size:-Size)+FVector::UpVector*H;};
                    for(int K=0;K<4;++K)
                    {
                        const int Next=(K+1)%4;
                        const auto A=Corner(K,25.,-.7),B=Corner(Next,25.,-.7);
                        const auto C=Corner(K,19.,10.),E=Corner(Next,19.,10.);
                        const auto N=((B-A)^(C-A)).GetSafeNormal();
                        const auto Color=FBatch::Tint(0x9f9689);
                        const uint32 V=Rail.Vertex(A,N,Color);
                        Rail.Vertex(C,N,Color);Rail.Vertex(E,N,Color);Rail.Vertex(B,N,Color);
                        Rail.Section.ProcIndexBuffer.Append({V,V+1,V+2,V,V+2,V+3});
                    }
                    Rail.Box(P(D,1260.,35.),{39.,39.,3.},Steel,Q);
                    if(I%8==0)
                    {
                        Fasteners.Box(P(D,1235.,61.),{27.,8.,12.},Iron,Q);
                        Fasteners.Box(P(D,1230.,61.),{21.,4.,8.},Orange,Q);
                    }
                    else Fasteners.Tube(P(D,1242.,61.),P(D,1233.,61.),4.3,Zinc,4.,6);
                    if(I%12==0)
                    {
                        Rail.Box(P(D,1245.,94.),{48.,30.,26.},Iron,Q);
                        Rail.Box(P(D,1229.,98.),{35.,4.,12.},Side==1?Orange:Ochre,Q);
                        Rail.Box(P(D,1229.,103.),{33.,4.6,2.4},Ivory,Q);
                    }
                }
            }
        }
        Rail.Install(Owner,Mat,FName(*FString::Printf(TEXT("FP_Shoulder_%02d"),First/Chunk)),FTransform::Identity,28700.);
        if(Fasteners.Section.ProcIndexBuffer.Num())
            Fasteners.Install(Owner,Mat,FName(*FString::Printf(TEXT("FP_Splices_%02d"),First/Chunk)),FTransform::Identity,7600.f)->SetCastShadow(false);
    }
}

// The upper road occupies the old right upright of checkpoint 02.
// Anchor the board on the river side, entirely clear of the driving lane.
// The painted face is retained at its original FP01 mount.
void Cantilever(AActor* Owner,UMaterialInterface* Material)
{
    const FVector Origin=CRFoundryRoad::Point(CRFoundryRules::Gates[1]*Length());
    const FVector F=CRFoundryRoad::Rotation(CRFoundryRules::Gates[1]*Length()).Vector().GetSafeNormal2D();
    const FVector Z=FVector::UpVector,R=Z^F;
    auto P=[&](double X,double Y,double H){return Origin+F*X+R*Y+Z*H;};
    FBatch Batch;
    Batch.Column(P(0,-1410,-385),P(0,-1410,140),F,134.,113.,26.,0x786759);
    Batch.Column(P(0,-1410,112),P(0,-1410,142),F,145.,121.,18.,Iron);
    Batch.Column(P(0,-1410,141),P(0,-1410,820),F,89.,68.,19.,Steel);
    Batch.Column(P(0,-1410,798),P(0,-1410,841),F,101.,79.,22.,Iron);
    for(double X:{-92.,92.})
    {
        Batch.Column(P(X,-1410,165),P(X,-1410,509),R,35.,8.,5.,Iron);
        Batch.Column(P(X,-1410,256),P(X,-1410,481),R,14.,10.,4.,Ochre);
    }
    for(double H:{550.,754.})
    {
        Batch.Column(P(0,-1410,H),P(0,659.,H),F,53.,16.,7.,Iron);
        Batch.Column(P(-49,-1410,H),P(-49,659.,H),F,9.,8.,5.,Zinc);
        Batch.Column(P(0,-1410,H-30.),P(0,-1410,H+30.),F,102.,86.,15.,Ochre);
    }
    Batch.Column(P(0,-1410,316),P(0,-933,552),F,41.,31.,12.,Iron);
    Batch.Column(P(0,-1410,815),P(0,-749,759),F,31.,14.,7.,Steel);
    for(int I=0;I<5;++I)
    {
        const double Y=-1370.+145.*I;
        Batch.Beam(P(0,Y,I%2?744.:562.),P(0,Y+145.,I%2?562.:744.),26.,Steel);
    }
    Batch.Column(P(-5.,-661.,650.),P(-5.,661.,650.),F,51.,107.,12.,0x1e2c40);
    for(double Side:{-1.,1.})
    {
        Batch.Column(P(-13.,650.*Side,534.),P(-13.,650.*Side,770.),F,62.,12.,6.,Steel);
        Batch.Column(P(-18.,650.*Side,598.),P(-18.,650.*Side,707.),F,61.,14.,7.,Ochre);
    }
    Batch.Install(Owner,Material,TEXT("FP_RiverCheckpoint"),FTransform::Identity,42000.f);
}

#include "CRFoundryLandmarks.inl"

void Paddock(AActor* Owner,UMaterialInterface* Mat)
{
    const auto Pit=Building(0.);
    FBatch Bays,Office;
    // Five 26 m pit bays. Recessed roll-up doors, hose drops, lintel and
    // support for the inspection balcony. Keep sector numbers unobscured.
    for(int32 I=0;I<5;I++)
    {
        const double X=-2800.+2600.*I;
        for(double K:{-1.,1.})
        {
            const double Door=X+K*885.;
            for(double Edge:{-370.,370.})
                Bays.Box({Door+Edge,-1450,234},{14,32,466},Iron);
            Bays.Column({Door-362.,-1444,20},{Door+362.,-1444,20},FVector::RightVector,18.5,14.5,6.,Steel);
            Bays.Box({Door,-1423,23},{706,9,6},Zinc);
            const double Post=X+476.*K;
            Bays.Beam({Post,-1414,369},{Post,-1344,474},21,Steel);
            Bays.Column({Post,-1399,299},{Post,-1378,299},FVector::ForwardVector,23.,46.,5.,Iron);
            Bays.Box({Post,-1375,306},{33,10,57},Copper);
            Bays.Box({Post,-1368,317},{22,5,11},Ivory);
            for(double H:{289.,302.})Bays.Tube({Post,-1370,H},{Post,-1365,H},4.,H<300.?Rubber:Ochre);
            Bays.Tube({Post,-1384,339},{Post,-1384,466},7,Zinc);
            Bays.Tube({Post,-1384,220},{Post,-1384,260},7,Steel);
            Bays.Tube({Post,-1384,213},{Post,-1384,228},10,Ochre);
            Bays.Tube({Post,-1384,210},{Post,-1418,199},6,Iron);
        }
        // Recessed inspection windows and warm task lights behind the guard rail.
        for(int Pane=0;Pane<9;++Pane){
            const double U=X-1104.+Pane*276.;
            Bays.Box({U,-1435,658},{276,12,203},Iron);
            Office.Box({U,-1426,657},{251,6,171},(Pane+I*3)%5==0?0xd89853:0x263e55);
            Bays.Box({U,-1418,691},{264,7,9},Steel);
            Bays.Box({U,-1418,658},{9,7,191},Steel);
            if(Pane%3==1)
            {
                Bays.Column({U-91.,-1372,555.},{U+91.,-1372,555.},FVector::RightVector,15.,9.,5.,Iron);
                for(double D:{-66.,66.})Bays.Beam({U+D,-1432,584},{U+D,-1372,555},9.,Steel);
                Office.Box({U,-1372,545},{161,16,6},0xffbd6a);
            }
        }
        // Just below the windows, above the toe board of the balcony.
        Bays.Tube({X-1300,-1336,518},{X+1300,-1336,518},9,Copper);
        for(double Offset:{-1290.,-476.,476.,1262.})
        {
            Bays.Box({X+Offset,-1354,522},{18,43,32},Steel);
            Bays.Tube({X+Offset-7.,-1336,518},{X+Offset+7.,-1336,518},12,Zinc);
        }
    }
    if(auto* Lit=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CircuitGlass.M_CircuitGlass")))
        Office.Install(Owner,Lit,TEXT("FP_PitOffice"),Pit,18200);
    Bays.Install(Owner,Mat,TEXT("FP_PitSystems"),Pit,18200);

    // Inbound view from gate 04: close off the bare end of the garage
    // and carry the stair stringers down the exposed grandstand gable.
    FBatch Ends;
    Ends.Box({-4167,-2320,235},{39,1180,477},Steel);
    Ends.Box({-4192,-2340,207},{17,630,418},Iron);
    for(int32 I=0;I<12;++I)
        Ends.Box({-4204,-2340,22.+I*33.},{11,584,30},I%2?0x687385:0x788392);
    for(double Y:{-2840.,-2660.,-2020.,-1760.})
    {
        Ends.Box({-4200,Y,242},{51,31,489},Iron);
        Ends.Box({-4223,Y,79},{21,38,161},Ochre);
    }
    Ends.Box({-4245,-2340,457},{153,812,34},Iron);
    Ends.Box({-4324,-2340,455},{10,818,12},Ochre);
    for(double Y:{-2610.,-2070.})Ends.Beam({-4224,Y,335},{-4301,Y,443},16,Steel);
    for(int32 I=0;I<7;++I)
    {
        const double Y=-2784.+I*203.;
        Ends.Box({-4158,Y,734},{28,193,305},0x383549);
        Ends.Box({-4182,Y-98,734},{28,18,344},Steel);
        Ends.Box({-4174,Y,818},{14,181,103},I%3?0xc68a61:0x87615c);
        Ends.Box({-4186,Y,757},{36,202,15},Iron);
    }
    Ends.Box({-4171,-2175,568},{57,1412,27},Zinc);
    Ends.Box({-4171,-2175,923},{64,1412,33},Iron);
    // The approach looks down the full length of the service hall. Carry
    // its vaulted roof past the wall, with a glazed clerestory at the end.
    constexpr double Radius=1195.,Sweep=.712;
    const FVector Origin(-4264.,-2170.,97.);
    const FVector Z=FVector::UpVector,R=FVector::RightVector,F=FVector::ForwardVector;
    auto Cap=[&](double A){return Origin+Radius*(Z*FMath::Cos(A)+R*FMath::Sin(A));};
    for(int I=0;I<20;++I)
    {
        const auto A=Cap(-Sweep+I*Sweep*.1),B=Cap(-Sweep+(I+1)*Sweep*.1);
        Ends.Quad((A+B)*.5+F*1730.,F*1733.,(B-A)*.502,I%2?0x4e5669:0x575e6d);
        Ends.Quad((A+B)*.5+F*1730.-Z*8.,(B-A)*.502,F*1733.,Iron);
        if(I%2==0)Ends.Beam(A,A+F*3458.,12.,Steel);
        // Close both ends against the exact roof curve. No exposed square
        // window tops beyond the rim when approaching at an oblique angle.
        for(double X:{-4211.,-814.})
        {
            const bool Front=X< -4000.;
            const auto WallColour=FBatch::Tint(Front?(I%3?0xcb914f:0xe6b06c):Steel);
            const auto N=Front?-F:F;
            const uint32 V=Ends.Vertex({X,A.Y,935.},N,WallColour);
            Ends.Vertex({X,B.Y,935.},N,WallColour);
            Ends.Vertex({X,B.Y,B.Z},N,WallColour);
            Ends.Vertex({X,A.Y,A.Z},N,WallColour);
            if(Front)Ends.Section.ProcIndexBuffer.Append({V,V+1,V+2,V,V+2,V+3});
            else Ends.Section.ProcIndexBuffer.Append({V,V+2,V+1,V,V+3,V+2});
        }
        Ends.Beam({-4250.,A.Y,938.},A,14.,Iron);
    }
    for(double X:{0.,374.,1292.,2210.,3128.,3457.})
        PassBend(Ends,Origin+F*X,Z,R,Radius,X==0.?37.:16.,-Sweep,2.*Sweep,Iron,20);
    Ends.Box({-4254.,-2170.,966.},{77.,1490.,64.},Steel);
    for(double S:{-1.,1.})
    {
        Ends.Beam({-4255.,-2170.,1257.},{-4255.,-2170.+S*237.,950.},47.,Iron);
        Ends.Beam({-4255.,-2170.+S*237.,950.},{-4255.,-2170.+S*492.,1172.},46.,Iron);
        const auto C=FVector(-4211.,-2170.+S*710.,0.);
        Ends.Column(C,C+Z*944.,F,92.,76.,16.,0xa99a87);
        Ends.Column(C+Z*180.,C+Z*360.,F,94.,78.,16.,0xad3328);
        Ends.Column(C,C+Z*137.,F,113.,97.,16.,0x746963);
        Ends.Column(C+Z*556.,C+Z*596.,F,104.,87.,16.,Steel);
        Ends.Box({-2534.,-2170.+S*775.,955.},{3470.,39.,126.},Steel);
        const auto Lamp=C-F*107.+Z*463.;
        Ends.Box(Lamp+F*16.,{34.,90.,125.},Iron);
        Ends.Tube(Lamp-Z*44.,Lamp+Z*44.,35.,0xffb443,35.,12);
        for(double H:{-47.,0.,47.})Ends.Tube(Lamp+Z*H,Lamp+Z*(H+6.),38.,Iron,38.,12);
        const auto Post=FVector(-4349.,-2340.+S*339.,0.);
        for(double Y:{-42.,42.})Ends.Tube(Post+Y*R,Post+Y*R+Z*111.,13.,0xc63821,13.,9);
        PassBend(Ends,Post+Z*111.,R,Z,42.,13.,0.,UE_DOUBLE_PI,0xc63821,9);
    }
    for(double Y:{-2640.,-2474.})
    {
        const double Top=Y< -2500.?1492.:1412.;
        Ends.Tube({-3540.,Y,1170.},{-3540.,Y,Top},51.,Steel,48.,14);
        Ends.Tube({-3540.,Y,Top-51.},{-3540.,Y,Top-10.},57.,Iron,57.,14);
        Ends.Tube({-3540.,Y,Top-10.},{-3540.,Y,Top+6.},75.,Zinc,72.,14);
    }
    for(int32 I=0;I<4;++I)
    {
        const double Y=1412.+346.*I;
        const double H=228.+176.*I;
        Ends.Box({-5015,Y,H*.5-184},{51,44,H+368},Steel);
        Ends.Box({-5017,Y,11},{68,86,111},0x786c67);
        Ends.Box({-5017,Y,76},{80,94,25},Iron);
        Ends.Beam({-5026,Y,H-44.},{-5026,Y+343.,72.},23,Steel);
        Ends.Box({-5033,Y,H-33.},{19,66,79},Ochre);
    }
    Ends.Beam({-5022,1355,191},{-5022,2800,927},39,Iron);
    Ends.Beam({-5026,1355,161},{-5026,2800,897},12,Ochre);
    Ends.Box({-5019,2798,263},{61,54,1331},Steel);
    Ends.Box({-5022,2120,70},{57,1432,36},Steel);
    Ends.Install(Owner,Mat,TEXT("FP_PaddockGable"),Pit,22400);
}

void PumpStation(AActor* Owner,UMaterialInterface* Material)
{
    // At 25% the two charge pipes from the elevated trestle terminate
    // above bare terrain. Build a pump room at their actual common foot.
    FBatch Pump;
    Pump.Box({0,0,-184},{856,1020,350},0x746966);
    Pump.Column({0,0,-13},{0,0,31},FVector::ForwardVector,431.,515.,43.,0xa69282);
    Pump.Column({0,0,27},{0,0,429},FVector::ForwardVector,355.,480.,22.,Steel);
    Pump.Column({0,0,412},{0,0,454},FVector::ForwardVector,399.,508.,27.,Iron);
    Pump.Column({0,0,451},{0,0,465},FVector::ForwardVector,408.,515.,29.,Copper);
    for(double X:{-343.,0.,343.})
    {
        Pump.Box({X,-485,230},{29,41,390},Iron);
        Pump.Box({X,-498,61},{51,54,93},Zinc);
        Pump.Beam({X,-495,330},{X,-545,439},14,Zinc);
    }
    for(double Sign:{-1.,1.})
    {
        const double X=166.*Sign;
        Pump.Box({X,-485,234},{260,32,271},Iron);
        for(int32 I=0;I<9;I++)
            Pump.Box({X,-510,120.+27.*I},{243,34,11},Zinc,FQuat(FVector::ForwardVector,.35));
        Pump.Box({X,-519,397},{165,22,12},Ochre);
    }
    // Main rises through a flashed roof collar. The charge line has two
    // coincident risers in the reference, so they share a single gland.
    Pump.Tube({0,0,462},{0,0,492},117,Iron,0.,16);
    Pump.Tube({0,0,492},{0,0,525},95,Zinc,0.,16);
    for(double Z:{563.,1023.})Pump.Tube({0,0,Z},{0,0,Z+29},88,Copper,0.,16);
    for(double Y:{-387.,387.})
    {
        Pump.Box({-375,Y,224},{48,44,414},Iron);
        Pump.Box({-392,Y,90},{32,49,139},Ochre);
    }
    Pump.Box({-385,0,204},{80,502,365},Iron);
    for(int32 I=0;I<10;I++)Pump.Box({-424,0,50.+I*33.},{16,467,29},0x697684);
    Pump.Box({-433,0,397},{84,526,22},Steel);
    Pump.Box({-476,0,393},{9,388,10},Ivory);
    Pump.Install(Owner,Material,TEXT("FP_ChargePump"),Building(.2592*Length(),2200.),21600);

    // Utility pipes beneath the existing steam main, at the exact column
    // spacing of the pressure farm. Leave the bypass, receiver and stairs free.
    FBatch Rack;
    const auto Mount=[](int32 I,double Height){return Source((.497+I*.0076)*Length(),1284.,Height);};
    for(int32 I=6;I<16;I++)
    {
        if(I==8||I==9)continue;
        const FVector Base=Mount(I,336.);
        const FVector Out=(Source((.497+I*.0076)*Length(),1425.,336.)-Base);
        Rack.Beam(Base,Base+Out,20,Iron);
        Rack.Beam(Base,Base+Out-FVector(0,0,97),14,Steel);
        Rack.Tube(Base,Base+FVector(0,0,137),9.,Zinc);
        Rack.Tube(Base+FVector(0,0,122),Base+FVector(0,0,141),14.,Steel,12.);
        for(double H:{367.,411.})
        {
            const FVector P=Mount(I,H);
            const uint32 C=H<400.?Copper:Zinc;
            if(I<15&&I!=7)
            {
                const FVector Q=Mount(I+1,H);
                Rack.Tube(P,Q,14,C);
                const FVector A=(Q-P).GetSafeNormal();
                Rack.Tube(P-13.*A,P+16.*A,18,Iron);
            }
            if(I==6||I==7||I==10||I==15)
            {
                const FVector K=P+Out*1.23;
                Rack.Tube(P,K,14,C);
                Rack.Tube(K-Out*.09,K+Out*.04,19.,Iron);
                Rack.Tube(K+Out*.04,K+Out*.08,14.,Zinc,11.);
            }
        }
    }
    Rack.Install(Owner,Material,TEXT("FP_ServiceRack"),FTransform(FQuat::Identity,FVector::ZeroVector,Plan),18000);
}

void Gallery(AActor* Owner,UMaterialInterface* Material)
{
    FBatch Sides;
    // Open approaches of the roller gallery. The existing rail ends at
    // 62.5% and resumes at 70.5%. Fill the exposed abutments visually.
    for(double Sign:{-1.,1.})for(bool Exit:{false,true})
    {
        auto At=[&](double T,double Z)
        {
            const double R=Exit?FMath::Lerp(.705,.69765,T):FMath::Lerp(.625,.633,T);
            return Source(R*Length(),Sign*(1023.+T*116.),Z);
        };
        for(int32 I=0;I<=4;++I)
        {
            const double T=I*.25;
            const auto Axis=(At(T+.04,0)-At(T-.04,0)).ToOrientationQuat();
            Sides.Box(At(T,7),{44,52,204},Steel,Axis);
            Sides.Box(At(T,94),{46,54,36},Ochre,Axis);
            if(!I)continue;
            for(double H:{40.,96.})
                Sides.Beam(At(T-.25,H),At(T,H),19,H<50.?Steel:Zinc);
            Sides.Beam(At(T-.25,-29),At(T,-29),80,0x897672);
        }
    }
    Sides.Install(Owner,Material,TEXT("FP_GalleryAprons"),FTransform(FQuat::Identity,FVector::ZeroVector,Plan),15700);
}

enum class EMarker : uint8 { Cone,Post,Panel };
struct FGroup
{
    double Fraction,Side,Pitch;
    EMarker Type;
    int32 Count;
};
// Outside of each bend, never on a gate, pickup, launch lane, trap or bridge.
constexpr FGroup Groups[]={
    {.223,-1.,483.,EMarker::Cone,3},     // loading yard
    {.327, 1.,625.,EMarker::Post,3},     // mill exit
    {.307, 1.,494.,EMarker::Panel,2},    // overhead conveyor
    {.594,-1.,553.,EMarker::Cone,3},     // tank farm exit
    {.620,-1.,438.,EMarker::Post,3},     // roller gallery approach
    {.788, 1.,548.,EMarker::Panel,2},    // left hairpin
    {.900,-1.,460.,EMarker::Cone,3}      // back straight
};

constexpr FGroup RiverGroups[]={
    {.067,-1.,490.,EMarker::Cone,3},
    {.337,-1.,620.,EMarker::Post,3},
    {.358,-1.,507.,EMarker::Panel,2},
    {.445, 1.,515.,EMarker::Cone,3},
    {.605,-1.,560.,EMarker::Post,3},
    {.631,-1.,510.,EMarker::Panel,2},
    {.841,-1.,490.,EMarker::Cone,3}
};

FVector HalfSize(EMarker Type)
{
    if(Type==EMarker::Panel)return {19,33,49};
    if(Type==EMarker::Post)return {17,17,45};
    return {22,22,38};
}

void Shape(FBatch& Batch,EMarker Type,double Side)
{
    if(Type==EMarker::Cone)
    {
        Batch.Box({0,0,3},{44,44,6},Rubber);
        Batch.Tube({0,0,5},{0,0,10},20,Orange,18,12);
        // Frustum with continuous taper through the reflective bands.
        constexpr double Rings[]={10,30,41,53,64,76};
        for(int32 J=1;J<6;J++)
        {
            const double A=Rings[J-1],B=Rings[J];
            Batch.Tube({0,0,A},{0,0,B},20.-A*.20,J%2?Orange:Ivory,20.-B*.20,12);
        }
        Batch.Tube({0,0,76},{0,0,76.4},3,Rubber);
    }
    else if(Type==EMarker::Post)
    {
        Batch.Tube({0,0,0},{0,0,8},17,Rubber,14);
        Batch.Tube({0,0,8},{0,0,14},11,Iron,8);
        Batch.Tube({0,0,14},{0,0,53},8,Orange);
        Batch.Tube({0,0,53},{0,0,66},8,Ivory);
        Batch.Tube({0,0,66},{0,0,73},8,Orange);
        Batch.Tube({0,0,73},{0,0,84},8,Ivory);
        Batch.Tube({0,0,84},{0,0,90},8,Orange,6);
    }
    else
    {
        Batch.Box({0,0,5},{38,66,10},Rubber);
        Batch.Box({0,0,50},{9,49,90},Ivory);
        for(double Z:{26.,50.,74.})
            Batch.Box({-4.9,0,Z},{2,49,12},Orange,FQuat(FVector::ForwardVector,Side*.4));
        Batch.Box({0,0,93},{12,53,8},Iron);
    }
}

constexpr double Edge=888.*PlanScale;
struct FMarker
{
    TWeakObjectPtr<UPrimitiveComponent> Mesh;
    FVector Center;
    FVector Half;
    double Side;
};

bool Touched(const FBox& Car,const FVector& Before,const FVector& Now)
{
    return Car.IsInsideOrOn(Now)||FMath::LineBoxIntersection(Car,Before,Now,Now-Before);
}

// Resting markers have no physics shape, traces or overlaps. A moving car
// supplies the momentum exactly once. Only the road and rail can stop debris.
void Scatter(AActor* Owner,const FMarker& Marker,FVector Velocity)
{
    auto* Skin=Marker.Mesh.Get();
    if(!Skin)return;
    const auto Q=Skin->GetComponentQuat();
    auto* Body=NewObject<UBoxComponent>(Owner,NAME_None,RF_Transient);
    Body->SetMobility(EComponentMobility::Movable);
    Body->SetWorldLocationAndRotation(Marker.Center,Q);
    Body->InitBoxExtent(Marker.Half*.95);
    Body->SetCanEverAffectNavigation(false);
    Body->SetGenerateOverlapEvents(false);
    Body->SetCollisionObjectType(ECC_WorldDynamic);
    Body->SetCollisionResponseToAllChannels(ECR_Ignore);
    Body->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
    Body->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
    Body->SetUseCCD(true);
    Body->RegisterComponent();
    Skin->AttachToComponent(Body,FAttachmentTransformRules::KeepWorldTransform);
    Body->SetLinearDamping(.47f);
    Body->SetAngularDamping(.68f);
    Body->SetSimulatePhysics(true);
    Body->SetMassOverrideInKg(NAME_None,3.f,true);
    const double Speed=FMath::Clamp(Velocity.Size2D()/3360.,.04,1.);
    const double Direction=Velocity.Dot(Q.GetAxisX())<0.?-1.:1.;
    const double Side=Marker.Side;
    const FVector Throw{Direction*(96.+1010.*Speed),Side*(32.+64.*Speed),96.+230.*Speed};
    Body->SetPhysicsLinearVelocity(Q.RotateVector(Throw));
    Body->SetPhysicsAngularVelocityInDegrees(Q.RotateVector({-213.*Side,Direction*(130.+481.*Speed),157.*Side}));

    FTimerHandle Life;
    Owner->GetWorldTimerManager().SetTimer(Life,FTimerDelegate::CreateWeakLambda(Body,[Body,Visual=Marker.Mesh]()
    {
        if(auto* M=Visual.Get())M->DestroyComponent();
        Body->DestroyComponent();
    }),3.5f,false);
}

struct FCar
{
    TWeakObjectPtr<ACRVehicle> Vehicle;
    FVector Extent;
    FTransform Previous;
};

struct FWatch
{
    FTimerHandle Timer;
    TArray<FMarker> Markers;
    TArray<FCar> Cars;
    double RefreshAt=0.;

    void Check(AActor* Owner)
    {
        const double Now=Owner->GetWorld()->GetTimeSeconds();
        // New entrants or replacements after a total wreck. No world
        // queries on the hot path, just a few squared-distance comparisons.
        if(Now>=RefreshAt)
        {
            RefreshAt=Now+1.;
            Cars.RemoveAllSwap([](const FCar& C){return !C.Vehicle.IsValid();});
            for(TActorIterator<ACRVehicle> It(Owner->GetWorld());It;++It)
            {
                ACRVehicle* V=*It;
                if(!V->bOnFoundryGrid||Cars.ContainsByPredicate([V](const FCar& C){return C.Vehicle.Get()==V;}))continue;
                if(const auto* M=CRMovingFleet::Find(V->Kind))
                    Cars.Add(FCar{V,M->Extent,V->GetActorTransform()});
            }
        }
        for(FCar& C:Cars)
        {
            auto* V=C.Vehicle.Get();
            if(!V)continue;
            const auto Pose=V->GetActorTransform(),Prior=C.Previous;
            C.Previous=Pose;
            if(!V->Driver||V->Health<=0||V->IsHidden()||!V->bOnFoundryGrid)continue;
            const FVector Velocity=V->GetVelocity();
            if(Velocity.SizeSquared2D()<FMath::Square(32.))continue;
            // Do not sweep through a teleport or a respawn.
            const bool Sweep=FVector::DistSquared(Pose.GetLocation(),Prior.GetLocation())<FMath::Square(663.);
            for(int32 I=Markers.Num()-1;I>=0;--I)
            {
                const FMarker& M=Markers[I];
                if(FVector::DistSquared(Pose.GetLocation(),M.Center)>FMath::Square(1050.))continue;
                const FVector Current=Pose.InverseTransformPosition(M.Center);
                const FVector Previous=Sweep?Prior.InverseTransformPosition(M.Center):Current;
                const FVector Half=C.Extent+M.Half;
                if(!Touched(FBox(-Half,Half),Previous,Current))continue;
                Scatter(Owner,M,Velocity);
                Markers.RemoveAtSwap(I,1,EAllowShrinking::No);
            }
        }
        if(!Markers.Num())Owner->GetWorldTimerManager().ClearTimer(Timer);
    }
};
}


// Advance markings, signal cabinet and interchangeable illuminated faces are
// batched per trap. No traces, physics, lights or per-frame mesh rebuilding.
UProceduralMeshComponent* BuildSignal(AActor* Owner,const FCRTrack& Road,int32 Site)
{
    using namespace Detail;
    const auto& T=CRFoundryRules::Hazard(Site,Road.River,Road.Polar);
    const double Sign=T.Direction;
    const double D=Road.Length()*T.Position;
    const double Station=D-1020.;
    const FQuat Frame=Road.Rotation(Station).Quaternion();
    const FVector Origin=Road.Point(Station);
    FBatch Cabinet,Paint,Display[3];
    constexpr uint32 Mint=0x65ffd2,White=0xf6f8ef,Yellow=0xffb21a,Red=0xff3926;
    auto* Surface=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CourseSteel.M_CourseSteel"));
    auto* Lit=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_Decal.M_Decal"));
    if(!Surface||!Lit)return nullptr;
    // Cantilever on the device side, well above the tallest vehicle.
    const FVector Post(0,-1290.*Sign,0);
    const FVector Centre(-38.,-671.*Sign,515.);
    Cabinet.Box(Post+FVector(0,0,45),{84,84,108},Steel);
    Cabinet.Box(Post+FVector(0,0,294),{44,43,476},Iron);
    Cabinet.Box(Post+FVector(0,0,480),{60,58,68},Copper);
    Cabinet.Beam(Post+FVector(0,0,325),{0,-1075.*Sign,516.},23,Steel);
    Cabinet.Box({0,-880.*Sign,515.},{35,861,39},Steel);
    Cabinet.Box(Centre,{36,428,177},Iron);
    Cabinet.Box(Centre+FVector(-19,0,0),{8,414,164},Zinc);
    Cabinet.Box(Centre+FVector(-24,0,0),{8,406,156},0x091426);
    Cabinet.Box(Centre+FVector(-34,0,89),{62,444,10},Steel);
    Cabinet.Box(Centre+FVector(-27,0,-89),{48,437,9},Iron);
    auto Stroke=[&](FBatch& Batch,double Y0,double Z0,double Y1,double Z1,double Width,uint32 Color)
    {
        const FVector A=Centre+FVector(-30,Y0*Sign,Z0),B=Centre+FVector(-30,Y1*Sign,Z1);
        const FVector Half=(B-A)*.5;
        const FVector Side=(Half^FVector::ForwardVector).GetSafeNormal()*(Width*.5);
        Batch.Quad((A+B)*.5,Half,Side,Color);
    };
    auto Chevron=[&](FBatch& Batch,double Y,uint32 Color)
    {
        Stroke(Batch,Y-24.,-46.,Y+11.,6.,20.,Color);
        Stroke(Batch,Y-24.,46.,Y+11.,-6.,20.,Color);
    };
    // Arrow always identifies the bypass. The shape at the other end of the
    // board changes as well as the colour, including for colour-blind players.
    Chevron(Paint,74.,White);Chevron(Paint,144.,White);
    Stroke(Paint,3.,-56.,3.,56.,5.,Steel);
    Stroke(Display[0],-95.,-53.,-95.,44.,20.,Mint);
    Stroke(Display[0],-144.,-3.,-89.,51.,21.,Mint);
    Stroke(Display[0],-46.,-3.,-101.,51.,21.,Mint);
    Stroke(Display[1],-95.,-12.,-95.,55.,27.,Yellow);
    Stroke(Display[1],-95.,-55.,-95.,-30.,27.,Yellow);
    Stroke(Display[2],-142.,-46.,-48.,46.,25.,Red);
    Stroke(Display[2],-142.,46.,-48.,-46.,25.,Red);
    for(int32 I=0;I<3;++I)
    {
        const uint32 C=I==0?Mint:I==1?Yellow:Red;
        Stroke(Display[I],-182.,-56.,-182.,56.,9.,C);
        Stroke(Display[I],-21.,-56.,-21.,56.,9.,C);
    }

    auto Pavement=[&](double X,double Y)
    {
        return Frame.UnrotateVector(Road.Point(D+X,Y*Sign,3.8)-Origin);
    };
    auto Strip=[&](FBatch& B,double X0,double Y0,double X1,double Y1,double Width,uint32 C)
    {
        const double Len=FMath::Sqrt(FMath::Square(X1-X0)+FMath::Square(Y1-Y0));
        const int32 Steps=FMath::Max(1,FMath::CeilToInt(Len/83.));
        const double DX=(Y0-Y1)*Width*.5/Len,DY=(X1-X0)*Width*.5/Len;
        for(int32 I=0;I<=Steps;++I)
        {
            const double X=FMath::Lerp(X0,X1,double(I)/Steps),Y=FMath::Lerp(Y0,Y1,double(I)/Steps);
            const uint32 K=B.Vertex(Pavement(X-DX,Y-DY),FVector::UpVector,FBatch::Tint(C));
            B.Vertex(Pavement(X+DX,Y+DY),FVector::UpVector,FBatch::Tint(C));
            if(!I)continue;
            if(Sign>0.)B.Section.ProcIndexBuffer.Append({K-2,K-1,K+1,K-2,K+1,K});
            else B.Section.ProcIndexBuffer.Append({K-2,K+1,K-1,K-2,K,K+1});
        }
    };
    // Short dashes on the actual swept edge, not the centreline. The bent
    // arrow on the approach and the chevron in the clear lane form one path.
    const double Boundary=T.Mechanism==1?62.:168.;
    for(int32 I=0;I<6;++I)
    {
        const double X=-1460.+I*242.;
        Strip(Paint,X,Boundary,X+138.,Boundary,19.,Ivory);
    }
    for(int32 I=0;I<6;++I)
    {
        const double Y=-941.+I*161.;
        Strip(Paint,-553.,Y,-338.,Y+95.,39.,Ochre);
    }
    for(double X:{-3060.,-1870.})
    {
        bool Clear=true;
        for(int32 I=0;I<CRFoundryRules::Rows;++I)
        {
            const double Orb=Road.Length()*CRFoundryRules::SupplyAt(I,Road.River,Road.Polar);
            if(FMath::Abs(Orb-(D+X))<535.)Clear=false;
        }
        if(!Clear)continue;
        Strip(Paint,X-207.,-364.,X+134.,-105.,49.,Ivory);
        Strip(Paint,X+114.,-83.,X+127.,-273.,49.,Ivory);
        Strip(Paint,X+140.,-107.,X-43.,-60.,49.,Ivory);
    }
    for(double X:{-780.,-585.})
    {
        Strip(Paint,X-69.,467.,X+51.,616.,30.,Mint);
        Strip(Paint,X-69.,765.,X+51.,605.,30.,Mint);
    }
    const FName ID(*FString::Printf(TEXT("CR_MachineSignal_%02d"),Site));
    auto* SignMesh=Cabinet.Install(Owner,Surface,ID,FTransform(Frame,Origin),20000.f,true);
    SignMesh->SetCastShadow(false);
    SignMesh->SetProcMeshSection(1,Paint.Section);SignMesh->SetMaterial(1,Lit);
    for(int32 I=0;I<3;++I)
    {
        Display[I].Section.bSectionVisible=I==0;
        SignMesh->SetProcMeshSection(2+I,Display[I].Section);
        SignMesh->SetMaterial(2+I,Lit);
    }
    return SignMesh;
}

void Build(AActor* Owner,UMaterialInterface* Material)
{
    using namespace Detail;
    if(!Material||!IsValid(Owner)||!Owner->GetWorld()||!Owner->GetRootComponent())return;
    const FCRTrack Road(Owner->GetWorld());
    if(!Road.River)
    {
        auto* SteelFinish=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CourseSteel.M_CourseSteel"));
        auto* FixedFinish=SteelFinish?SteelFinish:Material;
        PassRails(Owner,FixedFinish,Road);
        Cantilever(Owner,FixedFinish);
        Landmarks(Owner,FixedFinish);
        Paddock(Owner,FixedFinish);
        PumpStation(Owner,FixedFinish);
        Gallery(Owner,FixedFinish);
    }
    const TConstArrayView<FGroup> Layout=Road.River?MakeArrayView(RiverGroups):MakeArrayView(Groups);
    const double Lateral=Road.River?1100.:Edge;
    auto Watch=MakeShared<FWatch>();
    UStaticMesh* Scans[4]={};
    if(FApp::CanEverRender())
    {
        const TCHAR* Models[]={
            TEXT("Urb_Roa_TrafficCone_Plastic_Red_03/SM_Urb_Roa_Equipment_TrafficCone_Plastic_Red_03"),
            TEXT("Urb_Str_Bollard_Metal_Worn_01/SM_Urb_Str_Bollard_Metal_Worn_01"),
            TEXT("Urb_Roa_Barricade_Metal_Worn_02/SM_Urb_Roa_Barricade_Metal_Worn_02"),
            TEXT("Urb_Roa_TrafficCone_Plastic_Red_01/SM_Urb_Roa_Equipment_TrafficCone_Plastic_Red_01")};
        for(int32 I=0;I<4;++I)
            Scans[I]=LoadObject<UStaticMesh>(nullptr,*(FString(TEXT("/Game/Scene_RoadsideConstruction/Assets/MS/3D/"))+Models[I]));
    }
    int32 Scanned=0;
    for(const FGroup& G:Layout)
    {
        FBatch Kit;
        Shape(Kit,G.Type,G.Side);
        const FVector Half=HalfSize(G.Type);
        for(int32 I=0;I<G.Count;++I)
        {
            const double S=G.Fraction*Road.Length()+I*G.Pitch*PlanScale;
            const FTransform At(Road.Rotation(S),Road.Point(S,G.Side*Lateral,.52),Plan);
            const FName ID(*FString::Printf(TEXT("FP_Breakaway_%02d"),Watch->Markers.Num()));
            UPrimitiveComponent* Part=nullptr;
            const int32 Index=G.Type==EMarker::Cone&&I==1?3:int32(G.Type);
            const FVector Center=(At*Owner->GetRootComponent()->GetComponentTransform()).TransformPosition({0,0,Half.Z});
            if(auto* Scan=Scans[Index])
            {
                const auto Box=Scan->GetBounds();
                const double Scale=Half.Z/FMath::Max(1.,Box.BoxExtent.Z);
                const FVector Profile=G.Type==EMarker::Post?FVector(Scale):Half*Plan/Box.BoxExtent;
                auto* Skin=NewObject<UStaticMeshComponent>(Owner,ID,RF_Transient);
                Skin->SetupAttachment(Owner->GetRootComponent());
                Skin->SetMobility(EComponentMobility::Movable);
                Skin->SetStaticMesh(Scan);
                Skin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Skin->SetGenerateOverlapEvents(false);
                Skin->SetCanEverAffectNavigation(false);
                Skin->SetCullDistance(13800.f);
                const FVector Pivot=Box.Origin-FVector::UpVector*Box.BoxExtent.Z;
                Skin->SetRelativeTransform(FTransform(At.GetRotation(),At.GetLocation()-At.GetRotation().RotateVector(Pivot*Profile),Profile));
                Skin->RegisterComponent();
                Part=Skin;
                ++Scanned;
            }
            else Part=Kit.Install(Owner,Material,ID,At,13800,true);
            Watch->Markers.Add(FMarker{Part,Center,Half*Plan,G.Side});
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Course breakaway scans: %d of %d"),Scanned,Watch->Markers.Num());
    FTimerManagerTimerParameters Options;
    Options.bLoop=true;
    Options.bMaxOncePerFrame=true;
    Owner->GetWorldTimerManager().SetTimer(Watch->Timer,
        FTimerDelegate::CreateWeakLambda(Owner,[Owner,Watch](){Watch->Check(Owner);}),1.f/30.f,Options);
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBreakawayTest,"CrashEscape.Foundry.Roadside",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FBreakawayTest::RunTest(const FString& Parameters)
{
    using namespace Detail;
    using namespace CRFoundryRules;
    const FCRTrack River(true);
    for(const auto& Group:RiverGroups)
    {
        const double L=River.Length();
        for(int I=0;I<Group.Count;++I)
        {
            const double D=Group.Fraction*L+I*Group.Pitch*PlanScale;
            const auto Turn=River.Rotation(D+400.).Vector()^River.Rotation(D-400.).Vector();
            TestTrue(TEXT("River turn, outside shoulder"),Turn.Z*Group.Side>0.);
            for(const auto& Site:RiverTraps)TestTrue(TEXT("Clear approach to machinery"),FMath::Abs(D-Site.Position*L)>4000.);
            double Alpha=0.;
            TestEqual(TEXT("No fragile furniture on divides"),River.Branch(D/L,Alpha),0.);
        }
    }
    const double L=Length();
    for(const FGroup& G:Groups)
    {
        const auto Half=HalfSize(G.Type)*Plan;
        TestTrue(TEXT("Clear shoulder inside the rail"),Edge+Half.Y<958.*PlanScale&&Edge-Half.Y>850.*PlanScale);
        for(int32 I=0;I<G.Count;I++)
        {
            const double S=G.Fraction*L+I*G.Pitch*PlanScale;
            const double F=S/L;
            TestTrue(TEXT("Off the grid and the bridge"),F>.2&&F<.93&&(F<.8||F>.875));
            const auto Turn=CRFoundryRoad::Rotation(S+400.).Vector()^CRFoundryRoad::Rotation(S-400.).Vector();
            TestTrue(TEXT("Outside of a turn"),Turn.Z*G.Side>0.);
            for(double Gate:Gates)TestTrue(TEXT("Clear of gates"),FMath::Abs(F-Gate)*L>2000.);
            for(double Orb:Supplies)TestTrue(TEXT("Clear of orbs"),FMath::Abs(F-Orb)*L>2000.);
            for(const auto& T:Traps)TestTrue(TEXT("Clear of trap and warnings"),FMath::Abs(F-T.Position)*L>4000.);
        }
        for(const auto& Model:CRMovingFleet::ActiveModels)
        {
            const FVector Size=Model.Extent+Half;
            const FBox Car(-Size,Size);
            TestFalse(TEXT("Grid lane clear"),Touched(Car,{300,Edge-694.*PlanScale,-40},{-300,Edge-694.*PlanScale,-40}));
            TestTrue(TEXT("Fast glancing pass hits"),Touched(Car,{315,100,-42},{-315,100,-42}));
            TestFalse(TEXT("Jumping clear"),Touched(Car,{315,90,-230},{-315,90,-230}));
        }
    }
    return true;
}
#endif
}
