#include "CRFoundryCascade.h"
#include "CRGroundCover.h"
#include "CRFoundryRoad.h"
#include "CRMountainUV.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

namespace CRFoundryCascade
{
namespace Detail
{
constexpr double Begin=.4218,End=.5022,Spring=.445;
constexpr int32 Rows=157;
const FVector Up=FVector::UpVector;

// Use the same materials as the downstream viaduct. M_River samples T_Depth
// in channel metres, M_Cascade animates T_Flow along each individual drop.
struct FPatch
{
    FProcMeshSection Mesh;

    uint32 Add(FVector P,FVector2D UV,FColor Color=FColor::White)
    {
        const uint32 I=Mesh.ProcVertexBuffer.AddDefaulted();
        auto& V=Mesh.ProcVertexBuffer[I];
        V.Position=P;
        V.Normal=FVector::ZeroVector;
        V.UV0=UV;
        V.Color=Color;
        Mesh.SectionLocalBox+=P;
        return I;
    }
    void Face(uint32 A,uint32 B,uint32 C)
    {
        auto& Points=Mesh.ProcVertexBuffer;
        const FVector N=(Points[C].Position-Points[A].Position)^(Points[B].Position-Points[A].Position);
        if(N.SizeSquared()<.0001)return;
        Mesh.ProcIndexBuffer.Append({A,B,C});
        Points[A].Normal+=N;
        Points[B].Normal+=N;
        Points[C].Normal+=N;
    }
    // Connect one regular grid cell. I is the newly added bottom right vertex.
    void Cell(uint32 I,uint32 Stride,bool Flip=false)
    {
        uint32 A=I-Stride,B=I-1;
        if(Flip)Swap(A,B);
        Face(I-Stride-1,B,A);Face(A,B,I);
    }
    void Install(AActor* Owner,const TCHAR* Kind,const TCHAR* Label,float Range,int32 Order=0)
    {
        if(!Mesh.ProcIndexBuffer.Num())return;
        const FString Path=FString::Printf(TEXT("/Game/Foundry/Scenery/M_%s.M_%s"),Kind,Kind);
        const bool bRock=FCString::Strcmp(Kind,TEXT("CircuitRock"))==0;
        auto* Material=LoadObject<UMaterialInterface>(nullptr,*Path);
        if(bRock&&!Material)Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CourseSurface.M_CourseSurface"));
        if(!Material)return;
        if(bRock)
        {
            CRMountainUV::Strata(Mesh,7.8);
            if(auto* Map=LoadObject<UTexture2D>(nullptr,TEXT("/Game/Foundry/Scenery/T_Plate_9.T_Plate_9")))
            {
                auto* MID=UMaterialInstanceDynamic::Create(Material,Owner);
                MID->SetTextureParameterValue(TEXT("BaseMap"),Map);
                MID->SetScalarParameterValue(TEXT("CascadeShore"),1.f);
                Material=MID;
            }
        }
        for(auto& V:Mesh.ProcVertexBuffer)
        {
            if(!V.Normal.Normalize())V.Normal=Up;
            const FVector Basis=FMath::Abs(V.Normal.Z)<.8?Up:FVector::RightVector;
            V.Tangent=FProcMeshTangent((Basis^V.Normal).GetSafeNormal(),false);
        }
        auto* Part=NewObject<UProceduralMeshComponent>(Owner,FName(Label),RF_Transient);
        Part->SetMobility(Owner->GetRootComponent()->Mobility);
        Part->SetupAttachment(Owner->GetRootComponent());
        Part->SetCollisionProfileName(TEXT("NoCollision"));
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false);
        Part->SetReceivesDecals(false);
        Part->SetCastShadow(bRock);
        Part->SetCullDistance(Range);
        Part->bAffectDistanceFieldLighting=false;
        Part->bAffectDynamicIndirectLighting=false;
        if(Order)Part->SetTranslucentSortPriority(Order);
        Mesh.bEnableCollision=false;
        Part->SetMaterial(0,Material);
        Part->SetProcMeshSection(0,Mesh);
        Part->RegisterComponent();
    }
};

FColor Tone(uint32 RGB,double Gain=1.,double Opacity=1.)
{
    auto Tint=FLinearColor::FromSRGBColor(FColor(uint8(RGB>>16),uint8(RGB>>8),uint8(RGB)))*float(Gain);
    Tint.A=float(Opacity);
    return Tint.ToFColor(false);
}

// Eroded terraces. Compress the top rings, stagger the strata and share
// normals across each face. Low boulders are dark up to the splash line.
void Stone(FPatch& Rock,FVector Base,FVector Radius,double Phase,uint32 Colour,int32 N=11)
{
    const double Bearing=.32*FMath::Sin(Phase*1.7);
    const bool Mesa=Radius.Z>410.&&Base.Z>1600.;
    const FQuat Axis(Up,Bearing);
    constexpr double Levels[]={-1.,-.66,-.46,-.13,-.062,.24,.31,.63,.82,.99};
    constexpr double Profile[]={.40,.89,1.02,.98,.82,.90,.74,.85,.58,.03};
    // Keep fine fracture rings on cliff faces only. Foam-line pebbles
    // follow the main ledges and use the same material at a lower cost.
    constexpr int32 Coarse[]={0,2,3,5,7,8,9};
    // Spend the dense rings at the falls and the valley rim. Small
    // partially submerged cobbles need only a belly and two crown levels.
    constexpr int32 Pebble[]={0,2,7,9};
    constexpr int32 Block[]={0,2,3,7,8,9};
    const bool Small=Radius.Z<=246.;
    const bool Detailed=Radius.Z>620.;
    const bool Slab=Radius.Z<=467.;
    if(Small)N=FMath::Min(N,6);
    else if(!Detailed)N=FMath::Min(N,9);
    const int32 Rings=Small?UE_ARRAY_COUNT(Pebble):Slab?UE_ARRAY_COUNT(Block):
        Detailed?UE_ARRAY_COUNT(Levels):UE_ARRAY_COUNT(Coarse);
    const uint32 First=Rock.Mesh.ProcVertexBuffer.Num();
    for(int32 J=0;J<Rings;++J)
    {
        const int32 Band=Small?Pebble[J]:Slab?Block[J]:Detailed?J:Coarse[J];
        const double H=Levels[Band];
        for(int32 I=0;I<N;++I)
        {
            const double T=2.*PI*I/N;
            const double Noise=FMath::Sin(T*3.+Phase)+.42*FMath::Cos(T*5.-Phase);
            const double Seam=FMath::Sin(T+1.23*H+Phase);
            // Fractures at a shared angle cut staggered shelves. Preserve
            // the maximum radius at road level, even on the smallest rocks.
            const double Chip=FMath::Pow(FMath::Abs(FMath::Sin(T*2.+Phase+H*.47)),6.);
            // Flat, warm shelves over a recessed seam, capped by fractured
            // sandstone. Keep the low channel stones at their authored size.
            constexpr double StepsOut[]={.40,.89,1.02,1.01,.76,.84,.69,.74,.70,.41};
            const double K=(Mesa?StepsOut[Band]:Profile[Band])*
                (1.+.103*Noise+.041*FMath::Sin(7.*H+Phase+T)-.155*Chip);
            const double V=H+(.051*Noise+.051*Seam)*(J==Rings-1?.08:1.);
            const FVector Local(K*FMath::Cos(T)+.15*H,K*FMath::Sin(T)-.073*H,V);
            const double Gain=(.96+.34*H+.082*Noise)*(Band==4?.59:Band==6?.69:1.);
            constexpr uint32 Strata[]={0x6a5247,0x735145,0x89503c,0xa3694a,0x765040,
                0xa26248,0x895441,0x9d694d,0xbc845c,0xbd9664};
            const uint32 Tint=(Band>5&&Noise<-.74&&Radius.Z>115)?0x74733f:Mesa?Strata[Band]:Colour;
            Rock.Add(Base+Axis.RotateVector(Local*Radius),{T,H},Tone(Tint,Gain));
        }
        if(!J)continue;
        for(int32 I=0;I<N;++I)
        {
            const uint32 A=First+(J-1)*N+I,B=First+(J-1)*N+(I+1)%N;
            Rock.Face(A,A+N,B);Rock.Face(B,A+N,B+N);
        }
    }
    const uint32 Lid=First+(Rings-1)*N;
    for(int32 I=1;I<N-1;++I)
    {
        Rock.Face(Lid,Lid+I+1,Lid+I);
        Rock.Face(First,First+I,First+I+1);
    }
}

double WetLevel(double F)
{
    // Raised head pool at the approach, flowing down to the gorge.
    return -34.-112.*FMath::SmoothStep(.434,.452,F);
}

double Bank(double F)
{
    // At 48.5% the inside radius shrinks to 29.58 m. Constrain the
    // far bank to 23.5 m there so neither the bed nor the water folds.
    return 2320.+1270.*(1.-FMath::SmoothStep(.446,.472,F))+
           322.*FMath::SmoothStep(.492,.501,F)+28.*FMath::Sin(910.*F);
}

FVector Channel(double F,double U)
{
    const double L=CRFoundryRoad::Length();
    const double Shore=1365.+12.*FMath::Sin(636.*F);
    const double Mouth=1.-FMath::SmoothStep(.0,.0045,FMath::Min(F-Begin,End-F));
    const double Side=FMath::Lerp(Shore,Bank(F),FMath::Lerp(U,.50+.14*(U-.5),Mouth));
    const double Ripple=3.1*FMath::Cos(F*3604.+6.*U)+1.4*FMath::Sin(2140.*F-U*15.);
    return CRFoundryRoad::Point(F*L,-Side,WetLevel(F)+Ripple);
}

void Stream(FPatch& Rock,FPatch& River)
{
    constexpr int32 W=16;
    FRandomStream Noise(613444);
    const double L=CRFoundryRoad::Length();
    [[maybe_unused]] const uint32 ToeStart=Rock.Mesh.ProcVertexBuffer.Num();
    for(int32 J=0;J<=Rows;++J)
    {
        const double T=double(J)/Rows,F=FMath::Lerp(Begin,End,T);
        // The fixed depth texture describes a channel about 11 m wide.
        // Rapids are strongest where the terrace discharges into it.
        for(int32 I=0;I<=W;++I)
        {
            const double U=double(I)/W;
            const double V=F<Spring?-25.+18.*(F-Begin)/(Spring-Begin):-7.+39.*(F-Spring)/(End-Spring);
            const uint32 Id=River.Add(Channel(F,U),{(U-.5)*12.6,V});
            if(I&&J)River.Cell(Id,W+1);
        }

        // Retaining toe directly under the original guardrail. The inner
        // bank is cut low enough to see the shallows through the rail gaps.
        const double Mouth=1.-FMath::SmoothStep(.0,.0045,FMath::Min(F-Begin,End-F));
        const double BedRise=335.*Mouth;
        const double Outside=Bank(F);
        const double Wet=FMath::Sin(793.*F)*23.;
        const double Ridge=FMath::Sin(F*582.)*31.;
        const double Reach=FMath::Lerp(5070.,2820.,FMath::SmoothStep(.452,.471,F));
        const double Cut=FMath::SmoothStep(.440,.444,F)*(1.-FMath::SmoothStep(.448,.454,F));
        struct FRow { double S,Z;uint32 Paint; };
        const FRow Wall[]={
            {1264.,2.,0x79625a},{1312.,-4.,0x836955},{1350.,WetLevel(F)+33.+Wet,0x514950},
            {1430.,WetLevel(F)-2.+Wet*.5,0x353943},{1603.,-243.,0x273c42},
            {Outside-380.,-250.,0x22343a},{Outside-159.,WetLevel(F)-13.+Wet,0x31343c},
            {Outside+10.,WetLevel(F)+43.+Ridge,0x50464c},{Reach,157.+Ridge-202.*Cut,0x64565b}
        };
        for(int32 K=0;K<UE_ARRAY_COUNT(Wall);++K)
        {
            const FRow& R=Wall[K];
            const uint32 V=Rock.Add(CRFoundryRoad::Point(F*L,-R.S,R.Z+BedRise*(K==0?0.:K==1?.26:K==8?.64:1.)),{T,K*.1},Tone(R.Paint,1.+Wet*.006));
            if(J&&K)Rock.Cell(V,UE_ARRAY_COUNT(Wall));
        }

    }

    // Tie the outside edge of the bank into the canyon floor. Reuse the
    // actual rim, so the fill follows the channel even at the hairpin.
    [[maybe_unused]] const int32 ToeEnd=Rock.Mesh.ProcVertexBuffer.Num();
    check(ToeEnd==int32(ToeStart)+(Rows+1)*9);
    for(int32 J=0;J<=Rows;++J)
    {
        const uint32 Rim=ToeStart+J*9+8;
        FVector Foot=Rock.Mesh.ProcVertexBuffer[Rim].Position;
        Foot.Z-=870.;
        const uint32 Base=Rock.Add(Foot,{J*.03,1.},Tone(0x413731));
        if(J)
        {
            Rock.Face(Rim-9,Base-1,Rim);Rock.Face(Rim,Base-1,Base);
        }
    }

    // Keep every toe row contiguous: interspersing boulders here changes
    // the grid stride and stretches new bank triangles to old rock vertices.

    for(int32 J=0;J<=Rows;++J)
    {
        const double F=FMath::Lerp(Begin,End,double(J)/Rows);
        const double Outside=Bank(F);
        const double Reach=FMath::Lerp(5070.,2820.,FMath::SmoothStep(.452,.471,F));
        const double Cut=FMath::SmoothStep(.438,.443,F)*(1.-FMath::SmoothStep(.448,.454,F));
        if(J%3==0)
        {
            const double A=Noise.FRandRange(54.f,123.f);
            Stone(Rock,Channel(F,.095)-Up*31.,{A,A*.79,A*.63},J*.71,0x665a53,8);
        }
        if(J%8==4)
        {
            const double A=Noise.FRandRange(50.f,103.f);
            const FVector P=Channel(F,Noise.FRandRange(.34f,.78f));
            Stone(Rock,P-Up*A*.35,{A,A*.69,A*.61},7.*J,0x45535b,9);
            Stone(Rock,P+FVector(A*.71,-A*.60,-A*.22),{A*.55,A*.42,A*.35},J*.87,0x605850,8);
        }
        if(J%4==0&&Cut<.36)
        {
            const double H=Noise.FRandRange(210.f,556.f);
            const double Radius=FMath::Min(486.,(Reach-Outside)*.62+114.);
            auto P=CRFoundryRoad::Point(F*L,-Outside-Radius*.62,-124.);
            Stone(Rock,P,{Radius*1.12,Radius,H},.83*J,0x6a6561);
            if(F<.448)
                Stone(Rock,CRFoundryRoad::Point(F*L,-4960.,256.),{693.,681.,739.+H*.4},J*.99,0x705952);
        }
    }
    // Connect both sides of the head pool to the remaining baked hillside.
    // These are behind the stream and low enough to preserve its line of sight.
    for(int32 I=0;I<8;++I)
    {
        const double F=.4232+.0029*I;
        const double Radius=468.+119.*FMath::Cos(1.7*I);
        const auto Base=CRFoundryRoad::Point(F*L,-5470.,.49*Radius);
        Stone(Rock,Base,{816.,790.,Radius*1.35},I*3.1,0x806454);
    }
    // Conceal the ends in fractured rock rather than cutting the river
    // off square where the baked bank resumes.
    for(double F:{Begin,End})for(int32 I=0;I<6;I++)
    {
        const double Radius=(Bank(F)-1370.)/6.;
        const double A=2.1*I;
        const auto Foot=CRFoundryRoad::Point(F*L+(F==End?-1.:1.)*(92.+76.*FMath::Sin(A)),
                          -1370.-Radius*(.98+I*.84),WetLevel(F)-131.);
        Stone(Rock,Foot,{Radius*.89,412.,376.+124.*FMath::Cos(A)},A,0x716054,8);
    }
}

// The chutes face the arriving car rather than running perpendicular to
// the track. Use a fixed projection here; curved offsets would pinch the falls.
struct FHead
{
    FVector Origin,Across,Rise;

