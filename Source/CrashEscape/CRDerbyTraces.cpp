#include "CRDerbyTraces.h"
#include "CRChaosAbilities.h"
#include "CRMagnetSalvage.h"
#include "CRWorkshopTimber.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
constexpr int32 OilKey=-1,SkidKey=-2,WoodKey=-3,LightKey=-4;
constexpr int32 PartLimit=24,OilLimit=96,SkidLimit=1024,RubbleLimit=24;

bool HasNearbyCar(UWorld* W,const FVector& Point)
{
    for(TActorIterator<ACRVehicle> It(W);It;++It)
        if(It->Health>0&&FVector::DistSquared(It->GetActorLocation(),Point)<FMath::Square(450.))return true;
    return false;
}
}

bool UCRDerbyTraces::KeepSalvage(AActor& Piece)
{
    // Called at the normal removal deadline, never cap the fresh parts budget.
    // The existing actor remains the only source that a magnet may claim.
    UWorld* W=GetWorld();
    if(!W||W->bIsTearingDown||Piece.GetWorld()!=W||!Piece.HasAuthority()||Piece.IsActorBeingDestroyed()||
        !CRMagnetSalvage::Reusable(Piece))return false;
    const auto* State=W->GetGameState<ACRGameState>();
    if(!State||State->bOver||State->bLobby||State->bOvertime)return false;
    Salvage.RemoveAll([](const TWeakObjectPtr<AActor>& A){return !A.IsValid()||A->IsActorBeingDestroyed();});
    if(Salvage.Contains(&Piece))return true;
    if(Piece.GetActorLocation().Z<W->GetWorldSettings()->KillZ||Piece.GetVelocity().SizeSquared()>FMath::Square(120.))return false;
    if(Salvage.Num()>=PartLimit)
    {
        const int32 Slot=Salvage.IndexOfByPredicate([W](const TWeakObjectPtr<AActor>& Old)
        {
            return !HasNearbyCar(W,Old->GetActorLocation());
        });
        if(Slot==INDEX_NONE||!Salvage[Slot]->Destroy())return false;
        Salvage.RemoveAt(Slot,1,EAllowShrinking::No);
    }
    Salvage.Add(&Piece);
    return true;
}

void UCRDerbyTraces::Watch(AActor& Source)
{
    if(Source.GetNetMode()!=NM_DedicatedServer)
        Source.OnDestroyed.AddUniqueDynamic(this,&UCRDerbyTraces::Retire);
}

UInstancedStaticMeshComponent* UCRDerbyTraces::Layer(int32 Key,UInstancedStaticMeshComponent* Source)
{
    UWorld* W=GetWorld();
    if(!W||W->bIsTearingDown||W->GetNetMode()==NM_DedicatedServer)return nullptr;
    auto& Pool=Layers.FindOrAdd(Key);
    if(auto* Existing=Pool.Mesh.Get())return Existing;
    UStaticMesh* Asset=nullptr;
    if(Source)Asset=Source->GetStaticMesh();
    else Asset=LoadObject<UStaticMesh>(nullptr,
        Key==OilKey?TEXT("/Engine/BasicShapes/Cylinder.Cylinder"):TEXT("/Engine/BasicShapes/Cube.Cube"));
    if(!Asset)return nullptr;
    if(!Host.IsValid())
    {
        FActorSpawnParameters Options;
        Options.ObjectFlags|=RF_Transient;
        auto* Owner=W->SpawnActor<AActor>(FVector::ZeroVector,FRotator::ZeroRotator,Options);
        if(!Owner)return nullptr;
        Owner->SetActorEnableCollision(false);
        Owner->SetActorTickEnabled(false);
        Owner->Tags.Add(TEXT("CR_MatchHistory"));
        auto* Root=NewObject<USceneComponent>(Owner);
        Owner->SetRootComponent(Root);
        Root->RegisterComponent();
        Host=Owner;
    }
    auto* C=NewObject<UInstancedStaticMeshComponent>(Host.Get());
    C->SetupAttachment(Host->GetRootComponent());
    C->SetMobility(EComponentMobility::Movable);
    C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    C->SetGenerateOverlapEvents(false);
    C->SetCanEverAffectNavigation(false);
    C->SetCastShadow(false);
    C->SetCullDistances(0,9000);
    C->SetStaticMesh(Asset);
    if(Key==SkidKey)C->SetNumCustomDataFloats(2);
    if(Source)
    {
        for(int32 I=0;I<Source->GetNumMaterials();++I)C->SetMaterial(I,Source->GetMaterial(I));
    }
    else
    {
        auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype"));
        if(!Base)return nullptr;
        auto* Paint=UMaterialInstanceDynamic::Create(Base,C);
        // Faded dry residue has none of the active slick's iridescent sheen.
        const FColor Tint=Key==OilKey?FColor(61,56,49):Key==WoodKey?FColor(116,73,43):FColor(76,84,86);
        Paint->SetVectorParameterValue(TEXT("Color"),FLinearColor::FromSRGBColor(Tint));
        C->SetMaterial(0,Paint);
    }
    C->RegisterComponent();
    Pool.Mesh=C;
    Pool.Cursor=0;
    return C;
}

