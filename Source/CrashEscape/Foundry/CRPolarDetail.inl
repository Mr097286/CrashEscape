// Port decorations use the same local metres and non-colliding batches
// as the rest of the scenery. No shared random stream or per-tree actors.
namespace PolarDetail
{
    // A clipped rectangle extruded through the depth. Faces are split for
    // weighted edges while the straight sides retain their original curve.
    void Rounded(FBatch& B,V C,V W,V H,V Axis,double Radius,FColor Paint)
    {
        if(((W^H)|Axis)<0.)Axis=-Axis;
        const V Xcut=W.GetSafeNormal()*Radius,Ycut=H.GetSafeNormal()*Radius;
        const V Outline[]={-W-H+Xcut,W-H-Xcut,W-H+Ycut,W+H-Ycut,
                           W+H-Xcut,-W+H+Xcut,-W+H-Ycut,-W-H+Ycut};
        for(int32 I=0;I<8;++I)
        {
            const V P=C+Outline[I],Q=C+Outline[(I+1)%8];
            B.Quad(P-Axis,Q-Axis,Q+Axis,P+Axis,Paint);
        }
        for(double Side:{-1.,1.})
        {
            const V Normal=Axis.GetSafeNormal()*Side;
            const uint32 Base=B.ProcVertexBuffer.Num();
            for(const V& D:Outline)B.Add(C+D+Axis*Side,Normal,Paint);
            for(uint32 J=1;J<7;++J)
                if(Side>0.)B.ProcIndexBuffer.Append({Base,Base+J+1,Base+J});
                else B.ProcIndexBuffer.Append({Base,Base+J,Base+J+1});
        }
    }

    // Cast housings, with a round front edge and a bevel on the return.
    void Casting(FBatch& B,V C,V W,V H,V Axis,double Radius,FColor Paint)
    {
        if(((W^H)|Axis)<0.)Axis=-Axis;
        const V Xdir=W.GetSafeNormal(),Ydir=H.GetSafeNormal(),Forward=Axis.GetSafeNormal();
        const double Lip=FMath::Min(Radius*.24,Axis.Size()*.74);
        constexpr int32 Faces=20;
        for(int32 Side=0;Side<4;++Side)
        {
            const double T=Side>=2?1.:-1.;
            const bool End=Side==0||Side==3;
            const V Mid=C+Axis*T-Forward*(End?0.:Lip*T);
            const uint32 Hub=B.Add(Mid,Forward*T,Paint);
            // The ring helper expects packed rows. Store each return with
            // an extra centre so the preceding row offset includes that hub.
            for(int32 I=0;I<=Faces;++I)
            {
                const int32 Index=I%Faces;
                const double A=Tau*.25*(Index/5+(Index%5)*.25);
                const V D=Xdir*FMath::Cos(A)+Ydir*FMath::Sin(A);
                const V Offset=(W-Xdir*Radius)*((Index/5==0||Index/5==3)?1.:-1.)+
                    (H-Ydir*Radius)*(Index<10?1.:-1.);
                const V Normal=End?(D*.16+Forward*T).GetSafeNormal():D;
                const uint32 K=B.Add(Mid+Offset+D*(End?Radius-Lip:Radius),Normal,Paint);
                if(!I)continue;
                if(Side)B.Ring(Faces+1,K);
                if(Side==0)B.ProcIndexBuffer.Append({Hub,K-1,K});
                if(Side==3)B.ProcIndexBuffer.Append({Hub,K,K-1});
            }
        }
    }

    // Glazing uses one gradient per actual pane, rather than a tiled image
    // of a whole window bay repeated inside every small cell.
    void Pane(FBatch& B,V C,V W,V H,FColor Top,FColor Bottom)
    {
        const V Face=(W^H).GetSafeNormal();
        const uint32 K=B.Add(C-W-H,Face,Bottom);
        B.Add(C+W-H,Face,Bottom);B.Add(C+W+H,Face,Top);B.Add(C-W+H,Face,Top);
        B.Link(K,K+1,K+2,K+3);
    }

    // Open tubes meet a flange or a buried footing at either end.
    void Post(FBatch& B,V P,V Q,double Foot,double Neck,FColor Paint)
    {
        const V Axis=(Q-P).GetSafeNormal();
        const V R=(FMath::Abs(Axis.Z)<.89?Z:X)^Axis;
        const V U=R.GetSafeNormal(),W=Axis^U;
        for(int32 I=0;I<=8;++I)
        {
            const double A=Tau*(I%8)/8.;
            const V D=U*FMath::Cos(A)+W*FMath::Sin(A);
            B.Add(P+D*Foot,D,Paint);
            const uint32 K=B.Add(Q+D*Neck,D,Paint);
            if(I)B.Link(K-3,K-1,K,K-2);
        }
    }

    // Sweep a fixed profile in a plane. Reusing the outside axis keeps
    // the normals continuous through both tangencies of every bend.
    template<int32 Nodes>
    void Tube(FBatch& B,const V (&Points)[Nodes],V Outside,double Radius,FColor Paint,int32 Sides=6)
    {
        for(int32 J=0;J<Nodes;++J)
        {
            const V Tangent=(Points[J+1<Nodes?J+1:J]-Points[J?J-1:J]).GetSafeNormal();
            const V Binormal=Tangent^Outside;
            for(int32 I=0;I<=Sides;++I)
            {
                const double A=Tau*(I%Sides)/Sides;
                const V D=Outside*FMath::Cos(A)+Binormal*FMath::Sin(A);
                const uint32 K=B.Add(Points[J]+D*Radius,D,Paint);
                if(J&&I)B.Ring(Sides,K);
            }
        }
    }

