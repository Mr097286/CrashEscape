#include "CRGame.h"
#include "CRBombShard.h"
#include "CRVehicleUnderbody.h"
#include "ProceduralMeshComponent.h"
#include "CRMovingFleetData.h"
#include "CRFleetPanelData.h"
#include "CRDentZones.h"
#include "CRVehicleSize.h"
#include "CRPanelDebris.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "PhysicsEngine/BodySetup.h"
#include "Misc/AutomationTest.h"


#if WITH_DEV_AUTOMATION_TESTS
namespace
{
struct FFleetDamageWorld
{
    UWorld* W;
    FActorSpawnParameters P;
    FFleetDamageWorld()
    {
        W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
        auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->StartTime=-10;S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
        auto* Floor=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(B);B->SetBoxExtent(FVector(20000,20000,25));B->SetWorldLocation(FVector(0,0,-25));B->SetCollisionProfileName(TEXT("BlockAll"));B->SetMobility(EComponentMobility::Static);B->RegisterComponent();
        P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    }
    void Tick(int N){for(int I=0;I<N;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}}
    ACRVehicle* Car(ECRVehicleKind Kind,FVector Position)
    {
        auto* C=W->SpawnActor<ACRVehicle>(Position,FRotator::ZeroRotator,P);C->Configure(Kind);C->ParkOnGround();return C;
    }
    ACRDriver* Bot(FVector Position)
    {
        auto* C=Car(ECRVehicleKind::Muscle,Position);auto* D=W->SpawnActor<ACRDriver>(C->GetActorLocation()+FVector(0,-270,0),FRotator::ZeroRotator,P);
        W->SpawnActor<AAIController>()->Possess(D);D->Enter(C);D->SetActorTickEnabled(false);D->bBot=true;D->BotStyle=ECRBotStyle::Rammer;D->bBotStyleAssigned=true;return D;
    }
    ~FFleetDamageWorld(){W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);}
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRWheelReleaseContact,"CrashEscape.Damage.WheelReleaseContact",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRWheelReleaseContact::RunTest(const FString&)
{
    FFleetDamageWorld F;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        const FString Label=FString::Printf(TEXT("kind=%d "),int32(Model.Kind));
        auto* Car=F.Car(Model.Kind,FVector(0,int32(Model.Kind)*500,110));
        if(!TestTrue(Label+TEXT("body present"),Car->HasMechanicalModel())){Car->Destroy();continue;}
        Car->SetActorRotation(FRotator(0,37,0),ETeleportType::TeleportPhysics);
        const FTransform Pose=Car->GetActorTransform();
        const auto Zones=CRDentZones::ForVehicle(*Car,*Car->MechanicalParts[0]);
        const float Full=Car->MaxHealth();
        // All cases cross the exact same health and accumulated-impact gates.
        auto Hit=[&](const FVector& Local)
        {
            Car->Health=Full*.30f;Car->ImpactCount=6;
            Car->Damage(Full*.10f,Pose.TransformPosition(Local),false,0,false,Full*.20f);
        };
        for(const FVector& Local:{Zones.FrontBumper.GetCenter(),Zones.RearBumper.GetCenter(),FVector(0,0,Model.Extent.Z)})
        {
            Car->PanelWear[7]=100;
            Hit(Local);
            TestTrue(Label+TEXT("nonlocal strike leaves a dent but keeps even a damaged mount"),
                !Car->Dents.IsEmpty()&&Car->MissingMechanicalWheels()==0);
            Car->RepairAtGarage();
        }
        Car->Health=Full*.30f;Car->ImpactCount=6;Car->Damage(Full*.10f);
        TestEqual(Label+TEXT("damage without a contact cannot pick an arbitrary tyre"),Car->MissingMechanicalWheels(),0);
        Car->RepairAtGarage();
        int32 Wheel=0;
        for(int32 I=0;I<Model.Count;++I)
        {
            const auto& Part=Model.Parts[I];
            if(Part.Type!=2)continue;
            Hit(Part.Offset);
            TestTrue(Label+TEXT("direct contact releases only the targeted wheel"),
                Car->MissingMechanicalWheels()==1&&Car->IsMechanicalWheelMissing(Wheel));
            Car->RepairAtGarage();
            TestTrue(Label+TEXT("repair restores wheel and suspension"),
                Car->MissingMechanicalWheels()==0&&Car->SuspensionDamage(Wheel)==0.f);
            // Same impact just beyond the tread, once intact and once loose.
            const FVector Arch=Part.Offset+FVector(0,0,Part.Radius+12.);
            Hit(Arch);
            TestEqual(Label+TEXT("intact mount survives arch impact"),Car->MissingMechanicalWheels(),0);
            Car->RepairAtGarage();
            Car->PanelWear[7+Wheel]=100;
            Hit(Arch);
            TestTrue(Label+TEXT("failed mount can release only its own wheel on arch impact"),
                Car->MissingMechanicalWheels()==1&&Car->IsMechanicalWheelMissing(Wheel));
            Car->RepairAtGarage();
            ++Wheel;
        }
        TestEqual(Label+TEXT("all tyre ordinals exercised"),Wheel,Car->WheelCount());
        Car->Destroy();
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFleetDebrisGeometry,"CrashEscape.Physics.FleetDebrisGeometry",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFleetDebrisGeometry::RunTest(const FString&)
{
    FFleetDamageWorld F;
    TestFalse(TEXT("Retired bulldozer cannot be selected"),CRMovingFleet::IsSelectable(int32(ECRVehicleKind::Ram)));
    TestFalse(TEXT("Invalid saved kind is rejected"),CRMovingFleet::IsSelectable(256+int32(ECRVehicleKind::Muscle)));
    for(int Seed=0;Seed<3;++Seed)
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        auto* C=F.Car(Model.Kind,FVector(0,0,100));F.Tick(45);C->ImpactCount=Seed*97;C->ShatterFromBomb();
        TArray<ACRBombShard*> Pieces;
        for(TActorIterator<ACRBombShard> It(F.W);It;++It)if(It->GetOwner()==C)Pieces.Add(*It);
        TestTrue(TEXT("Explosion produces multiple original pieces"),Pieces.Num()>=5);
        float MaxLaunch=0;
        for(auto* Piece:Pieces)
        {
            TestTrue(TEXT("Visible mesh is the simulated root, without a separate box"),Piece->GetRootComponent()==Piece->Mesh&&Piece->Mesh==Piece->Body);
            TestTrue(TEXT("Fragment is physically simulated"),Piece->Body->IsSimulatingPhysics());
            TestTrue(TEXT("Fragment uses authored simple collision"),Piece->Asset&&Piece->Asset->GetBodySetup()&&Piece->Asset->GetBodySetup()->AggGeom.GetElementCount()>0);
            MaxLaunch=FMath::Max(MaxLaunch,float(Piece->GetVelocity().Z));
        }
        TestTrue(TEXT("Debris vertical launch is bounded"),MaxLaunch<=421);
        F.Tick(600);
        int Settled=0;
        for(auto* Piece:Pieces)
        {
            const FVector V=Piece->GetVelocity();const FBox Bounds=Piece->Mesh->Bounds.GetBox();
            TestTrue(TEXT("No non-finite transforms or fragments below floor"),!V.ContainsNaN()&&!Piece->GetActorLocation().ContainsNaN()&&Bounds.Max.Z>-5);
            if(Bounds.Min.Z>=70||Bounds.Max.Z<0)AddInfo(FString::Printf(TEXT("DEBRIS_POSITION %s min=%s max=%s speed=%.1f"),*Piece->Asset->GetPathName(),*Bounds.Min.ToString(),*Bounds.Max.ToString(),V.Size()));
            FHitResult Support;FCollisionQueryParams Q(SCENE_QUERY_STAT(DebrisSupport),false,Piece);Q.AddIgnoredActor(C);
            FCollisionObjectQueryParams Types;Types.AddObjectTypesToQuery(ECC_WorldStatic);Types.AddObjectTypesToQuery(ECC_PhysicsBody);
            const FVector Base(Bounds.GetCenter().X,Bounds.GetCenter().Y,Bounds.Min.Z);
            const FVector Extent(FMath::Max(1.,Bounds.GetExtent().X*.9),FMath::Max(1.,Bounds.GetExtent().Y*.9),2);
            const bool Supported=F.W->SweepSingleByObjectType(Support,Base+FVector(0,0,10),Base-FVector(0,0,14),FQuat::Identity,Types,FCollisionShape::MakeBox(Extent),Q);
            TestTrue(TEXT("Settled fragments rest on ground or another physical fragment"),Bounds.Min.Z<12||Supported);
            if(V.Size()<60)++Settled;
        }
        AddInfo(FString::Printf(TEXT("FLEET_DEBRIS kind=%d pieces=%d settled=%d max_initial_vertical=%.1f seed=%d"),int32(Model.Kind),Pieces.Num(),Settled,MaxLaunch,Seed));
        TestTrue(TEXT("Most fragments settle rather than keep bouncing"),Settled>=Pieces.Num()*.85f);
        for(auto* Piece:Pieces)Piece->Destroy();C->Destroy();F.Tick(2);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRDerbyHullAndBrakes,"CrashEscape.Damage.DerbyHullAndBrakes",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRDerbyHullAndBrakes::RunTest(const FString&)
{
    FFleetDamageWorld F;
    int32 Models=0;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        auto* Car=F.Car(Model.Kind,FVector(0,0,120));F.Tick(20);
        int32 Wheel=0;
        for(int32 Part=0;Part<Model.Count;++Part)if(Model.Parts[Part].Type==2)
        {
            auto* Disc=Car->WheelBrakes[Wheel*2].Get();
            auto* Caliper=Car->WheelBrakes[Wheel*2+1].Get();
            TestTrue(TEXT("Brake disc and caliper are present without extra wheel collision"),Disc->IsVisible()&&Caliper->IsVisible()&&Disc->GetStaticMesh()&&Caliper->GetStaticMesh()
                &&Disc->GetCollisionEnabled()==ECollisionEnabled::NoCollision&&Caliper->GetCollisionEnabled()==ECollisionEnabled::NoCollision);
            TestTrue(TEXT("Rotor size follows the actual wheel radius"),FMath::IsNearlyEqual(Disc->GetRelativeScale3D().X,Model.Parts[Part].Radius*.53,.01));
            ++Wheel;
        }
        const FVector Before=Car->GetActorLocation();
        Car->Damage(Car->MaxHealth()*2);
        TestTrue(TEXT("Car can be escaped during critical countdown"),Car->IsCritical()&&!Car->bBombShattered);
        const auto* CriticalFloor=Car->FindComponentByTag<UProceduralMeshComponent>(CRVehicleUnderbody::Tag);
        TestTrue(TEXT("Critical hull is sealed before detonation without changing collision"),CriticalFloor&&CriticalFloor->IsVisible()
            &&CriticalFloor->GetCollisionEnabled()==ECollisionEnabled::NoCollision);
        F.Tick(60);TestTrue(TEXT("Explosion is delayed"),Car->IsCritical()&&!Car->bBombShattered);
        F.Tick(130);
        int32 Hulls=0,Parts=0;
        for(TActorIterator<ACRBombShard> It(F.W);It;++It)if(It->GetOwner()==Car)
        {
            if(It->bCharredHull)
            {
                ++Hulls;
                auto* Floor=It->FindComponentByTag<UProceduralMeshComponent>(CRVehicleUnderbody::Tag);
                const FProcMeshSection* Section=Floor?Floor->GetProcMeshSection(0):nullptr;
                TestTrue(TEXT("Burnt hull has a visible underbody attached without extra collision"),Floor&&Floor->IsVisible()
                    &&Floor->GetAttachParent()==It->Mesh&&Floor->GetCollisionEnabled()==ECollisionEnabled::NoCollision);
                TestTrue(TEXT("Underbody faces cover the belly and the rear opening"),Section&&Section->bSectionVisible
                    &&Section->ProcVertexBuffer.ContainsByPredicate([](const FProcMeshVertex& V){return V.Normal.Z<-.9;})
                    &&Section->ProcVertexBuffer.ContainsByPredicate([](const FProcMeshVertex& V){return V.Normal.X<-.9;}));
                TestTrue(TEXT("Burnt hull has valid collision and remains near blast"),It->Body->IsSimulatingPhysics()&&It->Asset&&FVector::Dist2D(It->GetActorLocation(),Before)<850);
            }
            else ++Parts;
            It->Destroy();
        }
        TestTrue(TEXT("Detonation keeps one original hull and sheds loose parts"),Car->bBombShattered&&Hulls==1&&Parts>=2);
        Car->Destroy();F.Tick(2);++Models;
    }
    AddInfo(FString::Printf(TEXT("DERBY_FLEET vehicles=%d"),Models));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRMuscleFrontBacking,"CrashEscape.Damage.MuscleFrontBacking",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRMuscleFrontBacking::RunTest(const FString&)
{
    FFleetDamageWorld World;
    auto* Car=World.Car(ECRVehicleKind::Muscle,FVector(0,0,120));
    const auto CheckBacking=[this](AActor& Owner,UStaticMeshComponent* Shell)
    {
        auto* Backing=Owner.FindComponentByTag<UProceduralMeshComponent>(CRVehicleUnderbody::FrontBackingTag);
        TestTrue(TEXT("An opaque backing remains attached to the chassis without extra collision"),
            Backing&&Backing->IsVisible()&&Backing->GetAttachParent()==Shell&&Backing->GetMaterial(0)&&
            Backing->GetMaterial(0)->GetBlendMode()==BLEND_Opaque&&
            Backing->GetCollisionEnabled()==ECollisionEnabled::NoCollision);
        const auto* Section=Backing?Backing->GetProcMeshSection(0):nullptr;
        TestTrue(TEXT("Backing has a front-facing surface spanning the grille"),
            Section&&Section->SectionLocalBox.GetSize().Y>220.&&Section->SectionLocalBox.GetSize().Z>70.&&
            Section->ProcVertexBuffer.ContainsByPredicate([](const FProcMeshVertex& V){return V.Normal.X>.99;}));
    };
    TestNull(TEXT("Intact grille uses the original appearance"),Car->FindComponentByTag<UProceduralMeshComponent>(CRVehicleUnderbody::FrontBackingTag));
    const FVector Hit=Car->GetActorTransform().TransformPosition(Car->PanelHitPoint(0));
    for(int32 Impact=0;Impact<3&&!Car->IsPanelDetached(0);++Impact)Car->DamagePanels(Car->MaxHealth(),Hit);
    TestTrue(TEXT("Damage separates the grille while the car can still drive"),Car->IsPanelDetached(0)&&Car->Health>0);
    CheckBacking(*Car,Car->FleetPanels[7]);
    Car->ResetPanelDamage();
    const auto* Repaired=Car->FindComponentByTag<UProceduralMeshComponent>(CRVehicleUnderbody::FrontBackingTag);
    TestTrue(TEXT("Repair covers the front again with its original grille"),!Car->IsPanelDetached(0)&&Repaired&&!Repaired->IsVisible());

    Car->ShatterFromBomb();
    for(TActorIterator<ACRBombShard> Wreck(World.W);Wreck;++Wreck)
    {
        if(Wreck->GetOwner()!=Car||!Wreck->bCharredHull)continue;
        CheckBacking(**Wreck,Wreck->Mesh);
        return true;
    }
    AddError(TEXT("Missing Muscle wreck"));
    return false;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRBotReactionTraffic,"CrashEscape.AI.ReactionAndTraffic",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRBotReactionTraffic::RunTest(const FString&)
{
    FFleetDamageWorld F;auto* D=F.Bot(FVector(0,0,100));auto* E=F.Bot(FVector(900,0,100));
    D->HeldAbility=ECRPickupKind::Shield;D->SecondaryAbility=ECRPickupKind::Shield;D->AbilityReady=0;D->SecondaryAbilityReady=0;
    D->ThinkVehicleAI();TestTrue(TEXT("New enemy does not trigger instant frame-perfect ability"),D->HeldAbility==ECRPickupKind::Shield&&D->AIActions==0);
    for(auto* C:{D->Vehicle.Get(),E->Vehicle.Get()}){C->SetActorTickEnabled(false);C->Collision->SetSimulatePhysics(false);}
    F.Tick(36);D->ThinkVehicleAI();TestEqual(TEXT("Bot reacts after a short recognition delay"),D->AIActions,1.f);
    D->ThinkVehicleAI();TestTrue(TEXT("Bot does not fire a second slot in the same instant"),D->SecondaryAbility==ECRPickupKind::Shield&&D->AIActions==1);
    D->SecondaryAbility=ECRPickupKind::Repair;D->SecondaryAbilityReady=0;D->SharedAbilityReady=0;D->Vehicle->Health=D->Vehicle->MaxHealth()*.4f;
    D->ThinkVehicleAI();TestTrue(TEXT("Urgent repair is not delayed by offensive reaction timer"),D->SecondaryAbility==ECRPickupKind::None&&D->Vehicle->Health==D->Vehicle->MaxHealth());
    D->BotIntent=ECRBotIntent::Pursue;D->AITarget=E;
    D->DriveBotTo(FVector(3000,0,100),0,false);
    TestTrue(TEXT("Intended opponent remains a valid ram target"),FMath::Abs(D->Vehicle->SteeringInput)<.15f);
    auto* Parked=F.Car(ECRVehicleKind::Trap,FVector(440,50,100));Parked->SetActorTickEnabled(false);Parked->Collision->SetSimulatePhysics(false);
    D->DriveBotTo(FVector(3000,0,100),0,false);
    TestTrue(TEXT("Unrelated car is avoided even during an attack"),FMath::Abs(D->Vehicle->SteeringInput)>.15f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRActiveFleetImpact,"CrashEscape.Physics.ActiveFleetImpact",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRActiveFleetImpact::RunTest(const FString&)
{
    FFleetDamageWorld T;
    TestEqual(TEXT("Garage and spawn pool have nineteen cars"),int(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)),19);
    for(auto K:{ECRVehicleKind::Nitro,ECRVehicleKind::Hover,ECRVehicleKind::Jumper,ECRVehicleKind::Trap,ECRVehicleKind::Magnet})
        TestFalse(TEXT("Retired car stays out of the roster"),CRMovingFleet::IsSelectable(int32(K)));
    for(const auto& F:CRMovingFleet::ActiveModels)
    {
        auto* Car=T.Car(F.Kind,FVector(0,0,110));
        if(!TestNotNull(TEXT("Spawned registered car"),Car))continue;
        const bool Enlarged=(F.Kind>=ECRVehicleKind::Muscle&&F.Kind<=ECRVehicleKind::Baklan)||
            F.Kind==ECRVehicleKind::BlackOrangeMuscle||F.Kind==ECRVehicleKind::BlackOrangeMuscle43;
        const float ExpectedScale=F.Kind==ECRVehicleKind::Rocket?1.16f:
            F.Kind==ECRVehicleKind::MirageCar?1.26f:(Enlarged?1.20f:1.f);
        TestTrue(TEXT("Registered car uses its complete uniform fleet scale"),Car->GetActorScale3D().Equals(FVector(ExpectedScale),.001));
        if(CRFleetPanels::HasImpactParts(F.Kind))
        {
            const auto* Layout=CRFleetPanels::Find(F.Kind);
            const int Target=Layout->Parts[2].Path?2:1;
            const FVector Hit=Car->GetActorTransform().TransformPosition(Layout->Parts[Target].Box.GetCenter());
            Car->Damage(12,Hit,true);TestTrue(TEXT("First impact creates a dent"),Car->Dents.Num()>0);
            TestFalse(TEXT("First impact leaves the panel attached"),Car->IsPanelDetached(Target));
            auto* Actual=Car->PanelComponent(Target);
            if(TestNotNull(TEXT("Actual mesh delivered for struck area"),Actual)){
                for(int N=0;N<6&&!Car->IsPanelDetached(Target);++N)Car->DamagePanels(Car->MaxHealth()*.17f,Hit);
                TestTrue(TEXT("Repeated impacts detach original rear component"),Car->IsPanelDetached(Target)&&!Actual->IsVisible());
                TestFalse(TEXT("Front bumper unaffected by rear impact"),Car->IsPanelDetached(0));
                bool Debris=false;for(TActorIterator<ACRPanelDebris> It(T.W);It;++It)if(It->GetOwner()==Car&&It->Mesh->GetStaticMesh()==Actual->GetStaticMesh())Debris=true;
                TestTrue(TEXT("A physical fragment uses exactly the missing panel mesh"),Debris);
                for(int I=0;I<4;++I)TestFalse(TEXT("A bumper or spoiler impact does not remove tyres"),Car->IsMechanicalWheelMissing(I));
            }
        }
        Car->Destroy();
    }
    return true;
}
#endif
