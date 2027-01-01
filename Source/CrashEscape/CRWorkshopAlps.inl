// Shared by the editor bake and BeginPlay. The mountain strips are part of
// the saved surface. Reloading a saved world only restores their materials.
{
    auto WorkshopAlps=[&Bowl](bool bGenerate)
    {
        if(!Bowl.Surface)return;
        constexpr int32 FirstAlpineSection=12;
        enum EAlpineShade : int32
        {
            PineShadow, PineLight, Moss, Heather, DistantBlue, DistantHaze,
            GraniteShade, Granite, GraniteLight, GlacialBlue, Firn, AlpineShadeCount
        };
        const FColor AlpinePalette[AlpineShadeCount]={
            {25,65,68},{43,96,79},{79,126,89},{103,143,112},
            {126,159,192},{159,188,213},{61,88,124},{82,117,154},
            {118,151,179},{180,211,235},{241,247,247}
        };
        if(bGenerate)
        {
            struct FAlpineBatch
            {
                TArray<FVector> P,N;
                TArray<FVector2D> UV;
                TArray<int32> I;
                void Face(FVector A,FVector B,FVector C,EAlpineShade Shade)
                {
                    const FVector Normal=FVector::CrossProduct(C-A,B-A).GetSafeNormal();
                    if(Normal.IsNearlyZero())return;
                    // Independent normals keep the light planes legible. The
                    // pine crowns are closed fans with outward winding.
                    if(Shade>PineLight&&Normal.Z<0.){Swap(B,C);}
                    const FVector Out=(Shade>PineLight&&Normal.Z<0.)?-Normal:Normal;
                    for(const FVector& V:{A,B,C})
                    {
                        I.Add(P.Add(V));
                        N.Add(Out);
                        UV.Emplace(V.X/2200.,V.Y/2200.);
                    }
                }
            };
            FAlpineBatch Batches[AlpineShadeCount];
            FRandomStream AlpineRandom(0x513EAC);
            // Centre angle, unequal shoulder lengths and elevation in cm.
            // These are ridgelines with saddles, not individual cone meshes.
            struct FSummit {double Azimuth,Left,Right,Height;};
            constexpr FSummit MainRange[]={
                {  6, 21,12,11900},{ 26, 13,19,17300},{ 34,  7,14,14400},
                { 59, 14,17, 9700},{ 78, 13,24,14200},{ 99, 22,14,19800},
                {109, 11,20,16400},{137, 16,13,10500},{161, 21,15,15500},
                {179, 17,10,11300},{200, 21,25,17800},{213, 11,14,15300},
                {241, 22,15, 9400},{258, 11,24,13200},{281, 23,16,19300},
                {289, 13,15,15200},{317, 19,15,12200},{340, 16,19,16400}
            };
            auto Crest=[&](double A,int Band)
            {
                if(Band==0)
                    return 3350.+1050.*FMath::Sin(5.*A+.47)+660.*FMath::Cos(11.*A-1.)
                        +440.*FMath::Sin(17.*A)+210.*FMath::Cos(29.*A+1.);
                if(Band==2)
                    return 14300.+2700.*FMath::Sin(6.*A+.4)+2980.*FMath::Cos(11.*A-.6)
                        +1910.*FMath::Sin(19.*A)+1380.*FMath::Cos(31.*A-1.);
                const double Deg=FMath::RadiansToDegrees(A);
                double Summit=5900.+890.*FMath::Sin(A*7.)+640.*FMath::Cos(A*19.);
                for(const auto& Peak:MainRange)
                {
                    const double D=FMath::FindDeltaAngleDegrees(Peak.Azimuth,Deg);
                    const double Weight=FMath::Max(0.,1.-FMath::Abs(D)/(D<0.?Peak.Left:Peak.Right));
                    Summit=FMath::Max(Summit,5200.+(Peak.Height-5200.)*Weight);
                }
                return Summit+680.*FMath::Cos(41.*A+.8)+420.*FMath::Sin(73.*A);
            };
            // Clip each face against a varying snow line. Interpolate
            // both halves on the same edges, without coplanar overlay meshes.
            auto IceLine=[](const FVector& V)
            {
                const double A=FMath::Atan2(V.Y,V.X);
                return V.Z-12700.+1270.*FMath::Cos(15.*A)+840.*FMath::Sin(51.*A-.5)
                    +490.*FMath::Sin(79.*A+V.Z*.00035);
            };
            auto Facet=[&](FVector A,FVector B,FVector C,int Band)
            {
                const FVector Centre=(A+B+C)/3.;
                const FVector Facing=FVector::CrossProduct(C-A,B-A).GetSafeNormal();
                const FVector Across=FVector(-Centre.Y,Centre.X,0).GetSafeNormal();
                const double Light=Facing.Z*.57+FVector::DotProduct(Facing,Across)*.64+
                    AlpineRandom.FRandRange(-.08f,.08f);
                if(Band!=1)
                {
                    const EAlpineShade Shade=Band==2?(Light>.48?DistantHaze:DistantBlue):
                        Light<.11?PineLight:Light<.56?Moss:Heather;
                    Batches[Shade].Face(A,B,C,Shade);
                    return;
                }
                const EAlpineShade Stone=Light<.04?GraniteShade:Light<.47?Granite:GraniteLight;
                const EAlpineShade Ice=Light<.31?GlacialBlue:Firn;
                const FVector V[3]={A,B,C};
                const double D[3]={IceLine(A),IceLine(B),IceLine(C)};
                const int32 Count=int32(D[0]>=0.)+int32(D[1]>=0.)+int32(D[2]>=0.);
                if(Count==0||Count==3)
                {
                    const EAlpineShade Shade=Count?Ice:Stone;
                    Batches[Shade].Face(A,B,C,Shade);
                    return;
                }
                const bool SingleSnow=Count==1;
                const int32 K=(D[0]>=0.)==SingleSnow?0:((D[1]>=0.)==SingleSnow?1:2);
                const int32 Next=(K+1)%3,Prev=(K+2)%3;
                auto Cut=[&](int32 J){return V[K]+(V[J]-V[K])*(D[K]/(D[K]-D[J]));};
                const FVector U=Cut(Next),W=Cut(Prev);
                const EAlpineShade Solo=SingleSnow?Ice:Stone,Other=SingleSnow?Stone:Ice;
                Batches[Solo].Face(V[K],U,W,Solo);
                Batches[Other].Face(U,V[Next],V[Prev],Other);
                Batches[Other].Face(U,V[Prev],W,Other);
            };
            // Two overlapping five-sided crowns. Each tree is rooted on an
            // actual mesh triangle, including at the broken edge of the ridge.
            auto Fir=[&](FVector Root,double Height)
            {
                const double Phase=AlpineRandom.FRandRange(0.f,6.28f);
                const double Radius=Height*AlpineRandom.FRandRange(.155f,.235f);
                const FVector Lean(FMath::Cos(Phase)*Height*.055,FMath::Sin(Phase)*Height*.055,0.);
                for(int Tier=0;Tier<2;++Tier)
                {
                    const FVector BasePoint=Root+FVector::UpVector*(Height*(Tier?.29:-.10))+Lean*(Tier*.36);
                    const FVector Tip=Root+FVector::UpVector*(Height*(Tier?1.:.65))+Lean;
                    auto Vertex=[&](int J)
                    {
                        const double Angle=Phase+Tier*.43+J*(2.*UE_DOUBLE_PI/5.);
                        return BasePoint+FVector(FMath::Cos(Angle),FMath::Sin(Angle),0)*(Radius*(Tier?.71:1.));
                    };
                    for(int J=0;J<5;++J)
                    {
                        const EAlpineShade Colour=Tier&&J%3?PineLight:PineShadow;
                        Batches[Colour].Face(Vertex(J+1),Vertex(J),Tip,Colour);
                    }
                }
            };
            // Three closed radial strips with different frequencies, staggered
            // ribs and depth. The last sector shares the first column exactly.
            // Even if every granite triangle were clipped, this uses <30k vertices.
            int32 Trees=0;
            for(int Band=0;Band<3;++Band)
            {
                const int32 Sectors=Band==0?128:Band==1?164:100;
                const int32 Rows=Band==0?3:Band==1?5:4;
                const double Inner=Band==0?21500.:Band==1?29600.:44700.;
                const double Span=Band==0?9100.:Band==1?20100.:30700.;
                const double Step=2.*UE_DOUBLE_PI/Sectors;
                TArray<FVector> Grid;
                Grid.Reserve(Sectors*(Rows+1));
                for(int J=0;J<Sectors;++J)
                {
                    const double A0=Step*(J+Band*.28+AlpineRandom.FRandRange(-.24f,.24f));
                    const double H=Crest(A0,Band);
                    const double Fold=1.+.094*FMath::Sin(13.*A0)+.072*FMath::Cos(29.*A0);
                    const double Lean=Step*AlpineRandom.FRandRange(-.17f,.17f);
                    for(int L=0;L<=Rows;++L)
                    {
                        const double T=double(L)/Rows;
                        const double A=A0+Lean*T;
                        const double R=Inner+Span*T*Fold;
                        const double Z=(H+6.)*T-6.+H*T*(1.-T)*AlpineRandom.FRandRange(-.37f,.37f);
                        Grid.Emplace(R*FMath::Cos(A),(R-2700.)*FMath::Sin(A),Z);
                    }
                }
                for(int J=0;J<Sectors;++J)
                for(int L=0;L<Rows;++L)
                {
                    const int32 P=J*(Rows+1)+L,Q=((J+1)%Sectors)*(Rows+1)+L;
                    const FVector A=Grid[P],B=Grid[Q],C=Grid[Q+1],D=Grid[P+1];
                    if(Band==0&&L==0)
                    {
                        // Woodland floor between the playable grass edge and
                        // the foothills. The inner edge tucks under the turf.
                        const FVector NearA(A.X*(18500./21500.),A.Y*(15950./18800.),-4.);
                        const FVector NearB(B.X*(18500./21500.),B.Y*(15950./18800.),-4.);
                        Batches[Moss].Face(NearA,NearB,B,Moss);
                        Batches[Moss].Face(NearA,B,A,Moss);
                    }
                    const bool Flip=((J+L*3)%5)<2;
                    Facet(A,B,Flip?D:C,Band);
                    Facet(Flip?B:A,C,D,Band);
                    if(Band||L==0||Trees>=300)continue;
                    const double Density=FMath::Sin(J*.43+L*.51)+.67*FMath::Cos(J*.81);
                    const int32 Count=Density< -.35?0:Density<.45?1:2;
                    for(int N=0;N<Count&&Trees<300;++N)
                    {
                        const double U=AlpineRandom.FRandRange(.08f,.83f);
                        const double V=(1.-U)*AlpineRandom.FRandRange(.14f,.95f);
                        const FVector Root=A+(B-A)*U+((Flip?D:C)-A)*V;
                        Fir(Root,AlpineRandom.FRandRange(680.f,1540.f));
                        ++Trees;
                    }
                }
            }
            for(int32 Shade=0;Shade<AlpineShadeCount;++Shade)
            {
                const FAlpineBatch& Part=Batches[Shade];
                Bowl.Surface->CreateMeshSection(FirstAlpineSection+Shade,Part.P,Part.I,Part.N,Part.UV,
                    TArray<FColor>(),TArray<FProcMeshTangent>(),false);
            }
        }
        for(int32 Shade=0;Shade<AlpineShadeCount;++Shade)
            Bowl.Surface->SetMaterial(FirstAlpineSection+Shade,Tint(Bowl,AlpinePalette[Shade]));
    };
    WorkshopAlps(BakeSkyline);
}
