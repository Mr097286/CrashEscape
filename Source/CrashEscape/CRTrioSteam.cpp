#include "CRTrioSteam.h"
#include "CRTrioLan.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/NetworkVersion.h"
#include "Containers/Ticker.h"
#include "OnlineSubsystem.h"

#if PLATFORM_WINDOWS && defined(STEAM_SDK_VER)
#define CR_TRIO_HAS_STEAM 1
THIRD_PARTY_INCLUDES_START
#include "steam/steam_api.h"
THIRD_PARTY_INCLUDES_END
#else
#define CR_TRIO_HAS_STEAM 0
#endif

namespace CRTrioSteam
{
namespace
{
struct FParty
{
    uint64 Id=0;
    int32 Count=0,Port=0;
    FString Ticket;
    FString Wire() const
    {
        return FString::Printf(TEXT("%llu.%d.%d.%s"),Id,Count,Port,*Ticket);
    }
};
using FParties=TArray<FParty>;

// Dynamic programming on the two three-seat capacities. Each step adds
// an entire party to one side. Descending indices prevent reusing a party.
int32 Arrange(const FParties& Candidates,FParties& Packed)
{
    struct FSeats {bool Set=false;FParties Left,Right;};
    FSeats Rows[4][4];
    Rows[0][0].Set=true;
    int32 Count=0;
    Packed.Reset();
    for(const auto& P:Candidates)
    {
        if(P.Count<1||P.Count>3)continue;
        for(int32 L=3;L>=0;--L)
        for(int32 R=3;R>=0;--R)
        {
            FSeats& Next=Rows[L][R];
            if(Next.Set)continue;
            if(L>=P.Count&&Rows[L-P.Count][R].Set){Next=Rows[L-P.Count][R];Next.Left.Add(P);}
            else if(R>=P.Count&&Rows[L][R-P.Count].Set){Next=Rows[L][R-P.Count];Next.Right.Add(P);}
            if(Next.Set)Count=FMath::Max(Count,L+R);
        }
        if(Count==6)break;
    }
    if(Count==6)
    {
        const auto& Both=Rows[3][3];
        Packed=Both.Left;Packed.Append(Both.Right);
    }
    return Count;
}

bool ValidKey(const FString& S)
{
    FGuid Guid;
    return S.Len()==32&&FGuid::ParseExact(S,EGuidFormats::Digits,Guid)&&Guid.IsValid();
}

// Lobby metadata is visible in search results. Publish opaque references
// only. Party records stay in member data and supply the actual match key.
FString Fingerprint(const FString& Value)
{
    return FGuid::NewDeterministicGuid(Value).ToString(EGuidFormats::Digits);
}

FString Proposal(const FString& Guid,const FParties& Packed)
{
    FString Out=Guid;
    for(const auto& P:Packed)Out+=TEXT("|")+Fingerprint(P.Wire());
    return Out;
}

// The destination and all party sizes must match the independent member
// records. No host-provided string is ever interpreted as a travel URL.
bool Resolve(const FString& Plan,const FParties& Active,const FParty& Me,FParties& Seats,CRTrioLan::FMatch& Result)
{
    Seats.Reset();Result=CRTrioLan::FMatch();
    TArray<FString> Entries;
    if(Plan.Len()>480||Plan.ParseIntoArray(Entries,TEXT("|"),false)<3||Entries.Num()>7||!ValidKey(Entries[0]))return false;
    FString Material=Entries[0];
    int32 First=1;
    for(int32 I=1;I<Entries.Num();++I)
    {
        const auto* P=Active.FindByPredicate([&](const FParty& Member){return Fingerprint(Member.Wire())==Entries[I];});
        if(!P||P->Count<1||P->Count>3||P->Port<1||P->Port>65535||!P->Id||!ValidKey(P->Ticket)||
            Seats.ContainsByPredicate([&](const FParty& Prior){return Prior.Id==P->Id||Prior.Ticket==P->Ticket;})||
            First+P->Count>7||(First<=3&&First+P->Count>4))return false;
        Seats.Add(*P);
        Material+=TEXT("|")+P->Wire();
        if(P->Id==Me.Id)
        {
            if(P->Wire()!=Me.Wire())return false;
            Result.First=First;Result.Own=First==1;
        }
        First+=P->Count;
    }
    if(First!=7)return false;
    Result.Key=Fingerprint(Material);
    Result.Host=FString::Printf(TEXT("steam.%llu:%d"),Seats[0].Id,Seats[0].Port);
    return true;
}

#if CR_TRIO_HAS_STEAM
bool HasAPI()
{
    if(IsEngineExitRequested()||IsRunningDedicatedServer()||IsRunningCommandlet()||
        FParse::Param(FCommandLine::Get(),TEXT("NoSteam"))||!IOnlineSubsystem::IsLoaded(FName(TEXT("STEAM"))))return false;
    const auto* OSS=IOnlineSubsystem::Get();
    return OSS&&OSS->GetSubsystemName()==FName(TEXT("STEAM"))&&SteamUser()&&SteamUtils()&&
           SteamMatchmaking()&&SteamUtils()->GetAppID()!=0;
}

bool Connected(){return HasAPI()&&SteamUser()->BLoggedOn()&&SteamUser()->GetSteamID().BIndividualAccount();}

enum class ECall:uint8 {None,Search,Create,Join};

template<class T>
bool Read(SteamAPICall_t Handle,T& R)
{
    bool Bad=false;
    return SteamUtils()->GetAPICallResult(Handle,&R,sizeof(R),T::k_iCallback,&Bad)&&!Bad;
}

uint64 Membership(ECall Action,SteamAPICall_t Handle)
{
    if(Action==ECall::Create)
    {
        LobbyCreated_t R{};
        if(Read(Handle,R)&&R.m_eResult==k_EResultOK)return R.m_ulSteamIDLobby;
    }
    if(Action==ECall::Join)
    {
        LobbyEnter_t R{};
        if(Read(Handle,R)&&R.m_EChatRoomEnterResponse==k_EChatRoomEnterResponseSuccess)return R.m_ulSteamIDLobby;
    }
    return 0;
}

// Steam has no synchronous cancellation of CreateLobby/JoinLobby. Drain
// late completions without retaining a pointer to a world or search owner.
void Discard(ECall Action,SteamAPICall_t Handle)
{
    if(!Handle||(Action!=ECall::Create&&Action!=ECall::Join)||IsEngineExitRequested())return;
    const double Until=FPlatformTime::Seconds()+45.;
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Action,Handle,Until](float)
    {
        if(!HasAPI()||FPlatformTime::Seconds()>=Until)return false;
        bool Bad=false;
        if(!SteamUtils()->IsAPICallCompleted(Handle,&Bad))return true;
        const CSteamID Id(Membership(Action,Handle));
        if(!Id.IsLobby())return false;
        const char* Info=SteamMatchmaking()->GetLobbyMemberData(Id,SteamUser()->GetSteamID(),"ce_party");
        if(!Info||!*Info)
            SteamMatchmaking()->LeaveLobby(Id);
        return false;
    }),.2f);
}