    void QuayLight(FBatch& Rail,FBatch& Lens,FBatch& Halo,FBatch& Hardware,V Base,V F,V R,bool OnBank)
    {
        const V Mount=Base+Z*(OnBank?1.87:.66);
        const V Bend=Base+Z*6.05;
        Post(Rail,Base-Z*.38,Mount,.356,.309,Stone);
        Post(Rail,Mount,Mount+Z*.105,.309,.231,BlueSnow);
        Post(Rail,Mount+Z*.105,Mount+Z*.31,.231,.218,Iron);
        Post(Rail,Mount+Z*.31,Mount+Z*.424,.218,.138,Steel);
        Post(Rail,Mount+Z*.424,Bend,.138,.093,Iron);
        Post(Rail,Mount+Z*.375,Mount+Z*.437,.217,.22,Steel);
        // Bolt ring anchored to the plinth. Keep the thin lacquer bands
        // clear of the deep snow on the uphill shoulder.
        for(int32 I=0;I<5;++I)
        {
            const double Phi=Tau*I/5.;
            const V Lug=Mount+(F*FMath::Cos(Phi)+R*FMath::Sin(Phi))*.236+Z*.068;
            Drum(Hardware,Lug,F*.038,R*.038,Z*.061,Steel,6);
        }
        for(double Level:{1.23,1.44})
            Post(Rail,Mount+Z*Level,Mount+Z*(Level+.12),.144,.141,Gold);
        V Arc[8];
        Arc[0]=Bend-Z*.056;
        for(int32 I=1;I<=6;++I)
        {
            const double A=I*.318;
            Arc[I]=Bend+R*(1.17*(FMath::Cos(A)-1.))+Z*(1.12*FMath::Sin(A));
        }
        Arc[7]=Arc[6]-R*.333-Z*.124;
        Tube(Rail,Arc,F,.095,Steel,10);
        const V Stem=Arc[7]+R*.10;
        Post(Rail,Stem+Z*.09,Stem-Z*.16,.109,.195,Gold);
        const V Tip=Stem-Z*.268;
        const V Side=Z^R;
        const uint32 Pole=Lens.Add(Tip-Z*.205,-Z,Hot);
        constexpr int32 Faces=10;
        for(int32 J=0;J<4;++J)for(int32 I=0;I<=Faces;++I)
        {
            const double A=Tau*(I%Faces)/Faces;
            const V Radial=R*(.755*FMath::Cos(A))+Side*(.383*FMath::Sin(A));
            constexpr double W[]={1.,1.02,.76,.19},H[]={-.059,.018,.173,.244};
            const V Point=Tip+Radial*W[J]+Z*H[J];
            const V ShellNormal=(Radial+Z*(.024+.16*J)).GetSafeNormal();
            const uint32 K=Rail.Add(Point,ShellNormal,J==0?Gold:J==1?Iron:J==2?Steel:BlueSnow);
            if(J&&I)Rail.Ring(Faces,K);
            if(!J)
            {
                const uint32 L=Lens.Add(Point,-Z,Hot);
                if(I)Lens.ProcIndexBuffer.Append({Pole,L-1,L});
            }
        }
        Hardware.Face(Mount+Z*.216-R*.237,F*.083,Z*.061,Stone);
        Flare(Halo,Tip-Z*.126,F,1.56,.53);
        Flare(Halo,Tip-Z*.126,R,1.36,.41);
    }

    void Chevron(FBatch& Rail,FBatch& Reflect,FBatch& Hardware,V Centre,V F,V R)
    {
        const V Root=Centre+F*.148;
        for(double Side:{-.765,.765})
        {
            const V K=Root+R*Side;
            const V Cast=K+F*.234-Z*1.7;
            Casting(Rail,Cast-Z*.077,R*.233,F*.236,Z*.163,.056,Stone);
            Casting(Rail,Cast+Z*.064,R*.182,F*.184,Z*.041,.031,Iron);
            V Gooseneck[]={Cast+Z*.063,Cast+Z*.361,Cast+Z*.588-F*.033,
                Cast+Z*.786-F*.132,Cast+Z*.912-F*.234,K+Z*.43};
            Tube(Rail,Gooseneck,R,.078,Steel,8);
            Post(Rail,Cast+Z*.36,Cast+Z*.493,.088,.088,Gold);
            Post(Rail,Cast+Z*.052,Cast+Z*.303,.126,.096,Iron);
        }
        Casting(Rail,Centre,R*1.22,Z*.708,F*.113,.22,Steel);
        Casting(Rail,Centre-F*.101,R*1.146,Z*.636,F*.023,.154,Dark);
        for(double D:{-.49,.49})for(double Side:{-1.,1.})
        {
            const V U=Centre+R*D-F*.134,V2=U+R*.324+Z*(Side*.474);
            Reflect.Quad(U-R*.32,V2-R*.32,V2,U,Honey);
            Drum(Hardware,Centre+R*(D*2.04)-F*.125+Z*(Side*.453),R*.044,Z*.044,-F*.037,Stone,8);
        }
        Rail.Box(Centre+Z*.709,F*.088,R*1.031,Z*.034,Snow);
        Drum(Rail,Centre+Z*.716,F*.281,R*.281,Z*.094,Iron,12);
        Drum(Rail,Centre+Z*.807,F*.226,R*.226,Z*.027,Steel,12);
        Drum(Reflect,Centre+Z*.832,F*.197,R*.197,Z*.207,Honey,12);
        Post(Reflect,Centre+Z*1.038,Centre+Z*1.118,.197,.144,Honey);
        Drum(Reflect,Centre+Z*1.118,F*.144,R*.144,Z*.015,Honey,12);
        for(int K=0;K<6;++K)
        {
            const double Phi=Tau*K/6.;
            const V Lug=Centre+(F*FMath::Cos(Phi)+R*FMath::Sin(Phi))*.201;
            Post(Hardware,Lug+Z*.83,Lug+Z*1.055,.009,.009,Steel);
        }
    }

