// Two exposed sedimentary cuts on the lower channel. Geometry in metres.
// The western point stands behind both branches of the viaduct. The south
// point is lower so the island forest remains visible above the far rim.
namespace RiverBankArt
{
    // A clump has a common root, swept blades and a few seed heads.
    // These are actual curved faces. They share the timber render section.
    void Sedge(FBatch& B,V P,V Along,V Out,double Size,double Phase)
    {
        const FColor Gold=Mix(Dye(0xbdaa58),Dye(0x91aa52),.55+.45*FMath::Cos(Phase));
        for(int I=0;I<6;++I)
        {
            const double A=Phase+I*2.39;
            const V D=Along*FMath::Cos(A)+Out*FMath::Sin(A);
            const V Width=(Z^D)*(.093*Size);
            const V Root=P+D*(Size*.14)-Z*(Size*.155);
            const V Mid=P+(Z*.44+D*.38+Along*.085)*Size;
            const V Tip=P+(Z*(.665+.237*FMath::Sin(2.5*A))+D*.67+Along*.22)*Size;
            const V Nrm=(Z+D).GetSafeNormal();
            const uint32 K=B.Add(Root-Width,Nrm,Dye(0x44503a));
            B.Add(Root+Width,Nrm,Dye(0x535437));
            B.Add(Mid+Width*.82,Nrm,Gold);
            B.Add(Mid-Width*.82,Nrm,Gold);
            B.Add(Tip,Z,I==0&&FMath::Cos(Phase)>.42?Dye(0xf47133):Dye(0xe4c56f));
            B.Link(K,K+1,K+2,K+3);
            B.ProcIndexBuffer.Append({K+2,K+3,K+4});
        }
    }

