#include "CRDerbyRooms.h"

#include "CRGame.h"
#include "CRConceptMainMenu.h"
#include "CRMenuArena.h"
#include "CRTrio.h"
#include "Engine/NetDriver.h"
#include "IPAddress.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/NetworkVersion.h"
#include "Misc/Parse.h"
#include "SocketSubsystem.h"
#include "Sockets.h"
#include "TimerManager.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

namespace CRDerbyRooms
{
namespace Detail
{
    // One-way announcements. A browser never transmits or answers a datagram.
    // The group, port and protocol are separate from the 3v3 reservation queue.
    constexpr uint32 GroupIP=0xEFFF4532u; // 239.255.69.50
    constexpr int32 DiscoveryPort=32749;
    constexpr int32 MaxRooms=24;
    constexpr int32 TitleLimit=40;
    constexpr double Expiry=3.0;
    constexpr int32 HeaderSize=13;
    constexpr int32 MaxBytes=HeaderSize+2*TitleLimit;
    constexpr uint32 Magic=0x43454401u; // CED v1
    using EArena=CRMenuArena::EChoice;

    bool LocalIP(uint32 IP)
    {
        return IP==0x7f000001u||(IP>>24)==10||(IP>>20)==0xac1||
            (IP>>16)==0xc0a8||(IP>>16)==0xa9fe;
    }
    bool ValidTitle(const FString& Title)
    {
        if(Title.IsEmpty()||Title.Len()>TitleLimit||Title.TrimStartAndEnd()!=Title)return false;
        for(int32 I=0;I<Title.Len();++I)
        {
            const uint32 C=uint32(Title[I]);
            if(C<32||(C>=127&&C<=159)||C==0x061c||(C>=0x200b&&C<=0x200f)||
                (C>=0x2028&&C<=0x202e)||(C>=0x2060&&C<=0x206f)||C==0xfeff||C>=0xfffe)return false;
            if(C>=0xd800&&C<=0xdbff)
            {
                if(++I>=Title.Len()||uint32(Title[I])<0xdc00||uint32(Title[I])>0xdfff)return false;
            }
            else if(C>=0xdc00&&C<=0xdfff)return false;
        }
        return true;
    }

    struct FRoom
    {
        FString Title;
        int32 GamePort=0;
        int32 Players=0;
        EArena Arena=EArena::Bowl;

        bool Valid() const
        {
            return GamePort>1023&&GamePort<=65535&&GamePort!=DiscoveryPort&&
                Players>0&&Players<CRMatchRoster::Capacity&&
                (Arena==EArena::Oval||Arena==EArena::Bowl||Arena==EArena::Workshop)&&ValidTitle(Title);
        }
    };
    // Big endian. A fixed header precedes at most 40 UTF-16 units. No address,
    // map URL, player identity, invitation code or options are ever transmitted.
    int32 Encode(const FRoom& Room,uint32 Version,uint8 (&Data)[MaxBytes])
    {
        if(!Room.Valid())return 0;
        int32 N=0;
        const auto Put32=[&](uint32 V){for(int I=3;I>=0;--I)Data[N++]=uint8(V>>(I*8));};
        const auto Put16=[&](uint16 V){Data[N++]=uint8(V>>8);Data[N++]=uint8(V);};
        Put32(Magic);Put32(Version);Put16(uint16(Room.GamePort));
        Data[N++]=uint8(Room.Arena);Data[N++]=uint8(Room.Players);Data[N++]=uint8(Room.Title.Len());
        for(int32 I=0;I<Room.Title.Len();++I)Put16(uint16(Room.Title[I]));
        return N;
    }
    bool Decode(const uint8* Data,int32 N,uint32 Version,FRoom& Out)
    {
        if(!Data||N<HeaderSize||N>MaxBytes)return false;
        const auto Get32=[&](int32 At){return (uint32(Data[At])<<24)|(uint32(Data[At+1])<<16)|
            (uint32(Data[At+2])<<8)|uint32(Data[At+3]);};
        const auto Get16=[&](int32 At){return (int32(Data[At])<<8)|int32(Data[At+1]);};
        if(Get32(0)!=Magic||Get32(4)!=Version||Data[12]==0||Data[12]>TitleLimit||
            HeaderSize+2*Data[12]!=N)return false;
        FRoom R;
        R.GamePort=Get16(8);R.Arena=EArena(Data[10]);R.Players=Data[11];
        for(int32 I=HeaderSize;I<N;I+=2)
        {
            const int32 C=Get16(I);
            if(!C)return false;
            R.Title.AppendChar(TCHAR(C));
        }
        if(!R.Valid())return false;
        Out=MoveTemp(R);
        return true;
    }

