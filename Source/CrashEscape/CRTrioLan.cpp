#include "CRTrioLan.h"

#include "IPAddress.h"
#include "SocketSubsystem.h"
#include "Sockets.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace CRTrioLan
{
namespace Detail
{
    constexpr uint32 GroupIP=0xEFFF4531u; // administratively scoped 239.255.69.49
    constexpr uint32 Local=0x7f000001u;
    constexpr int32 Port=32748;
    constexpr double Pulse=.18,Expiry=2.7;
    constexpr uint32 Magic=0x43543301u; // CT3 + wire version
    constexpr int32 MaxRooms=48;
    bool ValidPort(int32 P){return P>1023&&P<=65535&&P!=Port;}
    bool LocalIP(uint32 IP)
    {
        return IP==Local||(IP>>24)==10||(IP>>20)==0xac1||(IP>>16)==0xc0a8||(IP>>16)==0xa9fe;
    }

    // Only numeric fields travel on the wire. The host address is always
    // taken from RecvFrom. No executable URL or display text is accepted.
    enum class EStep:uint8 { Looking, Offer, Accept, Commit, Leave };
    struct FPacket
    {
        FGuid Id;
        uint32 Serial=0;
        int32 Size=0,GamePort=0;
        EStep Step=EStep::Looking;
        FGuid Key;
        FGuid Seats[6];

        bool Has(const FGuid& Who) const
        {
            for(const auto& Seat:Seats)if(Seat==Who)return true;
            return false;
        }
        bool Same(const FPacket& Other) const
        {
            if(Key!=Other.Key)return false;
            for(int I=0;I<6;++I)if(Seats[I]!=Other.Seats[I])return false;
            return true;
        }
        void Clear()
        {
            Step=EStep::Looking;Key.Invalidate();
            for(auto& Seat:Seats)Seat.Invalidate();
        }
    };

    constexpr int32 Bytes=4+4+4+16*8;
    static void Encode(const FPacket& P,uint8* Out)
    {
        auto Put=[&](uint32 V){for(int I=0;I<4;++I)*Out++=uint8(V>>(I*8));};
        auto Guid=[&](const FGuid& G){for(int I=0;I<4;++I)Put(G[I]);};
        Put(Magic);Put(P.Serial);Put((uint32(P.GamePort)<<16)|(uint32(P.Size)<<8)|uint32(P.Step));
        Guid(P.Id);Guid(P.Key);for(const auto& G:P.Seats)Guid(G);
    }
    static bool Decode(const uint8* Data,int32 N,FPacket& P)
    {
        if(N!=Bytes)return false;
        auto Get=[&](){uint32 V=0;for(int I=0;I<4;++I)V|=uint32(*Data++)<<(I*8);return V;};
        auto Guid=[&](FGuid& G){for(int I=0;I<4;++I)G[I]=Get();};
        if(Get()!=Magic)return false;
        P.Serial=Get();
        const uint32 Header=Get();
        P.GamePort=Header>>16;P.Size=(Header>>8)&255;P.Step=EStep(Header&255);
        if(!P.Serial||!ValidPort(P.GamePort)||P.Size<1||P.Size>3||P.Step>EStep::Leave)return false;
        Guid(P.Id);Guid(P.Key);for(auto& G:P.Seats)Guid(G);
        if(!P.Id.IsValid())return false;
        if(P.Step==EStep::Looking||P.Step==EStep::Leave)
        {
            for(auto& G:P.Seats)if(G.IsValid())return false;
            return !P.Key.IsValid();
        }
        if(!P.Key.IsValid()||!P.Has(P.Id)||(P.Id==P.Seats[0])!=(P.Step!=EStep::Accept))return false;
        // A group occupies one uninterrupted run, wholly on a single side.
        for(int I=0;I<6;)
        {
            if(!P.Seats[I].IsValid())return false;
            for(int J=0;J<I;++J)if(P.Seats[J]==P.Seats[I])return false;
            int End=I+1;while(End<6&&P.Seats[End]==P.Seats[I])++End;
            if((End-1)/3!=I/3||(P.Seats[I]==P.Id&&End-I!=P.Size))return false;
            I=End;
        }
        return true;
    }

    struct FPeer
    {
        FPacket Ad;
        uint32 Source=0;
        double Last=0.;
    };
    struct FLobby
    {
        TMap<FGuid,FPeer> Others;
        FPacket Self;
        uint32 Address=0;
        double LockAt=0.,Changed=0.,Next=0.;
        FMatch Result;
        int32 Count=0;
        void Init(int32 N,int32 GamePort,uint32 IP)
        {
            Self.Id=FGuid::NewGuid();Self.Size=N;Self.GamePort=GamePort;
            Address=IP;Count=N;
        }
        void Receive(const FPacket& P,uint32 IP,double Now)
        {
            if(P.Id==Self.Id||!LocalIP(IP)||(IP==Local)!=(Address==Local)||
                (P.GamePort==Self.GamePort&&IP==Address))return;
            if(auto* Old=Others.Find(P.Id))
            {
                if(Old->Source!=IP||Old->Ad.GamePort!=P.GamePort||Old->Ad.Size!=P.Size||
                    Old->Ad.Serial>=P.Serial||Old->Ad.Step==EStep::Leave)return;
                if(P.Step==EStep::Leave)Changed=Now;
                *Old={P,IP,Now};
                return;
            }
            if(Others.Num()>=MaxRooms||P.Step==EStep::Leave||P.Step==EStep::Commit)return;
            for(const auto& It:Others)
                if(It.Value.Source==IP&&It.Value.Ad.GamePort==P.GamePort&&
                    It.Value.Ad.Step!=EStep::Leave&&Now-It.Value.Last<Expiry)return;
            Others.Add(P.Id,FPeer{P,IP,Now});Changed=Now;
        }

        // Every complete team is a triple, a duo plus a solo, or three
        // singles. Enumerating nine pairs of shapes avoids splitting a party
        // or getting stuck when three duos are waiting without a solo.
        bool Select(FGuid (&Dest)[6])
        {
            TArray<FGuid> Pool[4];
            Pool[Self.Size].Add(Self.Id);
            for(const auto& It:Others)if(It.Value.Ad.Step==EStep::Looking)
                Pool[It.Value.Ad.Size].Add(It.Key);
            for(auto& Bucket:Pool)Bucket.Sort();
            Count=Self.Size;
            // Keep the progress counter honest even if no full match exists.
            bool Fit[4][4]={};Fit[Self.Size][0]=true;
            for(int N=1;N<=3;++N)for(const auto& Id:Pool[N])if(Id!=Self.Id)
                for(int A=3;A>=0;--A)for(int B=3;B>=0;--B)if(Fit[A][B])
                {
                    if(A+N<=3){Fit[A+N][B]=true;Count=FMath::Max(Count,A+B+N);}
                    if(B+N<=3){Fit[A][B+N]=true;Count=FMath::Max(Count,A+B+N);}
                }
            const int32 Shapes[3][3]={{3,0,0},{2,1,0},{1,1,1}};
            bool Chosen=false;
            for(const auto& A:Shapes)for(const auto& B:Shapes)
            {
                FGuid Seats[6];
                int32 Used[4]={},At=0;
                for(int32 N:{A[0],A[1],A[2],B[0],B[1],B[2]})
                {
                    if(!N)continue;
                    if(!Pool[N].IsValidIndex(Used[N]))break;
                    const FGuid Id=Pool[N][Used[N]++];
                    for(int32 K=0;K<N;++K)Seats[At++]=Id;
                }
                if(At!=6)continue;
                // Sorting each side still leaves equal group IDs contiguous.
                for(int Base:{0,3})
                    for(int I=Base;I<Base+2;++I)for(int J=I+1;J<Base+3;++J)
                        if(Seats[J]<Seats[I])Swap(Seats[J],Seats[I]);
                if(Seats[3]<Seats[0])for(int I=0;I<3;++I)Swap(Seats[I],Seats[3+I]);
                bool Prefer=!Chosen;
                if(Chosen)for(int I=0;I<6;++I)
                    if(Seats[I]!=Dest[I]){Prefer=Seats[I]<Dest[I];break;}
                if(Prefer){for(int I=0;I<6;++I)Dest[I]=Seats[I];Chosen=true;}
            }
            return Chosen&&Dest[0]==Self.Id;
        }
        bool Eligible(const FPacket& Plan) const
        {
            for(int I=0;I<6;)
            {
                const FGuid& Id=Plan.Seats[I];
                const FPeer* Peer=Others.Find(Id);
                const FPacket* P=Id==Self.Id?&Self:Peer?&Peer->Ad:nullptr;
                if(!P||P->Step==EStep::Leave||P->Step==EStep::Commit||
                   (P->Step!=EStep::Looking&&!P->Same(Plan)))return false;
                int End=I+1;
                while(End<6&&Plan.Seats[End]==Id)++End;
                if(End-I!=P->Size)return false;
                I=End;
            }
            return true;
        }
        void Finish(uint32 IP,int32 GamePort)
        {
            Result.Host=FString::Printf(TEXT("%u.%u.%u.%u:%d"),IP>>24,(IP>>16)&255u,(IP>>8)&255u,IP&255u,GamePort);
            Result.Key=Self.Key.ToString(EGuidFormats::Digits);
            for(int I=0;I<6;++I)if(Self.Seats[I]==Self.Id){Result.First=I+1;break;}
            Result.Own=Result.First==1;
            Count=6;
        }
        void Advance(double Now)
        {
            if(Result.First)return;
            for(auto It=Others.CreateIterator();It;++It)
                if(Now-It.Value().Last>Expiry)It.RemoveCurrent();
            if(Self.Step==EStep::Accept)
            {
                const auto* Leader=Others.Find(Self.Seats[0]);
                if(Leader&&Leader->Ad.Same(Self)&&Leader->Ad.Step==EStep::Commit)
                {
                    Finish(Leader->Source,Leader->Ad.GamePort);return;
                }
                // A follower never accepts two simultaneous offers. Only
                // the offer's author can release it before the lease ends.
                if(Leader&&Leader->Ad.Same(Self)&&Leader->Ad.Step==EStep::Offer&&Now-LockAt<7.)return;
                Self.Clear();Changed=Now;Next=0.;
            }
            if(Self.Step==EStep::Offer)
            {
                if(!Eligible(Self)||Now-LockAt>4.5){Self.Clear();Changed=Now;Next=0.;}
                else
                {
                    for(auto& Id:Self.Seats)if(Id!=Self.Id)
                    {
                        const FPeer& Peer=Others.FindChecked(Id);
                        if(Peer.Ad.Step!=EStep::Accept||Now-Peer.Last>1.)return;
                    }
                    Self.Step=EStep::Commit;Next=0.;Finish(Address,Self.GamePort);
                    return;
                }
            }
            if(Self.Step!=EStep::Looking)return;
            const FPacket* Offer=nullptr;
            for(const auto& It:Others)
            {
                const auto& P=It.Value.Ad;
                if(P.Step==EStep::Offer&&P.Has(Self.Id)&&Eligible(P)&&(!Offer||P.Id<Offer->Id))Offer=&P;
            }
            if(Offer)
            {
                Self.Step=EStep::Accept;Self.Key=Offer->Key;
                for(int I=0;I<6;++I)Self.Seats[I]=Offer->Seats[I];
                Count=6;LockAt=Now;Next=0.;return;
            }
            FGuid Seats[6];
            if(Select(Seats)&&Now-Changed>.38)
            {
                Self.Step=EStep::Offer;Self.Key=FGuid::NewGuid();
                for(int I=0;I<6;++I)Self.Seats[I]=Seats[I];
                Count=6;LockAt=Now;Next=0.;
            }
        }
    };
}

struct FPool::FState : Detail::FLobby
{
    FUniqueSocket Socket;
    TSharedPtr<FInternetAddr> Group;
    TSharedPtr<FInternetAddr> Remote;
    bool Start(int32 N,int32 GamePort)
    {
        auto* Net=ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
        if(!Net||N<1||N>3||!Detail::ValidPort(GamePort))return false;
        const FName V4=FNetworkProtocolTypes::IPv4;
        auto Interface=Net->CreateInternetAddr(V4);
        FString BindIP;
        bool Valid=false;
        if(FParse::Value(FCommandLine::Get(),TEXT("MULTIHOME="),BindIP))
        {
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
        uint32 OwnIP=0;Interface->GetIp(OwnIP);
        if(!Detail::LocalIP(OwnIP))return false;
        Group=Net->CreateInternetAddr(V4);
        Group->SetIp(Detail::GroupIP);Group->SetPort(Detail::Port);
        auto Bind=Net->CreateInternetAddr(V4);
        Bind->SetAnyAddress();Bind->SetPort(Detail::Port);
        Remote=Net->CreateInternetAddr(V4);
        Socket=Net->CreateUniqueSocket(NAME_DGram,TEXT("Crash Escape Trio queue"),V4);
        if(!Socket||!Socket->SetReuseAddr(true)||!Socket->SetNonBlocking()||!Socket->Bind(*Bind)||
            !Socket->SetMulticastInterface(*Interface)||!Socket->JoinMulticastGroup(*Group,*Interface))
            return false;
        // The default IPv4 multicast TTL is 1. Bind explicitly to the requested
        // adapter, including loopback in local QA. Never use global broadcast.
        if(!Socket->SetMulticastTtl(1))return false;
        Socket->SetMulticastLoopback(true);
        Init(N,GamePort,OwnIP);
        return Send();
    }
    bool Send()
    {
        using namespace Detail;
        uint8 Data[Bytes];
        ++Self.Serial;Encode(Self,Data);
        int32 Sent=0;
        return Socket->SendTo(Data,sizeof(Data),Sent,*Group)&&Sent==Bytes;
    }
    void Poll()
    {
        using namespace Detail;
        const double Now=FPlatformTime::Seconds();
        // Drain a bounded amount per game frame; extra bytes prevent
        // oversized packets with a valid-looking prefix from being accepted.
        uint8 Data[Bytes+1];
        for(int I=0;I<96;++I)
        {
            int32 Read=0;
            if(!Socket->RecvFrom(Data,sizeof(Data),Read,*Remote))break;
            if(Remote->GetPort()!=Port)continue;
            FPacket Ad;
            if(!Decode(Data,Read,Ad))continue;
            uint32 IP=0;
            Remote->GetIp(IP);
            Receive(Ad,IP,Now);
        }
        if(!Result.First)Advance(Now);
        if(Now>=Next&&(!Result.First||(Result.Own&&Now-LockAt<10.)))
        {
            Send();Next=Now+Pulse;
        }
    }
};

FPool::FPool()=default;
FPool::~FPool(){Close();}
bool FPool::Open(int32 Size,int32 GamePort)
{
    Close();
    State=MakeUnique<FState>();
    if(State->Start(Size,GamePort))return true;
    State.Reset();
    return false;
}
void FPool::Close()
{
    if(!State)return;
    if(!State->Result.First)
    {
        State->Self.Clear();State->Self.Step=Detail::EStep::Leave;
        State->Send();State->Send();
    }
    else if(State->Result.Own)
    {
        State->Send();State->Send();State->Send();
    }
    State.Reset();
}
void FPool::Tick(){if(State)State->Poll();}
int32 FPool::Found() const{return State?State->Count:0;}
bool FPool::Ready(FMatch& Out) const
{
    if(!State||!State->Result.First){Out={};return false;}
    Out=State->Result;return true;
}
}


#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "HAL/PlatformProcess.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRLanQueueProtocol,"CrashEscape.Workshop.TrioLan.Protocol",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRLanQueueProtocol::RunTest(const FString&)
{
    using namespace CRTrioLan::Detail;
    auto Simulate=[&](TArray<int32> Groups,int Expected)
    {
        TArray<FLobby> Rooms;
        for(int I=0;I<Groups.Num();++I)
        {
            auto& L=Rooms.AddDefaulted_GetRef();L.Init(Groups[I],8000+I,Local);
            L.Self.Id=FGuid(I+1,0,0,1);
        }
        // Every third heartbeat is lost to different receivers. Confirming
        // a plan cannot rely on ordered or lossless packet delivery.
        for(int T=0;T<26;++T)
        {
            const double Now=T*.18;
            for(int I=0;I<Rooms.Num();++I)
            {
                auto& Packet=Rooms[I].Self;
                ++Packet.Serial;
                uint8 Data[Bytes];Encode(Packet,Data);
                FPacket Received;
                if(!TestTrue(TEXT("Packet round trip"),Decode(Data,Bytes,Received)))return;
                for(int J=0;J<Rooms.Num();++J)
                    if((T+I+J)%3)Rooms[J].Receive(Received,Local,Now);
            }
            for(auto& L:Rooms)L.Advance(Now);
        }
        int Total=0,Hosts=0,Mask=0;
        FString Key,Address;
        for(const auto& L:Rooms)
        {
            const auto& R=L.Result;
            if(!R.First)continue;
            if(Key.IsEmpty()){Key=R.Key;Address=R.Host;}
            TestTrue(TEXT("Every party agreed on the same host and key"),R.Key.Len()==32&&R.Key==Key&&R.Host==Address);
            TestTrue(TEXT("Existing group stays together"),(R.First-1)/3==(R.First+L.Self.Size-2)/3);
            if(R.Own){++Hosts;TestEqual(TEXT("Host keeps the first slots"),R.First,1);}
            for(int I=0;I<L.Self.Size;++I)Mask|=1<<(R.First-1+I);
            Total+=L.Self.Size;
        }
        TestEqual(TEXT("Only complete crews advance"),Total,Expected);
        TestEqual(TEXT("One owner per match"),Hosts,Expected?1:0);
        TestEqual(TEXT("Seats assigned exactly once"),Mask,Expected?63:0);
    };
    Simulate({1,1,1,1,1,1},6);
    Simulate({3,3},6);
    Simulate({1,2,2,1},6);
    Simulate({1,1,1,3},6);
    Simulate({2,3,1},6);
    Simulate({2,2,2},0);
    Simulate({2,2,2,3,3},6);
    Simulate({3,2},0);

    FLobby Single,Team;
    Single.Init(3,7999,Local);Team.Init(3,8001,Local);
    Single.Self.Id=FGuid(1,1,1,1);Team.Self.Id=FGuid(2,2,2,2);
    Team.Self.Serial=1;
    Single.Receive(Team.Self,Local,0.);
    Single.Advance(1.);
    TestTrue(TEXT("No auto-commit without an acknowledgement"),Single.Self.Step==EStep::Offer&&!Single.Result.First);
    FPacket Stale=Team.Self;
    Team.Self.Serial=2;Team.Self.Step=EStep::Leave;
    Single.Receive(Team.Self,Local,1.1);Single.Receive(Stale,Local,1.2);Single.Advance(1.3);
    TestTrue(TEXT("Withdrawn offer cannot be replayed"),Single.Count==3&&!Single.Result.First);
    Single.Advance(4.);
    TestTrue(TEXT("Stale records expire"),Single.Others.IsEmpty());
    Single.Receive(Stale,0x01010101u,4.2);
    TestTrue(TEXT("Reject unrelated address"),Single.Others.IsEmpty());
    uint8 Packet[Bytes];Encode(Stale,Packet);
    FPacket Copy;
    TestFalse(TEXT("Reject truncated payload"),Decode(Packet,Bytes-1,Copy));
    Packet[0]^=1;
    TestFalse(TEXT("Reject unrelated protocol"),Decode(Packet,Bytes,Copy));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRLanQueueLoopback,"CrashEscape.Workshop.TrioLan.Loopback",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRLanQueueLoopback::RunTest(const FString&)
{
    using namespace CRTrioLan;
    FString BindIP;
    if(!FParse::Value(FCommandLine::Get(),TEXT("MULTIHOME="),BindIP)||BindIP!=TEXT("127.0.0.1"))
    {
        AddInfo(TEXT("Socket probe requires -MULTIHOME=127.0.0.1 to stay local."));
        return true;
    }
    FPool Rooms[4];
    constexpr int Sizes[]={2,1,2,1};
    for(int I=0;I<4;++I)
        if(!TestTrue(TEXT("Open loopback multicast"),Rooms[I].Open(Sizes[I],20500+I)))return false;
    const double Deadline=FPlatformTime::Seconds()+5.;
    FMatch R[4];
    int32 Ready=0;
    do
    {
        Ready=0;
        for(int I=0;I<4;++I){Rooms[I].Tick();Ready+=int32(Rooms[I].Ready(R[I]));}
        if(Ready<4)FPlatformProcess::Sleep(.01f);
    }while(Ready<4&&FPlatformTime::Seconds()<Deadline);
    int Hosts=0,Mask=0;
    for(int I=0;I<4;++I)
    {
        if(!TestTrue(TEXT("Every room got a local assignment"),R[I].First>0&&R[I].Host.StartsWith(TEXT("127.0.0.1:"))))continue;
        TestTrue(TEXT("All multicast clients agree"),R[I].Key==R[0].Key&&R[I].Host==R[0].Host);
        Hosts+=int(R[I].Own);
        for(int N=0;N<Sizes[I];++N)Mask|=1<<(R[I].First-1+N);
        TestTrue(TEXT("Pair stays on one side"),(R[I].First-1)/3==(R[I].First+Sizes[I]-2)/3);
    }
    AddInfo(FString::Printf(TEXT("CR_TRIO_LAN_LOOPBACK groups=%d hosts=%d seat_mask=%d"),Ready,Hosts,Mask));
    TestEqual(TEXT("All parties ready"),Ready,4);
    TestEqual(TEXT("Exactly one coordinator"),Hosts,1);
    TestEqual(TEXT("All six seats"),Mask,63);
    for(auto& Room:Rooms){Room.Close();TestEqual(TEXT("Release session"),Room.Found(),0);}
    return true;
}
#endif
