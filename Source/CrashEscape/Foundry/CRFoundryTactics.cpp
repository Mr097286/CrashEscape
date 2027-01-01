#include "CRFoundryRace.h"
#include "../CRGame.h"
#include "Components/BoxComponent.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

namespace CRRacingLine
{
    enum EIntent {Cruise,Supply,Protect,Intercept,AvoidFuse,Bypass,Slipstream,Plate,Pass};
    struct FTraffic { double Gap,Y,Closing,SideSpeed; int Slot; };
    // Sweep the lane change over predicted traffic instead of just querying
    // an empty patch of asphalt at the instant a manoeuvre starts.
    bool Room(TConstArrayView<FTraffic> Pack,double From,double To,int Ignore=INDEX_NONE)
    {
        const double Duration=FMath::Clamp(FMath::Abs(To-From)/530.,.32,1.22);
        for(const auto& O:Pack)
        {
            if(O.Slot==Ignore)continue;
            for(int I=1;I<=5;++I)
            {
                const double T=Duration*I/5.;
                const double Offset=O.Y+T*FMath::Clamp(O.SideSpeed,-240.,240.);
                const double Want=FMath::Lerp(From,To,I*.2);
                if(FMath::Abs(O.Gap-O.Closing*T)>643.)continue;
                if(FMath::Abs(Offset-Want)<336.&&FMath::Abs(Offset-Want)<FMath::Abs(Offset-From)+1.)return false;
            }
        }
        return true;
    }
}

