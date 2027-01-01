#include "CRPersistentDebris.h"
#include "CRGame.h"
#include "CRDerbyTraces.h"
#include "EngineUtils.h"
#include "TimerManager.h"

namespace
{
void CheckCleanup(TWeakObjectPtr<AActor> Weak,float Deadline)
{
    auto* A=Weak.Get();if(!A||!A->HasAuthority())return;auto* W=A->GetWorld();
    if(auto* History=W->GetSubsystem<UCRDerbyTraces>();History&&History->KeepSalvage(*A))return;
    // Do not remove a support directly beneath a moving car. Allow a bounded
    // grace period; a parked car cannot retain every old fragment indefinitely.
    bool Contact=false;
    if(W->GetTimeSeconds()<Deadline)
        for(TActorIterator<ACRVehicle> It(W);It;++It)if(It->Health>0&&FVector::DistSquared(It->GetActorLocation(),A->GetActorLocation())<FMath::Square(450.f)){Contact=true;break;}
    if(!Contact){A->Destroy();return;}
    FTimerHandle Handle;W->GetTimerManager().SetTimer(Handle,FTimerDelegate::CreateWeakLambda(A,[Weak,Deadline](){CheckCleanup(Weak,Deadline);}),3.f,false);
}
}
void CRDebris::Schedule(AActor* A,float Seconds)
{
    if(!IsValid(A)||!A->HasAuthority()||A->ActorHasTag(TEXT("CR_DebrisCleanup")))return;
    A->Tags.Add(TEXT("CR_DebrisCleanup"));
    const float Life=FMath::Max(.1f,Seconds);const float Deadline=A->GetWorld()->GetTimeSeconds()+Life+24;
    FTimerHandle Handle;TWeakObjectPtr<AActor> Weak=A;
    A->GetWorldTimerManager().SetTimer(Handle,FTimerDelegate::CreateWeakLambda(A,[Weak,Deadline](){CheckCleanup(Weak,Deadline);}),Life,false);
}