    FHead()
    {
        const double S=Spring*CRFoundryRoad::Length();
        Origin=CRFoundryRoad::Point(S,-2560.);
        const auto Along=CRFoundryRoad::Rotation(S).Vector().GetSafeNormal2D();
        const auto Left=Along^Up;
        Rise=(Along*.67+Left*.74).GetSafeNormal();
        Across=Up^Rise;
    }
    FVector At(double X,double Y,double Z)const{return Origin+Across*X+Rise*Y+Up*Z;}
};

struct FDrop
{
    double Lip,Foot,Top,Bottom,X,Width;
};
constexpr FDrop Steps[]={
    {2580.,1510.,1860.,1018.,-224.,638.},
    {1660.,767.,1088.,404.,-43.,939.},
    {884.,-165.,491.,-168.,91.,1218.}
};

// The last row of the feeder and the first row of the curtain are the
// very same curve. At the two-ply seam each half spans twelve segments.
constexpr int32 FeederRows=60,FeederWidth=24;
FVector Feeder(const FHead& H,double U,double T)
{
    const FDrop& D=Steps[0];
    // The upper reach follows a winding ravine. It rises at a steeper
    // angle than the sightline from the approach and the high bypass.
    const double Neck=FMath::SmoothStep(.125,.34,T);
    const double Turn=FMath::SmoothStep(.134,.972,T);
    const double Sweep=FMath::Sin(PI*T);
    const double Centre=D.X-4690.*Turn+Neck*Sweep*(537.*FMath::Sin(13.*T+.74)+278.);
    const double Width=D.Width+Neck*(439.+152.*FMath::Cos(12.*T)+92.*FMath::Sin(21.*T));
    const double X=Centre+(U-.5)*Width;
    const double Blend=1.-FMath::SmoothStep(.0,.119,T);
    const double Run=FMath::Lerp(D.Lip,7190.,T)
        +(56.*FMath::Sin(X*.012)+26.*FMath::Sin(X*.029))*Blend;
    const double Fast=FMath::SmoothStep(.149,.222,T)+FMath::SmoothStep(.48,.546,T)
                      +FMath::SmoothStep(.718,.814,T);
    const double Altitude=D.Top+1386.*T+154.*Fast
        +Blend*(10.*FMath::Sin(X*.021)-82.*FMath::Square(U-.5))
        +(1.-Blend)*(FMath::Sin(T*39.+U*4.)*6.+4.*FMath::Cos(87.*T+U*13.));
    return H.At(X,Run,Altitude);
}

void Headwater(const FHead& H,FPatch& Water,FPatch& Rock)
{
    // Raised, unbroken stream bed. The natural pinch at the mouth widens
    // just behind the brink and the shoulders then climb into a gorge.
    for(int32 J=0;J<=FeederRows;++J)
    {
        const double T=double(J)/FeederRows;
        for(int32 I=0;I<=FeederWidth;++I)
        {
            const double U=double(I)/FeederWidth;
            const uint32 K=Water.Add(Feeder(H,U,T),{U*10.-5.,-12.-28.*T},FColor(0,255,255,255));
            if(I&&J)Water.Cell(K,FeederWidth+1,true);
        }
        // Paired submerged toes along the source and a broken layered crest. At the rear
        // close the channel in solid rock before the last water row.
        for(int I=-8;I<=8;++I)
        {
            const int32 Layer=FMath::Abs(I);
            const double Sign=I<0?-1.:1.;
            const FVector Lip=Feeder(H,(1.+Sign)*.5,T);
            const double Swell=FMath::Sin(14.*T+Sign*.79)+.54*FMath::Cos(33.*T+Layer*.7);
            const double Hinge=FMath::SmoothStep(.921,.997,T);
            const double Lift=FMath::SmoothStep(.02,.51,T);
            // The higher north wall is opposite the spectators' side.
            // Keep the near rocks below the rapids, with a shingle margin.
            const double Rim=FMath::SmoothStep(2.,6.,double(Layer));
            const double Back=Hinge*(184.+27.*Swell-87.*Rim);
            const double Spread=1.+.068*Swell+.09*Hinge;
            const double Shelf=Lift*(250.+119.*Swell)*(1.-Hinge*.46);
            const double Offsets[]={0.,-141.,-64.,38.,193.,528.,930.,1410.,1900.};
            const double High=Sign>0.?.23:.33+.67*FMath::SmoothStep(.33,.69,T);
            const double Bluff=FMath::SmoothStep(.26,.86,T);
            const double Altitudes[]={-184.,-124.,-48.,21.+13.*Swell,44.+High*Shelf*.26,
                15.+High*(109.+Shelf),-146.+High*(268.+.71*Shelf+83.*Swell),
                -571.-649.*Bluff+143.*Swell,-4890.};
            FVector P=Layer==0?Feeder(H,.5,T):Lip+H.Across*(Sign*Offsets[Layer]*(Layer<4?1.:Spread));
            // Splay the foot into the valley floor, with a common low
            // datum to bury every row of both banks beneath the hill.
            P.Z+=Altitudes[Layer]+Back;
            if(Layer==8)P.Z=H.Origin.Z-2070.;
            constexpr uint32 Dye[]={0x283e45,0x354851,0x414f51,0x586365,0x857162,
                0x987659,0xb18461,0x916951,0x57433d};
            const uint32 K=Rock.Add(P,{I*.19,T*2.7},Tone(Dye[Layer],.93+.116*Swell));
            if(J&&I!=-8)Rock.Cell(K,17,true);
        }
    }
    // Close both ends down into the gorge. A narrow skirt behind the
    // first drop prevents the sky showing through the sides of the lip.
    const uint32 FrontRow=Rock.Mesh.ProcVertexBuffer.Num()-17*(FeederRows+1);
    for(int EndIndex=0;EndIndex<2;++EndIndex)
    {
        const uint32 Top=FrontRow+(EndIndex?17*FeederRows:0);
        for(int I=0;I<17;++I)
        {
            FVector P=Rock.Mesh.ProcVertexBuffer[Top+I].Position;
            P.Z=H.Origin.Z-2070.;
            P+=H.Rise*(EndIndex?348.:136.);
            const uint32 K=Rock.Add(P,{I*.19,2.9},Tone(0x624939));
            if(!I)continue;
            if(EndIndex){Rock.Face(Top+I-1,Top+I,K);Rock.Face(Top+I-1,K,K-1);}
            else{Rock.Face(Top+I-1,K,Top+I);Rock.Face(Top+I-1,K-1,K);}
        }
    }
    // Tie the source into a wider stepped watershed. The spurs fan out
    // behind the saddle and taper before reaching the two racing lanes.
    const FVector HeadPool=Feeder(H,.5,1.);
    const int32 From=Rock.Mesh.ProcVertexBuffer.Num();
    for(int K=-3;K<=4;++K)
    {
        const double A=K*2.35+.41;
        const double Height=K<0.?1140.+870.*FMath::Sin(2.07*K)+650.*K:
                 860.+795.*FMath::Cos(A)+410.*FMath::SmoothStep(0.,2.,FMath::Abs(double(K)))-365.*FMath::Square(FMath::Max(0.,K-2.));
        const FVector Centre=HeadPool+H.Rise*(2080.+485.*FMath::Sin(A))+H.Across*(1320.*K);
        const double Reach=Centre.Z+Height+450.;
        Stone(Rock,Centre+Up*(Height-Reach*.5),{1570.+218.*FMath::Sin(A),1640.,Reach*.5},A,0x986543,12);
        const double B=K*1.72;
        const double Wing=FMath::Abs(double(K));
        const FVector Skirt=Centre-H.Rise*(712.+710.*Wing)-H.Across*(109.*FMath::Cos(B));
        if(Wing>=1.){
            const double Ledge=K<0.?-892.-708.*Wing:-353.-398.*Wing;
            const double Range=HeadPool.Z+Ledge+720.;
            Stone(Rock,Skirt+Up*(Ledge-Range*.5),{1420.,1560.,Range*.5},B,0xa0704e,11);
        }
    }
    // A talus apron joins the near bank to the grove on the valley side.
    for(int K=0;K<6;++K)
    {
        const double T=.18+.146*K;
        const FVector Bank=Feeder(H,1.,T)+H.Across*(2330.+255.*FMath::Sin(3.*K));
        const double Reach=(Bank.Z-310.)*.5;
        Stone(Rock,Bank-Up*(Reach+890.+180.*FMath::Cos(1.7*K)),{1810.,1470.,Reach},2.1*K,0x805743,9);
        if(K>0){
            const FVector Toe=Bank+H.Across*(1840.+380.*FMath::Sin(1.57*K));
            Stone(Rock,Toe-Up*(Reach*1.72+891.),{1750.,1600.,Reach*.74},2.1*K+.5,0x8c704d,9);
        }
    }
    const double L=CRFoundryRoad::Length();
    for(int32 I=From;I<Rock.Mesh.ProcVertexBuffer.Num();++I)
    {
        auto& P=Rock.Mesh.ProcVertexBuffer[I].Position;
        double Side=0.;
        const double F=CRFoundryRoad::Project(P,Side)/L;
        if(Side> -3180.||F<=.403||F>=.547){
            // Roll the outer ledges down toward the verge without folding
            // the entire side of a buttress onto a single vertical plane.
            const double Slope=FMath::SmoothStep(-3180.,-960.,Side);
            const double Fade=FMath::SmoothStep(.403,.411,F)*(1.-FMath::SmoothStep(.536,.547,F));
            const double Depth=FMath::Max(0.,Side+3180.);
            const double Shoulder=-3180.+1510.*Depth/(1510.+Depth);
            const double Across=Side< -3180.?Side:Shoulder;
            const double Z=P.Z;
            P=CRFoundryRoad::Point(FMath::Clamp(F,.403,.547)*L,Across);
            P.Z=FMath::Lerp(Z,FMath::Min(Z,P.Z-186.),1.-(1.-Slope)*Fade);
        }
    }
    // The river disappears into a narrow cleft before the hidden cap.
    // The gallery is recessed, so the turn is still visible from the ramp.
    for(int I=-2;I<=2;++I)
    {
        const double Phase=I*2.35+.47;
        const double Radius=514.+74.*FMath::Sin(Phase);
        const FVector P=Feeder(H,.5,1.)+H.Across*(I*645.)+H.Rise*(240.+106.*FMath::Sin(Phase));
        const double Peak=I==0?167.:I==-1?1190.:I==1?852.:714.;
        Stone(Rock,P-Up*(959.+74.*FMath::Cos(Phase)),{Radius,504.,1011.+Peak},Phase,0x966d50,11);
    }
    for(double Side:{-1.,1.})for(int I=0;I<16;++I)
    {
        const double T=.038+.0584*I;
        const double Phase=2.27*I+Side;
        const FVector Lip=Feeder(H,(1.+Side)*.5,T);
        const double Crag=.5+.5*FMath::Cos(Phase*.58);
        const double Depth=Side>0.?183.+74.*Crag:332.+131.*Crag;
        const FVector P=Lip+H.Across*(Side*(Depth+116.+51.*FMath::Sin(Phase)));
        const double Reach=Side>0.?164.+81.*Crag:219.+140.*Crag+(261.+240.*Crag)*FMath::SmoothStep(.29,.64,T);
        Stone(Rock,P-Up*(Side>0.?164.:142.),{Depth,Depth*.8,Reach},Phase,0x9a7051,9);
        if(Side<0.&&I>=7&&I%2==1)
        {
            const FVector Mesa=P-H.Across*(512.+111.*Crag);
            const double Top=895.+552.*Crag;
            Stone(Rock,Mesa-Up*734.,{679.,576.,734.+Top},Phase*.76,0x926443,12);
        }
        // Small stones are driven down through the actual shoreline.
        const double R=52.+56.*Crag;
        Stone(Rock,Lip-Up*(.34*R),{R*1.1,R*.86,R*.82},Phase*.69,0x676056,7);
    }
}

// Shared by the downstream end of a pool, the wet backing, and the
// translucent falling strands. Units and phase follow the three drops.
FVector Spill(const FHead& H,int32 Index,double U)
{
    if(!Index)return Feeder(H,U,0.);
    const auto& D=Steps[Index];
    const double X=D.X+(U-.5)*D.Width;
    return H.At(X,D.Lip+56.*FMath::Sin(X*.012)+26.*FMath::Sin(X*.029+3.*Index),
        D.Top-82.*FMath::Square(U-.5)+10.*FMath::Sin(X*.021+3.*Index));
}
constexpr int32 FallRows=19,PoolRows=9;
constexpr int32 SpanCuts(int32 Index){return (Index+2)*12;}
void Fall(const FHead& H,FPatch& Water,FPatch& Rock,FPatch& Veil,FPatch& Spray,int32 Index)
{
    const FDrop& D=Steps[Index];
    const double Phase=Index*3.;
    // Terraced, slightly undercut sandstone behind the curtain. The top
    // of each shelf continues under the preceding sheet's impact pool.
    const double Level=D.Top-40.;
    const double Tall=(Level+411.)*.5;
    for(int32 I=-1;I<=1;++I)
    {
        const auto P=H.At(D.X+I*D.Width*.43,D.Lip+262.,Level-Tall);
        Stone(Rock,P,{D.Width*.46,421.,Tall},2.1*I+Index+.46,0x535360,14);
    }
    // A solid wet backing follows the water just inside its arc. It
    // prevents overlapping transparent strands from exposing a hollow cliff.
    auto Arc=[&](double X,double T,double Depth)
    {
        const double Edge=(X-D.X)/D.Width;
        const double Run=FMath::Lerp(D.Lip,D.Foot,T)+Depth+
                         (56.*FMath::Sin(X*.012)+26.*FMath::Sin(X*.029+Phase))*(1.-T);
        const double Falloff=FMath::Pow(T,2.52);
        return H.At(X,Run,FMath::Lerp(D.Top,D.Bottom,Falloff)-
              82.*Edge*Edge+10.*FMath::Sin(X*.021+Phase)-Depth*(1.-T));
    };
    constexpr int32 Staves=18,RowsDown=FallRows;
    for(int32 J=0;J<=RowsDown;++J)for(int32 I=0;I<=Staves;I++)
    {
        const double U=double(I)/Staves,V=double(J)/RowsDown;
        const double X=D.X+(U-.5)*D.Width*(.79+.22*V);
        const uint32 K=Rock.Add(Arc(X,V,58.),{U,V},Tone(0x3c3934,.68+.23*FMath::Sin(I*1.7)));
        if(J&&I)Rock.Cell(K,Staves+1);
    }
    // Carry the opaque feeder over the brink under the translucent
    // curtain. Match vertices exactly at the join and tuck the end into
    // the wet backing, so there is no rectangular colour cutoff.
    {
        const int32 First=Water.Mesh.ProcVertexBuffer.Num();
        const int32 Span=SpanCuts(Index);
        for(int32 J=0;J<=RowsDown;++J)for(int32 I=0;I<=Span;++I)
        {
            const double U=double(I)/Span,V=double(J)/RowsDown;
            const double Spread=FMath::SmoothStep(.0,.32,V);
            const double X=D.X+(U-.5)*D.Width*(1.-.143*Spread+.18*V);
            const auto Start=Spill(H,Index,U);
            const auto Fold=Arc(X,V,6.+27.*FMath::SmoothStep(.11,.47,V));
            const FVector P=FMath::Lerp(Start-H.Rise*((D.Lip-D.Foot)*V)
                    -Up*((D.Top-D.Bottom)*FMath::Pow(V,2.52)),Fold,Spread);
            const uint32 K=Water.Add(P,{U*10.-5.,-12.+V*6.8},FColor(0,255,255,255));
            if(I&&J)Water.Cell(K,Span+1);
        }
        const int32 Lip=First-(Span+1)*(Index==0?FeederRows+1:1);
        for(int32 I=0;I<=Span;++I)
        {
            auto& A=Water.Mesh.ProcVertexBuffer[Lip+I];
            auto& B=Water.Mesh.ProcVertexBuffer[First+I];
            A.Normal+=B.Normal;
            B.Normal=A.Normal;
        }
    }
    // Divide around stone teeth. Offset UV phases avoid repeating a
    // single narrow water texture along the entire width of the cataract.
    const int32 Count=2+Index;
    for(int32 Band=0;Band<Count;Band++)
    {
        const double Offset=Phase+Band;
        const double Width=D.Width/Count;
        const double Mid=D.X+(Band+.5-Count*.5)*Width;
        const double Spread=.876+.17*FMath::Cos(Offset*2.381)+.17*FMath::Sin(Offset*4.29);
        const double Tongue=.53+.37*FMath::Cos(Band*3.771+Index*.941);
        for(int32 J=0;J<=RowsDown;++J)for(int32 I=0;I<=12;++I)
        {
            const double U=double(I)/12.,V=double(J)/RowsDown;
            const double Flare=FMath::SmoothStep(.38,.968,V);
            const double Ripple=FMath::Sin(V*6.13+Offset*1.35);
            const double EdgeWave=FMath::Sin(U*17.892+Offset*4.81+V*.971);
            const double X=Mid+(U-.5)*Width*(Spread+.261*Flare)+22.*Ripple+13.*EdgeWave*V;
            const double Project=(31.+Tongue*117.)*FMath::Sin(PI*V);
            auto P=Arc(X,V,0.)+H.Rise*(17.*FMath::Cos(U*11.+Offset)+37.*V*V*FMath::Sin(4.*U)
                -Project+EdgeWave*14.*Flare);
            P.Z+=V*(1.-V)*97.*(Tongue-.54)+Flare*12.*EdgeWave;
            {
                const FVector Lip=Spill(H,Index,(Band+U)/Count);
                P=FMath::Lerp(Lip-H.Rise*((D.Lip-D.Foot)*V)-Up*((D.Top-D.Bottom)*FMath::Pow(V,2.52)),
                               P,FMath::SmoothStep(0.,.24,V));
            }
            const uint32 K=Veil.Add(P,{U,Offset+.997*V});
            if(J&&I)Veil.Cell(K,13);
        }
        // Smaller detached ribbons occupy the shoulder of selected
        // tongues. Their outer arc falls clear of the main curtain.
        if(Index>0&&Band%2==Index%2)
        {
            const double Dir=(Index+Band*2)%3==1?1.:-1.;
            for(int32 J=0;J<=12;++J)for(int32 I=0;I<=3;++I)
            {
                const double U=I/3.,V=J/12.;
                const double Fuzz=FMath::Sin(8.17*V+Offset);
                const double X=Mid+Dir*Width*(.31+.087*V)+(U-.5)*(39.+26.*V)+15.*Fuzz;
                const double Launch=(168.+37.*Tongue)*FMath::Sin(PI*V);
                FVector P=Arc(X,V,0.)-H.Rise*(Launch+12.*Fuzz*V);
                const uint32 K=Veil.Add(P,{U,13.+Offset+.997*V});
                if(I&&J)Veil.Cell(K,4);
            }
        }
    }

    // M_River uses the foaming reach of the depth map at V = -40..-33.
    // These curved impact fans discharge onto the next lip or the channel.
    // The last pool disappears below the channel. The other two are
    // welded to the next curved brink instead of sticking out over it.
    const bool Next=Index+1<int32(UE_ARRAY_COUNT(Steps));
    const int32 Span=Next?SpanCuts(Index+1):24;
    for(int32 J=0;J<=PoolRows;++J)for(int32 I=0;I<=Span;++I)
    {
        const double U=double(I)/Span,V=J/double(PoolRows);
        const double X=D.X+(U-.5)*D.Width*(1.+V*.29);
        const double Z=D.Bottom+81.+10.*FMath::Cos(X*.067+V*13.)-V*21.-(V*V)*36.;
        FVector P=H.At(X,D.Foot+349.-(Next?83.:602.)*V,Z);
        const double Roll=FMath::SmoothStep(.0,1.,V);
        if(Next)
        {
            const FVector Lip=Spill(H,Index+1,U);
            P=J==PoolRows?Lip:FMath::Lerp(P,Lip,Roll);
        }
        else P.Z-=153.*FMath::SmoothStep(.49,1.,V)+91.*FMath::Pow(2.*U-1.,4.);
        const auto Ink=FColor(Next?uint8(255.*(1.-Roll)):255,255,255,255);
        const uint32 Id=Water.Add(P,{(U-.5)*10.,Next?-40.+28.*V:-40.+7.*V},Ink);
        if(I&&J)Water.Cell(Id,Span+1);
    }

    // Feathered cool spray above the impact. A few depth-separated,
    // irregular half domes blend into the moving foam with no tick or emitters.
    for(int32 I=-2;I<=2;++I)
    {
        const double A=Phase+I*17.4;
        const double X=D.X+I*D.Width*.219+FMath::Sin(A)*36.;
        const double Y=D.Foot-76.+FMath::Cos(A)*85.;
        for(int32 J=0;J<=6;++J)for(int32 K=0;K<=12;++K)
        {
            const double U=K/12.,V=J/6.;
            const double Fuzz=1.+.11*FMath::Sin(K*1.84+A);
            const double R=(237.+55.*FMath::Sin(A))*V*Fuzz;
            const double Vary=(.23+.14*FMath::Cos(K*1.2+J*.65+A))*(.21+.79*FMath::Sin(PI*U));
            const auto P=H.At(X+R*FMath::Cos(PI*U),Y-48.*(1.-V*V),D.Bottom+12.+V*(31.+23.*FMath::Cos(1.63*K+A))+R*.89*FMath::Sin(PI*U));
            const uint32 Id=Spray.Add(P,{U,V},Tone(0xceeff1,1.,Vary*(1.-V*V)));
            if(J&&K)Spray.Cell(Id,13);
        }
        if(I==0||I==(Index==1?1:-1))continue;
        const double R=76.+41.*FMath::Cos(A);
        Stone(Rock,H.At(X,Y-31.,D.Bottom+11.),{R*1.3,R,1.22*R},A,0x414650,9);
    }
}

void Ridge(const FHead& H,FPatch& Rock)
{
    // Fractured shoulders step down towards the stream; the highest
    // masses sit behind the upper lip, leaving the view from the car open.
    for(double Sign:{-1.,1.})for(int32 I=0;I<5;I++)
    {
        const double A=5.1*I+Sign*.84;
        const double Height=FMath::Min(377.+I*218.+194.*FMath::Cos(A),I>=3?(Sign<0.?823.:911.):1040.);
        const double R=359.+83.*FMath::Cos(A*2.);
        const auto P=H.At(Sign*(934.+74.*FMath::Cos(A)+FMath::Max(I-2,0)*131.),518.+I*551.,Height-283.);
        Stone(Rock,P,{R*1.1,468.,Height},A,Sign<0.?0x545365:0x665f58,14);
        Stone(Rock,P+Up*Height*.65,{R*.89,377.,Height*.36},A+1.,0x686366);
        for(int32 K=0;K<3;++K)
        {
            const double T=K*.55-.49;
            const double R2=134.+76.*FMath::Cos(K*2.+A);
            const auto Crag=P+Up*T*Height-H.Rise*316.-H.Across*Sign*151.;
            Stone(Rock,Crag,{R2*1.2,R2*.94,R2*1.45},A-K,0x554d49);
        }
    }
    // The clipped valley floor behind the switchback is masked with a
    // broken talus slope. These are isolated rocks, not a folded offset strip.
    const double L=CRFoundryRoad::Length();
    for(int32 I=0;I<13;++I)
    {
        const double F=.454+I*.0027;
        const double W=FMath::Lerp(4230.,3300.,FMath::SmoothStep(.454,.47,F));
        const double A=1.77*I;
        const double Height=641.+220.*FMath::Sin(A);
        const auto P=CRFoundryRoad::Point(F*L,-W,-266.+Height*.38);
        Stone(Rock,P,{540.,486.,Height},A,0x716054,12);
    }
}

#include "CRPassCanyonArt.inl"
}

