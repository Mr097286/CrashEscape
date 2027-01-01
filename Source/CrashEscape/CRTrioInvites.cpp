#include "CRTrioInvites.h"
#include "CRGame.h"
#include "CRTrioQueue.h"
#include "CRTrio.h"
#include "CRMovingFleetData.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"

#if PLATFORM_WINDOWS && defined(STEAM_SDK_VER)
THIRD_PARTY_INCLUDES_START
#include "steam/steam_api.h"
THIRD_PARTY_INCLUDES_END
#endif

namespace CRTrioInvites
{
static const TCHAR* Prefix=TEXT("-CRTrioFriend=");

// Rebuild the destination from the two validated numbers. The invite text
// itself must never be treated as a console command or a travel URL.
static bool ReadAddress(FString Code,uint64 Sender,FString& Out)
{
    Out.Reset();
    FString User,Port;
    if(!Code.Split(TEXT(":"),&User,&Port)||User.Len()!=17||Port.IsEmpty()||Port.Len()>5)return false;
    for(const TCHAR C:User+Port)if(C<'0'||C>'9')return false;
    const uint64 Id=FCString::Strtoui64(*User,nullptr,10);
    const int32 P=FCString::Atoi(*Port);
    if((Sender&&Id!=Sender)||P<=1023||P>65535||(Id>>32)!=0x01100001ULL||!(Id&0xffffffffull))return false;
    Out=FString::Printf(TEXT("steam.%llu:%d"),Id,P);
    return true;
}
}

struct FCRTrioInviteHandler
{
    FString Pending;
#if PLATFORM_WINDOWS && defined(STEAM_SDK_VER)
    CCallbackManual<FCRTrioInviteHandler,GameRichPresenceJoinRequested_t> Accepted;
    void OnAccepted(GameRichPresenceJoinRequested_t* Invite)
    {
        if(!Invite||!Invite->m_steamIDFriend.BIndividualAccount())return;
        FString Text=UTF8_TO_TCHAR(Invite->m_rgchConnect);
        if(Text.RemoveFromStart(CRTrioInvites::Prefix))
            CRTrioInvites::ReadAddress(Text,Invite->m_steamIDFriend.ConvertToUint64(),Pending);
    }
    void Start()
    {
        Accepted.Register(this,&FCRTrioInviteHandler::OnAccepted);
        FString Code;
        if(!FParse::Value(FCommandLine::Get(),CRTrioInvites::Prefix,Code)&&SteamApps())
        {
            char Args[1024]={};
            SteamApps()->GetLaunchCommandLine(Args,sizeof(Args));
            const FString Text=UTF8_TO_TCHAR(Args);
            FParse::Value(*Text,CRTrioInvites::Prefix,Code);
        }
        if(!Code.IsEmpty())CRTrioInvites::ReadAddress(Code,0,Pending);
    }
#endif
};
void UCRTrioInviteSession::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
#if PLATFORM_WINDOWS && defined(STEAM_SDK_VER)
    if(CRTrioQueue::Online())
    {
        Invites=MakeShared<FCRTrioInviteHandler>();
        Invites->Start();
    }
#endif
}
void UCRTrioInviteSession::Deinitialize()
{
    Invites.Reset();
    Super::Deinitialize();
}
void CRTrioInvites::Pump(ACRController& Local,int32 Vehicle)
{
    auto* GI=Local.GetGameInstance();
    auto* Session=GI?GI->GetSubsystem<UCRTrioInviteSession>():nullptr;
    if(!Session||!Session->Invites||Session->Invites->Pending.IsEmpty())return;
    if(!CRTrioQueue::Online())return;
    FString Host=MoveTemp(Session->Invites->Pending);
    if(CRMovingFleet::IsSelectable(Vehicle))Host+=FString::Printf(TEXT("?LoadoutCar=%d"),Vehicle);
    Local.ClientTravel(Host+TEXT("?TrioFriend=1"),TRAVEL_Absolute);
}
void CRTrioInvites::Open(ACRController& Host)
{
#if PLATFORM_WINDOWS && defined(STEAM_SDK_VER)
    auto* W=Host.GetWorld();
    if(!Host.HasAuthority()||!Host.IsLocalController()||!CRTrio::Active(W)||!CRTrioQueue::Available(W)||
        CRTrioQueue::Searching(W)||!CRTrioQueue::Online()||!SteamFriends()||!SteamUser()->BLoggedOn())return;
    const auto* S=W->GetGameState<ACRGameState>();
    if(S->MatchRoster.Num()>=3||S->RoomStartAt>0)return;
    const FString Invite=FString::Printf(TEXT("%s%llu:%d"),Prefix,SteamUser()->GetSteamID().ConvertToUint64(),W->URL.Port);
    SteamFriends()->ActivateGameOverlayInviteDialogConnectString(TCHAR_TO_UTF8(*Invite));
#endif
}
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRTrioInviteTest,"CrashEscape.Workshop.TrioInvitation",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRTrioInviteTest::RunTest(const FString&)
{
    FString Dest;
    constexpr uint64 Id=0x0110000100001234ULL;
    const FString Code=FString::Printf(TEXT("%llu:7777"),Id);
    TestTrue(TEXT("Friend address"),CRTrioInvites::ReadAddress(Code,Id,Dest));
    TestEqual(TEXT("SteamSockets host"),Dest,TEXT("steam.")+Code);
    TestTrue(TEXT("Cold launch"),CRTrioInvites::ReadAddress(Code,0,Dest));
    TestFalse(TEXT("Wrong sender"),CRTrioInvites::ReadAddress(Code,Id+1,Dest));
    TestFalse(TEXT("Extra travel options"),CRTrioInvites::ReadAddress(Code+TEXT("?listen"),Id,Dest));
    TestFalse(TEXT("Not a Steam host"),CRTrioInvites::ReadAddress(TEXT("127.0.0.1:7777"),0,Dest));
    return true;
}
#endif
