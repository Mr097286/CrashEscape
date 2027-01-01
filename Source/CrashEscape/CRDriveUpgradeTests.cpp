#include "CRGame.h"
#include "CRPickups.h"
#include "CRMovingFleetData.h"
#include "CRDriveProfiles.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "CRRunoverFX.h"
#include "CRVehicleContactDiagnostics.h"
#include "Components/SphereComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "EngineUtils.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRDriveUpgrade,"CrashEscape.Physics.DriveUpgrade",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRDriveUpgrade::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_DriveUpgrade")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
    auto* Floor=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(B);B->SetBoxExtent(FVector(40000,40000,25));B->SetWorldLocation(FVector(0,0,-25));B->SetCollisionProfileName(TEXT("BlockAll"));B->SetCollisionObjectType(ECC_WorldStatic);B->SetMobility(EComponentMobility::Static);B->RegisterComponent();
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto Tick=[&](int32 N){for(int32 i=0;i<N;++i){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}};
    int32 Driven=0;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        const int32 K=int32(Model.Kind);const FString Label=FString::Printf(TEXT("kind=%d "),K);
        const auto& Profile=CRDriveProfiles::Get(Model.Kind);
        auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,90),FRotator::ZeroRotator,P);C->Configure(Model.Kind);C->ParkOnGround();
        auto* D=W->SpawnActor<ACRDriver>(FVector(0,-300,110),FRotator::ZeroRotator,P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(Label+TEXT("driver enters current car"),D->Enter(C));Tick(120);
        // Reuse current fleet launch checkpoints; each model retains its own governor.
        float VQuarter=0,V1=0,V3=0,V5=0,T40=-1,T60=-1;
        for(int32 Frame=0;Frame<480;++Frame)
        {
            C->SetDriveInput(1,0);Tick(1);const float Kmh=C->GetVelocity().Size2D()*.036f,T=(Frame+1)/60.f;
            if(T40<0&&Kmh>=40)T40=T;if(T60<0&&Kmh>=60)T60=T;
            if(Frame==14)VQuarter=Kmh;if(Frame==59)V1=Kmh;if(Frame==179)V3=Kmh;if(Frame==299)V5=Kmh;
        }
        const float Governor=C->Speed()*.036f,Forward=C->GetVelocity().Size2D()*.036f;
        TestTrue(Label+TEXT("current car accelerates progressively to useful road speed"),T40>0&&T40<3&&T60>0&&T60<6&&VQuarter<25&&V1>FMath::Max(10.f,VQuarter+5.f)&&V3>V1&&V5>V3);
        TestTrue(Label+TEXT("forward speed stays within this profile governor"),Forward>60&&Forward<Governor*1.03f);
        // Start reverse from rest: braking from an eight-second forward run is
        // covered by FleetBrakingSlalom, not hidden in a reverse-speed deadline.
        C->SetActorLocationAndRotation(FVector(0,0,90),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);
        C->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);C->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        C->ParkOnGround();for(int32 Frame=0;Frame<120;++Frame){C->SetDriveInput(0,0);Tick(1);}
        for(int32 Frame=0;Frame<240;++Frame){C->SetDriveInput(-1,0);Tick(1);}
        const float Reverse=-FVector::DotProduct(C->GetVelocity(),C->GetActorForwardVector())*.036f;
        const float ReverseGovernor=Governor*.40f;
        TestTrue(Label+TEXT("reverse reaches useful speed within the profile reverse governor"),Reverse>FMath::Max(36.f,ReverseGovernor*.70f)&&Reverse<ReverseGovernor*1.04f);
        C->ShieldUntil=W->GetTimeSeconds()+5;const float HP=C->Health;C->Damage(100);TestEqual(Label+TEXT("shield fully absorbs damage"),C->Health,HP);Tick(1);TestTrue(Label+TEXT("shield visibly surrounds car"),C->ShieldBubble->IsVisible());C->ShieldUntil=0;C->Damage(10);TestTrue(Label+TEXT("shield expiration restores damage"),C->Health<HP);
        AddInfo(FString::Printf(TEXT("DRIVE_UPGRADE kind=%d profile_max_kmh=%.2f governor_kmh=%.2f quarter_kmh=%.2f first_kmh=%.2f third_kmh=%.2f fifth_kmh=%.2f forward_kmh=%.2f to40=%.3f to60=%.3f reverse_kmh=%.2f reverse_governor_kmh=%.2f"),K,Profile.MaxKmh,Governor,VQuarter,V1,V3,V5,Forward,T40,T60,Reverse,ReverseGovernor));
        ++Driven;D->Destroy();C->Destroy();AI->Destroy();
    }
    TestEqual(TEXT("Drive upgrade covers every current selectable vehicle"),Driven,int32(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)));
    auto* Car=W->SpawnActor<ACRVehicle>(FVector(-850,0,90),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Rocket);Car->ParkOnGround();
    auto* Walker=W->SpawnActor<ACRDriver>(FVector(0,0,110),FRotator::ZeroRotator,P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(Walker);Tick(90);Car->bCoasting=true;Car->Collision->SetPhysicsLinearVelocity(FVector(1600,0,0));
    float Knock=0;for(int32 i=0;i<100;++i){Tick(1);Knock=FMath::Max(Knock,float(Walker->GetVelocity().Size()));}
    AddInfo(FString::Printf(TEXT("RUNOVER health=%.1f dead=%d"),Walker->HumanHealth,Walker->bDead));
    TestTrue(TEXT("A real moving-car contact immediately eliminates pedestrian"),Walker->bDead&&Walker->HumanHealth==0);
    TestTrue(TEXT("Real collision creates a persistent ground effect"),bool(TActorIterator<ACRRunoverFX>(W)));
    Walker->Destroy();AI->Destroy();Car->Destroy();
    auto* ShooterCar=W->SpawnActor<ACRVehicle>(FVector(0,6000,90),FRotator::ZeroRotator,P);ShooterCar->Configure(ECRVehicleKind::Rocket);ShooterCar->ParkOnGround();
    auto* Target=W->SpawnActor<ACRVehicle>(FVector(1700,6000,90),FRotator::ZeroRotator,P);Target->Configure(ECRVehicleKind::Armored);Target->ParkOnGround();
    const UStaticMesh* TargetBody=Target->MechanicalParts[0]->GetStaticMesh();
    TestTrue(TEXT("Rocket target is the current loaded armored convex body"),CRMovingFleet::IsSelectable(int32(Target->Kind))&&Target->HasMechanicalModel()&&TargetBody&&TargetBody->GetBodySetup()&&TargetBody->GetBodySetup()->AggGeom.ConvexElems.Num()>0);
    auto* D=W->SpawnActor<ACRDriver>(FVector(0,5700,110),FRotator::ZeroRotator,P);AI=W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Rocket fixture driver enters the launch car"),D->Enter(ShooterCar));Tick(60);const float HP=ShooterCar->Health;
    const FVector Aim=Target->GetActorLocation()+FVector(0,0,70);
    const float ReadyBefore=D->AbilityReady,SharedBefore=D->SharedAbilityReady;
#if !UE_BUILD_SHIPPING
    CRVehicleContactDiagnostics::Reset();CRVehicleContactDiagnostics::Observe(ShooterCar);CRVehicleContactDiagnostics::Observe(Target);
    AddInfo(TEXT("ROCKET_UPGRADE_HIT_HEADER ")+CRVehicleContactDiagnostics::FHit::CsvHeader());
#endif
    D->HeldAbility=ECRPickupKind::Rocket;D->UseAbility(Aim);
    TArray<TWeakObjectPtr<ACRRocket>> Shots;TArray<FVector> LastShotPositions;
    for(TActorIterator<ACRRocket> It(W);It;++It)if(It->GetInstigator()==D)
    {
        Shots.Add(*It);LastShotPositions.Add(It->GetActorLocation());
        // Probe the launch lane without moving or changing any projectile. The
        // vehicle observer below records actual swept hits on the two cars.
        FCollisionQueryParams Query(SCENE_QUERY_STAT(RocketUpgradeLane),false,*It);Query.AddIgnoredActor(D);Query.AddIgnoredActor(ShooterCar);
        for(TActorIterator<ACRRocket> Other(W);Other;++Other)if(Other->GetInstigator()==D)Query.AddIgnoredActor(*Other);
        FHitResult First;const bool Blocked=W->SweepSingleByChannel(First,It->GetActorLocation(),Aim,FQuat::Identity,It->Collision->GetCollisionObjectType(),FCollisionShape::MakeSphere(It->Collision->GetScaledSphereRadius()),Query,FCollisionResponseParams(It->Collision->GetCollisionResponseToChannels()));
        AddInfo(FString::Printf(TEXT("ROCKET_UPGRADE_SPAWN shot=%s pos=%s velocity=%s aim=%s first_block=%d actor=%s part=%s point=%s distance_to_target=%.2f"),*It->GetName(),*It->GetActorLocation().ToString(),*It->Movement->Velocity.ToString(),*Aim.ToString(),Blocked,*GetNameSafe(First.GetActor()),*GetNameSafe(First.GetComponent()),*First.ImpactPoint.ToString(),FVector::Dist(First.ImpactPoint,Target->GetActorLocation())));
    }
    AddInfo(FString::Printf(TEXT("ROCKET_UPGRADE_FIRE time=%.3f ready_before=%.3f shared_before=%.3f driver_health=%.2f dead=%d seated=%d starting=%d over=%d remaining_charge=%d shots=%d target_pos=%s target_shield_until=%.3f"),D->Time(),ReadyBefore,SharedBefore,D->HumanHealth,D->bDead,D->Vehicle==ShooterCar,S->IsStarting(),S->bOver,int(D->HeldAbility),Shots.Num(),*Target->GetActorLocation().ToString(),Target->ShieldUntil));
    TestEqual(TEXT("A ready rocket pickup spawns both actual volley projectiles"),Shots.Num(),2);
    TestEqual(TEXT("A launched rocket volley consumes exactly one charge"),D->HeldAbility,ECRPickupKind::None);
    TArray<FString> FlightTrace;TArray<bool> Alive;Alive.Init(true,Shots.Num());
    for(int Frame=0;Frame<120;++Frame)
    {
#if !UE_BUILD_SHIPPING
        CRVehicleContactDiagnostics::SetFrame(Frame);
#endif
        Tick(1);
#if !UE_BUILD_SHIPPING
        for(const auto& Hit:CRVehicleContactDiagnostics::Drain())if(Hit.OtherClass==TEXT("CRRocket"))
            AddInfo(TEXT("ROCKET_UPGRADE_HIT ")+Hit.Csv()+FString::Printf(TEXT(" target_distance=%.3f"),FVector::Dist(Hit.Point,Target->GetActorLocation())));
#endif
        for(int Shot=0;Shot<Shots.Num();++Shot)
        {
            if(auto* Rocket=Shots[Shot].Get())
            {
                LastShotPositions[Shot]=Rocket->GetActorLocation();
                if(Frame%6==0)FlightTrace.Add(FString::Printf(TEXT("ROCKET_UPGRADE_FLIGHT frame=%d shot=%d pos=%s velocity=%s exploded=%d target_hp=%.2f"),Frame,Shot,*Rocket->GetActorLocation().ToString(),*Rocket->Movement->Velocity.ToString(),Rocket->bExploded,Target->Health));
            }
            else if(Alive[Shot])
            {
                Alive[Shot]=false;
                AddInfo(FString::Printf(TEXT("ROCKET_UPGRADE_GONE frame=%d shot=%d last_pos=%s target_pos=%s target_hp=%.2f shooter_hp=%.2f"),Frame,Shot,*LastShotPositions[Shot].ToString(),*Target->GetActorLocation().ToString(),Target->Health,ShooterCar->Health));
            }
        }
    }
    if(Target->Health>=Target->MaxHealth())for(const FString& Frame:FlightTrace)AddInfo(Frame);
#if !UE_BUILD_SHIPPING
    CRVehicleContactDiagnostics::Reset();
#endif
    TestTrue(TEXT("Rocket travels to aimed car and explodes"),Target->Health<Target->MaxHealth());TestTrue(TEXT("Own rocket does not hurt launch car"),ShooterCar->Health>HP-.2f);
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRocketActiveTargets,"CrashEscape.Physics.RocketActiveTargets",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRocketActiveTargets::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_RocketActiveTargets")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;S->StartTime=-10;W->BeginPlay();S->HandleBeginPlay();
    auto* Floor=W->SpawnActor<AActor>();auto* Ground=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Ground);Ground->SetBoxExtent(FVector(100000,100000,25));Ground->SetWorldLocation(FVector(0,0,-25));Ground->SetCollisionProfileName(TEXT("BlockAll"));Ground->SetCollisionObjectType(ECC_WorldStatic);Ground->SetMobility(EComponentMobility::Static);Ground->RegisterComponent();
    auto Tick=[&](){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);};
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    int Index=0;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        // Debris and persistent explosion effects get separate physical lanes.
        const FVector Lane(0,Index++*4000,0);const FString Label=FString::Printf(TEXT("kind=%d "),int(Model.Kind));
        auto* Shooter=W->SpawnActor<ACRVehicle>(Lane+FVector(0,0,90),FRotator::ZeroRotator,Spawn);Shooter->Configure(ECRVehicleKind::Rocket);Shooter->ParkOnGround();
        auto* Target=W->SpawnActor<ACRVehicle>(Lane+FVector(1700,0,90),FRotator::ZeroRotator,Spawn);Target->Configure(Model.Kind);Target->ParkOnGround();
        const UStaticMesh* Body=Target->MechanicalParts[0]->GetStaticMesh();
        TestTrue(Label+TEXT("active target supplies the real loaded convex collision body"),Target->HasMechanicalModel()&&Body&&Body->GetBodySetup()&&Body->GetBodySetup()->AggGeom.ConvexElems.Num()>0);
        auto* Driver=W->SpawnActor<ACRDriver>(Lane+FVector(0,-300,110),FRotator::ZeroRotator,Spawn);auto* AI=W->SpawnActor<AAIController>();AI->Possess(Driver);
        TestTrue(Label+TEXT("driver enters actual roof launcher"),Driver->Enter(Shooter));
        for(int Frame=0;Frame<60;++Frame){Shooter->SetDriveInput(0,0);Tick();}
        const float ShooterHP=Shooter->Health,TargetHP=Target->Health;const FVector Start=Shooter->GetActorLocation();
        const FVector Aim=Target->GetActorLocation()+FVector(0,0,70);
