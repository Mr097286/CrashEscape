// Included inside FPassDetails. The tree sits at a vertex of the pass meadow,
// on the outside of the new approach. Local X runs along the longest bough,
// local Y points down the sunlit bank towards the viewer. Units are centimetres.
static FVector OakFoot(){return {-23418.51,-16650.50,470.01};}

void MeadowOak(AActor* Owner,UMaterialInterface* TimberMat,UMaterialInterface* LeafMat)
{
    FStrip Wood,Leaves;
    const auto Top=FVector::UpVector;
    const auto Right=FVector(.90,-.435,0.).GetSafeNormal();
    const auto Front=Top^Right;
    const auto Origin=OakFoot();
    auto Place=[&](double A,double B,double H){return Origin+Right*A+Front*B+Top*H;};
    struct FKnot {double A,B,H,Radius;};
    // Parallel transport keeps a single bark ridge running around a change
    // of direction. The trunk and large limbs have helical fluting and extra
    // rings at the inside of a bend. Smaller twigs use the same tapered sweep.
    auto Sweep=[&](std::initializer_list<FKnot> Path,uint32 Sides,double Seed,uint32 Colour,int32 Steps)
    {
        const int32 Count=int32(Path.size());
        const auto* Nodes=Path.begin();
        auto Centre=[&](int32 J){
            const auto& Node=Nodes[FMath::Clamp(J,0,Count-1)];
            return Place(Node.A,Node.B,Node.H);
        };
        // The 1 x 2 m oak scan follows each limb. An integer number of tiles
        // around the girth keeps the back seam continuous as the limb tapers.
        const int32 Wraps=FMath::Max(1,FMath::RoundToInt(2.*UE_DOUBLE_PI*Nodes[0].Radius/156.));
        const uint32 Stride=Sides+1;
        double Distance=0.;
        FVector Previous=Centre(0);
        FVector U=Front;
        for(int32 J=0;J<=(Count-1)*Steps;++J)
        {
            const int32 I=FMath::Min(J/Steps,Count-2);
            const double T=double(J-I*Steps)/Steps;
            const auto A=Centre(I),B=Centre(I+1);
            const auto L=(B-Centre(I-1))*.39,R=(Centre(I+2)-A)*.39;
            const auto P=FMath::CubicInterp(A,L,B,R,T);
            Distance+=(P-Previous).Size();
            Previous=P;
            const auto Axis=((B-A)*(6.*T*(1.-T))+L*((1.-T)*(1.-3.*T))+R*(T*(3.*T-2.))).GetSafeNormal();
            U=(U-Axis*(U|Axis)).GetSafeNormal(1.e-9,Right);
            const auto V=Axis^U;
            const double Radius=FMath::Lerp(Nodes[I].Radius,Nodes[I+1].Radius,T);
            const double Twist=Seed+.045*J;
            const uint32 First=Wood.Mesh.ProcVertexBuffer.Num();
            for(uint32 K=0;K<Sides;++K)
            {
                const double Angle=K*(2.*UE_DOUBLE_PI/Sides)+Twist;
                const auto Dir=U*FMath::Cos(Angle)+V*FMath::Sin(Angle);
                const double Ridge=.53*FMath::Sin(3.*Angle+Seed)+.29*FMath::Cos(6.*Angle-.17*J);
                const double Flute=FMath::Cos(5.*Angle-.21*J+Seed);
                const double Bark=Sides>=10?.153*Ridge+.087*Flute:.08*Ridge;
                const auto N=(Dir+(Axis^Dir)*(.22*Ridge)+Axis*.074).GetSafeNormal();
                const uint32 Q=Wood.Point(P+Dir*(Radius*(1.+Bark)),N,Colour,
                    .91+.35*Ridge+.21*Flute+.08*FMath::Sin(Angle-Seed));
                auto& Vertex=Wood.Mesh.ProcVertexBuffer[Q];
                Vertex.Tangent=FProcMeshTangent((Axis^N).GetSafeNormal(),true);
                Vertex.UV0={Seed+double(K)*Wraps/Sides,.53*Seed-Distance/283.};
            }
            // Duplicate only UVs at the seam. Identical positions/normals avoid
            // both an interpolation stripe and a crack in the existing surface.
            auto Seam=Wood.Mesh.ProcVertexBuffer[First];
            Seam.UV0.X+=Wraps;
            Wood.Mesh.ProcVertexBuffer.Add(Seam);
            if(J)for(uint32 K=0;K<Sides;++K)
            {
                const uint32 A0=First+K,B0=A0+1;
                Wood.Mesh.ProcIndexBuffer.Append({A0-Stride,A0,B0,B0,B0-Stride,A0-Stride});
            }
            if(J==(Count-1)*Steps)for(uint32 K=1;K+1<Sides;++K)
                Wood.Mesh.ProcIndexBuffer.Append({First,First+K+1,First+K});
        }
    };
    constexpr uint32 Bark=0x775541,Hearth=0x584236,Silver=0x896a4a;
    // The asymmetric buttress and exposed roots carry the bend over a rocky sill.
    Sweep({{0,0,-94,177},{-7,0,24,139},{9,0,119,107},{53,7,213,101},
           {119,13,277,87},{190,27,321,74},{276,28,383,66},
           {344,17,421,58},{428,9,443,54},{493,7,483,46}},24,.83,Bark,4);
    Sweep({{-70,76,-16,57},{-67,83,109,42},{-21,78,208,37},{67,86,286,26},
           {145,75,345,21},{239,48,425,11},{276,18,443,4}},9,.7,Silver,2);
    Sweep({{33,98,-35,58},{25,107,93,33},{59,93,184,30},{130,75,257,17},
           {222,63,324,15},{271,61,379,11},{355,31,423,4}},10,1.43,Hearth,2);
    Sweep({{2,24,164,45},{62,73,79,46},{140,103,30,34},{225,95,11,26},
           {309,144,-14,19},{404,188,-28,13},{530,207,-95,5}},12,.38,Bark,2);
    Sweep({{105,16,224,43},{120,31,126,37},{170,6,89,29},{253,-31,39,20},
           {345,-25,19,14},{422,-16,-41,3}},10,1.9,Silver,3);
    Sweep({{18,61,110,58},{-14,137,33,40},{-32,210,-6,32},{-4,267,-21,23},
           {94,341,-64,12},{84,390,-132,4}},11,3.8,Bark,2);
    Sweep({{-47,37,106,55},{-131,48,68,42},{-214,15,54,30},{-266,68,31,18},
           {-351,120,-44,5}},10,2.4,Hearth,2);
    Sweep({{61,-42,187,52},{0,-128,92,42},{-55,-225,74,25},{-152,-252,54,5}},9,.67,Silver,2);

    // Low broken left branch, ascending leader, then the wind-bent right arm.
    Sweep({{117,11,290,64},{60,31,380,51},{-18,63,422,39},{-135,102,416,30},
           {-208,119,384,23},{-257,141,326,17},{-345,153,297,9},{-417,165,282,3}},12,1.,Hearth,3);
    Sweep({{-20,54,419,36},{-60,48,505,30},{-107,23,558,21},
           {-94,18,623,15},{-175,3,683,7},{-192,-7,763,3}},11,.44,Bark,3);
    Sweep({{194,12,324,62},{219,-18,421,51},{292,-53,496,45},{351,-75,591,42},
           {389,-72,680,33},{478,-50,760,26},{475,10,838,18},{510,41,932,10},{542,52,1018,4}},15,2.16,Bark,3);
    Sweep({{339,-71,587,35},{284,-83,660,29},{270,-34,745,19},{204,-20,782,11},
           {187,4,894,4}},9,.65,Hearth,3);
    Sweep({{380,-69,673,30},{344,-139,772,26},{362,-227,834,20},
           {316,-273,946,15},{357,-349,1021,4}},9,1.11,Silver,2);
    Sweep({{478,-52,766,23},{599,-65,793,22},{675,-58,865,15},{733,-47,951,7},{791,-85,975,3}},10,1.76,Hearth,3);
    Sweep({{328,14,414,60},{439,10,467,55},{532,25,523,46},{642,74,515,38},
           {749,102,548,35},{815,128,615,28},{914,123,660,23},{992,107,702,17},
           {1120,82,697,14},{1259,63,756,10},{1397,87,757,4}},14,.27,Bark,3);
    Sweep({{909,120,653,21},{983,147,623,19},{1056,185,550,13},{1166,208,526,7},
           {1251,202,472,4},{1315,210,481,2}},8,2.04,Hearth,2);
    Sweep({{516,18,517,32},{614,-89,589,23},{625,-165,652,18},{691,-286,705,10},
           {769,-359,754,4}},10,2.36,Silver,2);
    Sweep({{447,12,463,30},{545,103,430,23},{647,172,433,16},{753,232,396,9},
           {783,281,349,3}},8,3.29,Bark,2);
    Sweep({{184,18,328,32},{120,-110,374,27},{45,-235,420,21},{-31,-278,539,17},
           {-121,-340,562,9},{-175,-409,632,4}},8,.69,Bark,2);
    Sweep({{657,79,514,26},{730,159,578,22},{825,247,641,17},
           {848,357,717,11},{904,416,782,3}},9,.71,Hearth,2);
    Sweep({{397,-69,668,31},{392,44,747,22},{411,173,797,18},
           {341,246,846,13},{219,292,871,7},{134,305,912,3}},9,4.2,Silver,2);

    struct FCrownSeat
    {
        double A,B,H;      // wood attachment
        double X1,Y1,Z1;   // centre of this spray
        double Width,Depth;
    };
    constexpr FCrownSeat Seats[]={
        {-345,153,297,-464,168,353,167,84},{-257,141,326,-314,54,462,123,83},
        {-175,3,683,-328,-58,641,167,118},{-107,23,558,-201,113,570,133,91},
        {-192,-7,763,-220,-7,775,191,126},{-94,18,623,-19,-54,723,143,96},
        {-175,-409,632,-230,-415,647,176,132},{45,-235,420,-44,-392,574,142,88},
        {187,4,894,87,28,926,161,114},{204,-20,782,129,-140,809,138,122},
        {270,-34,745,233,38,819,104,75},{357,-349,1021,306,-407,1069,207,131},
        {316,-273,946,168,-271,1039,137,111},{362,-227,834,495,-352,921,231,141},
        {542,52,1018,583,68,1165,217,173},{510,41,932,413,75,1087,197,143},
        {475,10,838,496,120,928,160,103},{341,246,846,287,323,959,134,85},
        {134,305,912,84,310,881,181,125},{733,-47,951,675,-58,1042,183,136},
        {791,-85,975,853,-126,1014,185,108},{675,-58,865,779,-224,897,142,111},
        {691,-286,705,648,-343,773,147,101},{769,-359,754,870,-436,788,190,126},
        {848,357,717,749,368,805,121,90},{904,416,782,929,440,852,153,110},
        {814,128,615,817,51,723,118,92},{992,107,702,1017,77,858,158,132},
        {992,107,702,1119,61,804,135,94},{1120,82,697,1261,13,801,167,127},
        {1259,63,756,1364,22,729,144,122},{1397,87,757,1479,117,642,158,110},
        {1056,185,550,1109,198,590,89,73},{1251,202,472,1307,212,470,97,48},
        {783,281,349,802,283,348,97,73},{647,172,433,631,219,348,96,79}
    };
    // Small leaf fans break the edges, with patches of sunlight above and
    // cooler, sparse lower folds. Leave the underside of the long arm open.
    for(int32 I=0;I<UE_ARRAY_COUNT(Seats);++I)
    {
        const auto& S=Seats[I];
        const double Phase=I*2.399963+.29;
        const double Offset=17.*FMath::Sin(Phase*3.);
        const auto P=Place(S.X1,S.Y1,S.Z1);
        const double U=FMath::Lerp(S.A,S.X1,.54),V=FMath::Lerp(S.B,S.Y1,.54);
        const double H=FMath::Lerp(S.H,S.Z1,.54);
        Sweep({{S.A,S.B,S.H,8.2},{U+Offset,V-12.,H-15.,5.6},{S.X1,S.Y1,S.Z1,2.1}},
              5,Phase,I%2?Hearth:Bark,2);
        for(double K:{-1.,1.})
        {
            const double R=S.Width*K;
            Sweep({{U+Offset,V-12.,H-15.,4.1},
                   {S.X1+.26*R,S.Y1+Offset,S.Z1-S.Depth*.34,2.7},
                   {S.X1+.64*R,S.Y1+R*.23,S.Z1+Offset,1.3}},4,Phase+K,Bark,1);
        }
        constexpr uint32 Shade[]={0x748c43,0x809750,0x769744,0x938f3e};
        constexpr uint32 Sun[]={0xc0c960,0xd3be60,0xa4c35b,0xd8ce80,0xa9bf58};
        const int Clumps=S.Width>130.?20:14;
        for(int J=0;J<Clumps;++J)
        {
            const double A=Phase+J*2.399963+.29*FMath::Sin(2.17*J+Phase);
            const auto Heading=Cardinal(A);
            const double Layer=J/double(Clumps);
            const double Curl=FMath::Sin(3.21*A);
            const double Base=J<3?.17:.37+.47*Layer;
            const double Size=S.Width*(J<3?.81:.51+.138*Curl-.085*Layer);
            const double Height=S.Depth*(J<3?1.23:.78+.19*FMath::Cos(1.43*A));
            const auto Centre=P+Heading*(Base*S.Width)+Top*(S.Depth*(.28+.46*Curl-.41*Layer));
            const bool Bright=(J%3!=0&&S.Z1>630.&&Curl>-.25)||J==1;
            const uint32 Ink=Bright?Sun[(I+J)%5]:Shade[(I+J)%4];
            Leaves.Spray(Centre-Top*(Height*.58),Size,Height,A+.44,Ink,false,false,.11*Height);
            if(J%3==0)
            {
                const auto Edge=Centre+Heading*(Size*.31)-Top*(Height*.12);
                Leaves.Spray(Edge,Size*.69,Height*.83,A+1.79,Ink,true,false,.13*Height);
                // Smaller shoots continue outwards and down below the main fans.
                const auto End=Centre+Heading*(.67*Size)-Top*(Height*(.31+.22*Curl));
                Leaves.Spray(End,Size*.41,Height*.55,A+.71,Shade[(J+I+1)%4],true,false,.18*Height);
            }
        }
    }

    // Seven exposed stones around the buttress. Their individual foot heights
    // come from the meadow slope descending toward the inside of the straight.
    auto& Edge=Verge[0];
    struct FToe {double U,V,Bed,R,H;};
    constexpr FToe Stones[]={{-315,9,16,143,103},{-444,48,29,124,80},{-231,142,-6,133,93},
        {-165,234,-47,72,48},{-86,-202,34,113,103},{351,-99,9,72,50},{278,293,-48,42,38}};
    for(int32 I=0;I<UE_ARRAY_COUNT(Stones);++I)
    {
        const auto& Stone=Stones[I];
        const auto Foot=Place(Stone.U,Stone.V,Stone.Bed);
        Edge.Scree.Lobe(Foot,Stone.R,Stone.H,2.46*I,I%2?0xa78a65:0x937763);
        Edge.Shrubs.Spray(Foot+Right*(.47*Stone.R)-Top*7.,Stone.R*.81,Stone.H*.87,1.6*I,0x939345,true);
        Contacts.Contact(Foot,FVector(.08,.14,1.).GetSafeNormal(),Stone.R*1.52,2.27*I);
    }
    // Local culling keeps the high-detail contours out of the rest of the lap.
    Wood.Mount(Owner,TEXT("FP_MeadowOak"),TimberMat,18600.f,true);
    Leaves.Mount(Owner,TEXT("FP_MeadowOakLeaves"),LeafMat,18600.f,true);
}
