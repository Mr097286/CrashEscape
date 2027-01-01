// Included inside CRFoundryScenery::Detail. Static batches are authored in
// centimetres in the final road frame. None of these meshes can block a car.
struct FPassDetails
{
    FCRNorwaySpruce Forest;
    explicit FPassDetails(AActor* Owner):Forest(Owner,false){}
    static constexpr uint32 Iron=0x293547,Steel=0x627285,Ochre=0xe49d39;
    struct FStrip
    {
        FProcMeshSection Mesh;
        uint32 Point(FVector P,FVector Normal,uint32 Ink,double Gain=1.)
        {
            const uint32 V=Mesh.ProcVertexBuffer.Num();
            auto& Vertex=Mesh.ProcVertexBuffer.AddDefaulted_GetRef();
            Vertex.Position=P;Vertex.Normal=Normal;
            const FVector Basis=FMath::Abs(Normal.Z)<.9?FVector::UpVector:FVector::RightVector;
            Vertex.Tangent=FProcMeshTangent((Basis^Normal).GetSafeNormal(),false);
            auto Colour=FLinearColor::FromSRGBColor(FColor(uint8(Ink>>16),uint8(Ink>>8),uint8(Ink)))*float(Gain);
            Colour.A=1.f;Vertex.Color=Colour.ToFColor(false);
            Mesh.SectionLocalBox+=P;
            return V;
        }
        void Face(FVector P,FVector A,FVector B,uint32 Ink)
        {
            const FVector N=(A^B).GetSafeNormal();
            const uint32 K=Point(P-A-B,N,Ink);
            Point(P-A+B,N,Ink);Point(P+A+B,N,Ink);Point(P+A-B,N,Ink);
            Mesh.ProcIndexBuffer.Append({K,K+1,K+2,K,K+2,K+3});
        }
        void Box(FVector P,FVector A,FVector B,FVector C,uint32 Ink)
        {
            if(((A^B)|C)<0.)A=-A;
            Face(P+A,B,C,Ink);Face(P-A,C,B,Ink);
            Face(P+B,C,A,Ink);Face(P-B,A,C,Ink);
            Face(P+C,A,B,Ink);Face(P-C,B,A,Ink);
        }
        void Bar(FVector A,FVector B,double Radius,uint32 Ink)
        {
            const FQuat Q=(B-A).ToOrientationQuat();
            Box((A+B)*.5,(B-A)*.5,Q.GetAxisY()*Radius,Q.GetAxisZ()*Radius,Ink);
        }
        void Sleeve(FVector A,FVector B,double Radius,uint32 Ink)
        {
            const FQuat Q=(B-A).ToOrientationQuat();
            const uint32 First=Mesh.ProcVertexBuffer.Num();
            constexpr uint32 Sides=12;
            for(uint32 I=0;I<Sides;++I)
            {
                const double T=I*(2.*UE_DOUBLE_PI/Sides);
                const FVector N=Q.GetAxisY()*FMath::Cos(T)+Q.GetAxisZ()*FMath::Sin(T);
                Point(A+Radius*N,N,Ink);Point(B+Radius*N,N,Ink);
                const uint32 J=First+2*I,K=First+2*((I+1)%Sides);
                Mesh.ProcIndexBuffer.Append({J,J+1,K+1,J,K+1,K});
                if(I>1)Mesh.ProcIndexBuffer.Append({First,J-2,J,First+1,J+1,J-1});
            }
        }
        // Rounded bevels around jointed faces. Bury the foot in the triangle
        // sampled below and close the top with a fan above the last shoulder.
        void Lobe(FVector P,double R,double H,double Seed,uint32 Ink)
        {
            if(FVector::DistSquared2D(P,FVector(-21500.,-15300.,0.))<FMath::Square(890.)&&R>32.){H*=.22;R*=.48;}
            constexpr uint32 N=8;
            constexpr double Heights[]={-.68,.18,.72,.84};
            const uint32 First=Mesh.ProcVertexBuffer.Num();
            for(int J=0;J<4;++J)for(uint32 I=0;I<N;++I)
            {
                const double T=Seed+UE_DOUBLE_PI*2.*I/N;
                const double Step=FMath::Sin(3.*T+Seed)+.47*FMath::Sin(T*5.+Seed*3.1);
                const FVector Radial(FMath::Cos(T),FMath::Sin(T),0.);
                const double Extent=J==0?.64:J==1?1.:J==2?.91:.61;
                FVector Offset=Radial*(R*Extent*(1.+.139*Step));
                Offset.X+=.12*R*Heights[J]*FMath::Sin(Seed);
                Offset.Y*=.82;
                Offset.Z=H*(Heights[J]+.084*Step+.065*FMath::Cos(T*2.+J));
                const auto Normal=(Radial+FVector::UpVector*(J==3?1.7:J==2?.59:.16)).GetSafeNormal();
                const uint32 K=Point(P+Offset,Normal,Ink,.53+.17*J+.08*Step);
                if(J==0)continue;
                const uint32 L=I==N-1?K-(N-1):K+1;
                Mesh.ProcIndexBuffer.Append({K-N,K,L-N,L-N,K,L});
            }
            const uint32 Cap=Point(P+FVector::UpVector*H,FVector::UpVector,Ink,1.1);
            for(uint32 I=0;I<N;++I)
            {
                const uint32 A=First+I,B=First+(I+1)%N;
                Mesh.ProcIndexBuffer.Append({Cap,B+3*N,A+3*N});
                if(I>0&&I<N-1)Mesh.ProcIndexBuffer.Append({First,A,B});
            }
        }
        // T_Plate_11 contains the individual leaf silhouettes. Curve the
        // painted surface around the branch instead of a flat cross or an
        // opaque ball, and darken where the leaf stalks meet the branch.
        void Spray(FVector Root,double Radius,double Height,double Phase,uint32 Ink,bool Low=false,bool Grass=false,
                   double Droop=0.)
        {
            const FVector Z=FVector::UpVector;
            const FVector F(FMath::Cos(Phase),FMath::Sin(Phase),0.);
            const FVector R=Z^F;
            const int32 Count=Low?2:3;
            const double Breeze=Grass?.25+.17*FMath::Sin(.0023*Root.X-.0018*Root.Y):0.;
            for(int32 I=0;I<=Count;++I)
            {
                const double U=double(I)/Count;
                const double X=U*2.-1.;
                const double Skew=.18*FMath::Sin(Phase+X*2.)+.13*FMath::Sin(7.*Phase+I*.71);
                for(int J=0;J<2;++J)
                {
                    const double Bend=(1.-X*X)*.27+Skew*.3;
                    FVector P=Root+R*(Radius*(X*(J?1.:.77)+J*.09))
                        +F*(Radius*(Bend+J*(Low?.43:.28)))+Z*(Height*J*(1.+Skew));
                    if(Grass&&J)
                    {
                        // Wind-swept seed heads lean together across a bank. The
                        // curved apex tapers independently of the planted base.
                        P+=Height*(FVector(.91,-.41,0.)*Breeze-Z*.21*X*X)-F*(Radius*.25);
                    }
                    if(Droop>0.)
                    {
                        // Only the distant ridge firs. Lower the left and right
                        // tips independently and tuck the raised shoots inward.
                        const double Fall=Droop*X*X*(1.+.23*X*FMath::Sin(Phase*2.7));
                        P-=Z*Fall*(J?1.:.65)+R*(Radius*X*(J?.19:-.14));
                    }
                    const uint32 K=Point(P,(F+R*(X*.75)+Z*(Grass?.78:.41)).GetSafeNormal(),Ink,J?1.+Skew:.29);
                    Mesh.ProcVertexBuffer[K].UV0={U,1.-J};
                    if(I&&J)Mesh.ProcIndexBuffer.Append({K-3,K-2,K-1,K-1,K-2,K});
                }
            }
        }
        // Soft contact patch fitted to the same triangle as the planting.
        void Contact(FVector Root,FVector N,double Radius,double Phase)
        {
            FVector R(FMath::Cos(Phase),FMath::Sin(Phase),0.);
            R=(R-N*(N|R)).GetSafeNormal();
            const FVector F=N^R;
            const auto Start=Mesh.ProcVertexBuffer.Num();
            for(int I=0;I<4;++I)
            {
                const double U=I%2,V=I/2;
                const auto K=Point(Root+N*2.7+Radius*(R*(2.*U-1.)+F*(1.44*V-.72)),N,0xffffff);
                auto& Vertex=Mesh.ProcVertexBuffer[K];
                Vertex.UV0={U,V};Vertex.Color.A=94;
            }
            const uint32 K=Start;
            Mesh.ProcIndexBuffer.Append({K,K+2,K+1,K+1,K+2,K+3});
        }
        void Mount(AActor* Owner,FName ID,UMaterialInterface* Material,float Range,bool bCasts=true)
        {
            if(!Material||Mesh.ProcIndexBuffer.IsEmpty())return;
            auto* Part=NewObject<UProceduralMeshComponent>(Owner,ID,RF_Transient);
            Part->SetMobility(Owner->GetRootComponent()->Mobility);
            Part->SetupAttachment(Owner->GetRootComponent());
            Part->SetCollisionProfileName(TEXT("NoCollision"));
            Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Part->SetGenerateOverlapEvents(false);Part->SetCanEverAffectNavigation(false);
            Part->SetReceivesDecals(false);Part->SetCastShadow(bCasts);
            Part->bAffectDistanceFieldLighting=false;Part->bAffectDynamicIndirectLighting=false;
            Part->SetCullDistance(Range);
            Mesh.bEnableCollision=false;
            Part->SetMaterial(0,Material);Part->SetProcMeshSection(0,Mesh);Part->RegisterComponent();
        }
    };
    struct FVerge { FStrip Scree,Shrubs,Grass,Flowers; };
    // Each exported tree consists of three intersecting pictures. A few are
    // split between two mesh sections. Recover their common foot per triangle
    // so the whole silhouette can be replaced, even at a section boundary.
    FStrip Boughs,Canopy,Contacts;
    bool ScanUnderstory=false;
    TSet<FIntVector> Roots;
    // A compact influence field sampled only at terrain vertices. Use the
    // same projected coordinates across adjoining FPM chunks and the grid
    // midpoints created by Meadow. Nothing here changes the collision mesh.
    TMultiMap<FIntPoint,FVector> LeafFall;
    static FIntPoint CoverCell(FVector P)
    {
        return {FMath::FloorToInt32(P.X/1100.),FMath::FloorToInt32(P.Y/1100.)};
    }
    // Place locally clustered, bent sprays on the final ground triangles.
    // Foliage, weather and mesh generation never share a random stream.
    FRandomStream GrassStream{389162};
    void Wildflowers(const FProcMeshSection& Terrain,bool Shoulder)
    {
        const auto& Indices=Terrain.ProcIndexBuffer;
        const FVector Scale(CRFoundryRoadside::PlanScale,CRFoundryRoadside::PlanScale,1.);
        const auto Next=[this](){return double(GrassStream.GetFraction());};
        const FVector Up=FVector::UpVector;
        for(int I=0;I+2<Indices.Num();I+=3){
            const auto Ground=[&](int Q){return Terrain.ProcVertexBuffer[Indices[I+Q]].Position*Scale;};
            const FVector A=Ground(0),B=Ground(1),C=Ground(2),Nrm=(C-A)^(B-A);
            if(Nrm.Z<1200.||Nrm.Z*Nrm.Z<.53*Nrm.SizeSquared())continue;
            const FVector P=(A+B+C)/3.;
            const FVector Slope=Nrm.GetSafeNormal();
            double Lane=0.;
            const double Along=CRFoundryRoad::Project(P,Lane),T=Along/CRFoundryRoad::Length();
            const double Offset=FMath::Abs(Lane);
            if(T<.073||T>.916||(T>.193&&T<.326)||(T>.395&&T<.548)||
                (T>.614&&T<.709)||(T>.787&&T<.876)||(T>.54&&T<.61&&Lane>0.)||
                Offset<1280.||Offset>7600.||P.Z<CRFoundryRoad::Point(Along).Z-1860.)continue;
            const bool Orchard=FVector::DistSquared2D(P,FVector(-23000.,-15740.,441.))<FMath::Square(2210.);
            const double Density=Orchard?1.24:(Offset<2540.?.59:.15);
            const int Samples=FMath::Min(190,FMath::FloorToInt32(.00005*Nrm.Z*Density+Next()));
            auto& Strip=Verge[FMath::Clamp(int(T*10.),0,9)].Flowers;
            for(int J=0;J<Samples;++J)
            {
                double U=Next(),W=Next();
                if(U+W>1.){U=1.-U;W=1.-W;}
                const FVector Base=A+(B-A)*U+(C-A)*W;
                const double Swale=.47*FMath::Sin(Base.X*.0077+Base.Y*.011)+.32*FMath::Cos(Base.Y*.016-Base.X*.003)
                                +.22*FMath::Sin(.028*Base.X-.023*Base.Y);
                if(Swale<-.28+Next()*.47)continue;
                double SideDist=0.;
                const double At=CRFoundryRoad::Project(Base,SideDist)/CRFoundryRoad::Length();
                if(FMath::Abs(SideDist)<1340.||FMath::Abs(At-T)>.012||
                   (At>.393&&At<.548)||(At>.611&&At<.707))continue;
                const double Field=FMath::Sin(Base.X*.0091-Base.Y*.0132)*FMath::Cos(Base.Y*.0058);
                const int Cell=Field>.61&&Next()<.62?3:Field<-.48&&Next()<.49?2:Next()<.24?0:1;
                const double H=(Orchard?42.:Shoulder?40.:54.)*(.81+.78*Next()+.24*Swale);
                const double Width=H*(.63+.28*Next());
                const double Angle=Next()*6.2831853;
                const double Tint=.69+Next()*.30;
                const FVector Bend=FVector(.15+.11*Swale,-.07+.10*Field,1.)*H;
                const int Sprays=Orchard||Offset<2300.?2:1;
                for(int Q=0;Q<Sprays;++Q){
                    const double Az=Angle+Q*1.711;
                    FVector Across(FMath::Cos(Az),FMath::Sin(Az),0.);
                    Across.Z=-(Across|Slope)/Slope.Z;
                    const FVector Root=Base-Up*7.+Across*(Q*.22*Width);
                    const int Tile=Q==0?Cell:Cell>1?1:0;
                    for(int R=0;R<2;++R)for(int K=-1;K<=1;K+=2){
                        const FVector Pos=Root+Across*(K*Width)+Bend*(R*(1.-Q*.21));
                        const uint32 Vtx=Strip.Point(Pos,(Up*.86+Slope*.55+Across*(K*.34)).GetSafeNormal(),
                            Cell==0?0xf9ffdc:0xffffed,Tint*(R?1.31:.78));
                        Strip.Mesh.ProcVertexBuffer[Vtx].UV0=FVector2D(.5*(Tile%2)+(K<0?.002:.498),.5*(Tile/2)+(R?.002:.498));
                        if(R&&K>0)Strip.Mesh.ProcIndexBuffer.Append({Vtx-3,Vtx-1,Vtx-2,Vtx-2,Vtx-1,Vtx});
                    }
                }
            }
        }
    }
    void PaintWoodland(FProcMeshSection& Terrain,bool Shoulder)
    {
        constexpr double XY=CRFoundryRoadside::PlanScale;
        const FVector Scale(XY,XY,1.);
        for(auto& V:Terrain.ProcVertexBuffer)
        {
            const FVector P=V.Position*Scale;
            const auto Cell=CoverCell(P);
            double Cover=0.;
            for(int I=-1;I<=1;++I)for(int J=-1;J<=1;++J)
            {
                const FIntPoint Key(Cell.X+I,Cell.Y+J);
                for(auto It=LeafFall.CreateConstKeyIterator(Key);It;++It)
                {
                    const auto Delta=It.Value()-P;
                    const double D=Delta.SizeSquared2D()+Delta.Z*Delta.Z*.84;
                    Cover=FMath::Max(Cover,1.-FMath::SmoothStep(8800.,980000.,D));
                }
            }
            if(Shoulder)
            {
                double Side=0.;
                CRFoundryRoad::Project(P,Side);
                // Gravel is concentrated at the foot of the guardrail.
                const double Dirt=1.-FMath::SmoothStep(1310.,2510.,FMath::Abs(Side));
                V.Color.R=uint8(110.+145.*Dirt);
                V.Color.G=103;
            }
            V.Color.B=uint8(255.*Cover);
        }
    }
    static FVector Cardinal(double Angle){return {FMath::Cos(Angle),FMath::Sin(Angle),0.};}
    static void Shade(FProcMeshSection& Terrain,bool Pine)
    {
        for(auto& V:Terrain.ProcVertexBuffer)
        {
            const double T=FMath::Clamp(V.UV0.Y,0.,1.);
            const double Light=1.-T*(Pine?.31:.28)+.081*FMath::Sin(.0021*V.Position.Y+.004*V.Position.X);
            auto Channel=[&](uint8 C,double Scale){return uint8(FMath::Clamp(C*Scale,0.,255.));};
            V.Color.R=Channel(V.Color.R,Light*(Pine?1.09:1.04));
            V.Color.G=Channel(V.Color.G,Light*1.08);
            V.Color.B=Channel(V.Color.B,Light*1.17);
        }
    }

