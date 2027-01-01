// Broken harbour pack and snow-covered granite, in metres. Only the static
// shore receives large overhangs. Smaller pans share the drift-ice batches.
namespace PolarShoreArt
{
    // Reject the whole swept footprint. A drifting pan can translate 31 cm.
    bool Offshore(V P,double Radius)
    {
        double Side=0.;
        const double T=Project(P*100.,Side)/LengthCM;
        const double Gap=Side>0.&&T>.124&&T<.326?36.8:12.26;
        return FMath::Abs(Side)*.01>Gap+Radius+.83;
    }

    // One fractured slab. The top and the walls share the same clipped
    // polygon, but separate normals keep the pale crust above the blue side.
    void Pan(FBatch& B,V P,double Width,double Depth,double H,int M,double Angle,double Seed)
    {
        const V Along(FMath::Cos(Angle),FMath::Sin(Angle),0.),Cross=Z^Along;
        const bool Large=Width>1.92;
        const double Lean=.164*FMath::Cos(Seed*8.4);
        const double Bearing=Seed*.763;
        const double Hardness=.5+.5*FMath::Cos(Seed*3.48);
        const uint32 Lid=B.Add(P+Z*(H*1.012),Z,Dye(0xc3e5f4));
        uint32 Last=0;
        for(int I=0;I<=M;++I)
        {
            const double A=Tau*(I%M)/M;
            const double Rip=.09*FMath::Cos(3.*A+Seed)+.074*FMath::Sin(5.*A-Seed);
            const double Notch=FMath::Square(Sat((FMath::Cos(4.*A+Seed)-.78)*4.54));
            // Two oblique fracture planes bevel a weathered floe.
            const double Edge0=(.62+.23*Hardness)/FMath::Max(.25,FMath::Cos(A-Bearing));
            const double Edge1=(.77-.18*Hardness)/FMath::Max(.25,FMath::Sin(Bearing-A-.48));
            const double Horizontal=FMath::Min(.97+Rip-.168*Notch,FMath::Min(Edge0,Edge1));
            const V D=Along*FMath::Cos(A)+Cross*FMath::Sin(A);
            const V Offset=(Along*(FMath::Cos(A)*Width)+Cross*(FMath::Sin(A)*Depth))*Horizontal;
            const double Top=H*(1.+Lean*FMath::Cos(A)+.094*FMath::Sin(5.*A+Seed)-.138*Notch);
            const FColor Blue=Mix(Dye(0x3496ad),Dye(0x95d4db),.48+.38*FMath::Cos(Seed+A*3.1));
            const uint32 K=B.Add(P+Offset*.964-Z*.41,D,Dye(0x1b5b73));
            B.Add(P+Offset+Z*(Top*.76),D,Blue);
            B.Add(P+Offset*.984+Z*(Top*.91),(D+Z*.42).GetSafeNormal(),Dye(0xc4e8f4));
            const V Tilt=(Z-D*((Top-H)/FMath::Max(.18,Offset.Size()))).GetSafeNormal();
            const uint32 Upper=B.Add(P+Offset*(.91-.052*Notch)+Z*Top,Tilt,Mix(BlueSnow,Snow,.45+.54*Hardness));
            // The previous profile can be separated by one or more
            // fissure quads. Never use a constant stride across the marks.
            const uint32 Prev=Last;
            Last=K;
            if(!I)continue;
            for(uint32 J=0;J<3;++J)B.Link(Prev+J,K+J,K+J+1,Prev+1+J);
            B.ProcIndexBuffer.Append({Lid,Upper,Prev+3});
            if(!Large||I%3!=1)continue;
            // Each hairline lies on the triangle it crosses. One branch
            // follows the fracture onto the dark, submerged vertical face.
            auto Vtx=[&](uint32 J){return B.ProcVertexBuffer[J].Position*.01;};
            const V Left=Vtx(Prev+3),Right=Vtx(Upper);
            const V End=FMath::Lerp(Left,Right,.46)+Z*.008;
            const V Tangent=(Right-Left).GetSafeNormal();
            const V Stem=FMath::Lerp(End,Vtx(Lid)+Z*.009,.53);
            B.Quad(End-Tangent*.031,End+Tangent*.031,Stem+Tangent*.012,Stem-Tangent*.014,Dye(0x74afc1));
            const V Face=Vtx(K+1),Toe=FMath::Lerp(Vtx(K),Face,.53);
            const V Lateral=FMath::Lerp(Vtx(Prev+1),Face,.959)-Face;
            const V Bias=D*.014;
            B.Quad(Face+Bias,Face+Lateral+Bias,Toe+Lateral*.31+Bias,Toe+Bias,Dye(0xccecf3));
        }
    }

