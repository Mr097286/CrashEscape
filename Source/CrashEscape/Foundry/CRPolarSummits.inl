// Hand-shaped skyline groups, in local metres. The integer keys on the
// skyline are cross-valley positions. Each flanking peak has a different
// rise, setback and erosion profile. All fans descend below sea level.
namespace PolarAlpine
{
    struct FRange
    {
        double Heading,Distance,HalfSpan,Height,Depth,Left,Right,Skew,Seed;
    };

    double Crest(const FRange& M,double U)
    {
        // A broad glacial divide with two unequal summits, a high pass
        // above the icefield and a long declining shoulder to the east.
        if(M.Heading< -90.)
        {
            constexpr double Stations[]={-1.,-.91,-.76,-.665,-.626,-.499,-.46,-.39,-.314,-.215,-.131,-.085,.024,.094,.155,.204,.248,.353,.414,.539,.648,.71,.854,1.};
            constexpr double Levels[]={0.,.21,.47,.688,.648,.848,.835,.762,.74,.671,.735,.713,.909,.976,1.081,1.008,.972,.804,.815,.709,.539,.531,.278,0.};
            static_assert(UE_ARRAY_COUNT(Stations)==UE_ARRAY_COUNT(Levels));
            for(int32 I=1;I<int32(UE_ARRAY_COUNT(Stations));++I)
            {
                if(U>Stations[I])continue;
                const double T=Sat((U-Stations[I-1])/(Stations[I]-Stations[I-1]));
                return FMath::Lerp(Levels[I-1],Levels[I],T);
            }
            return 0.;
        }
        const double Key[]={-1.,-.84,-.678,-.53,-.42,-.297,-.149,-.041,.033,.107,.18,.285,.44,.53,.663,.88,1.};
        const double Level[]={0.,.267,.57,M.Left,.638,.702,.822,.968,1.,.952,.806,.652,.567,
                              M.Right,.47,.228,0.};
        for(int32 I=1;I<int32(UE_ARRAY_COUNT(Key));++I)
        {
            if(U>Key[I])continue;
            const double T=Sat((U-Key[I-1])/(Key[I]-Key[I-1]));
            return FMath::Lerp(Level[I-1],Level[I],T*.74+.26*T*T*(3.-2.*T));
        }
        return 0.;
    }