    // Rounded bedrock and drifted snow share one lip. The toe stays
    // directly below the exposed shoulder so it cannot cantilever into air.
    void Outcrop(FBatch& Rock,FBatch& Cap,V Centre,V Along,double Width,double Depth,
                 double Height,double Seed,bool Frozen)
    {
        const V Cross=Z^Along;
        const double Lean=.12*FMath::Sin(Seed*.74);
        const FColor Foot=Frozen?Dye(0x5084a2):Dye(0x596378);
        const FColor Lip=Frozen?Dye(0x9cd2e6):Dye(0x929eae);
        // Long, low shelves near the lens. Fewer vertices on gravel
        // and the small floes at the far side of the channel.
        const int32 Faces=Width<1.6?7:Width>10.?10:14;
        constexpr double Span[]={1.04,1.03,.96,.80,.71,.57,.32};
        constexpr double Rise[]={-1.6,-.19,.25,.58,.735,.865,.957};
        constexpr double Slope[]={.03,.10,.26,.67,1.,1.62,3.8};
        const V Top=Centre+Z*Height+Along*(Lean*Width);
        const double Incline=.085*FMath::Cos(Seed*.37);
        // Duplicate the rim where the material changes, preserving the
        // vertex order even when both layers use the same section.
        const uint32 Apex=Cap.Add(Top,Z,Snow);
        for(int32 Row=0;Row<7;++Row)
        {
            V Points[17],Normals[17];
            for(int32 I=0;I<=Faces;++I)
            {
                const double A=Tau*(I%Faces)/Faces;
                const double U=FMath::Cos(A),B=FMath::Sin(A);
                const double Ridge=.102*FMath::Sin(3.*A+Seed)+.061*FMath::Cos(4.*A-Seed);
                const double Scale=Span[Row]*(1.+Ridge*Span[Row]);
                const V Dir=(Along*(U*Depth)+Cross*(B*Width)).GetSafeNormal();
                const double Toe=Row==0?-FMath::Max(Height*1.95,Depth*2.15):Height*Rise[Row];
                Points[I]=Centre+Along*(Width*(Scale*U+Lean*FMath::Max(0.,Rise[Row])))+
                    Cross*(Depth*Scale*B)+Z*(Toe+Height*Span[Row]*(Incline*U+.059*B+.39*Ridge));
                Normals[I]=(Dir+Z*Slope[Row]).GetSafeNormal();
                if(Row<=3)
                {
                    const FColor Tone=Mix(Foot,Lip,.206*Row+.092*U+.09*FMath::Sin(A*3.+Seed));
                    const uint32 K=Rock.Add(Points[I],Normals[I],Tone);
                    if(Row&&I)Rock.Ring(Faces,K);
                }
            }
            if(Row<3)continue;
            for(int32 I=0;I<=Faces;++I)
            {
                const uint32 K=Cap.Add(Points[I],Normals[I],Mix(BlueSnow,Snow,.12+.31*(Row-3)));
                if(Row>3&&I)Cap.Ring(Faces,K);
                if(Row==6&&I)Cap.ProcIndexBuffer.Append({Apex,K,K-1});
            }
        }
    }

    // Shared, batched trees. A forest section has an opaque wood/snow mesh
    // and a cutout mesh for needle sprays. All distances are in metres.
    struct FStand : FBatch
    {
        FCRNorwaySpruce* Forest;
        explicit FStand(FCRNorwaySpruce* In=nullptr):Forest(In){}
        FBatch Wood;
        void SubmitTo(FSite& S,float Range,bool Shade=false)
        {
            S.Submit(Wood,TEXT("CircuitTimber"),0,Range,Shade);
            S.Submit(*this,TEXT("PolarNeedles"),0,Range,Shade);
        }
    };
    void Limb(FBatch& B,V A,V C,double R0,double R1,FColor Tint,int32 SliceIndex)
    {
        const V Axis=(C-A).GetSafeNormal(1.e-9,Z);
        const V U=((FMath::Abs(Axis.Z)<.87?Z:X)^Axis).GetSafeNormal(),W=Axis^U;
        const uint32 Start=B.ProcVertexBuffer.Num();
        for(int32 I=0;I<SliceIndex;++I){
            const double T=Tau*I/SliceIndex;
            const V D=U*FMath::Cos(T)+W*FMath::Sin(T);
            B.Add(A+D*R0,D,Tint);B.Add(C+D*R1,D,Tint);
        }
        for(int32 I=0;I<SliceIndex;++I){
            const uint32 K=Start+2*I,L=Start+2*((I+1)%SliceIndex);
            B.Link(K,L,L+1,K+1);
        }
    }

