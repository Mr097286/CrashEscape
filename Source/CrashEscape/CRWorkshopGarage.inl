// Mountain Workshop, centimetres in the bay frame. The two movable
// curtains, pressure beams and hazard beacons are shared with Crash Bowl.
{
    const FColor Pine(45,99,53),Fern(80,134,59),Leaf(111,157,72),Moss(61,119,63),
        Slate(32,57,51),Lacquer(190,42,26),Scarlet(237,74,40),Wine(111,31,26),
        Zinc(188,204,205),Glint(247,237,212),Iron(68,79,91),Graphite(26,35,43),
        Blue(68,121,173),Sky(129,176,213),Haze(185,211,221),LampGold(255,215,112),
        Amber(221,135,54),Cement(129,128,115),Birch(171,116,60);
    // Solid shells stop outside the existing posts. The right service lane
    // stays open under the walkway, with 4.65 m of overhead clearance.
    for(double Q:{-1.,1.})
        Block({0,Q*1061.,304},{1096,748,608},Pine,true);
    Block({55,-2690,193},{830,825,386},Slate,true);
    Block({70,2780,241},{846,714,482},Pine,true);
    Block({30,1928,494},{294,988,56},Iron,true);
    auto* RackBounds=Block({0,-1875,151},{400,530,303},Wine,true);
    RackBounds->SetVisibility(false);
    RackBounds->SetCastShadow(false);
    // Bolt the benches and other equipment to concrete curbs outside both
    // doorways. Their footprint, including the projecting tool cabinets,
    // should match the physical edge a vehicle encounters.
    for(double Q:{-1.,1.})for(double F:{-1.,1.})
        Block({F*611.,Q*1061.,5.},{129,740,10},Cement,true);
    for(double Q:{-1.,1.})Block({-661.,-2690.+Q*399.5,153.},{22,22,306},Wine,true);
    for(double Q:{-1.,1.})Block({-661.,2780.+Q*344.,201.},{22,22,402},Pine,true);
    if(GetNetMode()!=NM_DedicatedServer)
    {
        // Group static details by mesh and paint. The first object supplies
        // the shared workshop material, all other copies are instanced.
        struct FTrimGroup
        {
            UStaticMeshComponent* First=nullptr;
            TArray<FTransform> Copies;
        };
        TMap<uint64,FTrimGroup> Groups;
        const FRotator FaceX(90,0,0);
        auto PartAt=[&](FVector P,FVector Ext,FColor C,FRotator R,bool Cylinder)
        {
            const uint64 Key=uint64(C.ToPackedRGBA())|(uint64(Cylinder)<<32);
            auto& G=Groups.FindOrAdd(Key);
            if(!G.First)
                G.First=Cylinder?Round(P,Ext,C,false,R):Block(P,Ext,C,false,R);
            else G.Copies.Emplace(R,P,Ext/100.);
        };
        auto Box=[&](FVector P,FVector Ext,FColor C,FRotator R=FRotator::ZeroRotator)
        {PartAt(P,Ext,C,R,false);};
        auto Disc=[&](FVector P,double R,double H,FColor C,FRotator Rot=FRotator::ZeroRotator)
        {PartAt(P,{R*2.,R*2.,H},C,Rot,true);};
        auto Pipe=[&](FVector A,FVector B,double R,FColor C)
        {
            const FVector D=B-A;
            Disc((A+B)*.5,R,D.Size()+.6,C,FRotationMatrix::MakeFromZ(D).Rotator());
        };
        auto Beam=[&](FVector A,FVector B,double T,FColor C)
        {Box((A+B)*.5,{(B-A).Size()+1.,T,T},C,(B-A).Rotation());};
        auto Lamp=[&](double X,double Y,double Z,double Face)
        {
            Disc({X,Y,Z+17.},13,8,Graphite,FaceX);
            Pipe({X,Y,Z+17.},{X+Face*39.,Y,Z+17.},3,Iron);
            Pipe({X+Face*39.,Y,Z+17.},{X+Face*50.,Y,Z+6.},3,Iron);
            const double L=X+Face*50.;
            Disc({L,Y,Z+2.},8,16,Graphite);
            Disc({L,Y,Z-6.},16,8,Iron);
            Disc({L,Y,Z-12.},22,6,Graphite);
            Disc({L,Y,Z-16.},20,3,LampGold);
            Disc({L,Y,Z-20.},9,8,Glint);
            auto* Bulb=NewObject<UPointLightComponent>(this);
            Bulb->SetupAttachment(RootComponent);
            Bulb->SetRelativeLocation({L,Y,Z-35.});
            Bulb->SetMobility(EComponentMobility::Movable);
            Bulb->SetCastShadows(false);
            Bulb->SetLightColor(FLinearColor(1.f,.55f,.13f));
            Bulb->SetAttenuationRadius(222.f);
            Bulb->SetIntensity(3400.f);
            Bulb->RegisterComponent();
        };
        auto Window=[&](double X,double Y,double Z,double Width,double Height,double Face,int Columns,bool Warm)
        {
            Box({X,Y,Z},{12,Width+22.,Height+21.},Graphite);
            Box({X+Face*6.,Y,Z},{9,Width+10.,Height+10.},Zinc);
            const double W=Width/Columns,H=Height*.5;
            for(int I=0;I<Columns;++I)for(int J=0;J<2;++J)
            {
                const double Cy=Y-Width*.5+W*(I+.5),Cz=Z+H*(J-.5);
                const FColor Glass=Warm?(J==0?Amber:LampGold):(J==0?Blue:Sky);
                Box({X+Face*11.,Cy,Cz},{5,W-4.,H-4.},Glass);
                if((I+J*2)%3==0)
                    Box({X+Face*14.,Cy-4.,Cz+3.},{1.4,W*.13,H*.84},Warm?Glint:Haze,FRotator(0,0,-29));
            }
            Box({X+Face*11.,Y,Z-Height*.5-13.},{25,Width+40.,8},Iron);
        };
        auto ToolChest=[&](double X,double Y,double Face,double W)
        {
            Box({X,Y,64},{62,W,103},Wine);
            Box({X+Face*24.,Y,68},{15,W-7.,96},Graphite);
            for(int I=0;I<5;++I)
            {
                const double Z=34.+17.*I;
                Box({X+Face*31.,Y,Z},{9,W-13.,15},Lacquer);
                Box({X+Face*37.,Y,Z+4.},{5,W-31.,4},Zinc);
            }
            Box({X,Y,119},{81,W+12.,9},Graphite);
            Box({X,Y,125},{78,W+10.,4},Birch);
            for(double Q:{-1.,1.})Disc({X,Y+Q*(W*.5-14.),12},11,42,Graphite,FaceX);
            for(int I=0;I<4;++I)
            {
                const double Cy=Y+I*18.-37.,H=24.+(I%3)*7.;
                Disc({X,Cy,127.+H*.5},7,H,I==0?Lacquer:I==1?Blue:I==2?Amber:Fern);
                Disc({X,Cy,129.+H},4,6,Zinc);
            }
        };
        auto Drum=[&](double X,double Y,FColor C)
        {
            Disc({X,Y,55},35,107,C);
            for(double Z:{4.,36.,76.,109.})Disc({X,Y,Z},37,4,Iron);
            Disc({X,Y,56},35.5,31,Glint);
            Disc({X,Y-17.,113},6,4,Graphite);
        };
        auto Tyres=[&](double X,double Y,int N)
        {
            for(int I=0;I<N;++I)
            {
                const double Z=13.+26.*I,DX=I%2?4.:0.;
                Disc({X+DX,Y,Z},39,23,Graphite);
                Disc({X+DX,Y,Z+10.},36,5,Iron);
                Disc({X+DX,Y,Z+11.},31,4,Graphite);
                Disc({X+DX,Y,Z+13.},20,1.5,Slate);
                for(double Edge:{-1.,1.})Disc({X+DX,Y,Z+Edge*5.},40,4,Graphite);
            }
        };

        // Continuous high clerestory and corrugated twin-pitch roof.
        Box({0,0,528},{1100,1380,151},Pine);
        for(double F:{-1.,1.})
        {
            for(int I=-43;I<=43;++I)
            {
                const double Y=I*33.;
                const double Bottom=FMath::Abs(Y)<690.?451.:26.;
                const double H=611.-Bottom;
                const FColor C=I%7==0?Leaf:I%3?Fern:Moss;
                Box({F*552.,Y,Bottom+H*.5},{11,31.,H},C);
                Box({F*560.,Y+14.,Bottom+H*.5},{9,4,H},Pine);
                if(I%2==0)Disc({F*565.,Y+14.,582},2.4,4,Zinc,FaceX);
            }
            // Headers and sills, continuous even where the doors are moving.
            Box({F*559.,0,607},{31,2896,25},Slate);
            Box({F*573.,0,619},{12,2910,12},Zinc);
            Window(F*574.,0,528,355.,100.,F,6,false);
            for(double Q:{-1.,1.})
            {
                const double Y=Q*1061.;
                Box({F*552.,Y,28},{32,749,56},Cement);
                Box({F*562.,Y,61},{17,750,13},Slate);
                Box({F*561.,Q*1429.,306},{28,37,600},Slate);
                Window(F*573.,Y,370.,478.,152.,F,7,F*Q<0.);
                // Chamfered red frames lie just outside the clear passage.
                const double C=Q*330.;
                Box({F*584.,C,430},{31,533,57},Wine);

                for(double D:{-1.,1.})
                {
                    const double J=(D==Q)?Q*658.:0.;
                    Beam({F*588.,C+D*256.,441},{F*588.,J,382},37,Lacquer);
                    if(J==0.&&Q<0.)continue;
                    Box({F*581.,J,252},{25,35,270},Lacquer);
                    Box({F*595.,J,251},{5,6,267},Scarlet);
                    Box({F*578.,J,81},{27,34,162},Gold);
                    for(double Z:{31.,82.,133.})
                        Box({F*593.,J,Z},{5,40,20},Graphite,FRotator(0,0,-32*D));
                    for(double Z:{185.,275.,361.})Disc({F*601.,J,Z},4,7,Zinc,FaceX);
                }
                // Signal lenses and their housing at Z=419 remain exposed.
                for(double D:{-1.,1.})
                {
                    Box({F*610.,C+D*167.,428},{14,176,39},Lacquer);
                    Box({F*619.,C+D*167.,448},{6,175,5},Scarlet);
                    for(double T:{98.,230.})Disc({F*619.,C+D*T,426},4,7,Iron,FaceX);
                }
                Lamp(F*608.,C+Q*148.,545.,F);
                for(double Offset:{-172.,172.})
                {
                    Box({F*290.,C+Offset,395},{432,15,12},Zinc);
                    Box({F*290.,C+Offset,390},{405,11,5},LampGold);
                }
                ToolChest(F*631.,Q*935.,F,151.);
                Drum(F*627.,Q*778.,Q<0.?Zinc:Lacquer);
                Tyres(F*619.,Q*1354.,3);
                // Recessed service door, tread and handle.
                Box({F*572.,Q*1151.,160},{23,167,245},Slate);
                Box({F*587.,Q*1151.,154},{13,142,236},Moss);
                Box({F*597.,Q*1151.,210},{9,105,67},Blue);
                Box({F*601.,Q*1102.,155},{10,9,26},Zinc);
                Box({F*618.,Q*1151.,17},{146,173,32},Cement);
            }
        }
        // Roof ribs, flashed edges and inset roof lights on both pitches.
        constexpr double Slope=.303;
        for(double F:{-1.,1.})
        {
            const FRotator Grade(-F*FMath::RadiansToDegrees(FMath::Atan(Slope)),0,0);
            const FVector Origin(F*312.,0,715.);
            auto Panel=[&](double Dx,double Y,double Z,FVector Size,FColor C)
            {Box(Origin+Grade.RotateVector({Dx,Y,Z}),Size,C,Grade);};
            Panel(0,0,0,{655,2970,21},Moss);
            for(int I=-43;I<=43;++I)
                Panel(0,I*34.,13.,{654,5,8},I%3==0?Leaf:Pine);
            for(double Q:{-1.,1.})
            {
                Panel(0,Q*1483.,0,{666,32,31},Zinc);
                for(double Y:{770.,1190.})
                {
                    Panel(-F*31.,Q*Y,21.,{316,323,16},Slate);
                    Panel(-F*31.,Q*Y,33.,{296,304,13},Zinc);
                    for(int R=-1;R<=1;++R)for(int C=-1;C<=1;++C)
                        Panel(-F*31.+R*94.,Q*Y+C*98.,43.,{87,91,9},R==0?Sky:Blue);
                }
            }
            Pipe({F*630.,-1480.,607},{F*630.,1480.,607},13,Iron);
            for(double Q:{-1.,1.})
            {
                const double Y=Q*1420.;
                Pipe({F*634.,Y,607},{F*634.,Y,554},13,Iron);
                Pipe({F*634.,Y,554},{F*590.,Y,510},13,Iron);
                Pipe({F*590.,Y,510},{F*590.,Y,44},13,Iron);
                for(double Z:{55.,287.,485.})Disc({F*590.,Y,Z},16,9,Zinc);
            }
        }
        Box({0,0,813},{56,2990,23},Zinc);
        for(double Q:{-1.,1.})
        {
            for(int I=-16;I<=16;++I)
            {
                const double X=I*33.,H=794.-FMath::Abs(X)*Slope;
                Box({X,Q*1438.,H*.5},{33,24,H},I%2?Pine:Moss);
                Box({X+14.,Q*1452.,H*.5},{5,10,H},Fern);
            }
            Box({0,Q*1453.,601},{1120,27,19},Zinc);
            for(double F:{-1.,1.})
            {
                Beam({0,Q*1453.,797},{F*581.,Q*1453.,620},21,Slate);
                Beam({0,Q*1453.,795},{F*286.,Q*1453.,610},14,Slate);
            }
        }
        // Exposed heat-exchanger piping on the service wall.
        const FVector Bends[]={{-620,-1280,83},{-620,-1280,449},{-620,-1231,498},
            {-620,-897,498},{-620,-846,549},{-620,-846,581},{-576,-846,581}};
        for(int I=1;I<7;++I)
        {
            Pipe(Bends[I-1],Bends[I],18,Iron);
            const FVector D=(Bends[I]-Bends[I-1]).GetSafeNormal();
            Pipe(Bends[I]-D*8.,Bends[I],20.5,Zinc);
        }

        // Raised inspection walk across the clear side bypass.
        for(double X:{-107.,167.})
        {
            Box({X,1928,494},{29,997,77},Iron);
            for(double Z:{456.,531.})Box({X,1928,Z},{34,999,11},Gold);
            Box({X,1928,667},{13,996,12},Zinc);
            Box({X,1928,585},{10,995,9},Iron);
            for(int I=0;I<=6;++I)
            {
                const double Y=1449.+I*159.;
                Box({X,Y,600},{13,13,137},Gold);
                if(I<6)Beam({X,Y,548},{X,Y+159.,656},8,Zinc);
            }
            Beam({X,1478,320},{X,1610,458},22,Iron);
            Beam({X,2388,320},{X,2256,458},22,Iron);
        }
        // Two separate sheds frame the wider green workshop.
        for(int I=0;I<2;++I)
        {
            const bool West=I==0;
            const double X=West?55.:70.,Y=West?-2690.:2780.;
            const double E=West?386.:482.,W=West?825.:714.,L=West?415.:423.;
            for(double F:{-1.,1.})
            {
                const double Wall=X+F*L;
                for(int J=-10;J<=10;++J)
                    Box({Wall,Y+J*W/21.,E*.5},{19,W/21.-4.,E},West?Iron:Moss);
                Window(Wall+F*23.,Y,E*.64,W*.71,126.,F,7,West);
                Box({Wall+F*11.,Y,30},{26,W,60},Cement);
                Box({Wall+F*19.,Y,E-5.},{24,W+38.,24},Slate);
                const FRotator R(-F*15,0,0);
                const FVector PitchCenter(X+F*(L+40.)*.5,Y,E+71.);
                Box(PitchCenter,{(L+40.)*1.04,W+66.,22},West?Lacquer:Iron,R);
                for(int K=-10;K<=10;++K)
                    Box(PitchCenter+FVector(0,K*W/20.,14),{(L+40.)*1.04,7,10},West?Scarlet:Zinc,R);
                for(double D:{-1.,1.})
                {
                    Box({Wall+F*13.,Y+D*(W*.5-12.),E*.5},{30,26,E},West?Wine:Slate);
                    Beam({X,Y+D*W*.5,E+123.},{Wall,Y+D*W*.5,E+7.},22,Iron);
                }
                Lamp(Wall+F*17.,Y-215.,E-35.,F);
            }
            for(int K=-10;K<=10;++K)
            {
                const double H=120.-FMath::Abs(K)*11.;
                for(double Q:{-1.,1.})Box({X+K*40.,Y+Q*W*.5,E+H*.5},{40,14,H},West?Slate:Pine);
            }
            Box({X,Y,E+135.},{28,W+76.,18},Zinc);
            ToolChest(X-L-91.,Y-203.,-1.,182.);
            Drum(X-L-93.,Y+207.,Lacquer);
            Drum(X-L-105.,Y+297.,Zinc);
            Tyres(X-L-87.,Y+86.,4);
            // Sloped rain canopy with bright metal edge, braced posts.
            Box({-503,Y,E-56.},{364,W+22.,18},West?Lacquer:Slate,FRotator(8,0,0));
            Box({-683,Y,E-80.},{20,W+32.,16},Zinc);
            for(double Q:{-1.,1.})
            {
                const double J=Y+Q*(W*.5-13.);

                Beam({-661,J,E-177.},{-552,J,E-63.},14,Iron);
                Box({-661,J,23},{38,38,45},Cement);
            }
        }
        // Recessed tyre storeroom and its welded canopy.
        for(double X:{-190.,187.})
        {
            for(double Y:{-2120.,-1630.})Box({X,Y,149},{22,23,298},Wine);
            for(double Z:{9.,151.,294.})Box({X,-1875,Z},{38,538,18},Lacquer);
        }
        for(double Z:{11.,152.})Box({0,-1875,Z},{392,526,14},Iron);
        Box({0,-1875,314},{451,581,27},Wine);
        for(int I=0;I<5;++I)
        {
            const double Y=-2065.+95.*I;
            for(double Z:{82.,225.})for(double X:{-125.,1.,127.})
            {
                Disc({X,Y,Z},59,40,Graphite,FaceX);
                Disc({X-21.,Y,Z},47,6,Iron,FaceX);
                Disc({X-25.,Y,Z},35,5,Graphite,FaceX);
                Disc({X-28.,Y,Z},23,3,Slate,FaceX);
            }
        }
        // Double open-end spanner. Each station is a distance along the
        // shank, the outside contour and the inside face of the jaw. The
        // negative space between the tines is a real opening on both ends.
        constexpr double SignX=-356.,SignZ=1023.;
        const FRotator Tilt(0,0,-4.);
        auto At=[&](double X,double Y,double Z)
        {return FVector(SignX,0,SignZ)+Tilt.RotateVector({X,Y,Z});};
        for(double Q:{-1.,1.})
        {
            const double Y=Q*195.;
            Box({SignX,Y,728},{182,84,20},Wine);
            Box({SignX,Y,742},{148,72,16},Scarlet);
            Beam({SignX,Y,738},At(0,Y,-12.),43,Lacquer);
            Beam({SignX+145.,Y,767},At(0,Y,-86.),27,Wine);
            for(double Z:{780.,875.})Disc({SignX-24.,Y,Z},9,9,Iron,FaceX);
        }
        // Separate faces let the bevels catch sunlight at grazing angles.
        struct FFinish
        {
            TArray<FVector> P,N;
            TArray<int32> I;
        };
        FFinish Finishes[5];
        auto Face=[&](int Material,FVector A,FVector B,FVector C,FVector D,FVector Outward)
        {
            auto& S=Finishes[Material];
            FVector N=FVector::CrossProduct(C-A,B-A).GetSafeNormal();
            if(FVector::DotProduct(N,Tilt.RotateVector(Outward))<0.){Swap(B,D);N=-N;}
            const int32 V=S.P.Num();
            S.P.Append({A,B,C,D});S.N.Append({N,N,N,N});
            S.I.Append({V,V+1,V+2,V,V+2,V+3});
        };
        struct FStation {double U,Outer,Inner;};
        constexpr FStation Profile[]={
            {0,55,0},{216,55,0},{262,61,0},{298,77,0},{332,112,0},{374,135,0},
            {405,143,0},{419,144,21},{446,141,64},{490,129,64},{524,109,64},{553,83,64}};
        for(double End:{-1.,1.})for(double Side:{-1.,1.})
        for(int J=1;J<int32(UE_ARRAY_COUNT(Profile));++J)
        {
            const auto A=Profile[J-1],B=Profile[J];
            const bool Jaw=J>=7;
            auto V=[&](FStation K,double X,bool Outer,bool Bevel)
            {
                double Z=Outer?K.Outer:K.Inner;
                if(Bevel)
                {
                    if(Outer)Z-=8.;
                    else if(K.Inner>0.)Z+=6.;
                }
                return At(X,End*K.U,Side*Z);
            };
            for(double Q:{-1.,1.})
            {
                const double X=Q*33.,Edge=Q*21.;
                Face(0,V(A,X,true,true),V(B,X,true,true),V(B,X,false,true),V(A,X,false,true),{Q,0,0});
                Face(Side>0.?1:2,V(A,X,true,true),V(B,X,true,true),V(B,Edge,true,false),
                    V(A,Edge,true,false),{Q,0,Side});
                if(Jaw)Face(Side>0.?2:1,V(A,X,false,true),V(B,X,false,true),V(B,Edge,false,false),
                    V(A,Edge,false,false),{Q,0,-Side});
            }
            Face(Side>0.?2:3,V(A,-21.,true,false),V(B,-21.,true,false),V(B,21.,true,false),
                V(A,21.,true,false),{0,0,Side});
            if(Jaw)Face(3,V(A,-21.,false,false),V(B,-21.,false,false),V(B,21.,false,false),
                V(A,21.,false,false),{0,0,-Side});
            if(J==int32(UE_ARRAY_COUNT(Profile))-1)
            {
                Face(4,V(B,-21.,true,false),V(B,21.,true,false),V(B,21.,false,false),V(B,-21.,false,false),{0,End,0});
                for(double Q:{-1.,1.})Face(2,V(B,Q*21.,true,false),V(B,Q*33.,true,true),V(B,Q*33.,false,true),
                    V(B,Q*21.,false,false),{0,End,0});
            }
        }
        auto* Wrench=NewObject<UProceduralMeshComponent>(this);
        Wrench->SetupAttachment(RootComponent);
        Wrench->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Wrench->SetGenerateOverlapEvents(false);
        Wrench->SetCanEverAffectNavigation(false);
        Wrench->SetCastShadow(true);
        const FColor Tints[]={FColor(223,226,228),Glint,Zinc,Iron,FColor(125,142,159)};
        for(int I=0;I<5;++I)
        {
            // The fixing heads use the same material as their facet.
            auto* Nut=Round({SignX-24.,-195.,799.+I*13.},{8,8,7},Tints[I],false,FaceX);
            const auto& S=Finishes[I];
            Wrench->CreateMeshSection(I,S.P,S.I,S.N,TArray<FVector2D>(),TArray<FColor>(),TArray<FProcMeshTangent>(),false);
            Wrench->SetMaterial(I,Nut->GetMaterial(0));
        }
        Wrench->RegisterComponent();
        // Recessed shank faces with rolled ends on both sides.
        for(double Q:{-1.,1.})
        {
            for(int I=0;I<3;++I)
            {
                const double X=Q*(33.8+I*2.),H=55.-I*8.;
                const FColor Metal=I==0?Glint:I==1?Iron:Chrome;
                Box(At(X,0,0),{2.3,423.,H},Metal,Tilt);
                for(double D:{-1.,1.})Disc(At(X,D*211.,0),H*.5,2.,Metal,FaceX);
            }
        }
        for(auto& Pair:Groups)
        {
            const FTrimGroup& G=Pair.Value;
            if(G.Copies.IsEmpty())continue;
            auto* Batch=NewObject<UInstancedStaticMeshComponent>(this);
            Batch->SetMobility(EComponentMobility::Movable);
            Batch->SetupAttachment(RootComponent);
            Batch->SetStaticMesh(G.First->GetStaticMesh());
            Batch->SetMaterial(0,G.First->GetMaterial(0));
            Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Batch->SetGenerateOverlapEvents(false);
            Batch->SetCanEverAffectNavigation(false);
            Batch->SetCastShadow(G.First->CastShadow);
            Batch->AddInstances(G.Copies,false,false,false);
            Batch->RegisterComponent();
        }
    }
}