FString Meta(CSteamID Room,const char* Key)
{
    const char* Value=SteamMatchmaking()->GetLobbyData(Room,Key);
    return Value?FString(UTF8_TO_TCHAR(Value)):FString();
}

FString Member(CSteamID Room,CSteamID User,const char* Key)
{
    const char* Value=SteamMatchmaking()->GetLobbyMemberData(Room,User,Key);
    return Value?FString(UTF8_TO_TCHAR(Value)):FString();
}

bool DecodeParty(CSteamID Owner,const FString& Info,FParty& Party)
{
    TArray<FString> Parts;
    if(!Owner.IsValid()||!Owner.BIndividualAccount()||Info.Len()>72||
        Info.ParseIntoArray(Parts,TEXT("."),false)!=4||!ValidKey(Parts[3])||
        Parts[1].Len()!=1||Parts[2].Len()>5)return false;
    Party={Owner.ConvertToUint64(),FCString::Atoi(*Parts[1]),FCString::Atoi(*Parts[2]),Parts[3]};
    return Party.Count>=1&&Party.Count<=3&&Party.Port>0&&Party.Port<=65535&&Party.Wire()==Info;
}
#endif
}

struct FPool::FState
{
    FParty Me;
    int32 Count=0;
    bool Fault=false;
    CRTrioLan::FMatch Accepted;
    double ReadyAt=0.;

#if CR_TRIO_HAS_STEAM
    static constexpr int32 Capacity=32;
    ECall Action=ECall::None;
    SteamAPICall_t Handle=0;
    CSteamID Room;
    FString Tag,LastPlan,Agreed;
    double Started=0.,NextSearch=0.,NextPoll=0.,NextBeat=0.,PlanSince=0.;
    TMap<uint64,double> SkipUntil;

