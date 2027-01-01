// Included inside ACRYardBays::BeginPlay. The mount sits 730 cm above the apron.
{
    using namespace YardSteel;
    const FColor DeckPaint(60,70,83), Navy(29,53,78), Cyan(60,229,245);
    const FColor Orange(250,102,24), StopRed(255,47,19), Stripe(245,245,222);
    const FColor Signal(255,247,118), Concrete(104,122,137);


    // Group repeated beams and paint by material. Keep each rideable
    // slab as a separate collider and never instance any moving part.
    struct FForkTrim
    {
        UStaticMeshComponent* Sample=nullptr;
        TArray<FTransform> Instances;
    };
    TMap<uint32,FForkTrim> Trim;
    auto PaintBox=[&](FVector P,FVector Size,FColor Colour,bool Solid=false,FRotator R=FRotator::ZeroRotator)
    {
        if(Solid){Block(P,Size,Colour,true,R)->ComponentTags.Add(TEXT("CR_PhaseSupport"));return;}
        auto& Group=Trim.FindOrAdd(Colour.ToPackedRGBA());
        if(!Group.Sample)Group.Sample=Block(P,Size,Colour,false,R);
        else Group.Instances.Emplace(R,P,Size/100.);
    };

    // Top surface runs exactly from A to B. The local negative Z offset is
    // rotated with each slab, so the tyres never hit a square vertical step.
    auto Span=[&](FVector A,FVector B,double Width,bool FastLane,
                  bool Arrows=false,bool Warning=false,double Extra=1.6)
    {
        const FRotator Grade=(B-A).Rotation();
        const double Len=(B-A).Size();
        const FVector Mid=(A+B)*.5;
        auto DeckPart=[&](double X,double Y,double Z,FVector Size,FColor Paint,bool Solid=false)
        {
            PaintBox(Mid+Grade.RotateVector({X,Y,Z}),Size,Paint,Solid,Grade);
        };
        DeckPart(0,0,-13,{Len+Extra,Width,26},DeckPaint,true);
        if(GetNetMode()==NM_DedicatedServer)return;
        const FColor Edge=FastLane?Gold:Orange;
        for(double Side:{-1.,1.})
        {
            const double Rail=Side*(Width*.5-13.);
            // Deep rolled I-beam with a contrasting flange and inset web.
            DeckPart(0,Rail,-29,{Len+2.,35,10},Chrome);
            DeckPart(0,Rail,-57,{Len+2.,14,50},Navy);
            DeckPart(0,Rail,-83,{Len+2.,38,11},Edge);
            DeckPart(0,Rail,.7,{Len+1.,24,1.4},Edge);
            DeckPart(0,Rail-Side*37.,.6,{Len+1.,8,1.2},Stripe);
            if(Len>390.)
            {
                const int N=FMath::Max(2,FMath::RoundToInt(Len/235.));
                for(int K=0;K<N;++K)
                {
                    const double T=Len*((K+.5)/N-.5);
                    DeckPart(T,Rail,-56,{12,32,49},Chrome);
                    DeckPart(T,Rail+Side*5.,5.,{36,9,8},FastLane?Cyan:Signal);
                }
            }
        }
        if(Arrows)
        {
            const int N=FMath::Clamp(FMath::FloorToInt(Len/230.),1,3);
            for(int J=0;J<N;++J)
            for(double Side:{-1.,1.})
            {
                const double T=(J-(N-1)*.5)*184.;
                const FRotator Wing=(Grade.Quaternion()*FRotator(0,-Side*50.,0).Quaternion()).Rotator();
                PaintBox(Mid+Grade.RotateVector({T,Side*68.,1.}),{196,29,2.2},
                    FastLane?Cyan:Gold,false,Wing);
            }
        }
        if(Warning)
        {
            const double T=Len*.5-58.;
            DeckPart(T,0,1.1,{99,Width-115.,2.2},Ink);
            for(int J=-4;J<=4;++J)
            {
                const FRotator Slant=(Grade.Quaternion()*FRotator(0,-26,0).Quaternion()).Rotator();
                PaintBox(Mid+Grade.RotateVector({T,J*51.,2.5}),{93,26,1.6},Gold,false,Slant);
            }
            DeckPart(Len*.5-9.,0,1.6,{14,Width-73.,3.2},Stripe);
            DeckPart(Len*.5-4.,0,-39,{12,Width,66},Red);
        }
    };

    // A broad two-lane approach. A softened crest leaves room for
    // suspension to settle before the beam. The leading lip starts
    // below the ground plane to avoid catching low splitters.
    Span({-4200,0,-733},{-3850,0,-697},1460,true);
    Span({-3850,0,-697},{-3500,0,-616},1460,true);
    Span({-3500,0,-616},{-2100,0,-227},1460,true);
    Span({-2100,0,-227},{-1800,0,-148},1460,true);
    Span({-1800,0,-148},{-1400,0,-66},1460,true);
    Span({-1400,0,-66},{-1050,0,-19},1460,true);
    Span({-1050,0,-19},{-700,0,0},1460,true);
    Span({-700,0,0},{600,0,0},1460,true);

    // Opposing plates in the level, curved portion have mitred overlaps.
    // Once the right lane slopes, yaw stays constant at atan(1/4).
    Span({600,-330,-.5},{720,-330,0},622,true);
    Span({720,-330,0},{940,-330,6},622,true);
    Span({940,-330,6},{1180,-330,35},622,true);
    Span({1180,-330,35},{2040,-330,195},622,true,true,true);
    // 13.30 m of completely empty air. The landing shelf is broad and rises
    // gently toward the faster cars' touchdown point before flattening out.
    Span({3370,-330,138},{4510,-330,202},790,true);
    Span({4510,-330,202},{4770,-330,210},790,true);
    Span({4770,-330,210},{5000,-330,194},790,true);
    Span({5000,-330,194},{5300,-330,132},790,true);
    Span({5300,-330,132},{5700,-330,-11},790,true);
    Span({5700,-330,-11},{6750,-330,-510},790,true,true);
    Span({6750,-330,-510},{7100,-330,-652},790,true);
    Span({7100,-330,-652},{7350,-330,-710},790,true);
    Span({7350,-330,-710},{7600,-330,-733},790,true);

    Span({600,330,-.5},{1000,330,0},622,false,false,false,24.);
    Span({1000,330,0},{1400,355,0},622,false,false,false,49.);
    Span({1400,355,0},{1800,430,0},660,false,true,false,49.);
    auto Lower=[&](double X,double Z){return FVector(X,430.+.25*(X-1800.),Z);};
    Span(Lower(1800,0),Lower(1980,14),686,false,false,false,24.);
    Span(Lower(1980,14),Lower(2370,101),686,false);
    Span(Lower(2370,101),Lower(2600,125),686,false);
    Span(Lower(2600,125),Lower(2760,123),686,false);
    Span(Lower(2760,123),Lower(2950,105),698,false,false,true);
    Span(Lower(2950,105),Lower(3200,56),726,false);
    Span(Lower(3200,56),Lower(3600,-70),760,false);
    Span(Lower(3600,-70),Lower(4200,-393),806,false,true);
    Span(Lower(4200,-393),Lower(4600,-565),806,false);
    Span(Lower(4600,-565),Lower(5000,-676),806,false);
    Span(Lower(5000,-676),Lower(5350,-717),806,false);
    Span(Lower(5350,-717),Lower(5780,-733),806,false);
    if(GetNetMode()!=NM_DedicatedServer)
    {
        // Surface paint follows the grade. Every stripe and support remains
        // cosmetic, leaving a clear path below each elevated section.
        for(double Q:{-1.,1.})
        {
            for(int I=0;I<5;++I)
            {
                const double X=-2260.+I*260.;
                const double Z[] = {-271.,-200.,-136.,-82.,-44.};
                const double Pitch[] = {15.53,14.75,11.59,11.59,7.648};
                PaintBox({X,Q*694.,Z[I]+54.},{23,20,110},Ink);
                PaintBox({X,Q*694.,Z[I]+95.},{25,22,18},Gold);
                PaintBox({X,Q*330.,Z[I]+2.5},{145,13,2},Stripe,false,FRotator(Pitch[I],0,0));
            }
            for(double X:{-1660.,-610.,365.})
            {
                const double Top=X< -1000.?-142.:-26.;
                PaintBox({X,Q*625.,(Top-732.)*.5},{139,121,732.+Top},Ink);
            }
        }


        auto Girder=[&](FVector A,FVector B,double Breadth,FColor Paint)
        {
            PaintBox((A+B)*.5,{(B-A).Size(),Breadth,Breadth},Paint,false,(B-A).Rotation());
        };
        auto Pier=[&](FVector P,double Width,bool FastLane)
        {
            const FRotator Yaw(0,FastLane?0.:14.036243,0);
            const FColor Edge=FastLane?Gold:Orange;
            const double Y=Width*.5-92.;
            auto Loc=[&](double Lateral,double Down){return P+Yaw.RotateVector({0,Lateral,-Down});};
            PaintBox(Loc(0,106),{106,Width+20.,45},Navy,false,Yaw);
            PaintBox(Loc(0,135),{126,Width+32.,16},Edge,false,Yaw);
            const double Drop=P.Z+732.;
            for(double Sign:{-1.,1.})
            {
                Girder(Loc(Sign*Y,142),Loc(Sign*Y,Drop),78,Concrete);
                PaintBox(Loc(Sign*Y,185),{102,102,86},Navy,false,Yaw);
                PaintBox(Loc(Sign*Y,228),{104,104,15},Edge,false,Yaw);
                Girder(Loc(Sign*Y,470),Loc(-Sign*Y,235),27,Navy);
                Girder(Loc(Sign*Y,490),Loc(-Sign*Y,800),22,Red);
            }
        };
        Pier({1180,-330,35},622,true);
        Pier({1935,-330,175},622,true);
        Pier({3480,-330,144},790,true);
        Pier({4800,-330,210},790,true);
        Pier(Lower(1890,7),686,false);
        Pier(Lower(2770,122),686,false);
        Pier(Lower(3660,-102),760,false);

        Pier({5820,-330,-68},790,true);

        // High-contrast marker drums stay outside the driving lanes. All lamps,
        // signs and trusses are cosmetic, including the lip of the jump.
        auto Beacon=[&](FVector BasePoint,FColor Lamp,bool Tall=false)
        {
            const double H=Tall?155.:78.;
            PaintBox(BasePoint+FVector(0,0,5),{54,54,10},Ink);
            Round(BasePoint+FVector(0,0,H*.5),{20,20,H},Navy);
            for(double Fraction:{.30,.66})
                Round(BasePoint+FVector(0,0,H*Fraction),{22,22,12},Gold);
            Round(BasePoint+FVector(0,0,H),{41,41,12},Ink);
            Round(BasePoint+FVector(0,0,H+20),{34,34,32},Lamp);
            Round(BasePoint+FVector(0,0,H+27),{35,35,7},White);
            Round(BasePoint+FVector(0,0,H+37),{39,39,6},Ink);
        };
        for(double Q:{-1.,1.})
        {
            Beacon({2000,-330.+Q*301.,187.},StopRed,true);
            Beacon({3410,-330.+Q*377.,140.},Cyan);
            Beacon(Lower(2880,111)+FVector(-Q*80.,Q*320.,0),Signal,true);
            Beacon(Lower(4320,-445)+FVector(-Q*95.,Q*380.,0),Orange);
        }
        // Diamond jump and descent signs, visible looking out through the bays.
        for(double Sign:{-1.,1.})
        {
            const FVector SignBase(1350,Sign*695.,Sign<0.?66.:0.);
            const FVector Board=SignBase+FVector(0,0,177);
            PaintBox(SignBase+FVector(0,0,82),{18,18,202},Navy);
            PaintBox(SignBase+FVector(0,-Sign*56.,-18),{32,128,26},Chrome);
            PaintBox(Board,{11,124,124},Ink,false,FRotator(0,0,45));
            PaintBox(Board+FVector(-7,0,0),{4,111,111},Gold,false,FRotator(0,0,45));
            PaintBox(Board+FVector(-11,0,0),{5,84,12},Ink,false,FRotator(0,0,Sign*31.));
            for(double Wing:{-1.,1.})
                PaintBox(Board+FVector(-13.,-23.,Sign*14.+Wing*10.),{4,33,10},Ink,false,FRotator(0,0,Sign*31.+Wing*45.));
        }
    }
    for(auto& Pair:Trim)
    {
        const auto& Group=Pair.Value;
        if(Group.Instances.IsEmpty())continue;
        auto* Pieces=NewObject<UInstancedStaticMeshComponent>(this);
        Pieces->SetupAttachment(RootComponent);
        Pieces->SetMobility(EComponentMobility::Movable);
        Pieces->SetStaticMesh(Group.Sample->GetStaticMesh());
        Pieces->SetMaterial(0,Group.Sample->GetMaterial(0));
        Pieces->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Pieces->SetGenerateOverlapEvents(false);
        Pieces->SetCanEverAffectNavigation(false);
        Pieces->SetCastShadow(false);
        Pieces->AddInstances(Group.Instances,false,false,false);
        Pieces->RegisterComponent();
    }
}
