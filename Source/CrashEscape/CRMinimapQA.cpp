#include "CRMinimap.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "Layout/Children.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"

namespace
{
TSharedPtr<SCRMinimap> FindMap(TSharedPtr<SWidget> Widget)
{
    if(!Widget)return nullptr;
    if(Widget->GetTypeAsString()==TEXT("SCRMinimap"))return StaticCastSharedPtr<SCRMinimap>(Widget);
    auto* C=Widget->GetChildren();for(int32 I=0;I<C->Num();++I)if(auto M=FindMap(C->GetChildAt(I)))return M;
    return nullptr;
}
}

void CRMinimapNetServerQA(ACRGameState* S)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRMinimapNetQA"))||S->GetNetMode()!=NM_DedicatedServer)return;
    auto* W=S->GetWorld();static TWeakObjectPtr<ACRDriver> Far;static float Started=-1;const float Now=W->GetTimeSeconds();
    bool HasPlayer=false;for(TActorIterator<ACRDriver> It(W);It;++It)HasPlayer|=It->IsPlayerControlled();
    if(Started<0&&HasPlayer)
    {
        Started=Now;FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Far=W->SpawnActor<ACRDriver>(FVector(50000,50000,500),FRotator::ZeroRotator,P);W->SpawnActor<AAIController>()->Possess(Far.Get());
        Far->bBot=true;Far->SetActorTickEnabled(false);Far->GetCharacterMovement()->DisableMovement();Far->SetActorEnableCollision(false);Far->SetNetCullDistanceSquared(10000);Far->bAlwaysRelevant=false;
        UE_LOG(LogTemp,Display,TEXT("CR_MINIMAP_NET_SERVER far participant spawned beyond actor relevancy"));
    }
    if(Far.IsValid())
    {
        const float Elapsed=Now-Started;
        Far->SetActorLocationAndRotation(FVector(50000+Elapsed*700,50000,500),FRotator(0,Elapsed*30,0));
        if(Elapsed>13){Far->bDead=true;Far->HumanHealth=0;}
    }
#endif
}

