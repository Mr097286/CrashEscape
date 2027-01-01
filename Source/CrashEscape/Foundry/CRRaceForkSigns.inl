// Mounted signs and paint only. The mounting plate starts outside the
// guard face, even when the approach has an oblique view of the sign.
static void Board(FSkin& Frame,FSkin& Reflect,FVector Foot,FVector Forward,double Side,bool Merge)
{
    const FVector Z=FVector::UpVector,Out=(Z^Forward)*Side;
    const FVector F=(Forward+Out*.19).GetSafeNormal2D(),R=Z^F;
    const FVector O=Foot+Out*168.+Z*246.;
    constexpr uint32 Paint=0x202c38,Steel=0x8e9ba2,Gold=0xffac20;
    auto P=[&](double X,double H,double D){return O+R*X+Z*H-F*D;};
    Frame.Block(Foot+Out*18.+Z*81.,Forward*15.,(Z^Forward)*17.,Z*17.,Steel);
    Frame.Block(Foot+Out*18.+Z*124.,Forward*10.,(Z^Forward)*11.,Z*43.,Paint);
    Frame.Block(Foot+Out*112.+Z*162.,Forward*10.,(Z^Forward)*110.,Z*10.,Steel);
    const FVector Strut=Foot+Out*21.+Z*103.,End=Foot+Out*119.+Z*159.;
    Frame.Block((Strut+End)*.5,Forward*6.,(End-Strut)*.5,(Forward^(End-Strut)).GetSafeNormal()*6.,Paint);
    for(double X:{-46.,46.})
    {
        const auto Socket=P(X,0.,-13.);
        Frame.Block(Socket-Z*37.,F*8.,R*8.,Z*54.,Steel);
        Frame.Block(Socket-Z*72.,F*12.,R*13.,Z*5.,Paint);
    }
    Frame.Block(O,F*10.,R*133.,Z*73.,0x727d80);
    Frame.Block(P(0,0,10.),F*3.,R*130.,Z*70.,Paint);
    for(double H:{-65.,65.})Reflect.Block(P(0,H,14.),F*1.1,R*126.,Z*1.8,Gold);
    for(double S:{-1.,1.})
    {
        Reflect.Block(P(S*125.,0,14.),F*1.1,R*1.8,Z*65.,Gold);
        for(double H:{-53.,53.})Frame.Bolt(P(S*113.,H,13.),-R,Z,3.8);
    }
    auto Stroke=[&](double X0,double H0,double X1,double H1,double Half,uint32 Colour,double Face)
    {
        const FVector A=P(Side*X0,H0,Face),B=P(Side*X1,H1,Face);
        Reflect.Block((A+B)*.5,F*.86,(B-A)*.5,(F^(B-A)).GetSafeNormal()*Half,Colour);
    };
    constexpr uint32 Ivory=0xfff0cc;
    Stroke(-38.,-46.,-38.,48.,8.,Ivory,15.);
    for(double K:{-1.,1.})Stroke(-38.,47.,-38.+K*27.,18.,7.5,Ivory,15.2);
    // One line continues straight. The gold branch diverges on entry and
    // feeds back into the white line as the secondary lane ends.
    if(Merge)
    {
        Stroke(75.,-45.,75.,-19.,8.,Gold,16.);
        Stroke(75.,-23.,-2.,28.,8.,Gold,16.);
        Stroke(-2.,27.,8.,-6.,7.,Gold,16.3);
        Stroke(-2.,27.,34.,32.,7.,Gold,16.4);
    }
    else
    {
        Stroke(-38.,-21.,11.,-21.,8.,Gold,16.);
        Stroke(7.,-22.,81.,36.,8.,Gold,16.);
        Stroke(81.,36.,45.,37.,7.,Gold,16.3);
        Stroke(81.,36.,73.,1.,7.,Gold,16.4);
    }
}

static void MountSigns(AActor* Owner,FSkin& Frame,FSkin& Reflect,UMaterialInterface* Trim)
{
    auto* Ink=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_Decal.M_Decal"));
    auto* M=NewObject<UProceduralMeshComponent>(Owner,NAME_None,RF_Transient);
    M->SetupAttachment(Owner->GetRootComponent());
    M->SetMobility(Owner->GetRootComponent()->Mobility);
    M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    M->SetGenerateOverlapEvents(false);M->SetCanEverAffectNavigation(false);M->SetReceivesDecals(false);
    Frame.Mesh.bEnableCollision=false;Reflect.Mesh.bEnableCollision=false;
    M->SetMaterial(0,Trim);M->SetProcMeshSection(0,Frame.Mesh);
    M->SetMaterial(1,Ink?Ink:Trim);M->SetProcMeshSection(1,Reflect.Mesh);
    M->SetCullDistance(23000.f);M->RegisterComponent();
}