    // Shared function for both sides of the saddle. The channels twist
    // outwards from the crest, while each side of the cirque projects
    // farther than the glacier in the bowl between the walls.
    V Sample(const FRange& M,V Peak,V Across,V Facing,double U,double T)
    {
        const double Phase=M.Seed;
        const double CrestBias=M.Skew*.145;
        const double West=M.Heading< -90.?1.:0.;
        const double Fan=FMath::Max(0.,1.-FMath::Abs(T));
        const double Axis=U+CrestBias*(1.-U*U);
        const double A=FMath::Abs(Axis);
        // Long, forked couloirs share a drainage direction, widening
        // down-slope. Local saddles stay below the primary summit.
        const double Spread=Axis/(1.+.38*FMath::Abs(T))+.031*T*FMath::Sin(9.*Axis+Phase);
        const double Furrow=Spread+.019*FMath::Sin(16.*Spread+Phase)+.009*FMath::Cos(31.*Spread-2.*T);
        const double Divide=FMath::Abs(FMath::Sin(17.3*Furrow+.51*Phase+T*.97));
        const double Fork=FMath::Abs(FMath::Sin(42.*Furrow+1.7*Phase-3.31*T));
        const double Flute=1.-Smooth(.03,.78,Divide);
        const double Gully=Flute*(.67+.33*(1.-Fork));
        const double Arch=1.-Smooth(.66,1.,A);
        const double Crown=1.-Smooth(.018,.28,A);
        const double LedgeDistance=FMath::Abs(T)+.072*FMath::Sin(9.*Axis+Phase)+.038*Fork;
        const double Ledge=Smooth(.215,.32,LedgeDistance)*(1.-Smooth(.335,.39,LedgeDistance))
            +.64*Smooth(.53,.621,LedgeDistance)*(1.-Smooth(.65,.701,LedgeDistance));
        const double Crag=.016*FMath::Cos(94.*Axis+3.1*Phase-5.7*T)
            +.009*FMath::Sin(173.*Axis+Phase+3.45*T)+.015*(Fork-.54);
        const double Shoulder=Smooth(.17,.33,A)*(1.-Smooth(.48,.82,A));
        const double Key=FMath::Clamp(Axis+.018*FMath::Sin(18.*Axis+Phase)*Arch,-1.,1.);
        // Carry individual rock ribs down the shoulders rather than
        // multiplying the same narrow spire at each flank of the glacier.
        const double Spire=West>0.?Crest(M,Key):
            .81*Crest(M,Key)+.19*(1.-Smooth(.026,.973,A))+.026*Crown;
        const double Saddle=FMath::Max(0.,Spire+Crag*Arch*.76);
        const double Apron=Fan*(1.+.18*FMath::Abs(T));
        const double Erode=Smooth(.03,.38,FMath::Abs(T))*(1.-.84*Smooth(.48,.98,FMath::Abs(T)));
        const double H=Apron*(Saddle+Arch*(.043*Ledge+.047*Shoulder-
            (.017+.151*Erode)*Gully-.088*Erode*Crown+.048*Divide*Erode));
        const double Side=U+(M.Skew*.061*Fan+.015*FMath::Sin(T*6.+Phase))*(1.-U*U);
        const double Run=T*(.86+.194*Shoulder)+(.119*Shoulder-.112*Gully+.036*Ledge+
            .015*Fork+.133*Divide*Erode)*Fan;
        return Peak+Across*(Side*M.HalfSpan)+Facing*(Run*M.Depth)+Z*(H*(M.Height+16.)-16.);
    }

    void Massif(FBatch& B,const FRange& M)
    {
        const double A=M.Heading*Tau/360.;
        const V Facing(-FMath::Cos(A),-FMath::Sin(A),0.);
        const V Across=Facing^Z,Peak=-Facing*M.Distance;
        // Concentrate samples on the exposed ridgeline. Rear faces are
        // occluded from the course, and keep only four rows.
        const int32 Span=M.Heading< -90.?154:78;
        constexpr int32 Rows=24;
        const uint32 Start=B.ProcVertexBuffer.Num();
        for(int32 J=0;J<=Rows;++J)for(int32 I=0;I<=Span;++I)
        {
            const double U=I*(2./Span)-1.;
            const double T=J<4?(J-4)*.25:(J-4)/20.;
            const V P=Sample(M,Peak,Across,Facing,U,T);
            const uint32 K=B.Add(P,Z,Snow);
            if(I&&J)B.Ring(Span,K);
        }
        auto Vertex=[&](int32 I,int32 J)->FProcMeshVertex&{
            return B.ProcVertexBuffer[Start+FMath::Clamp(I,0,Span)+(Span+1)*FMath::Clamp(J,0,Rows)];
        };
        for(int32 J=0;J<=Rows;++J)for(int32 I=0;I<=Span;++I)
        {
            FProcMeshVertex& Vtx=Vertex(I,J);
            const V D=Vertex(I+1,J).Position-Vertex(I-1,J).Position;
            const V Slope=Vertex(I,J+1).Position-Vertex(I,J-1).Position;
            const V Normal=(D^Slope).GetSafeNormal(1.e-8,Z);
            Vtx.Normal=Normal;
            Vtx.Tangent=FProcMeshTangent(D.GetSafeNormal(1.e-8,Across),false);
            const double U=I*(2./Span)-1.,T=(J-4)/20.;
            const double Height=Vtx.Position.Z/(100.*M.Height);
            const double Scar=.141*FMath::Sin(38.*U-5.*T+M.Seed)+.063*FMath::Sin(113.*U+9.*T);
            const double Rim=Smooth(.67,.86,Height);
            const double Couloir=FMath::Cos(23.*U+2.6*T+.73*FMath::Sin(17.*U+M.Seed));
            const double Exposure=Smooth(.015,.16,T)*(1.-Smooth(.44,.77,T));
            const double RockSpine=Smooth(.22,.91,FMath::Sin(17.6*U+M.Seed+3.1*T+.68*FMath::Sin(9.*U+T)));
            const double Bare=RockSpine*Smooth(.28,.61,Height)*(1.-Smooth(.78,1.05,Height));
            const double Powder=Smooth(.436,.72,Normal.Z+Scar+.09*Rim+(.193*Couloir-.218)*Exposure-.41*Bare);
            const double Face=Sat(.44+.58*(Normal|Across)+.34*Normal.Z+.84*Scar);
            const FColor StoneTint=Mix(Dye(0x14243e),Dye(0x7d777a),Face);
            const FColor Frost=Mix(Dye(0x7596bb),Dye(0xfff1de),Face*.83+.215*Rim);
            Vtx.Color=Mix(Dye(0x364f71),Mix(StoneTint,Frost,Powder),Smooth(-.03,.44,Height));
        }
    }

