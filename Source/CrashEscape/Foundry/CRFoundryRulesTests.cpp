#include "CRFoundryRules.h"
#include "CRFoundryRoad.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "CRFoundryBalance.h"
#include "../CRGame.h"
#include "../CRMovingFleetData.h"
#include "../CRDriveProfiles.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFoundryBalanceTest,"CrashEscape.Foundry.Handling",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFoundryBalanceTest::RunTest(const FString& Parameters)
{
    using namespace CRFoundryBalance;
    float Slowest=999, Fastest=0;
    for(const auto& Car:CRMovingFleet::ActiveModels)
    {
        const auto A=Tune(int32(Car.Kind));
        const auto& Profile=CRDriveProfiles::Get(Car.Kind);
        Slowest=FMath::Min(Slowest,A.Top); Fastest=FMath::Max(Fastest,A.Top);
        TestTrue(TEXT("Gear, steering and braking multipliers are in range"),A.Pull>.86f&&A.Pull<1.3f&&A.Rack>.8f&&A.Rack<1.15f&&A.Brake*Profile.Brake>2250.f&&A.Tyre>.9f&&A.Tyre<1.18f);
        for(const auto& Other:CRMovingFleet::ActiveModels){
            if(Car.Kind==Other.Kind)continue;
            const auto B=Tune(int32(Other.Kind));
            TestTrue(TEXT("Every model has a distinct chassis or drivetrain calibration"),A.Pull!=B.Pull||A.Rack!=B.Rack||A.Brake!=B.Brake||A.Tyre!=B.Tyre);
        }
    }
    TestTrue(TEXT("Balanced but distinct targets"),Fastest-Slowest>=7.f&&Fastest-Slowest<=12.f);
    TestTrue(TEXT("Even the slowest can pass at full draft"),Slowest*(1+DraftSpeed)>Fastest);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFoundryProgressTest,"CrashEscape.Foundry.Progress",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFoundryProgressTest::RunTest(const FString& Parameters)
{
    using namespace CRFoundryRules;
    const double L=CRFoundryRoad::Length();
    TestTrue(TEXT("Forward crossing at the seam"),FMath::IsNearlyEqual(Shortest(8.-(L-19.),L),27.));
    TestTrue(TEXT("Reverse across the seam"),FMath::IsNearlyEqual(Shortest((L-19.)-8.,L),-27.));
    TestFalse(TEXT("Reverse travel cannot advance a lap"),Crossed(5.,-1.,0.));
    TestFalse(TEXT("Sitting at a gate cannot advance a lap"),Crossed(0.,0.,0.));
    TestTrue(TEXT("Finish on the exact line counts"),Crossed(-.1,0.,0.));
    int32 Last=-1;
    for(int32 LapIndex=0;LapIndex<8;LapIndex++)
    {
        for(int32 I=0;I<Rows;I++)
        {
            const double M=L*(LapIndex+Supplies[I]);
            const int32 Serial=LapIndex*Rows+I;
            TestFalse(TEXT("Reverse does not consume an orb"),CrossOnce(M+1.,M-1.,M,Serial,Last));
            TestTrue(TEXT("Forward traversal once per lap"),CrossOnce(M-1.,M+1.,M,Serial,Last));
            TestFalse(TEXT("No duplicate after rolling back"),CrossOnce(M-2.,M+2.,M,Serial,Last));
        }
    }
    for(int32 I=0;I<TrapCount;I++)
    {
        const auto& T=Traps[I];
        TestFalse(TEXT("Hazards start inactive"),Blocks(I,Opening(I,0.f),0.));
        TestTrue(TEXT("Active hazard blocks central lane"),Blocks(I,Opening(I,T.Period*.6f),0.));
        TestFalse(TEXT("Bypass stays open"),Blocks(I,1.f,T.Direction*530.));
        TestTrue(TEXT("Periodic stroke"),FMath::IsNearlyEqual(Opening(I,T.Period*.4f),Opening(I,T.Period*1.4f),.0001f));
    }
    FPickupGrid Grid;FInventory Inventory;FRandomStream Rng(435);
    int32 RowMarker=-1;
    TestTrue(TEXT("A full bag does not consume a pickup row"),
        Grid.ClaimOnce(0,1,1,.5f,Inventory,Rng,RowMarker)<0&&RowMarker==-1&&Grid.Open(1,1,.5f));
    TestTrue(TEXT("A hook can still be collected on the same row with both slots full"),
        Grid.ClaimOnce(0,1,2,1.f,Inventory,Rng,RowMarker)==HookID&&Inventory.Has(HookID)&&RowMarker==1);
    FInventory Late;int32 LateMarker=-1;
    Late.Take(ShieldID);
    TestTrue(TEXT("The losing rival can switch lanes"),
        Grid.ClaimOnce(0,1,2,1.01f,Late,Rng,LateMarker)<0&&LateMarker==-1&&
        Grid.ClaimOnce(0,1,0,1.2f,Late,Rng,LateMarker)>=0&&LateMarker==1);
    TestTrue(TEXT("Backtracking after an award never duplicates a charge"),
        Grid.ClaimOnce(0,1,2,4.f,Late,Rng,LateMarker)<0&&!Late.HookCharge);
    TestTrue(TEXT("No stacking"),Grid.Claim(4,0,4.f,Inventory,Rng)<0&&Grid.Open(4,0,4.f));
    TestTrue(TEXT("No recharge without another pickup"),Inventory.Take(HookID)&&!Inventory.Take(HookID)&&!Inventory.Has(HookID));
    Inventory.Take(ShieldID);
    TestEqual(TEXT("Green cross grants service"),Grid.Claim(2,0,1.f,Inventory,Rng),RepairID);
    Inventory.Take(BoostID);
    TestTrue(TEXT("No duplicate charge"),Grid.Claim(5,2,2.f,Inventory,Rng)<0&&Grid.Open(5,2,2.f));
    TestTrue(TEXT("Service can be used once"),Inventory.Take(RepairID)&&!Inventory.Take(RepairID));
    TestEqual(TEXT("Winner"),Points(1),300);
    TestEqual(TEXT("Last finisher"),Points(Count),100);
    TestEqual(TEXT("No credit for DNF"),Points(0),0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFoundryRouteTest,"CrashEscape.Foundry.Route",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFoundryRouteTest::RunTest(const FString& Parameters)
{
    using namespace CRFoundryRules;
    const double L=CRFoundryRoad::Length();
    double SideError=0,StationError=0,MinSpacing=MAX_dbl;
    for(int32 I=0;I<2060*4;I++)
    {
        const double Distance=L*(double(I)/(2060*4));
        for(int32 Lane=-4;Lane<=4;Lane++)
        {
            const double Side=Lane*225.;
            double Out=0;
            const double S=CRFoundryRoad::Project(CRFoundryRoad::Point(Distance,Side,140.),Out);
            SideError=FMath::Max(SideError,FMath::Abs(Out-Side));
            StationError=FMath::Max(StationError,FMath::Abs(Shortest(S-Distance,L)));
        }
    }
    TestTrue(TEXT("Station projects within 30 cm across entire road"),StationError<30.);
    TestTrue(TEXT("Lane projects within 1 cm"),SideError<1.);
    for(int32 A=0;A<Count;A++)for(int32 B=A+1;B<Count;B++)
    {
        const auto P=CRFoundryRoad::Point(GridDistance(A),GridOffset(A));
        const auto Q=CRFoundryRoad::Point(GridDistance(B),GridOffset(B));
        MinSpacing=FMath::Min(MinSpacing,FVector::Dist2D(P,Q));
    }
    TestTrue(TEXT("Grid has room for wide vehicles"),MinSpacing>=340.);
    return true;
}
#endif