#if !UE_BUILD_SHIPPING
        CRVehicleContactDiagnostics::Reset();CRVehicleContactDiagnostics::Observe(Shooter);CRVehicleContactDiagnostics::Observe(Target);
#endif
        Driver->HeldAbility=ECRPickupKind::Rocket;Driver->UseAbility(Aim);
        TArray<TWeakObjectPtr<ACRRocket>> Shots;int LaneHits=0,ActualHits=0;
        for(TActorIterator<ACRRocket> It(W);It;++It)if(It->GetInstigator()==Driver)
        {
            Shots.Add(*It);FCollisionQueryParams Query(SCENE_QUERY_STAT(RocketActiveTargetLane),false,*It);Query.AddIgnoredActor(Driver);Query.AddIgnoredActor(Shooter);
            for(TActorIterator<ACRRocket> Other(W);Other;++Other)if(Other->GetInstigator()==Driver)Query.AddIgnoredActor(*Other);
            FHitResult First;const bool Hit=W->SweepSingleByChannel(First,It->GetActorLocation(),Aim,FQuat::Identity,It->Collision->GetCollisionObjectType(),FCollisionShape::MakeSphere(It->Collision->GetScaledSphereRadius()),Query,FCollisionResponseParams(It->Collision->GetCollisionResponseToChannels()));
            LaneHits+=Hit&&First.GetActor()==Target;
            AddInfo(FString::Printf(TEXT("ROCKET_ACTIVE_LANE %sshot=%s start=%s aim=%s first_actor=%s first_part=%s impact=%s"),*Label,*It->GetName(),*It->GetActorLocation().ToString(),*Aim.ToString(),*GetNameSafe(First.GetActor()),*GetNameSafe(First.GetComponent()),*First.ImpactPoint.ToString()));
        }
        TestEqual(Label+TEXT("one charge creates the two actual roof projectiles"),Shots.Num(),2);
        TestEqual(Label+TEXT("valid firing consumes the rocket charge"),Driver->HeldAbility,ECRPickupKind::None);
        for(int Frame=0;Frame<120;++Frame)
        {
#if !UE_BUILD_SHIPPING
            CRVehicleContactDiagnostics::SetFrame(Frame);
#endif
            Shooter->SetDriveInput(0,0);Tick();
#if !UE_BUILD_SHIPPING
            for(const auto& Hit:CRVehicleContactDiagnostics::Drain())if(Hit.OtherClass==TEXT("CRRocket")){++ActualHits;AddInfo(TEXT("ROCKET_ACTIVE_HIT ")+Label+Hit.Csv());}
#endif
        }
        TestTrue(Label+TEXT("real volley strikes and damages this active target within two seconds"),Target->Health<TargetHP);
        TestTrue(Label+TEXT("roof volley preserves the launch car"),Shooter->Health>ShooterHP-.2f&&FVector::Dist2D(Start,Shooter->GetActorLocation())<300);
        AddInfo(FString::Printf(TEXT("ROCKET_ACTIVE_TARGET %sbody=%s lane_hits=%d actual_car_hits=%d before_hp=%.2f after_hp=%.2f shooter_before=%.2f shooter_after=%.2f target_pos=%s target_up=%.3f"),*Label,*GetPathNameSafe(Body),LaneHits,ActualHits,TargetHP,Target->Health,ShooterHP,Shooter->Health,*Target->GetActorLocation().ToString(),Target->GetActorUpVector().Z));
#if !UE_BUILD_SHIPPING
        CRVehicleContactDiagnostics::Reset();
#endif
        for(TActorIterator<ACRRocket> It(W);It;++It)if(It->GetInstigator()==Driver)It->Destroy();
        Driver->Destroy();AI->Destroy();Shooter->Destroy();Target->Destroy();
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
