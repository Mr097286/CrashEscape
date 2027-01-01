#include "CRGame.h"
#include "CRCombatAbilities.h"
#include "CRTrackProp.h"
#include "CRMovingFleetData.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#if WITH_DEV_AUTOMATION_TESTS
namespace
{
    struct FGravityWorld
    {
        UWorld* W;ACRGameState* State;
        FGravityWorld()
        {
            W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
            State=W->SpawnActor<ACRGameState>();W->SetGameState(State);State->EndTime=10000;State->StartTime=-10;W->BeginPlay();State->HandleBeginPlay();
            Solid(FVector(0,0,-30),FVector(50000,50000,30));
        }
        ~FGravityWorld(){W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);}
        AActor* Solid(FVector P,FVector Size)
        {
            auto* A=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(A);A->SetRootComponent(B);B->SetBoxExtent(Size);B->SetCollisionProfileName(TEXT("BlockAll"));B->SetCollisionObjectType(ECC_WorldStatic);B->SetMobility(EComponentMobility::Static);B->SetWorldLocation(P);B->RegisterComponent();return A;
        }
        void Tick(int N,float DT=1.f/60){for(int I=0;I<N;++I){++GFrameCounter;W->Tick(LEVELTICK_All,DT);}}
        ACRVehicle* Car(ECRVehicleKind K,FVector P)
        {
            FActorSpawnParameters S;S.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            auto* C=W->SpawnActor<ACRVehicle>(P,FRotator::ZeroRotator,S);C->Configure(K);C->ParkOnGround();return C;
        }
    };
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRSpringFleet,"CrashEscape.Physics.SpringFleetFlight",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRSpringFleet::RunTest(const FString&)
{
    for(int FPS:{30,60,120})
    {
        FGravityWorld T;
        int32 Index=0;
        for(const auto& Model:CRMovingFleet::ActiveModels)
        {
            const int32 K=int32(Model.Kind);
            auto* C=T.Car(Model.Kind,FVector(Index++*2200,0,150));T.Tick(FPS/5,1.f/FPS);
            const FVector Start=C->GetActorLocation();
            // A plate triggers on a real tyre contact, not the chassis centre.
            // Use the world-space contact so current fleet scale is respected.
            const FVector Foot=C->GetActorTransform().TransformPosition(C->PhysicsContact(0));
            const FTransform Frame(FVector(Foot.X,Foot.Y,2));
            auto* Trap=T.W->SpawnActorDeferred<ACRCombatEffect>(ACRCombatEffect::StaticClass(),Frame);Trap->Kind=ECRPickupKind::SpringTrap;Trap->BornAt=T.W->GetTimeSeconds()-1;Trap->FinishSpawning(Frame);
            C->Collision->SetPhysicsLinearVelocity(FVector(340,0,0));
            TestTrue(*FString::Printf(TEXT("Spring launches vehicle %d at %d FPS"),K,FPS),Trap->TrySpring(C,Start));
            TestFalse(TEXT("A compressed trap cannot trigger again"),Trap->TrySpring(C,Start));
            float Peak=0,Launch=0;
            for(int F=0;F<FPS*4;++F)
            {
                T.Tick(1,1.f/FPS);Peak=FMath::Max(Peak,float(C->GetActorLocation().Z-Start.Z));
                if(F==0){Launch=C->GetVelocity().Z;TestTrue(TEXT("Trap preserves forward motion"),C->GetVelocity().X>300);}
            }
            AddInfo(FString::Printf(TEXT("SPRING_FLEET kind=%d fps=%d launch=%.1f height=%.1f up=%.3f landed=%.1f"),K,FPS,Launch,Peak,C->GetActorUpVector().Z,C->GetActorLocation().Z-Start.Z));
            TestTrue(TEXT("Stronger trap has bounded ballistic height"),Peak>260&&Peak<820);
            TestTrue(TEXT("Car lands without floating; an off-centre jump may overturn it"),FMath::Abs(C->GetActorLocation().Z-Start.Z)<250&&FMath::Abs(C->GetVelocity().Z)<100&&!C->GetActorLocation().ContainsNaN());
            TestTrue(TEXT("Landing does not destroy an intact car"),C->Health>C->MaxHealth()*.9f);
            C->Destroy();
            Trap->Destroy();
        }
    }
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRWreckPressure,"CrashEscape.Physics.WreckBlastMassAndCover",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRWreckPressure::RunTest(const FString&)
{
    FGravityWorld T;
    auto* Source=T.Car(ECRVehicleKind::Muscle,FVector(0,0,130));
    auto* Light=T.Car(ECRVehicleKind::Klin,FVector(520,0,130));
    auto* Heavy=T.Car(ECRVehicleKind::Bizon,FVector(-520,0,130));
    auto* Covered=T.Car(ECRVehicleKind::Barracuda,FVector(0,-600,130));
    auto* Shielded=T.Car(ECRVehicleKind::Vector,FVector(0,600,130));
    T.Solid(FVector(0,-310,200),FVector(240,20,200));T.Tick(30);
    Shielded->ShieldUntil=T.W->GetTimeSeconds()+10;
    auto* Loose=T.W->SpawnActorDeferred<ACRTrackProp>(ACRTrackProp::StaticClass(),FTransform(FVector(360,340,40)));
    Loose->PropMesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Environment/ArenaRubber04/SM_ArenaRubberTyre.SM_ArenaRubberTyre"));Loose->bStartAtRest=true;Loose->FinishSpawning(FTransform(FVector(360,340,40)));
    Source->Health=0;Source->ExplodeWreck();T.Tick(1);
    AddInfo(FString::Printf(TEXT("WRECK_BLAST light=%.1f heavy=%.1f cover=%.1f shield=%.1f tyre=%.1f"),Light->GetVelocity().Size2D(),Heavy->GetVelocity().Size2D(),Covered->GetVelocity().Size2D(),Shielded->GetVelocity().Size2D(),Loose->GetVelocity().Size2D()));
    TestTrue(TEXT("A light vehicle is displaced more by the same blast"),Light->GetVelocity().Size2D()>Heavy->GetVelocity().Size2D()*1.4&&Heavy->GetVelocity().Size2D()>40);
    TestTrue(TEXT("Static cover blocks physical blast"),Covered->GetVelocity().Size2D()<10);
    TestTrue(TEXT("Shield prevents physical blast"),Shielded->GetVelocity().Size2D()<10);
    TestTrue(TEXT("Sleeping rubber is awakened by the explosion"),Loose->GetVelocity().Size2D()>60);
    TestTrue(TEXT("Exposed vehicle receives bounded blast damage and a body dent"),Light->Health<Light->MaxHealth()&&Light->Health>Light->MaxHealth()-43&&Light->Dents.Num()>0);
    TestEqual(TEXT("Cover also blocks blast damage"),Covered->Health,Covered->MaxHealth());
    TestEqual(TEXT("Shield also blocks blast damage"),Shielded->Health,Shielded->MaxHealth());
    const float HealthAfterBlast=Light->Health;
    Light->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Source->ExplodeWreck();T.Tick(1);
    TestTrue(TEXT("The same wreck never applies the blast twice"),Light->GetVelocity().Size2D()<15);
    TestEqual(TEXT("Repeated wreck blast cannot damage twice"),Light->Health,HealthAfterBlast);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRGravityFrontFleet,"CrashEscape.Physics.GravityFrontFleet",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRGravityFrontFleet::RunTest(const FString&)
{
    const bool Trace=FParse::Param(FCommandLine::Get(),TEXT("CRGravityTrace"));
    int32 OnlyKind=INDEX_NONE,OnlyFPS=INDEX_NONE,Trials=0;
    FParse::Value(FCommandLine::Get(),TEXT("CRGravityKind="),OnlyKind);FParse::Value(FCommandLine::Get(),TEXT("CRGravityFPS="),OnlyFPS);
    for(int FPS:{30,60,120})
    {
        if(OnlyFPS!=INDEX_NONE&&FPS!=OnlyFPS)continue;
        FGravityWorld T;
        auto* Source=T.Car(ECRVehicleKind::Muscle,FVector(0,0,150));
        auto* D=T.W->SpawnActor<ACRDriver>(FVector(0,-300,150),FRotator::ZeroRotator);
        T.W->SpawnActor<AAIController>()->Possess(D);D->bBot=false;D->SetActorTickEnabled(false);D->Enter(Source);
        T.Tick(30,1.f/FPS);const FVector SourceStart=Source->GetActorLocation();
        for(const auto& Model:CRMovingFleet::ActiveModels)
        {
            const int32 K=int32(Model.Kind);if(OnlyKind!=INDEX_NONE&&K!=OnlyKind)continue;++Trials;
            const FString Label=FString::Printf(TEXT("kind=%d fps=%d "),K,FPS);
            auto* C=T.Car(Model.Kind,FVector(650,0,150));if(Trace)C->Tags.AddUnique(TEXT("CR_GravityTrace"));
            T.Tick(FPS/5,1.f/FPS);const float Base=C->GetActorLocation().Z;
            if(Trace)AddInfo(FString::Printf(TEXT("GRAVITY_START kind=%d fps=%d global=%llu time=%.6f base=%.6f vz=%.6f mass=%.6f contacts=%d"),K,FPS,GFrameCounter,T.W->GetTimeSeconds(),Base,C->GetVelocity().Z,C->Collision->GetMass(),C->GroundedWheels));
            D->HeldAbility=ECRPickupKind::Shockwave;D->AbilityReady=0;D->UseAbilitySlot(0,FVector::ZeroVector);
            TestEqual(Label+TEXT("Gravity activates through normal inventory"),D->HeldAbility,ECRPickupKind::None);
            float Peak=0;int AirFrames=0;bool Rose=false,Fell=false;
            for(int F=0;F<FPS*3;++F)
            {
                T.Tick(1,1.f/FPS);Peak=FMath::Max(Peak,float(C->GetActorLocation().Z-Base));
                if(Trace)AddInfo(FString::Printf(TEXT("GRAVITY_FRAME kind=%d fps=%d frame=%d global=%llu time=%.6f z=%.6f height=%.6f vz=%.6f vx=%.6f contacts=%d up=%.6f wheel0=%.6f wheel1=%.6f wheel2=%.6f wheel3=%.6f"),
                    K,FPS,F,GFrameCounter,T.W->GetTimeSeconds(),C->GetActorLocation().Z,C->GetActorLocation().Z-Base,C->GetVelocity().Z,C->GetVelocity().X,C->GroundedWheels,C->GetActorUpVector().Z,C->WheelTravel[0],C->WheelTravel[1],C->WheelTravel[2],C->WheelTravel[3]));
                if(C->GetActorLocation().Z>Base+50){++AirFrames;Rose|=C->GetVelocity().Z>100;Fell|=C->GetVelocity().Z<-100;}
                if(F<FPS/5)TestTrue(Label+TEXT("Vehicle waits until the front arrives"),FMath::Abs(C->GetActorLocation().Z-Base)<20);
            }
            AddInfo(FString::Printf(TEXT("GRAVITY_FLEET kind=%d fps=%d peak=%.1f airborne=%.2f landing=%.1f"),K,FPS,Peak,float(AirFrames)/FPS,C->GetActorLocation().Z-Base));
            TestTrue(Label+TEXT("All vehicle sizes rise and then fall under gravity"),Rose&&Fell&&Peak>80&&Peak<430);
            TestTrue(Label+TEXT("No hovering, repeated lift, or infinite upward force"),FMath::Abs(C->GetActorLocation().Z-Base)<60&&FMath::Abs(C->GetVelocity().Z)<80);
            TestTrue(Label+TEXT("Casting vehicle is never launched by its own wave"),FVector::Dist(SourceStart,Source->GetActorLocation())<20);
            C->Destroy();
        }
    }
    TestTrue(TEXT("Gravity filters select an active kind and supported FPS"),Trials>0);
    if(OnlyKind==INDEX_NONE&&OnlyFPS==INDEX_NONE)TestEqual(TEXT("Gravity covers every active kind at all three frame rates"),Trials,int32(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels))*3);
    return true;
}
#endif