    // Small fragments collect in lee pockets along both sides of the hull.
    // The local stream never changes the placement of dock or forest props.
    void Wake(FBatch& Ice)
    {
        const V Origin(89.,-177.,0.);
        const V Along=V(-1.,-.094,0.).GetSafeNormal(),Cross=Z^Along;
        FRandomStream Rng(922856);
        // Wind rows curve around the bow. Areas of open water separate
        // rafts of large slabs, overturned blocks and fine brash ice.
        struct FPool { double A,B,Length,Beam,Heading; int Count; };
        constexpr FPool Pools[]={{68.,-22.,16.,7.,.34,61},{49.,-34.,9.,7.,-.81,31},
            {18.,-22.,15.,7.6,-.48,46},{-17.,-31.,14.,9.,.73,35},
            {-51.,-21.,16.,4.7,-.12,47},{-69.,26.,11.,6.,-.27,26},
            {53.,25.,13.,8.,.55,36},{-18.,24.,16.,6.,.14,31}};
        TArray<V> Placed;
        for(const auto& Pool:Pools)
        {
            const V F=Along*FMath::Cos(Pool.Heading)+Cross*FMath::Sin(Pool.Heading),R=Z^F;
            const V Centre=Origin+Along*Pool.A+Cross*Pool.B;
            for(int J=0;J<Pool.Count;++J)
            {
                const double Q=J*2.399963+Rng.GetFraction()*.59;
                const double Radius=FMath::Sqrt((J+.4)/Pool.Count);
                const V P=Centre+(F*(Pool.Length*FMath::Cos(Q))+R*(Pool.Beam*FMath::Sin(Q)))*Radius;
                const double W=(J==0?2.54:J<6?1.28:.18)+Rng.GetFraction()*(J<6?1.68:.87);
                if(FMath::Abs((P-Origin)|Cross)<16.44+W*1.23||!Offshore(P,W*1.23))continue;
                if(Placed.ContainsByPredicate([&](const V& Other){return V::DistSquared2D(Other,P)<FMath::Square(.93*(W+Other.Z));}))continue;
                Placed.Emplace(P.X,P.Y,W);
                const double Press=Rng.GetFraction();
                const double Thick=.072+W*(.117+.116*Press)+(Press>.83?.29:0.);
                Pan(Ice,P,W,W*(.37+.54*Rng.GetFraction()),Thick,W>1.3?11:7,
                    Pool.Heading+.257+.83*FMath::Sin(J*.73),Q+.13*Pool.B);
            }
        }
    }

    // A continuous shelf meanders along the bend. Its face sits beyond the
    // 36.8 m guardrail. Broken-off pieces fit into the deeper re-entrants.
    void Shelf(FBatch& Ice,FBatch& Caps)
    {
        constexpr int Count=182;
        for(int I=0;I<=Count;++I)
        {
            const double T=.178+.105*I/Count;
            const double A=I*.117;
            const double Cove=.5+.5*FMath::Sin(A+1.16*FMath::Cos(A*1.72));
            const double Roll=.5+.5*FMath::Sin(I*.47+.78*FMath::Cos(1.81*A));
            const double Chip=FMath::Square(Sat(.55+.55*FMath::Sin(I*1.199)));
            const double Side=39.72+6.85*Cove+1.73*Roll+.45*Chip;
            const double Blend=Smooth(0.,13.,double(I))*(1.-Smooth(Count-13.,Count,double(I)));
            const double H=Blend*(1.64+.57*Roll+.42*Cove-.19*Chip)-(1.-Blend)*.8;
            const double Edge=.33+.44*Chip+.19*FMath::Cos(I*.73);
            const double Depth=58.-Side;
            const double Offsets[]={.67,.04,.18*Chip,.07,.29,.88,2.4,.51*Depth,Depth,Depth+.92};
            const double Levels[]={-1.6,.24*H,.59*H,H-.33,H-.09,H,H+.07,H+.34*Roll,H-.93,-1.69};
            const FColor IceTints[]={Dye(0x143952),Dye(0x276d85),Dye(0x58a7bd),Dye(0x94dbe7),
                                     Dye(0xc8ecf1),Snow,Dye(0xcce6f8),BlueSnow,BlueSnow,Slate};
            const V F=Rotation(T*LengthCM).Vector().GetSafeNormal2D(),D=Z^F;
            for(int J=0;J<10;++J)
            {
                const V Q=At(T,Side+Offsets[J]);
                const V Normal=(-D+F*(.27*FMath::Sin(I*.83))+Z*(J<3?.16:J==3?.57:J==4?1.32:9.)).GetSafeNormal();
                const double Streak=J<4?.08+.39*Chip:.05*Roll;
                const FColor Tint=Mix(IceTints[J],Dye(0x62a0b7),Streak);
                const uint32 K=Ice.Add(V(Q.X,Q.Y,Levels[J]),Normal,Tint);
                if(I&&J)Ice.Ring(9,K,true);
            }
            // Lobes of windblown snow taper out above bare strata.
            const double Drift=Blend*Smooth(.17,.95,Roll+.26*FMath::Sin(.73*A));
            const double Xs[]={-.12,-.16,.01,.38,1.19,2.44,4.6};
            const double Heights[]={-.42,-.24,.04,.22,.52,.34,-.51};
            for(int J=0;J<7;++J)
            {
                const V Q=At(T,Side+Xs[J]+1.8-1.67*Drift);
                const double Top=H-.28+.36*Drift+Heights[J]*(.42+.71*Edge);
                const V Normal=(D*(J<2?-1.:J<4?-.53:.28)+Z*(J<2?.13:1.)).GetSafeNormal();
                const uint32 K=Caps.Add(V(Q.X,Q.Y,Top),Normal,Mix(BlueSnow,Snow,Sat(J*.31)));
                if(I&&J)Caps.Ring(6,K,true);
            }
        }
        // Finish the continuous grid before appending independent plates.
        for(int I=7;I<=Count-7;++I)
        {
            const double T=.178+.105*I/Count;
            const double A=I*.117;
            const double Cove=.5+.5*FMath::Sin(A+1.16*FMath::Cos(A*1.72));
            const double Roll=.5+.5*FMath::Sin(I*.47+.78*FMath::Cos(1.81*A));
            const double Chip=FMath::Square(Sat(.55+.55*FMath::Sin(I*1.199)));
            const double Side=39.72+6.85*Cove+1.73*Roll+.45*Chip;
            const V F=Rotation(T*LengthCM).Vector().GetSafeNormal2D(),D=Z^F;
            if(Cove>.47&&I%5==1)
            {
                const V Q=At(T,Side-3.);
                const double W=.74+1.26*Roll;
                if(!Offshore(V(Q.X,Q.Y,0.),W*1.2+.67))continue;
                Pan(Ice,{Q.X,Q.Y,0.},W,W*.74,.31+.57*Chip,9,A,2.*A);
                for(double Sign:{-1.,1.})
                    Pan(Ice,V(Q.X,Q.Y,0.)+F*(Sign*W*1.55)-D*.59,W*.31,W*.19,.22+.17*Roll,6,A+Sign,I);
            }
        }
    }