    // A continuous fluted taper through three stations. The ends are buried
    // in the parent branch and crown. No extra caps or submeshes per twig.
    void Limb(FVector A,FVector B,FVector C,double R,double Bend,double Tip,
              uint32 Sides,uint32 Bark,double Phase)
    {
        const FVector Axis=(C-A).GetSafeNormal();
        const FVector Across=(Axis^(FMath::Abs(Axis.Z)<.84?FVector::UpVector:FVector::RightVector)).GetSafeNormal();
        const FVector Along=Axis^Across;
        for(uint32 J=0;J<3;++J)
        {
            const FVector Centre=J==0?A:J==1?B:C;
            const double Size=J==0?R:J==1?Bend:Tip;
            const uint32 First=Boughs.Mesh.ProcVertexBuffer.Num();
            for(uint32 K=0;K<Sides;++K)
            {
                const double Angle=Phase+2.*UE_DOUBLE_PI*K/Sides+.22*J;
                const auto N=Across*FMath::Cos(Angle)+Along*FMath::Sin(Angle);
                const double Ridge=FMath::Sin(Angle*3.+Phase);
                Boughs.Point(Centre+N*(Size*(1.+.13*Ridge)),N,Bark,.78+.19*Ridge+.12*J);
            }
            if(J)for(uint32 K=0;K<Sides;++K)
            {
                const uint32 U=First+K,V=First+(K+1)%Sides;
                Boughs.Mesh.ProcIndexBuffer.Append({U-Sides,U,V,V,V-Sides,U-Sides});
            }
        }
    }
    // Each limb carries a shaded central fan and staggered sprays. No
    // opaque polygon under the alpha cut-outs, even looking up the slope.
    void Crown(FVector P,double R,double H,double Angle,uint32 Colour,bool Pine,bool Full)
    {
        const auto Up=FVector::UpVector;
        const int Plumes=Full?8:6;
        for(int J=0;J<Plumes;++J)
        {
            const double Phase=Angle+J*2.39996;
            const auto D=Cardinal(Phase);
            const bool Core=J<2;
            const double Extent=Core?.08:.51+.14*FMath::Cos(3.*Phase);
            const double Width=R*(Core?1.13:.85+.14*FMath::Cos(3.*Phase));
            const double Height=H*(Core?1.82:1.26+.29*FMath::Sin(Phase*2.6));
            const auto Foot=P+D*(R*Extent)-Up*(H*(Core?.69:.52+.13*FMath::Cos(2.4*Phase)));
            const uint32 Tint=Pine?(J%2?0x619c73:0x54906b):(J%3==0?0xc1ca72:J%3==1?0xbed077:0xe9be62);
            Canopy.Spray(Foot,Width,Height,Phase+.36,Core?Colour:Tint,true);
        }
    }
    void Timber(FVector P,double H,double W,double Y,double Phase,bool Pine,bool Full,bool Medium)
    {
        const auto Z=FVector::UpVector,D=Cardinal(Phase),R=Z^D;
        const double Lean=Pine?.024:.102+.044*FMath::Cos(2.4*Phase);
        const auto Knee=P+H*(D*Lean+Z*(Pine?.40:.22)+R*.018);
        const auto Fork=P+H*(D*(Lean*.46)+Z*(Pine?.91:.405)-R*(Pine?.02:.047));
        const double Trunk=H*(Pine?.019:.036);
        const uint32 Bark=Pine?0x5b4636:0x795138;
        Limb(P-Z*(H*(Pine?.295:.146))-D*Trunk,Knee,Fork,Trunk*1.88,Trunk,Trunk*(Pine?.25:.79),Full?8:5,Bark,Phase);
        if(Full||Y<3800.)
        {
            for(int J=0;J<(Full?4:2);++J)
            {
                const auto Root=Cardinal(Phase+J*2.39996);
                if(Full&&!Pine)Limb(P+(Knee-P)*.40,P+Root*(Trunk*1.53),P+(Root-Z)*(Trunk*3.1),
                             Trunk*.56,Trunk*.44,Trunk*.15,4,0x67452e,Phase+J);
                Canopy.Spray(P+Root*(Trunk*1.54)-Z*(Trunk*.55),Trunk*2.45,Trunk*3.26,Phase+J,0xa9a74f,true);
            }
        }
        if(Pine)
        {
            // A continuous spire of overlapping whorls. The low twigs
            // droop; short tip shoots catch warm light above each branch.
            Canopy.Spray(P+Z*(.716*H),W*.094,H*.32,Phase,0x517342,true);
            Canopy.Spray(P+Z*(.729*H),W*.086,H*.30,Phase+1.57,0x44643a,true);
            const int Layers=Full?8:Medium?7:6;
            for(int J=0;J<Layers;++J)
            {
                const double A=Phase+J*2.39996,T=J/double(Layers-1);
                const FVector Base=P+Z*(H*(.251+.686*T))+D*(Lean*H*(.81-.35*T));
                const double Extent=FMath::Min(W*.431,H*.304)*(1.-.84*T)*(.941+.116*FMath::Cos(A));
                const int Limbs=Full?7:5;
                for(int K=0;K<Limbs;++K)
                {
                    const double Az=A+K*(2.*UE_DOUBLE_PI/Limbs);
                    const FVector Out=Cardinal(Az);
                    const double Reach=Extent*(.86+.25*FMath::Sin(3.21*Az+J));
                    const double Drop=Reach*(.314+.13*FMath::Cos(Az+Phase));
                    const FVector Low=Base+Out*(.34*Reach)-Z*(Drop+.038*H);
                    const uint32 Ink=(K+J)%3==0?0x527447:(K&1)?0x355d39:0x68884b;
                    Canopy.Spray(Low,Reach*.84,H*(.24-.114*T),Az+.21,Ink,true);
                    if(Y<5800.&&J<Layers-2)
                    {
                        const FVector End=Base+Out*Reach-Z*Drop;
                        Limb(Base,Base+Out*(Reach*.56)-Z*(Drop*.82),End,Trunk*.29,Trunk*.20,Trunk*.064,3,Bark,Az);
                        Canopy.Spray(End-Z*H*.06,Reach*.49,H*(.115-.048*T),Az+1.57,0x658449,true);
                    }
                }
            }
            return;
        }
        const int Count=Full?7:Medium?5:4;
        constexpr uint32 Leaf[]={0x818933,0x79883f,0x969239,0xa09c46,0x707d37,0x77873d};
        const double Spread=.92+.13*FMath::Cos(Phase*3.7);
        for(int J=0;J<Count;++J)
        {
            const double A=Phase+J*2.39996;
            const auto Out=Cardinal(A);
            const double Reach=J==0?.032:(.194+.061*FMath::Cos(A*2.6))*Spread;
            const double Level=J==0?.802:.592+.106*FMath::Cos(A*1.71);
            const auto Tip=P+Out*(W*Reach)+Z*(H*Level)+D*(Lean*H*.76);
            const auto Start=J%3==2?FMath::Lerp(Knee,Fork,.57):Fork;
            const auto Joint=FMath::Lerp(Start,Tip,.51)+R*(W*.057*FMath::Sin(A))-Z*(H*.036);
            Limb(Start,Joint,Tip,Trunk*.65,Trunk*.40,Trunk*.15,Full?5:4,Bark,A);
            const double Size=(.19+.037*FMath::Sin(A*5.))*W;
            const double Height=H*(.202+.03*FMath::Sin(Phase+J));
            Crown(Tip,Size,Height,A,Leaf[J%6],false,Full);
            if(Full&&J%2==1)
            {
                const FVector Bud=Joint+(Z*.127+Cardinal(A+1.4)*.123)*H;
                Limb(Joint,FMath::Lerp(Joint,Bud,.62)+Out*Trunk,Bud,Trunk*.39,Trunk*.23,Trunk*.12,4,Bark,A+.5);
                Crown(Bud,Size*.61,Height*.72,A+1.49,Leaf[(J+2)%6],false,false);
            }
        }
    }
    void Grove(FProcMeshSection& Terrain,bool Spreading,bool Pine)
    {
        constexpr double XY=CRFoundryRoadside::PlanScale;
        const FVector Scale(XY,XY,1.);
        auto& Indices=Terrain.ProcIndexBuffer;
        int32 Out=0;
        for(int32 I=0;I+2<Indices.Num();I+=3)
        {
            const auto Vtx=[&](int J){return Terrain.ProcVertexBuffer[Indices[I+J]].Position;};
            const FVector Tri[]={Vtx(0),Vtx(1),Vtx(2)};
            int J=0;
            auto SourceHeight=[&](int Q){return Tri[Q].Z-Terrain.ProcVertexBuffer[Indices[I+Q]].UV3.Y;};
            while(J<3&&FMath::Abs(SourceHeight(J)-SourceHeight((J+1)%3))>1.1)++J;
            bool Replaced=false;
            if(J<3)
            {
                const FVector A=Tri[J],B=Tri[(J+1)%3];
                const FVector P((A.X+B.X)*.5*Scale.X,(A.Y+B.Y)*.5*Scale.Y,FMath::Min(SourceHeight(J),SourceHeight((J+2)%3))+.5*(A.Z+B.Z)-SourceHeight(J));
                const double H=FMath::Abs(SourceHeight((J+2)%3)-SourceHeight(J));
                const double W=FVector::Dist2D(A,B)*XY;
                if(H>=260.&&H<=2200.&&W>=.5*H&&W<=2.9*H)
                {
                    const FIntVector Id(FMath::RoundToInt(P.X*.1),FMath::RoundToInt(P.Y*.1),FMath::RoundToInt(P.Z*.1));
                    if(Roots.Contains(Id))Replaced=true;
                    else
                    {
                        double Side=0.;
                        const double T=CRFoundryRoad::Project(P,Side)/CRFoundryRoad::Length();
                        const double Y=FMath::Abs(Side);
                        const bool Plain=T>.067&&T<.195;
                        const bool Fork=T>.389&&T<.61;
                        const double PlantingLine=Fork&&Side>0.?3540.:1460.;
                        const double Cutoff=Plain?9150.:Fork?9050.:6950.;
                        const double Range=FVector::Dist2D(P,CRFoundryRoad::Point(T*CRFoundryRoad::Length()));
                        // A clipped billboard can survive as one triangular
                        // half in the switchback. Retire the entire old crown
                        // inside the clearance band instead of growing it there.
                        if(Fork&&Side>0.&&Y<=PlantingLine+.42*W)Replaced=true;
                        else if(Y>=Cutoff&&Range<=13100.&&Y>PlantingLine+.42*W)
                        {
                            // Extend the grove up the hills as instanced trees.
                            // Keep the original distant canopy on non-Nanite hardware.
                            const double Phase=FMath::Sin(P.X*.0017+P.Y*.0043)*7.;
                            Replaced=Pine?Forest.Plant(P,H,Phase,Range):Forest.Broadleaf(P,H,Phase,Range);
                            if(Replaced)Roots.Add(Id);
                        }
                        else if(Y<Cutoff&&Y>PlantingLine+.42*W)
                        {
                            Roots.Add(Id);Replaced=true;
                            LeafFall.Add(CoverCell(P),P);
                            const double Phase=FMath::Sin(P.X*.0017+P.Y*.0043)*7.;
                            if(Fork&&Pine&&Side<0.&&T<.449&&T>.398)
                            {
                                // The left shoulder drops away just below the tree.
                                // Pin the rocks to a common buried plinth instead
                                // of distributing disconnected stones in midair.
                                auto& Bank=Verge[4];
                                const auto Up=FVector::UpVector;
                                const double Bed=FMath::Clamp(.21*H,93.,278.);
                                Bank.Scree.Lobe(P-Up*(Bed*1.52),Bed*1.57,Bed*1.61,Phase,0x966147);
                                for(int32 RootIndex=0;RootIndex<5;++RootIndex)
                                {
                                    const double Theta=RootIndex*2.4+Phase;
                                    const double Size=(.52+.16*FMath::Cos(Theta*4.))*Bed;
                                    const auto Base=P+Cardinal(Theta)*(.65*Bed)-Up*(Size*.78);
                                    Bank.Scree.Lobe(Base,Size*1.12,Size,Theta,0x996c49);
                                    Bank.Shrubs.Spray(Base+Up*Size*.47,.65*Size,.62*Size,Theta,0x989d48,true);
                                }
                            }
                            const bool Foothill=Y>5250.&&!Plain;
                            const double Spread=FMath::Min(W*(Spreading?.89:1.),H*(Pine?1.12:1.75));
                            if(!(Pine?Forest.Plant(P,H,Phase,Range):Forest.Broadleaf(P,H,Phase,Range)))
                                Timber(P,H,Spread,Y,Phase,Pine,H>850.&&(Plain||Y<3950.),!Foothill&&(H>735.||Plain));
                        }
                    }
                }
            }
            if(!Replaced)for(int K=0;K<3;++K)Indices[Out++]=Indices[I+K];
        }
        Indices.SetNum(Out,EAllowShrinking::No);
    }
    FVerge Verge[10];
    // Sample the *finished* exposed slopes rather than the centreline elevation.
    // Where a sandstone shoulder covers the meadow keep only its upper sample.
    struct FTreeSite
    {
        FVector Foot;
        double Rise;
        bool Shelf;
    };
    TMap<FIntPoint,FTreeSite> Woodline;
    void SurveyFoothills(const FProcMeshSection& Terrain,bool Shelf)
    {
        constexpr double XY=CRFoundryRoadside::PlanScale;
        const FVector Scale(XY,XY,1.);
        const auto& Id=Terrain.ProcIndexBuffer;
        const auto& V=Terrain.ProcVertexBuffer;
        for(int I=0;I+2<Id.Num();I+=3)
        {
            const FVector A=V[Id[I]].Position*Scale,B=V[Id[I+1]].Position*Scale,C=V[Id[I+2]].Position*Scale;
            const FVector P=A*.307+B*.437+C*.256;
            if(P.Z<820.||P.Z>4790.)continue;
            const FVector N=(C-A)^(B-A);
            if(N.Z<11000.||N.Z*N.Z<.39*N.SizeSquared())continue;
            const FIntPoint Grid(FMath::FloorToInt(P.X/815.),FMath::FloorToInt(P.Y/815.));
            auto* Existing=Woodline.Find(Grid);
            if(Existing&&Existing->Foot.Z>=P.Z)continue;
            double Side=0.;
            const double D=CRFoundryRoad::Project(P,Side);
            const double Dist=FMath::Abs(Side);
            if(Dist<3950.||Dist>15800.)continue;
            const double T=D/CRFoundryRoad::Length();
            // Leave the eastern grassland open below its skyline. No forest
            // in the cascade sightline, on either spur, or in the mill apron.
            if(!((T>.072&&T<.211&&(Side<0.||Dist>8100.))||(T>.328&&T<.414)||
                 (T>.515&&T<.635&&Side<0.)||(T>.712&&T<.782&&Side>0.)||
                 (T>.916&&T<.965&&Side<0.&&Dist>6100.)))continue;
            const double Rise=P.Z-CRFoundryRoad::Point(D).Z;
            if(Rise<220.)continue;
            Woodline.Add(Grid,FTreeSite{P,Rise,Shelf});
        }
    }

