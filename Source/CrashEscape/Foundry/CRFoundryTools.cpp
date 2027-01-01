#include "CRFoundryRace.h"
#include "CRRaceBlink.h"
#include "CRRaceWeapons.h"
#include "../CRGame.h"
#include "../CRArenaFeatures.h"
#include "../CRPolishFX.h"
#include "../CRPassBomb.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
    // Sweep the visible core in the car's local frame. Clamp to the real
    // box in three axes so grazing its expanded AABB corners is a miss.
    bool IntersectOrb(FVector From,FVector To,FVector Half,double& Hit)
    {
        constexpr double R=CRFoundryOrbs::RadiusCM;
        const FVector Delta=To-From;
        double T=0.;
        for(int Iteration=0;Iteration<10;++Iteration)
        {
            const FVector P=From+Delta*T;
            const FVector Offset=P-P.ComponentMax(-Half).ComponentMin(Half);
            const double Gap=Offset.Size()-R;
            if(Gap<=.001){Hit=T;return true;}
            const double Closing=-Delta.Dot(Offset.GetSafeNormal());
            if(Closing<=0.)return false;
            T+=Gap/Closing;
            if(T>1.)return false;
        }
        return false;
    }
}
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPickupContact,"CrashEscape.Foundry.OrbContact",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPickupContact::RunTest(const FString&)
{
    double T=0.;
    const FVector Half(220,108,76);
    TestTrue(TEXT("Swept contact across a dropped frame"),IntersectOrb({510,0,45},{-480,0,45},Half,T)&&T>0.&&T<.5);
    TestFalse(TEXT("One centimetre lateral miss"),IntersectOrb({510,205,45},{-480,205,45},Half,T));
    TestFalse(TEXT("Roof clears the sphere"),IntersectOrb({510,0,-174},{-480,0,-174},Half,T));
    TestFalse(TEXT("Miss outside rounded corner"),IntersectOrb({510,200,163},{-480,200,163},Half,T));
    TestTrue(TEXT("Real wing clip"),IntersectOrb({510,196,45},{-480,196,45},Half,T));
    return true;
}
#endif