    // Only the background uses complete crown silhouettes. Three folded
    // radial slices, asymmetric UVs and a shaded core give depth in parallax.
    void SkylineTree(FStand& B,V P,double H,double Seed,double Width)
    {
        const V Wind=V(FMath::Cos(Seed),FMath::Sin(Seed),0.)*(H*(.034+.029*FMath::Sin(Seed*5.)));
        Width*=.97+.16*FMath::Cos(Seed*3.11);
        const int32 Pattern=FMath::FloorToInt32(FMath::Abs(Seed*7.153))%4;
        for(int32 Plane=0;Plane<3;++Plane)
        {
            const double Az=Seed+Plane*(Tau/6.)+.048*FMath::Cos(Seed*7.+Plane);
            const V D(FMath::Cos(Az),FMath::Sin(Az),0.),W=Z^D;
            const double Stretch=H*(1.+.041*FMath::Cos(Az*5.13));
            const FColor Ink=Mix(Dye(0x82a6bc),Dye(0xcbe0e7),.51+.44*FMath::Cos(Seed*5.42+Plane));
            const int32 Art=(Pattern+Plane)%4;
            for(int32 I=-1;I<=1;++I){
                const V Base=P+D*(Width*I*(1.+.096*I*FMath::Sin(Az*3.2)))+W*(.041*H*I*I);
                const V Nrm=(Z*.83+D*(I*.74)+W*.34).GetSafeNormal();
                const double U=(Art+.50+I*.484)*.25;
                B.Add(Base,Nrm,Ink,U,.494);
                const uint32 K=B.Add(Base+Z*Stretch+Wind,Nrm,Ink,U,.004);
                if(I>-1)B.Link(K-3,K-1,K,K-2);
            }
        }
    }
    void Conifer(FStand& B,V P,double H,double Seed,bool Foreground=false,bool Mature=false)
    {
        // Choose detail from the closest reachable point of the circuit.
        // Grounded trees at the western bend must never use the skyline mesh.
        const double Reach=H*(Mature? .409 : .291+.045*FMath::Cos(Seed*3.71));
        // The entire route fits in a 244 m disc. Skip the nearest-station
        // search when this conservative radial bound resolves the LOD.
        if(!Foreground&&P.SizeSquared2D()>FMath::Square(244.+FMath::Max(310.,4.9*H))){
            SkylineTree(B,P,H,Seed,Reach*1.11);
            return;
        }
        double Lateral=0.;
        const double Station=Project(P*100.,Lateral);
        const double Range=FVector::Dist2D(CRPolarPort::Point(Station)*.01,P);
        if(B.Forest&&B.Forest->Plant(P*100.,H*100.,Seed,Range*100.))return;
        const double Angular=Range/H;
        if(!Foreground&&Range>83.&&Angular>4.9){
            SkylineTree(B,P,H,Seed,Reach*1.11);
            return;
        }
        const bool Hero=(Foreground&&Range<61.)||(Range<36.&&Angular<7.)||(Range<56.&&Angular<3.76);
        const bool Medium=Hero||Range<54.||Angular<4.75;
        // Upper shade inside each cluster is carried by a small, bent core,
        // keeping a full canopy when a distant fan is seen edge on.
        if(!Hero)SkylineTree(B,P+Z*(H*.041),H*.927,Seed+.341,Reach*.902);
        const double A=Seed*4.78;
        const V Wind=Mature?V(-.6,.8,0.):V(FMath::Cos(A),FMath::Sin(A),0.),Side=Z^Wind;
        auto Spine=[&](double T)
        {
            if(Mature)return P+H*(Z*T+Wind*(.107*T+.043*FMath::Sin(8.6*T)-.024*FMath::Sin(14.1*T))+Side*(.023*FMath::Sin(T*9.)));
            return P+H*(Z*T+Wind*(.056*T+.031*FMath::Sin(5.42*T+.17))+
                       Side*(.020*FMath::Sin(7.7*T)*FMath::Cos(Seed)));
        };
        auto& Wood=B.Wood;
        const FColor Bark=Mix(Dye(0x503839),Dye(0x886345),.52+.46*FMath::Cos(A));
        const int32 Sections=Hero?7:Medium?4:2;
        if(Mature)
        {
            // A twisted, fluted trunk shaped by the prevailing wind. Keep the
            // knots on the centre spline used to attach each living bough.
            for(int I=0;I<=32;++I)
            {
                const double T=I==0?-.12:(I-1)/31.;
                const V Axis=(Spine(T+.003)-Spine(T-.003)).GetSafeNormal();
                const V Cross=(Axis^Wind).GetSafeNormal(),Across=Cross^Axis;
                for(int Q=0;Q<=18;++Q){
                    const double Theta=Tau*Q/18.+T*3.1+.23*FMath::Sin(T*14.);
                    const double Flute=FMath::Cos(Tau*Q/3.+T*5.7);
                    const V Radial=Across*FMath::Cos(Theta)+Cross*FMath::Sin(Theta);
                    const double Radius=(.003+.031*(1.-T)+.023*FMath::Square(FMath::Max(0.,1.-6.7*T)))*H;
                    const FColor Col=Mix(Dye(0x392524),Dye(0xa2704c),.46+.33*Flute+.15*FMath::Sin(Theta*4.+I*.55));
                    const uint32 Id=Wood.Add(Spine(T)+Radial*(Radius*(1.+Flute*.14)),(Radial+Z*.13).GetSafeNormal(),Col,Q/6.,T*5.);
                    if(I&&Q)Wood.Ring(18,Id,true);
                }
            }
            for(int I=0;I<8;++I){
                const V Ray=Wind*FMath::Cos(I*2.39)+Side*FMath::Sin(I*2.39);
                const V Knee=P+(Ray*.062+Z*.041+Side*(.014*FMath::Sin(I*4.)))*H;
                const V Toe=P+Ray*(.113*H)-Z*(.01*H);
                Limb(Wood,Spine(.102),Knee,.021*H,.015*H,Bark,7);
                Limb(Wood,Knee,Toe,.015*H,.008*H,Bark,6);
                Limb(Wood,Toe,Toe+(Ray*.058-Z*.077)*H,.008*H,.001*H,Bark,4);
                const double T=.178+.031*I;
                const V Knot=Spine(T),Stub=Knot+(Ray*(I%3==0?.104:.056)+Z*.025)*H;
                Limb(Wood,Knot,Stub,H*.012,H*.005,Bark,6);
                if(I%3==0){
                    Limb(Wood,Stub,Stub+(Ray*.054-Z*.033)*H,H*.005,H*.0015,Bark,5);
                    Limb(Wood,Stub,Stub+(Ray*.022+Z*.029)*H,H*.004,H*.001,Bark,4);
                }
            }
        }
        else for(int32 I=0;I<Sections;++I)
        {
            const double U=double(I)/Sections;
            const double T0=I==0?-.172:U-.015,T1=(I+1.)/Sections;
            const double R0=I==0?.031:.022*(1.-U)+.0023;
            Limb(Wood,Spine(T0),Spine(T1),H*R0,H*(.022*(1.-T1)+.0023),Bark,Hero?6:Medium?4:3);
        }
        if(Hero&&!Mature)for(int32 I=0;I<4;++I)
        {
            const double Az=A+I*1.573;
            const V R(FMath::Cos(Az),FMath::Sin(Az),0.);
            const V PointA=Spine(.152),Heel=Spine(.081)+(Z*(.014*FMath::Sin(2.42*Az))+R*.041)*H;
            Limb(Wood,PointA,Heel,H*.012,H*.014,Bark,4);
            Limb(Wood,Heel,P+(R*.091-Z*.116)*H,H*.015,H*.004,Bark,4);
        }
        const int32 Levels=Mature?5:Hero?7:Medium?6:5;
        const double Hem=Mature?.374:.313+.049*FMath::Cos(Seed*2.7);
        const double Load=.5+.5*FMath::Cos(Seed*2.34);
        for(int32 J=0;J<Levels;++J)
        {
            const double T=J/double(Levels-1);
            const double Yaw=Seed+J*2.411+.51*FMath::Sin(A+J*2.19);
            const double AtHeight=FMath::Lerp(Hem,.958,T)+.014*FMath::Cos(Seed*4.+J*1.24);
            const int32 Forks=(Hero?6:Medium?5:4)-(J+2>=Levels?1:0);
            for(int32 K=0;K<Forks;++K)
            {
                const double Phase=Seed+J*6.79+K*4.361;
                const double Az=Yaw+K*Tau/Forks+.197*FMath::Sin(Phase*7.47);
                const V D(FMath::Cos(Az),FMath::Sin(Az),0.),W=Z^D;
                const double Form=.5+.5*FMath::Sin(Phase*1.78);
                if(Mature&&J==0&&K%3==1)continue;
                const double Splay=Reach*(Mature?(.97+.21*FMath::Cos(Phase)+.19*(Wind|D)):1.)*(1.-.746*FMath::Pow(T,1.54))*(.86+.265*Form);
                const double Hinge=AtHeight+.024*FMath::Sin(Phase*5.61);
                const V Joint=Spine(Hinge);
                const double Drop=.12+.193*FMath::Sin(.67+Form*2.14)-.187*T;
                const double Sweep=.259*FMath::Cos(Phase*3.37);
                auto Axis=[&](double U)
                {
                    return Joint+Splay*(D*U+W*(Sweep*U*U)+Z*(.108*FMath::Sin(PI*U)-Drop*U*U));
                };
                if(Hero&&J<Levels-2){
                    const V Knee=Axis(.49);
                    Limb(Wood,Joint,Knee,H*(.010-.005*T),.006*H,Bark,4);
                    Limb(Wood,Knee,Axis(.83),.006*H,H*.0015,Bark,3);
                }
                // The first half crosses the limb. Two outer sprays curl away
                // from the branch axis and droop with the snow load.
                const int32 Art=(K+J*3+FMath::FloorToInt32(FMath::Abs(Seed)*13.2))%4;
                const double AtlasLeft=(Art%2)*.5,AtlasTop=.50+(Art/2)*.25;
                const FColor Tone=Mix(Dye(0xa6c1d3),Dye(0xfafafa),.16+.42*T+.33*Load+.14*Form);
                const int Cuts=Mature?8:Hero?4:2;
                for(int SliceIndex=0;SliceIndex<=Cuts;++SliceIndex)
                {
                    const double U=double(SliceIndex)/Cuts;
                    const V Core=Axis(U);
                    const double Depth=FMath::Min(.62*Splay+.041*H,.208*H)*(Mature?.78:1.);
                    const double Edge=(.15+.81*FMath::Sin(PI*U))*Splay;
                    const double Curl=.19*FMath::Sin(Phase+1.57*U);
                    const double S=AtlasLeft+.008+.486*U;
                    const V Norm=(D*.47+Z*.85+W*Curl).GetSafeNormal();
                    B.Add(Core+Z*(Depth*.32)+W*(Edge*Curl),Norm,Tone,S,AtlasTop+.0025);
                    const uint32 Id=B.Add(Core-Z*(Depth*.673)-W*(Edge*Curl*.64),(D+Z*.26-W*Curl).GetSafeNormal(),Tone,S,AtlasTop+.2475);
                    if(SliceIndex)B.Link(Id-3,Id-1,Id,Id-2);
                }
                if(Hero||(Medium&&J<Levels-2&&Form>.52)){
                    // Crosswise, bent blades give the branch a visible underside
                    // from the low chase camera and at grazing angles.
                    for(double Hand:{-1.,1.}){
                        const V Root=Axis(.16);
                        const V Wing=Axis(.61)+W*(Hand*Splay*.377);
                        const V Tip=Axis(.93)+W*(Hand*Splay*.219)-Z*(Splay*.188);
                        for(int I=0;I<3;++I){
                            const V C=I==0?Root:I==1?Wing:Tip;
                            const double S=AtlasLeft+.008+I*.241;
                            const V Norm=(Z*.53+D*.61+W*(Hand*.78)).GetSafeNormal();
                            B.Add(C+Z*(.118*Splay)-W*(Hand*Splay*.094),Norm,Tone,S,AtlasTop+.002);
                            const uint32 Id=B.Add(C-Z*(.327*Splay)+W*(Hand*Splay*.108),Norm,Tone,S,AtlasTop+.2475);
                            if(I)B.Link(Id-3,Id-1,Id,Id-2);
                        }
                    }
                }
                if(Hero&&J<Levels-1&&(Form>.34||K%2==0)){
                    // A convex ridge of settled powder above the dark sprays.
                    // Sections close to the tip narrow and sag asymmetrically.
                    const int Ribs=Mature?12:4;
                    for(int I=0;I<=Ribs;++I){
                        const double U=.046+.844*I/Ribs;
                        const double Bulge=(I==0?.28:I==Ribs?.18:1.)*(.83+.18*FMath::Sin(Phase+I*2.18));
                        const V C=Axis(U)+Z*(Splay*(.074+.028*Load));
                        for(int M=-2;M<=2;++M){
                            const double Angle=.939*M+(Mature?.17*FMath::Sin(Phase+U*7.):0.);
                            const double Width=Splay*(.193+.105*Load)*Bulge;
                            V Surface=C+W*(Width*FMath::Sin(Angle))+Z*(Width*(.57*FMath::Cos(Angle)-.26));
                            const V Nrm=(W*FMath::Sin(Angle)+Z*FMath::Cos(Angle)+D*(4.*I/Ribs-2)*.28).GetSafeNormal();
                            const FColor SnowTint=Mix(BlueSnow,Snow,.59+.38*FMath::Cos(Angle));
                            const uint32 Id=Wood.Add(Surface,Nrm,SnowTint);
                            if(I&&M>-2)Wood.Ring(4,Id);
                        }
                    }
                }
            }
        }
    }
    void Veteran(FStand& B,V P,double H,double Seed){Conifer(B,P,H,Seed,true,true);}
    void Spruce(FStand& B,V P,double H,double Seed){Conifer(B,P,H,Seed,true);}
    void Timber(FStand& B,V P,double H,double Seed){Conifer(B,P,H,Seed);}
    void ForestPine(FStand& B,V P,double H,double Seed){Conifer(B,P,H,Seed);}
    // One continuous landform, specified by slope coordinates. All eight
    // chunks share boundary samples and the same derivatives at the joins.
    constexpr int32 HillSpan=64,HillRows=16;
    V HillPoint(int32 Column,int32 Row)
    {
        const double A=Tau*((Column+8*HillSpan)%(8*HillSpan))/(8*HillSpan);
        const double T=Row/double(HillRows);
        const double Fold=A+.025*FMath::Cos(8.*A+T*3.5)+.013*FMath::Sin(A*21.+T*1.6);
        const double Inlet=6.4*FMath::Cos(9.*A-.96)+4.8*FMath::Sin(19.*A)+1.97*FMath::Cos(39.*A);
        const double Radius=269.+T*136.+FMath::Max(-.9,Inlet)*(1.-T);
        const double Ridge=37.+11.25*FMath::Cos(7.*Fold)+9.*FMath::Sin(17.*Fold+.64)
            +4.82*FMath::Cos(31.*Fold+T*2.4)+2.36*FMath::Sin(77.*Fold);
        const double Shoulder=.514+.083*FMath::Sin(11.*A)+.053*FMath::Cos(24.*A);
        const double Rise=Smooth(-.035,Shoulder,T)*(1.-Smooth(Shoulder,.996,T));
        const double Bank=Smooth(-.03,.236,T)*(1.-Smooth(.839,.995,T));
        const double Drift=2.7*FMath::Sin(32.*A+T*9.1)+1.65*FMath::Cos(61.*A-T*17.)+
            .964*FMath::Sin(122.*A+T*10.)+.613*FMath::Cos(178.*A-T*6.);
        const double Pass=Smooth(.951,.996,FMath::Cos(A+2.063));
        const double Elevation=-6.1+(Rise*Ridge+Bank*(13.+Drift))*(1.-.55*Pass);
        return V(FMath::Cos(A)*Radius,FMath::Sin(A)*Radius,Elevation);
    }

