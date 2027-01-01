// West bend, metres. The near bank grows behind the quay's 15.30 m toe,
// reaches the wooded hillside, then disappears beneath it and the inlet.
// Positions and detail are deterministic and never advance the port RNG.
void ScenicGroves(FSite& S)
{
    constexpr int32 Along=144,Across=35;
    constexpr double Start=.686,End=.821,Inner=14.93,Outer=59.;
    FBatch Bank,Granite;
    FStand Trees(&S.Forest);
    auto Field=[](double T,double D)
    {
        const double Ends=Smooth(.686,.707,T)*(1.-Smooth(.799,.821,T));
        const double Fold=2.2*FMath::Sin(190.*T+.69)+1.2*FMath::Cos(390.*T);
        const double Drift=.51*FMath::Sin(364.*T+.23*D)+.32*FMath::Sin(555.*T-.72*D)
            +.12*FMath::Sin(1441.*T+.93*D);
        const double Shelf=Smooth(15.42,25.9,D);
        const double Hump=2.34*FMath::Exp(-FMath::Square(T-.774)/.000034-FMath::Square(D-26.35)/14.)
            +1.69*FMath::Exp(-FMath::Square(T-.721)/.000049-FMath::Square(D-26.6)/17.);
        const double Rise=12.42+Shelf*(2.15+.216*(D-25.)+Fold)+.74*Drift+Hump;
        const double Toe=Smooth(14.93,18.64,D);
        const double Ground=FMath::Lerp(10.73,Rise,Toe);
        return At(T,-D,-11.+Ends*Ground*(1.-Smooth(42.,59.,D)));
    };
    for(int32 I=0;I<=Along;++I)for(int32 J=0;J<=Across;++J)
    {
        const double T=FMath::Lerp(Start,End,I/double(Along)),D=FMath::Lerp(Inner,Outer,J/double(Across));
        const V P=Field(T,D);
        const V Ahead=Field(T+.00027,D)-Field(T-.00027,D);
        const V Out=Field(T,D+.28)-Field(T,D-.28);
        const V Normal=(Out^Ahead).GetSafeNormal(1.e-9,Z);
        const double Light=.22+.58*Normal.Z+.082*FMath::Cos(D*.56+395.*T);
        const auto Tone=Mix(Dye(0x6886a3),Dye(0xe4f0ff),Light);
        const uint32 K=Bank.Add(P,Normal,Tone);
        if(I&&J)Bank.Ring(Across,K);
    }
    S.GroundCover.Scatter(Bank);
    // Interpolate on the actual triangle diagonal so foot placement stays
    // stable wherever a bank rolls over sharply under a lamp or a rock.
    auto Base=[&](double T,double D)
    {
        const double U=(T-Start)*Along/(End-Start),W=(D-Inner)*Across/(Outer-Inner);
        const int32 I=FMath::Clamp(FMath::FloorToInt(U),0,Along-1),J=FMath::Clamp(FMath::FloorToInt(W),0,Across-1);
        const double A=Sat(U-I),B=Sat(W-J);
        const int32 K=I*(Across+1)+J;
        const auto& P=Bank.ProcVertexBuffer;
        return .01*(P[K].Position*(1.-FMath::Max(A,B))+P[K+Across+2].Position*FMath::Min(A,B)+
                    P[K+(A>B?Across+1:1)].Position*FMath::Abs(A-B));
    };
    auto Axis=[](double T){return (At(T+.0002)-At(T-.0002)).GetSafeNormal2D();};
    auto Rock=[&](double T,double D,double Radius,double Height,double Seed)
    {
        const V F=Axis(T),R=Z^F,P=Base(T,D);
        const V A=(F+R*(.41*FMath::Cos(Seed))).GetSafeNormal();
        Outcrop(Granite,Bank,P-Z*(.22*Height),A,Radius,Radius*.78,Height,Seed,false);
        // Drifts collect behind the lip of exposed stone, without a second
        // full sphere intersecting the visible face of the cap.
        if(Radius>1.3)
            Outcrop(Bank,Bank,P-A*(.51*Radius)-Z*(.38*Height),A,
                    1.24*Radius,.92*Radius,.89*Height,Seed+.39,true);
    };
    auto Brush=[&](double T,double D,double H,double Seed)
    {
        const V P=Base(T,D)-Z*.064;
        auto& Wood=Trees.Wood;
        for(int I=0;I<6;++I)
        {
            const double A=Seed+I*2.39996;
            const V Dir(FMath::Cos(A),FMath::Sin(A),0.);
            const V AcrossStem=Z^Dir;
            const double Size=H*(.74+.23*FMath::Sin(3.21*A));
            const V Joint=P+(Dir*.25+Z*.38)*Size;
            const V Twig=P+(Dir*.51+Z*.76+AcrossStem*.091)*Size;
            const FColor Bark=Dye(I%2?0x774a32:0x955235);
            Limb(Wood,P-Z*.18,Joint,.029*H,.018*H,Bark,4);
            Limb(Wood,Joint,Twig,.019*H,.009*H,Bark,4);
            Limb(Wood,Joint,Joint+(AcrossStem*.22+Z*.37)*Size,.013*H,.003*H,Bark,3);
            Limb(Wood,Twig,Twig+(Dir*.076+Z*.21)*Size,.009*H,.002*H,Bark,3);
        }
    };
    auto Snag=[&](double T,double D,double H,double Seed)
    {
        const V P=Base(T,D),F=Axis(T),R=Z^F;
        const auto Bark=Dye(0x896445);
        const auto Line=[&](double A){return P+H*(Z*A+F*(.079*A)+R*(.044*FMath::Sin(4.7*A)));};
        for(int I=0;I<5;++I)
        {
            const double U=I*.2;
            Limb(Trees.Wood,Line(U-.018),Line(U+.2),H*(.046-.029*U),H*(.039-.029*U),Bark,7);
            if(I==0)continue;
            const V Root=Line(U+.11);
            const double Angle=Seed+I*2.37;
            const auto AxisOut=F*FMath::Sin(Angle)+R*FMath::Cos(Angle);
            const V Tip=Root+H*(AxisOut*.118+Z*(.074+.046*FMath::Cos(double(I))));
            Limb(Trees.Wood,Root,Tip,H*.018,H*.005,Bark,5);
            Limb(Trees.Wood,Tip,Tip+Z*(.077*H)+AxisOut*(.017*H),H*.006,.006,Bark,4);
        }
        for(int I=0;I<3;++I)
            Limb(Trees.Wood,Line(.971)+F*((I-1)*.063),Line(1.)+F*((I-1)*.105)+Z*(.48-.164*I),
                 .071,.009,Dye(0xc4935a),5);
    };
    Veteran(Trees,Base(.774,26.35),13.6,4.41);
    // Frame the veteran with space to see its arch and the low roots.
    struct FFir {double T,D,H,Seed;};
    constexpr FFir Stand[]={
        {.7651,30.9,10.64,1.42},{.7691,34.4,8.48,2.77},{.7775,31.8,9.3,1.85},
        {.7798,24.1,4.59,2.39},{.7694,22.7,3.54,8.3},{.7817,27.7,6.12,3.83},
        {.7094,30.3,6.13,8.73},{.7153,32.2,9.54,1.34},{.7212,26.6,10.84,4.71},
        {.7249,31.8,7.88,2.59},{.7261,22.3,3.43,6.25},{.7362,30.3,8.74,.51},
        {.7409,34.3,6.81,4.23},{.7471,27.4,5.3,1.75},{.7536,31.2,8.74,2.93},
        {.7909,29.3,8.96,9.01},{.7966,31.7,10.46,7.13},{.7991,23.5,4.64,6.18}};
    for(const auto& Tree:Stand)Spruce(Trees,Base(Tree.T,Tree.D)-Z*.16,Tree.H,Tree.Seed);
    Spruce(Trees,Base(.7659,24.7)-Z*.12,6.88,2.58);
    Snag(.7168,24.3,5.12,.66);
    // A broad rock shelf below the dominant trunk and smaller islands
    // of windblown scree where the sunken trail meets the outer quay.
    for(double T:{.709,.721,.736,.751,.764,.774,.781,.794,.801})
    {
        const double Seed=416.*T;
        const double D=20.92+.83*FMath::Sin(Seed);
        Rock(T,D,2.13,1.87,Seed);
        Rock(T+.00193,D+.48,1.23,1.21,Seed+1.86);
        Rock(T-.00126,D-1.42,.84,.59,Seed+2.55);
        Rock(T-.00222,D+1.76,1.51,1.05,Seed+.79);
        Brush(T+.00273,D-1.13,1.46,Seed);
        Brush(T-.002,D+2.17,.92,Seed+1.76);
    }
    Rock(.7722,25.13,1.74,1.37,7.41);
    Rock(.7751,25.83,1.28,.97,2.17);
    Brush(.7757,24.17,1.46,2.89);
    Brush(.7705,24.96,1.19,7.48);
    CRMountainUV::Strata(Granite,5.2);
    CRMountainUV::Scree(Bank,5.6);
    S.Submit(Granite,TEXT("CircuitRock"),9,230.f,true);
    S.Submit(Bank,TEXT("CircuitSnow"),0,315.f,true);
    Trees.SubmitTo(S,244.f,true);
}