int32 ACRFoundryRace::Held(int32 Slot) const
{
    return bReady&&Slot>=0&&Slot<2?Field[CRFoundryRules::Human].Bag.Items[Slot]:INDEX_NONE;
}
bool ACRFoundryRace::Collect(FEntry& E,double Before,double Side)
{
    using namespace CRFoundryRules;
    const bool Local=E.Slot==Human;
    ACRVehicle* V=E.Car.Get();
    const double L=Track.Length(),Start=E.Completed*L;
    const auto Current=V->CabinCollision->GetComponentTransform();
    const auto Half=V->CabinCollision->GetScaledBoxExtent();
    const float Dt=GetWorld()->GetDeltaSeconds();
    auto Touch=[&](double D,double Y,int K,double& Time)
    {
        const FVector Origin=Track.Point(D,Y);
        const FVector A=Origin+FVector(0,0,CRFoundryOrbs::Height(Elapsed-Dt,K));
        const FVector B=Origin+FVector(0,0,CRFoundryOrbs::Height(Elapsed,K));
        return IntersectOrb(E.LastBody.InverseTransformPositionNoScale(A),Current.InverseTransformPositionNoScale(B),Half,Time);
    };
    if(E.bBranch||V->IsHidden()||V->IsTeleporting()||V->IsPhasing())return false;
    // Never sweep a stale sample across a respawn, skipped branch or off-track excursion.
    if(FVector::DistSquared(E.LastBody.GetLocation(),Current.GetLocation())>
        FMath::Square(160.+Dt*(V->GetVelocity().Size()+1750.)))return false;
    for(int I=0;I<Rows;I++)
    {
        const double D=SupplyAt(I,Track.River,Track.Polar)*L;
        const int Serial=Rows*E.Completed+I;
        if(E.LastOrb>=Serial||Before>Start+D+600.||E.Distance<Start+D-600.)continue;
        int Lane=INDEX_NONE,BlockedLane=INDEX_NONE;double First=2.;
        for(int K=0;K<3;++K)
        {
            double T=0.;
            if(!Touch(D,(K-1)*500.,Globe(I,K),T)||T>=First||!Pickups.Open(I,K,Elapsed-float(1.-T)*Dt))continue;
            if(!E.Bag.CanCollect(I,K)){BlockedLane=K;continue;}
            First=T;Lane=K;
        }
        if(Lane!=INDEX_NONE)
        {
            Requests.Add({E.Slot,I,Lane,Elapsed-float(1.-First)*Dt});
            return false;
        }
        if(Local&&BlockedLane!=INDEX_NONE&&Elapsed>=HintUntil)
            Notify(CableStation(I,BlockedLane)?TEXT("Крюк уже есть"):
                Service(I,BlockedLane)&&E.Bag.Has(RepairID)?TEXT("Ремонт уже есть"):TEXT("Оба слота заняты"),.8f);
    }
    // Purple rewind hazards live on separate lines, never replace either
    // stored powerup, and are spent per car/lap before the rollback.
    for(int I=0;I<2;++I)
    {
        const double D=BlinkAt(I,Track.River,Track.Polar)*L;
        const int Serial=2*E.Completed+I;
        if(E.LastBlink>=Serial||Before>Start+D+600.||E.Distance<Start+D-600.)continue;
        double T=0.;
        if(!Touch(D,I?460.:-460.,3,T))continue;
        E.LastBlink=Serial;
        if(V->ShieldUntil>V->Driver->Time()){V->ShieldImpact(V->GetActorLocation());return false;}
        double To=0.,Lane=0.;
        TArray<ACRVehicle*,TInlineAllocator<16>> Traffic;
        for(auto& Other:Field)if(!Other.FinishPlace&&Other.Car.IsValid())Traffic.Add(Other.Car.Get());
        const FVector Old=V->GetActorLocation();
        const double Speed=V->GetVelocity().Size();
        if(!CRRaceBlink::Shift(Track,*V,Traffic,E.Distance,Side,To,Lane))
        {
            if(Local)Notify(TEXT("Телепорт пропущен  •  нет места"),.87f);
            return false;
        }
        ClearLines(V);
        ACRPolishFX::Burst(GetWorld(),Old,ACRPolishFX::Teleport,.8f);
        ACRPolishFX::Burst(GetWorld(),V->GetActorLocation(),ACRPolishFX::Teleport,.82f);
        ACRFeedback::Sound(GetWorld(),V->GetActorLocation(),TEXT("/Game/Audio/FX/SW_PortalExit.SW_PortalExit"),.38f);
        if(Local)
        {
            BlinkAtTime=Elapsed;
            Notify(TEXT("ВСТРЕЧНЫЙ КУРС   •   Развернись"),1.2f);
        }
#if !UE_BUILD_SHIPPING
        if(bTestDriver)UE_LOG(LogTemp,Display,TEXT("CR_SHIFT slot=%d back=%.1f speed=%.1f/%.1f drive=%.2f facing=%.3f"),E.Slot,E.Distance-To,Speed,V->Collision->GetPhysicsLinearVelocity().Size(),V->Collision->GetPhysicsLinearVelocity().Dot(Track.Rotation(To).Vector()),V->GetActorForwardVector().Dot(Track.Rotation(To).Vector()));
#endif
        E.ReturnD=E.Distance=E.BestDistance=To;E.Right=E.LastSide=Lane;
        E.Plan=0;E.DecideAt=E.HoldUntil=0.f;
        E.ReverseTurn=Lane>=0.?1:-1;E.ShiftAt=Elapsed;E.NextShunt=E.ReverseUntil=0.f;
        if(Local)RetryResetUntil=0.f;
        E.NoProgress=E.OffRoute=0.f;E.DesiredLane=float(Lane);
        return true;
    }
    return false;
}