void ACRFoundryRace::Tactics(FEntry& E,double Speed,double& Lane,bool Danger,bool Launch)
{
    using namespace CRFoundryRules;
    using namespace CRRacingLine;
    auto* V=E.Car.Get();
    if(!V||E.bBranch||E.OffRoute>0||V->GroundedWheels<2||Speed<600.){E.Plan=Cruise;return;}
    const double L=Track.Length(),At=Wrap(E.Distance,L);
    const double Pace=FMath::Max(Speed,900.);
    const double U=At/L;
    const bool Snow=Track.Polar&&U>.44&&U<.511&&(Avalanche.ArmTime>=0||Avalanche.ReleaseTime>=0);
    if(Snow){Lane=666.;E.Plan=Cruise;return;}
    if(Danger||Launch){E.Plan=Cruise;return;}
    if(E.Plan==Supply&&(E.PlanRow<0||!Pickups.Open(E.PlanRow,FMath::RoundToInt(E.PlanLane/500.)+1,Elapsed)
        ||E.LastOrb>=Rows*E.Completed+E.PlanRow))E.DecideAt=0.f;
    if(Elapsed<E.DecideAt)
    {
        if(E.Plan!=Cruise)Lane=E.PlanLane;
        return;
    }
    const double Bold=((E.Slot*7+E.Kind*3)%11)*.1;
    E.DecideAt=Elapsed+.15f+.014f*((E.Slot*3+E.Kind)%9);
    const auto Frame=Track.Rotation(At).Quaternion();
    const auto Forward=Frame.GetAxisX(),Right=Frame.GetAxisY();
    TArray<FTraffic,TInlineAllocator<16>> Pack;
    for(const auto& O:Field)
    {
        if(&O==&E||O.FinishPlace||O.RestoreAt>0||O.WaterUntil>0||O.bBranch||!O.Car.IsValid())continue;
        const double Gap=Shortest(O.Distance-E.Distance,L);
        if(FMath::Abs(Gap)>6100.)continue;
        const auto Velocity=O.Car->GetVelocity();
        Pack.Add({Gap,O.Right,Speed-Velocity.Dot(Forward),Velocity.Dot(Right),O.Slot});
    }
    auto Aim=[&](int Intent,double Y,float Seconds,int Row=-1)
    {
        if(E.Plan!=Intent){
            if(Intent==Supply)++E.Chases;
            if(Intent==Protect)++E.Defends;
            if(Intent==Pass)++E.Passes;
        }
        E.Plan=Intent;E.PlanLane=Lane=FMath::Clamp(Y,-691.,691.);
        E.PlanRow=Row;E.HoldUntil=Elapsed+Seconds;
    };
    double Nearest=MAX_dbl;const FTraffic* Mark=nullptr;
    for(const auto& O:Pack)
    {
        if(O.Slot==FuseSlot&&FMath::Abs(O.Gap)<2100.)
        {
            const double Safe=O.Y<0.?594.:-594.;
            if(Room(Pack,E.Right,Safe,O.Slot)){Aim(AvoidFuse,Safe,.35f);return;}
        }
        const double Cost=FMath::Abs(O.Gap)+FMath::Abs(E.Right-O.Y)*1.3;
        if(FuseSlot==E.Slot&&Cost<Nearest&&O.Gap> -780.&&O.Gap<FuseLeft*Pace)
        {Nearest=Cost;Mark=&O;}
    }
    if(Mark)
    {
        if(Mark->Gap>1070.)Activate(E,BoostID);
        Aim(Intercept,Mark->Y+Mark->SideSpeed*.26,.16f);return;
    }
    for(int I=0;I<2;++I)
    {
        const double Ahead=BlinkAt(I,Track.River,Track.Polar)*L-At;
        const double Side=I?460.:-460.;
        if(Ahead>0.&&Ahead<Pace*1.65&&E.LastBlink<2*E.Completed+I&&V->ShieldUntil<V->Driver->Time())
        {
            if(FMath::Abs(Side-E.Right)<320.&&Ahead<1100.)Activate(E,ShieldID);
            const double Safe=FMath::Abs(Side-Lane)>282.?Lane:0.;
            if(Room(Pack,E.Right,Safe)){Aim(Bypass,Safe,.22f);return;}
        }
    }
    if(E.Plan==Pass&&E.HoldUntil>Elapsed&&Room(Pack,E.Right,E.PlanLane))
    {Lane=E.PlanLane;return;}
    const double Turn=(Track.Rotation(At+Pace*1.08).Vector()|Right);
    const bool Straight=FMath::Abs(Turn)<.135;
    const FTraffic *Ahead=nullptr,*Behind=nullptr;
    for(const auto& O:Pack)
    {
        if(O.Gap>0&&O.Gap<3610.&&(!Ahead||O.Gap<Ahead->Gap))Ahead=&O;
        if(O.Gap<0&&O.Gap> -2940.&&(!Behind||O.Gap>Behind->Gap))Behind=&O;
    }
    if(Ahead&&Ahead->Closing>65.&&Ahead->Gap<1330.+.85*Ahead->Closing)
    {
        const double First=Straight?(Ahead->Y>0.?-1.:1.):(Turn>0?1.:-1.);
        for(double Sign:{First,-First})
        {
            const double Y=Ahead->Y+Sign*465.;
            if(FMath::Abs(Y)>690.||!Room(Pack,E.Right,Y,Ahead->Slot))continue;
            if(Straight&&FMath::Abs(E.Right-Ahead->Y)>350.)Activate(E,BoostID);
            Aim(Pass,Y,.64f);return;
        }
    }
    if(Behind&&Behind->Gap< -880.&&Behind->Closing< -55.&&Behind->Gap/Behind->Closing<3.6+Bold)
    {
        // Cover the inside early. Never swing into a car already alongside.
        const double Guard=Straight?Behind->Y*.70:FMath::Sign(Turn)*402.;
        if(Room(Pack,E.Right,Guard))
        {
            if(Straight&&Speed>1850.)Activate(E,BoostID);
            Aim(Protect,Guard,.32f);return;
        }
    }
    const bool FreeSlot=E.Bag.Items[0]<0||E.Bag.Items[1]<0;
    if(FreeSlot||!E.Bag.Has(HookID))
    {
        for(int I=0;I<Rows;I++)
        {
            const double Gap=SupplyAt(I,Track.River,Track.Polar)*L-At;
            if(Gap<0.||Gap>Pace*2.15||E.LastOrb>=Rows*E.Completed+I)continue;
            double Best=MAX_dbl,BestY=0.;
            for(int J=0;J<3;++J)
            {
                if(!E.Bag.CanCollect(I,J))continue;
                const double Y=(J-1)*500.;
                if(!Pickups.Open(I,J,Elapsed+float(Gap/Pace))||!Room(Pack,E.Right,Y))continue;
                const double Switch=FMath::Abs(E.Right-Y);
                if(Switch>180.+410.*Gap/Pace)continue;
                double Cost=Switch+.24*FMath::Abs(Y-Lane);
                if(Service(I,J)){
                    if(E.Bag.Has(RepairID)||V->Health>=V->MaxHealth()*.97f)continue;
                    if(V->MissingMechanicalWheels()>0||V->Health<V->MaxHealth()*.68f)Cost-=325.;
                }
                for(const auto& O:Pack)if(O.Gap>0.&&O.Gap<Gap&&FMath::Abs(O.Y-Y)<256.&&O.Closing*Gap/Pace<O.Gap)
                    Cost+=740.-Bold*245.;
                if(Cost<Best){Best=Cost;BestY=Y;}
            }
            if(Best<920.){Aim(Supply,BestY,.2f,I);return;}
        }
    }
    if(Track.Polar&&U>.384&&U<.419&&Avalanche.ReadyAt<=Elapsed&&Behind&&Bold>.44&&Room(Pack,E.Right,-680.))
    {Aim(Plate,-680.,.28f);return;}
    if(Ahead&&Straight&&Ahead->Gap>1360.&&Ahead->Closing<320.&&Room(Pack,E.Right,Ahead->Y))
    {Aim(Slipstream,Ahead->Y,.25f);return;}
    if(!Straight)
    {
        const double Apex=FMath::Clamp(Turn*895.,-448.,448.);
        if(Room(Pack,E.Right,Apex))Lane=FMath::Lerp(Lane,Apex,.38+Bold*.19);
    }
    E.Plan=Cruise;
}