void CRMinimapQA(ACRController* PC,TSharedPtr<SWidget> HUD)
{
#if !UE_BUILD_SHIPPING
    const bool Net=FParse::Param(FCommandLine::Get(),TEXT("CRMinimapNetQA"));
    if(!Net&&!FParse::Param(FCommandLine::Get(),TEXT("CRMinimapQA")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());auto* S=W->GetGameState<ACRGameState>();if(!D||!S)return;
    const float Now=W->GetTimeSeconds();static int Stage=0;static float At=0;static FVector Start=FVector::ZeroVector;static TWeakObjectPtr<ACRVehicle> Car;
    static TArray<SCRMinimap::FMarker> Initial;static int32 RemovedId=0;
    auto Fail=[&](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_MINIMAP_QA_FAILED %s stage=%d"),Why,Stage);Stage=99;FPlatformMisc::RequestExitWithStatus(false,1);};
    if(Net)
    {
        if(PC->HasAuthority())return;
        const auto* Entry=S->MinimapFrame.Participants.FindByPredicate([&](const auto& P){return P.Id!=D->MinimapId&&P.Position.X>40000;});
        if(Stage==0&&Entry){Start=Entry->Position;RemovedId=Entry->Id;At=Now;Stage=1;}
        if(Stage==1&&Now-At>2)
        {
            if(!Entry||Entry->Position.X<Start.X+700){Fail(TEXT("distant participant is not moving in replicated roster"));return;}
            for(TActorIterator<ACRDriver> It(W);It;++It)if(It->MinimapId==RemovedId){Fail(TEXT("network QA did not exercise actor irrelevancy"));return;}
            UE_LOG(LogTemp,Display,TEXT("CR_MINIMAP_NET_MOVEMENT_OK distant actor absent, position updated %.0f cm"),Entry->Position.X-Start.X);Stage=2;
        }
        if(Stage==2&&!Entry&&Now-At>6){UE_LOG(LogTemp,Display,TEXT("CR_MINIMAP_NET_OK replicated movement and death removal"));Stage=99;FPlatformMisc::RequestExitWithStatus(false,0);}
        if(Now>45&&Stage!=99)Fail(TEXT("network timeout"));return;
    }
    auto Map=FindMap(HUD);if(!Map){if(Now>10)Fail(TEXT("HUD has no minimap widget"));return;}
    auto Key=[&](FKey K,bool Press){PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Press?IE_Pressed:IE_Released,Press?1.f:0.f));};
    auto Shot=[&](const TCHAR* Name){int32 X,Y;PC->GetViewportSize(X,Y);FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/Minimap-2026-10-14"),FString::Printf(TEXT("%dx%d-%s.png"),X,Y,Name)),true,false);};
    if(Stage==0&&Now>6)
    {
        D->ProtectedUntil=Now+100;S->EndTime=Now+300;
        if(D->Vehicle)D->ExitVehicle(false);
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Car=W->SpawnActor<ACRVehicle>(FVector(-2400,-1000,100),FRotator(0,25,0),P);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,-260,80));if(!D->Enter(Car.Get())){Fail(TEXT("enter car"));return;}
        Stage=1;At=Now;
    }
    if(Stage==1&&Now-At>1)
    {
        const auto& Geo=Map->MapGeometry();if(Geo.Bowls<1||Geo.Roads<5||Geo.Bridges<1){Fail(TEXT("actual level geography missing"));return;}
        if(Map->VisibleParticipants().Num()<8){Fail(TEXT("missing live bots"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_MINIMAP_GEOMETRY bowls=%d roads=%d bridges=%d triangles=%d widget=%s"),Geo.Bowls,Geo.Roads,Geo.Bridges,Geo.Triangles.Num(),*Map->GetCachedGeometry().GetAbsoluteSize().ToString());
        Initial=Map->VisibleParticipants();Start=Car->GetActorLocation();Shot(TEXT("driving-start"));Key(EKeys::W,true);At=Now;Stage=2;
    }
    if(Stage==2&&Now-At>2){Key(EKeys::D,true);Stage=3;}
    if(Stage==3&&Now-At>3.5f)
    {
        Key(EKeys::W,false);Key(EKeys::D,false);
        if(FVector::Dist2D(Start,Car->GetActorLocation())<400){Fail(TEXT("real driving did not move self"));return;}
        if(FVector::Dist2D(Map->CenterPosition(),Car->GetActorLocation())>250){Fail(TEXT("minimap not following vehicle"));return;}
        int Moving=0;for(const auto& M:Map->VisibleParticipants())if(const auto* Old=Initial.FindByPredicate([&](const auto& P){return P.Id==M.Id;});Old&&FVector::Dist2D(Old->Position,M.Position)>100)++Moving;
        if(Moving<3){Fail(TEXT("live bot marker motion missing"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_MINIMAP_MOTION_OK car_distance=%.0f moving_bots=%d visible=%d"),FVector::Dist2D(Start,Car->GetActorLocation()),Moving,Map->VisibleParticipants().Num());
        Shot(TEXT("driving-moving"));At=Now;Stage=4;
    }
    if(Stage==4&&Now-At>.7f)
    {
        Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);D->ExitVehicle(false);
        for(TActorIterator<ACRDriver> It(W);It;++It)if(It->bBot&&!It->bDead&&!It->IsA<ACRMonkey>()){RemovedId=It->MinimapId;It->bDead=true;It->HumanHealth=0;break;}
        At=Now;Stage=5;
    }
    if(Stage==5&&Now-At>1)
    {
        if(D->Vehicle||FVector::Dist2D(Map->CenterPosition(),D->GetActorLocation())>100){Fail(TEXT("on-foot follow"));return;}
        if(Map->VisibleParticipants().ContainsByPredicate([](const auto& M){return M.Id==RemovedId;})){Fail(TEXT("dead marker was retained"));return;}
        if(Map->VisibleParticipants().Num()!=S->MinimapFrame.Participants.Num()-1){Fail(TEXT("marker count not equal to living participants"));return;}
        Shot(TEXT("on-foot"));UE_LOG(LogTemp,Display,TEXT("CR_MINIMAP_LIFECYCLE_OK on-foot, no empty cars, dead marker removed"));At=Now;Stage=6;
    }
    if(Stage==6&&Now-At>.6f){UE_LOG(LogTemp,Display,TEXT("CR_MINIMAP_QA_OK"));Stage=99;FPlatformMisc::RequestExitWithStatus(false,0);}
    if(Now>35&&Stage!=99)Fail(TEXT("visual timeout"));
#endif
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRMinimapProjectionTest,"CrashEscape.UI.MinimapProjection",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRMinimapProjectionTest::RunTest(const FString&)
{
    const FVector2D Size(264,264);const FVector Center(12345,-4567,900);
    TestTrue(TEXT("Self stays centred"),CRMinimap::Project(Center,Center,Size).Equals(Size*.5));
    for(float Yaw:{0.f,90.f,180.f,270.f})
    {
        const FVector Step=FRotator(0,Yaw,0).Vector()*5000;
        const FVector2D Delta=CRMinimap::Project(Center+Step,Center,Size)-Size*.5;
        TestTrue(TEXT("Heading and world projection use same basis"),Delta.GetSafeNormal().Equals(CRMinimap::Direction(Yaw),.001));
        bool Edge=false;const FVector2D P=CRMinimap::ClampMarker(CRMinimap::Project(Center+Step*100,Center,Size),Size,Edge);
        TestTrue(TEXT("Offscreen player clamped inside frame"),Edge&&P.X>=17&&P.Y>=17&&P.X<=247&&P.Y<=247);
        TestTrue(TEXT("Clamping preserves direction to opponent"),(P-Size*.5).GetSafeNormal().Equals(Delta.GetSafeNormal(),.001));
    }
    bool Edge=true;TestTrue(TEXT("In-range marker is not displaced"),CRMinimap::ClampMarker(FVector2D(120,145),Size,Edge).Equals(FVector2D(120,145))&&!Edge);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRMinimapRosterTest,"CrashEscape.UI.MinimapParticipants",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRMinimapRosterTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_MinimapTest")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* D=W->SpawnActor<ACRDriver>(FVector(0,-260,100),FRotator::ZeroRotator,P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);D->bBot=true;
    auto* Car=W->SpawnActor<ACRVehicle>(FVector(0,0,100),FRotator::ZeroRotator,P);
    auto* Empty=W->SpawnActor<ACRVehicle>(FVector(2000,0,100),FRotator::ZeroRotator,P);
    auto* Unpossessed=W->SpawnActor<ACRDriver>(FVector(3000,0,100),FRotator::ZeroRotator,P);
    auto* Boss=W->SpawnActor<ACRMonkey>(FVector(4000,0,100),FRotator::ZeroRotator,P);
    S->UpdateMinimap();TestEqual(TEXT("Only living possessed participants, excluding empty cars and bosses"),S->MinimapFrame.Participants.Num(),1);
    const int32 Id=D->MinimapId;TestTrue(TEXT("Stable id allocated"),Id>0);TestTrue(TEXT("Foot marker"),S->MinimapFrame.Participants[0].bOnFoot);
    TestTrue(TEXT("Enter car"),D->Enter(Car));Car->SetActorLocationAndRotation(FVector(1000,2000,300),FRotator(0,135,0),false,nullptr,ETeleportType::TeleportPhysics);
    S->UpdateMinimap();const auto Entry=S->MinimapFrame.Participants[0];TestEqual(TEXT("Entering keeps participant identity"),Entry.Id,Id);TestFalse(TEXT("Driving marker"),Entry.bOnFoot);
    TestTrue(TEXT("Marker follows vehicle rather than hidden driver"),FVector(Entry.Position).Equals(Car->GetActorLocation(),1));
    TestTrue(TEXT("Heading follows vehicle"),FMath::IsNearlyEqual(FRotator::DecompressAxisFromShort(Entry.Heading),135.f,.01f));
    // This isolated world has no ground on which a normal exit can land.
    // Ordinary grounded exits are exercised in CRMinimapQA on CrashBowl.
    D->ExitVehicle(true);S->UpdateMinimap();TestTrue(TEXT("Ejection returns foot marker without duplicate"),S->MinimapFrame.Participants.Num()==1&&S->MinimapFrame.Participants[0].bOnFoot);
    AI->UnPossess();S->UpdateMinimap();TestEqual(TEXT("Disconnected participant disappears"),S->MinimapFrame.Participants.Num(),0);
    AI->Possess(D);D->bDead=true;S->UpdateMinimap();TestEqual(TEXT("Dead participant disappears"),S->MinimapFrame.Participants.Num(),0);
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
