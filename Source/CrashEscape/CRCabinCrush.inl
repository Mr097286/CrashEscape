// Loaded by CRVehicleDents.cpp in the vehicle-local material path. The
// window belt and roof collider give us the occupied cabin, not the top
// of a wing, antenna or the van's roof-mounted hardware.
struct FCabinPress
{
    FVector Centre,Half;
    double Belt,Width,Roof,Strength;
    bool Open,Van;
};

FCabinPress CabinPress(ECRVehicleKind Kind,const FDoorSkin& Skin)
{
    const FTransform Hull=CRMovingFleet::IntegratedHull(Kind);
    const FVector Mid=Hull.GetLocation(),Half=Hull.GetScale3D().GetAbs();
    const double Strength=Kind==ECRVehicleKind::Armored?.72:Kind==ECRVehicleKind::Klin?.81:
        Kind==ECRVehicleKind::Bizon?.88:Kind==ECRVehicleKind::Rocket?.91:1.;
    return {Mid,Half,Skin.BeltZ,Skin.Width,Mid.Z+Half.Z,Strength,
        Kind==ECRVehicleKind::Klin,Kind==ECRVehicleKind::Rocket};
}

bool HitsCabinRoof(const FCabinPress& C,const FVector& P)
{
    return C.Width>0.&&P.Z>=FMath::Lerp(C.Belt,C.Roof,.50)
        &&FMath::Abs(P.X-C.Centre.X)<C.Half.X+19.
        &&FMath::Abs(P.Y-C.Centre.Y)<FMath::Max(C.Half.Y*1.35,C.Width)+10.;
}