void ACRFoundryRace::ResolvePickups()
{
    using namespace CRFoundryRules;
    // At 30 Hz two bumpers can cross in one tick. Resolve subframe times first.
    Requests.Sort([](const FRequest& A,const FRequest& B){return A.At<B.At;});
    for(const auto& Q:Requests)
    {
        auto& E=Field[Q.Driver];auto* V=E.Car.Get();
        if(!V||V->Health<=0||E.RestoreAt>0||E.WaterUntil>0||E.FinishPlace)continue;
        // Only a successful award spends this driver's row. A full inventory
        // or a rival arriving first leaves the other lanes available.
        const int K=Pickups.ClaimOnce(E.Completed,Q.Row,Q.Lane,Q.At,E.Bag,E.Random,E.LastOrb);
        if(K<0)continue;
        ++E.PickupCount;
        if(E.Slot==Human)
            Notify(K==HookID?FString(TEXT("Крюк  •  один зацеп")):FString::Printf(TEXT("%s   •   Слот %d"),Abilities[K],E.Bag.Items[0]==K?1:2),.9f);
        if(E.Slot==Human||(PlayerCar()&&FVector::DistSquared(V->GetActorLocation(),PlayerCar()->GetActorLocation())<FMath::Square(6500.)))
            ACRPolishFX::Burst(GetWorld(),V->GetActorLocation(),ACRPolishFX::Pickup,E.Slot==Human?1.f:.55f);
#if !UE_BUILD_SHIPPING
        if(bTestDriver)UE_LOG(LogTemp,Display,TEXT("CR_PICK t=%.4f slot=%d row=%d lane=%d power=%d"),Q.At,E.Slot,Q.Row,Q.Lane,K);
#endif
    }
}
bool ACRFoundryRace::HasHook()const
{
    return bTowing||(bReady&&Field[CRFoundryRules::Human].Bag.Has(CRFoundryRules::HookID));
}
FString ACRFoundryRace::HookLabel()const
{
    if(bTowing)return Tow.Tension>.045?TEXT("Натянут"):TEXT("Зацеп");
    return HasHook()?TEXT("Крюк ×1"):TEXT("Крюк ×0");
}
void ACRFoundryRace::Release()
{
    if(bTowing)CRRaceCableFX::Hide(Rope);
    bHookHeld=bTowing=false;
    Tow=CRRaceCable::FLink{};
}
void ACRFoundryRace::Hook(bool Down)
{
    if(!Down){Release();return;}
    if(!bReady||bFinished||bTowing||RemainingCountdown>0)return;
    auto& User=Field[CRFoundryRules::Human];
    if(!User.Bag.Has(CRFoundryRules::HookID)){Notify(TEXT("Подбери бирюзовую сферу с крюком"),.95f);return;}
    auto* V=PlayerCar();
    if(!V||V->Health<=0||!V->Driver||Field[CRFoundryRules::Human].WaterUntil>0)return;
    const bool Roof=V->GetActorUpVector().Z<.5;
    const FVector P=V->GetActorLocation();
    const FVector F=V->GetActorForwardVector().GetSafeNormal2D();
    double Score=MAX_dbl;
    for(const auto& E:Field)
    {
        auto* Other=E.Car.Get();
        if(!Other||V==Other||E.FinishPlace||E.RestoreAt>0||E.WaterUntil>0||Other->IsHidden())continue;
        const FVector D=Other->GetActorLocation()-P;
        const double Dot=D.GetSafeNormal2D()|F;
        if((!Roof&&Dot<.55)||FMath::Abs(D.Z)>410.)continue;
        const double Cost=D.Size()+(Roof?-1200.*FMath::Abs(V->GetActorRightVector()|D.GetSafeNormal2D()):2200.*(1.-Dot));
        if(Cost>=Score)continue;
        CRRaceCable::FLink Candidate;
        if(!CRRaceCable::Attach(Candidate,V,Other))continue;
        if(!Sight(Candidate))continue;
        Tow=Candidate;Score=Cost;
    }
    if(!Tow.Target.IsValid()){Notify(Roof?TEXT("Нет машины рядом"):TEXT("Крюк   •   цель впереди до 35 м"),.87f);return;}
    User.Bag.Take(CRFoundryRules::HookID);++User.Spent;
    bHookHeld=bTowing=true;
    ACRFeedback::Sound(GetWorld(),P,TEXT("/Game/Audio/FX/SW_ImpactMetal.SW_ImpactMetal"),.21f);
    Notify(TEXT("Отпусти кнопку, чтобы сбросить трос"),1.1f);
}
void ACRFoundryRace::ToolsTick(float Dt)
{
    TArray<ACRVehicle*,TInlineAllocator<16>> Cars;
    for(auto& E:Field)if(!E.FinishPlace&&E.Car.IsValid()&&E.WaterUntil<=0&&E.RestoreAt<=0)Cars.Add(E.Car.Get());
    if(Track.Polar)
    {
        CRPortSnowmen::Tick(*this,Snowmen,Cars,Elapsed);
        PortWarning=CRPolarSlide::Tick(*this,Avalanche,Cars,PlayerCar(),Elapsed);
        CRPolarIce::Tick(IceRoad,Cars,Elapsed,Dt);
    }
    RivalCables(Dt,Cars);
#if !UE_BUILD_SHIPPING
    if(bTestDriver&&FParse::Param(FCommandLine::Get(),TEXT("CRHookQA")))
    {
        if(Elapsed>2.f&&Elapsed<=2.f+Dt){
            auto& Bag=Field[CRFoundryRules::Human].Bag;
            Hook(true);
            if(bTowing)UE_LOG(LogTemp,Error,TEXT("CR_HOOK_QA empty firing"));
            Bag.HookCharge=true;Hook(true);
            UE_LOG(LogTemp,Display,TEXT("CR_HOOK_QA attach=%d remaining=%d"),int(bTowing),int(Bag.HookCharge));
        }
        if(Elapsed>2.65f&&Elapsed<=2.65f+Dt){UE_LOG(LogTemp,Display,TEXT("CR_HOOK_QA tension=%.2f"),Tow.Tension);Hook(false);}
    }
#endif
    if(!bTowing)return;
    const auto State=CRRaceCable::Step(Tow,Cars,Dt,bHookHeld&&Tow.Age>.14);
    if(State==CRRaceCable::EState::Broken||State==CRRaceCable::EState::Crossed)
    {
        if(!Tow.BreakPoint.IsNearlyZero())ACRPolishFX::Burst(GetWorld(),Tow.BreakPoint,ACRPolishFX::Impact,.46f);
        Notify(State==CRRaceCable::EState::Crossed?TEXT("Подсечка!"):TEXT("Трос оборван"),.91f);
        Release();return;
    }
    CRRaceCableFX::Draw(*this,Rope,CRRaceCable::Anchor(Tow,true),CRRaceCable::Anchor(Tow,false),
        Tow.Length,Tow.Age,State==CRRaceCable::EState::Taut);
}
void ACRFoundryRace::BotTools(FEntry& E)
{
    using namespace CRFoundryRules;
    auto* V=E.Car.Get();
    if(V&&V->Driver&&E.Bag.Has(RepairID)&&(V->MissingMechanicalWheels()>0||V->Health<V->MaxHealth()*.68f))Activate(E,RepairID);
    if(!V||!V->Driver||Elapsed<E.BotToolAt||V->GetActorUpVector().Z<.65||V->GetVelocity().Size2D()<780.)return;
    E.BotToolAt=Elapsed+.48f;
    const double L=Track.Length();
    for(const auto& O:Field)
    {
        if(&O==&E||O.FinishPlace||O.RestoreAt>0||O.WaterUntil>0||!O.Car.IsValid())continue;
        const double Gap=Shortest(O.Distance-E.Distance,L);
        if(FMath::Abs(O.Right-E.Right)>247.||FMath::Abs(Gap)>2570.)continue;
        if(Gap>710.&&E.Bag.Has(RocketID)&&((O.Car->GetActorLocation()-V->GetActorLocation()).GetSafeNormal()|V->GetActorForwardVector())>.974)
        {Activate(E,RocketID);E.BotToolAt=Elapsed+4.f;break;}
        if(Gap< -880.&&E.Bag.Has(OilID)&&V->GroundedWheels>=2)
        {Activate(E,OilID);E.BotToolAt=Elapsed+5.f;break;}
    }
    if(E.Bag.Has(ShieldID)&&V->OilUntil>V->Driver->Time())Activate(E,ShieldID);
    if(E.Bag.Has(ShieldID)&&V->Health<V->MaxHealth()*.32f&&V->LastHitTime>V->Driver->Time()-1.f)Activate(E,ShieldID);
}