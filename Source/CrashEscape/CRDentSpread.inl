// Included next to FDentShape. All positions are in the undeformed car frame.
// The most loaded adjacent seam gets a cosmetic displacement only when there
// is room after the actual contacts and the main bonnet buckle.
bool NeedsWingSpread(const CRDentZones::FZones& Zones,const FCRDent& D)
{
    const FBox& Face=Zones.FrontBumper;
    return D.Push.SizeSquared()>FMath::Square(6.1)
        &&FMath::Abs(D.Point.Y-Face.GetCenter().Y)>.39*Face.GetExtent().Y
        &&(CRDentZones::OnBumper(Face,D.Point,1.)||(CRDentZones::LampBit(Zones,D)&3));
}

int32 AppendDentSpread(const ACRVehicle& Car,const CRDentZones::FZones& Zones,
    FDentShape (&Shapes)[DentSlots],int32 Count)
{
    if(Count>=DentSlots||Car.Dents.IsEmpty())return Count;
    const auto* Body=Car.MechanicalParts[0].Get();
    const FBox Bounds=Body->GetStaticMesh()->GetBoundingBox().TransformBy(
        Body->GetComponentTransform().GetRelativeTransform(Car.GetActorTransform()));
    const FVector Centre=Bounds.GetCenter(),Half=Bounds.GetExtent().ComponentMax(FVector(1.));
    FDentShape Best{};
    double Strongest=0.;
    for(const FCRDent& D:Car.Dents)
    {
        const double Depth=D.Push.Size();
        if(Depth<=6.1)continue; // a glancing bumper hit is capped at six cm
        const FVector Inward=D.Push/Depth;
        const FVector Rel=(D.Point-Centre)/Half;
        const bool Front=NeedsWingSpread(Zones,D);
        const FBox& Face=Front?Zones.FrontBumper:Zones.RearBumper;
        const bool Rear=!Front&&FMath::Abs(D.Point.Y-Face.GetCenter().Y)>.39*Face.GetExtent().Y
            &&(CRDentZones::OnBumper(Face,D.Point,-1.)||(CRDentZones::LampBit(Zones,D)&12));
        const double Side=Rel.Y>0.?1.:-1.;
        FVector Target,Direction;
        double Scale=1.;
        if(Front||Rear)
        {
            // The free end of the bumper can peel outwards. Behind the lamp
            // the sheet stays tied to the wheel opening and rolls inwards.
            const double End=Front?1.:-1.;
            const double Cross=FMath::Clamp(-Side*Inward.Y,0.,1.);
            Target=Centre+Half*FVector(End*(.75-.09*Cross),Side*.835,.11);
            Target.Z=FMath::Lerp(Target.Z,Face.Max.Z,.28);
            Direction=FVector(-End*(.095+.18*Cross),-Side,.11-.34*Cross);
            // Retain a counter-fold at the first free channel. Do not spread
            // the pressure beyond the contact patch or across the centre line.
            const FVector Offset=Target-D.Point;
            Target=D.Point+Offset.GetClampedToMaxSize(.88*CRDentZones::Radius(D));
        }
        else if(Inward.Z<-.65&&Rel.Z>.56&&FMath::Abs(Rel.X)<.59&&FMath::Abs(Rel.Y)>.15
            &&!CRDentZones::OnHood(Zones.Hood,D.Point))
        {
            // Roof rail into the nearer A/C pillar. A centred landing keeps
            // the original symmetric roof folds rather than picking a side.
            const FTransform Cabin=CRMovingFleet::IntegratedHull(Car.Kind);
            const FVector E=Cabin.GetScale3D();
            const double Mid=E.X>1.?Cabin.GetLocation().X:Centre.X;
            const double End=D.Point.X>=Mid?1.:-1.;
            const double Pillar=Mid+End*FMath::Clamp(E.X*.91,.22*Half.X,.56*Half.X);
            const double Across=FMath::Clamp(E.Y,.54*Half.Y,.81*Half.Y);
            Target=FVector(FMath::Lerp(D.Point.X,Pillar,.85),Centre.Y+Side*Across,Centre.Z+.48*Half.Z);
            Direction=FVector(-.13*End,-.51*Side,-1.);
            Scale=.90;
        }
        else if(-Side*Inward.Y>.73&&FMath::Abs(Rel.Y)>.65&&FMath::Abs(Rel.X)<.66)
        {
            // Keep the trailing door lip. Transfer compression in the other
            // direction towards the adjacent post or wheel arch.
            const double End=Rel.X>-.15?1.:-1.;
            Target=Centre+Half*FVector(FMath::Clamp(Rel.X+.30*End,-.77,.77),Side*.88,
                FMath::Clamp(Rel.Z+.17,-.41,.45));
            Direction=FVector(Inward.X*.45,-Side,-.18);
            Scale=.78;
        }
        else continue;

        // A broad, shallow lobe is safer on thin sheet meshes. Keep it away
        // from existing peaks: the shader normalises overlapping weights and
        // a lobe centred on the hit would make the primary dent shallower.
        // Shape the loaded wing before checking clearance. Widening a fold
        // after those checks can overlap the original peak on a short nose.
        const bool LoadedWing=Front&&D.Push.X<-6.&&CRDentZones::OnBumper(Face,D.Point,1.);
        if(LoadedWing)
        {
            Target.X-=FMath::Clamp(Face.GetSize().Y*.03,3.,7.);
            Scale*=1.13;
        }
        double Width=FMath::Clamp(Half.Y*.56,39.,75.)*(LoadedWing?1.11:1.);
        Width=FMath::Min(Width,FMath::Abs(Target.Y-Centre.Y)*.93);
        Width=FMath::Min(Width,.93*FVector::Dist(Target,D.Point));
        for(int32 I=0;I<Count;++I)
            Width=FMath::Min(Width,.93*FVector::Dist(Target,Shapes[I].Point));
        if(Width<24.)continue;
        const double Travel=Scale*FMath::Min3((Depth-6.1)*1.05,Depth*.43,Width*.118);
        if(Travel<=Strongest)continue;
        Strongest=Travel;
        Best={Target,Direction.GetSafeNormal()*Travel,float(Width),0.f};
    }
    // Zero wear prevents a synthetic paint, lamp or glass hit. Bumper wear,
    // latch state and the replicated contacts remain authoritative.
    if(Strongest>0.)Shapes[Count++]=Best;
    return Count;
}