    void Leave()
    {
        if(Room.IsLobby()&&HasAPI())SteamMatchmaking()->LeaveLobby(Room);
        Room=CSteamID();
        LastPlan.Reset();
        Agreed.Reset();
        SkipUntil.Reset();
        NextBeat=ReadyAt=0.;
        Count=Me.Count;
    }

    void Start(ECall Op,SteamAPICall_t Call,double Now)
    {
        Started=Now;
        Handle=Call;
        Action=Call?Op:ECall::None;
        if(!Call){Fault=!Room.IsLobby();NextSearch=Now+3.;}
    }

    // Converge on the lowest open lobby ID when several groups started
    // searching simultaneously. Never migrate during a pending offer.
    void OnList(double Now,SteamAPICall_t Call)
    {
        LobbyMatchList_t Result{};
        if(!Read(Call,Result)){Fault=!Room.IsLobby();return;}
        Fault=false;
        if(Room.IsLobby()&&!Meta(Room,"ce_plan").IsEmpty())return;
        auto* API=SteamMatchmaking();
        CSteamID Best=Room;
        for(uint32 I=0;I<FMath::Min(Result.m_nLobbiesMatching,40u);++I)
        {
            const CSteamID Id=API->GetLobbyByIndex(static_cast<int32>(I));
            if(!Id.IsValid()||!Id.IsLobby()||(Best.IsLobby()&&Best.ConvertToUint64()<=Id.ConvertToUint64()))continue;
            if(Meta(Id,"ce_pool")!=Tag||API->GetNumLobbyMembers(Id)>=Capacity||!Meta(Id,"ce_plan").IsEmpty())continue;
            Best=Id;
        }
        if(!Best.IsLobby())Start(ECall::Create,API->CreateLobby(k_ELobbyTypeInvisible,Capacity),Now);
        else if(Best!=Room)
        {
            Leave();
            Start(ECall::Join,API->JoinLobby(Best),Now);
        }
    }

    void Poll(double Now)
    {
        if(!Handle)return;
        bool Failed=false;
        if(!SteamUtils()->IsAPICallCompleted(Handle,&Failed))
        {
            if(Now-Started<20.)return;
            Discard(Action,Handle);
            Failed=true;
        }
        const ECall Op=Action;
        const SteamAPICall_t Call=Handle;
        Handle=0;
        Action=ECall::None;
        NextSearch=Now+2.;
        if(Failed){Fault=!Room.IsLobby();return;}
        if(Op==ECall::Search){NextSearch=Now+5.;OnList(Now,Call);return;}
        Room=CSteamID(Membership(Op,Call));
        auto* API=SteamMatchmaking();
        if(!Room.IsValid()||!Room.IsLobby()||
            (Op==ECall::Create?!API->SetLobbyData(Room,"ce_pool",TCHAR_TO_UTF8(*Tag)):Meta(Room,"ce_pool")!=Tag))
        {
            Leave();
            return;
        }
        Fault=false;
        API->SetLobbyMemberData(Room,"ce_party",TCHAR_TO_UTF8(*Me.Wire()));
        API->SetLobbyMemberData(Room,"ce_agree","");
    }

    void Members(double Now,FParties& Active)
    {
        auto* API=SteamMatchmaking();
        const uint32 Stamp=SteamUtils()->GetServerRealTime();
        if(Now>=NextBeat)
        {
            API->SetLobbyMemberData(Room,"ce_beat",TCHAR_TO_UTF8(*FString::Printf(TEXT("%u"),Stamp)));
            NextBeat=Now+3.;
        }
        const int32 Num=FMath::Min(Capacity,API->GetNumLobbyMembers(Room));
        for(int32 I=0;I<Num;++I)
        {
            const CSteamID Id=API->GetLobbyMemberByIndex(Room,I);
            const FString Beat=Member(Room,Id,"ce_beat");
            FParty P;
            if(Beat.Len()>10||Beat.IsEmpty()||!Beat.IsNumeric()||
                FMath::Abs(static_cast<int64>(Stamp)-FCString::Atoi64(*Beat))>15||
                !DecodeParty(Id,Member(Room,Id,"ce_party"),P))continue;
            Active.Add(MoveTemp(P));
        }
    }