    #include "CRPassOak.inl"

    // Work on the final ground triangles, after the road cut, leaving the
    // exposed oak, meadow, upper ramp and industrial aprons clear. A second
    // wood edge runs along the far bank opposite the elevated switchback.
    void WoodEdge(const FProcMeshSection& Terrain,FCRGroundCover& Ground)
    {
        const auto& Points=Terrain.ProcVertexBuffer;
        const auto& Id=Terrain.ProcIndexBuffer;
        const FVector Scale(CRFoundryRoadside::PlanScale,CRFoundryRoadside::PlanScale,1.);
        const auto Oak=OakFoot();
        for(int I=0;I+2<Id.Num();I+=3)
        {
            const FVector A=Points[Id[I]].Position*Scale;
            const FVector AB=Points[Id[I+1]].Position*Scale-A;
            const FVector AC=Points[Id[I+2]].Position*Scale-A;
            auto N=AC^AB;
            if(N.Z<950.||N.Z*N.Z<.53*N.SizeSquared())continue;
            const FVector P=A+AB*.284+AC*.362;
            const bool Back=P.X<Oak.X-680.&&P.X>Oak.X-7910.&&P.Y>Oak.Y-11200.&&P.Y<Oak.Y+5370.;
            const bool East=P.X>4500.&&P.X<27500.&&P.Y>-14500.&&P.Y<13400.;
            if(!Back&&!East)continue;
            double Side=0.;
            const double S=CRFoundryRoad::Project(P,Side);
            const double T=S/CRFoundryRoad::Length();
            const bool Hills=East&&Side>4850.&&Side<10400.&&T>.372&&T<.509;
            if(!Back&&!Hills)continue;
            if(Back&&(Side>-4130.||Side< -12750.||T<.06||T>.165))continue;
            const double Rise=P.Z-CRFoundryRoad::Point(S).Z;
            if(Rise< -395.||Rise>2980.)continue;
            const double D=FVector::Dist2D(P,Oak);
            const double Phase=P.X*.0114+P.Y*.0461;
            const double Grove=.49+.238*FMath::Cos(.00233*P.X+.00089*P.Y)
                      +.19*FMath::Sin(.00282*P.Y-.0012*P.X)+.082*FMath::Cos(Phase);
            if(Grove<.245||D<1250.)continue;
            const bool Edge=D<1950.||Grove<.43||Rise< -92.;
            const double Cell=Edge?366.:560.;
            const FIntVector Key(FMath::FloorToInt(P.X/Cell),FMath::FloorToInt(P.Y/Cell),Edge?1:0);
            if(Woodlots.Contains(Key))continue;
            Woodlots.Add(Key);
            if(Edge)
            {
                Ground.Ledge(P,113.+138.*Grove+46.*FMath::Sin(Phase*1.11),Phase);
                continue;
            }
            const double Mix=FMath::Cos(Phase*1.639);
            const bool Evergreen=Rise>1690.||Mix<-.43;
            const double Height=(Evergreen?1180.:820.)*(.54+.62*Grove+.22*FMath::Cos(Phase*.37));
            const bool Planted=Evergreen?Forest.Plant(P,Height,Phase,FMath::Abs(Side)):
                                          Forest.Broadleaf(P,Height,Phase,FMath::Abs(Side));
            if(Planted)LeafFall.Add(CoverCell(P),P);
        }
    }
    TSet<FIntVector> Woodlots;
    void PlantFoothills()
    {
        LeafFall.Add(CoverCell(OakFoot()),OakFoot());
        const FVector Up=FVector::UpVector;
        for(const auto& Pair:Woodline)
        {
            const auto& Site=Pair.Value;
            const auto& P=Site.Foot;
            // World-space lobes give connected stands with clearings between
            // them. Both the colour and density change with relative altitude.
            const double Patch=FMath::Sin(P.X*.00116+P.Y*.000417)+.73*FMath::Cos(.00165*P.Y-.00063*P.X)
                +.38*FMath::Sin(.0021*P.X-.0026*P.Y);
            const double Phase=.231*P.X+.716*P.Y;
            const bool High=Site.Shelf||Site.Rise>1790.;
            if(Patch<(High?.43:-.07)||FMath::Sin(Phase)<-.43)continue;
            LeafFall.Add(CoverCell(P),P);
            const double Mix=FMath::Cos(Phase*.587);
            const bool Needle=High||Mix<.30;
            const double Height=(Needle?1190.:805.)*(.92+.19*FMath::Sin(Phase*.47)+.118*Patch);
            {
                double Offset=0.;
                CRFoundryRoad::Project(P,Offset);
                if(Needle?Forest.Plant(P,Height,Phase,FMath::Abs(Offset)):Forest.Broadleaf(P,Height,Phase,FMath::Abs(Offset)))continue;
            }
            const auto Wind=Cardinal(Phase)*(.037*Height);
            const auto Tip=P+Wind+Up*(Height*(Needle?.83:.55));
            Limb(P-Up*(Height*.14),P+Up*Height*.29+Wind*.34,Tip,
                Height*.042,Height*.021,Height*.009,4,0x684933,Phase);
            if(Needle)
            {
                constexpr uint32 Pines[]={0x406738,0x42633c,0x537444,0x4b6c3a,0x547b4c};
                const double Reach=High?1.09+.13*FMath::Sin(Phase*.87):1.;
                for(int J=0;J<5;++J)
                {
                    const double T=.25*J,A=Phase+J*2.39996;
                    const double Width=Height*(.295-.192*T)*(1.+.12*FMath::Sin(A))*Reach;
                    const double Drop=High?Width*(.26+.066*FMath::Cos(Phase+J)):0.;
                    const double Level=High?.20+.584*T+.016*FMath::Sin(A*1.7):.116+.566*T;
                    const auto Root=P+Wind*T+Up*(Height*Level);
                    const double H=Height*(High?.225+.047*T:.424-.092*T);
                    Canopy.Spray(Root,Width,H,A,Pines[J],true,false,Drop);
                    Canopy.Spray(Root,Width*.89,High?H*.92:Height*(.403-.078*T),
                        A+1.52,Pines[(J+2)%5],true,false,Drop*.82);
                }
            }
            else
            {
                const bool Amber=FMath::Cos(Phase*1.37)>.62;
                for(int J=0;J<5;++J)
                {
                    const double A=Phase+J*2.4;
                    const auto Cluster=Tip+Cardinal(A)*(J?.25*Height:0.)+Up*(J?-.18*Height:0.);
                    const uint32 Ink=Amber?(J%2?0xb99544:0xbd973f):(J%2?0x73853a:0x697731);
                    Canopy.Spray(Cluster,Height*.343,Height*.434,A,Ink,true);
                    Canopy.Spray(Cluster,Height*.31,Height*.418,A+1.69,Ink,true);
                }
            }
        }
    }
    FRandomStream Noise{342761};
    // Break the broad square cells of the meadow along their common diagonal.
    // Outer edges, heights at tree roots and the entire driving surface stay fixed.
    void Meadow(FProcMeshSection& Terrain)
    {
        auto& V=Terrain.ProcVertexBuffer;
        auto& Id=Terrain.ProcIndexBuffer;
        const int Count=Id.Num();
        const double Scale=CRFoundryRoadside::PlanScale;
        TMap<uint64,uint32> Centres;
        for(int I=0;I+2<Count;I+=3)
        {
            const FVector A=V[Id[I]].Position,B=V[Id[I+1]].Position,C=V[Id[I+2]].Position;
            const FVector Face=(C-A)^(B-A);
            const bool GroundCell=V[Id[I]].UV3.X>.5&&V[Id[I+1]].UV3.X>.5&&V[Id[I+2]].UV3.X>.5;
            if(!GroundCell&&(Face.Z<249999.||Face.Z>250001.))continue;
            int K=0;
            for(;K<3;++K)
            {
                const FVector Edge=V[Id[I+K]].Position-V[Id[I+(K+1)%3]].Position;
                if(FMath::Abs(FMath::Abs(Edge.X)-500.)<.1&&FMath::Abs(FMath::Abs(Edge.Y)-500.)<.1)break;
            }
            if(K==3&&GroundCell){K=0;for(int J=1;J<3;++J){
                auto SpanAt=[&](int R){return FVector::DistSquared2D(V[Id[I+R]].Position,V[Id[I+(R+1)%3]].Position);};
                if(SpanAt(J)>SpanAt(K))K=J;
            }}
            if(K==3)continue;
            const uint32 U=Id[I+K],W=Id[I+(K+1)%3],End=Id[I+(K+2)%3];
            const auto& Left=V[U];const auto& Right=V[W];
            FVector M=(Left.Position+Right.Position)*.5;
            const FVector World(M.X*Scale,M.Y*Scale,M.Z);
            if(!((World.Y< -11000.&&World.Y> -43500.&&FMath::Abs(World.X)<29000.)||
                 (World.Y>13500.&&World.Y<43000.&&FMath::Abs(World.X)<12500.)))continue;
            double Side=0.;
            const double D=CRFoundryRoad::Project(World,Side);
            const double T=D/CRFoundryRoad::Length();
            if(!((T>.073&&T<.192)||(T>.332&&T<.389)||(T>.712&&T<.778)))continue;
            const double Dist=FMath::Abs(Side);
            if(Dist<2930.||Dist>9600.||M.Z<CRFoundryRoad::Point(D).Z-620.)continue;
            const uint64 Key=(uint64(FMath::Min(U,W))<<32)|FMath::Max(U,W);
            uint32 Mid=0;
            if(const auto* Shared=Centres.Find(Key))Mid=*Shared;
            else
            {
                const double Swale=FMath::Sin(M.X*.0032+M.Y*.0018)+.53*FMath::Cos(M.Y*.0054-M.X*.0023);
                // Lift the convex shoulder, recess the hollow and maintain
                // continuous cell boundaries. Reduce displacement near the toe.
                const double Swell=Swale*(21.+17.*FMath::SmoothStep(3300.,6030.,Dist));
                M.Z+=Swell*.58;
                FProcMeshVertex New=Left;
                New.Position=M;
                const FVector Slope(.060*FMath::Cos(.0032*M.X+.0018*M.Y),
                    -.061*FMath::Sin(.0054*M.Y-.0023*M.X),0.);
                New.Normal=(Left.Normal+Right.Normal-Slope).GetSafeNormal(1.e-9,Left.Normal);
                New.UV0=(Left.UV0+Right.UV0)*.5;
                const double Green=FMath::SmoothStep(-1.36,1.42,Swale);
                auto MeadowTone=[&](uint8 U0,uint8 U1,double Value){
                    return uint8(.30*(U0+U1)+.40*Value);
                };
                New.Color=FColor(MeadowTone(Left.Color.R,Right.Color.R,48.+46.*Green),
                    MeadowTone(Left.Color.G,Right.Color.G,50.+18.*Green),
                    MeadowTone(Left.Color.B,Right.Color.B,12.+9.*Green),255);
                Mid=V.Add(New);Centres.Add(Key,Mid);
                Terrain.SectionLocalBox+=M;
            }
            Id[I]=U;Id[I+1]=Mid;Id[I+2]=End;
            Id.Append({Mid,W,End});
            const bool Plain=T>.075&&T<.175;
            if(Dist>(Plain?6700.:5800.)||Face.Z*Face.Z<.47*Face.SizeSquared())continue;
            // Low, irregular banks of alternating seed heads and scrub.
            const double Phase=M.X*.0127-M.Y*.037;
            const double Patch=FMath::Sin(.0024*M.X+.004*M.Y)+.67*FMath::Cos(.006*M.Y);
            if(Patch<(Plain?-.62:.28))continue;
            auto& Sector=Verge[FMath::FloorToInt(T*10.)];
            const FVector Summit=V[Mid].Position;
            // Sandstone ledges and gold dry grass crest the same contour.
            // Cluster the rubble only on sun-facing exposed shelves.
            if(Plain&&I%2==0&&Dist>3430.&&Patch>.74&&FMath::Sin(Phase*1.72)>.22)
            {
                const FVector Foot=Summit*FVector(Scale,Scale,1.);
                const double R=101.+49.*Patch;
                const auto Spur=(V[End].Position-Summit)*FVector(Scale,Scale,1.);
                Sector.Scree.Lobe(Foot,R,.69*R,Phase,0xaa7c5c);
                Sector.Scree.Lobe(Foot+Spur*.38,R*.67,R*.57,Phase-.54,0xc29969);
                Sector.Scree.Lobe(Foot+Spur*.66,R*.49,R*.39,Phase+.87,0x956749);
            }
            for(int J=0;J<4;++J)
            {
                const double R=.15+.18*J;
                const FVector Path=FMath::Lerp(V[U].Position,V[End].Position,.5+.47*FMath::Cos(Phase+J*2.39));
                const FVector Foot=FMath::Lerp(Summit,Path,R)*FVector(Scale,Scale,1.)-FVector::UpVector*7.;
                const double H=(Plain?63.:41.)+22.*FMath::Sin(Phase+J*1.72)+Patch*8.;
                Sector.Grass.Spray(Foot,1.82*H,H,Phase+.65*J,Patch>.6?0xe7b34d:0x98ac57,true,true);
                if(Plain)
                {
                    const double Turn=Phase+J*2.39;
                    for(int32 S=0;S<3;++S)
                    {
                        const FVector PatchPoint=FMath::Lerp(Summit,V[End].Position,.43+.39*FMath::Sin(Turn+S*2.01));
                        const FVector GrassRoot=FMath::Lerp(PatchPoint,V[U].Position,.48+.4*FMath::Cos(Turn+S*1.41))*FVector(Scale,Scale,1.);
                        const double Height=H*(.49+.32*FMath::Cos(Turn+S*1.534));
                        Sector.Grass.Spray(GrassRoot-FVector::UpVector*4.,Height*2.46,Height,Turn+S*.77,Patch>.48?0xd39b41:0x96a642,true,true);
                    }
                }
                if(FVector::DistSquared2D(Foot,FVector(-22650.,-15910.,0.))<FMath::Square(2900.))continue;
                if(J%2==0)Sector.Shrubs.Spray(Foot,1.51*H,H*1.22,Phase+J*1.83,0x899737,true);
                if(Plain&&Patch>.53&&J==3)Sector.Shrubs.Spray(Foot,1.18*H,H*.93,Phase+.85,0xf3903a,true);
            }
        }
    }

