#include "CRTrioQueue.h"
#include "CRGame.h"
#include "CRTrio.h"
#include "CRWorkshopStart.h"
#include "CRTrioLan.h"
#include "CRTrioSteam.h"
#include "EngineUtils.h"
#include "Engine/NetDriver.h"
#include "GameFramework/GameModeBase.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"

struct FCRQueueRuntime
{
    CRTrioLan::FPool Lan;
    CRTrioSteam::FPool Steam;
    bool Online=false;
    CRTrioLan::FMatch Plan;
    double Deadline=0;
    bool TravelIssued=false;
    TArray<TWeakObjectPtr<ACRController>> Party;
    TMap<TWeakObjectPtr<AController>,int32> Reserved;
    void Poll(){if(Online)Steam.Tick();else Lan.Tick();}
    int32 Count() const{return Online?Steam.Found():Lan.Found();}
    bool Resolve(){return Online?Steam.Ready(Plan):Lan.Ready(Plan);}
    void Travel(int32 Index)
    {
        if(auto* C=Party[Index].Get())
        {
            const FString URL=Plan.Host+FString::Printf(TEXT("?TrioKey=%s?TrioSeat=%d?LoadoutCar=%d"),*Plan.Key,Plan.First+Index,C->PendingStartingVehicle);
            C->ClientTravel(URL,TRAVEL_Absolute);
        }
    }
};

