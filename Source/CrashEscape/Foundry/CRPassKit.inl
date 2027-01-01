// Contiguous sweeps for the bent luminaires and the repair bay bows.
// Profiles use a right handed basis normal to the path, with no internal caps.
static void PassBend(FBatch& Metal,FVector Centre,FVector A,FVector B,double Radius,
    double Pipe,double Start,double Sweep,uint32 Paint,int32 Steps)
{
    const FVector Across=(A^B).GetSafeNormal();
    const auto Colour=FBatch::Tint(Paint);
    constexpr uint32 Sides=8;
    for(int32 J=0;J<=Steps;++J)
    {
        const double Angle=Start+Sweep*J/Steps;
        const FVector Out=A*FMath::Cos(Angle)+B*FMath::Sin(Angle);
        const uint32 First=Metal.Section.ProcVertexBuffer.Num();
        for(uint32 K=0;K<Sides;++K)
        {
            const double T=2.*UE_DOUBLE_PI*K/Sides;
            const FVector Normal=Out*FMath::Cos(T)-Across*FMath::Sin(T);
            Metal.Vertex(Centre+Out*Radius+Normal*Pipe,Normal,Colour);
        }
        if(J)for(uint32 K=0;K<Sides;++K)
        {
            const uint32 I=First+K,U=First+(K+1)%Sides;
            Metal.Section.ProcIndexBuffer.Append({I-Sides,I,U,U,U-Sides,I-Sides});
        }
    }
}

// Front and rear bows span between the original sole and the original truss.
// In the local grid frame X follows the race, Y is the cross-track direction.
static void PassPortal(FBatch& Metal,FBatch& Lamps)
{
    const FVector Z=FVector::UpVector,F=FVector::ForwardVector;
    constexpr uint32 Galvanised=0x9ca6ad,SteelTrim=0x526177,SignalRed=0xc23821;
    // Two rounded chords at each face. Tie rods terminate inside the tubes.
    for(double X:{1520.,1639.})
    {
        for(double H:{771.,902.})
            Metal.Tube({X,-749.,H},{X,749.,H},24.,Galvanised,24.,16);
        for(int I=0;I<12;++I)
        {
            const double Y=-744.+124.*I;
            Metal.Tube({X,Y,I%2?771.:902.},{X,Y+124.,I%2?902.:771.},15.,SteelTrim,15.,8);
            if(I%2==0)Metal.Tube({X,Y,771.},{X,Y,902.},11.,Iron,11.,8);
        }
        Metal.Tube({X,744.,771.},{X,744.,902.},11.,Iron,11.,8);
    }
    for(int I=-3;I<=3;++I)for(double H:{771.,902.})
        Metal.Tube({1520.,248.*I,H},{1639.,248.*I,H},14.,SteelTrim,14.,8);
    for(double Side:{-1.,1.})
    {
        const FVector R=FVector::RightVector*Side;
        auto P=[&](double X,double Y,double H){return F*X+R*Y+Z*H;};
        Metal.Column(P(1580,1083,154),P(1580,1083,172),F,106.,91.,16.,Steel);
        Metal.Column(P(1580,1083,172),P(1580,1083,187),F,99.,84.,14.,Iron);
        // Independent banks of three, with a clear view up the centreline.
        constexpr double Bank=416.;
        Metal.Column(P(1545,Bank,605),P(1545,Bank,754),F,69.,216.,24.,Iron);
        Metal.Column(P(1490,Bank,612),P(1490,Bank,746),F,18.,207.,12.,Steel);
        for(double Y:{Bank-153.,Bank+153.})
            Metal.Box(P(1554,Y,758),{88.,27.,49.},SteelTrim);
        for(int K=-1;K<=1;++K)
        {
            const double Y=Bank+K*132.;
            Metal.Tube(P(1476,Y,680),P(1451,Y,680),59.,Rubber,57.,20);
            Metal.Tube(P(1452,Y,680),P(1446,Y,680),53.,Copper,51.,20);
            Lamps.Tube(P(1447,Y,680),P(1433,Y,680),48.,0xff8b18,41.,20);
            Lamps.Tube(P(1433,Y,680),P(1428,Y,680),41.,0xffc239,31.,20);
            Lamps.Tube(P(1428,Y,680),P(1425,Y,680),31.,0xffeb91,14.,20);
            Metal.Column(P(1478,Y,735),P(1478,Y,745),F,57.,60.,9.,Iron);
        }
        // Two concentric sweeps meet both chords tangentially. Stagger the
        // diagonal struts between them to leave the view through the arch open.
        for(double X:{1520.,1639.})
        {
            for(int K=0;K<2;++K)
            {
                const double Rad=K?401.:270.,Y=746.+Rad;
                Metal.Tube(P(X,Y,185),P(X,Y,501),25.,Galvanised,25.,12);
                Metal.Tube(P(X,Y,186),P(X,Y,245),32.,Iron,31.,12);
                PassBend(Metal,P(X,746.,501.),R,Z,Rad,25.,0.,UE_DOUBLE_PI*.5,Galvanised,16);
                for(int J=0;J<3;++J)
                {
                    const double A=J*.735;
                    PassBend(Metal,P(X,746.,501.),R,Z,Rad,28.,A,.101,SignalRed,3);
                }
            }
            for(int J=0;J<4;++J)
            {
                auto Node=[&](int K){
                    const double A=K*UE_DOUBLE_PI/8.;
                    return P(X,746.,501.)+(R*FMath::Cos(A)+Z*FMath::Sin(A))*(K%2?270.:401.);
                };
                Metal.Tube(Node(J),Node(J+1),14.,Iron,14.,8);
            }
            Metal.Beam(P(X,1016,200),P(X,1147,332),23.,Iron);
            Metal.Beam(P(X,1147,332),P(X,1016,491),23.,Iron);
        }
        for(double Y:{1016.,1147.})for(double H:{250.,506.})
            Metal.Tube(P(1520,Y,H),P(1639,Y,H),14.,Iron,14.,8);
        for(double Rad:{270.,401.})
        {
            const auto Mid=(R+Z).GetSafeNormal()*Rad;
            Metal.Tube(P(1520,746.,501.)+Mid,P(1639,746.,501.)+Mid,16.,SteelTrim,16.,10);
        }
        for(double Facing:{-1.,1.})
        {
            const double X=1580.+Facing*80.;
            Metal.Column(P(X,1083,192),P(X,1105,347),R,67.,11.,6.,SignalRed);
            Metal.Column(P(X,1147,352),P(X,1147,517),R,32.,16.,10.,Iron);
            for(double H:{394.,470.})Lamps.Column(P(X+Facing*19.,1147,H-31.),P(X+Facing*19.,1147,H+31.),R,19.,6.,4.,0xffa52f);
            for(double H:{218.,312.})for(double W:{-45.,45.})
            {
                const double Y=1083.+(H-192.)*.142+W;
                Metal.Tube(P(X,Y,H),P(X+Facing*19.,Y,H),8.,Zinc,7.,8);
            }
        }
    }
}

