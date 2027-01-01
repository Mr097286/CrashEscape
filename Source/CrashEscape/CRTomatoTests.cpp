#include "CRGame.h"
#include "CRTomato.h"
#include "CRTrio.h"
#include "CRBowl.h"
#include "CRPickups.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRTomatoTest,"CrashEscape.Gameplay.Tomato",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRTomatoTest::RunTest(const FString&)
{
    const FString Map=TEXT("Tomato_")+FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT("_MountainWorkshop");
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(*Map),CreatePackage(*(TEXT("/Temp/")+Map)));
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);
    S->StartTime=-3;S->EndTime=1000;S->GameplayFeatures|=CRTrio::ModeBit;
    W->BeginPlay();S->HandleBeginPlay();
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const auto Box=[&](FVector Pos,FVector E)
    {
        auto* A=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(A);A->SetRootComponent(B);
        B->SetBoxExtent(E);B->SetCollisionProfileName(TEXT("BlockAll"));B->SetCollisionObjectType(ECC_WorldStatic);
        B->RegisterComponent();B->SetWorldLocation(Pos);return A;
    };
    Box(FVector(0,0,-25),FVector(10000,10000,25));
    const auto Seat=[&](FVector Pos,int32 Id)
    {
        auto* C=W->SpawnActor<ACRVehicle>(Pos,FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind::Hornet);C->ParkOnGround();
        auto* D=W->SpawnActor<ACRDriver>(C->GetActorLocation()+FVector(0,280,60),FRotator::ZeroRotator,P);
        W->SpawnActor<AAIController>()->Possess(D);D->SetActorTickEnabled(false);
        TestTrue(TEXT("Car occupied"),D->Enter(C));CRTrio::Assign(D,Id);
        return D;
    };
    const auto Step=[&](int N){for(int I=0;I<N;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60.f);}};
    auto* A=Seat(FVector(0,0,145),1);
    auto* B=Seat(FVector(2100,0,145),4);
    auto* Mate=Seat(FVector(1050,-410,145),2);
    Step(12);
    if(A->Vehicle&&B->Vehicle)
    {
        TestTrue(TEXT("Workshop teams active"),CRTrio::Allied(A,Mate));
        const FVector Aim=B->GetActorLocation();
        const float HP=B->Vehicle->Health;
        auto* Orb=W->SpawnActor<ACRPowerup>(A->GetActorLocation()+FVector(0,0,30),FRotator::ZeroRotator,P);
        Orb->Kind=ECRPickupKind::Tomato;
        TestTrue(TEXT("Road collection"),Orb->Collect(A));
        TestEqual(TEXT("Tomato stored"),A->HeldAbility,ECRPickupKind::Tomato);
        B->Vehicle->ShieldUntil=100;
        A->ActivateAbilitySlot(0,Aim);
        TestEqual(TEXT("Only ally and shielded rival, no charge used"),A->HeldAbility,ECRPickupKind::Tomato);
        B->Vehicle->ShieldUntil=0;
        auto* Wall=Box(FVector(1210,0,450),FVector(22,800,550));
        A->ActivateAbilitySlot(0,Aim);
        TestEqual(TEXT("No target through wall"),A->HeldAbility,ECRPickupKind::Tomato);
        Wall->Destroy();Step(1);
        A->ActivateAbilitySlot(0,Aim);
        TestEqual(TEXT("Slot consumed on throw"),A->HeldAbility,ECRPickupKind::None);
        Step(5);TestTrue(TEXT("Fruit in flight"),bool(TActorIterator<ACRTomato>(W)));
        TestEqual(TEXT("No instant blindness"),B->TomatoUntil,0.f);
        Step(26);TestTrue(TEXT("Impact, about two seconds"),B->TomatoUntil-B->Time()>1.9f&&B->TomatoUntil-B->Time()<=2.25f);
        TestEqual(TEXT("Ally can see"),Mate->TomatoUntil,0.f);TestEqual(TEXT("Thrower can see"),A->TomatoUntil,0.f);
        TestEqual(TEXT("No health damage"),B->Vehicle->Health,HP);
        TestFalse(TEXT("Fruit gone"),bool(TActorIterator<ACRTomato>(W)));
        Step(156);TestTrue(TEXT("View restored"),B->Time()>B->TomatoUntil);
        TestTrue(TEXT("Can throw again"),ACRTomato::Throw(*A,B->GetActorLocation()));
        const float First=B->TomatoUntil;B->Vehicle->ShieldUntil=B->Time()+2.f;
        Step(45);TestEqual(TEXT("Shield raised during flight"),B->TomatoUntil,First);
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif

#if !UE_BUILD_SHIPPING
void CRTomatoProof(UWorld* W)
{
    auto* PC=Cast<ACRController>(W->GetFirstPlayerController());auto* S=W->GetGameState<ACRGameState>();
    auto* D=PC?Cast<ACRDriver>(PC->GetPawn()):nullptr;
    if(!D||!S||!PC->HasAuthority()||W->GetTimeSeconds()<5.f)return;
    static FString Dir;
    static TWeakObjectPtr<ACRDriver> From;
    static TWeakObjectPtr<ACRPowerup> Orb;
    static float Start=0;
    static int Frame=0;
    const float Now=W->GetTimeSeconds();
    auto Fail=[&](){UE_LOG(LogTemp,Error,TEXT("CR_TOMATO_PROOF_FAILED frame=%d"),Frame);FPlatformMisc::RequestExitWithStatus(false,1);};
    if(Start<=0)
    {
        FParse::Value(FCommandLine::Get(),TEXT("CRTomatoDir="),Dir);
        if(Dir.IsEmpty())return;
        IFileManager::Get().MakeDirectory(*Dir,true);
        Start=Now;S->StartTime=Now-12;S->EndTime=Now+200;S->bLobby=S->bOver=S->bWaitingForHost=false;
        if(D->Vehicle)D->ExitVehicle(true);
        for(TActorIterator<ACRDriver> It(W);It;++It)
            if(*It!=D){It->SetActorTickEnabled(false);It->SetActorHiddenInGame(true);It->SetActorEnableCollision(false);}
        for(TActorIterator<ACRVehicle> It(W);It;++It)It->Destroy();
        for(TActorIterator<ACRPowerup> It(W);It;++It)It->ReadyAt=FLT_MAX;
        FActorSpawnParameters Params;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        From=W->SpawnActor<ACRDriver>(FVector(0,0,240),FRotator::ZeroRotator,Params);
        W->SpawnActor<AAIController>()->Possess(From.Get());From->SetActorTickEnabled(false);
        for(auto* Driver:{D,From.Get()})
        {
            const bool Local=Driver==D;
            FVector Pos(Local?-2550:1680,Local?0:355,0);Pos.Z=ACRBowl::HeightAt(Pos)+160;
            const FRotator Rot(0,Local?0:180,0);
            auto* C=W->SpawnActor<ACRVehicle>(Pos,Rot,Params);
            C->Configure(Local?ECRVehicleKind::Ricochet:ECRVehicleKind::Hornet);C->ParkOnGround();
            Driver->SetActorLocation(C->GetActorLocation()+FVector(0,285,58));
            if(!Driver->Enter(C)){Fail();return;}
            Driver->HeldAbility=Driver->SecondaryAbility=Driver->TertiaryAbility=ECRPickupKind::None;
            Driver->AbilityReady=Driver->SharedAbilityReady=0.f;
        }
        PC->SetControlRotation(FRotator::ZeroRotator);
        From->StoreAbility(ECRPickupKind::Tomato);
        Orb=W->SpawnActor<ACRPowerup>(D->Vehicle->GetActorLocation()+FVector(500,-105,68),FRotator::ZeroRotator,Params);
        Orb->Kind=ECRPickupKind::Tomato;Orb->RefreshPickup();
    }
    if(!From.IsValid()||!D->Vehicle||!From->Vehicle){Fail();return;}
    const float T=Now-Start;
    if(T<1.6f)return;
    if(Frame==1)D->Vehicle->Collision->SetPhysicsLinearVelocity(FVector(540,0,0));
    if(T>=3.05f&&D->HeldAbility!=ECRPickupKind::Tomato){Fail();return;}
    if(T>=3.05f&&From->HeldAbility==ECRPickupKind::Tomato)
        From->ActivateAbilitySlot(0,D->GetActorLocation());
    if(T>=7.0f)
    {
        if(D->TomatoUntil<Start+5.f||D->TomatoUntil>Now){Fail();return;}
        UE_LOG(LogTemp,Display,TEXT("CR_TOMATO_PROOF_OK frames=%d"),Frame);
        FPlatformMisc::RequestExit(false);return;
    }
    if(!FScreenshotRequest::IsScreenshotRequested())
        FScreenshotRequest::RequestScreenshot(Dir/FString::Printf(TEXT("%04d.png"),Frame++),true,false);
}
#endif