    struct FEntry
    {
        FString Address;
        FRoom Room;
        double LastSeen=0;
    };
    struct FList
    {
        TArray<FEntry> Entries;
        bool Receive(uint32 Sender,const uint8* Bytes,int32 Count,uint32 Version,double Now)
        {
            FRoom Room;
            if(!LocalIP(Sender)||!Decode(Bytes,Count,Version,Room))return false;
            // Do not accept a travel URL, even from a machine in the local network.
            const FString Address=FString::Printf(TEXT("%u.%u.%u.%u:%d"),Sender>>24,
                (Sender>>16)&255u,(Sender>>8)&255u,Sender&255u,Room.GamePort);
            for(auto& E:Entries)
            {
                if(E.Address!=Address)continue;
                E.LastSeen=Now;
                if(E.Room.Title==Room.Title&&E.Room.Arena==Room.Arena&&E.Room.Players==Room.Players)return false;
                E.Room=MoveTemp(Room);
                return true;
            }
            if(Entries.Num()>=MaxRooms)return false;
            Entries.Add(FEntry{Address,MoveTemp(Room),Now});
            return true;
        }
        bool Expire(double Now)
        {
            return Entries.RemoveAll([Now](const FEntry& E){return Now-E.LastSeen>=Expiry;})>0;
        }
        bool Live(const FString& Address,double Now) const
        {
            return Entries.ContainsByPredicate([&](const FEntry& E){return E.Address==Address&&Now-E.LastSeen<Expiry;});
        }
    };

    struct FChannel
    {
        FUniqueSocket Socket;
        TSharedPtr<FInternetAddr> Group;
        TSharedPtr<FInternetAddr> Source;
        uint32 Version=0;

        bool Open(bool bListener)
        {
            auto* Net=ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
            if(!Net)return false;
            const auto V4=FNetworkProtocolTypes::IPv4;
            auto Interface=Net->CreateInternetAddr(V4);
            FString BindIP;
            if(FParse::Value(FCommandLine::Get(),TEXT("MULTIHOME="),BindIP))
            {
                bool Valid=false;
                Interface->SetIp(*BindIP,Valid);
                if(!Valid)return false;
            }
            else
            {
                bool Any=false;
                uint32 IP=0;
                Net->GetLocalHostAddr(*GLog,Any)->GetIp(IP);
                Interface->SetIp(IP);
            }
            uint32 IP=0;Interface->GetIp(IP);
            if(!LocalIP(IP))return false;
            Group=Net->CreateInternetAddr(V4);
            Group->SetIp(GroupIP);Group->SetPort(DiscoveryPort);
            auto Bind=Net->CreateInternetAddr(V4);
            Bind->SetAnyAddress();Bind->SetPort(DiscoveryPort);
            Source=Net->CreateInternetAddr(V4);
            Socket=Net->CreateUniqueSocket(NAME_DGram,TEXT("Crash Escape derby rooms"),V4);
            if(!Socket||!Socket->SetReuseAddr(true)||!Socket->SetNonBlocking()||!Socket->Bind(*Bind))return false;
            Version=FNetworkVersion::GetLocalNetworkVersion();
            if(bListener)return Socket->JoinMulticastGroup(*Group,*Interface);
            if(!Socket->SetMulticastInterface(*Interface)||!Socket->SetMulticastTtl(1))return false;
            Socket->SetMulticastLoopback(true);
            return true;
        }
    };

    bool PublicLobby(const UWorld* W)
    {
        if(!W||W->GetNetMode()!=NM_ListenServer||CRTrio::Active(W))return false;
        const auto* Mode=W->GetAuthGameMode<ACRGameMode>();
        const auto* State=W->GetGameState<ACRGameState>();
        return Mode&&State&&!State->bOver&&State->bWaitingForHost&&
            UGameplayStatics::GetIntOption(Mode->OptionsString,TEXT("PublicDerby"),0)==1;
    }