void Build(AActor* Owner,FCRGroundCover& Understory)
{
    using namespace Detail;
    if(!IsValid(Owner)||!Owner->GetRootComponent())return;
    FPatch Rock,River,Curtains,Spray;
    Stream(Rock,River);
    const FHead Head;
    Ridge(Head,Rock);
    Headwater(Head,River,Rock);
    for(int32 I=0;I<UE_ARRAY_COUNT(Steps);++I)Fall(Head,River,Rock,Curtains,Spray,I);
    FPatch Groves;
    CanyonArt::BuildBluffs(Head,Rock,Groves,&Understory);
    Groves.Install(Owner,TEXT("PassOak"),TEXT("FP_RedCanyonGrove"),19600);
    Rock.Install(Owner,TEXT("CircuitRock"),TEXT("FP_RapidsShore"),35400);
    River.Install(Owner,TEXT("River"),TEXT("FP_Rapids"),33000);
    Curtains.Install(Owner,TEXT("Cascade"),TEXT("FP_ThreeFalls"),30500,1);
    Spray.Install(Owner,TEXT("Fade"),TEXT("FP_Spray"),19500,2);
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCascadeRoom,"CrashEscape.Foundry.Cascade",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCascadeRoom::RunTest(const FString& Parameters)
{
    using namespace Detail;
    FPatch Shore,Water,Curtains,Spray;
    Stream(Shore,Water);
    const FHead H;
    Ridge(H,Shore);
    const int32 First=Water.Mesh.ProcVertexBuffer.Num();
    const int32 Start=Water.Mesh.ProcIndexBuffer.Num();
    Headwater(H,Water,Shore);
    const int32 Stop=Water.Mesh.ProcIndexBuffer.Num();
    for(int32 I=0;I<UE_ARRAY_COUNT(Steps);++I)Fall(H,Water,Shore,Curtains,Spray,I);
    const double L=CRFoundryRoad::Length();
    bool Clear=true,Orientation=true,Finite=true;
    int32 Total=0;
    for(const auto* Patch:{&Shore,&Water,&Curtains,&Spray})
    {
        const auto& Section=Patch->Mesh;
        Total+=Section.ProcIndexBuffer.Num()/3;
        for(const auto& V:Section.ProcVertexBuffer)
        {
            Finite&=!V.Position.ContainsNaN()&&!V.Normal.ContainsNaN()&&!V.UV0.ContainsNaN();
            double Side=0.;
            const auto F=CRFoundryRoad::Project(V.Position,Side)/L;
            Clear&=F>.40&&F<.55&&Side< -1240.;
        }
    }
    const auto& Flow=Water.Mesh;
    for(int I=Start;I<Stop;I+=3)
    {
        const auto& A=Flow.ProcVertexBuffer[Flow.ProcIndexBuffer[I]];
        const auto& B=Flow.ProcVertexBuffer[Flow.ProcIndexBuffer[I+1]];
        const auto& C=Flow.ProcVertexBuffer[Flow.ProcIndexBuffer[I+2]];
        Orientation&=(((C.Position-A.Position)^(B.Position-A.Position)).Z>0.);
    }
    for(int K=0;K<=FeederWidth;++K)
    {
        const auto& Lip=Flow.ProcVertexBuffer[First+K];
        const auto& Source=Flow.ProcVertexBuffer[First+K+FeederRows*(FeederWidth+1)];
        const int Band=K>12?1:0;
        const auto& Top=Curtains.Mesh.ProcVertexBuffer[Band*20*13+K-Band*12];
        const auto& Roll=Flow.ProcVertexBuffer[First+(FeederRows+1)*(FeederWidth+1)+K];
        Orientation&=Lip.Position.Equals(Top.Position,.01)&&Source.UV0.Y<Lip.UV0.Y&&Source.Position.Z>Lip.Position.Z;
        Orientation&=Lip.Position.Equals(Roll.Position,.01)&&Lip.UV0.Equals(Roll.UV0,.001)
                    &&Lip.Normal.Equals(Roll.Normal,.001)&&Lip.Normal.Z>0.;
    }
    int32 RollStart=First+(FeederRows+1)*(FeederWidth+1);
    for(int32 Step=1;Step<int32(UE_ARRAY_COUNT(Steps));++Step)
    {
        RollStart+=(SpanCuts(Step-1)+1)*(FallRows+1)+(SpanCuts(Step)+1)*(PoolRows+1);
        for(int32 K=0;K<=SpanCuts(Step);++K)
        {
            const auto& A=Flow.ProcVertexBuffer[RollStart+K];
            const auto& B=Flow.ProcVertexBuffer[RollStart-SpanCuts(Step)-1+K];
            Orientation&=A.Position.Equals(B.Position,.01)&&A.Normal.Equals(B.Normal,.001)
                      &&A.UV0.Equals(B.UV0,.001)&&A.Color==B.Color;
        }
    }
    for(int32 I=0;I<Rows*16*6;I+=3)
    {
        const auto A=Flow.ProcVertexBuffer[Flow.ProcIndexBuffer[I]].Position;
        const auto B=Flow.ProcVertexBuffer[Flow.ProcIndexBuffer[I+1]].Position;
        const auto C=Flow.ProcVertexBuffer[Flow.ProcIndexBuffer[I+2]].Position;
        Orientation&=((C-A)^(B-A)).Z>0.;
    }
    for(int32 I=0;I<Rows*8*6;I+=3)
    {
        for(int32 K=0;K<3;K++)
        {
            const auto& S=Shore.Mesh;
            const auto& A=S.ProcVertexBuffer[S.ProcIndexBuffer[I+K]].Position;
            const auto& B=S.ProcVertexBuffer[S.ProcIndexBuffer[I+(K+1)%3]].Position;
            if(K==0)Orientation&=FMath::Abs(A.Z-B.Z)<410.;
            Orientation&=FVector::Dist(A,B)<2040.;
        }
    }
    TestTrue(TEXT("No section intersects a racing lane"),Clear);
    TestTrue(TEXT("The inside bank never folds"),Orientation);
    TestTrue(TEXT("Finite vertex data"),Finite);
    TestTrue(TEXT("Batched geometry budget"),Total>0&&Total<62000);
    // Keep an independent ceiling for the added landscape. The waterfall's
    // original budget and the clearance test above remain in force.
    FPatch BluffTest,GroveTest;
    CanyonArt::BuildBluffs(H,BluffTest,GroveTest);
    int32 ArtTriangles=0;
    bool InBounds=true;
    for(const auto* Patch:{&BluffTest,&GroveTest})
    {
        const auto& Data=Patch->Mesh;
        ArtTriangles+=Data.ProcIndexBuffer.Num()/3;
        for(const auto& P:Data.ProcVertexBuffer)
        {
            double Side=0.;
            const double Progress=CRFoundryRoad::Project(P.Position,Side)/L;
            InBounds&=Progress>.40&&Progress<.55&&Side< -1240.&&
                !P.Position.ContainsNaN()&&!P.Normal.ContainsNaN()&&!P.UV0.ContainsNaN();
        }
    }
    TestTrue(TEXT("Canyon rock and foliage clear both racing lanes"),InBounds);
    TestTrue(TEXT("Canyon detail stays in its two existing material groups"),ArtTriangles>0&&ArtTriangles<18000);
    return true;
}
#endif
}
