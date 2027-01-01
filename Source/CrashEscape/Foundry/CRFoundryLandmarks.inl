// Non-colliding industrial details. Pit measurements share the baked XY plan.
// Heat exchangers and verge cuts follow the final centreline instead.
#include "CRPassKit.inl"
void Landmarks(AActor* Owner,UMaterialInterface* Material)
{
    FBatch Pit,Lenses,Mill,Sunlit,Cliff,Scrub;
    auto* Light=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_Decal.M_Decal"));
    const FVector Up=FVector::UpVector,Along=FVector::ForwardVector;
    const auto PitPose=Building(0.);
    FBatch Arch,Signals;
    PassPortal(Arch,Signals);
    Arch.Install(Owner,Material,TEXT("FP_GridArch"),PitPose,35000.f);
    Signals.Install(Owner,Light?Light:Material,TEXT("FP_GridSignals"),PitPose,35000.f);
    for(int Bay=0;Bay<5;++Bay)for(double Hand:{-1.,1.})
    {
        const double X=-2800.+2600.*Bay+Hand*885.;
        const uint32 Enamel=Bay%2==0?0xc44428:0xab3426;
        PassAwning(Pit,Lenses,X,Enamel);
        // Precast jambs flank each working shutter. Wrap the stripe over
        // the clipped return and frame the amber trouble lamp in a cage.
        for(double End:{-1.,1.}){
            const double Jamb=X+End*356.;
            for(int32 Part=0;Part<3;++Part){
                const double Heights[]={39.,153.,229.,414.};
                Pit.Column({Jamb,-1342.,Heights[Part]},{Jamb,-1342.,Heights[Part+1]},
                    Along,43.,34.,9.,Part==1?0xb43725:0xb8a995);
            }
            Pit.Column({Jamb,-1324.,4.},{Jamb,-1324.,54.},Along,57.,53.,10.,0x928576);
            for(double Level:{304.,374.})
                Pit.Tube({Jamb,-1286.,Level-4.},{Jamb,-1286.,Level+4.},22.,Iron,22.,10);
            Lenses.Tube({Jamb,-1286.,307.},{Jamb,-1286.,372.},17.,0xffac41,17.,10);
            for(double Rib:{-16.,0.,16.})
                Pit.Tube({Jamb+Rib,-1267.,305.},{Jamb+Rib,-1267.,374.},1.6,Iron,1.6,6);
            const double Post=Jamb-End*39.;
            for(double Leg:{0.,62.})
                Pit.Tube({Post-End*Leg,-1253.,7.},{Post-End*Leg,-1253.,132.},9.,Enamel,9.,8);
            PassBend(Pit,{Post-End*31.,-1253.,132.},Along,Up,31.,9.,0.,UE_DOUBLE_PI,Enamel,8);
        }
        Pit.Box({X,-1317.,382.},{533.,31.,14.},Iron);
        Lenses.Box({X,-1297.,381.},{442.,11.,9.},0xffbd54);
        for(double K:{-1.,1.}){
            const double T=X+K*354.;
            Pit.Column({T,-1405,12},{T,-1405,416},Along,19.,31.,9.,Steel);
            Pit.Box({T,-1372,205},{13.,7.,354.},Enamel);
            Pit.Beam({T,-1386,299},{T,-1282,413},16.,Steel);
            Pit.Box({T,-1358,312},{26.,21.,41.},Iron);
            Lenses.Box({T,-1346,313},{16.,5.,17.},0xf6ac42);
            for(double H:{36.,151.,279.,378.})Pit.Tube({T,-1370,H},{T,-1364,H},4.,Zinc,0.,6);
        }
        // Glazed inspection slots, hinges, recessed rubber kick strip.
        for(int J=-2;J<=2;++J){
            const FVector P(X+J*124.,-1412.,242.);
            Pit.Column(P-Up*40.,P+Up*40.,Along,56.,7.,6.,Iron);
            Pit.Box(P+FVector(0,8,2),{98.,4.,53.},0x274251);
            Lenses.Box(P+FVector(0,11,12),{88.,3.,15.},(Bay+J)%3==0?0xa06d43:0x708e97);
            Pit.Box(P+FVector(15.,14.,3.),{5.,4.,54.},Iron);
            Pit.Box(P+FVector(0,11,-7),{96.,4.,5.},Zinc);
        }
        Pit.Box({X,-1408,42},{670.,25.,27.},Rubber);
        Pit.Box({X,-1391,61},{660.,12.,16.},Enamel);
    }
    Pit.Install(Owner,Material,TEXT("FP_Canopies"),PitPose,14000);
    auto* Glazing=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CircuitGlass.M_CircuitGlass"));
    Lenses.Install(Owner,Glazing?Glazing:(Light?Light:Material),TEXT("FP_ShutterLight"),PitPose,13500);
    const double L=Length();
    FCRStreetLamps Street;
    for(int I=0;I<6;++I)PassLamp(Street,Mill,Sunlit,L*(I==2?.2488:.226+.0094*I),I%2?-1.:1.);
    Street.Install(Owner,20700.f);
    // Receiver bank on the low ground beside the charge pump. Its barrel
    // bands and raised service ring remain readable from the road.
    for(int I=0;I<5;++I)
    {
        const double S=(I<3?.231+I*.0074:.2563+(I-3)*.0085)*L;
        const auto C=CRFoundryRoad::Point(S,I<3?3670.:3890.);
        const auto F=CRFoundryRoad::Rotation(S).Vector().GetSafeNormal2D(),R=Up^F;
        const double H=I==1?1480.:I==3?1840.:I==4?1510.:1160.;
        auto Axis=[&](double Z){return C+Z*Up;};
        auto Rim=[&](int Q,double Z){
            const double A=Q*UE_DOUBLE_PI/12.;
            return Axis(Z)+530.*(F*FMath::Cos(A)+R*FMath::Sin(A));
        };
        Mill.Column(Axis(-760.),Axis(-174.),F,553.,554.,109.,0x92847b);
        Mill.Tube(Axis(-174.),Axis(-87.),530.,Iron,495.,24);
        const double Belt=H*.37;
        Mill.Tube(Axis(-87.),Axis(Belt),463.,0xbfab8f,463.,24);
        Mill.Tube(Axis(Belt),Axis(Belt+218.),463.,0xb93e28,463.,24);
        Mill.Tube(Axis(Belt+218.),Axis(H),463.,0xd3c0aa,463.,24);
        Mill.Tube(Axis(H),Axis(H+91.),463.,0x877b72,173.,24);
        Mill.Tube(Axis(H+91.),Axis(H+152.),138.,Iron,131.,14);
        Mill.Tube(Axis(H+152.),Axis(H+174.),159.,Steel,159.,14);
        for(double Level:{-24.,Belt-84.,Belt+335.,H-87.})Mill.Tube(Axis(Level),Axis(Level+19.),476.,Steel,476.,24);
        Mill.Tube(Axis(H-51.),Axis(H-21.),555.,Iron,555.,24);
        for(int Q=0;Q<24;++Q)
        {
            for(double Deck:{H+39.,H+98.})Mill.Beam(Rim(Q,Deck),Rim(Q+1,Deck),10.,Ochre);
            if(Q%2==0)Mill.Beam(Rim(Q,H-22.),Rim(Q,H+99.),10.,Ochre);
            if(Q%3==0)Mill.Beam(Axis(H-162.)+(Rim(Q,0.)-C)*.853,Rim(Q,H-34.),22.,Iron);
        }
        // A ladder and fall-arrest hoops follow the visible face of the tank.
        if(I==1||I==3)
        {
            const FVector Normal=(-R*.64-F*.768).GetSafeNormal(),Across=Up^Normal;
            auto Rail=[&](double X,double Z){return Axis(Z)+Normal*573.+Across*X;};
            for(double X:{-48.,48.})
                Mill.Tube(Rail(X,-88.),Rail(X,H+102.),7.,Ochre,7.,7);
            for(double Z=-58.;Z<H;Z+=46.)Mill.Beam(Rail(-49.,Z),Rail(49.,Z),9.,Ochre);
            for(double Z=264.;Z<H;Z+=305.)
            {
                for(double X:{-48.,48.})Mill.Beam(Rail(X,Z),Rail(X,Z)-Normal*123.,9.,Steel);
                PassBend(Mill,Rail(0.,Z),Across,Normal,54.,5.,0.,UE_DOUBLE_PI,Ochre,7);
            }
        }
        const auto Port=Axis(H+123.)-R*640.;
        Mill.Tube(Port-Up*(H+469.),Port,52.,Copper,52.,12);
        PassBend(Mill,Port+R*132.,-R,Up,132.,52.,0.,UE_DOUBLE_PI*.5,Copper,8);
        Mill.Tube(Port+R*132.+Up*132.,Axis(H+255.),52.,Copper,52.,12);
        Mill.Tube(Axis(H+173.),Axis(H+304.),63.,Steel,58.,12);
        for(double Level:{349.,H-125.,H+65.})
        {
            const auto K=Axis(Level)-R*640.;
            Mill.Tube(K,K+Up*24.,73.,Steel,73.,12);
            if(Level<H)Mill.Beam(K,Axis(Level)-R*438.,41.,Steel);
        }
    }
    // Three centrifugal heat exchangers stand on the right apron. Axis of
    // each impeller faces approaching traffic with its back in a duct.
    for(int J=0;J<3;++J)
    {
        const double S=(.251+.0062*J)*L;
        const FVector C=CRFoundryRoad::Point(S,1798.,346.);
        const auto F=CRFoundryRoad::Rotation(S).Vector().GetSafeNormal2D(),R=Up^F;
        const FVector Face=(-R*.63-F*.78).GetSafeNormal(),Across=Up^Face;
        auto K=[&](double X,double Y,double H){return C+X*Across+Y*Face+H*Up;};
        Mill.Column(K(0,-95,-550),K(0,-95,-208),Across,332.,196.,36.,0x746966);
        Mill.Column(K(0,-95,-208),K(0,-95,-175),Across,354.,215.,27.,Iron);
        Mill.Tube(K(0,-264,0),K(0,12,0),269.,0x364355,249.,24);
        Mill.Tube(K(0,11,0),K(0,31,0),243.,Copper,243.,24);
        Mill.Tube(K(0,31,0),K(0,44,0),216.,0x17202a,213.,24);
        for(int I=0;I<12;++I){
            const double Q=2.*PI*I/12.;
            auto Rad=[&](double D){return Across*FMath::Cos(D)+Up*FMath::Sin(D);};
            Mill.Column(K(0,50,0)+Rad(Q)*55.,K(0,54,0)+Rad(Q+.30)*194.,Rad(Q+1.57),26.,6.,3.,0x384555);
            Mill.Tube(K(0,54,0)+Rad(Q)*226.,K(0,62,0)+Rad(Q)*226.,8.,Ochre,0.,7);
            if(I%2==0)Mill.Tube(K(0,74,0),K(0,74,0)+Rad(Q)*221.,5.,Iron,0.,6);
        }
        for(int Band=1;Band<=3;++Band)for(int Q=0;Q<24;++Q){
            auto Rim=[&](double A){return K((Band*42.+54.)*FMath::Cos(A),82.,(Band*42.+54.)*FMath::Sin(A));};
            Mill.Beam(Rim(Q*2.*PI/24),Rim((Q+1)*2.*PI/24),5.,Iron);
        }
        Mill.Tube(K(0,47,0),K(0,89,0),63.,Iron,52.,14);
        Mill.Tube(K(0,89,0),K(0,99,0),42.,Copper,36.,14);
        Mill.Tube(K(0,99,0),K(0,106,0),22.,Steel,17.,10);
        for(double Side:{-1.,1.}){
            Mill.Column(K(Side*284,-40,-184),K(Side*284,-40,320),Across,23.,19.,8.,Steel);
            Sunlit.Beam(K(Side*284,-19,242),K(Side*284,-19,302),18.,0xff9637);
        }
        Mill.Beam(K(-307,-40,311),K(307,-40,311),29.,Steel);
        Mill.Tube(K(0,-200,52),K(0,-200,672),68.,Copper,62.,16);
        for(double H:{342.,600.,672.})Mill.Tube(K(0,-200,H),K(0,-200,H+21.),81.,Iron,0.,16);
    }
    // Suspended service galleries on the already enclosed furnace side.
    for(int J=0;J<5;++J){
        const double S=(.241+.0058*J)*L;
        auto P=[&](double A,double B,double H){return CRFoundryRoad::Point(S+A,-1518.-B,H);};
        for(double D:{-414.,414.}){
            Mill.Tube(P(D,85,-70),P(D,85,687),26.,Steel,20.,10);
            Mill.Tube(P(D,85,-37),P(D,85,114),44.,Iron,39.,12);
            Mill.Beam(P(D,85,246),P(D,-94,424),24.,Zinc);
            Mill.Beam(P(D,-94,418),P(D,235,418),33.,Steel);
        }
        Mill.Beam(P(-500,-86,448),P(500,-86,448),62.,Iron);
        Mill.Beam(P(-500,-121,464),P(500,-121,464),15.,Copper);
        for(double H:{522.,590.})Mill.Tube(P(-500,-106,H),P(500,-106,H),6.,Ochre,0.,7);
        for(int Q=-2;Q<=2;++Q)Mill.Tube(P(Q*238,-106,466),P(Q*238,-106,589),6.,Ochre,0.,7);
        Sunlit.Beam(P(-217,-121,436),P(217,-121,436),12.,0xffb358);
    }
    Mill.Install(Owner,Material,TEXT("FP_Exchangers"),FTransform::Identity,20700.f);
    Sunlit.Install(Owner,Light?Light:Material,TEXT("FP_MillBolts"),FTransform::Identity,14900.f);
    // Low weathered sandstone shelves step down on the canyon side.
    FRandomStream Stream(8312);
    for(int J=0;J<30;++J){
        double S=(.798+.00276*J)*L;
        const auto F=CRFoundryRoad::Rotation(S).Vector().GetSafeNormal2D(),R=Up^F;
        const auto C=CRFoundryRoad::Point(S,-Stream.FRandRange(2390,3290),-175.);
        const double Height=Stream.FRandRange(410,857)+204.*FMath::Sin(J*.57);
        // Low bent shelves with continuous normals on each side of the
        // crease. Shade the shoulder and undercut separately, taper the
        // last ring into a shared crown. Foot extends below the river.
        constexpr int Seg=18;
        const double RX=Stream.FRandRange(505,944),RY=Stream.FRandRange(434,651);
        auto Cap=[&](int Q,int Level)
        {
            const double A=Q*(2.*UE_DOUBLE_PI/Seg);
            const double Wave=FMath::Sin(A*3.+J)+.47*FMath::Sin(A*5.-3.*J);
            const double Groove=.5+.5*FMath::Sin(A*4.+J*.83+Level*.12);
            const double Rough=1.+.094*Wave-.072*Groove*Groove;
            constexpr double W[]={1.26,1.05,.95,.79,.80,.69,.36};
            constexpr double T[]={-2.6,.24,.63,.695,.76,.922,1.};
            const double High=Level==0?-3370.:Height*T[Level]+
                W[Level]*(FMath::Sin(A*2.+J)*59.+Wave*23.);
            return C+(F*RX*FMath::Cos(A)+R*RY*FMath::Sin(A))*(Rough*W[Level])+
                Up*High+F*(Level*9.*FMath::Sin(J*.73));
        };
        constexpr uint32 Layer[]={0x6a443e,0x985e45,0xa15c44,0xbf7952,0xa56848,0xce9060,0xe3b078};
        const uint32 First=Cliff.Section.ProcVertexBuffer.Num();
        for(int K=0;K<7;++K)for(int Q=0;Q<Seg;++Q)
        {
            const int Prev=(Q+Seg-1)%Seg,Next=(Q+1)%Seg;
            const auto Axis=Cap(Next,K)-Cap(Prev,K);
            const auto Rise=Cap(Q,FMath::Min(6,K+1))-Cap(Q,FMath::Max(0,K-1));
            const auto Normal=(Axis^Rise).GetSafeNormal(1.e-9,Up);
            const auto Col=FBatch::Tint(Layer[K]);
            const uint32 I=Cliff.Vertex(Cap(Q,K),Normal,Col);
            if(K==0)continue;
            const uint32 B=Q==Seg-1?I-(Seg-1):I+1;
            Cliff.Section.ProcIndexBuffer.Append({I-Seg,I,B-Seg,B-Seg,I,B});
        }
        const uint32 Peak=Cliff.Vertex(C+Up*(Height*1.028),Up,FBatch::Tint(0xdca373));
        for(uint32 Q=0;Q<uint32(Seg);++Q)
            Cliff.Section.ProcIndexBuffer.Append({Peak,First+6*Seg+(Q+1)%Seg,First+6*Seg+Q});
        for(int G=0;G<5;++G){
            const double Side=G%3?-1.:1.;
            const auto P=CRFoundryRoad::Point(S+G*48.,Stream.FRandRange(1440.,1730.)*Side,-62.);
            for(int K=0;K<7;++K){
                const double Q=K*(2.*PI/7.);
                const auto D=R*FMath::Sin(Q)+F*FMath::Cos(Q);
                const auto Width=(Up^D)*(13.+2.*FMath::Sin(Q+G));
                const double Reach=Stream.FRandRange(31,83),H=Stream.FRandRange(87,149);
                const FVector Mid=P+D*(Reach*.42)+Up*(H*.71);
                const FVector Tip=P+D*Reach+Up*H;
                const uint32 Root=Scrub.Vertex(P,D,FBatch::Tint(0x444732));
                Scrub.Vertex(Mid+Width,D,FBatch::Tint(0x857a3c));
                Scrub.Vertex(Mid+D*5.,(D+Up).GetSafeNormal(),FBatch::Tint(0x99914b));
                Scrub.Vertex(Mid-Width,D,FBatch::Tint(0x636330));
                Scrub.Vertex(Tip,Up,FBatch::Tint(0xb1a85d));
                Scrub.Section.ProcIndexBuffer.Append({Root,Root+1,Root+2,Root,Root+2,Root+3,
                    Root+1,Root+4,Root+2,Root+2,Root+4,Root+3});
            }
        }
    }
    auto* Rock=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CircuitRock.M_CircuitRock"));
    if(Rock)
    {
        CRMountainUV::Strata(Cliff.Section,8.6);
        if(auto* Plate=LoadObject<UTexture2D>(nullptr,TEXT("/Game/Foundry/Scenery/T_Plate_9.T_Plate_9")))
        {
            auto* Instance=UMaterialInstanceDynamic::Create(Rock,Owner);
            Instance->SetTextureParameterValue(TEXT("BaseMap"),Plate);
            Rock=Instance;
        }
    }
    Cliff.Install(Owner,Rock?Rock:Material,TEXT("FP_CanyonLedges"),FTransform::Identity,31000.f);
    // The yucca blades have solid vertex colours and no opacity UVs.
    auto* Blades=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CourseScrub.M_CourseScrub"));
    Scrub.Install(Owner,Blades?Blades:Material,TEXT("FP_Yucca"),FTransform::Identity,11000.f);
}