    void SampleVerge(FProcMeshSection& Terrain,bool Near)
    {
        constexpr double XY=CRFoundryRoadside::PlanScale;
        const FVector Scale(XY,XY,1.);
        // Matching world-space mottling across terrain chunks. Preserve
        // the baked colour and alpha at the road edge and through the cut.
        for(auto& Vert:Terrain.ProcVertexBuffer)
        {
            const auto& P=Vert.Position;
            const double Bank=FMath::Sin(P.X*.0023+P.Y*.0036)+.58*FMath::Cos(P.Y*.0055-P.X*.00083);
            const double Earth=FMath::SmoothStep(-1.6,1.6,Bank);
            const auto Tone=[Earth](uint8 C,double Low,double High)
            {
                return uint8(FMath::Clamp(C*FMath::Lerp(Low,High,Earth),0.,255.));
            };
            Vert.Color.R=Tone(Vert.Color.R,.74,1.09);
            Vert.Color.G=Tone(Vert.Color.G,.86,1.04);
            Vert.Color.B=Tone(Vert.Color.B,.80,.99);
            if(!Near&&P.Z>50.&&P.Z<2550.&&Vert.Color.R>Vert.Color.G)
            {
                const double Moss=.53+.24*FMath::Sin(P.Y*.0019+P.X*.001)+.19*FMath::Cos(P.X*.0048-P.Y*.0021);
                Vert.Color.G=uint8(FMath::Min(255.,Vert.Color.G*(1.+Moss*.58)));
                Vert.Color.B=uint8(Vert.Color.B*(1.-Moss*.21));
            }
        }
        const auto& Indices=Terrain.ProcIndexBuffer;
        for(int I=0;I+2<Indices.Num();I+=3)
        {
            if(Noise.GetFraction()>(Near?.130:.30))continue;
            const FVector A=Terrain.ProcVertexBuffer[Indices[I]].Position*Scale;
            const FVector B=Terrain.ProcVertexBuffer[Indices[I+1]].Position*Scale;
            const FVector C=Terrain.ProcVertexBuffer[Indices[I+2]].Position*Scale;
            const FVector Normal=(C-A)^(B-A);
            if(Normal.Z<12000.||Normal.Z*Normal.Z<.48*Normal.SizeSquared())continue;
            const FVector P=.28*A+.31*B+.41*C;
            double Side=0.;
            const double D=CRFoundryRoad::Project(P,Side);
            const double T=D/CRFoundryRoad::Length();
            const double Delta=P.Z-CRFoundryRoad::Point(D).Z;
            // Keep the banks at the fork, industrial aprons, start, traps,
            // and the viaduct free of vegetation, including the outer turn.
            if(T<.074||T>.916||(T>.193&&T<.326)||(T>.395&&T<.548)||
               (T>.614&&T<.709)||(T>.787&&T<.876)||(T>.54&&T<.61&&Side>0.))continue;
            const double Distance=FMath::Abs(Side);
            if(Distance<1670.||Distance>4940.||Delta< -420.||Delta>1750.)continue;
            auto& Batch=Verge[FMath::FloorToInt(T*10.)];
            const double Seed=I*1.173;
            const bool Clearing=FVector::DistSquared2D(P,FVector(-21600.,-15400.,0.))<FMath::Square(1190.);
            const double Size=Noise.FRandRange(38.f,Near?71.f:148.f)*(Clearing?.18:1.);
            const bool Plant=Noise.GetFraction()<.51;
            const FVector N=Normal.GetSafeNormal();
            const FVector Flat=FVector::UpVector;
            // Each cluster is tied to one triangle. A low arc of fine grass
            // breaks up the boundary between the road shoulder and the hill.
            auto& Brush=Batch.Shrubs;
            if(!Plant)
            {
                Batch.Scree.Lobe(P,Size,Size*(Near?.64:1.19),Seed,0xb78a6d);
                Batch.Scree.Lobe(P+FVector(.62*Size,-.33*Size,-.08*Size),.57*Size,.64*Size,Seed+.34,0xbc825d);
            }
            if(!Plant||!ScanUnderstory)Contacts.Contact(P,N,Size*1.23,Seed);
            const bool Garden=FVector::DistSquared2D(P,FVector(-22650.,-15910.,0.))<FMath::Square(2950.);
            const int Sprays=Garden?0:Plant?8:5;
            const double H=Size*(Near?.86:1.14);
            constexpr uint32 Colours[]={0xc3ac59,0xabc340,0xd4b777,0x97984b,0x959b61,0xafbd55};
            for(int J=0;J<Sprays;++J)
            {
                const double Angle=Seed+J*2.39996;
                const double Spread=J/double(Sprays);
                const FVector Away(FMath::Cos(Angle),FMath::Sin(Angle),0.);
                const FVector Axis=(Away-N*(N|Away)).GetSafeNormal();
                const double Height=H*(Plant?1.18-.66*Spread:.44+.21*Spread);
                const double Shift=Size*(Plant?.61*Spread:.83+.28*Spread);
                const FVector Foot=P+Axis*Shift-Flat*(.125*Height);
                Brush.Spray(Foot,Height*.85,Height,Angle,Colours[(J+I)%6],true);
                Brush.Spray(Foot,Height*.78,Height*.95,Angle+1.94,Colours[(J+I+1)%6],true);
            }
            if(Near||Distance<3450.)
            {
                for(int J=0;J<8;J++)
                {
                    const FVector DeltaPos=((J%2==0?B:C)-P)*(.07+.058*J);
                    const FVector Foot=P+DeltaPos-Flat*6.;
                    const double Height=21.+8.*FMath::Sin(Seed+J*3.8);
                    Batch.Grass.Spray(Foot,1.3*Height,Height,Seed+J,0xe3c583,true,true);
                    Batch.Grass.Spray(Foot,1.2*Height,Height*.85,Seed+J+1.34,0xbac875,true,true);
                }
            }
        }
        if(!Near&&Terrain.ProcIndexBuffer.Num()>300)Meadow(Terrain);
    }
    static void PitService(FStrip& Equipment)
    {
        constexpr double XY=CRFoundryRoadside::PlanScale;
        const FVector X=FVector(0.,-XY,0.),Y=FVector(XY,0.,0.),Z=FVector::UpVector;
        const FVector Grid=CRFoundryRoad::Point(0.);
        for(int I=0;I<5;++I)
        {
            // Centre strip between two roller doors, underneath pit balcony.
            const FVector Front=Grid+X*(-2800.+2600.*I)-Y*1412.;
            const FVector P=Front+X*257.;
            Equipment.Box(P+Z*71.,X*75.,Y*34.,Z*62.,Iron);
            Equipment.Box(P+Z*138.,X*80.,Y*37.,Z*6.,0xb69267);
            for(int Drawer=0;Drawer<5;++Drawer)
            {
                const FVector Q=P+Z*(24.+22.*Drawer)+Y*36.;
                Equipment.Box(Q,X*70.,Y*3.,Z*9.,I%2?0xa64c31:0x355d6b);
                Equipment.Box(Q+Y*4.+Z*5.,X*46.,Y*2.,Z*1.6,0xc0caca);
            }
            // Loop a service hose around a spindle on each outer pillar.
            const FVector Hook=Front-X*476.+Y*48.+Z*204.;
            Equipment.Bar(Hook-Y*61.,Hook+Y*11.,7.,Steel);
            for(int Layer=0;Layer<2;++Layer)
            {
                auto Tether=[&](int J)
                {
                    const double Angle=J*UE_DOUBLE_PI/8.;
                    return Hook+X*(30.*FMath::Sin(Angle))+Z*(48.*FMath::Cos(Angle)-42.)-Y*(Layer*11.);
                };
                for(int J=0;J<16;++J)Equipment.Bar(Tether(J),Tether(J+1),4.3,Layer?Iron:Ochre);
            }
            for(double Side:{-1.,1.})
            {
                const FVector Unit=Front+Side*790.*X+Z*1000.-Y*507.;
                Equipment.Box(Unit,X*199.,Y*103.,Z*73.,0x485564);
                Equipment.Box(Unit+Z*77.,X*207.,Y*113.,Z*6.,0x809199);
                Equipment.Box(Unit+Y*105.,X*161.,Y*5.,Z*48.,Iron);
                for(int J=-2;J<=2;++J)
                    Equipment.Box(Unit+Y*114.+Z*(17.*J),X*166.,Y*12.,Z*3.,Steel);
            }
        }
    }

