#pragma once
#include <cmath>
#include <cstdint>

// Mono four-stroke exhaust model. Portable so an offline listening test uses
// the exact same pressure pulses, filters, gain staging and control packets.
namespace CREngineDSP
{
constexpr int Rate=48000;
struct FProfile
{
    int Kind; // ECRVehicleKind save ID
    const char* Name;
    int Cylinders;
    float Idle,Limit;                // acoustic RPM range
    float Body,Pipe,Intake;          // resonances in Hz
    float Split,Uneven;              // bank contrast, alternate firing interval
    float Bark,Clatter,Boost,RunOff; // exhaust, valve gear, intake rush, lift-off
    float Trim;
};

inline constexpr FProfile Profiles[]={
    // ID/name             cyl   rpm        block  pipe   air   banks  odd   bark metal air  lift   trim
    {12,"Armored",           6, 660,4070,   78,  238,  990,  .28f,.16f,.67f,.90f,.44f,.14f,1.03f},
    {11,"Klin",              3,1140,8630,  154,  580, 1880,  .16f,.06f,1.27f,.49f,.00f,.53f,1.07f},
    {13,"Muscle",            8, 705,5650,   93,  299, 1120,  .58f,.08f,1.00f,.28f,.00f,.71f, .98f},
    {16,"Hornet",            6, 815,6940,  123,  429, 1720,  .34f,.13f,1.09f,.35f,.31f,.58f,1.03f},
    { 1,"Rocket",            5, 720,4630,   87,  266,  875,  .30f,.02f,.72f,.73f,.79f,.18f,1.04f},
    {14,"Barracuda",         8, 880,7720,  141,  544, 1880,  .13f,.01f,1.16f,.37f,.00f,.61f,1.06f},
    {15,"Vector",            4, 975,8360,  161,  682, 2210,  .10f,.02f,1.05f,.28f,.72f,.54f,1.06f},
    {17,"Ricochet",          4, 910,7440,  112,  386, 1420,  .45f,.23f,.93f,.29f,.95f,.50f,1.06f},
    {18,"Klyk",              5, 875,7160,  139,  516, 1580,  .39f,.00f,1.18f,.48f,.18f,.77f,1.04f},
    {19,"Bizon",             8, 612,3880,   71,  196,  785,  .42f,.11f,.62f,.85f,.55f,.11f,1.03f},
    {20,"Kometa",            4,1040,8730,  171,  738, 2560,  .07f,.01f,1.32f,.34f,.00f,.80f,1.10f},
    {21,"Virazh",            6, 920,8030,  158,  617, 2050,  .08f,.03f,1.04f,.25f,.53f,.43f,1.10f},
    {22,"Forsazh",           5, 948,7780,  128,  471, 2060,  .24f,.00f,.88f,.30f,1.00f,.92f,1.09f},
    {23,"Tesak",             6, 704,5150,   85,  331, 1320,  .39f,.19f,.99f,.72f,.00f,.21f,1.00f},
    {24,"Poloz",             4, 755,4930,   94,  279, 1080,  .19f,.06f,.76f,.91f,.64f,.16f,1.05f},
    {25,"Baklan",            6, 785,5870,  104,  353, 1250,  .15f,.03f,.77f,.56f,.29f,.25f,1.05f},
    {26,"Onyx",              8, 662,5980,   82,  258, 1040,  .74f,.17f,1.18f,.37f,.23f,.85f, .93f},
    {27,"Muscle43",          8, 985,7360,  121,  465, 1670,  .48f,.07f,1.33f,.54f,.00f,.95f, .98f},
    {28,"Mirage",            6, 942,8180,  145,  570, 2330,  .21f,.09f,.84f,.22f,.82f,.35f,1.07f}
};
inline const FProfile* Find(int Kind)
{
    for(const auto& P:Profiles)if(P.Kind==Kind)return &P;
    return nullptr;
}

inline float Unit(float V){return V>0.f?(V<1.f?V:1.f):0.f;}
inline std::uint32_t Demand(float RPM,float Throttle,bool Shifting,bool Damaged)
{
    const unsigned R=unsigned(Unit(RPM/6500.f)*6500.f+.5f);
    const unsigned T=unsigned(Unit(Throttle)*1023.f+.5f);
    return R|(T<<13)|(unsigned(Shifting)<<23)|(unsigned(Damaged)<<24);
}

struct FBand
{
    float B=0.f,A1=0.f,A2=0.f,In=0.f,Older=0.f,Out=0.f,Last=0.f;
    void Tune(float Hz,float Q)
    {
        const float W=6.283185307f*Hz/Rate;
        const float Width=std::sin(W)/(2.f*Q);
        B=Width/(1.f+Width);A1=2.f*std::cos(W)/(1.f+Width);A2=(Width-1.f)/(1.f+Width);
    }
    float Tick(float X)
    {
        const float Y=B*(X-Older)+A1*Out+A2*Last;
        Older=In;In=X;Last=Out;Out=Y;return Y;
    }
};

// One instance per car, advanced only by the render thread. No per-sample
// transcendentals, heap allocations, UObject access or game-thread random.
struct FVoice
{
    const FProfile* Spec=nullptr;
    FBand Block,Tail,Air,Grit,Collector;
    std::uint32_t Seed=1;
    int Firing=0;
    float Phase=1.f,Gap=1.f,Rev=0.f,Gas=0.f,Spool=0.f,Release=0.f;
    float Pressure=0.f,Snap=0.f,Wind=0.f,Turbulence=0.f,DC=0.f,Fade=0.f;
    float Trapped=0.f,Clutch=1.f,CollectorPressure=0.f,Afterburn=0.f;
    float Exhaust=0.f,Outlet=0.f,IntakeRate=0.f,Expansion=0.f;
    bool WasLoaded=false;