    void Coordinate(double Now)
    {
        auto* API=SteamMatchmaking();
        const CSteamID Owner=API->GetLobbyOwner(Room);
        const bool Leader=Owner==SteamUser()->GetSteamID();
        if(!Owner.IsValid()||Meta(Room,"ce_pool")!=Tag){Leave();return;}
        FParties Active,Seats;
        Members(Now,Active);
        if(Leader)
        {
            for(auto It=SkipUntil.CreateIterator();It;++It)if(It.Value()<=Now)It.RemoveCurrent();
            Active.RemoveAll([&](const FParty& P){return SkipUntil.Contains(P.Id);});
        }
        Count=FMath::Max(Me.Count,Arrange(Active,Seats));
        const FString Plan=Meta(Room,"ce_plan");
        if(Plan!=LastPlan)
        {
            LastPlan=Plan;
            PlanSince=Now;
            if(!Agreed.IsEmpty()&&Plan!=TEXT("!")+Agreed)
            {
                Agreed.Reset();
                API->SetLobbyMemberData(Room,"ce_agree","");
            }
        }
        if(Plan.StartsWith(TEXT("!")))
        {
            // The host may have begun travel already. Only use the exact
            // roster this representative verified and acknowledged earlier.
            if(!Agreed.IsEmpty()&&Plan==TEXT("!")+Agreed)
            {
                Count=6;
                Fault=false;
                ReadyAt=Now+(Accepted.Own ? 0.6 : 1.6);
            }
            else if(Leader&&Now-PlanSince>6.)API->SetLobbyData(Room,"ce_plan","");
            else if(!Leader&&Now-PlanSince>12.)Leave();
            return;
        }
        if(Plan.IsEmpty())
        {
            if(Leader&&Count==6)
            {
                const FString Offer=Proposal(FGuid::NewGuid().ToString(EGuidFormats::Digits),Seats);
                API->SetLobbyData(Room,"ce_plan",TCHAR_TO_UTF8(*Offer));
            }
            return;
        }

        CRTrioLan::FMatch Candidate;
        const bool Valid=Resolve(Plan,Active,Me,Seats,Candidate);
        if(Valid&&Candidate.First&&Plan!=Agreed)
        {
            Accepted=Candidate;
            Agreed=Plan;
            API->SetLobbyMemberData(Room,"ce_agree",TCHAR_TO_UTF8(*Agreed));
        }
        if(!Leader)
        {
            if(Now-PlanSince>14.)Leave();
            return;
        }
        bool Unanimous=Valid;
        if(Valid)for(const auto& P:Seats)
        {
            if(Member(Room,CSteamID(P.Id),"ce_agree")!=Plan)
            {
                Unanimous=false;
                if(Now-PlanSince>=9.)SkipUntil.Add(P.Id,Now+15.);
            }
        }
        if(Unanimous)
        {
            const FString Commit=TEXT("!")+Plan;
            API->SetLobbyData(Room,"ce_plan",TCHAR_TO_UTF8(*Commit));
        }
        else if(Now-PlanSince>=9.||(!Valid&&Now-PlanSince>=1.))API->SetLobbyData(Room,"ce_plan","");
    }

    void Update()
    {
        const double Now=FPlatformTime::Seconds();
        if(Now<NextPoll)return;
        NextPoll=Now+.15;
        if(ReadyAt>0.)
        {
            // A listen host can wait in its room for tens of seconds.
            // Release the queue separately once everyone saw the commit.
            if(Room.IsLobby()&&Now>=ReadyAt+4.&&HasAPI())
            {
                SteamMatchmaking()->LeaveLobby(Room);
                Room=CSteamID();
            }
            return;
        }
        if(!Connected()||Me.Id!=SteamUser()->GetSteamID().ConvertToUint64())
        {
            Fault=true;
            return;
        }
        Poll(Now);
        if(Room.IsLobby())Coordinate(Now);
        if(ReadyAt>0.||Handle||Now<NextSearch||(Room.IsLobby()&&!Meta(Room,"ce_plan").IsEmpty()))return;
        auto* API=SteamMatchmaking();
        API->AddRequestLobbyListStringFilter("ce_pool",TCHAR_TO_UTF8(*Tag),k_ELobbyComparisonEqual);
        API->AddRequestLobbyListDistanceFilter(k_ELobbyDistanceFilterWorldwide);
        API->AddRequestLobbyListResultCountFilter(40);
        Start(ECall::Search,API->RequestLobbyList(),Now);
    }
#endif
};

FPool::FPool()=default;
FPool::~FPool(){Close();}

bool FPool::Configured()
{
#if CR_TRIO_HAS_STEAM
    return HasAPI();
#else
    return false;
#endif
}