    static void PipeRun(FStrip& Batch)
    {
        // Low insulated pipe and valve wheels on the apron behind the mill rail.
        const double L=CRFoundryRoad::Length();
        const FVector Z=FVector::UpVector;
        for(int I=0;I<16;++I)
        {
            const double S=(.222+.0035*I)*L;
            const FVector A=CRFoundryRoad::Point(S,-1600.,128.);
            const FVector B=CRFoundryRoad::Point(S+.0035*L,-1600.,128.);
            const FVector Axis=(B-A).GetSafeNormal();
            const FVector R=(Z^Axis).GetSafeNormal();
            Batch.Sleeve(A,B,12.,0x875540);
            Batch.Sleeve(A-Axis*8.,A+Axis*8.,18.,Iron);
            if(I==15)Batch.Sleeve(B-Axis*8.,B+Axis*8.,18.,Iron);
            Batch.Bar(A,A-Z*213.,8.,Steel);
            Batch.Box(A-Z*97.,Axis*28.,R*33.,Z*39.,0x897362);
            if((I%4)!=2)continue;
            Batch.Sleeve(A-Axis*29.,A+Axis*29.,30.,Iron);
            const FVector Hub=A+R*68.;
            Batch.Sleeve(A,Hub,10.,0x8394a0);
            Batch.Sleeve(Hub-R*7.,Hub+R*7.,14.,Steel);
            auto Rim=[&](int J)
            {
                const double U=J*UE_DOUBLE_PI/8.;
                return Hub+(Axis*FMath::Sin(U)+Z*FMath::Cos(U))*54.;
            };
            for(int J=0;J<16;++J)
            {
                Batch.Bar(Rim(J),Rim(J+1),5.,0xce5426);
                if(J%4==0)Batch.Bar(Hub,Rim(J),3.5,Ochre);
            }
        }
    }