void UCRDerbyTraces::Write(int32 Key,int32 Capacity,const FTransform& Pose,
    UInstancedStaticMeshComponent* Source,float Strength)
{
    auto* C=Layer(Key,Source);
    if(!C)return;
    auto& Pool=Layers.FindChecked(Key);
    int32 Slot=Pool.Cursor;
    if(Key==OilKey)
    {
        // The same drum can respawn. Refresh its stain rather than stacking
        // coplanar disks. Adjacent decks are distinguished by 3D distance.
        for(int32 I=0;I<C->GetInstanceCount();++I)
        {
            FTransform Prior;
            if(C->GetInstanceTransform(I,Prior,true)&&FVector::DistSquared(Pose.GetLocation(),Prior.GetLocation())<900.)
            {
                C->UpdateInstanceTransform(I,Pose,true,false,true);
                return;
            }
        }
    }
    if(Slot<C->GetInstanceCount())C->UpdateInstanceTransform(Slot,Pose,true,false,true);
    else Slot=C->AddInstance(Pose,true);
    if(Key==SkidKey&&Slot!=INDEX_NONE)
    {
        C->SetCustomDataValue(Slot,0,.4f*Strength,false);
        C->SetCustomDataValue(Slot,1,float(Pose.GetScale3D().X*100.),false);
    }
    Pool.Cursor=(Pool.Cursor+1)%Capacity;
}

void UCRDerbyTraces::Skid(UInstancedStaticMeshComponent& Source,const FVector& Point,
    const FQuat& Orientation,const FVector& Size,float Strength)
{
    Write(SkidKey,SkidLimit,FTransform(Orientation,Point,Size/100.),&Source,Strength);
}

void UCRDerbyTraces::Settled(int32 Material,UInstancedStaticMeshComponent& Source,const FTransform& Pose)
{
    Write(Material,RubbleLimit,Pose,&Source);
}

void UCRDerbyTraces::Stamp(int32 Key,const FVector& Point,FVector Axis,const FVector& Size)
{
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(TraceResidueGround),false);
    if(!GetWorld()->LineTraceSingleByObjectType(Hit,Point+FVector(0,0,45),Point-FVector(0,0,95),
        FCollisionObjectQueryParams(ECC_WorldStatic),Query)||Hit.ImpactNormal.Z<.55)return;
    // The input is already on the right deck. Stay clear of lane overlays.
    const FQuat Orientation=FRotationMatrix::MakeFromZX(Hit.ImpactNormal,Axis).ToQuat();
    const FVector Centre=Hit.ImpactPoint+Hit.ImpactNormal*(Key==OilKey?2.45:Size.Z*.48);
    Write(Key,Key==OilKey?OilLimit:RubbleLimit,FTransform(Orientation,Centre,Size/100.));
}