    // Plunging foliation, deliberately offset from the crest mesh. Build
    // each plate from the bed up, exposing a deeply shadowed joint and a
    // short snow brow. The lower apron is buried below the waterline.
    void Plate(FBatch& Rock,FBatch& Cap,V Base,V Facing,double Span,double Depth,
               double Height,double Rake,double Seed,bool Ice)
    {
        const V Across=Facing^Z;
        constexpr int32 Sides=8;
        constexpr double Width[]={1.52,1.04,.924,.877,.834,.712,.466};
        constexpr double Lift[]={-.24,.29,.734,.914,.935,.981,1.};
        V Rim[7][Sides];
        for(int32 I=0;I<Sides;++I)
        {
            const double Angle=Tau*I/Sides;
            const double U=FMath::Cos(Angle),Q=FMath::Sin(Angle);
            const double Fold=.126*FMath::Sin(Angle*3.+Seed)+.071*FMath::Cos(Angle*5.+Seed);
            const double Fall=(Ice?.045:.107)*(U*.79-Q*.461+Fold);
            for(int32 J=0;J<7;++J)
            {
                const double T=Lift[J];
                const double W=Width[J]*(1.+Fold);
                Rim[J][I]=Base+Across*(U*Span*W+Rake*Height*T)+Facing*(Q*Depth*W-.084*T*Height)
                    +Z*(Height*(T+Fall*Width[J])-(J==0?16.:0.));
            }
        }
        for(int32 I=0;I<Sides;++I)
        {
            const int32 Next=(I+1)%Sides;
            for(int32 J=0;J<6;++J)
            {
                const double FacingLight=Sat(.5+.366*FMath::Cos(Tau*(I+.5)/Sides)+.18*FMath::Cos(I*6.92+Seed));
                const FColor Ink=Ice?Mix(Dye(0x358fa9),Dye(0xa6ecf9),FacingLight):
                    Mix(Dye(0x303a50),Dye(0xad8d70),FacingLight);
                const FColor Upper=Mix(BlueSnow,Dye(0xffeddb),FacingLight);
                FBatch& Batch=J<4?Rock:Cap;
                Batch.Quad(Rim[J][I],Rim[J][Next],Rim[J+1][Next],Rim[J+1][I],J<4?Ink:Upper);
            }
            const uint32 Crown=Cap.Add(Base+Across*(Rake*Height)+Z*(1.027*Height)-Facing*(.084*Height),Z,Snow);
            Cap.Add(Rim[6][I],Z,BlueSnow);Cap.Add(Rim[6][Next],Z,Snow);
            Cap.ProcIndexBuffer.Append({Crown,Crown+2,Crown+1});
        }
    }