    double Clearings(double A,double T)
    {
        const double Valley=A+.069*FMath::Sin(T*5.7+6.*A);
        const double Groves=.247*FMath::Sin(21.*Valley+.7)+.143*FMath::Cos(A*49.+T*6.1)+
            .107*FMath::Sin(97.*A-T*12.23)+.091*FMath::Sin(31.*A+T*29.);
        const double Edge=(1.-Smooth(.51,.81,T+.067*FMath::Sin(19.*A)))*Smooth(.058,.222,T);
        return Sat((.67+Groves)*Edge);
    }

    void Foothills(FBatch& Snowfield,FStand& Firs,int32 Part)
    {
        // Use the actual triangulated snow surface for each trunk. The
        // forest has its own seed and does not alter any course random calls.
        FRandomStream LocalStream(167602+Part*5101);
        V Surface[HillSpan+3][HillRows+3];
        for(int32 I=-1;I<=HillSpan+1;++I)for(int32 J=-1;J<=HillRows+1;++J)
            Surface[I+1][J+1]=HillPoint(Part*HillSpan+I,J);
        for(int32 I=0;I<=HillSpan;++I)
        {
            const double Angle=Tau*(Part*HillSpan+I)/(8*HillSpan);
            for(int32 J=0;J<=HillRows;++J)
            {
                const double T=double(J)/HillRows;
                const V P=Surface[I+1][J+1];
                const V Along=Surface[I+2][J+1]-Surface[I][J+1];
                const V Out=Surface[I+1][J+2]-Surface[I+1][J];
                const V Normal=(Out^Along).GetSafeNormal(1.e-8,Z);
                const double Density=Clearings(Angle,T);
                const FColor SnowTint=Mix(Dye(0x577698),Dye(0xdfebfa),.19+.83*Normal.Z+.21*Normal.Y);
                const FColor Ink=Mix(SnowTint,Dye(0x284959),.79*Density);
                const uint32 K=Snowfield.Add(P,Normal,Ink);
                if(I&&J)Snowfield.Ring(HillRows,K);
                if(!I||!J)continue;
                const double U=LocalStream.FRandRange(.064f,.936f),W=LocalStream.FRandRange(.083f,.917f);
                const double Strength=Clearings(Angle-(1.-U)*Tau/(8*HillSpan),T-(1.-W)/HillRows);
                if(LocalStream.FRand()>.9*Strength)continue;
                const V Root=Surface[I][J]*(1.-FMath::Max(U,W))+P*FMath::Min(U,W)+
                    (U>W?Surface[I+1][J]:Surface[I][J+1])*FMath::Abs(U-W);
                if(Root.Z<1.6||Normal.Z<.48)continue;
                const double H=(8.46+10.06*Strength)*LocalStream.FRandRange(.63f,1.29f);
                const double Seed=LocalStream.FRandRange(.0f,31.72f);
                // Hide roots on exposed rock faces, without burying the
                // lower boughs of the scan on nearly level snow.
                const V Ground=Root-Z*((.063+.22*(1.-Normal.Z))*H);
                if(Seed<.31&&J<6&&Root.Size2D()<303.)Spruce(Firs,Ground,H,Seed+I);
                else if(Seed<1.6)ForestPine(Firs,Ground,H,Seed+J);
                else Timber(Firs,Ground,H,Seed);
            }
        }
    }