void UCRDerbyTraces::Retire(AActor* Source)
{
    UWorld* W=GetWorld();
    if(!W||W->bIsTearingDown||!Source||W->GetNetMode()==NM_DedicatedServer)return;
    const auto* State=W->GetGameState<ACRGameState>();
    if(!State||State->bOver||State->bLobby)return;
    if(const auto* Trap=Cast<ACRRoadTrap>(Source))
    {
        // This is the oil actor's destruction callback. Never spawn another
        // trap, alter OilUntil or prolong the native ten-second lifetime.
        if(Trap->Kind!=ECRPickupKind::Oil||
            State->GetServerWorldTimeSeconds()<FMath::Max(Trap->BornAt,Trap->OilStopAt)+9.8f)return;
        if(Trap->OilSamples.IsEmpty())
        {
            const FVector P=Trap->GetActorLocation();
            Stamp(OilKey,P,FVector(1,.2,0),{350,269,.35});
            Stamp(OilKey,P+FVector(-115,52,0),FVector(1,-.6,0),{188,146,.49});
            Stamp(OilKey,P+FVector(157,-55,0),FVector(1,-1,0),{124,102,.6});
            Stamp(OilKey,P+FVector(-175,-101,0),FVector::RightVector,{42,33,.25});
            return;
        }
        for(int32 I=0;I<Trap->OilSamples.Num();I+=2)
        {
            const auto& Sample=Trap->OilSamples[I];
            const FVector Width=Sample.Right-Sample.Left;
            const double Diameter=FMath::Clamp(Width.Size()*.76,84.,220.);
            Stamp(OilKey,Sample.Center,Width,{Diameter,163.+15.*FMath::Sin(I*1.7),.26+.08*(I%3)});
        }
    }
    else if(const auto* Pole=Cast<ACRWorkshopTimber>(Source);Pole&&Pole->bFallen)
    {
        // Leave small charred splinters or bent plating at the grounded end.
        const FVector Axis=Pole->GetActorUpVector().GetSafeNormal2D();
        if(Axis.IsNearlyZero())return;
        const FVector End=Pole->GetActorLocation()-Axis*(Pole->HeightCm*.34);
        const FVector Side=FVector::UpVector^Axis;
        const int32 Key=Pole->bFloodlight?LightKey:WoodKey;
        Stamp(Key,End,Axis,{117,21,8});
        Stamp(Key,End+Side*37.,Axis+Side*.38,{74,14,6});
        Stamp(Key,End-Axis*58.-Side*42.,Axis-Side*.73,{55,13,5});
    }
}