    // The four paired piers wrap the surveyed support centres of the viaduct.
    // Smooth shafts, crisp collar edges and a real bearing under each chord.
    static void Pier(FStrip& Bridge,double D,int Side)
    {
        const auto F=CRFoundryRoad::Rotation(D).Vector().GetSafeNormal2D();
        const FVector Z=FVector::UpVector,R=Z^F;
        const FVector Centre=CRFoundryRoad::Point(D,Side*1065.);
        constexpr uint32 N=24;
        constexpr double Width[]={451,443,423,401,395,380,359,364,390,447,538,668,682,682};
        constexpr double H[]={-3350,-2720,-2699,-2699,-2630,-2360,-1720,-1290,-1000,-817,-708,-620,-603,-510};
        constexpr uint32 Ink[]={0x55514f,0x948474,0xb7a58d,0x76685f,0xb1967e,0xb49b82,0xaf9786,
            0xb9a797,0xb6a08b,0x988774,0x877363,0x77665c,0xbaa48e,0xc0ad98};
        auto Round=[](double A){return A/FMath::Sqrt(FMath::Max(.0001,FMath::Abs(A)));};
        auto Belt=[&](uint32 K,int J){
            const double A=2.*UE_DOUBLE_PI*K/N;
            return Centre+F*(Width[J]*Round(FMath::Cos(A)))+
                R*((Width[J]*.71+116.)*Round(FMath::Sin(A)))+Z*H[J];
        };
        // Joint bands follow the actual ruled faces, including the shoulder.
        // The narrow dark reveal sits behind a bevel catching the skylight.
        auto Joint=[&](int Row,double T,double Depth)
        {
            const double Half=Depth/(H[Row+1]-H[Row]);
            auto At=[&](uint32 K,double Offset,double Raise){
                const auto P=FMath::Lerp(Belt(K,Row),Belt(K,Row+1),T+Offset*Half);
                return P+(P-Centre).GetSafeNormal2D()*Raise;
            };
            const double Height[]={-1.,-.58,.66,1.};
            const double Extrude[]={-1.,Depth*.62,Depth*.62,-1.};
            for(int Band=0;Band<3;++Band)for(uint32 K=0;K<N;++K)
            {
                const uint32 Next=(K+1)%N;
                const FVector A=At(K,Height[Band],Extrude[Band]),B=At(Next,Height[Band],Extrude[Band]);
                const FVector C=At(K,Height[Band+1],Extrude[Band+1]),E=At(Next,Height[Band+1],Extrude[Band+1]);
                const FVector Normal=((B-A)^(C-A)).GetSafeNormal();
                const uint32 Tint=Band==0?0x594b47:Band==1?0x8c796b:0xc2ad93;
                const uint32 Id=Bridge.Point(A,Normal,Tint);
                Bridge.Point(C,Normal,Tint);Bridge.Point(E,Normal,Tint);Bridge.Point(B,Normal,Tint);
                Bridge.Mesh.ProcIndexBuffer.Append({Id,Id+1,Id+2,Id,Id+2,Id+3});
            }
        };
        Joint(4,.25,28.);Joint(5,.25,7.);Joint(5,.86,7.);
        Joint(6,.69,7.);Joint(7,.82,13.);Joint(12,.6,25.);
        for(int J=0;J<14;++J)
        {
            const uint32 First=Bridge.Mesh.ProcVertexBuffer.Num();
            for(uint32 K=0;K<N;++K)
            {
                const auto Circ=Belt((K+1)%N,J)-Belt((K+N-1)%N,J);
                const auto Rise=Belt(K,FMath::Min(13,J+1))-Belt(K,FMath::Max(0,J-1));
                Bridge.Point(Belt(K,J),(Circ^Rise).GetSafeNormal(),Ink[J],.95+.05*FMath::Cos(3.*K+Side));
            }
            if(J)for(uint32 K=0;K<N;++K){
                const uint32 I=First+K,U=First+(K+1)%N;
                Bridge.Mesh.ProcIndexBuffer.Append({I-N,I,U,U,U-N,I-N});
            }
            if(J==13)for(uint32 K=1;K+1<N;++K)
                Bridge.Mesh.ProcIndexBuffer.Append({First,First+K+1,First+K});
        }
        for(double K:{-1.,1.})
        {
            const auto Axis=Centre+F*(352.*K)+R*(Side*316.);
            Bridge.Box(Axis-Z*491.,F*174.,R*164.,Z*19.,Steel);
            Bridge.Box(Axis-Z*461.,F*144.,R*138.,Z*14.,Iron);
            Bridge.Box(Axis-Z*438.,F*174.,R*164.,Z*12.,0x944c36);
            Bridge.Box(Axis-Z*298.,F*127.,R*87.,Z*130.,0x304756);
        }
        Bridge.Box(Centre+R*(Side*316.)-Z*451.,F*518.,R*92.,Z*44.,Iron);
    }