static void PassLamp(FCRStreetLamps& Street,FBatch& Metal,FBatch& Light,double S,double Side)
{
    const FVector Up=FVector::UpVector;
    const FVector Root=CRFoundryRoad::Point(S,Side*1353.,0.);
    const FVector In=(CRFoundryRoad::Point(S)-Root).GetSafeNormal2D(),Wide=Up^In;
    auto P=[&](double X,double H){return Root+X*In+H*Up;};
    Metal.Tube(P(0,-95),P(0,40),63.,0xa59b8c,46.,10);
    FVector Lens;
    if(Street.Place(P(0,40),In,780.,Lens))return;
    Metal.Tube(P(0,40),P(0,51),45.,Iron,42.);
    Metal.Tube(P(0,51),P(0,115),31.,Steel,25.);
    Metal.Tube(P(0,114),P(0,126),28.,Zinc,26.);
    Metal.Tube(P(0,125),P(0,705),22.,Steel,12.);
    for(double H:{270.,305.})Metal.Tube(P(0,H),P(0,H+16.),20.,Ochre,19.,10);
    Metal.Tube(P(0,701),P(0,718),16.,Zinc,16.);
    PassBend(Metal,P(132,713),-In,Up,132.,11.,0.,UE_DOUBLE_PI*.5,Steel,9);
    Metal.Tube(P(131,845),P(209,845),11.,Steel,10.);
    Metal.Tube(P(162,845),P(190,845),15.,Iron,17.);
    // A fluted elliptical rim, underside diffuser and raised crown.
    constexpr uint32 N=16;
    constexpr double Size[]={.04,.76,1.,1.,.84,.49,.01};
    constexpr double Ht[]={816.,820.,829.,839.,849.,857.,861.};
    for(int32 J=0;J<7;++J)
    {
        FBatch& Batch=J<2?Light:Metal;
        const uint32 First=Batch.Section.ProcVertexBuffer.Num();
        const auto Tint=FBatch::Tint(J<2?0xffe6aa:J==2?Ochre:J==3?Iron:J==4?Steel:Zinc);
        for(uint32 K=0;K<N;++K)
        {
            const double A=2.*UE_DOUBLE_PI*K/N;
            const FVector Normal=(In*FMath::Cos(A)+Wide*1.94*FMath::Sin(A)+Up*(J-3)*1.5).GetSafeNormal();
            Batch.Vertex(P(244,Ht[J])+(In*75.*FMath::Cos(A)+Wide*39.*FMath::Sin(A))*Size[J],Normal,Tint);
        }
        if(J==1)
        {
            // Share the diffuser edge with the separate painted shell.
            for(uint32 K=0;K<N;++K)
            {
                const auto& V=Light.Section.ProcVertexBuffer[First+K];
                Metal.Vertex(V.Position,V.Normal,FBatch::Tint(Ochre));
            }
        }
        if(J)for(uint32 K=0;K<N;++K)
        {
            const uint32 I=First+K,U=First+(K+1)%N;
            Batch.Section.ProcIndexBuffer.Append({I-N,I,U,U,U-N,I-N});
        }
        if(J==0||J==6)for(uint32 K=1;K+1<N;++K)
        {
            if(J==0)Batch.Section.ProcIndexBuffer.Append({First,First+K,First+K+1});
            else Batch.Section.ProcIndexBuffer.Append({First,First+K+1,First+K});
        }
    }
}