    // Bearings follow the camera on the harbour bend, the ice return,
    // the avalanche straight, and the coast beyond the terminal. The
    // intervening low passes keep long views of the northern lights.
    constexpr FRange Ranges[]={
        {-93.4,638.,368.,251.,207.,.738,.661,.19,1.14},
        {77.8,629.,249.,167.,214.,.632,.847,-.61,4.87},
        {4.7,732.,306.,168.,259.,.711,.473,.73,8.461},
        {162.1,641.,323.,182.,211.,.58,.778,-.19,10.94},
        {-47.8,778.,267.,164.,245.,.781,.561,-.42,14.53},
        {126.4,874.,311.,184.,308.,.598,.795,.49,18.16}
    };

    void Peaks(FBatch& Distant)
    {
        for(const FRange& M:Ranges)Massif(Distant,M);
    }

    void Cirques(FBatch& Granite,FBatch& Snowfield,FBatch& Seracs,int32 Part)
    {
        for(const FRange& M:Ranges)
        {
            if(int32(FMath::FloorToDouble((M.Heading+360.)/45.))%8!=Part)continue;
            const double A=M.Heading*Tau/360.;
            const V Facing(-FMath::Cos(A),-FMath::Sin(A),0.);
            const V Across=Facing^Z,Peak=-Facing*M.Distance;
            // Group the tilted stone panels into two projecting arms.
            // Breaks in the panels expose the underlying snow.
            for(double Side:{-1.,1.})
            {
                const double Lift=Side<0.?M.Left:M.Right;
                for(int32 I=0;I<8;++I)
                {
                    if((I==2&&Lift<.67)||(I==5&&Lift>.67))continue;
                    const double Seed=M.Seed+3.16*I+Side*.58;
                    const double T=I/7.;
                    const double U=Side*(.177+.416*T+.027*FMath::Sin(Seed*1.17));
                    const double Run=.178+.448*T+.059*FMath::Cos(Seed*1.75)+(M.Heading< -90.?.135*T:0.);
                    const V Shoulder=Peak+Across*(U*M.HalfSpan)+Facing*(Run*M.Depth);
                    const double High=M.Height*((M.Heading< -90.?.655:.775)-.298*T+.39*(Lift-.68)+.066*FMath::Cos(Seed*.52));
                    Plate(Granite,Snowfield,Shoulder,Facing,M.HalfSpan*(.086+.024*FMath::Sin(Seed)),
                          19.+7.4*FMath::Cos(.871*Seed),High,-Side*(.089+.036*FMath::Cos(Seed)),Seed,false);
                }
            }
            // The central icefall spans a narrow slot between the dark
            // buttresses. Vary the lip height and the depth of each serac.
            const bool Western=M.Heading< -90.;
            if(Western)
            {
                // A curved snow apron under the icefall hides the vertical
                // base where the tide glacier meets the valley floor.
                constexpr int32 Steps=19;
                for(int32 I=-54;I<=54;++I){
                    const double U=I/54.,CrossDistance=M.HalfSpan*U*.627;
                    const double Rise=U*U*(.107+.038*FMath::Sin(15.*U))+.039*FMath::Sin(U*6.6);
                    for(int32 J=0;J<=Steps;++J){
                        const double T=double(J)/Steps;
                        const double Chute=.017*FMath::Sin(U*23.+T*4.6)+.012*FMath::Sin(U*36.-T*7.7);
                        const double Path=U-.175*FMath::Sin(5.1*T+.31);
                        const double Groove=1.-Smooth(.014,.33,FMath::Abs(Path));
                        const double SlopeRibs=.048*FMath::Sin(U*14.-T*3.1)+.022*FMath::Cos(U*34.+T*7.4);
                        const double H=J==Steps?-14.:M.Height*((.334+Rise*.48+Chute*.69+SlopeRibs*.64-.082*Groove)*(1.-T*T)+.032*FMath::Sin(4.3*T)+.017*FMath::Cos(U*8.+T*9.));
                        const V P=Peak+Across*CrossDistance+Facing*(M.Depth*(.805+.568*T+.108*U*U))+Z*H;
                        const V Normal=(Z+Facing*(.39+.65*T)+Across*(.49*FMath::Sin(U*18.+T*6.)-.26*U)).GetSafeNormal();
                        const uint32 K=Snowfield.Add(P,Normal,Mix(Dye(0x739bb5),Snow,.69+.26*FMath::Sin(U*13.+T*4.)));
                        if(J&&I>-54)Snowfield.Ring(Steps,K,true);
                    }
                }
            }
            // A single ice tongue spills over the lip and breaks into
            // buttresses. Continuous sections meet at a shared rim.
            // Allocate detail to the fissures, not to buried rear faces.
            const int32 Segments=Western?152:46;
            constexpr int32 Rows=10;
            // Index the exposed ice grid so the sky reflection rolls across
            // the face instead of switching on each tessellation triangle.
            const uint32 FirstIce=Seracs.ProcVertexBuffer.Num();
            constexpr int IceRows=6;
            V Prev[Rows+1]{};
            for(int32 I=0;I<=Segments;++I)
            {
                const double U=double(I)*2./Segments-1.;
                const double Edge=Smooth(.66,1.,FMath::Abs(U));
                const double Compression=Western?1.68*FMath::Cos(11.9*U-.37)+.33*FMath::Sin(31.3*U):0.;
                const double Shift=M.Seed+U*(Western?33.8:14.2)+1.87*FMath::Sin(6.7*U+M.Seed)
                    +.37*FMath::Sin(19.*U+.9)+Compression;
                const double Slit=FMath::Square(1.-Smooth(.005,.63,FMath::Abs(FMath::Sin(Shift))));
                const double Crack=FMath::Abs(FMath::Sin(Shift*.45+U*6.11));
                // The main ice shelf tips down across the valley, then folds
                // towards the pass. The deep clefts continue through the lip.
                const double Drift=Western?.025*U+.019*FMath::Sin(4.2*U)-.054:0.;
                // Two pressure ridges broken by an oblique, recessed chute.
                const double Breach=Western?1.-Smooth(.022,.114,FMath::Abs(U-.236)):0.;
                const double Shelf=Western?.069*(1.-Smooth(.06,.244,FMath::Abs(U+.304)))
                    +.031*(1.-Smooth(.018,.138,FMath::Abs(U-.464)))-.061*Breach:0.;
                const double Tongue=Western?.036*FMath::Sin(5.1*U+.5)+.013*FMath::Cos(12.7*U)-.014:0.;
                const double Lip=.574-.118*U*U+.012*FMath::Sin(4.5*U+M.Seed)+.014*Crack+Tongue+Drift+Shelf;
                const double Nose=(Western?.869-.104*U:.64)-.119*U*U+.044*FMath::Cos(7.7*U+M.Seed);
                const double Off=U*M.HalfSpan*(Western?.447:.275);
                constexpr double Run[]={-.029,.086,.049,.028,.034,.021,-.021,-.112,-.229,-.346,-.51};
                constexpr double Lift[]={-.13,.297,.367,.411,.489,.554,.584,.60,.625,.674,.325};
                V P0=V::ZeroVector;
                for(int J=0;J<=Rows;++J){
                    const double Face=Smooth(0.,3.,J)*(1.-Smooth(6.,9.,J));
                    // Fissures follow local flow toward the toe, widening into
                    // the serac front. They close as the upper firn levels out.
                    const double Hollow=Smooth(0.,2.,J)*(1.-Smooth(5.,7.6,J));
                    const double Crevasse=1.-Smooth(.038,.746,FMath::Abs(FMath::Sin(Shift+.19*(J-5)*FMath::Sin(6.7*U))));
                    const double Fold=FMath::Sin(11.*U+.77*J+M.Seed);
                    const double Vein=1.-Smooth(.035,.65,FMath::Abs(FMath::Sin(1.39*Shift+.94*J+.6*Fold)));
                    const double Melt=(.31*Slit+.54*Crevasse*Crevasse+.24*Vein)*Hollow;
                    const double Toe=Western?.118*(1.-Smooth(1.,5.,J))*(.32+.68*FMath::Sin(7.6*U+.3)):0.;
                    const double Cut=.011*FMath::Sin(Shift*1.72+J*.64)+.013*FMath::Cos(Shift*.65-J*.86);
                    const double StepBack=Western?.013*FMath::Sin(Shift*.44+J*.37):0.;
                    // Sloping fracture plane intersects the cliff at different
                    // elevations. Its lower edge juts forward in broken steps.
                    const double Bend=J-3.42+1.23*U+.48*FMath::Sin(6.7*U);
                    const double Seam=Western?1.-Smooth(.04,1.25,FMath::Abs(Bend)):0.;
                    const double Overhang=Western?.082*(1.-Smooth(-.91,.37,Bend))-.066*Breach:0.;
                    const double H=Lift[J]+(Lip-.574)*Smooth(0.,5.,J)-.207*Edge+.017*Crack*Face+StepBack*Face-.094*Melt+.034*Smooth(6.,8.,J)+.019*Fold*Face;
                    const V P=Peak+Across*(Off+(J-5)*.57*FMath::Sin(Shift*.29))+Facing*(M.Depth*
                        (Nose+Run[J]+Cut*Face-.103*Melt+Toe+Overhang*Face))+Z*(M.Height*H);
                    if(J<IceRows|| (I&&J)){
                        const double ShoulderFrost=Smooth(.67,.96,FMath::Abs(U));
                        const double Shade=Sat(.55+.27*Crack-.85*Melt+.174*FMath::Sin(Shift*.91)+.077*(J-4)-.19*ShoulderFrost-.28*Seam-.19*Breach);
                        const double Blue=Sat(Shade-.21*Vein*Hollow+.16*Fold);
                        const FColor Ink=J<6?Mix(Dye(0x052a46),Dye(0xb2edee),Blue):
                            Mix(Dye(0x85a4c7),Dye(0xfff6e8),Sat(Shade+.22));
                        if(J<IceRows)
                        {
                            const uint32 K=Seracs.Add(P,Facing,Ink);
                            if(I&&J)Seracs.Link(K-IceRows-1,K-IceRows,K,K-1);
                        }
                        else Snowfield.Quad(Prev[J-1],Prev[J],P,P0,Ink);
                    }
                    if(J)Prev[J-1]=P0;
                    P0=P;
                    if(J==Rows)Prev[J]=P;
                }
            }
            auto IcePoint=[&](int32 I,int32 J)->FProcMeshVertex&{
                return Seracs.ProcVertexBuffer[FirstIce+IceRows*FMath::Clamp(I,0,Segments)+FMath::Clamp(J,0,IceRows-1)];
            };
            for(int32 I=0;I<=Segments;++I)for(int32 J=0;J<IceRows;++J)
            {
                auto& Vertex=IcePoint(I,J);
                const V D=IcePoint(I+1,J).Position-IcePoint(I-1,J).Position;
                const V Climb=IcePoint(I,J+1).Position-IcePoint(I,J-1).Position;
                V Normal=(Climb^D).GetSafeNormal(1.e-9,Facing);
                if((Normal|Facing)<0.)Normal=-Normal;
                Vertex.Normal=(Normal+Facing*.24).GetSafeNormal(1.e-9,Facing);
                Vertex.Tangent=FProcMeshTangent((Z^Vertex.Normal).GetSafeNormal(1.e-9,Across),false);
            }
        }
    }
}
