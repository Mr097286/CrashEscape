#include "CRGame.h"
#include "CRTrio.h"
#include "CRTrioQueue.h"
#include "CRWorkshopStart.h"
#include "AIController.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerState.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"

void CRMatchRosterQA(UWorld* W)
{
#if !UE_BUILD_SHIPPING
    if(!GIsEditor&&FParse::Param(FCommandLine::Get(),TEXT("CRTrioSearchCheck")))
    {
        auto* S=W->GetGameState<ACRGameState>();if(!S)return;
        auto* C=Cast<ACRController>(W->GetFirstPlayerController());
        auto* D=C?Cast<ACRDriver>(C->GetPawn()):nullptr;
        static double Began=FPlatformTime::Seconds(),Done=0;
        static bool ReadySent=false,Submitted=false;
        if(Done>0.){if(FPlatformTime::Seconds()>Done)FPlatformMisc::RequestExit(false);return;}
        if(FPlatformTime::Seconds()-Began>100.)
        {
            UE_LOG(LogTemp,Error,TEXT("CR_SEARCH_CHECK timeout size=%d search=%d status=%s"),S->MatchRoster.Num(),CRTrioQueue::Searching(W),*CRTrioQueue::Status(W));
            FPlatformMisc::RequestExitWithStatus(false,1);return;
        }
        if(!D||!CRTrio::Active(W)||S->MatchRoster.Num()==0)return;
        if(S->bWaitingForHost)
        {
            if(CRTrioQueue::Searching(W)||S->RoomStartAt>0)return;
            int32 Size=0;FParse::Value(FCommandLine::Get(),TEXT("CRPartySize="),Size);
            if(!Size)return;
            if(!ReadySent){C->ServerToggleRoomReady();ReadySent=true;}
            if(S->HasAuthority()&&!Submitted&&S->MatchRoster.Num()==Size&&
                !S->MatchRoster.ContainsByPredicate([](const FCRMatchParticipant& Entry){return !Entry.bReady;}))
            {Submitted=true;CRTrioQueue::Toggle(C);}
            return;
        }
        if(S->MatchRoster.Num()!=6||!D->Vehicle)return;
        int32 Mask=0;
        for(const auto& P:S->MatchRoster)
        {
            if(P.bBot||!P.bInVehicle||!CRTrio::TeamForId(P.Id))return;
            Mask|=1<<P.Id;
        }
        if(FParse::Param(FCommandLine::Get(),TEXT("CRTrioTomatoNet")))
        {
            static bool Placed=false,Thrown=false;
            const float T=S->GetServerWorldTimeSeconds()-S->StartTime;
            if(S->HasAuthority()&&!Placed&&T>.1f)
            {
                for(TActorIterator<ACRDriver> It(W);It;++It)
                    if(It->Vehicle&&(It->MinimapId==1||It->MinimapId==4))
                    {
                        const bool First=It->MinimapId==1;
                        It->Vehicle->SetActorLocationAndRotation(FVector(First?-1270:1270,0,150),FRotator(0,First?0:180,0),false,nullptr,ETeleportType::TeleportPhysics);
                        It->Vehicle->ShieldUntil=0;
                    }
                Placed=true;
            }
            if(S->HasAuthority()&&!Thrown&&T>.6f)
            {
                for(TActorIterator<ACRDriver> It(W);It;++It)if(It->MinimapId==1)
                {
                    It->HeldAbility=ECRPickupKind::Tomato;It->SharedAbilityReady=It->AbilityReady=0;
                    It->ActivateAbilitySlot(0,FVector(1270,0,80));
                    Thrown=It->HeldAbility==ECRPickupKind::None;
                }
            }
            if(T<2.1f)return;
            if(S->HasAuthority())for(TActorIterator<ACRDriver> It(W);It;++It)
                if((It->MinimapId==4)!=(It->TomatoUntil>It->Time()))
                {UE_LOG(LogTemp,Error,TEXT("CR_TOMATO_NET_FAILED impact victim=%d"),It->MinimapId);FPlatformMisc::RequestExitWithStatus(false,1);return;}
        }
        UE_LOG(LogTemp,Display,TEXT("CR_SEARCH_CHECK seat=%d side=%d mask=%d host=%d"),int(D->MinimapId),CRTrio::Side(D),Mask,S->HasAuthority());
        Done=FPlatformTime::Seconds()+(S->HasAuthority()?7.:4.);
        return;
    }
    if(!GIsEditor&&FParse::Param(FCommandLine::Get(),TEXT("CRTrioPartyCheck")))
    {
        auto* State=W->GetGameState<ACRGameState>();if(!State)return;
        auto* Local=Cast<ACRController>(W->GetFirstPlayerController());
        auto* Me=Local?Cast<ACRDriver>(Local->GetPawn()):nullptr;
        static bool Ready=false,Countdown=false;
        static double DoneAt=0.;
        if(DoneAt>0.)
        {
            if(FPlatformTime::Seconds()>DoneAt)FPlatformMisc::RequestExit(false);
            return;
        }
        if(W->GetTimeSeconds()>52.f)
        {
            UE_LOG(LogTemp,Error,TEXT("CR_PARTY_CHECK timeout roster=%d ready=%d countdown=%d"),State->MatchRoster.Num(),int(Ready),int(Countdown));
            FPlatformMisc::RequestExitWithStatus(false,1);return;
        }
        if(!Me||!Local->IsLocalController()||!CRTrio::Active(W)||!CRTrio::Side(Me))return;
        if(State->bWaitingForHost)
        {
            if(!Ready){Ready=true;Local->ServerToggleRoomReady();return;}
            if(State->HasAuthority()&&!Countdown&&State->MatchRoster.Num()==3&&
                !State->MatchRoster.ContainsByPredicate([](const FCRMatchParticipant& Entry){return !Entry.bReady;}))
            {
                Countdown=true;Local->ServerScheduleRoomStart();
            }
            return;
        }
        if(State->MatchRoster.Num()!=6||!Me->Vehicle||!Ready)return;
        uint32 People=0,Bots=0;int Seats=0;
        for(const auto& Row:State->MatchRoster)
        {
            if(!CRTrio::TeamForId(Row.Id))return;
            (Row.bBot?Bots:People)|=1u<<Row.Id;
            Seats+=Row.bInVehicle;
        }
        if(Seats!=6)return;
        const int32 Slot=CRTrio::GridSlot(Me->MinimapId);
        const double Offset=FVector::Dist2D(CRWorkshopStart::Slot(Slot).GetLocation(),Me->Vehicle->GetActorLocation());
        const bool OK=People==14&&Bots==112&&CRTrio::Side(Me)==1&&Offset<100.;
        UE_LOG(LogTemp,Display,TEXT("CR_PARTY_CHECK ok=%d local_seat=%d people_mask=%u bot_mask=%u seated=%d offset=%.1f"),
            int(OK),Me->MinimapId,People,Bots,Seats,Offset);
        if(!OK){FPlatformMisc::RequestExitWithStatus(false,1);return;}
        DoneAt=FPlatformTime::Seconds()+(State->HasAuthority()?4.:2.);
        return;
    }
    const bool Net=FParse::Param(FCommandLine::Get(),TEXT("CRRosterNet")),Visual=FParse::Param(FCommandLine::Get(),TEXT("CRRosterVisual"));
    if(!Net&&!Visual)return;
    auto* S=W->GetGameState<ACRGameState>();if(!S)return;
    auto* PC=Cast<ACRController>(W->GetFirstPlayerController());auto* D=PC?Cast<ACRDriver>(PC->GetPawn()):nullptr;
    const float Now=W->GetTimeSeconds();static int Stage=0;static float At=0;
    auto Fail=[](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_ROSTER_QA_FAILED %s"),Why);FPlatformMisc::RequestExitWithStatus(false,1);};
    auto Key=[PC](EInputEvent E){PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Tab,E,1.f));};
    if(Visual)
    {
        if(!PC||!D)return;
        if(Stage==0&&Now>5)
        {
            PC->PlayerState->SetPlayerName(TEXT("Игрок"));S->EndTime=Now+500;
            int I=0;for(TActorIterator<ACRDriver> It(W);It;++It)if(It->bBot&&!It->IsA<ACRMonkey>())
            {It->StaggerUntil=Now+100;if(I++==0){It->bReplacementBot=true;It->ParticipantName=TEXT("Турбо Кот");}else if(I==2){It->bDead=true;It->HumanHealth=0;}}
            S->UpdateMatchRoster();if(S->MatchRoster.Num()!=15){Fail(TEXT("visual roster count"));return;}
            Key(IE_Pressed);Stage=1;At=Now;
        }
        if(Stage==1&&Now>At+.5f)
        {
            if(!PC->IsRosterVisible()){Fail(TEXT("Tab did not open"));return;}
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir()/TEXT("QA/MatchRoster-2026-10-15/participants-in-game.png"),true,false);Stage=2;At=Now;
        }
        if(Stage==2&&Now>At+1)
        {
            Key(IE_Released);Stage=3;At=Now;
        }
        if(Stage==3&&Now>At+.3f)
        {
            if(PC->IsRosterVisible()){Fail(TEXT("Tab did not close"));return;}
            UE_LOG(LogTemp,Display,TEXT("CR_ROSTER_VISUAL_OK rows=15 tab_input=1 screenshot=1"));FPlatformMisc::RequestExitWithStatus(false,0);
        }
        return;
    }
    if(Now>100){Fail(TEXT("network timeout"));return;}
    if(W->GetNetMode()==NM_Client)
    {
        if(!PC||!D||!PC->PlayerState)return;
        FString Role;FParse::Value(FCommandLine::Get(),TEXT("CRRosterRole="),Role);
        const FString Name=Role==TEXT("leave")?TEXT("Турбо Кот [RU]"):Role==TEXT("late")?TEXT("Late Driver"):TEXT("Observer");
        if(Stage==0){PC->ServerPlatformName(Name);Stage=1;At=Now;}
        if(Stage==1&&Now-At>3){PC->ServerPlatformName(Name);At=Now;}
        if(Stage==1&&S->MatchRoster.Num()==15)
        {
            bool Named=false;for(const auto& R:S->MatchRoster)Named|=R.Id==D->MinimapId&&R.Name==Name&&!R.bBot;
            if(!Named){if(Now-At>3)PC->ServerPlatformName(Name);return;}
            Key(IE_Pressed);Stage=2;At=Now;
        }
        if(Stage==2&&Now>At+.5f)
        {
            if(!PC->IsRosterVisible()){Fail(TEXT("network Tab input"));return;}
            Key(IE_Released);Stage=20;At=Now;
        }
        if(Stage==20&&Now>At+.3f)
        {
            if(PC->IsRosterVisible()){Fail(TEXT("network Tab release"));return;}
            UE_LOG(LogTemp,Display,TEXT("CR_ROSTER_CLIENT_READY role=%s rows=15 own_name=1 tab=1"),*Role);Stage=3;At=Now;
        }
        if(Stage==3&&Role==TEXT("leave")&&D->Vehicle&&Now-At>2)
        {UE_LOG(LogTemp,Display,TEXT("CR_ROSTER_CLIENT_DISCONNECT car=1 hp=%.1f"),D->HumanHealth);FPlatformMisc::RequestExitWithStatus(false,0);Stage=4;}
        if(Stage==3&&Role==TEXT("observe"))
        {
            int Humans=0;bool Replaced=false;for(const auto& R:S->MatchRoster){Humans+=!R.bBot&&R.bConnected;Replaced|=R.Name==TEXT("Турбо Кот [RU]")&&R.bReplacement&&R.bBot;}
            if(Replaced&&Humans==1&&S->MatchRoster.Num()==15){UE_LOG(LogTemp,Display,TEXT("CR_ROSTER_OBSERVER_OK replacement_name=1 people=1 bots=14 rows=15"));Stage=4;}
        }
        return;
    }
    static TWeakObjectPtr<ACRDriver> Leaver;static TWeakObjectPtr<ACRVehicle> Car;static int SavedId=0;static FVector Start;
    if(Stage==0)
    {
        ACRDriver* Found=nullptr;bool Observer=false;
        for(TActorIterator<ACRDriver> It(W);It;++It)if(It->IsPlayerControlled())
        {const FString Name=CRMatchRoster::NameFor(*It);if(Name==TEXT("Турбо Кот [RU]"))Found=*It;Observer|=Name==TEXT("Observer");}
        if(!Found||!Observer)return;
        auto* GM=W->GetAuthGameMode<ACRGameMode>();GM->StartRoomMatch();S->UpdateMatchRoster();
        if(S->MatchRoster.Num()!=15){Fail(TEXT("server autofill count"));return;}
        for(TActorIterator<ACRDriver> It(W);It;++It)if(It->bBot)It->StaggerUntil=Now+100;
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Car=W->SpawnActor<ACRVehicle>(FVector(-4000,0,110),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Muscle);Car->ParkOnGround();
        Found->SetActorLocation(Car->GetActorLocation()+FVector(0,-260,65));
        if(!Found->Enter(Car.Get())){Fail(TEXT("network fixture entry"));return;}
        Found->HumanHealth=61;Car->Health=97;Found->HeldAbility=ECRPickupKind::Rocket;Found->SecondaryAbility=ECRPickupKind::Shield;
        Found->AbilityReady=Now+90;Found->SecondaryAbilityReady=Now+90;Found->StaggerUntil=Now+90;Found->ProtectedUntil=Now+90;
        Found->ForceNetUpdate();Car->ForceNetUpdate();Leaver=Found;SavedId=Found->MinimapId;
        UE_LOG(LogTemp,Display,TEXT("CR_ROSTER_SERVER_FILLED people=2 bots=13 rows=15"));Stage=1;
    }
    if(Stage==1&&Leaver.IsValid()&&Leaver->bReplacementBot)
    {
        S->UpdateMatchRoster();auto* L=Leaver.Get();
        const bool Good=Car.IsValid()&&L->Vehicle==Car&&Car->Driver==L&&L->GetController()&&L->GetController()->IsA<AAIController>()&&
            L->HumanHealth==61&&Car->Health==97&&L->HeldAbility==ECRPickupKind::Rocket&&L->SecondaryAbility==ECRPickupKind::Shield&&
            L->MinimapId==SavedId&&L->ParticipantName==TEXT("Турбо Кот [RU]")&&S->MatchRoster.Num()==15;
        if(!Good){Fail(TEXT("disconnect state preservation"));return;}
        L->StaggerUntil=0;Start=Car->GetActorLocation();At=Now;Stage=2;
        UE_LOG(LogTemp,Display,TEXT("CR_ROSTER_SERVER_TAKEOVER pawn_same=1 car_same=1 health_same=1 inventory_same=1 id_same=1"));
    }
    if(Stage==2&&Now-At>3)
    {
        if(!Car.IsValid()||FVector::Dist2D(Start,Car->GetActorLocation())<50){if(Now-At>15)Fail(TEXT("replacement bot did not drive"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_ROSTER_SERVER_DRIVING distance=%.1f"),FVector::Dist2D(Start,Car->GetActorLocation()));Stage=3;At=Now;
    }
    if(Stage==3)
    {
        S->UpdateMatchRoster();int Humans=0;bool Late=false;for(const auto& R:S->MatchRoster){Humans+=!R.bBot&&R.bConnected;Late|=R.Name==TEXT("Late Driver")&&!R.bBot;}
        if(Late&&Humans==2)
        {
            if(S->MatchRoster.Num()!=15){Fail(TEXT("late join exceeded capacity"));return;}
            Stage=4;At=Now;
        }
    }
    if(Stage==4&&Now-At>5)
    {
        UE_LOG(LogTemp,Display,TEXT("CR_ROSTER_NETWORK_OK fill=1 takeover=1 late_join=1 people=2 bots=13 rows=15"));Stage=5;
        FPlatformMisc::RequestExitWithStatus(false,0);
    }
#endif
}
