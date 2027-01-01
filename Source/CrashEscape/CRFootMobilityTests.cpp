#include "CRGame.h"
#include "CRMovement.h"
#include "CRGroundDamage.h"
#include "CRBombShard.h"
#include "CRMovingFleetData.h"
#include "CRFleetPanelData.h"
#include "Engine/StaticMesh.h"
#include "Components/BoxComponent.h"
#include "GameFramework/RootMotionSource.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "AIController.h"
namespace
{
struct FFootWorld
{
    UWorld* W;ACRGameState* State;
    FFootWorld()
    {
        W=UWorld::CreateWorld(EWorldType::Game,false);
        GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
        W->InitializeActorsForPlay(FURL());State=W->SpawnActor<ACRGameState>();W->SetGameState(State);State->EndTime=1000;
        W->BeginPlay();State->HandleBeginPlay();
        auto* Ground=W->SpawnActor<AActor>();auto* Mesh=NewObject<UProceduralMeshComponent>(Ground);Ground->SetRootComponent(Mesh);Ground->AddInstanceComponent(Mesh);Mesh->RegisterComponent();
        Mesh->SetCollisionObjectType(ECC_WorldStatic);Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);Mesh->SetCollisionResponseToAllChannels(ECR_Block);
        TArray<FVector> P={FVector(-2000,-2000,0),FVector(16000,-2000,0),FVector(16000,4000,0),FVector(-2000,4000,0)};
        Mesh->CreateMeshSection(0,P,{0,2,1,0,3,2},{FVector::UpVector,FVector::UpVector,FVector::UpVector,FVector::UpVector},{},{},{},true);
    }
    ~FFootWorld(){W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);}
    void Step(int N){for(int i=0;i<N;++i){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}}
    ACRDriver* Person(FVector P=FVector(0,0,105))
    {
        auto* D=W->SpawnActor<ACRDriver>(P,FRotator::ZeroRotator);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);D->SetActorTickEnabled(false);return D;
    }
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFootMobilityTest,"CrashEscape.Gameplay.FootMobility.MotionAndRules",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFootMobilityTest::RunTest(const FString&)
{
    FFootWorld T;auto* D=T.Person();auto* M=CastChecked<UCRMovement>(D->GetCharacterMovement());T.Step(12);
    const FVector Start=D->GetActorLocation();D->StartFootDash(FVector(1,0,0));const float Ready=D->FootDashReadyAt;
    T.Step(12);const float Distance=D->GetActorLocation().X-Start.X;
    TestTrue(TEXT("Hop advances in the chosen direction"),Distance>220&&Distance<300);
    TestTrue(TEXT("Hop has a real vertical arc"),D->GetActorLocation().Z-Start.Z>30);
    D->StartFootDash(FVector(0,1,0));TestEqual(TEXT("Spamming cannot extend or redirect dash"),D->FootDashReadyAt,Ready);
    T.Step(190);TestTrue(TEXT("Cooldown recovers"),D->CanFootDash());
    TestFalse(TEXT("Root motion expires"),M->GetRootMotionSource(FName(TEXT("FootDash"))).IsValid());
    M->StopMovementImmediately();D->Jump();float Peak=D->GetActorLocation().Z;const float Feet=Peak;
    for(int i=0;i<108;++i){T.Step(1);Peak=FMath::Max(Peak,float(D->GetActorLocation().Z));if(i==5)D->StopJumping();}
    TestTrue(TEXT("Boosted jump rises 1.7 to 2 metres with project gravity"),Peak-Feet>170&&Peak-Feet<200);
    TestTrue(TEXT("Gravity lands the jumper"),M->IsMovingOnGround());
    auto* Wall=T.W->SpawnActor<AActor>(D->GetActorLocation()+FVector(170,0,0),FRotator::ZeroRotator);
    auto* Box=NewObject<UBoxComponent>(Wall);Wall->SetRootComponent(Box);Wall->AddInstanceComponent(Box);Box->SetBoxExtent(FVector(20,400,500));Box->SetCollisionProfileName(TEXT("BlockAll"));Box->RegisterComponent();Box->SetWorldLocation(D->GetActorLocation()+FVector(170,0,0));
    const float WallX=Box->GetComponentLocation().X;D->StartFootDash(FVector(1,0,0));T.Step(25);
    TestTrue(TEXT("Swept dash cannot tunnel through a wall"),D->GetActorLocation().X<WallX-45);
    D->bDead=true;D->FootDashReadyAt=0;D->StartFootDash(FVector(1,0,0));TestEqual(TEXT("Dead cannot dash"),D->FootDashReadyAt,0.f);D->bDead=false;
    T.State->bOver=true;D->StartFootDash(FVector(1,0,0));TestEqual(TEXT("Round end rejects dash"),D->FootDashReadyAt,0.f);T.State->bOver=false;
    auto* Car=T.W->SpawnActor<ACRVehicle>(FVector(4000,0,80),FRotator::ZeroRotator);D->Vehicle=Car;D->StartFootDash(FVector(1,0,0));TestEqual(TEXT("Driver cannot dash in a car"),D->FootDashReadyAt,0.f);D->Vehicle=nullptr;
    D->StartFootDash(FVector(0,1,0));D->bDead=true;T.Step(2);TestFalse(TEXT("Death cancels active dash"),M->GetRootMotionSource(FName(TEXT("FootDash"))).IsValid());
    AddInfo(FString::Printf(TEXT("Dash=%.1fcm jump=%.1fcm"),Distance,Peak-Feet));return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRWreckExplosionTest,"CrashEscape.Gameplay.VehicleExplosion.AllVehicles",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRWreckExplosionTest::RunTest(const FString&)
{
    float MinRadius=FLT_MAX,MaxRadius=0.f;
    // Each case owns its surface: crater reuse must not merge independent models/modes.
    for(int32 Mode=0;Mode<3;++Mode)for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        FFootWorld T;T.State->StartTime=-10;
        auto Count=[&](){for(TActorIterator<ACRGroundDamage> It(T.W);It;++It)return It->Dents.Num();return 0;};
        FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* C=T.W->SpawnActor<ACRVehicle>(FVector(0,0,150),FRotator::ZeroRotator,Spawn);C->Configure(Model.Kind);C->ParkOnGround();
        // Keep the isolated timer contract on its supporting floor while actor ticks continue.
        C->Collision->SetSimulatePhysics(false);
        const FString Label=FString::Printf(TEXT("kind=%d mode=%d "),int32(Model.Kind),Mode);
        const FVector P=C->GetActorLocation();const int32 Before=Count();
        TMap<UStaticMesh*,int32> ExpectedWheels;
        for(int32 Part=0;Part<Model.Count;++Part)if(Model.Parts[Part].Type==2)
        {
            auto* Wheel=LoadObject<UStaticMesh>(nullptr,Model.Parts[Part].Path);
            TestNotNull(Label+TEXT("declared source wheel loads"),Wheel);
            if(Wheel)++ExpectedWheels.FindOrAdd(Wheel);
        }
        UStaticMesh* ExpectedHull=C->MechanicalParts[0]->GetStaticMesh();
        if(const auto* Panels=CRFleetPanels::Find(Model.Kind);Panels&&Panels->Parts[7].Path)
            ExpectedHull=LoadObject<UStaticMesh>(nullptr,Panels->Parts[7].Path);
        TestNotNull(Label+TEXT("declared original hull/core source loads"),ExpectedHull);
        if(Mode==0)
        {
            C->Damage(C->MaxHealth()*100);
            TestTrue(Label+TEXT("ordinary lethal damage starts the three-second escape window"),C->IsCritical()&&!C->bBombShattered);
            TestEqual(Label+TEXT("weapon death does not make a crater immediately"),Count(),Before);
            T.Step(174);
            TestTrue(Label+TEXT("weapon death remains critical before three seconds"),C->IsCritical()&&!C->bBombShattered);
            TestEqual(Label+TEXT("no early crater during the escape window"),Count(),Before);
            T.Step(10);
        }
        else if(Mode==1)C->Damage(C->MaxHealth()*100,{},false,0,true);
        else
        {
            C->Health=C->MaxHealth()*.10f;
            C->Damage(C->MaxHealth()*.08f,C->GetActorTransform().TransformPosition(FVector(120,0,18)),true);
            TestTrue(Label+TEXT("a fragile car detonates during a physical impact callback"),C->bBombShattered&&!C->IsCritical());
        }
        TestEqual(Label+TEXT("detonation creates exactly one crater"),Count(),Before+1);
        FHitResult Hit;T.W->LineTraceSingleByObjectType(Hit,FVector(P.X,P.Y,80),FVector(P.X,P.Y,-80),FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams());
        TestTrue(Label+TEXT("wide crater retains shallow wheel support"),Hit.bBlockingHit&&Hit.ImpactPoint.Z<-24&&Hit.ImpactPoint.Z>=-34.1);
        for(TActorIterator<ACRGroundDamage> It(T.W);It;++It)for(const auto& Dent:It->Dents)
        {
            MinRadius=FMath::Min(MinRadius,Dent.Radius);MaxRadius=FMath::Max(MaxRadius,Dent.Radius);
            TestTrue(Label+TEXT("five to six metres wide"),Dent.Radius>=249.95f&&Dent.Radius<=300.05f);
            TestTrue(Label+TEXT("34 cm depression, below the large-blast class"),FMath::IsNearlyEqual(Dent.Depth,34.f));
        }
        TestTrue(Label+TEXT("detonation disables the original vehicle"),C->bBombShattered&&C->IsHidden()&&!C->GetActorEnableCollision());
        int32 Hulls=0,MatchingHulls=0;TMap<UStaticMesh*,int32> ReleasedWheels;
        for(TActorIterator<ACRBombShard> It(T.W);It;++It)if(It->GetOwner()==C)
        {
            Hulls+=It->bCharredHull;MatchingHulls+=It->bCharredHull&&It->Asset==ExpectedHull;
            if(!It->bCharredHull)++ReleasedWheels.FindOrAdd(It->Asset.Get());
            TestTrue(Label+TEXT("actual car pieces remain physical"),It->Body->IsSimulatingPhysics()&&It->GetLifeSpan()==0);
        }
        TestEqual(Label+TEXT("detonation retains one charred original hull"),Hulls,1);
        TestEqual(Label+TEXT("charred hull retains the declared body/core source"),MatchingHulls,1);
        for(const auto& Wheel:ExpectedWheels)
            TestEqual(Label+TEXT("authored wheel source multiplicity is retained: ")+Wheel.Key->GetPathName(),ReleasedWheels.FindRef(Wheel.Key),Wheel.Value);
        C->Damage(1000);C->ShatterFromBomb();TestEqual(Label+TEXT("repeated wreck hits cannot create another crater"),Count(),Before+1);
        TestEqual(Label+TEXT("wreck remains until round ends"),C->GetLifeSpan(),0.f);
    }
    TestTrue(TEXT("Larger vehicles leave a wider depression"),MaxRadius-MinRadius>15.f);
    AddInfo(FString::Printf(TEXT("WRECK_RANGE min_cm=%.1f max_cm=%.1f"),2.f*MinRadius,2.f*MaxRadius));
    FFootWorld AirWorld;AirWorld.State->StartTime=-10;
    auto* Air=AirWorld.W->SpawnActor<ACRVehicle>(FVector(1000,3000,1800),FRotator::ZeroRotator);Air->Configure(ECRVehicleKind::Armored);
    Air->SetActorLocation(FVector(1000,3000,1800));Air->Collision->SetSimulatePhysics(false);Air->Damage(10000,{},false,0,true);
    int32 AirCraters=0;for(TActorIterator<ACRGroundDamage> It(AirWorld.W);It;++It)AirCraters+=It->Dents.Num();
    TestTrue(TEXT("airborne case actually detonates"),Air->bBombShattered);
    TestEqual(TEXT("airborne explosion cannot dig distant ground"),AirCraters,0);return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFootWaveTest,"CrashEscape.Gameplay.FootMobility.WaveRules",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFootWaveTest::RunTest(const FString&)
{
    FFootWorld T;auto* D=T.Person();T.Step(12);
    auto* Car=T.W->SpawnActor<ACRVehicle>(FVector(340,0,120),FRotator::ZeroRotator);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();T.Step(6);
    const float HP=Car->Health;const float Before=Car->GetVelocity().X;
    D->UseFootWave();T.Step(2);
    TestTrue(TEXT("Wave pushes a physical vehicle away"),Car->GetVelocity().X>Before+40);
    TestEqual(TEXT("Wave is displacement, not free vehicle damage"),Car->Health,HP);
    const float Ready=D->FootWaveReadyAt;D->UseFootWave();TestEqual(TEXT("Wave has server enforced cooldown"),D->FootWaveReadyAt,Ready);
    D->FootWaveReadyAt=0;D->Vehicle=Car;D->UseFootWave();TestEqual(TEXT("Cannot wave from inside a car"),D->FootWaveReadyAt,0.f);D->Vehicle=nullptr;
    D->bDead=true;TestFalse(TEXT("Dead cannot wave"),D->CanFootWave());D->bDead=false;
    T.State->bOver=true;TestFalse(TEXT("No wave after round"),D->CanFootWave());T.State->bOver=false;
    D->StaggerUntil=D->Time()+1;TestFalse(TEXT("Stagger blocks casting"),D->CanFootWave());D->StaggerUntil=0;
    // Cover stops the pulse, including stacked roads.
    auto* Wall=T.W->SpawnActor<AActor>();auto* Box=NewObject<UBoxComponent>(Wall);Wall->SetRootComponent(Box);Wall->AddInstanceComponent(Box);Box->SetBoxExtent(FVector(25,600,500));Box->SetCollisionProfileName(TEXT("BlockAll"));Box->RegisterComponent();Box->SetWorldLocation(FVector(140,0,150));
    Car->SetActorLocation(FVector(450,0,120),false,nullptr,ETeleportType::TeleportPhysics);Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
    D->UseFootWave();T.Step(1);TestTrue(TEXT("Wall blocks wave impulse"),FMath::Abs(Car->GetVelocity().X)<5);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRMinePhysicalTest,"CrashEscape.Gameplay.Mines.LaunchAndCrater",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRMinePhysicalTest::RunTest(const FString&)
{
    FFootWorld T;auto* D=T.Person(FVector(80,0,105));T.Step(12);
    auto* Mine=T.W->SpawnActor<ACRMine>(FVector(0,0,8),FRotator::ZeroRotator);
    T.Step(20);TestFalse(TEXT("Mine respects arming delay"),Mine->IsActorBeingDestroyed());
    T.Step(44);TestTrue(TEXT("Pedestrian proximity triggers mine"),Mine->IsActorBeingDestroyed());
    TestTrue(TEXT("Mine lifts exposed pedestrian"),D->GetVelocity().Z>500);TestFalse(TEXT("Healthy pedestrian survives this mine"),D->bDead);
    FHitResult H;T.W->LineTraceSingleByObjectType(H,FVector(0,0,80),FVector(0,0,-80),FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams());
    TestTrue(TEXT("Mine leaves physical depression"),H.bBlockingHit&&H.ImpactPoint.Z<-18);
    auto* C=T.W->SpawnActor<ACRVehicle>(FVector(2200,0,120),FRotator::ZeroRotator);C->Configure(ECRVehicleKind::Trap);C->ParkOnGround();T.Step(10);
    auto* Mine2=T.W->SpawnActor<ACRMine>(FVector(2200,0,8),FRotator::ZeroRotator);T.Step(64);
    TestTrue(TEXT("Car proximity triggers mine"),Mine2->IsActorBeingDestroyed());TestTrue(TEXT("Car gets bounded upward velocity"),C->GetVelocity().Z>350&&C->GetVelocity().Z<1100);
    TestTrue(TEXT("Car receives blast damage"),C->Health<C->MaxHealth());return true;
}
#include "CRBowl.h"
#include "CRRocketScar.h"
#include "CRWorkshopStart.h"
#include "Components/DecalComponent.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRWreckWorkshop,"CrashEscape.Gameplay.VehicleExplosion.Workshop",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRWreckWorkshop::RunTest(const FString&)
{
    // Use the real workshop constructor and its collision tiles in an
    // isolated world. No duplicate test plane can conceal a missing crater.
    const FString Name=TEXT("Probe_")+FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT("_MountainWorkshop");
    auto* Package=CreatePackage(*(TEXT("/Temp/")+Name));
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(*Name),Package);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
    State->StartTime=-3;State->EndTime=1000;
    W->BeginPlay();State->HandleBeginPlay();
    auto* Bowl=W->SpawnActor<ACRBowl>();
    const FVector Position(730.,690.,0.);
    const auto Ground=[&](double X)
    {
        FHitResult H;
        const FVector P=Position+FVector(X,0.,0.);
        W->LineTraceSingleByObjectType(H,P+FVector(0,0,85.),P-FVector(0,0,180.),
            FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams(SCENE_QUERY_STAT(WorkshopCrater),true));
        return H;
    };
    // Measure the crater relative to the sloping roadbed at each probe.
    const auto Before=Ground(0.);
    TestTrue(TEXT("Dirt floor at the workshop capture point"),CRWorkshopStart::Active(W)&&Bowl&&Before.GetActor()==Bowl
        &&Before.bBlockingHit&&Before.ImpactPoint.Z<-67.&&Before.ImpactPoint.Z>-69.);
    const auto Centre=Ground(-730.);
    TestTrue(TEXT("The inner track falls toward the centre"),Centre.bBlockingHit&&Centre.ImpactPoint.Z<Before.ImpactPoint.Z);
    const auto LeftLip=Ground(-170.),RightLip=Ground(170.),LeftEnd=Ground(-385.),RightEnd=Ground(385.);
    TestTrue(TEXT("All pre-impact probes have support"),LeftLip.bBlockingHit&&RightLip.bBlockingHit&&LeftEnd.bBlockingHit&&RightEnd.bBlockingHit);
    for(double X:{-6760.,0.,6760.})
    {
        FHitResult Point;
        const bool Hit=Bowl&&Bowl->TraceSurface(Point,FVector(X,0,140),FVector(X,0,-170),FCollisionQueryParams::DefaultQueryParam);
        TestTrue(TEXT("Both lips are flush and the middle is 70 cm lower"),Hit&&FMath::Abs(Point.ImpactPoint.Z-(X==0.?-70.:0.))<.1);
    }
    TestTrue(TEXT("Both lane marking layers render in asphalt"),Bowl&&!Bowl->Surface->IsMeshSectionVisible(7)
        &&!Bowl->Surface->IsMeshSectionVisible(8)&&Bowl->Surface->GetMaterial(2)==Bowl->Surface->GetMaterial(10));
    FActorSpawnParameters Opt;Opt.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Car=W->SpawnActor<ACRVehicle>(Position+FVector(0,0,120),FRotator::ZeroRotator,Opt);
    Car->Configure(ECRVehicleKind::Hornet);Car->ParkOnGround();
    Car->Collision->SetSimulatePhysics(false);
    Car->Damage(Car->MaxHealth()*100.f,{},false,0,true);
    const auto Low=Ground(0.);
    const auto* Tile=Cast<UProceduralMeshComponent>(Low.GetComponent());
    TestTrue(TEXT("Scorch and collision share a visible dirt tile"),Low.GetActor()==Bowl&&Tile&&Tile->IsVisible()
        &&!Tile->bHiddenInGame&&Tile->GetMaterial(0)&&Tile->bReceivesDecals);
    TestTrue(TEXT("Wheel support lowered, never a through-hole"),Low.bBlockingHit&&Low.ImpactPoint.Z<Before.ImpactPoint.Z-25.&&Low.ImpactPoint.Z>=Before.ImpactPoint.Z-34.1);
    for(double Side:{-1.,1.})
    {
        const auto Shoulder=Ground(Side*170.),Beyond=Ground(Side*385.);
        TestTrue(TEXT("The depression reaches the shoulders"),Shoulder.bBlockingHit&&Shoulder.ImpactPoint.Z<(Side<0.?LeftLip:RightLip).ImpactPoint.Z-1.5);
        TestTrue(TEXT("Terrain intact beyond the broken lip"),Beyond.bBlockingHit&&FMath::Abs(Beyond.ImpactPoint.Z-(Side<0.?LeftEnd:RightEnd).ImpactPoint.Z)<.1);
    }
    for(int32 I=-16;I<=16;++I)
    {
        const auto Hit=Ground(22.*I);
        TestTrue(TEXT("Traversable continuous support across the crater"),Hit.bBlockingHit&&Hit.ImpactNormal.Z>.77);
    }
    for(int I=0;I<53;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60.f);}
    int32 Count=0;
    for(TActorIterator<ACRRocketScar> It(W);It;++It)
    {
        if(FVector::Dist2D(It->GetActorLocation(),Position)>20.)continue;
        TestTrue(TEXT("Soot decal covers the crater when the flash clears"),
            It->Mark&&It->Mark->IsVisible()&&It->Mark->GetDecalMaterial()&&It->Depth>35.f&&
            It->Radius>=249.95f&&It->Radius<=300.05f&&FMath::Abs(It->Mark->DecalSize.Y-It->Radius)<.1);
        TestTrue(TEXT("Dirt rim scatters clods on the actual terrain"),
            It->Surface==1&&It->Fractures&&It->Fractures->GetProcMeshSection(0)
            &&It->Fractures->GetProcMeshSection(0)->ProcIndexBuffer.Num()>15);
        AddInfo(FString::Printf(TEXT("WORKSHOP_WRECK diameter_cm=%.1f centre_cm=%.2f depth_cm=%.2f"),2.f*It->Radius,Low.ImpactPoint.Z,Before.ImpactPoint.Z-Low.ImpactPoint.Z));
        ++Count;
    }
    TestEqual(TEXT("One visible ground mark"),Count,1);
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