    void Init(const FProfile& P,unsigned Instance)
    {
        Spec=&P;
        Seed=0xa69b347du^(unsigned(P.Kind+1)*7919u+Instance*1337u);
        if(!Seed)Seed=1;
        Block.Tune(P.Body,1.68f);Tail.Tune(P.Pipe,1.33f);
        Air.Tune(P.Intake,1.18f);Grit.Tune(P.Intake*2.35f,.98f);
        // A broad collector resonance sits below the sharper pipe response.
        // Big, low-speed engines take longer to fill and clear the manifold.
        Collector.Tune(.45f*P.Pipe+.52f*P.Body,.88f);
        const float Quick=Unit((P.Limit-3600.f)/5400.f);
        IntakeRate=.00040f+.00036f*Quick;
        Expansion=.999927f-.000036f*Quick;
    }
    float Noise()
    {
        Seed^=Seed<<13;Seed^=Seed>>17;Seed^=Seed<<5;
        return float(Seed>>8)*(1.f/8388608.f)-1.f;
    }
    void Render(std::int16_t* Samples,int Count,std::uint32_t Packet)
    {
        const auto& P=*Spec;
        const float Target=Unit((float(Packet&8191u)-850.f)/5650.f);
        const bool Shift=(Packet&(1u<<23))!=0,Fault=(Packet&(1u<<24))!=0;
        const float Pedal=float((Packet>>13)&1023u)/1023.f;
        const float Load=Shift?.035f:Pedal;
        // A gearbox torque cut isn't a pedal lift. Don't vent charge on an
        // upshift or after tapping the accelerator with the engine at idle.
        if(WasLoaded&&Pedal<.22f)
        {
            if(!Shift&&Gas>.30f)Trapped=Unit((Rev-.09f)*1.13f)*Unit(Spool*1.25f+Gas*.50f);
            WasLoaded=false;
        }
        if(!Shift&&Pedal>.56f)WasLoaded=true;
        const float Scale=float(P.Cylinders)/(120.f*Rate);
        const float Torque=Shift?.65f:1.f;
        const float Vent=Load>.35f?.99912f:Expansion;
        for(int I=0;I<Count;++I)
        {
            Rev+=(Target-Rev)*.00115f;
            Gas+=(Load-Gas)*(Load>Gas?IntakeRate:.00082f);
            Spool+=(Gas*Rev-Spool)*.00019f;
            Clutch+=(Torque-Clutch)*.00115f;
            Trapped*=Vent;
            Release+=(Trapped-Release)*.00092f;
            Fade+=(1.f-Fade)*.0014f;
            const float Airflow=Noise();
            Wind+=.33f*(Airflow-Wind);
            Turbulence+=.039f*(Wind-Turbulence);
            Phase+=(P.Idle+Rev*(P.Limit-P.Idle))*Scale;
            if(Phase>=Gap)
            {
                Phase-=Gap;
                Firing=(Firing+1)%P.Cylinders;
                // Unequal runners, cross-plane exhaust banks and combustion
                // variation stop the pressure train becoming a fixed buzz.
                const bool Bank=P.Cylinders==8?((0x69>>Firing)&1)!=0:(Firing%2)!=0;
                const float Variation=Noise();
                Gap=1.f+((Firing%2)?P.Uneven:-P.Uneven)+Variation*(.007f+.041f*(1.f-Rev)*(1.f-Gas));
                float Fire=(1.f+(Bank?1.f:-1.f)*P.Split)*(1.f+.112f*Variation);
                if(Fault&&Variation<-.54f)Fire*=.12f;
                // Residual gas burns in the collector, away from the fast
                // valve attack. Alternating banks feed it unevenly.
                const float Crack=Release*P.RunOff;
                if(Crack>.055f&&Variation<-.78f)Afterburn+=Crack*(.92f-.58f*Variation);
                CollectorPressure+=Fire*(Bank?1.f-.35f*P.Split:1.f+.35f*P.Split);
                Pressure+=Fire;Snap+=Fire;
            }
            Pressure*=.981f-.009f*Rev;Snap*=.832f;
            Afterburn*=.991f;
            CollectorPressure*=.987f-.007f*Rev;
            const float Pulse=(Pressure-Snap)*(1.f+Turbulence*(.76f+.59f*Gas));
            const float Chest=Block.Tick(Pulse);
            const float Bark=Tail.Tick(Pulse+.37f*Snap);
            const float Chamber=Collector.Tick((CollectorPressure-Pressure)+Afterburn);
            const float Breath=Wind*(.10f+Gas*.35f+P.Boost*(Spool*.70f+Release*2.1f));
            const float Throat=Air.Tick(Snap*(.65f+.80f*Gas)+Breath);
            const float Valves=Grit.Tick(Wind*(.10f+Snap)*P.Clatter+Snap*.28f);
            const float Body=(.66f+.18f*Gas)*Chest+P.Bark*(.38f+.39f*Gas)*Bark;
            const float Rumble=Chamber*(.27f+.44f*Gas+.63f*Release)+.16f*Afterburn;
            const float Roar=Body+Rumble+.17f*Pulse+(.11f+.27f*Gas+.14f*Rev+.25f*Release)*Throat+.21f*Valves;
            DC+=.0031f*(Roar-DC);
            // Rounded leading edges at idle and under lift. Open up the high
            // band under load without discontinuities at packet boundaries.
            const float Aperture=.21f+.16f*Gas+.10f*Rev;
            Exhaust+=Aperture*(Roar-DC-Exhaust);
            Outlet+=(Aperture+.08f)*(Exhaust-Outlet);
            const float X=Outlet*P.Trim*Fade*(.66f+.68f*Gas+.13f*Rev+.34f*Release)*Clutch;
            const float Output=X/(1.f+.98f*std::abs(X));
            Samples[I]=std::int16_t(Output*30720.f);
        }
    }
};
}