    // A continuous bank profile carries deep fractures along strike.
    struct FCut
    {
        bool West;
        double Start,End;
        double T(double U)const{return FMath::Lerp(Start,End,U);}
        double Exposure(double U)const
        {
            return Smooth(.0,.188,U)*(1.-Smooth(.802,1.,U));
        }
        double Spur(double U)const
        {
            const double Phase=West?2.45:.73;
            return .5+.27*FMath::Sin(12.*U+Phase)+.18*FMath::Cos(21.*U+2.*Phase)+.05*FMath::Sin(U*46.);
        }
        double Margin(double U)const
        {
            return (West?73.5:50.5)-8.8*Spur(U)+9.5*(1.-Exposure(U));
        }
        double Level(double U)const
        {
            // Profile is buried in the existing riverbed at both ends.
            const double Run=West?45.5:19.1;
            const double Dip=.87+.26*U+.113*FMath::Sin(9.*U+.4)+.04*FMath::Cos(U*23.);
            return (Run*Dip+1.6*FMath::Sin(31.*U))*Exposure(U)-3.4*(1.-Exposure(U));
        }
        V PointAt(double U,double Across,double Height)const
        {
            const V P=At(T(U),(West?-1.:1.)*Across);
            return V(P.X,P.Y,Height);
        }
        V Edge(double U,int J)const
        {
            const double H=Level(U),F=Exposure(U);
            const double Lean=.085*J;
            const double Wave=FMath::Cos(21.*U+Lean)+.41*FMath::Sin(54.*U+Lean*.4);
            const double Bed=FMath::Sin(13.*U+Lean)*.06+Wave*.026;
            const double Splinter=FMath::Sin(117.*U+Lean)+.39*FMath::Cos(228.*U-Lean);
            const double Fault=FMath::Square(Sat(.58+.62*FMath::Sin(U*56.+Wave*.87+.064*J)));
            // A submerged apron, two major ledges with a deep recess in
            // between, a soft grassy shoulder and a falling wooded backslope.
            constexpr double Heights[]={0.,.066,.18,.263,.298,.36,.404,.43,.478,.543,.594,.631,
                                        .667,.709,.799,.942,.982,1.,1.029,1.051,.925,.562,0.};
            constexpr double Depths[]={-1.6,-.6,.12,1.14,1.0,1.52,2.1,2.67,3.98,5.1,5.16,
                                      6.37,8.35,7.27,7.97,8.52,8.07,8.65,11.44,15.1,21.8,28.67,35.6};
            const double Scale=West?1.37:1.;
            const double Fraction=Heights[J];
            // Interrupted bedding along a meandering fault. Its displacement
            // decays to zero at the channel floor and behind the treeline.
            const double Zone=F*Smooth(1.,5.,J)*(1.-Smooth(17.,21.,J));
            const double Break=Smooth(-.33,.68,FMath::Sin(17.2*U+Wave*.55+(West?1.32:0.))
                                               +.41*FMath::Cos(42.*U-.78));
            const double DipAxis=FMath::Cos(11.57*U+1.91)+.41*FMath::Sin(27.5*U+.4);
            const double Fold=FMath::Sin(23.4*U+1.38+1.71*Fraction);
            const double PlaneSlip=Zone*(.83*DipAxis-.46*Fold+.22*Splinter);
            const double Rib=Smooth(.09,.79,FMath::Cos(44.*U+1.75*Fraction-.56*Wave));
            // Adjacent beds coalesce on the leeward side and expose
            // flat shelves only at the fractured backs of the buttresses.
            const double FaceBlend=Smooth(.1,.78,Break)*Smooth(5.,9.,J)*(1.-Smooth(12.,17.,J));
            const double Retreat=FMath::Lerp(Depths[J],2.08+(Fraction-.403)*11.8,FaceBlend);
            const double Offset=Margin(U)+Scale*(Retreat+Wave*.83+.42*Splinter+Fault*2.69
                +Zone*(1.71*Fold-1.42*Rib+1.18*Break*DipAxis));
            const double Rise=J==0||J==22?-6.5:H*Fraction-3.7*(1.-F)
                +(Bed*H+Splinter*.27-Fault*.53)*F+PlaneSlip*(West?2.45:1.55);
            // Sunlit beds terminate in chipped noses. Intermediate
            // recesses stay above the wet toe and below the planted rim.
            if(J>=5&&J<=16&&J!=8&&J!=9&&Rise>1.3)
            {
                constexpr double Setback[]={.0,.62,.88,.0,.0,-.17,.77,1.14,-.38,-.24,.07,-.24};
                const double Dip=.44*FMath::Sin(16.*U+1.17)+.17*FMath::Cos(41.*U);
                const double Slab=.65+.35*FMath::Cos(49.*U+Dip+.48*J);
                const double BedOffset=Setback[J-5]*Slab*F*Scale*(.12+1.61*Break);
                return PointAt(U,Offset+BedOffset,Rise+(.32*Dip-.13*BedOffset)*F);
            }
            return PointAt(U,Offset,Rise);
        }
    };