    static void Trestle(FStrip& Bridge,FStrip& Masonry)
    {
        const double L=CRFoundryRoad::Length();
        const FVector Z=FVector::UpVector;
        constexpr double Support[]={.815,.832,.849,.868};
        for(int Side:{-1,1})
        {
            for(double T:Support)Pier(Masonry,L*T,Side);
            for(int Bay=0;Bay<3;++Bay)
            {
                auto Rail=[&](int J,double H){
                    const double D=FMath::Lerp(Support[Bay],Support[Bay+1],J/12.)*L;
                    return CRFoundryRoad::Point(D,Side*1420.,H);
                };
                auto Arch=[&](int J){
                    const double U=(J-6.)/6.;
                    return Rail(J,-243.-174.*U*U);
                };
                for(int J=0;J<12;++J)
                {
                    const auto P=Rail(J,0.),Q=Rail(J+1,0.);
                    const auto F=(Q-P).GetSafeNormal2D(),R=Z^F;
                    Bridge.Bar(P-Z*143.,Q-Z*143.,45.,0x2d4753);
                    Bridge.Bar(P-Z*191.,Q-Z*191.,15.,0x152f39);
                    Bridge.Bar(Arch(J),Arch(J+1),32.,0x34545f);
                    Bridge.Bar(Arch(J)-Z*39.,Arch(J+1)-Z*39.,13.,Iron);
                    Bridge.Bar(P-Z*145.,Arch(J),15.,0x56737a);
                    if(J>1&&J<10)Bridge.Bar(J<6?Arch(J):Arch(J+1),Rail(J<6?J+1:J,-148.),12.,0x547580);
                    if(J%4==0)Bridge.Box(Arch(J),F*41.,R*38.,Z*42.,0x9d503b);
                    Bridge.Bar(P-Z*140.,P+Z*125.,9.,Iron);
                    Bridge.Bar(P-Z*45.,P-Z*99.-R*(162.*Side),11.,Steel);
                    for(double H:{73.,125.})Bridge.Bar(P+Z*H,Q+Z*H,6.,Ochre);
                    if(Bay==2&&J==11)Bridge.Bar(Q-Z*145.,Q+Z*125.,9.,Iron);
                }
            }
        }
    }