    // A fractured granite flank with a separate overhanging pillow of
    // windblown snow. Carry the underside back into the rock at every angle.
    void Granite(FBatch& Rock,FBatch& Cap,V Base,V F,double Width,double Depth,double H,double Seed)
    {
        constexpr int Count=20;
        const V R=Z^F;
        const double Lean=.147*FMath::Sin(Seed*7.7);
        const uint32 Apex=Cap.Add(Base+Z*(H*1.065)+F*(Width*Lean),Z,Snow);
        for(int I=0;I<=Count;++I)
        {
            const double A=Tau*(I%Count)/Count;
            const double U=FMath::Cos(A),W=FMath::Sin(A);
            const double Rib=.13*FMath::Cos(3.*A+Seed)+.083*FMath::Sin(5.*A-Seed);
            const double Cleft=FMath::Square(Sat(.32+.73*FMath::Sin(4.*A+Seed*3.)));
            const double Sweep=1.+Rib-.21*Cleft;
            const double Dip=.085*U+.09*W+.12*Rib;
            const double Fall=FMath::Square(Sat(.52+.48*FMath::Cos(5.*A+.92*Seed)));
            const double Lip=.676+.082*FMath::Cos(A*2.+Seed)-.117*Fall;
            const V Out=(F*(U*Depth)+R*(W*Width)).GetSafeNormal();
            const V Axis=F*(U*Width)+R*(W*Depth);
            const double Hinge=.184+.068*FMath::Cos(2.*A+Seed);
            const double Relief[]={-.57,Hinge,Hinge+.173,.54+.031*Rib,.735+.082*Rib,.847+.089*Rib};
            const double Foot[]={1.06,1.01,.954,.788,.49,.19};
            const FColor Bed[]={Dye(0x263346),Dye(0x484755),Dye(0x6a6770),Dye(0x806e67),Slate,Slate};
            for(int J=0;J<6;++J)
            {
                const double T=Relief[J];
                const V P=Base+Axis*(Foot[J]*Sweep)+F*(Lean*Width*T)+Z*(H*(T+Dip*(1.-T)));
                const V Nrm=(Out+Z*(J<2?.13:J<4?.45:.85)+F*(.27*Rib-.4*Cleft)).GetSafeNormal();
                const uint32 K=Rock.Add(P,Nrm,Mix(Bed[J],Dye(0x2d3646),.21+.53*Cleft));
                if(I&&J)Rock.Ring(5,K,true);
            }
            const double Radii[]={.49,.805,.899,.856,.685,.49,.263};
            const double Rise[]={Lip-.149,Lip-.127,Lip-.029,Lip+.066,.859,.968,1.039};
            for(int J=0;J<7;++J)
            {
                const double T=Rise[J];
                const double B=Radii[J]*FMath::Lerp(Sweep,1.,.34+.31*T);
                const V P=Base+F*(Lean*Width*T)+Axis*B+Z*(H*(T+Dip*(1.-T)));
                const double Slope[]={-.83,-.46,.02,.71,1.21,2.1,4.92};
                const V Nrm=(Out+Z*Slope[J]).GetSafeNormal();
                const uint32 K=Cap.Add(P,Nrm,Mix(Dye(0x788da6),Snow,Sat(.04+.25*J+.27*Rib)));
                if(I&&J)Cap.Ring(6,K,true);
                if(I&&J==6)Cap.ProcIndexBuffer.Append({Apex,K,K-7});
            }
        }
    }
}