    // Rapids hug the foot of the headland. Submerge their edges into the
    // still water; the original lake stays unbroken below every ripple.
    void Channel(const FCut& Cut,FBatch& Flow,FBatch& Shingle,FBatch& Foam)
    {
        constexpr int Rows=96,Across=10;
        FRandomStream StoneStream(Cut.West?56928:485377);
        for(int I=0;I<=Rows;++I)
        {
            const double U=I/double(Rows),Blend=Cut.Exposure(U);
            const double Inside=(Cut.West?48.-14.*Smooth(.2,.68,U):21.5)
                +2.72*FMath::Sin(U*17.)+1.6*FMath::Sin(39.*U+Cut.Spur(U));
            const double Outer=Cut.Margin(U)+4.82;
            const double Bar=FMath::Cos(U*41.+Cut.Spur(U)*4.9);
            const V Forward=Rotation(Cut.T(U)*LengthCM).Vector().GetSafeNormal2D();
            const V Normal=(Z^Forward)*(Cut.West?1.:-1.);
            for(int J=0;J<=Across;++J)
            {
                const double V0=J/double(Across);
                const double Drift=V0*(1.-V0)*FMath::Sin(U*42.+V0*2.71);
                const double D=FMath::Lerp(Inside,Outer,V0)+Drift*2.3;
                const double Crest=.064*FMath::Sin(143.*U-12.*V0)+.032*FMath::Cos(123.*U+31.*V0);
                const double H=.64*Blend-.41-.61*(1.-Smooth(.01,.19,V0))
                    -.67*Smooth(.86,1.,V0)+Crest+.073*Bar;
                const V P=Cut.PointAt(U,D,H);
                const V Nrm=(Z-Forward*(.078*Bar)+Normal*(.093*Drift)).GetSafeNormal();
                // Keep a soft boundary throughout the shallow southern reach.
                const double Width=Smooth(0.,.26,V0)*(1.-Smooth(.71,1.,V0));
                const double Coverage=Blend*Width*(.71+.28*Bar);
                const uint32 K=Flow.Add(V(P.X,P.Y,Cut.West?P.Z:.119+.127*Coverage+.93*Crest),Nrm,
                    FColor(255,255,255,uint8(255.*Sat(Coverage))),12.4*(V0-.5)+Drift,-47.+74.*U);
                if(I&&J)Flow.Ring(Across,K,!Cut.West);
            }
            if(I<8||I>Rows-8)continue;
            const double Margin=Cut.Margin(U);
            const double Size=.79+.84*Cut.Spur(U)+.43*Bar;
            const double Ripple=StoneStream.GetFraction();
            for(int K=0;K<(I%4==0?4:2);++K)
            {
                const double W=Size*(.44+1.37*StoneStream.GetFraction());
                const double D=Margin-(K==0?1.4:3.1+3.45*StoneStream.GetFraction());
                const V Toe=Cut.PointAt(U,D,-.29)+Forward*(1.81*StoneStream.GetFraction());
                const FColor Mineral=Mix(Dye(0x4b595c),Dye(0xaa9b84),StoneStream.GetFraction());
                Shale(Shingle,Toe,Forward,1.21*W,W*.83,W*(.73+.39*Ripple),I*3.1+K,Mineral);
                if(K==1&&I%2==0)
                {
                    for(double Side:{-1.,1.})
                    {
                        const V Slip=Toe+Z*.696+Normal*(Side*W*.59);
                        Foam.Face(Slip+Forward*W,(Forward-Normal*(Side*.147))*(1.29*W),
                            Normal*(.33*W),Dye(0xb7e8d4,1.,.34+.16*Ripple));
                    }
                }
            }
        }
    }

