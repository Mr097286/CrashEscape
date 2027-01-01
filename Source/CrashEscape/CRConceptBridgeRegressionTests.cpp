#include "CRConceptRoute.h"
#include "CRConceptBowl.h"
#include "CRBowl.h"
#include "CRGame.h"
#include "CRMovingFleetData.h"
#include "CRVehicleSize.h"
#include "CRBridgeQADriver.h"
#include "CRVehicleContactDiagnostics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "UObject/Package.h"
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Editor.h"
#include "FileHelpers.h"
#include "Misc/AutomationTest.h"

namespace
{
struct FBridgeWorld
{
    UWorld* World=nullptr;
    ACRBowl* Bowl=nullptr;
    TArray<ACRConceptRoute*> Bridges;
    float StepDelta=1.f/60.f;
    ~FBridgeWorld(){if(World){World->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(World);World->DestroyWorld(false);}}
    void Tick(int32 Count=1){for(int32 I=0;I<Count;++I){++GFrameCounter;World->Tick(LEVELTICK_All,StepDelta);}}
    bool Initialize()
    {
        int32 FPS=60;FParse::Value(FCommandLine::Get(),TEXT("CRBridgeDriveFPS="),FPS);FPS=FMath::Clamp(FPS,15,120);StepDelta=1.f/FPS;UE_LOG(LogTemp,Display,TEXT("CR_BRIDGE_PHYSICS_FPS %d"),FPS);
        if(!FEditorFileUtils::LoadMap(FPaths::ProjectContentDir()/TEXT("Maps/CrashBowlConcept.umap"),false,true))return false;
        auto* Source=GEditor->GetEditorWorldContext().World();
        auto* Package=CreatePackage(TEXT("/Temp/BridgeRegression_CrashBowlConcept"));
        World=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("BridgeRegression_CrashBowlConcept")),Package);
        GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);World->InitializeActorsForPlay(FURL());
        auto* State=World->SpawnActor<ACRGameState>();World->SetGameState(State);State->StartTime=-10;State->EndTime=100000;
        World->BeginPlay();State->HandleBeginPlay();Bowl=World->SpawnActor<ACRBowl>();
        for(TActorIterator<ACRConceptRoute> It(Source);It;++It)if(It->ActorHasTag(TEXT("CR_ConceptBowlBridge")))
        {
            auto* Route=World->SpawnActorDeferred<ACRConceptRoute>(It->GetClass(),It->GetActorTransform(),nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            Route->Tags=It->Tags;Route->Points=It->Points;Route->Width=It->Width;Route->Zone=It->Zone;
            Route->bDirt=It->bDirt;Route->bJump=It->bJump;Route->bRails=It->bRails;Route->bSupports=It->bSupports;Route->bOneWay=It->bOneWay;
            Route->WaterDistances=It->WaterDistances;Route->NoSupportFrom=It->NoSupportFrom;Route->NoSupportTo=It->NoSupportTo;
            Route->DeckThickness=It->DeckThickness;Route->TunnelFrom=It->TunnelFrom;Route->TunnelTo=It->TunnelTo;Route->AdjacentRoadPoints=It->AdjacentRoadPoints;
            UGameplayStatics::FinishSpawningActor(Route,It->GetActorTransform());Bridges.Add(Route);
        }
        for(auto* Route:Bridges)Route->Rebuild();
        // Keep authored collidable scenery, so a support or fence cannot be missed.
        for(TActorIterator<AStaticMeshActor> It(Source);It;++It)
        {
            auto* Original=It->GetStaticMeshComponent();
            if(!It->GetActorEnableCollision()||!Original->IsCollisionEnabled()||!Original->GetStaticMesh())continue;
            auto* Copy=World->SpawnActor<AStaticMeshActor>(It->GetActorLocation(),It->GetActorRotation());
            auto* Mesh=Copy->GetStaticMeshComponent();Mesh->SetMobility(EComponentMobility::Movable);Mesh->SetStaticMesh(Original->GetStaticMesh());Copy->SetActorScale3D(It->GetActorScale3D());Copy->Tags=It->Tags;
            Mesh->SetCollisionProfileName(Original->GetCollisionProfileName());Mesh->SetCollisionEnabled(Original->GetCollisionEnabled());Mesh->SetCollisionResponseToChannels(Original->GetCollisionResponseToChannels());
        }
        for(TActorIterator<ACRDestructibleProp> It(Source);It;++It)if(It->GetActorEnableCollision())
        {
            auto* Copy=World->SpawnActorDeferred<ACRDestructibleProp>(It->GetClass(),It->GetActorTransform(),nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            Copy->Tags=It->Tags;Copy->Kind=It->Kind;Copy->IntactMesh=It->IntactMesh;Copy->DamageStage=It->DamageStage;
            UGameplayStatics::FinishSpawningActor(Copy,It->GetActorTransform());Copy->Rebuild();
        }
        Tick(3);
        UE_LOG(LogTemp,Display,TEXT("CR_BRIDGE_FIXTURE source=%s map=%s bridges=%d concept=%d"),*Source->GetMapName(),*World->GetMapName(),Bridges.Num(),CRConceptBowl::IsActive(World));
        return CRConceptBowl::IsActive(World)&&!Bridges.IsEmpty();
    }
};
FVector GroundNormal(FVector P)
{
    constexpr double Step=5.;
    return FVector((CRConceptBowl::HeightAt(P-FVector(Step,0,0))-CRConceptBowl::HeightAt(P+FVector(Step,0,0)))/(2*Step),
        (CRConceptBowl::HeightAt(P-FVector(0,Step,0))-CRConceptBowl::HeightAt(P+FVector(0,Step,0)))/(2*Step),1).GetSafeNormal();
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRConceptBridgeClearance,"CrashEscape.Gameplay.ConceptBridgeClearance",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRConceptBridgeClearance::RunTest(const FString&)
{
    FBridgeWorld Fixture;if(!TestTrue(TEXT("Actual tagged bridge and oval terrain loaded"),Fixture.Initialize()))return false;
    int32 LipSamples=0,Blockers=0,Sweeps=0;double MaxLip=0;
    for(auto* Route:Fixture.Bridges)for(int32 End=0;End<2;++End)
    {
        const float Length=Route->RouteLength(),Sign=End?-1.f:1.f;
        const auto Distance=[&](float Progress){return End?Length-Progress:Progress;};
        const FVector Forward=Route->RouteDirection(Distance(2))*Sign,Right(-Forward.Y,Forward.X,0);
        for(float Lane:{-.6f,0.f,.6f})
        {
            FVector Entry=Route->RoutePoint(Distance(2))+Right*(Lane*Route->Width*.5f);
            FHitResult Hit;FCollisionQueryParams Params(SCENE_QUERY_STAT(BridgeMouth),true);
            const bool Contact=Route->Road->LineTraceComponent(Hit,Entry+FVector(0,0,350),Entry-FVector(0,0,350),Params);
            TestTrue(TEXT("Every bridge mouth lane has visible matching collision"),Contact);
            if(Contact){MaxLip=FMath::Max(MaxLip,FMath::Abs(Hit.ImpactPoint.Z-CRConceptBowl::HeightAt(Hit.ImpactPoint)));++LipSamples;}
            for(float Progress=-400;Progress<2000;Progress+=80)
            {
                auto Position=[&](float Along,FVector& Normal)
                {
                    FVector P=Along<0?Route->RoutePoint(Distance(0))+Forward.GetSafeNormal2D()*Along:Route->RoutePoint(Distance(Along));
                    P+=Right*(Lane*Route->Width*.5f);
                    if(Along<0)P.Z=CRConceptBowl::HeightAt(P);
                    Normal=GroundNormal(P);
                    FHitResult Top;
                    auto* Surface=Along<0?Fixture.Bowl->Surface.Get():Route->Road.Get();
                    if(Surface->LineTraceComponent(Top,P+FVector(0,0,350),P-FVector(0,0,350),Params))
                    {
                        P=Top.ImpactPoint;Normal=Top.ImpactNormal;
                        if(Normal.Z<0)Normal=-Normal;
                    }
                    return P;
                };
                FVector NormalA,NormalB;
                const FVector A=Position(Progress,NormalA),B=Position(Progress+75,NormalB);
                const FQuat Rotation=FRotationMatrix::MakeFromZX((NormalA+NormalB).GetSafeNormal(),(B-A).GetSafeNormal()).ToQuat();
                ++Sweeps;Params.bReturnFaceIndex=true;
                if(Fixture.World->SweepSingleByObjectType(Hit,A+NormalA*24,B+NormalB*24,Rotation,FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionShape::MakeBox(FVector(130,65,8)),Params))
                {
                    // Initial-overlap normals are depenetration directions, not
                    // the struck face. Classify the actual collision triangle.
                    FVector FaceNormal=Hit.ImpactNormal;
                    if(auto* Mesh=Cast<UProceduralMeshComponent>(Hit.GetComponent());Mesh&&Hit.FaceIndex>=0)
                    {
                        int32 Face=Hit.FaceIndex;
                        for(int32 Section=0;Section<Mesh->GetNumSections();++Section)
                        {
                            const auto* Data=Mesh->GetProcMeshSection(Section);if(!Data||!Data->bEnableCollision)continue;
                            const int32 Faces=Data->ProcIndexBuffer.Num()/3;
                            if(Face>=Faces){Face-=Faces;continue;}
                            const FVector P0=Data->ProcVertexBuffer[Data->ProcIndexBuffer[Face*3]].Position;
                            const FVector P1=Data->ProcVertexBuffer[Data->ProcIndexBuffer[Face*3+1]].Position;
                            const FVector P2=Data->ProcVertexBuffer[Data->ProcIndexBuffer[Face*3+2]].Position;
                            FaceNormal=Mesh->GetComponentTransform().TransformVectorNoScale(FVector::CrossProduct(P1-P0,P2-P0).GetSafeNormal());break;
                        }
                    }
                    if(FMath::Abs(FaceNormal.Z)<.5f)
                    {if(Blockers++<8)AddInfo(FString::Printf(TEXT("BRIDGE_MOUTH_BLOCK end=%d lane=%.1f progress=%.0f actor=%s component=%s normal=%s face_normal=%s face=%d initial_overlap=%d"),End,Lane,Progress,*GetNameSafe(Hit.GetActor()),*GetNameSafe(Hit.GetComponent()),*Hit.ImpactNormal.ToString(),*FaceNormal.ToString(),Hit.FaceIndex,Hit.bStartPenetrating));}
                }
            }
        }
    }
    TestTrue(TEXT("Both mouths meet the ground within 3 cm across the lane"),MaxLip<3.);
    TestEqual(TEXT("No vertical collider catches a car at bridge entrances"),Blockers,0);
    FVector Largest(0,0,0);
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        FBox Bounds(ForceInit);
        for(int32 I=0;I<Model.Count;++I)if(auto* Mesh=LoadObject<UStaticMesh>(nullptr,Model.Parts[I].Path))Bounds+=Mesh->GetBoundingBox().ShiftBy(Model.Parts[I].Offset);
        const FVector Size=Bounds.GetSize()*CRVehicleSize::Scale(int32(Model.Kind));Largest=Largest.ComponentMax(Size);
    }
    const FVector Half=Largest*.5f;
    int32 LowerBlocks=0;FCollisionQueryParams Query(SCENE_QUERY_STAT(BridgeLowerLane),true);Query.AddIgnoredActor(Fixture.Bowl);
    for(int32 Sample=0;Sample<360;++Sample)
    {
        const float Angle=2*PI*Sample/360.f;
        const FVector A=CRConceptBowl::Point(Angle,.82f),B=CRConceptBowl::Point(Angle+2*PI/360.f,.82f),Normal=GroundNormal(A);
        const FQuat Rotation=FRotationMatrix::MakeFromZX(Normal,(B-A).GetSafeNormal2D()).ToQuat();FHitResult Hit;
        if(Fixture.World->SweepSingleByObjectType(Hit,A+Normal*(Half.Z+12),B+GroundNormal(B)*(Half.Z+12),Rotation,FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionShape::MakeBox(Half),Query))
        {if(LowerBlocks++<10)AddInfo(FString::Printf(TEXT("BRIDGE_LOWER_BLOCK angle=%.1f actor=%s component=%s point=%s"),FMath::RadiansToDegrees(Angle),*GetNameSafe(Hit.GetActor()),*GetNameSafe(Hit.GetComponent()),*Hit.ImpactPoint.ToString()));}
    }
    TestEqual(TEXT("The full lower oval fits the largest current vehicle envelope"),LowerBlocks,0);
    AddInfo(FString::Printf(TEXT("BRIDGE_CLEARANCE bridges=%d lips=%d max_lip_cm=%.3f mouth_sweeps=%d mouth_blocks=%d lower_sweeps=360 lower_blocks=%d fleet_envelope=%s"),Fixture.Bridges.Num(),LipSamples,MaxLip,Sweeps,Blockers,LowerBlocks,*Largest.ToString()));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRConceptBridgeFleetEntries,"CrashEscape.Gameplay.ConceptBridgeFleetEntries",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRConceptBridgeFleetEntries::RunTest(const FString&)
{
    FBridgeWorld Fixture;if(!TestTrue(TEXT("Actual tagged bridge and oval terrain loaded"),Fixture.Initialize()))return false;
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    int32 Trials=0;
    for(auto* Route:Fixture.Bridges)for(int32 End=0;End<2;++End)for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        // All nineteen cars at the first mouth; low, tall and heavy models also test the other mouth.
        if(End&&Model.Kind!=ECRVehicleKind::MirageCar&&Model.Kind!=ECRVehicleKind::Rocket&&Model.Kind!=ECRVehicleKind::Armored)continue;
        const float Length=Route->RouteLength(),Sign=End?-1.f:1.f;
        const auto Distance=[&](float Progress){return End?Length-Progress:Progress;};
        const FVector Heading=(Route->RouteDirection(Distance(5))*Sign).GetSafeNormal2D();
        FVector Position=Route->RoutePoint(Distance(0))-Heading*650;Position.Z=CRConceptBowl::HeightAt(Position)+300;
        auto* Car=Fixture.World->SpawnActor<ACRVehicle>(Position,Heading.Rotation(),Spawn);Car->Configure(Model.Kind);Car->ParkOnGround();
        auto* Driver=Fixture.World->SpawnActor<ACRDriver>(Car->GetActorLocation()+FVector(0,300,100),FRotator::ZeroRotator,Spawn);
        auto* AI=Fixture.World->SpawnActor<AAIController>();AI->Possess(Driver);
        TestTrue(TEXT("Driver enters bridge trial car"),Driver->Enter(Car));Driver->SetActorTickEnabled(false);Fixture.Tick(4);
        Car->Collision->SetPhysicsLinearVelocity(Heading*1200);
        const float InitialHealth=Car->Health;float Progress=0,MinUp=1;int32 Frames=0;
        while(Frames++<900&&Progress<4200&&Car->Health>0)
        {
            const float Near=Route->NearestDistance(Car->GetActorLocation());Progress=FMath::Max(Progress,End?Length-Near:Near);
            const FVector Goal=Route->RoutePoint(Distance(FMath::Min(Length,Progress+750)));
            Car->DriveToward(Goal-Car->GetActorLocation());
            if(Car->GetVelocity().Size2D()>1500)Car->SetDriveInput(-.1f,Car->SteeringInput);
            Fixture.Tick();MinUp=FMath::Min(MinUp,float(Car->GetActorUpVector().Z));
            if(MinUp<.4f||Car->GetActorLocation().Z<-500)break;
        }
        ++Trials;
        AddInfo(FString::Printf(TEXT("BRIDGE_FLEET_ENTRY kind=%d end=%d progress_cm=%.1f frames=%d min_up=%.3f hp=%.2f/%.2f"),int32(Model.Kind),End,Progress,Frames,MinUp,Car->Health,InitialHealth));
        TestTrue(TEXT("Vehicle climbs beyond the first 40 metres without snagging"),Progress>=4000);
        TestTrue(TEXT("Entrance does not overturn the car"),MinUp>.7f);
        TestTrue(TEXT("Entrance causes no curb impact damage"),Car->Health>=InitialHealth*.98f);
        Driver->Destroy();AI->Destroy();Car->Destroy();Fixture.Tick(3);
    }
    TestTrue(TEXT("Every current car plus reverse-mouth representatives were tested"),Trials>=UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)+3);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRConceptBridgeHighSpeedEntries,"CrashEscape.Gameplay.ConceptBridgeHighSpeedEntries",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRConceptBridgeHighSpeedEntries::RunTest(const FString&)
{
    FBridgeWorld Fixture;if(!TestTrue(TEXT("Actual tagged bridge and oval terrain loaded"),Fixture.Initialize()))return false;
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    int32 Trials=0;
    for(auto* Route:Fixture.Bridges)for(int32 End=0;End<2;++End)for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        const float Length=Route->RouteLength(),Sign=End?-1.f:1.f;
        const auto Distance=[&](float Progress){return End?Length-Progress:Progress;};
        const FVector Mouth=Route->RoutePoint(Distance(0));
        const FVector Heading=(Route->RouteDirection(Distance(5))*Sign).GetSafeNormal2D();
        FVector Position=Mouth-Heading*650;Position.Z=CRConceptBowl::HeightAt(Position)+300;
        auto* Car=Fixture.World->SpawnActor<ACRVehicle>(Position,Heading.Rotation(),Spawn);Car->Configure(Model.Kind);Car->ParkOnGround();
        auto* Driver=Fixture.World->SpawnActor<ACRDriver>(Car->GetActorLocation()+FVector(0,300,100),FRotator::ZeroRotator,Spawn);
        auto* AI=Fixture.World->SpawnActor<AAIController>();AI->Possess(Driver);
        TestTrue(TEXT("Driver enters high-speed bridge trial car"),Driver->Enter(Car));Driver->SetActorTickEnabled(false);Fixture.Tick(5);
        Car->Collision->SetPhysicsLinearVelocity(Heading*3000);
        const float InitialHealth=Car->Health;float Progress=0,MinUp=1,PreviousSpeed=3000,MaxStepLoss=0,MinLipSpeed=3000;int32 Frames=0;
        while(Frames++<150&&Progress<2200&&Car->Health>0)
        {
            const FVector Location=Car->GetActorLocation();
            const float Near=Route->NearestDistance(Location);Progress=FMath::Max(Progress,End?Length-Near:Near);
            const FVector Goal=Route->RoutePoint(Distance(FMath::Min(Length,Progress+1100)));
            Car->DriveToward(Goal-Location);
            // Preserve the initial 108 km/h approach. Do not impose the old
            // 1500 cm/s test governor or keep injecting velocity through walls.
            Car->SetDriveInput(0.f,Car->SteeringInput);
            Fixture.Tick();
            const float Speed=Car->GetVelocity().Size2D();
            MaxStepLoss=FMath::Max(MaxStepLoss,PreviousSpeed-Speed);PreviousSpeed=Speed;
            const float MouthAlong=FVector::DotProduct(Car->GetActorLocation()-Mouth,Heading);
            if(MouthAlong>-300&&MouthAlong<800)MinLipSpeed=FMath::Min(MinLipSpeed,Speed);
            MinUp=FMath::Min(MinUp,float(Car->GetActorUpVector().Z));
            if(MinUp<.4f||Car->GetActorLocation().Z<-500)break;
        }
        ++Trials;
        AddInfo(FString::Printf(TEXT("BRIDGE_HIGH_SPEED kind=%d end=%d initial_cm_s=3000 progress_cm=%.1f frames=%d min_lip_cm_s=%.1f max_step_loss_cm_s=%.1f min_up=%.3f hp=%.2f/%.2f"),int32(Model.Kind),End,Progress,Frames,MinLipSpeed,MaxStepLoss,MinUp,Car->Health,InitialHealth));
        TestTrue(TEXT("A 108 km/h entry passes the first 20 metres without a wall stop"),Progress>=2000);
        TestTrue(TEXT("The mouth does not abruptly remove forward momentum"),MaxStepLoss<1000&&MinLipSpeed>1200);
        TestTrue(TEXT("High-speed entry does not overturn the car"),MinUp>.7f);
        TestTrue(TEXT("High-speed entry causes no curb collision damage"),Car->Health>=InitialHealth*.99f);
        Driver->Destroy();AI->Destroy();Car->Destroy();Fixture.Tick(3);
    }
    TestEqual(TEXT("Every active vehicle tested at 108 km/h at both mouths"),Trials,int32(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels))*2*Fixture.Bridges.Num());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRConceptBridgeFullRoutes,"CrashEscape.Gameplay.ConceptBridgeFullRoutes",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRConceptBridgeFullRoutes::RunTest(const FString&)
{
    FBridgeWorld Fixture;if(!TestTrue(TEXT("Actual saved bridge, collision and lower oval loaded"),Fixture.Initialize()))return false;
    int32 HullKind=28;FParse::Value(FCommandLine::Get(),TEXT("CRBridgeTestHullKind="),HullKind);
    FString HullFile;if(FParse::Value(FCommandLine::Get(),TEXT("CRBridgeTestHullVertices="),HullFile))
    {if(!TestTrue(TEXT("Explicit memory-only collision candidate loads"),CRVehicleContactDiagnostics::ReplaceFleetHullForQA(HullKind,HullFile)))return false;AddInfo(TEXT("BRIDGE_QA_MEMORY_HULL ")+HullFile);}
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    int32 Trials=0,OnlyKind=INDEX_NONE,OnlyEnd=INDEX_NONE;
    FParse::Value(FCommandLine::Get(),TEXT("CRBridgeFullKind="),OnlyKind);FParse::Value(FCommandLine::Get(),TEXT("CRBridgeFullEnd="),OnlyEnd);
    for(auto* Route:Fixture.Bridges)for(int32 End=0;End<2;++End)for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        if((OnlyKind!=INDEX_NONE&&int32(Model.Kind)!=OnlyKind)||(OnlyEnd!=INDEX_NONE&&End!=OnlyEnd))continue;
        const float Length=Route->RouteLength();const FVector Heading=(CRBridgeQA::Point(Route,5,End!=0)-CRBridgeQA::Point(Route,0,End!=0)).GetSafeNormal2D();
        FVector Position=CRBridgeQA::Point(Route,-950,End!=0);Position.Z+=300;
        auto* Car=Fixture.World->SpawnActor<ACRVehicle>(Position,Heading.Rotation(),Spawn);Car->Configure(Model.Kind);Car->ParkOnGround();
        auto* Driver=Fixture.World->SpawnActor<ACRDriver>(Car->GetActorLocation()+FVector(0,260,40),FRotator::ZeroRotator,Spawn);
        auto* AI=Fixture.World->SpawnActor<AAIController>();AI->Possess(Driver);
        TestTrue(TEXT("Full-route driver really enters the vehicle"),Driver->Enter(Car));Driver->SetActorTickEnabled(false);Fixture.Tick(30);
        CRVehicleContactDiagnostics::Reset();CRVehicleContactDiagnostics::Observe(Car);
        const float InitialHP=Car->Health;float Progress=0,MaxProgress=0,MinUp=1,MaxSide=0,MaxLoss=0,PreviousSpeed=0,ExitAlong=-1000;int32 HardRoadHits=0,MissedDeck=0,Frames=0;
        while(Frames++<6000&&!(MaxProgress>Length-80&&ExitAlong>=350)&&Car->Health>0)
        {
            const FVector Location=Car->GetActorLocation();const float Near=Route->NearestDistance(Location);Progress=End?Length-Near:Near;MaxProgress=FMath::Max(MaxProgress,Progress);
            const FVector Exit=CRBridgeQA::Point(Route,Length,End!=0),ExitDir=(Exit-CRBridgeQA::Point(Route,Length-100,End!=0)).GetSafeNormal2D();
            ExitAlong=FVector::DotProduct(Location-Exit,ExitDir);
            // The approach and departure continue the visible road tangent.
            float DriveProgress=Progress;
            if(Progress<100)DriveProgress=FVector::DotProduct(Location-CRBridgeQA::Point(Route,0,End!=0),Heading);
            if(Progress>Length-100)DriveProgress=Length+ExitAlong;
            CRBridgeQA::Drive(Car,Route,DriveProgress,End!=0);const float Requested=Car->ThrottleInput;
            CRVehicleContactDiagnostics::SetFrame(Frames);Fixture.Tick();
            const float Speed=Car->GetVelocity().Size2D();if(Requested>=-.05f&&Progress>800)MaxLoss=FMath::Max(MaxLoss,PreviousSpeed-Speed);PreviousSpeed=Speed;
            MinUp=FMath::Min(MinUp,float(Car->GetActorUpVector().Z));
            if(Progress>100&&Progress<Length-100)
            {
                MaxSide=FMath::Max(MaxSide,float(FVector::Dist2D(Car->GetActorLocation(),Route->RoutePoint(Route->NearestDistance(Car->GetActorLocation())))));
                FHitResult Hit;FCollisionQueryParams Q(SCENE_QUERY_STAT(FullBridgeDeck),true);
                if(!Route->Road->LineTraceComponent(Hit,Car->GetActorLocation()+FVector(0,0,150),Car->GetActorLocation()-FVector(0,0,800),Q))++MissedDeck;
            }
            for(const auto& Hit:CRVehicleContactDiagnostics::Drain())if(Hit.OtherComponent==TEXT("VisibleRoadAndCollision")&&Hit.Impulse.Size()/FMath::Max(1.f,Car->Collision->GetMass())>100&&FMath::Abs(Hit.Normal.Z)<.8f)
            {if(HardRoadHits++<3)AddInfo(TEXT("FULL_BRIDGE_HARD_HIT ")+Hit.Csv());}
            if(MinUp<.4f||Car->GetActorLocation().Z<-500)break;
        }
        ++Trials;
        AddInfo(FString::Printf(TEXT("BRIDGE_FULL_ROUTE kind=%d end=%d length_cm=%.1f progress_cm=%.1f exit_cm=%.1f frames=%d min_up=%.4f max_side_cm=%.2f deck_misses=%d hard_road_hits=%d max_uncommanded_loss_cm_s=%.3f hp=%.3f/%.3f velocity_applications=0"),int32(Model.Kind),End,Length,MaxProgress,ExitAlong,Frames,MinUp,MaxSide,MissedDeck,HardRoadHits,MaxLoss,Car->Health,InitialHP));
        TestTrue(TEXT("Ordinary engine drive traverses the entire bridge and leaves its far mouth"),MaxProgress>Length-80&&ExitAlong>=350);
        TestTrue(TEXT("The entire climb/curve/descent stays upright and inside the deck"),MinUp>.7f&&MaxSide<280&&MissedDeck==0);
        TestTrue(TEXT("No diagonal chassis catch or sudden uncommanded momentum loss anywhere on bridge"),HardRoadHits==0&&MaxLoss<100);
        TestTrue(TEXT("Full route causes no collision damage"),Car->Health>=InitialHP*.98f);
        CRVehicleContactDiagnostics::Reset();Driver->Destroy();AI->Destroy();Car->Destroy();Fixture.Tick(3);
    }
    TestEqual(TEXT("Every selected current car drove both complete bridge directions"),Trials,(OnlyKind==INDEX_NONE?int32(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)):1)*(OnlyEnd==INDEX_NONE?2:1)*Fixture.Bridges.Num());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRConceptBridgeLowerLaneDrive,"CrashEscape.Gameplay.ConceptBridgeLowerLaneDrive",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRConceptBridgeLowerLaneDrive::RunTest(const FString&)
{
    FBridgeWorld Fixture;if(!TestTrue(TEXT("Actual saved bridge and continuous lower lane loaded"),Fixture.Initialize()))return false;
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;int32 Trials=0;
    for(const auto Kind:{ECRVehicleKind::MirageCar,ECRVehicleKind::Armored,ECRVehicleKind::Rocket})for(const float Sign:{-1.f,1.f})
    {
        FVector Position=CRConceptBowl::Point(0,.82f);const FVector Heading=(CRConceptBowl::Point(Sign*.01f,.82f)-Position).GetSafeNormal2D();Position.Z+=300;
        auto* Car=Fixture.World->SpawnActor<ACRVehicle>(Position,Heading.Rotation(),Spawn);Car->Configure(Kind);Car->ParkOnGround();
        auto* Driver=Fixture.World->SpawnActor<ACRDriver>(Car->GetActorLocation()+FVector(0,260,40),FRotator::ZeroRotator,Spawn);auto* AI=Fixture.World->SpawnActor<AAIController>();AI->Possess(Driver);
        TestTrue(TEXT("Lower-lane driver enters the real vehicle"),Driver->Enter(Car));Driver->SetActorTickEnabled(false);Fixture.Tick(30);
        float LastAngle=0,Travel=0,MinUp=1,MaxSide=0;int32 Frames=0;
        const float InitialHP=Car->Health;
        while(Frames++<6000&&Travel<2*PI+.05f&&Car->Health>0)
        {
            const FVector P=Car->GetActorLocation();const float Angle=FMath::Atan2(P.Y/6000.f,P.X/8400.f);Travel+=Sign*FMath::FindDeltaAngleRadians(LastAngle,Angle);LastAngle=Angle;
            const float Speed=Car->GetVelocity().Size2D();const FVector Goal=CRConceptBowl::Point(Angle+Sign*FMath::Clamp(Speed*.6f,650.f,1100.f)/6000.f,.82f);
            Car->SetDriveInput(FMath::Clamp((1100-Speed)/180.f,-.35f,1.f),CRBridgeQA::Steering(Car,Goal));Fixture.Tick();
            MinUp=FMath::Min(MinUp,float(Car->GetActorUpVector().Z));MaxSide=FMath::Max(MaxSide,float(FVector::Dist2D(P,CRConceptBowl::Point(Angle,.82f))));if(MinUp<.4f)break;
        }
        ++Trials;AddInfo(FString::Printf(TEXT("BRIDGE_LOWER_DRIVE kind=%d sign=%.0f angle=%.3f frames=%d min_up=%.4f max_side_cm=%.2f hp=%.3f/%.3f velocity_applications=0"),int32(Kind),Sign,Travel,Frames,MinUp,MaxSide,Car->Health,InitialHP));
        TestTrue(TEXT("Low, tall and long cars drive the complete lower oval both ways"),Travel>=2*PI&&MinUp>.7f&&MaxSide<250&&Car->Health>=InitialHP*.98f);
        Driver->Destroy();AI->Destroy();Car->Destroy();Fixture.Tick(3);
    }
    TestEqual(TEXT("Six full native lower-lane drives completed"),Trials,6);return true;
}

#endif
