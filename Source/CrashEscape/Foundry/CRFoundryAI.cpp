#include "CRFoundryRace.h"
#include "CRFoundryRules.h"
#include "CRFoundryRoad.h"
#include "CRTrackFork.h"
#include "CRFoundryBalance.h"
#include "../CRGame.h"
#include "../CRDriveProfiles.h"
#include "Components/BoxComponent.h"

// Pure pursuit of a lane on the closed ribbon. The output is always a pair of
// pedal/rack demands. Normal racing never writes a transform or velocity.
void ACRFoundryRace::Pilot(FEntry& E,float Dt)
{
    using namespace CRFoundryRules;
    auto* V=E.Car.Get();
    if(!V||!V->Driver||Elapsed<E.StartDelay||E.OffRoute>0.f)return;
    if(V->GetActorUpVector().Z<.42)
    {
        V->SetDriveInput(0.f,0.f);V->bHandbrake=false;
        return;
    }
    const double L=Track.Length();
    const double D=E.Distance;
    const FVector Velocity=V->Collision->GetPhysicsLinearVelocity();
    const double Speed=Velocity.Size2D();
    const auto& Profile=CRDriveProfiles::Get(V->Kind);
    const double Skill=.88+.012*((E.Slot*7+3)%10);
    const double Grip=FMath::Clamp(1180.*Profile.Agility*CRFoundryBalance::Tune(E.Kind).Tyre-0.31*FMath::Max(0.f,Profile.Mass-1180.f),730.,1260.);
    const double Boost=FMath::SmoothStep(0.f,.44f,V->Driver->BoostUntil-V->Driver->Time());
    const double VMax=CRFoundryBalance::Kmh(E.Kind)*(1.+CRFoundryBalance::DraftSpeed*V->DraftStrength)*(1.+(Track.River&&E.bBranch?.36:.26)*Boost)/.036;
    const auto Axis=[this](double S){return Track.Rotation(S).Vector().GetSafeNormal2D();};
    const FVector Forward=Axis(D);
    const double Facing=Forward.Dot(V->GetActorForwardVector());
    // A car travelling tail-first in the race direction must still turn its nose round.
    const FVector Nose=V->GetActorForwardVector();
    const double Longitudinal=Velocity.Dot(Nose);
    const double Sideways=Forward.Cross(Nose).Z;
    if(!E.ReverseTurn&&Facing<-.12&&V->GroundedWheels>=2)
    {
        E.ShiftAt=Elapsed;E.NextShunt=E.ReverseUntil=0.f;
        E.ReverseTurn=FMath::Abs(Sideways)>.38?(Sideways>0.?-1:1):(E.Right>=0.?1:-1);
    }
    if(E.ReverseTurn)
    {
        const double Age=Elapsed-E.ShiftAt;
        V->bHandbrake=false;
        if(Facing>.76&&Longitudinal>=0.&&V->CurrentGear>=0)
        {
#if !UE_BUILD_SHIPPING
            if(bTestDriver)UE_LOG(LogTemp,Display,TEXT("CR_ALIGNED slot=%d car=%d age=%.2f facing=%.3f speed=%.1f"),E.Slot,E.Kind,Age,Facing,Longitudinal*.036);
#endif
            E.ReverseTurn=0;E.ReverseUntil=E.NextShunt=0.f;
            E.DesiredLane=float(FMath::Clamp(E.Right,-590.,590.));E.NoProgress=0;
            E.BestDistance=E.Distance;
        }
        else
        {
            if(V->GroundedWheels<2){V->SetDriveInput(0.f,0.f);return;}
            // Once the nose is through, brake out of reverse with the rack
            // centred. Do not start a second turn while waiting for first gear.
            if(Facing>.76)
            {
                V->SetDriveInput(1.f,0.f);
                return;
            }
            const double Width=E.bBranch?(Track.Polar?1210.:600.):1190.;
            double Centre=0.;
            if(E.bBranch)
            {
                if(Track.Polar)Centre=2453.;
                else
                {
                    const auto Path=CRTrackFork::Path(Track.River,Track.River&&Wrap(D,L)>L*.5?1:0,L);
                    Centre=Path.Sign*(1835.+(Track.River?CRTrackFork::Separation(Wrap(D,L)-Path.Start,Path.Span):0.));
                }
            }
            const double Edge=E.Right-Centre;
            // A slide can carry the car across the whole road after a blink.
            // When nearly parallel to a rail, choose the arc from the CURRENT
            // side, not the side on which the teleport originally put us.
            if(Facing<-.82&&FMath::Abs(Edge)>Width*.46)
                E.ReverseTurn=Edge>0.?1:-1;
            else if(FMath::Abs(Sideways)>.58)
                E.ReverseTurn=Sideways>0.?-1:1;
            const bool Boxed=FMath::Abs(Edge)>Width-375.&&Edge*Sideways>100.;
            if(Elapsed>E.NextShunt&&Age>.36&&Facing<.65&&(Boxed||(Age>1.3&&Speed<135.)))
            {
                E.ReverseUntil=Elapsed+(Boxed?1.42f:.87f);
                E.NextShunt=E.ReverseUntil+.82f;
            }
            // Permit backing *away* from a wall even if the car is pressed
            // against it. Stop backing before the rear hits the opposite rail.
            const bool Backing=Elapsed<E.ReverseUntil&&Facing<.52&&
                (FMath::Abs(Edge)<Width-270.||Edge*Sideways>0.);
            // Long rail scrapes can sustain 20+ km/h indefinitely. First
            // slow physically, then use the usual traffic-checked recovery
            // only if several attempts have failed on a supported car.
            const bool Stalled=Age>9.&&Facing<.25&&E.NoProgress>6.f;
            if(Stalled&&Speed<170.&&Reposition(E,false,false))return;
            const double Target=Stalled?0.:Backing?-595.:Facing>.42?1150.:915.;
            // Opposite throttle brakes the actual travel direction. In reverse
            // the front wheels must turn the other way to maintain yaw.
            const float Pedal=float(FMath::Clamp((Target-Longitudinal)/(Stalled?145.:535.),-1.,1.));
            const float Direction=Longitudinal< -110.||(Longitudinal<=110.&&Backing)?-1.f:1.f;
#if !UE_BUILD_SHIPPING
            if(QAReversal&&E.Slot==Human&&FMath::FloorToInt(Age*4.)!=FMath::FloorToInt((Age-Dt)*4.))
                UE_LOG(LogTemp,Display,TEXT("CR_TURN age=%.2f side=%.1f facing=%.3f across=%.3f speed=%.1f gear=%d steer=%.1f backing=%d"),
                    Age,Edge,Facing,Sideways,Longitudinal*.036,int(V->CurrentGear),Direction*E.ReverseTurn,int(Backing));
#endif
            V->SetDriveInput(Pedal,Direction*E.ReverseTurn);
            return;
        }
    }
    // Keep the five rows staggered through the first bend. Transition
    // progressively so that a full grid cannot converge on three lanes at once.
    const double MergeAt=24800.+(E.Slot/3)*740.;
    const double Blend=FMath::SmoothStep(MergeAt,MergeAt+12200.,D);
    const bool Launch=D<MergeAt;
    bool Clear=true;
    double Target=VMax*Skill;
    const double Drift=FMath::Sin((D/L)*2.*PI+(E.Slot*3.67))*75.;
    double Lane=FMath::Lerp(E.GridLane,(E.Slot%3-1)*445.+Drift,Blend);
    // Brake in advance of the tightest arc that can be reached in this frame's
    // stopping distance, accounting for the lateral grip of the selected car.
    const double Brake=FMath::Clamp(Profile.Brake*CRFoundryBalance::Tune(E.Kind).Brake*.51,740.,1250.);
    for(const double Lead:{0.,950.,2075.,3450.,5160.,7200.,9500.,11800.})
    {
        const double Bend=(Axis(D+Lead+510.)-Axis(D+Lead-510.)).Size2D()/1020.;
        if(Bend<.000008)continue;
        const double Safe=FMath::Sqrt(Grip/Bend+2.*Brake*FMath::Max(0.,Lead-480.));
        Target=FMath::Min(Target,Safe*Skill);
        Clear&=Bend<.000081;
    }
    bool Avoid=false;
    for(int32 I=0;I<TrapCount;I++)
    {
        const auto& T=Hazard(I,Track.River,Track.Polar);
        const double Ahead=T.Position*L-Wrap(D,L);
        if(Ahead>FMath::Clamp(Speed*2.15,3650.,7200.)||Ahead< -475.)continue;
        const double Eta=Ahead/FMath::Max(Speed,600.);
        const float Risk=Opening(I,Elapsed+float(Eta),Track.River);
        if((Risk>.14f||Ahead<1100.||T.Mechanism!=1)&&(T.Mechanism!=1||E.Slot%6!=2))
        {
            Avoid=true;
            Lane=T.Direction*(501.+90.*(E.Slot%3));
        }
        if(Ahead>0.&&Ahead<2450.&&Risk>.19f&&E.Right*T.Direction<265.)Activate(E,0);
    }
    Tactics(E,Speed,Lane,Avoid,Launch);
    double Nearest=1950.;
    const FEntry* LeadRacer=nullptr;
    for(const FEntry& Other:Field)
    {
        if(&Other==&E||!Other.Car.IsValid()||Other.FinishPlace)continue;
        const double Gap=Shortest(Other.Distance-D,L);
        if(Gap<=0||Gap>=Nearest||FMath::Abs(E.Right-Other.Right)>343.)continue;
        Nearest=Gap;LeadRacer=&Other;
    }
    if(LeadRacer)
    {
        Clear=false;
        const double LeadSpeed=LeadRacer->Car->GetVelocity().Dot(Forward);
        if((Speed>LeadSpeed+75.||LeadSpeed<300.)&&FuseSlot!=E.Slot)
        {
            bool Passing=FMath::Abs(Lane-LeadRacer->Right)>360.;
            if(!Avoid&&!Passing)
            {
                const double Direction=LeadRacer->Right>0?-1.:1.;
                for(double Sign:{Direction,-Direction})
                {
                    const double Choice=LeadRacer->Right+Sign*415.;
                    if(FMath::Abs(Choice)>697.)continue;
                    bool Busy=false;
                    for(const FEntry& Other:Field)
                    {
                        if(&Other==&E||Other.FinishPlace)continue;
                        const double Gap=Shortest(Other.Distance-D,L);
                        if(Gap< -720.||Gap>Nearest+660.)continue;
                        if(FMath::Abs(Choice-Other.Right)<327.){Busy=true;break;}
                    }
                    if(!Busy){Lane=Choice;Passing=true;break;}
                }
            }
            const double GapSpeed=LeadSpeed+FMath::Max(0.,Nearest-647.)*(Passing?2.:1.15);
            Target=FMath::Min(Target,FMath::Max(445.,GapSpeed));
        }
    }
    const bool FreeLaunch=Launch&&Elapsed>3.1f+.09f*E.Slot&&E.Slot%3!=1&&Speed>1800.&&Target>Speed+525.;
    if(FreeLaunch&&!LeadRacer&&Clear&&Facing>.98)Activate(E,BoostID);
    if(Clear&&!Launch&&Speed>1670.&&Facing>.95&&FMath::Abs(E.Right)<610.&&D>34500.)Activate(E,1);
    if(E.NoProgress>3.1f&&Elapsed>3.9f&&((V->GroundedWheels>0&&Speed<250.)||(E.NoProgress>6.f&&Speed<350.)))
    {
        if(Reposition(E,false,false))return;
    }
    // A low-speed shunt can leave a nose pinned to the rail. Back out before
    // steering into the next arc, with a timed reset as a last resort.
    const bool Backing=E.NoProgress>1.3f&&Elapsed>2.8f&&(Facing<.38||FMath::Abs(E.Right)>685.)&&E.NoProgress<2.1f;
    if(Backing)
    {
        V->SetDriveInput(-.72f,E.Right>0?.94f:-.94f);
        return;
    }
    E.DesiredLane=FMath::FInterpConstantTo(E.DesiredLane,float(Lane),Dt,Avoid?580.f:405.f);
    const double Look=FMath::Clamp(Speed*.57+345.,635.,2420.);
    double Aim=FMath::Clamp(double(E.DesiredLane),-690.,690.);
    // A rotating subset of the field takes the outside ramp. Never steer
    // through the divider to recover a missed exit, or cut a merge short.
    bool OnFork=false;
    if(Track.Polar)
    {
        const double U=Wrap(D,L)/L;
        const double A=U+Look/L;
        bool Take=(E.Slot+2*E.Completed)%8==3&&E.FailedIceLap!=E.Completed;
        if(U<.15&&Take)for(const auto& Tile:IceRoad.Tiles)if(Tile.OpenAt>=0.f||Tile.BreakAt>=0.f){Take=false;break;}
#if !UE_BUILD_SHIPPING
        if(E.Slot==Human&&ForkCheck&&E.FailedIceLap!=E.Completed)Take=!bMainCheck;
#endif
        if(U>.165)Take=E.Right>1210.;
        // Preserve a receiving lane on the quay when another car is
        // returning from the jump. Do not send through traffic into it.
        if(!Take&&U>.244&&U<.356)
        {
            for(const auto& Other:Field)
            {
                if(&Other==&E||!Other.Car.IsValid()||Other.FinishPlace||Other.Right<940.)continue;
                const double Gap=Shortest(Other.Distance-D,L);
                if(Gap< -3200.||Gap>3900.)continue;
                const double BlendIn=FMath::SmoothStep(.244,.281,U)*(1.-FMath::SmoothStep(.332,.356,U));
                Aim=FMath::Lerp(Aim,FMath::Min(Aim,110.),BlendIn);
                break;
            }
        }
        if(U>.060&&U<CRTrackFork::PortOut&&Take)
        {
            OnFork=true;
            const double Reach=FMath::SmoothStep(.060,.105,A);
            const double Open=FMath::SmoothStep(.104,.173,A);
            const double Close=1.-FMath::SmoothStep(.284,.331,A);
            const double IceLine=FMath::Lerp(U>.25?835.:740.,2425.,Open*Close);
            Aim=FMath::Lerp(Aim,IceLine,Reach);
            if(U>.113&&U<.234)Target=FMath::Min(Target,2220.);
            else if(U>.234)Target=FMath::Min(Target,2560.);
        }
    }
    for(int32 Index=0;Index<(Track.Polar?0:Track.River?2:1);++Index)
    {
        const auto Fork=CRTrackFork::Path(Track.River,Index,L);
        const double Station=Wrap(D,L)-Fork.Start;
        const double LeadIn=CRTrackFork::Lead(Track.River,Fork.Sign);
        const double RunOut=CRTrackFork::Tail(Track.River,Fork.Sign);
        if(Station< -10300.-LeadIn||Station>Fork.Span+RunOut)continue;
        bool Take=(E.Slot+2*E.Completed+Index)%6==0;
#if !UE_BUILD_SHIPPING
        if(E.Slot==Human&&ForkCheck)Take=!bMainCheck&&ForkCheck==Index+1;
#endif
        const double Position=E.Right*Fork.Sign;
        if(Station>3280.)Take=Position>1210.;
        if(Station>Fork.Span-6150.)Take=Position>880.;
        if(!Take||(Station>1230.&&Position<450.))continue;
        const double Ahead=Station+Look;
        const double Line=FMath::Lerp(740.,1840.,FMath::SmoothStep(-LeadIn-1240.,5050.,Ahead));
        const double Exit=FMath::SmoothStep(-RunOut,6020.,Fork.Span-Ahead);
        const double Route=FMath::Lerp(564.,Line,Exit)+(Track.River?CRTrackFork::Separation(Ahead,Fork.Span):0.);
        Aim=FMath::Lerp(Aim,Fork.Sign*Route,FMath::SmoothStep(-10300.-LeadIn,-2200.-LeadIn,Ahead));
        OnFork=true;
        if(Station> -3100.&&Station<8200.)Target=FMath::Min(Target,Track.River?3520.:2830.);
        if(!Track.River&&Station>Fork.Span-4800.)Target=FMath::Min(Target,2710.);
        if(Track.River&&Station>8000.)
        {
            // Judge the actual viaduct rather than braking for the bend below.
            const auto AxisOfSpur=[&](double S)
            {
                const auto P=[&](double T){return Track.Point(Fork.Start+T,Fork.Sign*(1840.+CRTrackFork::Separation(T,Fork.Span)));};
                return (P(S+480.)-P(S-480.)).GetSafeNormal2D();
            };
            double Limit=VMax*Skill;
            for(double AheadCM:{0.,1400.,2850.,4800.})
            {
                const double S=Station+AheadCM;
                const double Bend=(AxisOfSpur(S+500.)-AxisOfSpur(S-500.)).Size2D()*.001;
                if(Bend>.00001)Limit=FMath::Min(Limit,FMath::Sqrt(Grip/Bend+2.*Brake*FMath::Max(0.,AheadCM-450.))*Skill);
            }
            // The projected main-road station advances faster than the car
            // on the inside of a bend. Brake for the physical deck radius.
            const double ArcSpeed=FMath::Lerp(3100.,2820.,FMath::SmoothStep(9400.,13600.,Station));
            if(!LeadRacer&&Station<Fork.Span-6250.)Target=FMath::Min(Limit,ArcSpeed);
            else Target=FMath::Min(Target,Limit);
        }
        break;
    }
    const FVector Goal=Track.Point(D+Look,Aim);
    const FVector Local=V->GetActorQuat().UnrotateVector(Goal-V->GetActorLocation());
    const double H=FMath::Atan2(Local.Y,Local.X);
    const double Curvature=2.*FMath::Sin(H)/FMath::Max(440.,Local.Size2D());
    const double MaxCurvature=FMath::Min(.00165,(Grip*1.27)/FMath::Max(1.,Speed*Speed));
    const double ResidualYaw=V->Collision->GetPhysicsAngularVelocityInRadians().Z-Speed*Curvature;
    double Request=Curvature/MaxCurvature-.077*FMath::Clamp(ResidualYaw,-2.,2.);
    Request*=1.24-.24*FMath::Min(FMath::Abs(Request),1.);
    if(FMath::Abs(H)>1.15)Request=H>0?1.:-1.;
    if(Facing<.72)Target=FMath::Min(Target,795.);
    if(!OnFork&&FMath::Abs(E.Right)>758.)Target=FMath::Min(Target,1480.);
    // A hit can also leave a correctly aligned car sliding backwards.
    // Opposite throttle brakes it; a speed magnitude would demand reverse.
    const double Error=Target-(Longitudinal<0.?Longitudinal:Speed);
    const float Gas=Error>0.?float(FMath::Clamp(.2+Error/410.,.2,1.)):
                    Error< -95.?float(FMath::Clamp((Error+95.)/560.,-1.,0.)):0.f;
    V->bHandbrake=false;
    V->SetDriveInput(Gas,float(FMath::Clamp(Request,-1.,1.)));
}