    struct FBroadcaster : FChannel
    {
        FTimerHandle Handle;
        double Next=0.;
        void Pulse(ACRGameMode& Mode)
        {
            auto* W=Mode.GetWorld();
            if(!W)return;
            if(!PublicLobby(W))
            {
                W->GetTimerManager().ClearTimer(Handle);
                return;
            }
            const auto* State=W->GetGameState<ACRGameState>();
            const double Now=FPlatformTime::Seconds();
            if(State->RoomStartAt>0||Now<Next)return;
            Next=Now+.55;
            FRoom Room;
            Room.GamePort=W->URL.Port;
            if(auto* Driver=W->GetNetDriver())
                if(auto Local=Driver->GetLocalAddr();Local&&Local->GetPort()>0)Room.GamePort=Local->GetPort();
            Room.Arena=CRMenuArena::Active(*W);
            Room.Players=Mode.GetNumPlayers();
            Room.Title=ValidTitle(State->RoomTitle)?State->RoomTitle:FString(TEXT("Комната Crash Escape"));
            uint8 Data[MaxBytes];
            const int32 N=Encode(Room,Version,Data);
            if(N>0)
            {
                int32 Sent=0;
                Socket->SendTo(Data,N,Sent,*Group);
            }
        }
    };

    class SDerbyRooms final : public SCompoundWidget
    {
    public:
        SLATE_BEGIN_ARGS(SDerbyRooms) {}
        SLATE_END_ARGS()

        void Construct(const FArguments&,TFunction<void(FString)> InPick)
        {
            using namespace CRConceptMainMenu;
            Pick=MoveTemp(InPick);
            ChildSlot
            [
                SNew(SBox).WidthOverride(960).HeightOverride(450)
                [
                    SNew(SVerticalBox)
                    +SVerticalBox::Slot().AutoHeight()
                    [
                        SNew(SHorizontalBox)
                        +SHorizontalBox::Slot().FillWidth(1).Padding(18,0,0,0)[Caption(TEXT("КОМНАТА"),Gold)]
                        +SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(296)[Caption(TEXT("АРЕНА"),Gold)]]
                        +SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(180)[Caption(TEXT("ИГРОКИ"),Gold)]]
                    ]
                    +SVerticalBox::Slot().AutoHeight().Padding(0,12,0,6)
                    [SNew(SBox).HeightOverride(1)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(BurgundyEdge)]]
                    +SVerticalBox::Slot().FillHeight(1)
                    [
                        SNew(SOverlay)
                        +SOverlay::Slot()[SAssignNew(Rows,SScrollBox).AllowOverscroll(EAllowOverscroll::No)]
                        +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
                        [
                            SAssignNew(Empty,STextBlock).ColorAndOpacity(Cream).Font(DisplayFont(24))
                                .Text(FText::FromString(TEXT("Ищем комнаты в локальной сети…")))
                                .Visibility(EVisibility::HitTestInvisible)
                        ]
                    ]
                    +SVerticalBox::Slot().AutoHeight().Padding(0,14,0,0)
                    [
                        SAssignNew(Hint,STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",17))
                        .ColorAndOpacity(FLinearColor(.61f,.69f,.83f)).WrapTextAt(934.f)
                    ]
                ]
            ];
            if(!Channel.Open(true))
            {
                Channel.Socket.Reset();
                Empty->SetText(FText::FromString(TEXT("Локальная сеть недоступна")));
                Hint->SetText(FText::FromString(TEXT("Проверь подключение и открой поиск снова. Если знаешь код комнаты, выбери «Войти по коду».")));
                return;
            }
            Refresh();
            RegisterActiveTimer(.15f,FWidgetActiveTimerDelegate::CreateSP(this,&SDerbyRooms::Poll));
        }

    private:
        FChannel Channel;
        FList List;
        TFunction<void(FString)> Pick;
        TSharedPtr<SScrollBox> Rows;
        TSharedPtr<STextBlock> Empty;
        TSharedPtr<STextBlock> Hint;