static void ForkSigns(AActor* Owner,const FCRTrack& Road,UMaterialInterface* Trim)
{
    FSkin Frame,Reflect;
    const double L=Road.Length();
    // Three successive pavement arrows move from the riding lane towards
    // the spur. Each tip follows the lane tangent and clears the splitter.
    auto Guide=[&](double Start,double End,double Side,double Target,uint32 Colour)
    {
        auto Lane=[&](double X){return FMath::Lerp(740.,Target,FMath::SmoothStep(Start,End,X));};
        for(double K:{.12,.43,.75})
        {
            const double M=FMath::Lerp(Start,End,K);
            auto P=[&](double Along,double Y){
                return Road.Point(M+Along,Side*(Lane(M+Along)+Y),3.3);
            };
            for(double Half:{-1.,1.})
            {
                const auto A=P(-94.,Half*117.),B=P(53.,0.);
                const auto C=P(106.,0.),D=P(-41.,Half*117.);
                if(Side*Half>0.)Reflect.Face(A,D,C,B,Colour);
                else Reflect.Face(A,B,C,D,Colour);
            }
        }
    };
    if(Road.Polar)
    {
        Guide(CRTrackFork::PortIn*L,.164*L,1.,2170.,0xffca53);
        // Both mounts are on fixed rails, well away from breakable ice.
        Board(Frame,Reflect,Road.Point(.095*L,1226.),Road.Rotation(.095*L).Vector().GetSafeNormal2D(),1.,false);
        const double LipFraction=(.276-.256)/(.282-.256);
        auto Foot=Road.Point(.276*L,3680.);
        Foot.Z=FMath::Lerp(120.,Road.Point(.282*L).Z+75.,LipFraction*LipFraction*(2.38-1.38*LipFraction));
        Board(Frame,Reflect,Foot,Road.Rotation(.276*L).Vector().GetSafeNormal2D(),1.,true);
        for(double T:{.295,.305,.315})
        {
            // Short chevrons point inwards across the taper. All four
            // corners sit on the landing deck, with no solid model above it.
            const double Width=CRTrackFork::IceWidth(T);
            const double Mid=1226.+Width*.53;
            auto Point=[&](double D,double Y){return Road.Point(T*L+D,Mid+Y,3.1);};
            for(double K:{-1.,1.})
            {
                const double U=-49.+K*79.,V=K*98.+71.;
                const double Angle=FMath::Atan2(-66.-V,60.-U);
                const double FX=-12.*FMath::Sin(Angle),FY=12.*FMath::Cos(Angle);
                const auto A=Point(U-FX,V-FY);
                const auto B=Point(60.-FX,-66.-FY);
                const auto C=Point(U+FX,V+FY);
                const auto E=Point(60.+FX,-66.+FY);
                if(((C-A)^(B-A)).Z>0.)Reflect.Face(A,B,E,C,0xffbe30);
                else Reflect.Face(A,C,E,B,0xffbe30);
            }
        }
    }
    else for(int I=0;I<(Road.River?2:1);++I)
    {
        const auto Path=CRTrackFork::Path(Road.River,I,L);
        const double S=Path.Start-CRTrackFork::Lead(Road.River,Path.Sign)-1700.,R=Road.River?1200.:1226.;
        Guide(Path.Start-CRTrackFork::Lead(Road.River,Path.Sign),Path.Start+4900.,
            Path.Sign,R+620.,Road.River?0x58ddd8:0xffae33);
        Board(Frame,Reflect,Road.Point(S,Path.Sign*R),Road.Rotation(S).Vector().GetSafeNormal2D(),Path.Sign,false);
        const double D=Path.Start+Path.Span-5720.;
        Board(Frame,Reflect,Road.Point(D,Path.Sign*(R+1270.)),Road.Rotation(D).Vector().GetSafeNormal2D(),Path.Sign,true);
    }
    MountSigns(Owner,Frame,Reflect,Trim);
}
