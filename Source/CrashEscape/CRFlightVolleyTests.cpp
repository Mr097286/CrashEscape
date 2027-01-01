#include "CRGame.h"
#include "CRMovingFleetData.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFlightVolleyTest,"CrashEscape.Physics.FlightAndDoubleRocket",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFlightVolleyTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_FlightVolley")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
    auto* Floor=W->SpawnActor<AActor>();auto* Box=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Box);Box->SetBoxExtent(FVector(50000,50000,25));Box->SetWorldLocation(FVector(0,0,-25));Box->SetCollisionProfileName(TEXT("BlockAll"));Box->SetMobility(EComponentMobility::Static);Box->RegisterComponent();
    TestTrue(TEXT("World gravity also applies to loose physics objects"),FMath::IsNearlyEqual(W->GetGravityZ(),-1568.f,1.f));
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for(int32 FPS:{15,30,60,120})
    {
        auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,90),FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind::Trap);C->bCoasting=true;
        C->SetActorLocation(FVector(0,0,1075),false,nullptr,ETeleportType::TeleportPhysics);C->Collision->SetPhysicsLinearVelocity(FVector(600,0,0));
        float Fall=0;bool Landed=false;for(int32 i=0;i<FPS*3;++i){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/FPS);Fall+=1.f/FPS;if(i>1&&C->GroundedWheels){Landed=true;break;}}
        AddInfo(FString::Printf(TEXT("FLIGHT fps=%d drop10m=%.3f"),FPS,Fall));TestTrue(TEXT("Ten metre fall finishes promptly without snapping to terrain"),Landed&&Fall>.9f&&Fall<1.35f);
        for(int32 i=0;i<FPS;++i){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/FPS);}TestTrue(TEXT("Landing settles instead of bouncing back into flight"),C->GetActorLocation().Z<140&&FMath::Abs(C->GetVelocity().Z)<100);C->Destroy();
    }
    for(const auto& Model:CRMovingFleet::IntegratedModels)
    {
        const int32 K=int(Model.Kind);
        // Each volley needs a clear lane: surviving debris from earlier targets
        // must not overlap the next vehicle's newly spawned collision hull.
        const FVector Lane((K%6)*5000,(K/6)*5000,0);
        auto* C=W->SpawnActor<ACRVehicle>(Lane+FVector(0,0,90),FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind(K));C->ParkOnGround();
        auto* Target=W->SpawnActor<ACRVehicle>(Lane+FVector(1800,0,90),FRotator::ZeroRotator,P);Target->Configure(ECRVehicleKind::Armored);Target->ParkOnGround();
        auto* D=W->SpawnActor<ACRDriver>(Lane+FVector(0,-300,100),FRotator::ZeroRotator,P);auto* PC=W->SpawnActor<APlayerController>();PC->Possess(D);TestTrue(TEXT("Enter volley vehicle"),D->Enter(C));
        const float HP=C->Health;D->HeldAbility=ECRPickupKind::Rocket;D->AbilityReady=0;D->UseAbility(Target->GetActorLocation()+FVector(0,0,70));
        TArray<ACRRocket*> Shots;for(TActorIterator<ACRRocket> It(W);It;++It)if(It->GetInstigator()==D)Shots.Add(*It);
        TestEqual(TEXT("Every car fires exactly two rockets for one charge"),Shots.Num(),2);TestTrue(TEXT("One pickup is consumed"),D->HeldAbility==ECRPickupKind::None);
        if(Shots.Num()==2){TestTrue(TEXT("Launch positions are separate"),FVector::Dist(Shots[0]->GetActorLocation(),Shots[1]->GetActorLocation())>60);TestTrue(TEXT("Volley rockets ignore one another"),Shots[0]->Collision->GetMoveIgnoreActors().Contains(Shots[1]));}
        for(int32 i=0;i<100;++i){C->SetDriveInput(0,0);++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}
        AddInfo(FString::Printf(TEXT("ROCKET_VOLLEY kind=%d own_before=%.2f own_after=%.2f target=%.2f position=%s"),K,HP,C->Health,Target->Health,*C->GetActorLocation().ToString()));
        TestTrue(TEXT("Volley reaches a target"),Target->Health<Target->MaxHealth());TestTrue(TEXT("No self damage from own volley"),C->Health>HP-.2f);
        TestTrue(TEXT("Launching rockets does not propel the firing car"),FVector::Dist2D(C->GetActorLocation(),Lane)<300);
        for(TActorIterator<ACRRocket> It(W);It;++It)It->Destroy();D->Destroy();PC->Destroy();C->Destroy();Target->Destroy();
    }
    // Exercise the real ability path in different vehicle poses. These bounds
    // describe the authored roof launchers, independently of the spawn code.
    for(const FRotator Pose:{FRotator::ZeroRotator,FRotator(0,90,0),FRotator(18,37,12),FRotator(-12,-65,-16)})
    {
        auto* C=W->SpawnActor<ACRVehicle>(FVector(-15000,0,1000),Pose,P);C->Configure(ECRVehicleKind::Rocket);
        C->Collision->SetSimulatePhysics(false);C->SetActorRotation(Pose);C->SetActorTickEnabled(false);
        auto* D=W->SpawnActor<ACRDriver>(FVector(-15000,-300,1000),FRotator::ZeroRotator,P);
        auto* PC=W->SpawnActor<APlayerController>();PC->Possess(D);TestTrue(TEXT("Enter roof launcher vehicle"),D->Enter(C));
        // Visual suspension offset must be respected too, not only actor rotation.
        C->VisualRoot->AddLocalOffset(FVector(0,0,-7));
        const FTransform Body=C->MechanicalParts[0]->GetComponentTransform();
        D->HeldAbility=ECRPickupKind::Rocket;D->AbilityReady=0;D->UseAbility(Body.TransformPosition(FVector(2500,0,100)));
        TArray<ACRRocket*> Shots;for(TActorIterator<ACRRocket> It(W);It;++It)if(It->GetInstigator()==D&&!It->IsActorBeingDestroyed())Shots.Add(*It);
        TestEqual(TEXT("Roof launch still fires a two rocket volley"),Shots.Num(),2);
        float SideProduct=1;
        for(auto* R:Shots)
        {
            const FVector Local=Body.InverseTransformPosition(R->GetActorLocation());SideProduct*=Local.Y;
            TestTrue(TEXT("Rocket leaves roof nose, not grille/cabin or vehicle centre"),Local.X>108&&Local.X<160&&Local.Z>210&&Local.Z<240);
            TestTrue(TEXT("Rocket is aligned with one of the two roof rails"),FMath::Abs(Local.Y)>32&&FMath::Abs(Local.Y)<48);
            TestTrue(TEXT("Roof rocket ignores its own van"),R->Collision->GetMoveIgnoreActors().Contains(C));
            TestTrue(TEXT("Roof rocket flies toward the target"),FVector::DotProduct(R->Movement->Velocity.GetSafeNormal(),C->GetActorForwardVector())>.95f);
            AddInfo(FString::Printf(TEXT("ROOF_LAUNCH pose=%s local=%s"),*Pose.ToString(),*Local.ToString()));
            R->Destroy();
        }
        TestTrue(TEXT("One rocket comes from each side of the roof"),SideProduct<0);
        D->Destroy();PC->Destroy();C->Destroy();
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