        static TSharedRef<SWidget> Caption(const FString& Value,FLinearColor Color,int32 Size=16)
        {
            return SNew(STextBlock).Text(FText::FromString(Value)).ColorAndOpacity(Color)
                .Font(FCoreStyle::GetDefaultFontStyle("Bold",Size)).AutoWrapText(false)
                .OverflowPolicy(ETextOverflowPolicy::Ellipsis).Clipping(EWidgetClipping::ClipToBounds);
        }
        EActiveTimerReturnType Poll(double,float)
        {
            const double Now=FPlatformTime::Seconds();
            bool Changed=List.Expire(Now);
            // Bound CPU cost per frame and reject oversized packets, including a valid prefix.
            uint8 Data[MaxBytes+1];
            for(int32 I=0;I<48;++I)
            {
                int32 Read=0;
                if(!Channel.Socket->RecvFrom(Data,sizeof(Data),Read,*Channel.Source))break;
                if(Channel.Source->GetPort()!=DiscoveryPort)continue;
                uint32 IP=0;
                Channel.Source->GetIp(IP);
                Changed|=List.Receive(IP,Data,Read,Channel.Version,Now);
            }
            if(Changed)Refresh();
            return EActiveTimerReturnType::Continue;
        }
        FReply Choose(FString Address)
        {
            if(Pick&&List.Live(Address,FPlatformTime::Seconds()))Pick(MoveTemp(Address));
            return FReply::Handled();
        }
        void Refresh()
        {
            using namespace CRConceptMainMenu;
            const bool bEmpty=List.Entries.IsEmpty();
            Empty->SetVisibility(bEmpty?EVisibility::HitTestInvisible:EVisibility::Collapsed);
            Hint->SetText(FText::FromString(bEmpty?
                TEXT("Нет комнат? Создай открытую комнату в этой сети или попроси у ведущего код."):
                TEXT("Нажми на комнату, чтобы выбрать машину и пилота. Список обновляется автоматически.")));
            // Keep the order and scroll position stable across repeated announcements.
            Rows->ClearChildren();
            for(const auto& E:List.Entries)
            {
                auto Button=SNew(SButton).ButtonStyle(&CRMenuStyle::Flat()).ContentPadding(0)
                    .HAlign(HAlign_Fill).VAlign(VAlign_Fill)
                    .OnClicked(this,&SDerbyRooms::Choose,E.Address);
                const TWeakPtr<SButton> Weak=Button;
                Button->SetContent(SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                    .BorderBackgroundColor_Lambda([Weak]()
                    {
                        const auto B=Weak.Pin();
                        return B&&(B->IsHovered()||B->HasKeyboardFocus())?
                            FLinearColor(.052f,.076f,.128f,.98f):Deep;
                    }).Padding(FMargin(18,0,0,0)).VAlign(VAlign_Center)
                    [
                        SNew(SHorizontalBox)
                        +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,20,0)
                        [Caption(E.Room.Title,Cream,19)]
                        +SHorizontalBox::Slot().AutoWidth()
                        [SNew(SBox).WidthOverride(296)[Caption(CRMenuArena::Label(E.Room.Arena),Cream,17)]]
                        +SHorizontalBox::Slot().AutoWidth()
                        [SNew(SBox).WidthOverride(164)[Caption(FString::Printf(TEXT("%d / %d"),E.Room.Players,CRMatchRoster::Capacity),Gold,18)]]
                    ]);
                Rows->AddSlot().Padding(0,3)[SNew(SBox).HeightOverride(63)[Button]];
            }
        }
    };
}

void Advertise(ACRGameMode& Mode,bool bPublicDerby)
{
    if(!bPublicDerby||!Detail::PublicLobby(Mode.GetWorld()))return;
    const auto Host=MakeShared<Detail::FBroadcaster>();
    if(!Host->Open(false))return;
    // The timer is owned by this map. Socket lifetime ends with the waiting room.
    Mode.GetWorldTimerManager().SetTimer(Host->Handle,
        FTimerDelegate::CreateWeakLambda(&Mode,[Host,&Mode](){Host->Pulse(Mode);}),.55f,true,.1f);
}

FString Validate(const UWorld* World)
{
    if(!Detail::PublicLobby(World)||World->GetGameState<ACRGameState>()->RoomStartAt>0)
        return TEXT("Комната больше не ждёт игроков. Обнови поиск.");
    if(World->GetAuthGameMode<ACRGameMode>()->GetNumPlayers()>=CRMatchRoster::Capacity)
        return TEXT("В комнате уже нет свободных мест.");
    return {};
}