void ACRFoundryRace::LogField()
{
#if !UE_BUILD_SHIPPING
    if(bTestDriver)for(const auto& E:Field)
        UE_LOG(LogTemp,Display,TEXT("CR_TACTICS slot=%d laps=%d collected=%d used=%d contest=%d defend=%d pass=%d car=%d d=%.1f"),
            E.Slot,E.Completed,E.PickupCount,E.Spent,E.Chases,E.Defends,E.Passes,E.Kind,E.Distance*.01);
#endif
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRSharedRacingTest,"CrashEscape.Foundry.Rivals",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRSharedRacingTest::RunTest(const FString&)
{
    using namespace CRFoundryRules;
    using namespace CRRacingLine;
    FInventory A,B,C;FRandomStream Random(183);FPickupGrid Orbs;
    TestTrue(TEXT("Full inventory leaves pickup in the world"),Orbs.Claim(1,1,1.f,A,Random)<0&&Orbs.Open(1,1,1.f));
    A.Take(BoostID);B.Take(ShieldID);C.Take(BoostID);
    TestTrue(TEXT("First claimant receives a power"),Orbs.Claim(1,1,1.f,A,Random)>=0);
    TestTrue(TEXT("Second claimant cannot duplicate the first power"),Orbs.Claim(1,1,1.01f,B,Random)<0);
    TestTrue(TEXT("Neighbouring lane remains free"),Orbs.Claim(1,0,1.01f,C,Random)>=0);
    TestTrue(TEXT("Refill returns after cooldown"),Orbs.Claim(1,1,1.f+FPickupGrid::Respawn,B,Random)>=0);
    TArray<FTraffic> Pack={{-1060.,480.,-910.,0.,1}};
    TestFalse(TEXT("Leave space for an overtaking rival"),Room(Pack,0.,500.));
    TestTrue(TEXT("Other lane is clear"),Room(Pack,0.,-500.));
    return true;
}
#endif