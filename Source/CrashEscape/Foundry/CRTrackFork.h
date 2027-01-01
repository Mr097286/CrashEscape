#pragma once
struct FCRTrack;
class AActor;
class UMaterialInterface;
namespace CRTrackFork
{
    struct FPath { double Start, Span, Sign; };
    inline FPath Path(bool River,int Index,double Length)
    {
        if(!River)return {.41*Length,.13*Length,1.};
        if(Index==1)return {.69*Length,.12*Length,-1.};
        return {.19*Length,.13*Length,1.};
    }
    // Approach aprons extend beyond the timed path; keep jump and pad
    // distances relative to the original anchor, including in replay data.
    constexpr double PortIn=54./480.,PortOut=158./480.;
    inline double Lead(bool River,double Sign){return !River?3150.:(Sign>0.?3700.:4050.);}
    inline double Tail(bool River,double Sign){return !River?0.:(Sign>0.?2550.:2950.);}
    inline double Opening(bool Polar,bool River,double T,double Length)
    {
        if(Polar)return T>=PortIn&&T<PortOut?1.:0.;
        const FPath F=Path(River,T>.5?1:0,Length);
        const double S=T*Length-F.Start;
        return S>=-Lead(River,F.Sign)&&S<F.Span+Tail(River,F.Sign)?F.Sign:0.;
    }
    inline double IceWidth(double T)
    {
        return 2454.*FMath::SmoothStep(PortIn,.164,T)*(1.-FMath::SmoothStep(.287,PortOut,T));
    }
    // A wide, unpainted strip of the three-lane asphalt. Metre-scale detail
    // still uses world coordinates. Clip UVs before baked curbs or dashes.
    inline double Bare(double CM){return .391+.214*(CM/2454.);}
    // Gap between the two guardrails, measured normal to the main road.
    // The deck starts level, then leaves the gorge on its own piers.
    inline double Separation(double S,double Span)
    {
        const double Half=Span*.5;
        const double X=S<Half?(S-5000.)/(Half-5000.):(Span-S-6100.)/(Half-6100.);
        return 1575.*(1.-FMath::Cos(UE_DOUBLE_PI*FMath::Clamp(X,0.,1.)));
    }
    constexpr double PadStart=9850.,PadEnd=12250.;
    inline bool OnBoostPad(double Station,double Offset,double Span)
    {
        return Station>=PadStart&&Station<=PadEnd&&FMath::Abs(Offset-Separation(Station,Span)-1835.)<=520.;
    }
    void Build(const FCRTrack& Track,AActor* Owner,UMaterialInterface* Asphalt);
}