TSharedRef<SWidget> Browser(TFunction<void(FString)> Pick)
{
    return SNew(Detail::SDerbyRooms,MoveTemp(Pick));
}
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRDerbyRoomsPacketTest,"CrashEscape.DerbyRooms.Packet",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRDerbyRoomsPacketTest::RunTest(const FString& Parameters)
{
    using namespace CRDerbyRooms::Detail;
    // In-memory packets only. No sockets, requests, timers or travel.
    constexpr uint32 Version=0x20304050u;
    uint8 Data[MaxBytes]={};
    FRoom Good{TEXT("Вечернее дерби"),7781,4,EArena::Workshop};
    FRoom Result;
    const int32 Size=Encode(Good,Version,Data);
    TestTrue(TEXT("Encode"),Size>HeaderSize&&Size<=MaxBytes);
    if(Size<=HeaderSize||Size>MaxBytes)return false;
    TestTrue(TEXT("Decode"),Decode(Data,Size,Version,Result));
    TestEqual(TEXT("Unicode title"),Result.Title,Good.Title);
    TestEqual(TEXT("Port"),Result.GamePort,Good.GamePort);
    TestEqual(TEXT("Players"),Result.Players,Good.Players);
    TestTrue(TEXT("Map"),Result.Arena==Good.Arena);
    for(int32 N=0;N<Size;++N)
        TestFalse(TEXT("Reject truncation"),Decode(Data,N,Version,Result));
    TestFalse(TEXT("Reject trailing bytes"),Decode(Data,Size+1,Version,Result));
    TestFalse(TEXT("Reject oversized packets"),Decode(Data,MaxBytes+1,Version,Result));
    TestFalse(TEXT("Reject incompatible game version"),Decode(Data,Size,Version+1,Result));
    const auto Corrupt=[&](int32 At,uint8 Value,int32 Length=0)
    {
        const uint8 Old=Data[At];Data[At]=Value;
        const bool Ok=Decode(Data,Length>0?Length:Size,Version,Result);
        Data[At]=Old;return Ok;
    };
    TestFalse(TEXT("Different game"),Corrupt(0,0));
    TestFalse(TEXT("Protocol version"),Corrupt(3,255));
    TestFalse(TEXT("Invalid host port"),Corrupt(8,0));
    TestFalse(TEXT("Unknown map"),Corrupt(10,255));
    TestFalse(TEXT("Full lobby"),Corrupt(11,15));
    TestFalse(TEXT("Empty lobby"),Corrupt(11,0));
    TestFalse(TEXT("Invalid length"),Corrupt(12,TitleLimit+1));
    TestFalse(TEXT("Isolated surrogate"),Corrupt(HeaderSize,0xd8));
    auto Other=Good;
    Other.Title=FString::ChrN(TitleLimit+1,TCHAR('A'));
    TestEqual(TEXT("Limit outgoing title"),Encode(Other,Version,Data),0);
    Other.Title=FString::ChrN(TitleLimit,TCHAR('A'));
    TestEqual(TEXT("Maximum fits"),Encode(Other,Version,Data),MaxBytes);
    TestTrue(TEXT("Longest title"),Decode(Data,MaxBytes,Version,Result));
    TestFalse(TEXT("NUL in title"),Corrupt(HeaderSize+1,0,MaxBytes));
    TestFalse(TEXT("Newline in title"),Corrupt(HeaderSize+1,10,MaxBytes));
    TestFalse(TEXT("Empty title"),ValidTitle(TEXT("")));
    TestFalse(TEXT("Bidi override"),ValidTitle(TEXT("Lobby\u202e")));

    FList Rooms;
    constexpr uint32 Sender=0xc0a80102;
    Good.Title=TEXT("host?listen");
    const int32 N=Encode(Good,Version,Data);
    TestFalse(TEXT("Ignore nonlocal senders"),Rooms.Receive(0xcb007101u,Data,N,Version,0));
    TestTrue(TEXT("Local announcement"),Rooms.Receive(Sender,Data,N,Version,1));
    const FString Endpoint(TEXT("192.168.1.2:7781"));
    TestTrue(TEXT("Sender determines destination, never title"),Rooms.Live(Endpoint,1));
    TestFalse(TEXT("No duplicate after repeat"),Rooms.Receive(Sender,Data,N,Version,2));
    TestEqual(TEXT("One listing"),Rooms.Entries.Num(),1);
    TestFalse(TEXT("Keep fresh listing"),Rooms.Expire(1+Expiry));
    TestFalse(TEXT("Cannot select expired room"),Rooms.Live(Endpoint,2+Expiry));
    TestTrue(TEXT("Remove expired room"),Rooms.Expire(2+Expiry));
    for(uint32 I=0;I<MaxRooms+5;++I)Rooms.Receive(Sender+I,Data,N,Version,8);
    TestEqual(TEXT("Bound discovery cache"),Rooms.Entries.Num(),MaxRooms);
    return true;
}
#endif