static void PassAwning(FBatch& Pit,FBatch& Lenses,double X,uint32 Enamel)
{
    // Shallow circular vault below the office windows. The projecting front
    // ring clears the inspection balcony as well as the roller mechanism.
    const FVector Along=FVector::ForwardVector,Up=FVector::UpVector,Out=FVector::RightVector;
    constexpr double Radius=1040.,Alpha=.377;
    auto Arch=[&](double Angle,double Depth,double Offset){
        return FVector(X,Depth,-539.)+(Along*FMath::Sin(Angle)+Up*FMath::Cos(Angle))*(Radius+Offset);
    };
    for(int J=0;J<12;++J)
    {
        const double A=Alpha*(J/6.-1.),B=A+Alpha/6.;
        const FVector L=Arch(A,-1333.,0.),R=Arch(B,-1333.,0.);
        Pit.Quad((L+R)*.5,(R-L)*.51,Out*133.,J%3==0?0x56697b:Steel);
        Pit.Quad((L+R)*.5-Up*6.,Out*133.,(R-L)*.51,Iron);
        if(J%3==0)Pit.Beam(Arch(A,-1451.,0.),Arch(A,-1209.,0.),9.,Zinc);
        if(J>=2&&J<10&&J%2==0)
            Pit.Beam(Arch(A,-1225.,-12.),{X+Radius*FMath::Sin(B),-1225.,421.},13.,Steel);
    }
    PassBend(Pit,{X,-1200.,-539.},Up,Along,Radius,16.,-Alpha,2.*Alpha,Iron,16);
    PassBend(Pit,{X,-1188.,-539.},Up,Along,Radius,7.,-Alpha,2.*Alpha,Enamel,16);
    Pit.Column({X,-1350,408},{X,-1350,429},Along,383.,147.,20.,Iron);
    Pit.Box({X,-1201,420},{728.,8.,12.},Enamel);
    Lenses.Box({X,-1268,406},{464.,19.,8.},0xffd791);
    for(double Side:{-1.,1.})
    {
        const double D=X+Side*351.;
        Pit.Column({D,-1371,6},{D,-1371,40},Along,62.,54.,10.,0x96887e);
        for(double K:{-32.,32.})Pit.Tube({D+K,-1329.,39.},{D+K,-1329.,113.},9.,Enamel,9.,8);
        PassBend(Pit,{D,-1329.,113.},Along,Up,32.,9.,0.,UE_DOUBLE_PI,Enamel,8);
        Pit.Tube({D,-1337,340},{D,-1337,392},16.,Iron,16.,8);
        Lenses.Tube({D,-1337,350},{D,-1337,383},18.,0xffb356,18.,8);
    }
}