#if WITH_DEV_AUTOMATION_TESTS
#include "CRMovingFleetData.h"
#include "CRPanelDebris.h"
#include "CRPersistentDebris.h"
#include "CRPolishFX.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRDerbyTracesTest,"CrashEscape.Gameplay.DerbyTraces",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRDerbyTracesTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
    State->StartTime=-10.f;State->EndTime=1000.f;
    W->BeginPlay();State->HandleBeginPlay();
    auto* Ground=W->SpawnActor<AActor>();
    auto* Floor=NewObject<UBoxComponent>(Ground);
    Ground->SetRootComponent(Floor);
    Floor->SetBoxExtent(FVector(8000,8000,20));Floor->SetWorldLocation({0,0,-20});
    Floor->SetCollisionProfileName(TEXT("BlockAll"));Floor->SetMobility(EComponentMobility::Static);Floor->RegisterComponent();
    auto Tick=[&](int32 Count)
    {
        for(int32 I=0;I<Count;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/30.f);}
    };
    auto* History=W->GetSubsystem<UCRDerbyTraces>();
    if(TestNotNull(TEXT("One match owns its own history"),History))
    {
        auto Count=[History](int32 Key)
        {
            const auto* Batch=History->Layers.Find(Key);
            return Batch&&Batch->Mesh.IsValid()?Batch->Mesh->GetInstanceCount():0;
        };
        TestTrue(TEXT("No history created before the first event"),History->Layers.IsEmpty()&&History->Salvage.IsEmpty());
        const FTransform T(FVector(0,0,4));
        auto* Oil=W->SpawnActorDeferred<ACRRoadTrap>(ACRRoadTrap::StaticClass(),T,nullptr,nullptr,
            ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        Oil->Kind=ECRPickupKind::Oil;
        Oil->BornAt=Oil->OilStopAt=State->GetServerWorldTimeSeconds();
        Oil->FinishSpawning(T);
        History->Watch(*Oil);
        TWeakObjectPtr<ACRRoadTrap> Wet=Oil;
        Tick(294);
        TestTrue(TEXT("Native oil remains active at t=9.8s, no dry double"),Wet.IsValid()&&Count(OilKey)==0);
        Tick(14);
        int32 Hazards=0;
        for(TActorIterator<ACRRoadTrap> It(W);It;++It)++Hazards;
        TestTrue(TEXT("Exactly one faded stain and no gameplay trap after ten seconds"),
            !Wet.IsValid()&&!Hazards&&Count(OilKey)==4);
        History->Stamp(OilKey,FVector(0,0,4),FVector::ForwardVector,{200,150,.3});
        TestEqual(TEXT("Repeated spill does not stack overlapping marks"),Count(OilKey),4);

        auto* FX=ACRPolishFX::Get(W);
        if(TestNotNull(TEXT("Transient FX pool available"),FX))
        {
            FX->Mark(FVector(-90,600,0),FVector(90,600,0),FVector::UpVector,20,1);
            Tick(570);
            TestTrue(TEXT("All six expired brake segments leave the transient pool"),
                !FX->ParticleCount()&&Count(SkidKey)==6);
            auto* Original=FX->FXLayers[ACRPolishFX::Skid].Get();
            for(int32 I=0;I<SkidLimit+16;++I)
                History->Skid(*Original,FVector(0,I,.3),FQuat::Identity,FVector(20,18,1),.8f);
            for(int32 I=0;I<RubbleLimit+8;++I)
                History->Settled(0,*Original,FTransform(FVector(700,20.*I,2)));
            TestEqual(TEXT("Persistent skid ring stays bounded"),Count(SkidKey),SkidLimit);
            TestEqual(TEXT("Broken scenery ring stays bounded"),Count(0),RubbleLimit);
        }
        for(const auto& Pair:History->Layers)
        {
            auto* Batch=Pair.Value.Mesh.Get();
            TestTrue(TEXT("Residue cannot interact, block a route or affect navigation"),
                Batch&&Batch->GetCollisionEnabled()==ECollisionEnabled::NoCollision&&
                !Batch->GetGenerateOverlapEvents()&&!Batch->CanEverAffectNavigation());
        }
        UStaticMesh* Rim=nullptr;
        const auto& Model=CRMovingFleet::ActiveModels[0];
        for(int32 I=0;I<Model.Count&&!Rim;++I)
            if(Model.Parts[I].Type==2)Rim=LoadObject<UStaticMesh>(nullptr,Model.Parts[I].Path);
        if(TestNotNull(TEXT("Authored wheel"),Rim))
        {
            auto Piece=[&](int32 I)
            {
                auto* Panel=W->SpawnActor<ACRPanelDebris>(FVector(-1200,100.*I,110),FRotator::ZeroRotator);
                Panel->PanelMesh=Rim;
                return Panel;
            };
            auto* First=Piece(0);
            TWeakObjectPtr<AActor> Oldest=First;
            First->bStructural=true;
            TestFalse(TEXT("Not a structural piece"),History->KeepSalvage(*First));
            First->bStructural=false;
            CRDebris::Schedule(First,.2f);Tick(12);
            TestTrue(TEXT("The original pickup survives ordinary cleanup exactly once"),
                Oldest.IsValid()&&History->KeepSalvage(*First)&&History->Salvage.Num()==1);
            for(int32 I=1;I<=PartLimit;++I)History->KeepSalvage(*Piece(I));
            TestTrue(TEXT("Oldest unused part recycled once the reserve is full"),
                !Oldest.IsValid()&&History->Salvage.Num()==PartLimit);
            if(!History->Salvage.IsEmpty())
            {
                History->Salvage.Last()->Destroy();
                TestTrue(TEXT("A consumed donor leaves one reusable slot"),
                    History->KeepSalvage(*Piece(PartLimit+1))&&History->Salvage.Num()==PartLimit);
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Derby traces: reusable %d, skids %d, rubble %d, dry oil %d, hazards %d"),
            History->Salvage.Num(),Count(SkidKey),Count(0),Count(OilKey),Hazards);
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    return true;
}
#endif