namespace CRTrioQueue
{
static ACRTrioQueue* Find(const UWorld* W)
{
    if(CRTrio::Active(W))
        for(TActorIterator<ACRTrioQueue> It(W);It;++It)return *It;
    return nullptr;
}
static TArray<ACRController*> Members(UWorld* W)
{
    TArray<ACRController*> Result;
    for(auto I=W->GetPlayerControllerIterator();I;++I)
        if(auto* C=Cast<ACRController>(I->Get());C&&Cast<ACRDriver>(C->GetPawn())&&!C->IsActorBeingDestroyed())Result.Add(C);
    Result.Sort([](const ACRController& L,const ACRController& R)
    {
        if(L.IsLocalController()!=R.IsLocalController())return L.IsLocalController();
        return CastChecked<ACRDriver>(L.GetPawn())->MinimapId<CastChecked<ACRDriver>(R.GetPawn())->MinimapId;
    });
    return Result;
}
void Install(ACRGameMode& GM,bool Quick)
{
    UWorld* W=GM.GetWorld();
    if(!CRTrio::Active(W)||Find(W)||W->GetNetMode()!=NM_ListenServer)return;
    if(auto* Room=W->SpawnActor<ACRTrioQueue>())Room->Auto=Quick;
}
bool Searching(const UWorld* W){const auto* Q=Find(W);return Q&&Q->Phase!=0;}
bool Locked(const UWorld* W){const auto* Q=Find(W);return Q&&Q->Phase>=2;}
bool Available(const UWorld* W)
{
    const auto* S=W?W->GetGameState<ACRGameState>():nullptr;
    return S&&S->bWaitingForHost&&S->MatchRoster.Num()<=3&&Find(W);
}
bool Online(){return CRTrioSteam::FPool::Configured();}
FString Status(const UWorld* W){const auto* Q=Find(W);return Q?Q->Notice:FString();}
void Toggle(ACRController* Host)
{
    if(Host&&Host->HasAuthority()&&Host->IsLocalController())
        if(auto* Q=Find(Host->GetWorld()))Q->Change();
}
bool CanStart(UWorld* W)
{
    const auto* Q=Find(W);
    return !Q||!Q->Phase||(Q->Phase==2&&Members(W).Num()==CRTrio::Players);
}
FString Validate(UWorld* W,const FString& Options,APlayerController* Joining)
{
    const auto* Q=Find(W);
    if(UGameplayStatics::HasOption(Options,TEXT("TrioFriend"))&&
        (!Q||Q->Phase||!W->GetAuthGameMode()||W->GetAuthGameMode()->GetNumPlayers()>=3||
         !W->GetGameState<ACRGameState>()->bWaitingForHost||W->GetGameState<ACRGameState>()->RoomStartAt>0))
        return TEXT("Группа уже в поиске или в ней нет свободных мест");
    const auto Key=UGameplayStatics::ParseOption(Options,TEXT("TrioKey"));
    const int32 Place=UGameplayStatics::GetIntOption(Options,TEXT("TrioSeat"),0);
    if(!Q||!Q->Phase)return (Key.IsEmpty()&&!Place)?FString():TEXT("Поиск уже завершён");
    if(Q->Phase!=2||!Q->Pool||Key.Len()!=32||Key!=Q->Pool->Plan.Key||
        Place<=Q->Pool->Party.Num()||Place>CRTrio::Players)return TEXT("Комната занята подбором игроков");
    for(auto& R:Q->Pool->Reserved)
        if(R.Key.IsValid()&&R.Key.Get()!=Joining&&R.Value==Place)return TEXT("Место уже занято");
    for(TActorIterator<ACRDriver> D(W);D;++D)
        if(D->MinimapId==Place&&!D->IsActorBeingDestroyed())return TEXT("Место занято игроком");
    if(Joining)Q->Pool->Reserved.Add(Joining,Place);
    return {};
}
int32 Seat(UWorld* W,AController* PC)
{
    if(auto* Q=Find(W);Q&&Q->Phase==2&&Q->Pool)
        if(const auto* Place=Q->Pool->Reserved.Find(PC))return *Place;
    return CRTrio::Vacant(W);
}
}
ACRTrioQueue::ACRTrioQueue()
{
    bReplicates=true;bAlwaysRelevant=true;
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickInterval=.05f;
}
void ACRTrioQueue::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ACRTrioQueue,Phase);
    DOREPLIFETIME(ACRTrioQueue,Notice);
}
void ACRTrioQueue::EndPlay(const EEndPlayReason::Type Reason)
{
    Pool.Reset();Super::EndPlay(Reason);
}
void ACRTrioQueue::ResetQueue(const FString& Why)
{
    if(Phase==2)
        if(auto* S=GetWorld()->GetGameState<ACRGameState>()){S->RoomStartAt=0;S->ForceNetUpdate();}
    Phase=0;Pool.Reset();Notice=Why;Auto=false;ForceNetUpdate();
}
void ACRTrioQueue::Change()
{
    UWorld* W=GetWorld();
    auto* S=W->GetGameState<ACRGameState>();
    if(!HasAuthority()||!S||!S->bWaitingForHost||S->RoomStartAt>0||Phase>=2)return;
    if(Phase==1){ResetQueue({});return;}
    auto Group=CRTrioQueue::Members(W);
    if(Group.IsEmpty()||!Group[0]->IsLocalController()||Group.Num()>3||Group.Num()!=W->GetAuthGameMode()->GetNumPlayers())
    {ResetQueue(TEXT("Для поиска нужна группа от одного до трёх игроков."));return;}
    for(int I=1;I<Group.Num();++I)
        if(!CastChecked<ACRDriver>(Group[I]->GetPawn())->bRoomReady)
        {ResetQueue(TEXT("Попроси друзей подтвердить готовность и повтори поиск."));return;}
    Pool=MakeShared<FCRQueueRuntime>();
    Pool->Online=CRTrioQueue::Online();
    const int32 Port=W->URL.Port;
    if(!(Pool->Online?Pool->Steam.Open(Group.Num(),Port):Pool->Lan.Open(Group.Num(),Port)))
    {
        ResetQueue(Pool->Online?TEXT("Steam недоступен. Проверь подключение."):TEXT("Локальная сеть недоступна. Можно запустить матч с ботами."));
        return;
    }
    for(int I=0;I<Group.Num();++I)
    {
        Pool->Party.Add(Group[I]);
        auto* D=CastChecked<ACRDriver>(Group[I]->GetPawn());
        if(D->MinimapId!=I+1)
        {
            CRTrio::Assign(D,I+1);
            D->SetActorTransform(CRWorkshopStart::Driver(CRTrio::GridSlot(I+1)),false,nullptr,ETeleportType::TeleportPhysics);
        }
    }
    CastChecked<ACRDriver>(Group[0]->GetPawn())->bRoomReady=true;
    S->UpdateMatchRoster();
    Auto=false;Phase=1;
    Notice=TEXT("Поиск команды…");
    ForceNetUpdate();
    UE_LOG(LogTemp,Display,TEXT("CR_SEARCH_BEGIN steam=%d group=%d port=%d"),Pool->Online,Group.Num(),Port);
}
void ACRTrioQueue::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if(!HasAuthority())return;
    auto* S=GetWorld()->GetGameState<ACRGameState>();
    if(!S||!S->bWaitingForHost){ResetQueue({});Destroy();return;}
    if(Auto&&!CRTrioQueue::Members(GetWorld()).IsEmpty())Change();
    if(Phase&&Pool)Pulse();
}
void ACRTrioQueue::Pulse()
{
    auto* W=GetWorld();
    auto* S=W->GetGameState<ACRGameState>();
    const double Now=FPlatformTime::Seconds();
    auto& P=*Pool;
    if(Phase==3)
    {
        if(Now>=P.Deadline)
        {
            if(P.TravelIssued){ResetQueue(TEXT("Подключиться не удалось. Повтори поиск."));return;}
            P.TravelIssued=true;P.Deadline=Now+45.;P.Travel(0);
        }
        return;
    }
    const auto Live=CRTrioQueue::Members(W);
    if(Phase==1)
    {
        if(Live.Num()!=P.Party.Num()||P.Party.ContainsByPredicate([&](const auto& C){return !C.IsValid()||!Live.Contains(C.Get());}))
        {ResetQueue(TEXT("Состав изменился. Можно начать новый поиск."));return;}
        P.Poll();
        if(P.Online&&P.Steam.Offline()){ResetQueue(TEXT("Соединение со Steam потеряно."));return;}
        if(!P.Resolve())
        {
            const int32 Count=FMath::Clamp(P.Count(),P.Party.Num(),6);
            const FString Label=FString::Printf(TEXT("%s   ·   %d / 6    Поиск игроков\nДрузья останутся в одной команде."),P.Online?TEXT("Steam"):TEXT("Локальная сеть"),Count);
            if(Notice!=Label){Notice=Label;ForceNetUpdate();}
            return;
        }
        if(P.Plan.First<1||P.Plan.First+Live.Num()>7||P.Plan.Host.IsEmpty()||P.Plan.Key.Len()!=32||
            CRTrio::TeamForId(P.Plan.First)!=CRTrio::TeamForId(P.Plan.First+Live.Num()-1))
        {ResetQueue(TEXT("Состав не совпал. Повтори поиск."));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_SEARCH_READY own=%d first=%d size=%d"),P.Plan.Own,P.Plan.First,Live.Num());
        if(!P.Plan.Own)
        {
            Phase=3;Notice=TEXT("Соперники найдены. Подключаем команду…");ForceNetUpdate();
            // The other members must get the travel RPC before their current host leaves.
            for(int I=1;I<P.Party.Num();++I)P.Travel(I);
            P.Deadline=Now+(P.Party.Num()>1?1.0:.15);
            return;
        }
        Phase=2;P.Deadline=Now+42.;ForceNetUpdate();
    }
    if(Phase==2)
    {
        P.Poll();
        if(Live.Num()<6)
        {
            if(S->RoomStartAt>0||Now>P.Deadline)
            {ResetQueue(TEXT("Не все игроки подключились. Вернулись в комнату."));return;}
            Notice=FString::Printf(TEXT("Соперники найдены. Подключились %d / 6"),Live.Num());
            return;
        }
        if(S->RoomStartAt>0.f)return;
        for(auto* C:Live){auto* D=CastChecked<ACRDriver>(C->GetPawn());D->bRoomReady=true;D->ForceNetUpdate();}
        S->UpdateMatchRoster();
        S->RoomStartAt=S->GetServerWorldTimeSeconds()+4.f;S->ForceNetUpdate();
        Notice=TEXT("Все шестеро в сборе. Стартуем!");ForceNetUpdate();
    }
}