    // Jointed rock spurs share a broken crown. The radial section is
    // deliberately asymmetric: steep shaded clefts alternate with broad
    // slanting faces, a short snow bench and a tapered scree apron.
    void SpurWall(FBatch& Rock,FBatch& Cap,V P,V Out,double Width,double Height,double Seed)
    {
        const V Along=Z^Out;
        constexpr double Run[]={1.51,1.19,1.024,.877,.691,.59,.54,.35,.095};
        constexpr double Rise[]={-.68,.025,.327,.393,.785,.842,.926,.992,1.019};
        constexpr double Span[]={1.728,1.52,1.18,1.15,.84,.82,.696,.532,.286};
        constexpr int32 Faces=12;
        const double Depth=Width*.77+Height*.081;
        V Rim[9][Faces+1];
        for(int32 I=0;I<=Faces;++I)
        {
            const double A=Tau*(I%Faces)/Faces;
            const double B=FMath::Cos(A),W=FMath::Sin(A);
            const double Joint=.23*FMath::Sin(5.*A+Seed)+.083*FMath::Sin(A*3.+4.*Seed);
            const double Tilt=.193*FMath::Cos(Seed)*B+.13*FMath::Sin(5.*Seed)*W;
            const double Fracture=.068*FMath::Cos(A*3.+Seed*6.82)+.036*FMath::Sin(A*5.-Seed*.86);
            for(int32 J=0;J<9;++J)
            {
                const double Lift=Rise[J];
                const double Lip=1.+Joint*(J>=6?.62:1.);
                Rim[J][I]=P+Out*(Depth*(Run[J]*(1.+W*.79)*Lip-.12*Lift))
                        +Along*(Width*(B*Span[J]*Lip+.29*Lift*FMath::Sin(Seed)))
                        +Z*(Height*(Lift+Tilt*Span[J]+.064*Joint+Fracture*(J<8?1.:.41)));
            }
        }
        for(int32 I=0;I<Faces;++I)
        {
            for(int32 J=0;J<8;++J)
            {
                FBatch& FaceBatch=J>=5?Cap:Rock;
                const V A=Rim[J][I],B=Rim[J][I+1],C=Rim[J+1][I+1],D=Rim[J+1][I];
                const V Normal=((D-A)^(B-A)).GetSafeNormal(1.e-8,Z);
                const double Drift=.53+.32*FMath::Sin(Seed+I*3.71)+.11*Normal.Y;
                const FColor Ink=J>=5?Mix(BlueSnow,Snow,.12+.38*(J-5)+.22*Drift):
                    J==2?Mix(Slate,BlueSnow,Drift):Mix(Dye(0x28394d),Dye(0x73839a),Drift);
                FaceBatch.Quad(A,D,C,B,Ink);
            }
            const uint32 Tip=Cap.Add(P+Z*(Height*1.044)+Along*(Width*.29*FMath::Sin(Seed)),Z,Snow);
            Cap.Add(Rim[8][I],Z,Snow);Cap.Add(Rim[8][I+1],Z,Snow);
            Cap.ProcIndexBuffer.Append({Tip,Tip+1,Tip+2});
        }
    }

