// All dimensions are local centimetres, with the origin on the plunge
// pool. Every headland has a submerged foot and a capped, gently tilted
// top. Ground and foliage share the same crown samples as their roots.
namespace CanyonArt
{
constexpr double Circle=2.*UE_DOUBLE_PI;
struct FBench
{
    double X,Y,Half,Depth,High;
    double Azimuth;
    uint32 Rock;
};

void Twig(FPatch& Wood,FVector Base,FVector Tip,double Width)
{
    const FVector Axis=(Tip-Base).GetSafeNormal();
    const FVector Across=(FVector::RightVector^Axis).GetSafeNormal();
    const FVector Along=Axis^Across;
    for(int32 I=0;I<=5;++I)
    {
        const double A=Circle*I/5.;
        const FVector Out=(Across*FMath::Cos(A)+Along*FMath::Sin(A))*Width;
        Wood.Add(Base+Out,{.49,.47},Tone(0x56352a));
        const uint32 K=Wood.Add(Tip+Out*.53,{.51,.49},Tone(0x886145));
        if(I){Wood.Face(K-3,K,K-1);Wood.Face(K-3,K-2,K);}
    }
}

void Crown(FPatch& Leaf,FVector Root,FVector X,FVector Y,double Height,double Phase,uint32 Colour)
{
    // Three arched sprays form an open crown. Grade the undersides into
    // shadow while the lobed cutouts preserve narrow gaps against the sky.
    for(int32 I=0;I<3;++I)
    {
        const double A=Phase+I*2.399963;
        const FVector Axis=X*FMath::Cos(A)+Y*FMath::Sin(A);
        const FVector Normal=(X*FMath::Sin(A)-Y*FMath::Cos(A))*.34;
        for(int J=-1;J<=1;++J)
        {
            const FVector Edge=Root+Axis*double(J)+Normal*(1.-J*J);
            Leaf.Add(Edge-Up*(Height*(.72+.21*J*J)),{.5+.5*J,1.},Tone(Colour,.71));
            const uint32 K=Leaf.Add(Edge+Up*(Height*(1.12-.33*J*J))+
                Normal*.53,{.5+.5*J,0.},Tone(Colour,1.63+.29*FMath::Sin(A)));
            if(J>-1){Leaf.Face(K-3,K-2,K-1);Leaf.Face(K-1,K-2,K);}
        }
    }
}

void Grove(const FHead& H,FPatch& Trees,FVector Base,double Scale,double Seed,bool Tall)
{
    const double Lean=FMath::Cos(Seed)*.141;
    const FVector Axis=H.Across*FMath::Cos(Seed)+H.Rise*FMath::Sin(Seed);
    const FVector Width=Up^Axis;
    const FVector Shoulder=Base+(Up*.41+Axis*Lean)*Scale;
    const FVector Top=Base+(Up*.79+Axis*Lean*.72)*Scale;
    Twig(Trees,Base-Up*(Scale*.26),Shoulder,Scale*.062);
    Twig(Trees,Shoulder,Top,Scale*.043);
    if(Tall)
    {
        for(int32 I=0;I<5;++I)
        {
            const double T=I*.19;
            const double Span=Scale*(.254-.195*T);
            const FVector Centre=FMath::Lerp(Shoulder,Top,T*1.35);
            Crown(Trees,Centre,Axis*Span,Width*(Span*1.07),Scale*.204,Seed+I*3.1,I>2?0x596035:0x34472d);
        }
        return;
    }
    for(int32 I=0;I<5;++I)
    {
        const double Angle=Seed+I*2.39;
        const FVector Out=Axis*FMath::Cos(Angle)+Width*FMath::Sin(Angle);
        const FVector Fork=Shoulder+Out*(Scale*(.398-.042*I))+Up*(Scale*(.091+.086*I));
        Twig(Trees,Shoulder,Fork,Scale*.034);
        Crown(Trees,Fork,Out*(Scale*.351),(Up^Out)*(Scale*.282),Scale*.232,Angle,
              I%2?0xa38b3c:0x778036);
        Crown(Trees,Fork+Out*(Scale*.183)+Up*(Scale*.097),Out*(Scale*.191),(Up^Out)*(Scale*.232),
              Scale*.17,Angle+.84,I%2?0xb09238:0x768536);
    }
}

// The original footprint and crown are the anchors for the shoreline
// and trees. Extra cross sections face the waterfall and the approach.
void Terrace(const FHead& H,FPatch& Rock,FPatch& Trees,const FBench& B,int32 Index,FCRGroundCover* Understory)
{
    constexpr int32 Anchors=15;
    const int32 Cuts=B.High>2000.?7:0;
    const int32 Faces=Anchors+Cuts;
    // Each recess is a fold in the same skin, with the two lips and the
    // softer band sharing their vertices. Nothing projects out of the rock
    // as a separate plane. T, radius, soft-rock retreat, mineral brightness.
    struct FBed { double T,Radius,Retreat,Gain; };
    constexpr FBed Beds[]={
        {0.,  1.093,0.,  .41}, {.32, 1.065,0.,  .64}, {.420,1.020,.00,.79},
        {.490, .966,.02, .87}, {.517, .951,.07, .67}, {.552, .889,.00,1.05},
        {.664, .879,.01, .94}, {.704, .812,.074,.60}, {.736, .827,.00,1.12},
        {.855, .809,.015,.96}, {.898, .765,.062,.64}, {.923, .749,.00,1.07},
        {.977, .694,.00,1.03}, {1.,   .641,.00,1.10}};
    constexpr double ShoreProfile[]={1.093,1.065,1.02,.939,.954,.834,.825};
    const double Seed=Index*3.71;
    const FVector Origin=H.At(B.X,B.Y,B.High);
    const FVector X=H.Across*FMath::Cos(B.Azimuth)+H.Rise*FMath::Sin(B.Azimuth);
    const FVector Y=Up^X;
    const double Relief=FMath::Min(B.High+392.,2250.);
    const uint32 Start=Rock.Mesh.ProcVertexBuffer.Num();
    const auto Column=[Cuts](int32 I){return I+FMath::Min(I,Cuts);};
    for(int32 J=0;J<int32(UE_ARRAY_COUNT(Beds));++J)
    {
        const FBed& Layer=Beds[J];
        const double T=Layer.T;
        // The lowest ledges touch the headwater. Keep their footprint.
        const bool Shore=B.High<900.&&J<int32(UE_ARRAY_COUNT(ShoreProfile));
        const double Radius=Shore?ShoreProfile[J]:Layer.Radius;
        const double Wall=Shore?0.:FMath::SmoothStep(.32,.54,T)*FMath::SmoothStep(.0,.115,1.-T);
        const double PlaneOffset=.023*FMath::Sin(Seed+T*9.)+.012*FMath::Cos(Seed*.62-5.*T);
        for(int32 I=0;I<=Anchors;++I)
        {
            const double A=Circle*(I%Anchors)/Anchors;
            const double Fracture=FMath::Cos(5.*A+Seed)+.46*FMath::Sin(7.*A-Seed);
            const double Fold=.073*Fracture+.051*FMath::Sin(3.*A+T*.97)+.021*FMath::Cos(Seed+4.8*T);
            const double Slope=.036*FMath::Sin(A+Seed*.61)+.019*FMath::Cos(A*3.+1.47*Seed);
            const double FacePhase=3.*A+Seed*.58;
            const double Rib=.5+.5*FMath::Cos(FacePhase+.46*T);
            const double Joint=.5+.5*FMath::Sin(6.*A-Seed*1.72+.57*T);
            // The eroded ledges die out where they meet a buttress. A fault
            // crosses several beds, losing depth on the resistant cap.
            const double Wear=.47+.33*FMath::Sin(2.*A-Seed*.81+5.*T)+.20*Joint;
            const double Bedding=Layer.Retreat*(.24+1.11*Wear);
            const double Fissure=Joint*Joint*(.067+.084*Wear);
            const double Recess=Fissure+Bedding;
            // Diagonal runoff grooves terminate in deeper notches on the soft beds.
            const double Gully=FMath::Pow(FMath::Max(.0,FMath::Cos(4.*A+Seed+.67*T+.41*Fracture)),4.);
            const double Spur=.53+.47*FMath::Cos(A*2.-Seed*1.9);
            const double R=Radius*(1.+Fold+Wall*(.068*Rib-Recess+.076*Spur-.105*Gully));
            const double Xo=FMath::Cos(A),Yo=FMath::Sin(A);
            const double Corner=.34-Wall*(.085+.123*Joint);
            const double U=((1.+Corner)*Xo-Corner*Xo*Xo*Xo)*R;
            const double V=((1.+Corner)*Yo-Corner*Yo*Yo*Yo)*R;
            const double Dip=Wall*(PlaneOffset+.017*FMath::Sin(FacePhase+T*2.7)
                                  +.008*FMath::Sin(7.*A+Seed+4.1*T));
            const double Crest=Shore?.0:FMath::SmoothStep(.67,.96,T);
            const double Breakout=.078*(Spur-.36)-.064*Gully+.028*FMath::Sin(2.*A-Seed);
            const double Z=J?Relief*(T-1.+Slope+.014*Fracture+Dip+Crest*Breakout):-B.High-2940.;
            const FVector P=Origin+X*((U+.054*(1.-T))*B.Half)+Y*(V*B.Depth)+Up*Z;
            const double Light=Layer.Gain*(.96+.115*Fracture+.116*Xo)*(1.-Wall*(Fissure+2.32*Bedding+.222*Gully));
            const uint32 Dye=J>=12?0xc98054:Layer.Retreat>.04?0xa75536:
                             (J==5||J==8||J==11)?0xc67448:B.Rock;
            if(I>0&&I<=Cuts)
            {
                // Vary joint depth and lean, retaining straight edges on the
                // two end rings so that each original support is unchanged.
                const double Break=.5+.5*FMath::Cos(I*2.37+Seed);
                const double Split=.5+Wall*(.117*FMath::Sin(Seed+I*3.53)+.21*(T-.72));
                FVector Q=FMath::Lerp(Rock.Mesh.ProcVertexBuffer.Last().Position,P,Split);
                const double Cut=Wall*(.018+.131*Break*Break+.37*Bedding);
                const FVector Radial=Q-Origin;
                Q-=(Radial-Up*Radial.Z)*Cut;
                const uint32 M=Rock.Add(Q,{(I-1.+Split)*.237,T},Tone(Dye,Light*(1.-1.57*Cut)));
                if(J)Rock.Cell(M,Faces+1);
            }
            const uint32 K=Rock.Add(P,{I*.237,T},Tone(Dye,Light));
            if(I&&J)Rock.Cell(K,Faces+1);
        }
    }
    const uint32 Lid=Rock.Add(Origin+Up*(.018*Relief),{.5,.5},Tone(0xd99868));
    const uint32 Top=Start+(UE_ARRAY_COUNT(Beds)-1)*(Faces+1);
    for(int32 I=0;I<Faces;++I)Rock.Face(Lid,Top+I+1,Top+I);
    for(int32 J=0;J<int32(UE_ARRAY_COUNT(Beds));++J)
    {
        const uint32 K=Start+J*(Faces+1);
        auto& First=Rock.Mesh.ProcVertexBuffer[K].Normal;
        auto& Last=Rock.Mesh.ProcVertexBuffer[K+Faces].Normal;
        First+=Last;
        Last=First;
    }
    // Trees and brush on accessible ledges follow a barycentric point.
    // Upper, sun-scorched towers have no full-height trees.
    const bool Tower=B.High>3980.;
    const int32 Count=Tower?4:(B.Half>860.?13:6);
    for(int32 I=0;I<Count;++I)
    {
        const int32 Edge=(I*11+Index*7)%Anchors;
        const FVector Rim=FMath::Lerp(Rock.Mesh.ProcVertexBuffer[Top+Column(Edge)].Position,
                                      Rock.Mesh.ProcVertexBuffer[Top+Column(Edge+1)].Position,.31);
        const double W=.5+.5*FMath::Cos(Seed+3.46*I);
        const FVector P=FMath::Lerp(Origin+Up*(.018*Relief),Rim,.45+.481*W);
        const bool Tall=!Tower&&I%4==0&&Index!=12;
        if(Understory&&Understory->Ledge(P,Tall?210.+137.*W:74.+80.*W,Seed+I))continue;
        if(Tall)
            Grove(H,Trees,P,117.+FMath::Min(B.Half*.26,279.)*(.44+W),Seed+I,I%3==0);
        else
        {
            const double Width=33.+54.*W;
            Crown(Trees,P+Up*12.,X*Width,Y*(Width*.84),Width*.82,Seed+I,
                  I%3==0?0xc29746:I%3==1?0x93904d:0x606739);
        }
    }
}

// Upper terraces follow the actual ravine instead of continuing through
// the channel. The opening to the east frames the mill and the sunset.
constexpr FBench Bluffs[]={
    {-6440.,4330.,1580.,1390.,4010., .14,0xb85d3e},
    {-6410.,4570.,1200.,1020.,5450., .16,0xac5136},
    {-6520.,4830., 913., 905.,6870.,-.19,0xc1643e},
    {-5500.,4610., 523., 694.,6360., .08,0xad4f34},
    {-4680.,4250., 610., 638.,5740., .31,0xc36a43},
    {-4050.,3950., 858., 593.,4420., .14,0xac5035},
    {-3620.,3260.,1300., 860.,3270.,-.23,0xba5a3c},
    {-4190.,2160.,1720., 902.,2440.,-.24,0xb56a43},
    {-3580.,1220.,1500., 913.,1680.,-.19,0xbc643e},
    {-2080.,2480., 873., 933.,2010., .19,0xcc7650},
    {-1810.,1370., 977., 633.,1180.,-.21,0xc2774b},
    {-1910., 663., 918., 636., 690., .25,0xb46342},
    {-1410., 226., 580., 516., 362.,-.41,0x985139},
    { 1400.,2960., 772., 624.,1790.,-.27,0xae5d45},
    { 1420.,2090., 547., 630.,1090., .08,0xab5534},
    { 1241.,1090., 349., 554., 652., .07,0xbd6e41},
    {-1315.,6100., 807., 518.,3530.,-.34,0xb16d45},
    {-1940.,7080., 814., 485.,4220., .13,0xa65d3b},
    {-2060.,7260., 510., 445.,4860., .16,0xbf7245},
    {-7200.,1940.,1610.,1124.,3030., .31,0x9a543b},
    {-5820., 824.,1290., 816.,1870.,-.34,0xb5714d}
};

void BuildBluffs(const FHead& H,FPatch& Rock,FPatch& Trees,FCRGroundCover* Understory=nullptr)
{
    Rock.Mesh.ProcVertexBuffer.Reserve(6000);
    Trees.Mesh.ProcVertexBuffer.Reserve(8100);
    for(int32 I=0;I<int32(UE_ARRAY_COUNT(Bluffs));++I)Terrace(H,Rock,Trees,Bluffs[I],I,Understory);
}
}