bool FPool::Open(int32 Size,int32 GamePort)
{
    Close();
#if CR_TRIO_HAS_STEAM
    if(Size<1||Size>3||GamePort<1||GamePort>65535||!Connected())return false;
    State=MakeUnique<FState>();
    State->Me={SteamUser()->GetSteamID().ConvertToUint64(),Size,GamePort,FGuid::NewGuid().ToString(EGuidFormats::Digits)};
    State->Tag=FString::Printf(TEXT("CrashEscape-Trio-v1-%08x"),FNetworkVersion::GetLocalNetworkVersion());
    State->Count=Size;
    Tick();
    return true;
#else
    return false;
#endif
}

void FPool::Close()
{
#if CR_TRIO_HAS_STEAM
    if(State)
    {
        Discard(State->Action,State->Handle);
        State->Leave();
    }
#endif
    State.Reset();
}

void FPool::Tick()
{
#if CR_TRIO_HAS_STEAM
    if(State)State->Update();
#endif
}

int32 FPool::Found() const{return State?State->Count:0;}

bool FPool::Offline() const
{
#if CR_TRIO_HAS_STEAM
    return !Connected()||(State&&State->Fault);
#else
    return true;
#endif
}

bool FPool::Ready(CRTrioLan::FMatch& Out) const
{
    if(!State||State->ReadyAt<=0.||FPlatformTime::Seconds()<State->ReadyAt||Offline())return false;
    Out=State->Accepted;
    return true;
}
}
#undef CR_TRIO_HAS_STEAM

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace CRTrioSteam
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTrioSteamPacking,"CrashEscape.Workshop.TrioSteam",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FTrioSteamPacking::RunTest(const FString&)
{
    auto Make=[](std::initializer_list<int32> Sizes)
    {
        FParties P;
        uint64 Id=76561198000000000ull;
        for(int32 N:Sizes)P.Add(FParty{++Id,N,7777,FGuid::NewGuid().ToString(EGuidFormats::Digits)});
        return P;
    };
    const FString Key=FGuid::NewGuid().ToString(EGuidFormats::Digits);
    FParties Packed,Seats;
    TestEqual(TEXT("Three pairs cannot form two trios"),Arrange(Make({2,2,2}),Packed),4);
    TestEqual(TEXT("Five players wait"),Arrange(Make({2,2,1}),Packed),5);
    for(const auto& Active:{Make({3,3}),Make({3,2,1}),Make({3,1,1,1}),Make({1,1,1,1,1,1}),
                            Make({2,2,1,1}),Make({2,2,2,1,1})})
    {
        TestEqual(TEXT("All six seats assigned"),Arrange(Active,Packed),6);
        const FString Plan=Proposal(Key,Packed);
        FString Session;
        int32 Index=1;
        for(const auto& P:Packed)
        {
            CRTrioLan::FMatch M;
            TestTrue(TEXT("Peer validates plan"),Resolve(Plan,Active,P,Seats,M));
            TestEqual(TEXT("Host has first seat"),M.Own,Index==1);
            TestEqual(TEXT("First seat"),M.First,Index);
            if(Index==1)Session=M.Key;
            TestTrue(TEXT("Valid private key"),ValidKey(M.Key)&&M.Key!=Key&&!Plan.Contains(M.Key));
            TestFalse(TEXT("No public ticket"),Plan.Contains(P.Ticket));
            TestEqual(TEXT("Same match"),M.Key,Session);
            TestEqual(TEXT("Steam address"),M.Host,FString::Printf(TEXT("steam.%llu:7777"),Packed[0].Id));
            Index+=P.Count;
        }
        TestEqual(TEXT("Two teams"),Index,7);
    }
    FParties Source=Make({2,2,1,1});
    CRTrioLan::FMatch M;
    TestFalse(TEXT("Refuse to split a party"),Resolve(Proposal(Key,Source),Source,Source[0],Seats,M));
    Source=Make({3,3});
    const FString Old=Proposal(Key,Source);
    Source[1].Ticket=FGuid::NewGuid().ToString(EGuidFormats::Digits);
    TestFalse(TEXT("Old offer after requeue"),Resolve(Old,Source,Source[0],Seats,M));
    Source[1]=Source[0];
    TestFalse(TEXT("Duplicate host"),Resolve(Proposal(Key,Source),Source,Source[0],Seats,M));
    TestFalse(TEXT("Untrusted URL"),Resolve(Key+TEXT("|host?seat=1|other"),Source,Source[0],Seats,M));
    return true;
}
}
#endif
