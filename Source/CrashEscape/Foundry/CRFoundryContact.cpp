#include "CRFoundryContact.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

namespace CRFoundryContact
{
ESignal State(const CRFoundryRules::FTrap& Trap,float Clock,double Q)
{
    const double Fraction=FMath::Frac(FMath::Max(0.f,Clock)/Trap.Period);
    const double Threshold=Trap.Mechanism==0?.33:Trap.Mechanism==1?.13:.02;
    if(Q>=Threshold)return ESignal::Stop;
    // A warning precedes extension. During retraction the lamp stays red
    // until the machine is clear, then changes straight to green.
    if(Fraction<.47&&(.34-Fraction)*Trap.Period<=WarningSeconds)return ESignal::Warning;
    return ESignal::Pass;
}

namespace
{
    struct FInterval
    {
        double First=0.,Last=1.;
        // Clip the frame to times at which the signed clearance is >= 0.
        bool Clip(double A,double B)
        {
            if(A<0.)
            {
                if(B<0.)return false;
                First=FMath::Max(First,A/(A-B));
            }
            else if(B<0.)Last=FMath::Min(Last,A/(A-B));
            return First<=Last;
        }
    };

    bool Intersect(const CRFoundryRules::FTrap& Trap,double Scale,const FVector& A,
        const FVector& B,const FVector& H,double QA,double QB,double& OutStroke)
    {
        const int32 Type=Trap.Mechanism;
        const double X=H.X+(Type==0?147.:Type==1?79.:121.);
        FInterval Window;
        if(!Window.Clip(X+A.X,X+B.X)||!Window.Clip(X-A.X,X-B.X))return false;
        const double YA=A.Y*Trap.Direction,YB=B.Y*Trap.Direction;
        if(Type==1)
        {
            if(!Window.Clip(QA-.13,QB-.13)||
               !Window.Clip(54.+H.Y-YA,54.+H.Y-YB)||
               !Window.Clip(YA+1150.+H.Y,YB+1150.+H.Y)||
               !Window.Clip(QA*520.+H.Z-A.Z,QB*520.+H.Z-B.Z)||
               !Window.Clip(A.Z+H.Z,B.Z+H.Z))return false;
        }
        else
        {
            const double Za=Type==0?(1.-QA)*PressLift:7.;
            const double Zb=Type==0?(1.-QB)*PressLift:7.;
            const double Height=Type==0?295.:273.;
            const double LeftA=Type==0?-962.:-950.-(1.-QA)*ArmRetraction;
            const double LeftB=Type==0?-962.:-950.-(1.-QB)*ArmRetraction;
            if(!Window.Clip(Edge(Type,QA,Scale)+H.Y-YA,Edge(Type,QB,Scale)+H.Y-YB)||
               !Window.Clip(YA+H.Y-LeftA*Scale,YB+H.Y-LeftB*Scale)||
               !Window.Clip(A.Z+H.Z-Za,B.Z+H.Z-Zb)||
               !Window.Clip(Za+Height+H.Z-A.Z,Zb+Height+H.Z-B.Z))return false;
        }
        OutStroke=FMath::Lerp(QA,QB,Window.First);
        return true;
    }
}

bool Sweep(int32 Site,bool River,bool Polar,float Clock,float Dt,
    const FVector& From,const FVector& To,const FVector& Half,double& OutStroke)
{
    using namespace CRFoundryRules;
    if(Site<0||Site>=TrapCount)return false;
    const auto& Trap=Hazard(Site,River,Polar);
    const double Scale=WidthScale(River);
    const float Begin=FMath::Max(0.f,Clock-Dt);
    FVector Start=From;
    double Q=Opening(Site,Begin,River);
    // Opening is piecewise linear. Do not extrapolate motion into a hold
    // or miss the peak when a long frame straddles a change of direction.
    const float Period=Trap.Period;
    const int32 First=FMath::FloorToInt(Begin/Period);
    const int32 Last=FMath::FloorToInt(Clock/Period);
    for(int32 Cycle=First;Cycle<=Last;++Cycle)
    {
        for(float Break:{.34f,.47f,.86f,1.f})
        {
            const float At=(Cycle+Break)*Period;
            if(At<=Begin||At>=Clock)continue;
            const FVector End=FMath::Lerp(From,To,double(At-Begin)/(Clock-Begin));
            const double Stroke=Opening(Site,At,River);
            if(Intersect(Trap,Scale,Start,End,Half,Q,Stroke,OutStroke))return true;
            Start=End;Q=Stroke;
        }
    }
    return Intersect(Trap,Scale,Start,To,Half,Q,Opening(Site,Clock,River),OutStroke);
}
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFoundryContactTest,"CrashEscape.Foundry.Contact",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFoundryContactTest::RunTest(const FString& Parameters)
{
    using namespace CRFoundryRules;
    using namespace CRFoundryContact;
    const FVector Half(205.,112.,70.);
    double Q=0.;
    for(int32 Map=0;Map<3;++Map)
    {
        const bool River=Map==1,Polar=Map==2;
        for(int32 I=0;I<TrapCount;++I)
        {
            const auto& T=Hazard(I,River,Polar);
            const float Peak=T.Period*.62f;
            const auto Light=[&](float Clock){return State(T,Clock,Opening(I,Clock,River));};
            TestTrue(TEXT("Starts clear"),Light(.02f)==ESignal::Pass);
            TestTrue(TEXT("Advance signal before moving"),Light(.34f*T.Period-.8f)==ESignal::Warning);
            TestTrue(TEXT("Full extension blocks the indicated side"),Light(Peak)==ESignal::Stop);
            TestTrue(TEXT("Clear after retraction"),Light(T.Period+.01f)==ESignal::Pass);
            const auto Point=[&](double X,double Gap,double Z=92.){return FVector(X,Gap*T.Direction,Z);};
            const auto Touch=[&](FVector A,FVector B,float Clock)
            {
                return CRFoundryContact::Sweep(I,River,Polar,Clock,.16f,A,B,Half,Q);
            };
            // A 160 ms hitch at 180 km/h. Neither endpoint touches the machine.
            TestTrue(TEXT("Fast traversal"),Touch(Point(-400,-440),Point(400,-440),Peak));
            TestTrue(TEXT("Reverse traversal"),Touch(Point(400,-440),Point(-400,-440),Peak));
            TestFalse(TEXT("Bypass"),Touch(Point(-400,610),Point(400,610),Peak));
            TestFalse(TEXT("Before deployment"),Touch(Point(-400,-440),Point(400,-440),.28f*T.Period));
            TestFalse(TEXT("Flying over machine"),Touch(Point(-400,-440,1150),Point(400,-440,1150),Peak));
            TestTrue(TEXT("Front clips corner before vehicle escapes"),Touch(Point(-400,-5),Point(400,405),Peak));
            TestFalse(TEXT("Lane change after passing"),Touch(Point(300,420),Point(800,-5),Peak));
            TestFalse(TEXT("Not in machine when it arrives"),Touch(Point(350,-480),Point(1050,-480),.41f*T.Period));
        }
    }
    // A pressure jet falls below the threshold before the frame ends. Use
    // the stroke at actual entry, never force a zero-strength contact.
    const float Clock=Traps[1].Period-.035f;
    TestTrue(TEXT("Crossing a fading plume"),CRFoundryContact::Sweep(1,false,false,Clock,.16f,
        FVector(-370,500,94),FVector(430,500,94),Half,Q)&&Q>=.13);
    TestFalse(TEXT("Expired plume"),CRFoundryContact::Sweep(1,false,false,Clock,.02f,
        FVector(-30,500,94),FVector(30,500,94),Half,Q));
    TestFalse(TEXT("Bypass branch is separate"),CRFoundryContact::Sweep(3,true,false,3.f,.16f,
        FVector(-400,-1760,90),FVector(400,-1760,90),Half,Q));
    return true;
}
#endif