    void Install(AActor* Owner,UMaterialInterface* Utility,UMaterialInterface* Sandstone,FPalettes& Cache)
    {
        auto* Leaves=Cache.Get(TEXT("Leaves"),TEXT("T_Plate_11"),Owner);
        auto* Meadow=Cache.Get(TEXT("PassWildflowers"),TEXT("T_White"),Owner);
        auto* Grass=Cache.Get(TEXT("Leaves"),TEXT("T_Plate_14"),Owner);
        auto* ShadeMat=Cache.Get(TEXT("Fade"),TEXT("T_Plate_5"),Owner);
        auto* Trunk=Cache.Get(TEXT("CircuitTimber"),TEXT("T_White"),Owner);
        auto* Broadleaf=Cache.Get(TEXT("PassOak"),TEXT("T_White"),Owner);
        auto* OakBark=Cache.Get(TEXT("MeadowOakBark"),TEXT("T_White"),Owner);
        MeadowOak(Owner,OakBark?OakBark:(Trunk?Trunk:Utility),Broadleaf?Broadleaf:Leaves);
        Contacts.Mount(Owner,TEXT("FP_RootShade"),ShadeMat,21900.f,false);
        Boughs.Mount(Owner,TEXT("FP_Trunks"),Trunk?Trunk:Utility,29000.f);
        Canopy.Mount(Owner,TEXT("FP_LeafClusters"),Leaves,29000.f,false);
        FStrip Pit,Pipes,Bridge,Masonry;
        if(auto* Enamel=Cache.Get(TEXT("CourseSteel"),TEXT("T_White"),Owner))Utility=Enamel;
        PitService(Pit);PipeRun(Pipes);Trestle(Bridge,Masonry);
        auto* Concrete=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CourseConcrete.M_CourseConcrete"));
        Masonry.Mount(Owner,TEXT("FP_Haunches"),Concrete?Concrete:Utility,36300.f);
        Pit.Mount(Owner,TEXT("FP_Workbenches"),Utility,20500.f);
        Pipes.Mount(Owner,TEXT("FP_ReturnPipe"),Utility,16500.f);
        Bridge.Mount(Owner,TEXT("FP_TrestleTruss"),Utility,36300.f);
        for(int I=0;I<UE_ARRAY_COUNT(Verge);++I)
        {
            auto& Sector=Verge[I];
            CRMountainUV::Strata(Sector.Scree.Mesh,4.7);
            Sector.Scree.Mount(Owner,FName(*FString::Printf(TEXT("FP_Shale_%02d"),I)),Sandstone,22300.f);
            Sector.Shrubs.Mount(Owner,FName(*FString::Printf(TEXT("FP_Sage_%02d"),I)),Leaves,18400.f,false);
            if(Meadow)Sector.Flowers.Mount(Owner,FName(*FString::Printf(TEXT("FP_Meadow_%02d"),I)),Meadow,14200.f,false);
            if(!ScanUnderstory)Sector.Grass.Mount(Owner,FName(*FString::Printf(TEXT("FP_Grass_%02d"),I)),Grass,12000.f,false);
        }
    }
};
