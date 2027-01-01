#include "CRRunoverFX.h"
#include "CRGame.h"
#include "CRMeteorEvent.h"
#include "Components/BoxComponent.h"
#include "Components/DecalComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#include "ProceduralMeshComponent.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace
{
struct FRunoverWorld
{
    UWorld* W;
    ACRGameState* State;
    FActorSpawnParameters Params;
    FRunoverWorld()
    {
        W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
        State=W->SpawnActor<ACRGameState>();W->SetGameState(State);State->EndTime=100000;W->BeginPlay();State->HandleBeginPlay();
        auto* A=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(A);A->SetRootComponent(B);B->SetBoxExtent(FVector(50000,50000,25));
        B->SetWorldLocation(FVector(0,0,-25));B->SetCollisionProfileName(TEXT("BlockAll"));B->SetCollisionObjectType(ECC_WorldStatic);B->RegisterComponent();
        Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    }
    ~FRunoverWorld(){W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);}
    void Tick(int N){for(int I=0;I<N;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}}
    ACRVehicle* Car(FVector P,ECRVehicleKind K=ECRVehicleKind::Trap)
    {auto* C=W->SpawnActor<ACRVehicle>(P,FRotator::ZeroRotator,Params);C->Configure(K);C->bCoasting=true;return C;}
    ACRDriver* Person(FVector P)
    {return W->SpawnActor<ACRDriver>(P,FRotator::ZeroRotator,Params);}
    int Count(){int N=0;for(TActorIterator<ACRRunoverFX> It(W);It;++It)if(!It->IsActorBeingDestroyed())++N;return N;}
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRunoverLethal,"CrashEscape.Gameplay.Runover.Elimination",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRunoverLethal::RunTest(const FString&)
{
    FRunoverWorld T;
    for(int K=0;K<=int(ECRVehicleKind::Muscle);++K)
    {
        auto* C=T.Car(FVector(-300,K*1000,100),ECRVehicleKind(K));auto* D=T.Person(FVector(0,K*1000,100));D->ColorIndex=K;D->Refresh();
        C->Collision->SetPhysicsLinearVelocity(FVector(1200,0,0));D->ProtectedUntil=1000;
        D->ReceiveCarImpact(C,D->GetActorLocation());
        TestTrue(TEXT("Every vehicle eliminates an on-foot player even during damage grace"),D->bDead&&D->HumanHealth==0);
        const int Before=T.Count();D->ReceiveCarImpact(C,D->GetActorLocation());TestEqual(TEXT("Duplicate collision callbacks produce one event"),T.Count(),Before);
        ACRRunoverFX* E=nullptr;for(TActorIterator<ACRRunoverFX> It(T.W);It;++It)if(It->Victim==D)E=*It;
        if(TestNotNull(TEXT("Impact effect exists"),E))
        {TestTrue(TEXT("Character model copied for short disappearance"),E->EchoVisible());TestTrue(TEXT("Original character materials have fading copies"),E->BodyMaterials.Num()>0);}
        C->Destroy();
    }
    T.Tick(60);
    for(TActorIterator<ACRRunoverFX> It(T.W);It;++It)
    {TestFalse(TEXT("Person has disappeared after 0.85 seconds"),It->EchoVisible());TestTrue(TEXT("Blood remains after the character disappears"),It->Stamps.Num()>0&&It->Decals.Num()==It->Stamps.Num());}
    auto* C=T.Car(FVector(-300,-3000,100));auto* D=T.Person(FVector(0,-3000,100));
    C->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);D->ReceiveCarImpact(C,D->GetActorLocation());TestFalse(TEXT("Parked car is not a lethal impact"),D->bDead);
    C->Collision->SetPhysicsLinearVelocity(FVector(-900,0,0));D->ReceiveCarImpact(C,D->GetActorLocation());TestFalse(TEXT("Receding car does not kill"),D->bDead);
    C->Collision->SetPhysicsLinearVelocity(FVector(900,0,0));
    for(int Flag=0;Flag<3;++Flag)
    {
        T.State->bLobby=Flag==0;T.State->bOver=Flag==1;T.State->bWaitingForHost=Flag==2;
        D->ReceiveCarImpact(C,D->GetActorLocation());TestFalse(TEXT("No lethal collisions outside live round"),D->bDead);
    }
    T.State->bLobby=T.State->bOver=T.State->bWaitingForHost=false;
    D->Vehicle=C;D->ReceiveCarImpact(C,D->GetActorLocation());TestFalse(TEXT("Occupant is not treated as pedestrian"),D->bDead);D->Vehicle=nullptr;
    auto* Boss=T.W->SpawnActor<ACRMeteorBoss>(FVector(0,-3000,100),FRotator::ZeroRotator,T.Params);Boss->HumanHealth=320;Boss->ProtectedUntil=0;
    Boss->ReceiveCarImpact(C,Boss->GetActorLocation());TestTrue(TEXT("Boss retains HP combat and is not one-shot as a human"),!Boss->bDead&&Boss->HumanHealth>0&&Boss->HumanHealth<320);
    // Reverse driving also counts as an impact when it closes on the person.
    C->SetActorLocation(FVector(300,-3000,100),false,nullptr,ETeleportType::TeleportPhysics);C->Collision->SetPhysicsLinearVelocity(FVector(-900,0,0));
    D->ReceiveCarImpact(C,D->GetActorLocation());TestTrue(TEXT("Reversing into pedestrian eliminates them"),D->bDead);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRunoverVariation,"CrashEscape.Gameplay.Runover.DecalsAndBudget",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRunoverVariation::RunTest(const FString&)
{
    FRunoverWorld T;auto* System=T.W->GetSubsystem<UCRRunoverFXSystem>();int Last=-1;
    for(int Round=0;Round<5;++Round)
    {
        TSet<int> Seen;for(int I=0;I<16;++I){const int V=System->NextVariant();TestTrue(TEXT("No immediate repeated variant across bags"),V!=Last);Seen.Add(V);Last=V;}
        TestEqual(TEXT("Every batch uses all 16 concepts"),Seen.Num(),16);
    }
    for(int V=0;V<16;++V)
    {
        auto* E=ACRRunoverFX::Spawn(T.W,FVector(V*550,0,0),FVector(1100,0,0),nullptr,nullptr,V);
        TestEqual(TEXT("Ground stain is rendered once"),E->Decals.Num(),1);
        E->Rebuild();TestEqual(TEXT("Replication refresh never duplicates decal"),E->Decals.Num(),1);
        TestTrue(TEXT("Stain anchored to ground, not to actor capsule"),E->Stamps.Num()==1&&FMath::Abs(E->Stamps[0].Position.Z)<2);
        TestTrue(TEXT("Decal material is assigned"),E->Decals.Num()==1&&E->Decals[0]->GetDecalMaterial()!=nullptr);
    }
    auto* Air=ACRRunoverFX::Spawn(T.W,FVector(0,0,2000),FVector(900,0,0),nullptr,nullptr,0);
    TestEqual(TEXT("An airborne hit cannot leave a floating decal"),Air->Stamps.Num(),0);
    T.Tick(240);
    for(TActorIterator<ACRRunoverFX> It(T.W);It;++It)TestFalse(TEXT("Settled persistent marks do not tick each frame"),It->IsActorTickEnabled());
    for(int I=0;I<50;++I)ACRRunoverFX::Spawn(T.W,FVector(I*150,1500,0),FVector(900,0,0),nullptr,nullptr);
    TestEqual(TEXT("World effects are bounded even across long sessions"),T.Count(),UCRRunoverFXSystem::MaxEvents);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRunoverTyres,"CrashEscape.Gameplay.Runover.TyreTransfer",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRunoverTyres::RunTest(const FString&)
{
    FRunoverWorld T;
    for(auto K:{ECRVehicleKind::Trap,ECRVehicleKind::Bike,ECRVehicleKind::Tricycle,ECRVehicleKind::Hover})
    {
        auto* C=T.Car(FVector(0,0,90),K);C->ParkOnGround();C->bCoasting=true;
        auto* E=ACRRunoverFX::Spawn(T.W,FVector(0,0,0),FVector(900,0,0),C,nullptr,2);
        const int Start=E->Stamps.Num();
        for(int I=0;I<12;++I)E->SampleTyres();TestEqual(TEXT("Stationary wheels do not stamp repeatedly"),E->Stamps.Num(),Start);
        for(int I=0;I<8;++I){C->SetActorLocation(C->GetActorLocation()+FVector(40,0,0),false,nullptr,ETeleportType::TeleportPhysics);E->SampleTyres();}
        TestTrue(TEXT("Tyres transfer blood; hovercraft cannot leave fake tyre prints"),K==ECRVehicleKind::Hover?E->Stamps.Num()==Start:E->Stamps.Num()>Start);
        const int Before=E->Stamps.Num();C->SetActorLocation(C->GetActorLocation()+FVector(40,0,220),false,nullptr,ETeleportType::TeleportPhysics);E->SampleTyres();
        TestEqual(TEXT("Airborne wheels do not paint the ground below"),E->Stamps.Num(),Before);
        C->SetActorLocation(FVector(7000,0,90),false,nullptr,ETeleportType::TeleportPhysics);E->SampleTyres();TestEqual(TEXT("Teleport cannot draw a connecting blood line"),E->Stamps.Num(),Before);
        TestTrue(TEXT("Per-event stamp count is bounded"),E->Stamps.Num()<=ACRRunoverFX::MaxStamps);
        C->Destroy();E->Destroy();
    }
    auto* C=T.Car(FVector(0,0,90));C->ParkOnGround();
    auto* Plain=ACRRunoverFX::Spawn(T.W,FVector(0,0,0),FVector(900,0,0),C,nullptr,0);
    for(int I=0;I<6;++I){C->SetActorLocation(C->GetActorLocation()+FVector(40,0,0),false,nullptr,ETeleportType::TeleportPhysics);Plain->SampleTyres();}
    TestEqual(TEXT("Plain-blood variants never add tyre marks"),Plain->Stamps.Num(),1);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRunoverEdges,"CrashEscape.Gameplay.Runover.EdgeCases",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRunoverEdges::RunTest(const FString&)
{
    FRunoverWorld T;
    // A failed initial ground trace must never make clean tyres paint later.
    {
        auto* C=T.Car(FVector(0,0,90));C->ParkOnGround();
        auto* E=ACRRunoverFX::Spawn(T.W,FVector(0,0,2000),FVector(900,0,0),C,nullptr,2);
        for(int I=0;I<6;++I){C->SetActorLocation(C->GetActorLocation()+FVector(32,0,0),false,nullptr,ETeleportType::TeleportPhysics);E->SampleTyres();}
        TestEqual(TEXT("No ground stain means no contaminated tyres later"),E->Stamps.Num(),0);C->Destroy();E->Destroy();
    }
    // The trace must not jump between axles when driving backwards.
    for(bool Reverse:{false,true})for(int Variant:{2,8,11})
    {
        auto* C=T.Car(FVector(0,0,90));C->ParkOnGround();
        const FVector Velocity(Reverse?-900:900,0,0);C->Collision->SetPhysicsLinearVelocity(Velocity);
        auto* E=ACRRunoverFX::Spawn(T.W,FVector::ZeroVector,Velocity,C,nullptr,Variant);
        for(int I=0;I<15;++I){C->SetActorLocation(C->GetActorLocation()+Velocity.GetSafeNormal()*28,false,nullptr,ETeleportType::TeleportPhysics);E->SampleTyres();}
        int Left=0,Right=0;for(int I=1;I<E->Stamps.Num();++I){Left+=E->Stamps[I].Position.Y<0;Right+=E->Stamps[I].Position.Y>0;}
        TestTrue(TEXT("Tyre transfer exists in forward and reverse"),Left+Right>0);
        TestTrue(TEXT("Left-only, right-only and both-track styles respect actual wheel side"),Variant==8?Left>0&&Right==0:Variant==11?Right>0&&Left==0:Left>0&&Right>0);
        C->Destroy();E->Destroy();
    }
    {
        auto* C=T.Car(FVector(0,0,90));C->ParkOnGround();
        auto* E=ACRRunoverFX::Spawn(T.W,FVector::ZeroVector,FVector(900,0,0),C,nullptr,10);
        for(int I=0;I<15;++I)
        {
            const FRotator R(0,I*4.f,0);C->SetActorRotation(R,ETeleportType::TeleportPhysics);
            C->SetActorLocation(C->GetActorLocation()+R.Vector()*28,false,nullptr,ETeleportType::TeleportPhysics);E->SampleTyres();
        }
        TestTrue(TEXT("Turning wheels produce a curved transfer path"),E->Stamps.Num()>5);
        float DirectionChange=0;
        for(int I=1;I<E->Stamps.Num();++I)
        {
            const auto& S=E->Stamps[I];
            TestTrue(TEXT("Turning tread is finite, grounded, opaque and uses its own atlas tile"),!S.Position.ContainsNaN()&&FMath::Abs(S.Position.Z)<2&&S.Opacity>0&&S.Opacity<=1&&(S.Tile==14||S.Tile==15));
            DirectionChange=FMath::Max(DirectionChange,float(FMath::Abs(S.Direction.X)));
        }
        TestTrue(TEXT("Tread rotation follows the vehicle through a turn"),DirectionChange>.35f);C->Destroy();E->Destroy();
    }
    {
        auto* C=T.Car(FVector(0,0,90));C->ParkOnGround();C->DetachedMechanical=MAX_uint32;C->DetachedModules=MAX_uint32;
        auto* E=ACRRunoverFX::Spawn(T.W,FVector::ZeroVector,FVector(900,0,0),C,nullptr,2);
        for(int I=0;I<10;++I){C->SetActorLocation(C->GetActorLocation()+FVector(32,0,0),false,nullptr,ETeleportType::TeleportPhysics);E->SampleTyres();}
        TestEqual(TEXT("Detached wheels never produce tread decals"),E->Stamps.Num(),1);C->Destroy();E->Destroy();
    }
    {
        auto* C=T.Car(FVector(0,0,90));C->ParkOnGround();
        auto* E=ACRRunoverFX::Spawn(T.W,FVector::ZeroVector,FVector(900,0,0),C,nullptr,2);
        for(int I=0;I<4;++I){C->SetActorLocation(C->GetActorLocation()+FVector(32,0,0),false,nullptr,ETeleportType::TeleportPhysics);E->SampleTyres();}
        const int BeforeAir=E->Stamps.Num();const FVector Grounded=C->GetActorLocation();
        C->SetActorLocation(Grounded+FVector(50,0,200),false,nullptr,ETeleportType::TeleportPhysics);E->SampleTyres();
        C->SetActorLocation(Grounded+FVector(100,0,0),false,nullptr,ETeleportType::TeleportPhysics);E->SampleTyres();
        TestEqual(TEXT("Landing never bridges the airborne gap"),E->Stamps.Num(),BeforeAir);
        C->SetActorLocation(C->GetActorLocation()+FVector(32,0,0),false,nullptr,ETeleportType::TeleportPhysics);E->SampleTyres();
        TestTrue(TEXT("Contaminated wheels can leave new marks after landing"),E->Stamps.Num()>BeforeAir);
        C->Destroy();E->Destroy();
    }
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRunoverTerrain,"CrashEscape.Gameplay.Runover.UnevenTerrain",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRunoverTerrain::RunTest(const FString&)
{
    FRunoverWorld T;
    auto* Ground=T.W->SpawnActor<AActor>();auto* Mesh=NewObject<UProceduralMeshComponent>(Ground);Ground->SetRootComponent(Mesh);
    Mesh->SetCollisionProfileName(TEXT("BlockAll"));Mesh->SetCollisionObjectType(ECC_WorldStatic);Mesh->bUseComplexAsSimpleCollision=true;Mesh->bUseAsyncCooking=false;Mesh->RegisterComponent();
    TArray<FVector> V;TArray<int32> I;
    for(int X=-400;X<=400;X+=20)for(int Y:{-400,400})V.Add(FVector(X,Y,400+FMath::Max(X,0)*.55f));
    for(int K=0;K<40;++K){const int A=K*2;I.Append({A,A+2,A+3,A,A+3,A+1});}
    Mesh->CreateMeshSection(0,V,I,TArray<FVector>(),TArray<FVector2D>(),TArray<FColor>(),TArray<FProcMeshTangent>(),true);
    // The contact is flat, but the same stain crosses onto a rising grade.
    // Merely aligning to the normal at its centre is insufficient.
    for(int Variant=0;Variant<16;++Variant)
    {
        auto* E=ACRRunoverFX::Spawn(T.W,FVector(-20,0,402),FVector(900,0,0),nullptr,nullptr,Variant);
        if(!TestEqual(TEXT("A crease receives one initial stain"),E->Decals.Num(),1))continue;
        const auto& S=E->Stamps[0];auto* D=E->Decals[0].Get();
        TestTrue(TEXT("Projection reaches the adjacent raised grade"),D->DecalSize.X>20&&D->DecalSize.X<=96);
        const FVector Along(S.Direction),Across=FVector::CrossProduct(FVector(S.Normal),Along);
        for(int X=-4;X<=4;++X)for(int Y=-4;Y<=4;++Y)
        {
            const FVector P=FVector(S.Position)+Along*(Y/4.f*S.Size.Y*.49f)+Across*(X/4.f*S.Size.X*.49f);FHitResult H;
            const bool Hit=T.W->LineTraceSingleByObjectType(H,P+FVector(0,0,150),P-FVector(0,0,150),FCollisionObjectQueryParams(ECC_WorldStatic));
            TestTrue(TEXT("Every sample remains on the continuous test terrain"),Hit&&H.GetComponent()==Mesh);
            if(Hit)TestTrue(TEXT("The full stain fits inside the decal projection across the crease"),FMath::Abs(D->GetComponentTransform().InverseTransformPosition(H.ImpactPoint).X)<D->DecalSize.X);
        }
        E->Destroy();
    }
    auto* Flat=ACRRunoverFX::Spawn(T.W,FVector(-2000,0,2),FVector(900,0,0),nullptr,nullptr,1);
    if(!TestTrue(TEXT("Flat decal available before checking projection"),Flat&&Flat->Decals.Num()>0))return false;
    TestEqual(TEXT("Flat terrain keeps the shallow projection budget"),Flat->Decals[0]->DecalSize.X,16.);
    auto* Slope=ACRRunoverFX::Spawn(T.W,FVector(240,0,534),FVector(900,0,0),nullptr,nullptr,0);
    if(!TestTrue(TEXT("Slope stamp and decal available"),Slope&&Slope->Stamps.Num()>0&&Slope->Decals.Num()>0))return false;
    TestTrue(TEXT("A slope uses its ground normal"),Slope->Stamps[0].Normal.Z>.8&&Slope->Stamps[0].Normal.Z<.95);
    TestEqual(TEXT("A planar slope does not require a deep projection"),Slope->Decals[0]->DecalSize.X,16.);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRunoverDrag,"CrashEscape.Gameplay.Runover.GroundDrag",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRunoverDrag::RunTest(const FString&)
{
    FRunoverWorld T;
    for(bool Reverse:{false,true})
    {
        const float Sign=Reverse?-1.f:1.f;
        auto* C=T.Car(FVector(0,0,90));C->ParkOnGround();C->Collision->SetSimulatePhysics(false);C->SetActorTickEnabled(false);
        auto* D=T.Person(FVector(Sign*190,0,100));D->SetActorTickEnabled(false);
        auto* E=ACRRunoverFX::Spawn(T.W,FVector(Sign*190,0,1),FVector(Sign*900,0,0),C,D,0);
        E->SampleDrag();const int Initial=E->Stamps.Num();
        for(int I=0;I<8;++I)E->SampleDrag();
        TestEqual(TEXT("Stopped vehicle does not paint a timed stripe"),E->Stamps.Num(),Initial);
        E->StartedAt-=.18f; // Inspect the prone stage after the short continuous fall.
        for(int I=1;I<=7;++I)
        {
            C->SetActorLocationAndRotation(FVector(Sign*I*24,I*I*2,90),FRotator(0,I*4,0),false,nullptr,ETeleportType::TeleportPhysics);
            E->SampleDrag();E->Tick(1.f/60);
            TestTrue(TEXT("Dragged silhouette stays below bonnet height, no upward arc"),E->BodyEcho->Bounds.Origin.Z+E->BodyEcho->Bounds.BoxExtent.Z<110);
        }
        TestTrue(TEXT("Both forward and reverse strikes leave a moving strip"),E->Stamps.Num()>Initial+2);
        const FVector Expected=C->GetActorTransform().TransformPosition(FVector(Sign*190,0,0));
        TestTrue(TEXT("Drag follows the actual turn"),FVector::Dist2D(E->DragPoint,Expected)<2);
        for(int I=Initial;I<E->Stamps.Num();++I)
            TestTrue(TEXT("Continuous smears stay on ground and use the solid streak tile"),E->Stamps[I].Tile==1&&FMath::Abs(E->Stamps[I].Position.Z)<2);
        const int BeforeTeleport=E->Stamps.Num();const FVector Last=E->DragPoint;
        C->SetActorLocation(C->GetActorLocation()+FVector(2000,0,400),false,nullptr,ETeleportType::TeleportPhysics);E->SampleDrag();
        TestEqual(TEXT("Teleport cannot paint a bridge across the map"),E->Stamps.Num(),BeforeTeleport);
        TestTrue(TEXT("Character is released at last ground contact"),FVector(E->DragPoint).Equals(Last,1));
        C->Destroy();D->Destroy();E->Destroy();
    }
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRocketPedestrians,"CrashEscape.Gameplay.Runover.RocketPedestrians",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRocketPedestrians::RunTest(const FString&)
{
    FRunoverWorld T;
    auto Fire=[&](ACRDriver* Person,FVector Point)
    {
        auto* Rocket=T.W->SpawnActor<ACRRocket>(Point,FRotator::ZeroRotator,T.Params);
        FHitResult H;H.ImpactPoint=Point;H.ImpactNormal=FVector::UpVector;
        const int Before=T.Count();Rocket->Hit(nullptr,Person,nullptr,FVector::ZeroVector,H);
        const int After=T.Count();Rocket->Hit(nullptr,Person,nullptr,FVector::ZeroVector,H);
        TestEqual(TEXT("Duplicate rocket callback never creates a second death effect"),T.Count(),After);
        return After-Before;
    };
    auto* Direct=T.Person(FVector(0,0,100));Direct->ProtectedUntil=0;
    TestEqual(TEXT("Direct rocket kills exposed human and creates one effect"),Fire(Direct,FVector(-45,0,100)),1);
    TestTrue(TEXT("Rocket is terminal on foot"),Direct->bDead&&Direct->HumanHealth==0);
    ACRRunoverFX* E=nullptr;for(TActorIterator<ACRRunoverFX> It(T.W);It;++It)if(It->Victim==Direct)E=*It;
    if(TestNotNull(TEXT("Rocket radial event exists"),E))
    {
        TestTrue(TEXT("Radial mark has central stain and satellites"),E->bRadial&&E->Stamps.Num()>8);
        bool Quadrant[4]={};
        for(int I=0;I<E->Stamps.Num();++I)
        {
            const auto& S=E->Stamps[I];TestTrue(TEXT("No tread or drag tile in explosion splatter"),S.Tile==7||S.Tile==11);
            TestTrue(TEXT("Splashes sit on ground"),FMath::Abs(S.Position.Z)<2);
            if(I)Quadrant[(S.Position.X<0?1:0)+(S.Position.Y<0?2:0)]=true;
        }
        TestTrue(TEXT("Splatter reaches all four directions"),Quadrant[0]&&Quadrant[1]&&Quadrant[2]&&Quadrant[3]);
        const int N=E->Stamps.Num();T.Tick(70);TestEqual(TEXT("Explosion never grows a tyre trail"),E->Stamps.Num(),N);TestFalse(TEXT("Rocket victim disappears"),E->EchoVisible());
    }
    auto* Protected=T.Person(FVector(0,2000,100));Protected->ProtectedUntil=1000;
    TestEqual(TEXT("Ejection protection is retained for rockets"),Fire(Protected,FVector(-40,2000,100)),0);TestFalse(TEXT("Protected person survives"),Protected->bDead);
    auto* Passenger=T.Person(FVector(0,4000,100));auto* Car=T.Car(FVector(0,4000,100));Passenger->Vehicle=Car;Car->Driver=Passenger;
    Fire(Passenger,FVector(-60,4000,100));TestFalse(TEXT("Car occupant is not killed as an exposed pedestrian"),Passenger->bDead);Passenger->Vehicle=nullptr;Car->Driver=nullptr;Car->Destroy();
    auto* Covered=T.Person(FVector(0,6000,100));Covered->ProtectedUntil=0;
    auto* Wall=T.W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(Wall);Wall->SetRootComponent(B);B->SetBoxExtent(FVector(15,200,200));B->SetWorldLocation(FVector(-100,6000,120));B->SetCollisionProfileName(TEXT("BlockAll"));B->SetCollisionObjectType(ECC_WorldStatic);B->RegisterComponent();
    Fire(Covered,FVector(-190,6000,100));TestFalse(TEXT("Solid wall blocks rocket damage and blood"),Covered->bDead);
    auto* C=T.Car(FVector(-300,6000,100));C->Collision->SetPhysicsLinearVelocity(FVector(1200,0,0));Covered->ReceiveCarImpact(C,Covered->GetActorLocation());TestFalse(TEXT("Predictive car sweep cannot kill through wall"),Covered->bDead);
    auto* Near=T.Person(FVector(0,8000,100));Near->ProtectedUntil=0;
    auto* Edge=T.Person(FVector(310,8000,100));Edge->ProtectedUntil=0;
    auto* R=T.W->SpawnActor<ACRRocket>(FVector(0,8000,70),FRotator::ZeroRotator,T.Params);FHitResult H;H.ImpactPoint=R->GetActorLocation();H.ImpactNormal=FVector::UpVector;
    T.W->LineTraceSingleByObjectType(H,FVector(0,8000,70),FVector(0,8000,-30),FCollisionObjectQueryParams(ECC_WorldStatic));
    R->Hit(nullptr,H.GetActor(),H.GetComponent(),FVector::ZeroVector,H);
    TestTrue(TEXT("Inner blast kills exposed character"),Near->bDead);
    TestTrue(TEXT("Edge of blast damages but does not guarantee death"),!Edge->bDead&&Edge->HumanHealth<100&&Edge->HumanHealth>0);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRunoverFall,"CrashEscape.Gameplay.Runover.FallTransition",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRunoverFall::RunTest(const FString&)
{
    FRunoverWorld T;auto* D=T.Person(FVector(0,0,100));D->SetActorTickEnabled(false);
    auto* E=ACRRunoverFX::Spawn(T.W,FVector::ZeroVector,FVector(1000,0,0),nullptr,D,0);
    E->StartedAt=-.01f;E->Tick(.01f);const auto Before=E->BodyEcho->GetComponentQuat();
    E->StartedAt=-.08f;E->Tick(.01f);const auto During=E->BodyEcho->GetComponentQuat();
    E->StartedAt=-.2f;E->Tick(.01f);const auto After=E->BodyEcho->GetComponentQuat();
    TestTrue(TEXT("Fall has an intermediate pose, not a teleport from standing to prone"),Before.AngularDistance(During)>.3f&&During.AngularDistance(After)>.3f);
    TestTrue(TEXT("Prone body stays below bonnet without an upward launch"),E->BodyEcho->Bounds.Origin.Z+E->BodyEcho->Bounds.BoxExtent.Z<110);
    float LowestBone=FLT_MAX;for(int I=1;I<E->BodyEcho->GetNumBones();++I)LowestBone=FMath::Min(LowestBone,float(E->BodyEcho->GetBoneLocationByName(E->BodyEcho->GetBoneName(I),EBoneSpaces::WorldSpace).Z));
    TestTrue(TEXT("Visible skeletal pose rests on the ground, not inflated render bounds"),LowestBone>=-4&&LowestBone<25);
    return true;
}
#endif
