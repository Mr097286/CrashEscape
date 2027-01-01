    // Authored in ship coordinates. A runs from stern to stem, B is
    // transverse and zero height follows the surface of the harbour.
    void Icebreaker(FSite& S)
    {
        FBatch Hull,Cabin,Equipment,Glow,Signal,Fittings,Glass;
        const V C(89.,-177.,0.);
        const V F=V(-1.,-.094,0).GetSafeNormal(),R=Z^F;
        auto Deck=[&](double A,double B,double H){return C+F*A+R*B+Z*H;};
        const FColor Red=Dye(0xde3028),Wine=Dye(0x8e2230),Ivory=Dye(0xf4eddb);
        const FColor Orange=Dye(0xff6524),Marine=Dye(0x182e42),Chrome=Dye(0x98b1c6);
        const FColor Rubber=Dye(0x182638),Mist=Dye(0xb8d3e2),Blue=Dye(0x325c78);
        // The keel and the stem follow different waterlines. Rounded
        // sections converge to the same point at both ends of each belt.
        auto Sheer=[](double A)
        {
            return 10.1+1.73*Smooth(24.,72.,-A)+8.7*Smooth(18.,77.,A);
        };
        auto HalfBeam=[](double A)
        {
            const double Shoulder=A>0.?FMath::Pow(A/77.,2.48):FMath::Pow(-A/72.,5.);
            return 15.26*FMath::Sqrt(FMath::Max(0.,1.-Shoulder));
        };
        auto Shell=[&](double A,double T,double Side)
        {
            const double Rocker=Smooth(18.,77.,A);
            const double Pull=1.-T;
            const double Width=HalfBeam(A)*(1.-.314*Pull*Pull+.046*FMath::Sin(T*3.141593));
            const double Xo=A-(17.84*Rocker-6.82*Smooth(34.,72.,-A))*Pull*Pull;
            return Deck(Xo,Side*Width,-3.6+T*(Sheer(A)+3.6));
        };
        auto SurfaceNormal=[&](double A,double T,double Side)
        {
            const V D=Shell(FMath::Min(77.,A+.19),T,Side)-Shell(FMath::Max(-72.,A-.19),T,Side);
            const V U=Shell(A,T+.005,Side)-Shell(A,T-.005,Side);
            return ((U^D)*Side).GetSafeNormal(1.e-9,R*Side);
        };
        auto Tyre=[&](V P,V Along,V Out,double Radius,FColor Colour)
        {
            constexpr int32 Faces=14;
            constexpr double Rad[]={.57,.61,.89,1.,.92},Depth[]={-.08,.175,.21,.066,-.158};
            for(int32 I=0;I<=Faces;++I)
            {
                const double U=Tau*(I%Faces)/Faces;
                const V D=Along*FMath::Cos(U)+Z*FMath::Sin(U);
                for(int32 J=0;J<5;++J)
                {
                    const V Normal=(D*(J<2?-1.:J==2?.39:1.)+Out*(J==0||J==4?.11:1.)).GetSafeNormal();
                    const uint32 K=Fittings.Add(P+(D*Rad[J]+Out*Depth[J])*Radius,Normal,Colour);
                    if(I&&J)Fittings.Ring(4,K,((Along^Z)|Out)>0.);
                }
            }
        };
        constexpr int32 Stations=64;
        constexpr double H[]={0.,.19,.293,.337,.369,.579,.75,.824,.854,.962,1.};
        const FColor Navy=Dye(0x20384d);
        const FColor Bands[]={Wine,Wine,Mix(Wine,Red,.57),Red,Red,Navy,Navy,Navy,Navy,Marine};
        for(double Side:{-1.,1.})
        {
            for(int32 I=0;I<Stations;++I)
            {
                auto Distance=[&](int32 J){
                    return 2.5-74.5*FMath::Cos(UE_DOUBLE_PI*J/double(Stations));
                };
                const double A=Distance(I),B=Distance(I+1);
                const V P=Shell(A,1.,Side),Q=Shell(B,1.,Side);
                const V Inboard=Deck(A,0.,Sheer(A)+.18),Next=Deck(B,0.,Sheer(B)+.18);
                if(Side>0)Hull.Quad(P,Inboard,Next,Q,BlueSnow);else Hull.Quad(Q,Next,Inboard,P,BlueSnow);
                for(int32 J=0;J<10;++J)
                {
                    const double T=H[J],U=H[J+1];
                    const double Wear=.045+.034*FMath::Sin(I*1.72+J*.45);
                    const FColor Base=J==4?Mix(Wine,Red,.68):Bands[J];
                    const FColor Lower=Mix(Base,Marine,Wear+(J==4?.053:.035));
                    const FColor Upper=J==4?Mix(Red,Wine,.108):Mix(Base,Chrome,Wear*(J>4?.43:.26));
                    const uint32 K=Hull.Add(Shell(A,T,Side),SurfaceNormal(A,T,Side),Lower);
                    Hull.Add(Shell(B,T,Side),SurfaceNormal(B,T,Side),Lower);
                    Hull.Add(Shell(B,U,Side),SurfaceNormal(B,U,Side),Upper);
                    Hull.Add(Shell(A,U,Side),SurfaceNormal(A,U,Side),Upper);
                    Hull.Link(K,K+1,K+2,K+3,Side>0.);
                }
                // Butt-welded plates pick up a fine highlight along the
                // blue belt. Salt and thin rust streaks sit at the boot top.
                if(I%2==0&&A>-66.&&B<72.)
                {
                    const V N0=SurfaceNormal(A,.68,Side);
                    const V N1=SurfaceNormal(B,.68,Side);
                    const V Low=Shell(A,.571,Side)+N0*.052;
                    const V High=Shell(A,.937,Side)+N0*.046;
                    Fittings.Beam(Low,High,.035,.041,Mix(Marine,Steel,.33));
                    if(I%4==0)
                    {
                        const V Plate=Shell(A,.549,Side)+N0*.06;
                        const V Rivet=Shell(B,.549,Side)+N1*.06;
                        Fittings.Beam(Plate,Rivet,.065,.068,Dye(0x865039));
                    }
                }
                // Painted sheer line, coaming and stanchions meet exactly
                // on the sampled edge, including the sharply rising stem.
                Equipment.Quad(P,Q,Q+Z*.38,P+Z*.38,Navy);
                Equipment.Beam(P+Z*.39,Q+Z*.39,.148,.16,Ivory);
                Equipment.Beam(P+Z*1.37,Q+Z*1.37,.114,.11,Chrome);
                if(I%2==0||B-A>2.)Equipment.Beam(P+Z*.36,P+Z*1.37,.083,.086,Steel);
                if(I%3==0&&A>-68.&&A<66.)
                {
                    const V Light=Shell(A,.92,Side)+SurfaceNormal(A,.92,Side)*.094;
                    Fittings.Box(Light,F*.292,R*.102,Z*.158,Marine);
                    Signal.Box(Light+R*(Side*.113),F*.19,R*.05,Z*.083,Hot);
                    Flare(Glow,Light+R*(Side*.15),F,1.43,.44);
                }
                if(A>-65.&&B<45.)
                {
                    const V Out=SurfaceNormal(A,.71,Side);
                    const V Along=(Z^Out).GetSafeNormal();
                    // Groups of recessed portholes, with uninterrupted blue
                    // steel between cabins. Only the quay side has fenders.
                    if(I%9<4||I%9==6)
                    {
                        const V O=Shell(A,.736,Side)+Out*.076;
                        Drum(Fittings,O,Along*.446,Z*.446,Out*.086,Marine,14);
                        Drum(Fittings,O+Out*.087,Along*.358,Z*.358,Out*.032,Chrome,14);
                        Drum(Fittings,O+Out*.122,Along*.305,Z*.305,Out*.031,Blue,14);
                    }
                    if(Side<0.&&(I==17||I==18||I==38||I==39))
                    {
                        const double Size=I%2?.91:.73;
                        const V Hanger=Shell(A,.826,Side)+Out*.28;
                        const V Pad=Shell(A,I%2?.522:.591,Side)+Out*.30;
                        for(double Sign:{-1.,1.})
                            Fittings.Beam(Hanger+Along*(Sign*.51),Pad+Along*(Sign*.35*Size)+Z*(.73*Size),.072,.081,Iron);
                        Fittings.Beam(Hanger-Along*.66,Hanger+Along*.66,.21,.23,Marine);
                        Tyre(Pad,Along,Out,Size,Rubber);
                    }
                }
            }
            // White and amber draft marks follow the raked stem.
            for(int32 I=0;I<9;++I)
            {
                const double T=.305+.0247*I;
                const V Stem=Shell(55.86,T,Side)+SurfaceNormal(55.86,T,Side)*.094;
                Fittings.Beam(Stem,Stem+F*(I%3?.264:.524),.071,.074,Mist);
            }
            const V Hawse=Shell(65.,.712,Side),Axis=SurfaceNormal(65.,.712,Side);
            const V Along=(Z^Axis).GetSafeNormal();
            Drum(Equipment,Hawse,Along*1.44,Z*1.11,Axis*.159,Marine,16);
            Drum(Equipment,Hawse+Axis*.163,Along*1.07,Z*.804,Axis*.22,Iron,16);
            Fittings.Beam(Hawse+Axis*.54+Z*.8,Hawse+Axis*.54-Z*2.15,.42,.49,Dark);
            for(double Mirror:{-1.,1.})
                Fittings.Beam(Hawse+Axis*.54-Z*2.14,Hawse+Axis*.59-Z*1.16+Along*Mirror*1.29,.43,.48,Dark);
        }

        // Rounded deckhouses lofted between elliptical frame lines. Rings
        // change beam and length independently, creating a stepped tumblehome.
        struct FShipContour {double Centre,Length,Width,Level;};
        constexpr int32 Panes=56;
        auto Rim=[&](FShipContour Shape,int32 I)
        {
            const double Phi=Tau*(I%Panes)/Panes;
            const double U=FMath::Cos(Phi),W=FMath::Sin(Phi);
            const double Radius=1./FMath::Pow(U*U*U*U+W*W*W*W,.25);
            return Deck(Shape.Centre+Shape.Length*U*Radius,Shape.Width*W*Radius,Shape.Level);
        };
        auto Loft=[&](FBatch& Batch,FShipContour Bottom,FShipContour Top,FColor Lower,FColor Upper,bool Roof)
        {
            for(int32 I=0;I<=Panes;++I)
            {
                const V A=Rim(Bottom,I),B=Rim(Top,I);
                const V Tangent=Rim(Bottom,I+1)-Rim(Bottom,I-1);
                const V Normal=(Tangent^(B-A)).GetSafeNormal();
                Batch.Add(A,Normal,Lower);
                const uint32 K=Batch.Add(B,Normal,Upper);
                if(I)Batch.Link(K-3,K-1,K,K-2);
            }
            if(Roof)
            {
                const uint32 Cap=Batch.Add(Deck(Top.Centre,0.,Top.Level+.19),Z,Upper);
                for(int32 I=0;I<=Panes;++I)
                {
                    const uint32 K=Batch.Add(Rim(Top,I),Z,Upper);
                    if(I)Batch.ProcIndexBuffer.Append({Cap,K,K-1});
                }
            }
        };
        auto Ribbon=[&](FShipContour Lower,FShipContour Upper,int32 Tier)
        {
            for(int32 I=0;I<Panes;++I)
            {
                const V A=Rim(Lower,I),B=Rim(Lower,I+1),U=Rim(Upper,I),W=Rim(Upper,I+1);
                const V Across=(B-A).GetSafeNormal();
                const V Normal=(Across^(U-A)).GetSafeNormal();
                const double Mid=(((A+B)*.5-C)|F);
                const bool Window=Tier==0?Mid>11.|| (Mid<4.2&&Mid> -30.):Tier==1?Mid> -5.3:Mid>9.;
                if(!Window){Cabin.Quad(A,B,W,U,Ivory);continue;}
                Cabin.Quad(A,B,W,U,Tier==2?Marine:Ivory);
                const int32 Count=FMath::Max(1,FMath::RoundToInt((B-A).Size()/2.73));
                for(int32 J=0;J<Count;++J)
                {
                    const double Gap=Tier==2?.051:.206;
                    const double Start=(J+Gap)/Count,End=(J+1.-Gap)/Count;
                    const V P=FMath::Lerp(A,B,Start)+Normal*.061,Q=FMath::Lerp(A,B,End)+Normal*.061;
                    const V T=FMath::Lerp(U,W,Start)+Normal*.061,O=FMath::Lerp(U,W,End)+Normal*.061;
                    const bool Lit=FMath::Cos(I*1.72+J*2.7+Tier)>(Tier==2?-.84:Tier==1?-.22:.124);
                    const FColor Pane=Lit?Dye(0xff982f,.693+.194*FMath::Sin(I*1.43+J)):Mix(Dye(0x10243d),Dye(0x365571),.43+.4*FMath::Sin(I*.784));
                    Glass.Quad(FMath::Lerp(P,T,.105),FMath::Lerp(Q,O,.105),FMath::Lerp(Q,O,.895),FMath::Lerp(P,T,.895),Pane);
                    Glass.Quad(FMath::Lerp(P,T,.70)+Normal*.012,FMath::Lerp(Q,O,.70)+Normal*.012,
                               FMath::Lerp(Q,O,.87)+Normal*.012,FMath::Lerp(P,T,.87)+Normal*.012,
                               Lit?Hot:Mix(Pane,Chrome,.17));
                    if(Tier==2)Fittings.Beam(P-Across*.057,T-Across*.057,.09,.13,Marine);
                    if(Lit&&J==0)Flare(Glow,(P+Q+O+T)*.25+Normal*.09,Across,1.96,.21);
                }
            }
        };
        const FShipContour Foundation{-4.,51.6,12.58,9.37},Promenade{-3.,49.7,12.03,13.69};
        const FShipContour Lounge{-1.,46.,11.51,15.46},Sill{-.7,46.6,11.93,15.58};
        const FShipContour Terrace{-.7,45.33,11.37,16.79},WheelBase{9.5,22.94,10.73,17.92};
        const FShipContour UpperBand{10.32,21.14,9.88,19.65},Brow{10.32,21.96,10.54,19.86};
        const FShipContour Walk{10.55,20.23,9.8,20.87},BridgeFoot{15.92,12.24,10.58,21.61};
        const FShipContour Visor{17.2,13.37,12.76,24.51},LowerLip{17.24,14.18,13.48,24.58};
        const FShipContour RimTop{17.24,14.46,13.77,24.95},SnowCap{17.42,13.06,12.45,25.79};
        Loft(Cabin,Foundation,Promenade,Mist,Ivory,false);
        Ribbon(Promenade,Lounge,0);
        Loft(Cabin,Lounge,Sill,Marine,Chrome,false);
        Loft(Cabin,Sill,Terrace,BlueSnow,Ivory,true);
        Loft(Cabin,{9.5,25.25,10.94,16.34},WheelBase,BlueSnow,Ivory,false);
        Ribbon(WheelBase,UpperBand,1);
        Loft(Cabin,UpperBand,Brow,Chrome,Ivory,false);
        Loft(Cabin,Brow,Walk,BlueSnow,Ivory,true);
        Loft(Cabin,{15.87,13.,10.84,20.68},BridgeFoot,BlueSnow,Ivory,false);
        Ribbon(BridgeFoot,Visor,2);
        Loft(Cabin,Visor,LowerLip,Marine,Wine,false);
        Loft(Cabin,LowerLip,RimTop,Chrome,Ivory,false);
        Loft(Cabin,RimTop,SnowCap,Ivory,Snow,false);
        Loft(Cabin,SnowCap,{17.42,12.76,12.15,25.88},Ivory,Snow,true);
        // Safety rails and compact lamps follow the curved wing decks.
        for(int32 I=0;I<Panes;++I)
        {
            const V P=Rim(SnowCap,I),Q=Rim(SnowCap,I+1);
            for(const FShipContour& Rail:{Terrace,Walk})
            {
                const V A=Rim(Rail,I),B=Rim(Rail,I+1);
                Fittings.Beam(A+Z*.864,B+Z*.864,.065,.069,Steel);
                if(I%2==0)Fittings.Beam(A,A+Z*.884,.075,.075,Steel);
            }
            Fittings.Beam(P+Z*.92,Q+Z*.92,.062,.066,Chrome);
            if(I%2==0)Fittings.Beam(P,P+Z*.93,.07,.07,Steel);
            if(I%4==0)
            {
                const V O=Rim(LowerLip,I)-Z*.084;
                Signal.Box(O,F*.16,R*.168,Z*.098,Hot);
                Flare(Glow,O,F,1.61,.39);
            }
        }
        // A single raked funnel with a dark cowling and broad louvered vents.
        const FShipContour FootStack{-27.6,8.52,6.14,16.49},Collar{-29.17,7.44,5.51,18.3};
        const FShipContour Band{-31.5,5.62,4.96,23.73},Crown{-32.61,4.96,4.45,27.29};
        Loft(Equipment,FootStack,Collar,Wine,Red,false);
        Loft(Equipment,Collar,Band,Red,Mix(Red,Orange,.27),false);
        Loft(Equipment,Band,Crown,Marine,Dark,true);
        Loft(Equipment,{-32.61,5.03,4.52,27.23},{-32.65,5.06,4.54,27.52},Steel,Marine,true);
        for(double Side:{-1.,1.})
        {
            for(int32 J=0;J<3;++J)
            {
                const V Vent=Deck(-32.8-J*.24,Side*(4.88-.116*J),24.52+J*.71);
                Equipment.Box(Vent,F*2.53,R*.194,Z*.189,Rubber);
                Fittings.Box(Vent+Z*.18,F*2.58,R*.216,Z*.049,Steel);
            }
            // Orange enclosed rescue tender with a dark rub rail and clear
            // gap to the davits, shaped to follow the tapered after deck.
            const V Launch=Deck(-36.,Side*10.94,16.75);
            constexpr int32 Slices=18;
            constexpr double Reach[]={.12,.85,1.,1.,.92,.58,.04};
            constexpr double Height[]={-1.42,-.98,-.28,-.04,.74,1.43,1.58};
            for(int32 Row=0;Row<7;++Row)
                for(int32 I=0;I<=Slices;++I)
                {
                    const double Angle=Tau*(I%Slices)/Slices;
                    const V D=F*(6.09*FMath::Cos(Angle))+R*(1.97*FMath::Sin(Angle));
                    const V P=Launch+D*Reach[Row]+Z*Height[Row];
                    const V Normal=(F*FMath::Cos(Angle)+R*(3.*FMath::Sin(Angle))+Z*(Row-2.37)).GetSafeNormal();
                    const uint32 K=Equipment.Add(P,Normal,Row==2?Marine:Row==0?Wine:Orange);
                    if(Row&&I)Equipment.Ring(Slices,K);
                }
            for(int32 J=-2;J<=2;++J)
            {
                const double U=J*1.36;
                const V P=Launch+F*U+R*(Side*(1.72-.086*FMath::Abs(U)))+Z*.89;
                Fittings.Box(P,F*.541,R*.089,Z*.233,Marine);
            }
            for(double Arm:{-4.9,4.9})
            {
                const V Heel=Launch+F*Arm-R*(Side*2.36);
                Equipment.Beam(Heel-Z*4.,Heel+Z*2.74,.35,.42,Chrome);
                Equipment.Beam(Heel+Z*2.74,Heel+R*(Side*2.61)+Z*2.46,.32,.27,Ivory);
                Equipment.Beam(Heel+Z*2.28,Heel+R*(Side*1.51)+Z*2.45,.19,.23,Steel);
                Fittings.Beam(Heel+R*(Side*2.38)+Z*2.47,Heel+R*(Side*2.38)-Z*.38,.091,.085,Iron);
            }
            // A smaller aft row of scuppers and a pair of steel deck bollards.
            for(double A:{-59.,51.})
            {
                const V Moor=Deck(A,Side*4.8,Sheer(A)+.045);
                Drum(Equipment,Moor,F*1.24,R*1.24,Z*.85,Steel,12);
                Drum(Equipment,Moor+Z*.76,F*1.37,R*1.37,Z*.26,Chrome,12);
            }
        }
        // Tapered mast leaning aft, scanner platform and two full radomes.
        Loft(Equipment,{13.81,2.38,1.79,25.61},{11.66,.68,.82,35.87},Mist,Ivory,true);
        Drum(Equipment,Deck(11.59,0.,35.65),F*1.07,R*1.07,Z*1.03,Steel);
        Drum(Equipment,Deck(11.59,0.,36.34),F*1.29,R*1.29,Z*.51,Snow);
        Equipment.Beam(Deck(11.59,0.,36.7),Deck(11.59,0.,37.62),.65,.65,Marine);
        const V Scanner=Deck(11.59,0.,37.64);
        PolarDetail::Rounded(Equipment,Scanner,F*4.85,Z*.37,R*.48,.18,Ivory);
        for(double Side:{-1.,1.})
        {
            const V Dome=Deck(14.+Side*1.84,8.35*Side,28.27);
            Drum(Equipment,Dome-Z*2.52,F*1.16,R*1.16,Z*1.51,Marine);
            Drum(Equipment,Dome-Z*1.45,F*1.53,R*1.53,Z*.38,Chrome);
            constexpr int32 Faces=18;
            for(int32 J=0;J<=11;++J)
                for(int32 I=0;I<=Faces;++I)
                {
                    const double U=Tau*(I%Faces)/Faces,V0=-1.24+2.803*J/11.;
                    const V Normal=(F*FMath::Cos(U)+R*FMath::Sin(U))*FMath::Cos(V0)+Z*FMath::Sin(V0);
                    const uint32 K=Equipment.Add(Dome+Normal*1.94,Normal,Mix(BlueSnow,Snow,.27+.72*J/11.));
                    if(I&&J)Equipment.Ring(Faces,K);
                }
            const V Rod=Deck(12.,Side*3.86,32.78);
            Equipment.Beam(Deck(12.,0.,32.81),Rod,.17,.19,Steel);
            Equipment.Beam(Deck(12.68,0.,31.49),Rod,.125,.138,Ivory);
            Equipment.Beam(Rod,Rod+Z*1.35,.08,.08,Iron);
            Signal.Box(Rod+Z*1.37,F*.14,R*.14,Z*.18,Honey);
            Flare(Glow,Rod+Z*1.37,F,1.9,.56);
            const V Antenna=Deck(12.,Side*10.48,25.77);
            Equipment.Beam(Antenna,Antenna+Z*5.44,.076,.083,Steel);
        }
        // Curve the mooring ropes from the actual chocks. Mount their
        // ends on the quay, below the nearest road barrier.
        for(double A:{-54.,58.})
        {
            const V Gunwale=Shell(A,1.,-1.);
            const V Pedestal=Gunwale+R*1.52;
            Equipment.Box(Pedestal+Z*.09,F*.91,R*.68,Z*.22,Steel);
            Drum(Equipment,Pedestal+Z*.24,F*.47,R*.47,Z*1.56,Marine,12);
            Drum(Equipment,Pedestal+Z*1.78,F*.62,R*.62,Z*.19,Chrome,12);
            const V Fairlead=Gunwale+Z*1.55;
            Equipment.Box(Gunwale+Z*.87,F*.47,R*.31,Z*.72,Steel);
            for(double Side:{-1.,1.})
                Drum(Equipment,Fairlead+F*(Side*.35)-Z*.18,F*.119,R*.119,Z*.57,Gold,8);
            Equipment.Beam(Pedestal+Z*1.62,Fairlead,.156,.156,Iron);
            const V K=Fairlead,B=V(A>0.?12.:131.,-126.,7.04);
            V Prev=K;
            for(int32 J=1;J<=12;++J)
            {
                const double T=J/12.;
                const V P=FMath::Lerp(K,B,T)-Z*(10.*T*(1.-T));
                Equipment.Beam(Prev,P,.146,.146,Iron);Prev=P;
            }
            Equipment.Box(B-Z*1.11,X*.92,Y*.89,Z*.16,Steel);
            Drum(Equipment,B-Z*1.08,X*.53,Y*.53,Z*1.31,Iron);
            Drum(Equipment,B+Z*.19,X*.68,Y*.68,Z*.17,Snow);
        }
        for(double A:{-46.,-25.,-7.,11.,28.,44.})S.Lamp(Deck(A,-17.,14.),17.f,2.53f);
        S.Submit(Fittings,TEXT("CircuitSteel"),0,164.f);
        S.Submit(Glass,TEXT("CircuitGlass"));
        S.Submit(Hull,TEXT("CircuitSteel"),0,0,true);S.Submit(Cabin,TEXT("CircuitSteel"),0,0,true);
        S.Submit(Equipment,TEXT("CircuitSteel"));
        S.Submit(Signal,TEXT("Decal"));S.Submit(Glow,TEXT("Glow"),32);
    }
