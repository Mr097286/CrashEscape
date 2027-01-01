#include "CRFoundryRace.h"
#include "../CRGame.h"
#include "../CRPassBomb.h"
#include "../CRPolishFX.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

// One cut per completed leader lap, independent of how far the field is
// spread. Once lit the fuse follows the driver even across repair or reset.
void ACRFoundryRace::KnockoutTick()
{
    using namespace CRFoundryRules;
    auto& User=Field[Human];
    int32 Last=INDEX_NONE;
    int32 LeaderLap=0;
    Place=1;PlayerDistance=User.Distance;GateCount=User.Passed;
    for(const FEntry& E:Field)if(!E.FinishPlace)
    {
        LeaderLap=FMath::Max(LeaderLap,E.Completed);
        if(Last<0||E.Distance<Field[Last].Distance||(E.Distance==Field[Last].Distance&&E.Slot>Last))Last=E.Slot;
        if(E.Distance>User.Distance||(E.Distance==User.Distance&&E.Slot<Human))++Place;
    }
    Lap=FMath::Min(TotalLaps,Knockouts+1);
    if(FuseSlot<0&&LeaderLap>Knockouts&&Last>=0)
    {
        FuseSlot=Last;
        Deadline=Elapsed+8.f;
        UE_LOG(LogTemp,Display,TEXT("CR_PORT_LIT cut=%d slot=%d t=%.2f"),Knockouts+1,Last,Elapsed);
    }
    if(FuseSlot<0)return;
    if(auto* B=Fuse.Get())
    {
        if(auto* Current=B->Carrier.Get())
            for(const auto& E:Field)if(!E.FinishPlace&&E.Car.Get()==Current&&E.Slot!=FuseSlot)
            {
                UE_LOG(LogTemp,Display,TEXT("CR_PORT_PASS from=%d to=%d left=%.2f"),FuseSlot,E.Slot,Deadline-Elapsed);
                FuseSlot=E.Slot;
                break;
            }
        if(!B->Carrier||B->Carrier!=Field[FuseSlot].Car.Get()){B->Destroy();Fuse.Reset();}
    }
    auto& Marked=Field[FuseSlot];
    auto* Vehicle=Marked.Car.Get();
    FuseLeft=FMath::Max(0.f,Deadline-Elapsed);
    if(FuseLeft>0)
    {
        if(!Fuse.IsValid()&&Vehicle&&Vehicle->Health>0&&Vehicle->Driver)
        {
            if(auto* B=GetWorld()->SpawnActor<ACRPassBomb>())
            {
                B->bKnockout=true;
                if(!B->AttachToCar(Vehicle))B->Destroy();
                else {B->ExpiresAt=Vehicle->Driver->Time()+FuseLeft;Fuse=B;}
            }
        }
        return;
    }
    if(auto* Bomb=Fuse.Get())Bomb->Destroy();
    Fuse.Reset();
    Marked.FinishPlace=RemainingCars--;
    Marked.FinishTime=Elapsed;
    ++Knockouts;
    if(Vehicle)
    {
        ClearLines(Vehicle);
        if(!Vehicle->bBombShattered)Vehicle->ShatterFromBomb();
        Vehicle->SetActorEnableCollision(false);
    }
    UE_LOG(LogTemp,Display,TEXT("CR_PORT_OUT cut=%d slot=%d left=%d t=%.2f car=%d"),Knockouts,FuseSlot,RemainingCars,Elapsed,Marked.Kind);
    bKnockedOut=User.FinishPlace>0;
    FuseSlot=INDEX_NONE;
    bool WatchField=false;
#if !UE_BUILD_SHIPPING
    WatchField=bTestDriver&&FParse::Param(FCommandLine::Get(),TEXT("CRPortEndurance"))&&FParse::Param(FCommandLine::Get(),TEXT("CRFoundryQA"));
#endif
    if((!bKnockedOut||WatchField)&&RemainingCars>1){Notify(FString::Printf(TEXT("Осталось машин  ·  %d"),RemainingCars),1.2f);return;}
    bFinished=true;
    Place=bKnockedOut?User.FinishPlace:1;
    Reward=Points(Place);
    Hint=bKnockedOut?TEXT("Выбывание"):TEXT("Победа");
    if(auto* State=GetWorld()->GetGameState<ACRGameState>())State->bOver=true;
    UE_LOG(LogTemp,Display,TEXT("CR_FOUNDRY_FINISH place=%d reward=%d elapsed=%.2f"),Place,Reward,Elapsed);
}