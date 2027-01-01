#include "CRFoundryRace.h"
#include "../CRGame.h"
#include "Engine/World.h"
#include "Components/BoxComponent.h"

bool ACRFoundryRace::Sight(const CRRaceCable::FLink& Link)const
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(HarpoonSight),false,Link.Source.Get());
    for(const auto& Racer:Field)if(Racer.Car.IsValid())Query.AddIgnoredActor(Racer.Car.Get());
    return !GetWorld()->LineTraceTestByChannel(Link.PreviousA,Link.PreviousB,ECC_PhysicsBody,Query);
}
void ACRFoundryRace::ClearLines(ACRVehicle* Car)
{
    if(!Car||Tow.Source.Get()==Car||Tow.Target.Get()==Car)Release();
    for(auto& E:Field)
    {
        if(!Car||E.Cable.Source.Get()==Car||E.Cable.Target.Get()==Car)
        {
            CRRaceCableFX::Hide(E.CableVisual);
            E.Cable=CRRaceCable::FLink{};
        }
    }
}

void ACRFoundryRace::RivalCables(float Dt,TConstArrayView<ACRVehicle*> Cars)
{
    using namespace CRFoundryRules;
    using namespace CRRaceCable;
    if(Elapsed<9.f)return;
    const auto Busy=[&](const ACRVehicle* V)
    {
        if(Tow.Source.Get()==V||Tow.Target.Get()==V)return true;
        for(const auto& R:Field)if(R.Cable.Target.Get()==V||R.Cable.Source.Get()==V)return true;
        return false;
    };
    for(auto& E:Field)
    {
        if(E.Slot==Human)continue;
        auto& Link=E.Cable;
        auto* Car=E.Car.Get();
        if(Link.Length>0.)
        {
            auto* Lead=Link.Target.Get();
            const bool OnRoad=Car&&Lead&&Cars.Contains(Car)&&Cars.Contains(Lead);
            const bool Recovered=OnRoad&&Car->GetActorUpVector().Z>.67;
            const bool Detach=!OnRoad||(Recovered&&(Link.Age>1.3||FVector::DistSquared(Car->GetActorLocation(),Lead->GetActorLocation())<FMath::Square(745.)));
            const EState Status=Detach?EState::Broken:Step(Link,Cars,Dt,Link.Age>.14);
            if(Status==EState::Broken||Status==EState::Crossed)
            {
                CRRaceCableFX::Hide(E.CableVisual);
                Link=FLink{};
            }
            else CRRaceCableFX::Draw(*this,E.CableVisual,Anchor(Link,true),Anchor(Link,false),Link.Length,Link.Age,Status==EState::Taut);
            continue;
        }
        if(!Car||!E.Bag.Has(HookID)||Elapsed<E.CableReady||E.bBranch||E.RestoreAt>0||E.WaterUntil>0||E.FinishPlace)continue;
        E.CableReady=Elapsed+.43f+.037f*(E.Slot%5);
        const bool Roof=Car->GetActorUpVector().Z<.42;
        const double Speed=Car->GetVelocity().Size2D();
        if(!Roof&&(Speed<1450.||Car->GroundedWheels<3||E.Bag.Has(BoostID)))continue;
        if(Busy(Car))continue;
        const double L=Track.Length();
        const auto F=Car->GetActorForwardVector();
        if(!Roof&&(Track.Rotation(E.Distance+2950.).Vector()|F)<.977)continue;
        double Cost=MAX_dbl;
        for(const auto& Rival:Field)
        {
            auto* Other=Rival.Car.Get();
            if(!Other||Other==Car||Rival.FinishPlace||Rival.bBranch||Rival.WaterUntil>0||Rival.RestoreAt>0||!Other->Driver)continue;
            const double Gap=Shortest(Rival.Distance-E.Distance,L);
            const double Drift=Other->GetVelocity().Size2D()-Speed;
            if(Roof)
            {
                if(FMath::Abs(Gap)>2250.||Drift<450.)continue;
            }
            else if(Gap<1120.||Gap>2690.||FMath::Abs(E.Right-Rival.Right)>280.||Drift<210.||Drift>1220.||Other->GroundedWheels<2)continue;
            const auto Delta=Other->GetActorLocation()-Car->GetActorLocation();
            if(FMath::Abs(Delta.Z)>350.||(!Roof&&(Delta.GetSafeNormal2D()|F)<.973)||Busy(Other))continue;
            const double Score=Delta.Size();
            if(Score>=Cost)continue;
            FLink Try;
            if(!Attach(Try,Car,Other)||!Sight(Try))continue;
            Link=Try;Cost=Score;
        }
        if(Link.Target.IsValid())
        {
            E.Bag.Take(HookID);++E.Spent;
            if(Link.Target.Get()==PlayerCar())Notify(TEXT("Трос сзади   •   щит сбросит крюк"),1.15f);
#if !UE_BUILD_SHIPPING
            if(bTestDriver)UE_LOG(LogTemp,Display,TEXT("CR_BOT_HOOK slot=%d roof=%d t=%.1f"),E.Slot,int(Roof),Elapsed);
#endif
        }
    }
}