    void Build(FSite& S,const FCut& Cut)
    {
        FBatch Cliff,Shingle,Stream,Froth,Bark,Bough,Leaves;
        FCRScannedRock Spurs(FCRScannedRock::EType::Basalt);
        Bough.Forest=&S.Forest;
        Leaves.Understory=&S.GroundCover;
        constexpr int Rows=100,Last=22;
        constexpr uint32 LayerColour[]={
            0x323d49,0x405059,0x67696b,0x907f72,0x847564,0x524c49,
            0x777069,0x807567,0x8c7c70,0xb09e82,0x676360,0x514943,
            0x383740,0x797064,0x858078,0x96897b,0xb3a481,0x778043,
            0x819047,0x708343,0x455834,0x384d46,0x344555};
        FRandomStream Variety(Cut.West?975422:235297);
        const auto Pick=[&](double A,double B){return A+(B-A)*Variety.GetFraction();};
        for(int I=0;I<=Rows;++I)
        {
            const double U=I/double(Rows);
            const V Along=Rotation(Cut.T(U)*LengthCM).Vector().GetSafeNormal2D();
            const V Out=(Z^Along)*(Cut.West?1.:-1.);
            const V Light=(Out+Z*.48).GetSafeNormal();
            for(int J=0;J<=Last;++J)
            {
                const V P=Cut.Edge(U,J);
                const V Next=Cut.Edge(FMath::Min(1.,U+.005),J);
                const V Prev=Cut.Edge(FMath::Max(0.,U-.005),J);
                const V Up=Cut.Edge(U,FMath::Min(J+1,Last))-Cut.Edge(U,FMath::Max(0,J-1));
                const V Plane=((Up^(Next-Prev))*(Cut.West?1.:-1.)).GetSafeNormal(1.e-9,Light);
                const V Nrm=(Plane*.89+(J>=17?Z:Out)*.19).GetSafeNormal(1.e-9,Light);
                const double Mineral=.94+.15*FMath::Sin(U*31.+.35*J)+.091*FMath::Cos(U*89.-J*.615);
                const double Dip=FMath::Square(Sat(.55+.57*FMath::Cos(U*69.+J*.095)));
                const double Moss=Sat(.52+.3*FMath::Cos(36.*U+J*.13)+.18*FMath::Sin(U*185.+J*.4));
                const double Lapse=Smooth(.16,.76,.35+.61*FMath::Cos(19.*U+.39*J+.48*Dip));
                const FColor Bed=Mix(Dye(LayerColour[J],Mineral*(1.-.32*Dip)),Dye(0x736c5c,Mineral),.17+.54*Lapse);
                const double Turf=Smooth(.47,.77,Moss+.24*FMath::Cos(51.*U-.27*J));
                const double Shelf=Sat(Nrm.Z*1.24-.09);
                const double Damp=1.-Smooth(.12,3.8,P.Z);
                const FColor Soil=Mix(Bed,Dye(0x32484c),.76*Damp);
                const FColor Col=Mix(Soil,Dye(0x637039),Turf*(.074+.59*Shelf)*(1.-Damp));
                Cliff.Add(P,Nrm,Col);
            }
            if(I<10||I>=Rows-10)continue;

            // Keep the open-backed coastal scan in the wet toe only.
            // Upper ribs are part of the continuous fractured cliff below.
            if((I+6)%7==0)
            {
                const double K=.5+.46*FMath::Sin(6.2+1.85*I);
                const double Size=4.7*(Cut.West?1.38:.91)*(.61+K*.72);
                const V Foot=Cut.Edge(U,2)-Out*(Size*.19)-Z*(Size*.51);
                Spurs.Add(Foot*100.,Along,{Size*151.,Size*91.,Size*101.},K*38.-19.,K*12.-6.);
            }
            // Ground cover is attached to each rock lip. Dark moss follows
            // the exposed underside of the turf and sweeps over the seam.
            const double Grove=.5+.3*FMath::Sin(U*23.)+.19*FMath::Cos(U*12.23);
            const double Wet=.5+.5*FMath::Sin(U*71.+4.8*Grove);
            // The crest and accessible seams have isolated pockets of brush
            // rather than a continuous green stripe. Use the same plant batches.
            for(int Top:{8,17,19})
            {
                const double Seed=U*368.77+Top*12.98;
                const double Moist=.41*FMath::Sin(17.82*U+Top*.71)+.24*FMath::Cos(76.*U)+.35*FMath::Sin(Seed);
                if(Moist<.19)continue;
                const V A=Cut.Edge(U,Top),B=Cut.Edge(U,Top+1);
                const V C=Cut.Edge(U+1./Rows,Top);
                const V Site=A*.52+B*.21+C*.27;
                if(Site.Z<.72)continue;
                const double H=(Top==19?245.:Top==17?161.:94.)*(.76+.55*Moist);
                S.GroundCover.Ledge(Site*100.,H,Seed);
            }
            for(int Level:{4,9,17,18,19})
            {
                if(Pick(0.,1.)>(Level<17?.25+.26*Wet:.68+.26*Grove))continue;
                const V Root=Cut.Edge(U,Level)-(Level==9?Z*.47:Z*.09);
                if(Root.Z<1.)continue;
                const double W=Pick(.48,1.31)*(Level==19?1.41:1.);
                const double Seed=Pick(0.,Tau);
                Sedge(Bark,Root,Along,Out,W,Seed);
                if((Level==17||Level==9)&&S.GroundCover.Ledge(Root*100.,134.*W,Seed))continue;
                if(Level==17||Level==9)
                {
                    const V Rise=Z*(.71*W)+Out*.28;
                    const FColor Gold=Mix(Dye(0x96a654),Dye(0xe4b453),Wet);
                    Plume(Leaves,Root+Z*.32,Along*(W*1.41),Rise,Out*.63,Dye(0x49533c),Gold);
                    const V Tail=(Out*.31-Z*(.59+.87*Grove))*W;
                    Plume(Leaves,Root+Tail*.33,Along*(.7*W),-Tail*.55,Out*.18,Dye(0x889539),Gold);
                    if(Level==9){
                        const V Anchor=Cut.Edge(U,8);
                        Shale(Shingle,Anchor-Z*.24,Along,1.51*W,1.02*W,.81*W,Seed,Dye(0xa89067));
                        Sedge(Bark,Anchor+Z*(W*.57),Along,Out,.88*W,Seed+.7);
                    }
                    if(Wet>.65)
                        Sprig(Leaves,Root+Z*(W*.51),Along*W*.76,(Z+Out*.36)*W*.72,Dye(0x736439),Dye(0xdf633c));
                }
                if(Level==18||Level==4)
                    Brush(Leaves,Root-Z*.18,Along,W*(1.47+.75*Grove),Seed);
            }
            if(I%3==1)
            {
                const V P=Cut.Edge(U,2);
                const double Size=Pick(1.13,3.8);
                Shale(Shingle,P-Z*.68,Along,Size*1.34,Size,Size*1.14,Pick(.2,7.),Dye(0x91857a));
                Brush(Leaves,P+Z*(Size*.61),Along,Size*.94,U*59.);
            }
            if(I%4==0&&Grove>.13)
            {
                const V P=Cut.Edge(U,20);
                const double H=Pick(7.8,14.4)+7.*Grove;
                BankTree(Bough,Leaves,Bark,P-Z*.47,Out,H,142.*U,I%12==0,I%8==0);
                if(I%8==0)Fir(Bough,P+Along*2.7-Z*1.43,H*.76,I*.37,.89);
            }
            if(I%3==0)
            {
                const V P=Cut.Edge(U,21);
                const double H=Pick(12.,21.)+9.4*Grove;
                Fir(Bough,P-Z*1.15,H,Pick(0.,Tau),.86+.25*Wet);
                Fir(Bough,P-Along*1.42-Z*1.55,H*.74,Pick(0.,Tau),.96);
            }
            if(I==25||I==56||I==73)
            {
                const V P=Cut.Edge(U,18);
                BankTree(Bough,Leaves,Bark,P-Z*.31,Out,(I==56?14.51:10.73),I*.43,true,true);
            }
        }
        // Re-cut only the exposed part of the bank. Retain the original
        // stations for the planting, wet toe and rear slope. Additional
        // vertical edges follow two sets of interrupted, dipping joints.
        const int Pitch=Last+1;
        for(int I=0;I<Rows;++I)
        {
            const int A=I*Pitch,B=A+Pitch;
            const double U=(I+.5)/Rows;
            const double Key=I*2.399963+(Cut.West?1.3:4.7);
            const double F=FMath::Cos(Key+.51*FMath::Sin(I*.61));
            const bool Fracture=I>=14&&I<86&&F>.22+.26*FMath::Cos(14.8*U);
            const int Lo=FMath::Sin(Key*1.711)>.35?10:4;
            const int Hi=Lo==10||F>.76?16:9;
            for(int J=1;J<=Last;++J)
            {
                if(Fracture&&J>=Lo&&J<=Hi+1)continue;
                Cliff.Link(A+J-1,A+J,B+J,B+J-1,!Cut.West);
            }
            if(!Fracture)continue;
            const V Along=Rotation(Cut.T(U)*LengthCM).Vector().GetSafeNormal2D();
            const V Out=(Z^Along)*(Cut.West?1.:-1.);
            const double Lean=.26*FMath::Sin(Key*1.73);
            const double Split=.5+.13*FMath::Cos(Key*3.1);
            uint32 Lower[5]={};
            for(int J=Lo;J<=Hi;++J)
            {
                const auto Left=Cliff.ProcVertexBuffer[A+J];
                const auto Right=Cliff.ProcVertexBuffer[B+J];
                const double T=double(J-Lo)/(Hi-Lo);
                const double Run=Split+(T-.5)*Lean+.025*FMath::Sin(Key+T*4.3);
                const double Span=FMath::Max(.25,V::Dist(Left.Position,Right.Position)*.01);
                const double Strength=Smooth(0.,.21,T)*(1.-Smooth(.78,1.,T));
                const double Width=FMath::Clamp((.11+.12*F)/Span,.041,.14);
                const double Recess=Strength*FMath::Min(Span*.25,.087+.44*F*F);
                uint32 Upper[5]={uint32(A+J),0,0,0,uint32(B+J)};
                for(int K=-1;K<=1;++K)
                {
                    const double Blend=Run+K*Width*(K>0?.68:1.);
                    const V P=FMath::Lerp(Left.Position,Right.Position,Blend)*.01;
                    const V InterpolatedNormal=FMath::Lerp(Left.Normal,Right.Normal,Blend);
                    const V Face=(InterpolatedNormal-Along*(K*Strength*.46)).GetSafeNormal(1.e-9,Out);
                    const FColor Base=Mix(Left.Color,Right.Color,Blend);
                    const FColor Edge=Mix(Base,K==0?Dye(0x302e32):Dye(0xc3ac8b),
                        Strength*(K==0?.21+.19*F:K>0?.09:.037));
                    Upper[K+2]=Cliff.Add(P+Out*(K==0?-Recess:Recess*(K>0?.18:.37)),Face,Edge);
                }
                // Fan the adjacent face into each end. No open T joints
                // between the subdivided cut and the continuous slope.
                if(J==Lo||J==Hi)
                {
                    const uint32 Pivot=J==Lo?A+J-1:B+J+1;
                    auto Fan=[&](uint32 L,uint32 R)
                    {
                        if(Cut.West)Cliff.ProcIndexBuffer.Append({Pivot,R,L});
                        else Cliff.ProcIndexBuffer.Append({Pivot,L,R});
                    };
                    for(int K=0;K<4;++K)
                    {
                        if(J==Lo)Fan(Upper[K],Upper[K+1]);
                        else Fan(Upper[K+1],Upper[K]);
                    }
                    if(J==Lo)Fan(Upper[4],B+J-1);
                    else Fan(Upper[0],A+J+1);
                }
                for(int K=0;K<5;++K)
                {
                    if(J>Lo&&K<4)Cliff.Link(Lower[K],Upper[K],Upper[K+1],Lower[K+1],!Cut.West);
                    Lower[K]=Upper[K];
                }
            }
        }
        Channel(Cut,Stream,Shingle,Froth);
        S.GroundCover.Scatter(Cliff);
        CRMountainUV::Strata(Cliff,8.2);
        CRMountainUV::Scree(Shingle,4.6);
        Spurs.Install(S.Owner,41000.f);
        S.Submit(Cliff,TEXT("CircuitRock"),9,620.f,true);
        S.Submit(Shingle,TEXT("CircuitRock"),10,382.f,true);
        if(!Cut.West)S.Submit(Stream,TEXT("RiftCurrent"),0,512.f);
        else if(!S.UseNativeReach)S.Submit(Stream,TEXT("River"),0,512.f);
        S.Submit(Froth,TEXT("Glow"),8,225.f);
        S.Submit(Bark,TEXT("CircuitTimber"),0,382.f);
        S.Submit(Leaves,TEXT("PassOak"),0,382.f);
        S.Submit(Bough,TEXT("RiverNeedles"),0,460.f);
    }
}
