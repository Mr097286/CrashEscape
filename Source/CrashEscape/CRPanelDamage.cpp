#include "CRGame.h"
#include "CRImpactLoad.h"
#include "CRBonnetCuts.h"
#include "CRBonnetResponse.h"
#include "CRPhysicsMeshReady.h"
#include "Misc/PackageName.h"
#include "CRJumpKartData.h"
#include "CRPanelDebris.h"
#include "CRFleetPanelData.h"
#include "CRMovingFleetData.h"
#include "CRGameplayExperiments.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace
{
    constexpr int32 Modules[]={10,11,20,14,15,18,19};
    constexpr int32 Bent=15,Loose=40,Torn=85;
    // At the tear threshold the outer tabs give way first. The inner strap
    // needs a separate pull or a heavy, square blow to the weakened face.
    bool LastTabHolds(const ACRVehicle& C,int Slot,const FVector& P,const CRImpactLoad::FSample& Hit,float Fraction)
    {
        const auto* Layout=CRFleetPanels::Find(C.Kind);
        if(!Layout||!Layout->Parts[Slot].Path)return false;
        const auto& Box=Layout->Parts[Slot].Box;
        if(C.bAnimatingDents||C.GetWorld()->GetTimeSeconds()<C.MountCooldown||
           Box.ComputeSquaredDistanceToPoint(P)>FMath::Square(20.)||Fraction<.13f)return true;
        const double Edge=FMath::Clamp(FMath::Abs(P.Y-Box.GetCenter().Y)/FMath::Max(1.,Box.GetExtent().Y),0.,1.);
        const double Peel=FMath::Clamp(.62*Edge+FMath::Abs(Hit.Shear.Y)+.30*FMath::Abs(Hit.Inward.Y),0.,1.);
        const double Axial=FMath::Clamp(Hit.Inward.X*(Slot==0?-1.:1.),0.,1.);
        const double Pull=Hit.ClosingSpeed*(.35+.65*Axial);
        return Pull<FMath::Lerp(2220.,1470.,Peel);
    }

    // AnimateFleetPanels starts from each panel's authored pose every frame.
    // Keep the opposite attachment seated while the loaded end twists down.
    void SettleMountedBumpers(ACRVehicle& C)
    {
        if(C.GetNetMode()==NM_DedicatedServer||C.PanelWear.Num()<2||(!C.PanelWear[0]&&!C.PanelWear[1])||
            !CRMovingFleet::IsSelectable(int32(C.Kind)))return;
        const auto* Layout=CRFleetPanels::Find(C.Kind);
        if(!Layout)return;
        for(int Slot=0;Slot<2;++Slot)
        {
            if(!C.PanelWear.IsValidIndex(Slot)||!C.PanelWear[Slot])continue;
            auto* Mesh=C.PanelComponent(Slot);
            if(!Mesh||!Mesh->IsVisible())continue;
            const auto& Part=Layout->Parts[Slot];
            const FVector Half=Part.Box.GetExtent();
            const double Yield=FMath::SmoothStep(6.,22.,double(C.PanelWear[Slot]));
            FVector Shift=(Mesh->GetRelativeLocation()-Part.Offset)*Yield;
            FRotator Rotation=Mesh->GetRelativeRotation()*Yield;
            const double Tip=Half.Y*FMath::DegreesToRadians(Rotation.Roll);
            const double Corner=FMath::SmoothStep(.3,2.7,FMath::Abs(Tip));
            const FVector Anchor(0.,-.80*FMath::Sign(Tip)*Half.Y,0.);
            Rotation.Roll*=1.+.45*Corner;
            Rotation.Yaw*=1.+.16*Corner;
            Shift-=.72*Corner*(Shift+Rotation.RotateVector(Anchor)-Anchor);
            // The loose corner settles below its last struck pose about the surviving mount.
            const double SagFactor=Corner*FMath::SmoothStep(40.,84.,double(C.PanelWear[Slot]));
            const FVector Pivot=Rotation.RotateVector(Anchor);
            Rotation.Roll+=FMath::Sign(Tip)*SagFactor*FMath::RadiansToDegrees(3.2/FMath::Max(30.,Half.Y));
            Shift+=Pivot-Rotation.RotateVector(Anchor);
            // Avoid pulling the attached edge out of its socket or into the road.
            Shift.X=(Slot==0?-1.:1.)*FMath::Clamp(FMath::Abs(Shift.X),0.,Half.X*.68);
            const double Drop=-Shift.Z+FMath::DegreesToRadians(Half.X*FMath::Abs(Rotation.Pitch)+Half.Y*FMath::Abs(Rotation.Roll));
            const double Clearance=FMath::Max(0.,Part.Box.Min.Z+C.WheelBottom()-3.);
            if(Drop>Clearance){const double Limit=Clearance/Drop;Shift.Z*=Limit;Rotation.Pitch*=Limit;Rotation.Roll*=Limit;}
            Mesh->SetRelativeLocationAndRotation(Part.Offset+Shift,Rotation);
        }
    }
    bool HasIndependentSuspension(const ACRVehicle* V)
    {
        return V->HasMechanicalModel()&&V->Kind!=ECRVehicleKind::Hover&&
            CRGameplay::Enabled(V->GetWorld(),CRGameplay::PanelDamage);
    }
    float Wear(const ACRVehicle* V,int32 Slot)
    {
        if(!V->PanelWear.IsValidIndex(Slot)||!V->PanelWear[Slot])return 0.f;
        return (V->PanelDamageEnabled()||(Slot>=7&&HasIndependentSuspension(V)))?V->PanelWear[Slot]/100.f:0.f;
    }
    bool HasRearWing(const ACRVehicle* V)
    {
        const auto* Layout=CRFleetPanels::Find(V->Kind);
        return Layout&&Layout->Parts[2].Path&&Layout->Parts[2].Box.GetCenter().X<0;
    }
    // Direct and delayed failures use the same authored panel, material,
    // inherited velocity and single networked tear cue.
    bool ReleasePanel(ACRVehicle& C,int32 Part,const FVector& WorldPoint,float BodyDose,bool Delayed=false)
    {
        auto* Source=C.PanelComponent(Part);
        if(Source&&Source->GetStaticMesh())
        {
            FActorSpawnParameters Spawn;Spawn.Owner=&C;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            auto* Piece=C.GetWorld()->SpawnActor<ACRPanelDebris>(Source->GetComponentLocation(),Source->GetComponentRotation(),Spawn);
            if(!Piece&&Delayed)return false;
            if(Piece)
            {
                Piece->SetActorScale3D(Source->GetComponentScale());
                Piece->PartMass=Part<2?9.f:Part==2?7.f:4.f;
                const FVector Out=(Source->GetComponentLocation()-C.GetActorLocation()).GetSafeNormal2D();
                const FVector LocalVelocity=C.UsesRigidBody()?C.Collision->GetPhysicsLinearVelocityAtPoint(Source->GetComponentLocation()):C.GetVelocity();
                const FVector Up=C.GetActorUpVector();
                const float Severity=FMath::Clamp(BodyDose/40.f,0.f,1.f);
                const FVector Lever=(WorldPoint-Source->GetComponentLocation()).GetClampedToMaxSize(105.);
                const auto* Load=CRImpactLoad::For(C);
                const FVector Slide=Load?C.GetActorQuat().RotateVector(Load->Shear):FVector::ZeroVector;
                const FVector Normal=Load?C.GetActorQuat().RotateVector(Load->Inward):-Out;
                const FVector Deflection=FVector::VectorPlaneProject(Normal,Out);
                // Failed mounts on a bump release with the chassis velocity, without a second crash impulse.
                const bool RoadTear=Delayed&&!Load&&C.Health>0&&Part!=2;
                const float Eject=C.Health<=0?280.f:RoadTear?32.f:65.f+Severity*92.f;
                const float Lift=C.Health<=0?220.f:RoadTear?22.f:38.f+Severity*(Part==2?220.f:60.f);
                const FVector V=LocalVelocity+Out*Eject+Up*Lift
                    +(Slide*195.+Deflection*115.).GetClampedToMaxSize(235.)*Severity;
                if(C.HasJumpKartModel())Piece->Launch(Modules[Part],V);
                else Piece->LaunchPanel(Source->GetStaticMesh(),V,C.Kind==ECRVehicleKind::Bike,C.Color());
                const FVector Spin=C.UsesRigidBody()?C.Collision->GetPhysicsAngularVelocityInRadians():FVector::ZeroVector;
                const FVector Twist=FVector::CrossProduct(Lever,Normal+Slide*.6)*(.045*Severity);
                Piece->Mesh->SetPhysicsAngularVelocityInRadians((Spin+Twist+FVector::CrossProduct(Out,Up)*(RoadTear?.65f:1.6f)).GetClampedToMaxSize(8.f));
            }
        }
        else if(Delayed)return false;
        if(Source&&Source->GetStaticMesh())C.PanelTearFeedback(Source->GetComponentLocation());
        if(C.HasJumpKartModel())C.DetachedModules|=1u<<Modules[Part];
        return true;
    }

    // A real end-on contact can tear both hinges. This is evaluated before
    // AddDent, so the first impact cannot count its own raised fold twice.
    bool BreakBonnet(ACRVehicle& C,const FVector& P,float Dose)
    {
        const auto* Load=CRImpactLoad::For(C);
        if(!Load||Load->ClosingSpeed<=0.f||Load->LatchTransfer<.75f||Load->Inward.X>-.72||
           !HasIndependentSuspension(&C)||C.bBombShattered||C.IsPhasing()||C.IsTeleporting()||
           !C.MechanicalParts[0]||!C.MechanicalParts[0]->GetStaticMesh())return false;
        const double Speed=Load->ClosingSpeed*(-Load->Inward.X);
        const double Fraction=Dose/C.MaxHealth();
        // An unfolding dent belongs to this compression, even if a different
        // contact point on the nose fires a second callback in the same frame.
        if(Speed<2250.||Fraction<.172||C.bAnimatingDents)return false;
        const auto* Cut=CRBonnetCuts::Find(int32(C.Kind));
        if(Cut?CRBonnetResponse::Lost(C):(!CRBonnetCuts::FindTrim(int32(C.Kind))||C.IsPanelDetached(2)))return false;
        const auto Zones=CRDentZones::ForVehicle(C,*C.MechanicalParts[0]);
        const auto& Nose=Zones.FrontBumper;
        const auto& Hood=Zones.Hood;
        const bool Low=Nose.ExpandBy(FVector(18,9,13)).IsInsideOrOn(P)&&P.X>Nose.Min.X-4.;
        if(!Low&&(!CRDentZones::OnHood(Hood,P)||P.X<Hood.GetCenter().X))return false;
        const double Edge=FMath::Abs(P.Y-Nose.GetCenter().Y)/FMath::Max(1.,Nose.GetExtent().Y);
        if(Edge>.93)return false;
        // A straight impact folds metal. A subsequent oblique hit must
        // wrench the already weakened hinge sideways to separate the panel.
        const auto Fold=CRBonnetResponse::Opening(C,Hood);
        const bool LooseHinge=Cut?Fold.Torque>.10:
            (C.PanelWear.IsValidIndex(2)&&C.PanelWear[2]>=Loose);
        if(!LooseHinge)return false;
        const double SideLoad=FMath::Abs(Load->Shear.Y)+.60*Edge+.32*FMath::Abs(Load->Inward.Y);
        const double Leverage=FMath::Lerp(.50,.37,FMath::SmoothStep(2250.,3450.,Speed));
        if(SideLoad<Leverage-.065*FMath::Abs(Fold.Twist))return false;
        if(!Cut)
        {
            if(!C.PanelDamageEnabled()||!C.PanelComponent(2)||!ReleasePanel(C,2,C.GetActorTransform().TransformPosition(P),48.f,true))return false;
            C.PanelWear[2]=100;
            return true;
        }

        // Traced lids have the donor's origin, often a metre behind the
        // actual sheet. Launch at its centre of mass with the current hinge.
        const FString Path=Cut->Asset(true);
        auto* Asset=LoadObject<UStaticMesh>(nullptr,*(Path+TEXT(".")+FPackageName::GetShortName(Path)));
        if(!Asset)return false;
        CRReadyPhysicsMesh(Asset);
        auto* Lid=C.FindComponentByTag<UStaticMeshComponent>(TEXT("CR_LiftBonnet"));
        auto* Core=C.FleetPanels.IsValidIndex(7)?C.FleetPanels[7].Get():nullptr;
        if(!Core||!Core->GetVisibleFlag()||!Core->GetStaticMesh())Core=C.MechanicalParts[0].Get();
        const FTransform Pose=Lid&&Lid->GetVisibleFlag()&&Lid->GetStaticMesh()==Asset?
            Lid->GetComponentTransform():Core->GetComponentTransform();
        const auto Box=Asset->GetBoundingBox();
        const FVector Centre=Pose.TransformPosition(Box.GetCenter());
        const FVector Scale=Pose.GetScale3D()*CRBonnetResponse::ProxyScale(Box);
        const FTransform Initial(Pose.GetRotation(),Centre,Scale);
        auto* Piece=C.GetWorld()->SpawnActorDeferred<ACRPanelDebris>(ACRPanelDebris::StaticClass(),Initial,&C,nullptr,
            ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if(!Piece)return false;
        Piece->ModuleIndex=CRBonnetResponse::DebrisModule;
        Piece->PartMass=7.f;
        Piece->FinishSpawning(Initial);
        const FVector Inherited=C.UsesRigidBody()?C.Collision->GetPhysicsLinearVelocityAtPoint(Centre):C.GetVelocity();
        const FVector Up=C.GetActorUpVector();
        const FVector Slide=C.GetActorQuat().RotateVector(Load->Shear);
        const double Rise=FMath::Clamp(270.+.09*(Speed-1720.),270.,565.);
        Piece->LaunchPanel(Asset,Inherited+Up*Rise+Slide*215.+C.GetActorForwardVector()*92.);
        if(!Piece->Mesh->IsSimulatingPhysics()){Piece->Destroy();return false;}
        const double Spin=FMath::Clamp(-P.Y*.046-2.8*Load->Shear.Y,-4.5,4.5);
        Piece->Mesh->SetPhysicsAngularVelocityInRadians(C.GetActorQuat().RotateVector({Spin,-3.65,Spin*.33}));
        C.DetachedModules|=CRBonnetResponse::CutDetached;
        C.PanelTearFeedback(Centre);
        return true;
    }

    void CheckLooseMounts(ACRVehicle& C,float Delta)
    {
        if(!C.bMountSampleValid&&C.PanelWear.IsEmpty())return;
        const float Now=C.GetWorld()->GetTimeSeconds();
        // Only a previously loosened attachment can give way on the road.
        // Neither the impact frame nor a held turn should strip a whole car.
        int32 LooseMask=0;
        for(int32 I=0;I<7&&C.PanelWear.IsValidIndex(I);++I)
            if(C.PanelWear[I]>=(I==2?80:72)&&C.PanelWear[I]<Torn)LooseMask|=1<<I;
        if(!LooseMask||Delta>.10f||C.Health<=0.f||C.IsPhasing()||C.IsTeleporting()||
            C.GroundedWheels<2||Now<C.ShieldUntil||Now<C.MountCooldown||
            Now<C.LastHitTime+.50f||C.GetActorUpVector().Z<.70)
        {
            C.bMountSampleValid=false;
            return;
        }
        const auto* State=C.GetWorld()->GetGameState<ACRGameState>();
        if(!State||State->bOver||State->bLobby||State->bWaitingForHost||State->IsStarting())
        {C.bMountSampleValid=false;return;}
        const float Forward=float(C.Collision->GetPhysicsLinearVelocity()|C.GetActorForwardVector());
        if(FMath::Abs(Forward)<850.f){C.bMountSampleValid=false;return;}
        const float Yaw=float(C.Collision->GetPhysicsAngularVelocityInRadians()|C.GetActorUpVector());
        const float SideLoad=Forward*Yaw;
        const bool Turning=FMath::Abs(C.FrontSteerAngle)>9.f&&FMath::Abs(SideLoad)>1450.f&&
            (FMath::Abs(C.MountLastYawLoad)<=1450.f||SideLoad*C.MountLastYawLoad<0.f);
        C.MountLastYawLoad=SideLoad;

        // PhysicsDrive filters travel with an exponential response. Recover
        // the size of the road step instead of thresholding a per-frame delta.
        const float Alpha=FMath::Max(.001f,1.f-FMath::Exp(-14.f*Delta));
        int32 Selected=INDEX_NONE;float Best=0.f;
        FVector Lever=FVector::ZeroVector;
        for(int32 Wheel=0;Wheel<C.WheelCount();++Wheel)
        {
            const float Previous=C.MountLastTravel[Wheel];
            C.MountLastTravel[Wheel]=C.WheelTravel[Wheel];
            if(!C.bMountSampleValid||C.IsMechanicalWheelMissing(Wheel))continue;
            const float Step=(C.WheelTravel[Wheel]-Previous)/Alpha;
            const bool Bump=Step>10.f&&Previous+Step>=9.f&&Previous>=-5.f;
            const FVector Foot=C.PhysicsContact(Wheel);
            const bool Outside=Turning&&Foot.Y*SideLoad<0.;
            if(!Bump&&!Outside)continue;
            for(int32 Part=0;Part<7;++Part)
            {
                if(!(LooseMask&(1<<Part))||!C.PanelComponent(Part)||C.IsPanelDetached(Part))continue;
                // An end panel hanging by its last tab needs a real suspension kick.
                if(Part<2&&CRMovingFleet::IsSelectable(int32(C.Kind))&&(!Bump||Step<15.f||C.PanelWear[Part]<82))continue;
                const FVector Centre=C.PanelHitPoint(Part);
                if(Centre.X*Foot.X<=0.||(Part>=3&&Centre.Y*Foot.Y<=0.))continue;
                // A bonnet needs a visibly failed latch and a real front
                // suspension jolt. A turn alone cannot open a closed bonnet.
                if(Part==2&&Centre.X>0.&&(!Bump||!C.Dents.ContainsByPredicate([&](const FCRDent& D)
                {
                    return D.Push.Z<-5.f&&D.Push.X<-.6f&&FVector::DistSquared2D(D.Point,Centre)<FMath::Square(90.);
                })))continue;
                const float Score=C.PanelWear[Part]+(Bump?3.f:0.f)+(Part>=3?1.f:0.f);
                if(Score<=Best)continue;
                Best=Score;Selected=Part;Lever=Foot;
            }
        }
        C.bMountSampleValid=true;
        if(Selected==INDEX_NONE)return;
        C.MountCooldown=Now+1.1f;
        C.bMountSampleValid=false;
        if(!ReleasePanel(C,Selected,C.GetActorTransform().TransformPosition(Lever),11.f,true))return;
        C.PanelWear[Selected]=Torn;
        C.RefreshPanelDamage();
        C.ForceNetUpdate();
    }
}
float ACRVehicle::SuspensionDamage(int32 Wheel) const
{
    if(Wheel<0||Wheel>=WheelCount())return 0;
    float Damage=Wear(this,7+Wheel);
    if(Kind==ECRVehicleKind::Hover)
        Damage=FMath::Max(Damage,Wear(this,3+Wheel)*.65f+Wear(this,PhysicsContact(Wheel).X>0?0:1)*.45f);
    return FMath::Clamp((Damage-.15f)/.85f,0.f,1.f);
}
float ACRVehicle::FenderDrag(int32 Wheel) const
{
    if(Kind==ECRVehicleKind::Hover||!PanelDamageEnabled()||Wheel<0||Wheel>=WheelCount()||!PanelComponent(3+Wheel)||IsPanelDetached(3+Wheel))return 0;
    return FMath::Clamp((Wear(this,3+Wheel)-.30f)/.55f,0.f,1.f)*90.f;
}
float ACRVehicle::PanelDamageMultiplier(const FVector& WorldPoint) const
{
    if(!PanelDamageEnabled())return 1;
    const FVector P=GetActorTransform().InverseTransformPosition(WorldPoint);
    if(Kind==ECRVehicleKind::Hover)return IsPanelDetached(2)&&P.X<-110?1.14f:1.f;
    float Extra=0;
    const int Slot=PanelSlotAt(P);
    if(Slot==0||Slot==1)Extra=IsPanelDetached(Slot)?.18f:Wear(this,Slot)*.06f;
    if(IsPanelDetached(2)&&!HasRearWing(this)&&P.X>PanelHitPoint(2).X*.55&&FMath::Abs(P.Y)<95)Extra+=.14f;
    return 1.f+FMath::Min(.28f,Extra);
}
void ACRVehicle::DamagePanels(float Amount,const FVector& WorldPoint)
{
    if(!HasAuthority()||Amount<3)return;
    if(CRFleetPanels::HasImpactParts(Kind)&&!PanelDamageEnabled())RefreshFleetPanels(true);
    // A one-piece shell has no detachable panels, but its wheel assemblies
    // still absorb local impacts using the authored contact order.
    const bool Panels=PanelDamageEnabled();
    if(!Panels&&!HasIndependentSuspension(this))return;
    const FVector P=GetActorTransform().InverseTransformPosition(WorldPoint);
    if(P.GetAbs().GetMax()>650)return;
    if(PanelWear.Num()!=11)PanelWear.Init(0,11);
    if(BreakBonnet(*this,P,Amount))
    {
        RefreshPanelDamage();
        ForceNetUpdate();
    }
    const int32 Slot=PanelSlotAt(P);if(Slot==INDEX_NONE)return;
    if(!Panels&&Slot<3)return;
    const bool WasDetached=IsPanelDetached(Slot);
    bool LatchTorn=false;
    // Several separate hits bend, loosen, then tear a panel. A first collision
    // should show damage without immediately stripping a healthy vehicle.
    // Body panels need a longer bent/loose phase than the load-bearing
    // suspension. Four capped physical impacts tear metal; suspension damage
    // still reflects the full contact energy and severe direct hits stay severe.
    const float BodyDose=FMath::Clamp(Amount/MaxHealth()*(Kind==ECRVehicleKind::Hover?235.f:155.f),1.f,48.f);
    const float SuspensionDose=FMath::Clamp(Amount/MaxHealth()*235.f,1.f,48.f);
    auto Add=[&](int32 I,float Factor){const float Dose=I>=7?SuspensionDose:BodyDose;PanelWear[I]=uint8(FMath::Clamp(int32(PanelWear[I])+FMath::RoundToInt(Dose*Factor),0,100));};
    if(Slot>=3)
    {
        const bool TyreHit=P.Z<(HasJumpKartModel()?55:10);
        if(PanelComponent(Slot))Add(Slot,TyreHit&&Kind!=ECRVehicleKind::Hover?.55f:1.f);
        if(Slot-3<WheelCount())Add(7+Slot-3,TyreHit?1.f:.55f);
    }
    else if(PanelComponent(Slot))
    {
        const bool Bonnet=CRBonnetCuts::FindTrim(int32(Kind))!=nullptr;
        const auto* Load=CRImpactLoad::For(*this);
        const float Release=Bonnet?CRImpactLoad::BonnetLoad(Load,Amount/MaxHealth()):1.f;
        // A dent in a latched hood is cosmetic. Weak hits must not add
        // mechanical wear or tear a previously loosened lid.
        if(Bonnet&&Slot==2&&Release<=0.f)return;
        Add(Slot,Slot==2?Release:1.f);
        if(Slot<2&&!WasDetached&&PanelWear[Slot]>=Torn&&Load&&Load->ClosingSpeed>=0.f&&
           CRMovingFleet::IsSelectable(int32(Kind))&&LastTabHolds(*this,Slot,P,*Load,Amount/MaxHealth()))
            PanelWear[Slot]=Torn-1;
        // Live hood separation has a single owner, BreakBonnet. Accumulated
        // wear alone must not tear a factory lid or arm a delayed road tear.
        const bool LiveHood=Bonnet&&Load&&Load->ClosingSpeed>=0.f;
        if(LiveHood&&Slot==2&&!WasDetached)PanelWear[2]=FMath::Min<uint8>(PanelWear[2],74);
        if(Slot==0&&BodyDose>=20.f&&Release>0.f&&PanelComponent(2)&&!HasRearWing(this)&&PanelWear[2]<Torn)
        {
            const double Direct=Load?FMath::Clamp(-Load->Inward.X,0.,1.):0.;
            const bool Compression=HasMechanicalModel()&&Direct>.72&&BodyDose*Release>=30.f;
            const bool Loaded=PanelWear[2]>=Loose;
            // Stiff noses can transmit a sharp opening moment without enough
            // permanent crush to tear the hinges. Keep the tear limit separate.
            const double Lever=Bonnet?FMath::SmoothStep(.60,.95,Direct):(Compression?Direct:0.);
            const int Transfer=FMath::RoundToInt(BodyDose*Release*(.58+.60*Lever));
            const int Limit=LiveHood?74:(Compression&&Loaded?100:55);
            PanelWear[2]=uint8(FMath::Max(int(PanelWear[2]),FMath::Min(Limit,int(PanelWear[2])+Transfer)));
            LatchTorn=PanelWear[2]>=Torn;
        }
    }
    MountCooldown=FMath::Max(MountCooldown,GetWorld()->GetTimeSeconds()+.65f);
    bMountSampleValid=false;
    if(PanelWear[Slot]>=Torn&&!WasDetached&&(Kind!=ECRVehicleKind::Hover||Slot==2))ReleasePanel(*this,Slot,WorldPoint,BodyDose);
    if(LatchTorn)ReleasePanel(*this,2,WorldPoint,BodyDose);
    if(Panels)RefreshPanelDamage();
    ForceNetUpdate();
}
void ACRVehicle::RefreshPanelDamage()
{
    if(!HasJumpKartModel())
    {
        RefreshFleetPanels();
        // Dents can arrive before the first wear snapshot reveals the panels.
        if(!HasAuthority()&&!Dents.IsEmpty())RefreshDents();
        return;
    }
    for(int Slot=0;Slot<7;++Slot)JumpKartParts[Modules[Slot]]->SetVisibility(!(DetachedModules&(1u<<Modules[Slot])));
    AnimateDamagedPanels(0);
}
void ACRVehicle::AnimateDamagedPanels(float Delta)
{
    if(!PanelDamageEnabled()){bMountSampleValid=false;return;}
    if(Delta>0.f&&HasAuthority()&&UsesRigidBody()&&HasMechanicalModel())
        CheckLooseMounts(*this,Delta);
    if(!HasJumpKartModel())
    {
        AnimateFleetPanels(Delta);
        SettleMountedBumpers(*this);
        return;
    }
    if(GetNetMode()==NM_DedicatedServer)return;
    const auto* S=GetWorld()->GetGameState<ACRGameState>();
    const float Time=S?S->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();
    const float Motion=FMath::Clamp(float(GetVelocity().Size2D()/1100.f),0.f,1.f);
    for(int32 Slot=0;Slot<7;++Slot)
    {
        const int32 Module=Modules[Slot];auto* Part=JumpKartParts[Module].Get();
        const FVector Base=CRJumpKart::Parts[Module].Offset;
        Part->SetRelativeTransform(FTransform(FRotator::ZeroRotator,Base));
        if(DetachedModules&(1u<<Module))continue;
        const float W=Wear(this,Slot);if(W<Bent/100.f)continue;
        const float Bentness=FMath::Clamp((W-.10f)/.70f,0.f,1.f);
        const float Looseness=FMath::Clamp((W-Loose/100.f)/.45f,0.f,1.f);
        const float Rattle=FMath::Sin(Time*17+Slot*1.7f)*Looseness*(.6f+Motion*3.f+ImpactPanelJolt*5.f);
        FVector Offset=FVector::ZeroVector;FRotator Rotation=FRotator::ZeroRotator;
        if(Slot<2)
        {
            Offset=FVector(Slot==0?-7:7,0,-9)*Bentness;
            Rotation=FRotator(Bentness*5,0,Looseness*13+Rattle);
        }
        else if(Slot==2)
        {
            // Rear bonnet hinge at x=63. Lift the leading edge without translating the hinge.
            Rotation.Pitch=Bentness*8+Looseness*15+Rattle;
            const FVector Hinge(63,Base.Y,Base.Z-5);
            Offset=Hinge+Rotation.RotateVector(Base-Hinge)-Base;
        }
        else
        {
            const float Side=Base.Y>0?1.f:-1.f;
            Offset=FVector(0,-Side*Bentness*5,-Bentness*8);
            Rotation=FRotator(Looseness*5,0,Side*(Bentness*10+Rattle));
        }
        Part->SetRelativeLocationAndRotation(Base+Offset,Rotation);
    }
    for(int32 Wheel=0;Wheel<4;++Wheel)
    {
        auto* Tyre=JumpKartParts[CRJumpKart::WheelIndices[Wheel]].Get();
        const float Side=CRJumpKart::Parts[CRJumpKart::WheelIndices[Wheel]].Offset.Y>0?1.f:-1.f;
        const float Damage=SuspensionDamage(Wheel);
        // Apply steering/camber before wheel spin so the tilted axle stays fixed as the tyre rotates.
        const float Spin=JumpKartWheelAngle*52.f/FMath::Max(1.f,-CRJumpKart::Parts[CRJumpKart::WheelIndices[Wheel]].MinZ);
        const float Steer=CRJumpKart::Parts[CRJumpKart::WheelIndices[Wheel]].Offset.X>0?FrontSteerAngle:0;
        Tyre->SetRelativeRotation((FRotator(0,Steer+Side*Damage*1.8f,Side*Damage*9).Quaternion()*FRotator(Spin,0,0).Quaternion()));
        JumpKartParts[6+Wheel]->SetRelativeRotation(FRotator(0,0,Side*Damage*7));
    }
}
FString ACRVehicle::PanelDamageText() const
{
    if(!PanelDamageEnabled()&&!HasIndependentSuspension(this))return FString();
    if(Kind==ECRVehicleKind::Hover)
    {
        if(IsPanelDetached(2))return TEXT("Кожух сорван — вентилятор уязвим сзади");
        float Leak=0;for(int I=0;I<WheelCount();++I)Leak=FMath::Max(Leak,SuspensionDamage(I));
        if(Leak>.10f)return TEXT("Повреждена юбка — снижена устойчивость подушки");
        if(Wear(this,2)>=.4f)return TEXT("Кожух вентилятора расшатан");
        if(Wear(this,0)>.15f||Wear(this,1)>.15f)return TEXT("Защитная юбка промята");
        return FString();
    }
    int32 Worst=INDEX_NONE;float WorstValue=.30f;
    for(int W=0;W<WheelCount();++W)if(SuspensionDamage(W)>WorstValue){Worst=W;WorstValue=SuspensionDamage(W);}
    if(Worst!=INDEX_NONE)
    {
        const FVector P=PhysicsContact(Worst);
        const TCHAR* End=P.X>0?TEXT("передняя"):TEXT("задняя");
        const TCHAR* Side=FMath::Abs(P.Y)<1?TEXT(""):P.Y>0?TEXT(" правая"):TEXT(" левая");
        return FString::Printf(TEXT("%s: %s%s — нужен ремонт"),Kind==ECRVehicleKind::Hover?TEXT("Опора"):Kind==ECRVehicleKind::Ram?TEXT("Ходовая"):TEXT("Подвеска"),End,Side);
    }
    for(int W=0;W<WheelCount();++W)if(FenderDrag(W)>20)return Kind==ECRVehicleKind::Hover||Kind==ECRVehicleKind::Ram?TEXT("Повреждён борт — нужен ремонт"):TEXT("Крыло задевает шину — нужен ремонт");
    if(IsPanelDetached(2))return HasRearWing(this)?TEXT("Спойлер сорван"):TEXT("Капот сорван — двигатель уязвим");
    if(IsPanelDetached(0)||IsPanelDetached(1))return Kind==ECRVehicleKind::Bike?TEXT("Обтекатель сорван — защита снижена"):TEXT("Бампер сорван — защита снижена");
    if(Wear(this,2)>=.4f)return HasRearWing(this)?TEXT("Спойлер расшатан"):TEXT("Капот расшатан");
    if(Wear(this,0)>=.4f||Wear(this,1)>=.4f)return Kind==ECRVehicleKind::Bike?TEXT("Обтекатель расшатан"):TEXT("Бампер расшатан");
    return FString();
}