// Cap new derived lobes at the same four material channels. The original
// contact index, colour, crack seed, mounts and all health stay untouched.
// This runs after the primary wing/pillar fold. Each new lobe has zero
// damage gain, so neither an intact pane nor an adjacent lamp can light up.
bool ShapeRoofOrTail(const FCabinPress& C,const CRDentZones::FZones& Z,const FCRDent& D,
    int32 Index,FDentShape (&Shapes)[DentSlots],int32& Count)
{
    const double Depth=D.Push.Size();
    if(C.Width<1.||Depth<=8.*C.Strength)return false;
    const FVector N=D.Push/Depth;
    const bool Roof=N.Z<-.76&&HitsCabinRoof(C,D.Point)&&!CRDentZones::OnHood(Z.Hood,D.Point);
    const FBox& Face=Z.RearBumper;
    const bool Rear=N.X>.69&&D.Point.X<Face.Max.X+16.&&D.Point.Z<C.Belt+27.
        &&D.Point.Z>Face.Min.Z-10.&&FMath::Abs(D.Point.Y)<FMath::Max(C.Width,Face.GetExtent().Y)+14.;
    if(!Roof&&!Rear)return false;

    const double Pressure=FMath::SmoothStep(8.*C.Strength,14.*C.Strength,Depth);
    const double Weight=Pressure*C.Strength;
    const double Load=Depth*Weight;
    FDentShape& Hit=Shapes[Index];
    auto Lobe=[&](FVector Centre,FVector Bend,double Radius)
    {
        if(Count>=DentSlots)return;
        // Never normalize a weaker new shoulder over a real contact. Only
        // small overlap is needed to continue the loaded sheet to its seam.
        for(int32 I=0;I<Count;++I)
        {
            const double Gap=FVector::Dist(Shapes[I].Point,Centre);
            if(Shapes[I].Wear>0.)Radius=FMath::Min(Radius,.985*Gap);
            else if(Gap<21.)return;
        }
        if(Radius<25.||Bend.SizeSquared()<.003)return;
        Shapes[Count++]={Centre,Bend.GetClampedToMaxSize(.29*Radius),float(Radius),0.f};
    };
    if(Roof)
    {
        const double Span=FMath::Clamp(C.Half.Y*.91,38.,C.Width*.91);
        const double Side=FMath::Clamp((D.Point.Y-C.Centre.Y)/Span,-1.,1.);
        const double Edge=FMath::Abs(Side);
        const double Run=FMath::Clamp((D.Point.X-C.Centre.X)/C.Half.X,-1.,1.);
        const double GlassH=FMath::Max(15.,C.Roof-C.Belt);
        // A corner clips one rail and drags the surrounding crown with it.
        // On an open cage the tubes bend locally and the foot stays fixed.
        const double Width=C.Open?74.:FMath::Clamp(46.+Span*.86+C.Half.X*.31-17.*Edge,94.,157.);
        Hit.Radius=float(FMath::Lerp(double(Hit.Radius),Width,Pressure));
        const double Bite=FMath::Clamp(GlassH*.44,13.,21.5);
        Hit.Push.Z=FMath::Lerp(Hit.Push.Z,-FMath::Min(Bite,Depth*(1.15+.09*Edge)*C.Strength),Pressure);
        Hit.Push.Y-=Side*Load*(C.Open?.09:.21);
        Hit.Push.X-=Run*Load*.12;
        // A central strike compresses both bows. An off-centre strike
        // transfers load down just the adjacent A and C pillars.
        const double Near=Run>=0.?1.:-1.;
        for(double End:{-Near,Near})
        {
            const FVector Bow(C.Centre.X+End*C.Half.X*.83,
                C.Centre.Y+Span*FMath::Clamp(Side*.97+.52*N.Y,-1.,1.),
                C.Roof-GlassH*(C.Open?.18:.26));
            const double Reach=FMath::Clamp(1.-.39*FMath::Abs(Run-.83*End),.27,1.);
            Lobe(Bow,FVector(-.19*End+.14*N.X,-.23*Side+.22*N.Y,-.79)*Load*Reach,
                FMath::Clamp(.80*Span+.23*C.Half.X,46.,101.));
        }
        return true;
    }

    // Take the compressed length from the rear face to the actual cabin,
    // leaving the registration of the bumper and separate wing unchanged.
    const double Tail=Face.Min.X;
    const double Length=FMath::Clamp(C.Centre.X-C.Half.X-Tail,50.,181.);
    const double Width=FMath::Min(C.Width,Face.GetExtent().Y);
    const double Side=FMath::Clamp((D.Point.Y-Face.GetCenter().Y)/FMath::Max(1.,Width),-1.,1.);
    const double Edge=FMath::Abs(Side);
    const double Slide=FMath::Clamp(N.Y-(CRDentZones::IsFoldedCorner(D)?.51*FMath::Sign(Side):0.),-.44,.44);
    const double Height=FMath::SmoothStep(Face.GetCenter().Z,C.Belt+10.,D.Point.Z);
    const double PushWidth=FMath::Clamp(Width*(1.51-.37*Edge),86.,165.);
    Hit.Radius=float(FMath::Lerp(double(Hit.Radius),PushWidth,Pressure));
    Hit.Push.X+=Load*(.27-.13*Height);
    Hit.Push.Z-=Load*(.065+.24*Height);
    // The short tail of a cage collapses into the rail. The tall van folds
    // inward at its back doors. On closed cars the deck buckles up between
    // bumper and glass, then settles down toward the rear window base.
    const double DeckZ=C.Open?C.Belt:FMath::Max(Face.Max.Z+6.,C.Belt-6.);
    const double FoldX=Tail+(C.Van?22.:Length*(.36+.10*Height+.07*Edge));
    const double FoldY=Face.GetCenter().Y+Width*FMath::Clamp(.81*Side+.45*Slide,-.89,.89);
    const double RidgeZ=C.Open?.31:C.Van?-.34:.94-.68*Height;
    const double FoldWidth=FMath::Clamp(.66*Width+.11*Length,36.,91.);
    Lobe({FoldX,FoldY,DeckZ},FVector(C.Van?.87:.42,.24*Slide-.13*Side,RidgeZ)*Load,FoldWidth);
    if(!C.Open)
    {
        const double ReturnX=C.Van?Tail+36.:Tail+Length*.77;
        const double ReturnZ=C.Van?FMath::Lerp(C.Belt,C.Roof,.4):C.Belt+3.;
        Lobe({ReturnX,FoldY*.74,ReturnZ},FVector(.29,-.13*Side,-.37)*Load,FoldWidth*.87);
        // A centred impact spans the boot. An oblique one visibly kicks
        // the adjacent shoulder, but never rolls over the remote tail light.
        const double FarY=FoldY-Width*(Side>=0.?1.:-1.)*.61;
        if(Edge>.20)Lobe({FoldX+Length*.08,FarY,DeckZ},FVector(.31,.09*Slide,.56*RidgeZ)*Load,FoldWidth*.78);
    }
    return true;
}