    // Fractured blue shelves outside the ice route, sunk well below the
    // water. Place the outer face on the right, with a much smaller return
    // frozen directly against the vertical retaining wall on the left.
    void GlacierLip(FBatch& Ice,V Base,V F,V R,double Run,double Depth,double Height,double Seed)
    {
        constexpr double Rise[]={-.95,.45,.745,.87,.94,1.,1.11};
        constexpr double Offset[]={.81,.94,1.,.98,.93,.792,-.16};
        constexpr int32 Panels=16;
        const FColor Tint[]={Dye(0x10516e),Dye(0x237c9e),Dye(0x62bed8),Dye(0x91d9ee),
                             Dye(0xbde9f9),Snow,BlueSnow};
        for(int32 J=0;J<7;++J)for(int32 I=0;I<=Panels;++I)
        {
            const double U=I/double(Panels),Fold=FMath::Cos(Seed+I*1.425);
            const double Edge=.33+.67*FMath::Sin(UE_DOUBLE_PI*U);
            const double Wall=(.88+.071*Fold+.049*FMath::Sin(Seed+4.23*I))*Edge;
            const double Lift=.92+.10*FMath::Cos(Seed+I*.44)+.063*Fold;
            const V P=Base+F*((2.*U-1.)*Run)+R*(Depth*Wall*Offset[J])+Z*(Height*Lift*Rise[J]*Edge);
            const V FaceDir=(R+F*(.27*Fold)+Z*(J<3?.05:J==3?.56:J==4?1.62:5.)).GetSafeNormal();
            const uint32 K=Ice.Add(P,FaceDir,Mix(Tint[J],BlueSnow,.086+.071*Fold));
            if(I&&J)Ice.Ring(Panels,K,((F^Z)|R)<0.);
        }
    }

    // A band of eroded sea stacks at the foot of the distant ridgeline.
    // Even the largest landform stays outside the 242 metre road envelope.
    void Inlets(FBatch& Granite,FBatch& Snowline,int32 Part)
    {
        for(int32 I=0;I<24;++I)
        {
            const double A=Tau*(Part*24+I)/192.;
            const double Spur=.53*FMath::Cos(9.*A+1.)+.32*FMath::Sin(21.*A)+.19*FMath::Cos(41.*A);
            if(Spur<-.27)continue;
            const V Radial(FMath::Cos(A),FMath::Sin(A),0.);
            const double W=.5+.5*FMath::Cos(119.*A);
            const double Reach=302.-11.*Spur+4.*FMath::Cos(17.*A);
            Outcrop(Granite,Snowline,Radial*Reach,Z^Radial,12.+5.*W,8.+5.*W,
                    5.+11.*Spur+4.*W,A*67.,false);
            if(W>.28)
                Outcrop(Snowline,Snowline,Radial*(Reach-13.)+(Z^Radial)*4.,Z^Radial,
                        9.+W*3.,4.5,2.+5.*W,A*35.,true);
        }
    }
    #include "CRPolarCopse.inl"
}
