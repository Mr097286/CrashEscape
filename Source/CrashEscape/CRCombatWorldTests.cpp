#include "CRGame.h"
#include "CRDentZones.h"
#include "CRBowl.h"
#include "CRPickups.h"
#include "CRScenery.h"
#include "ProceduralMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "PhysicsEngine/BodyInstance.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshCompiler.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRCombatWorldTest,"CrashEscape.Gameplay.CombatWorld",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRCombatWorldTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_CombatWorld")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto Tick=[&](int N){for(int i=0;i<N;++i){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}};
    auto Car=[&](FVector P,float Yaw=0){auto* C=W->SpawnActor<ACRVehicle>(P,FRotator(0,Yaw,0),Spawn);C->Configure(ECRVehicleKind::Trap);return C;};
    FVector2D NormalResult=FVector2D::ZeroVector,VerticalResult=FVector2D::ZeroVector;
    for(int32 Case=0;Case<10;++Case)
    {
        const bool Vertical=Case>=8;
        auto* A=Car(FVector(0,-15000,Vertical?3450:3000));
        auto* B=Car(FVector(Vertical?0:500,-15000,3000),Case==2?90:(Case==3||Case==7)?180:0);
        A->bCoasting=B->bCoasting=true;
        A->Collision->SetPhysicsLinearVelocity(Vertical?FVector(0,0,-1600):FVector(Case==4?200:1600,0,0));
        B->Collision->SetPhysicsLinearVelocity(FVector(Case==3?-1600:Case==5?1600:Case==7?-550:0,0,0));
        A->PhysicsDrive(1.f/60);B->PhysicsDrive(1.f/60);if(Case==6)B->ShieldUntil=1000;
        FHitResult H;H.ImpactNormal=Vertical?FVector(0,0,1):FVector(-1,0,0);
        H.ImpactPoint=Vertical?FVector(0,-15000,3225):FVector(250,-15000,3040);
        FHitResult Opp=H;Opp.ImpactNormal=-H.ImpactNormal;
        auto AH=[&](){A->PhysicsHit(A->Collision,B,B->Collision,H.ImpactNormal*1000000,H);};
        auto BH=[&](){B->PhysicsHit(B->Collision,A,A->Collision,Opp.ImpactNormal*1000000,Opp);};
        const FVector BeforeA=A->GetVelocity(),BeforeB=B->GetVelocity();
        if(Case==1||Case==9){BH();AH();}else{AH();BH();}
        // These callbacks model notifications AFTER the Chaos solver. They
        // apply damage, not a second scripted rebound. Real momentum exchange
        // is exercised by Physics.FleetContactScenarios with moving bodies.
        const FVector AfterA=A->GetVelocity(),AfterB=B->GetVelocity();
        TestTrue(TEXT("Damage callbacks do not add a second collision impulse"),AfterA.Equals(BeforeA,.01)&&AfterB.Equals(BeforeB,.01));
        const FVector2D Lost(A->MaxHealth()-A->Health,B->MaxHealth()-B->Health);const float Total=Lost.X+Lost.Y;
        AH();BH();TestTrue(TEXT("Duplicate contacts cannot add another impulse"),A->GetVelocity().Equals(AfterA,.01)&&B->GetVelocity().Equals(AfterB,.01));TestEqual(TEXT("Duplicate chassis/cabin events cannot double damage"),A->MaxHealth()-A->Health+B->MaxHealth()-B->Health,float(Total));
        if(Case==0){NormalResult=Lost;TestTrue(TEXT("Rear ram hurts victim more while preserving endurance"),Lost.Y>Lost.X*2.5&&Lost.Y<=B->MaxHealth()*.275f+.01f);TestTrue(TEXT("Real damage creates visible bounded dents"),A->Dents.Num()>0&&B->Dents.Num()>0&&B->Dents[0].Push.Size()>=1&&B->Dents[0].Push.Size()<=18.01f);B->RepairAtGarage();TestEqual(TEXT("Repair clears dents"),B->Dents.Num(),0);}
        if(Case==1)TestTrue(TEXT("Reversing callback order preserves both damages"),Lost.Equals(NormalResult,.001));
        if(Case==2)TestTrue(TEXT("Side ram hurts victim more"),Lost.Y>Lost.X*2);
        if(Case==3)TestTrue(TEXT("Head-on impact is symmetric"),FMath::IsNearlyEqual(Lost.X,Lost.Y,.001)&&Lost.X>0);
        if(Case==4||Case==5)TestEqual(TEXT("Slow touch and cars moving together do not cause damage"),Total,0.f);
        if(Case==6)
        {
            TestTrue(TEXT("Shielded victim receives no HP damage or dent"),Lost.Y==0&&B->Dents.IsEmpty());
            TestTrue(TEXT("Absorbed contact flashes the shield"),B->ShieldFlashUntil>W->GetTimeSeconds());
        }
        if(Case==7)TestTrue(TEXT("Faster attacker still deals more damage against a slowly approaching nose"),Lost.Y>Lost.X*2.f);
        if(Case==8)
        {
            VerticalResult=Lost;
            TestTrue(TEXT("Steep landing hurts both hulls less than a sideways impact at the same speed"),
                Lost.X>0&&Lost.Y>0&&Total<(NormalResult.X+NormalResult.Y)*.55f);
        }
        if(Case==9)TestTrue(TEXT("Steep landing damage is independent of callback order"),Lost.Equals(VerticalResult,.001));
        A->Destroy();B->Destroy();
    }
    for(bool Protected:{false,true})
    {
        auto* A=Car(FVector(0,-18100,3000));auto* B=Car(FVector(0,-17900,3000));
        A->bCoasting=B->bCoasting=true;
        A->Collision->SetPhysicsLinearVelocity(FVector(1550,160,0));
        A->PhysicsDrive(1.f/60);B->PhysicsDrive(1.f/60);
        if(Protected)B->ShieldUntil=1000;
        FHitResult H;H.ImpactPoint=FVector(0,-18000,3050);H.ImpactNormal=FVector(0,-1,0);
        A->PhysicsHit(A->Collision,B,B->Collision,H.ImpactNormal*500000,H);
        const double Depth=A->Dents.IsEmpty()?0.:A->Dents[0].Push.Size();
        H.ImpactNormal=-H.ImpactNormal;
        B->PhysicsHit(B->Collision,A,A->Collision,H.ImpactNormal*500000,H);
        TestTrue(TEXT("A fast sideswipe keeps one shallow paint scuff per exposed car"),
            A->Dents.Num()==1&&Depth>1.&&Depth<5.&&A->Dents[0].Push.Size()==Depth&&
            CRDentZones::Wear(A->Dents[0])>.30f&&B->Dents.Num()==(Protected?0:1));
        TestTrue(TEXT("Paint contact alone preserves both health pools"),A->Health==A->MaxHealth()&&B->Health==B->MaxHealth());
        A->RepairAtGarage();TestTrue(TEXT("Repair clears scrape"),A->Dents.IsEmpty());
        A->Destroy();B->Destroy();
    }
    // Reproduce the high box-corner contact in the filmed offset head-on.
    // Reverse the slide and callback order, preserving compression energy.
    for(int Sign:{-1,1})
    {
        auto* A=Car(FVector(-222,-18100,3000));
        auto* B=Car(FVector(215,-18100,3000),180);
        A->Configure(ECRVehicleKind::MirageCar);B->Configure(ECRVehicleKind::Muscle);
        A->bCoasting=B->bCoasting=true;
        A->Collision->SetPhysicsLinearVelocity(FVector(1550,-700*Sign,0));
        B->Collision->SetPhysicsLinearVelocity(FVector(-1500,700*Sign,0));
        A->PhysicsDrive(1.f/60);B->PhysicsDrive(1.f/60);
        FHitResult H;H.ImpactPoint=FVector(0,-18100,3078);H.ImpactNormal=FVector(Sign,0,0);
        auto* First=Sign<0?A:B;auto* Second=Sign<0?B:A;
        First->PhysicsHit(First->Collision,Second,Second->Collision,H.ImpactNormal*1500000,H);
        for(const auto* V:{A,B})
        {
            const FString Which=FString::Printf(TEXT("high contact car=%d slide=%d "),int(V->Kind),Sign);
            AddInfo(Which+FString::Printf(TEXT("local=%s aim=%s hp=%.1f n=%d"),
                *V->GetActorTransform().InverseTransformPosition(H.ImpactPoint).ToString(),
                *V->GetActorForwardVector().ToString(),V->Health,V->Dents.Num()));
            for(const auto& D:V->Dents)AddInfo(Which+D.Point.ToString()+TEXT(" push ")+D.Push.ToString());
            TestTrue(Which+TEXT("hard hit crushes both front rails and leaves a visible hood crease"),
                V->Dents.Num()==2&&V->Dents[0].Push.Size()>12.&&V->Dents[0].Push.Size()<=18.01&&
                V->Dents[1].Push.Z<-7.&&CRDentZones::Wear(V->Dents[1])>1.);
            TestTrue(Which+TEXT("compresses both bonnet and nose"),V->Dents.Num()==2&&
                V->Dents.ContainsByPredicate([](const FCRDent& D){return D.Push.Z<-3.;}));
            TestTrue(Which+TEXT("bumper displacement follows slip in vehicle space"),
                V->Dents.ContainsByPredicate([Sign](const FCRDent& D){return D.Push.X<-4.&&Sign*D.Push.Y>.4&&D.Point.Z<40.;}));
        }
        A->Destroy();B->Destroy();
    }
    auto* DentCar=Car(FVector(0,-18000,3000));
    const FVector Impact=DentCar->GetActorLocation()+FVector(120,-110,65);
    DentCar->AddDent(Impact,28);const float FirstDepth=DentCar->Dents[0].Push.Size();
    for(int32 I=0;I<20;++I)DentCar->AddDent(Impact,28);
    TestTrue(TEXT("Repeated impact deepens a dent but remains bounded"),DentCar->Dents.Num()==1&&DentCar->Dents[0].Push.Size()>FirstDepth&&DentCar->Dents[0].Push.Size()<=24.01f);
    DentCar->RepairAtGarage();TestTrue(TEXT("Repair removes accumulated deformation"),DentCar->Dents.IsEmpty());DentCar->Destroy();
    // The automation body does not yield to the editor's async asset compiler.
    TArray<UStaticMesh*> BarrierMeshes;for(const TCHAR* Name:{TEXT("Intact"),TEXT("Chipped"),TEXT("Breached")})
        BarrierMeshes.Add(LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/Environment/Barrier/SM_Barrier%s.SM_Barrier%s"),Name,Name)));
#if WITH_EDITOR
    bool BarriersPresent=true;for(auto* Mesh:BarrierMeshes)BarriersPresent&=TestNotNull(TEXT("Required barrier mesh is installed"),Mesh);
    if(!BarriersPresent){W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return false;}
    FStaticMeshCompilingManager::Get().FinishCompilation(BarrierMeshes);
#endif
    auto* Bowl=W->SpawnActor<ACRBowl>();auto* Source=W->SpawnActor<AActor>();
    const FVector At=ACRBowl::PointOnPerimeter(.66f)+FVector(0,0,65);
    const FVector Out=FVector(At.X,At.Y,0).GetSafeNormal2D();
    auto Blocks=[&](){FHitResult H;return W->LineTraceSingleByChannel(H,At-Out*250,At+Out*250,ECC_Visibility);};
    Tick(2);const int32 Initial=Bowl->BreakableBarrier->GetInstanceCount();TestTrue(TEXT("Unbroken barrier blocks driving path"),Blocks());
    if(!Blocks())
    {
        int32 Near=0;float Dist=FLT_MAX;FTransform Frame;
        for(int32 j=0;j<Initial;++j){FTransform T;Bowl->BreakableBarrier->GetInstanceTransform(j,T,true);const float D=FVector::DistSquared(T.GetLocation(),At);if(D<Dist){Dist=D;Near=j;Frame=T;}}
        auto* BI=Bowl->BreakableBarrier->GetBodyInstance(NAME_None,false,Near);FHitResult Hit;
        const bool LocalHit=W->LineTraceSingleByChannel(Hit,Frame.TransformPosition(FVector(0,-200,0)),Frame.TransformPosition(FVector(0,200,0)),ECC_Visibility);
        AddInfo(FString::Printf(TEXT("BARRIER_DEBUG at=%s frame=%s nearest=%d validbody=%d enabled=%d response=%d centeredtrace=%d"),*At.ToString(),*Frame.ToString(),Near,BI&&BI->IsValidBodyInstance(),int(Bowl->BreakableBarrier->GetCollisionEnabled()),int(Bowl->BreakableBarrier->GetCollisionResponseToChannel(ECC_Visibility)),LocalHit));
    }
    Bowl->HitBarrier(At,400,Source);TestTrue(TEXT("Light tap leaves barrier intact"),Bowl->BarrierDamage.IsEmpty());
    Bowl->HitBarrier(At,1500,Source);Tick(2);TestTrue(TEXT("First impact retains lower collider"),Blocks());TestEqual(TEXT("First impact replaces a panel with a chipped mesh"),Bowl->ChippedBarrier->GetInstanceCount(),1);
    const int32 AfterFirst=Bowl->BreakableBarrier->GetInstanceCount();Bowl->HitBarrier(At,1500,Source);TestEqual(TEXT("Repeated contact does not instantly break wall"),Bowl->BreakableBarrier->GetInstanceCount(),AfterFirst);
    FTransform Chip;Bowl->ChippedBarrier->GetInstanceTransform(0,Chip,true);FHitResult Hole;
    TestFalse(TEXT("Visible top chip has no invisible collision"),W->LineTraceSingleByChannel(Hole,Chip.TransformPosition(FVector(43,-250,40)),Chip.TransformPosition(FVector(43,250,40)),ECC_Visibility));
    Tick(74);Bowl->HitBarrier(At,1500,Source);TestEqual(TEXT("Second impact creates a larger physical breach"),Bowl->BreachedBarrier->GetInstanceCount(),1);
    Tick(74);Bowl->HitBarrier(At,1500,Source);
    TestTrue(TEXT("Third hard impact removes wall section"),Bowl->BreakableBarrier->GetInstanceCount()<Initial);TestFalse(TEXT("Broken wall leaves no invisible collider"),Blocks());
    const FVector FastAt=ACRBowl::PointOnPerimeter(.92f)+FVector(0,0,65);auto* FastSource=W->SpawnActor<AActor>();
    TestTrue(TEXT("Very fast direct impact breaks untouched wall immediately"),Bowl->HitBarrier(FastAt,2450,FastSource));
    // Simulate out-of-order replicated updates and consecutive swap removals.
    // Restoring the section must keep the original collider count and location.
    const auto Damaged=Bowl->BarrierDamage;
    for(int Pass=0;Pass<3;++Pass)
    {
        for(int I=0;I<48;++I)
        {
            Bowl->BarrierDamage[I]=(I+Pass)%4;
            Bowl->BarrierHitSlots[I]=(I*3+Pass)%4;
        }
        Bowl->ApplyBarrierDamage();
        Bowl->ApplyBarrierDamage();
        Bowl->BarrierDamage.Init(0,48);
        Bowl->ApplyBarrierDamage();
        TestEqual(TEXT("Restored wall has no duplicate or missing bodies"),Bowl->BreakableBarrier->GetInstanceCount(),Initial);
        TestEqual(TEXT("No ghost chips after wall reset"),Bowl->ChippedBarrier->GetInstanceCount()+Bowl->BreachedBarrier->GetInstanceCount(),0);
        TestTrue(TEXT("Restored collider occupies the original position"),Blocks());
    }
    Bowl->BarrierDamage=Damaged;Bowl->ApplyBarrierDamage();
    TestFalse(TEXT("Reapplying a breach opens exactly the same road"),Blocks());
    TestTrue(TEXT("Puddle centre classified wet"),ACRBowl::IsWaterAt(ACRBowl::PuddleCentre(0)));TestFalse(TEXT("Dry terrain stays dry"),ACRBowl::IsWaterAt(FVector(0,0,0)));
    auto* Scenery=W->SpawnActorDeferred<ACRScenery>(ACRScenery::StaticClass(),FTransform::Identity,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    Scenery->bEditableLayout=true;Scenery->FinishSpawning(FTransform::Identity);Tick(2);
    for(int32 i=0;i<16;++i)for(float Distance:{ACRBowl::OuterApron-50,ACRBowl::OuterApron+50,ACRBowl::OuterApron+1600})
    {
        const FVector P=ACRBowl::PointOnPerimeter((i+.37f)*2*PI/16,-Distance);FHitResult H;
        TestTrue(TEXT("Solid ground across expanded apron and landscape seam"),W->LineTraceSingleByChannel(H,P+FVector(0,0,300),P-FVector(0,0,300),ECC_Visibility)&&H.ImpactNormal.Z>.9f);
    }
    FHitResult NoCover;FCollisionQueryParams GroundQ;
    TestFalse(TEXT("Outer terrain never covers the bowl or puddles"),Scenery->Ground->LineTraceComponent(NoCover,FVector(-3400,-2000,300),FVector(-3400,-2000,-100),GroundQ));
    auto* Rescue=Car(FVector(0,0,-1500));Rescue->Health=Rescue->MaxHealth()*.6f;Rescue->AddDent(Rescue->GetActorLocation()+FVector(100,0,50),20);
    Rescue->SetActorRotation(FRotator(90,30,0),ETeleportType::TeleportPhysics);
    const float HP=Rescue->Health;TestTrue(TEXT("Fallen car returns to solid ground"),Rescue->RestoreToArenaIfNeeded(.1f));TestTrue(TEXT("Return places car upright above ground even from a vertical fall"),Rescue->GetActorLocation().Z>ACRBowl::HeightAt(Rescue->GetActorLocation())+50&&Rescue->GetActorUpVector().Z>.9f);
    TestEqual(TEXT("Recovery preserves HP"),Rescue->Health,HP);TestEqual(TEXT("Recovery preserves dents"),Rescue->Dents.Num(),1);
    Rescue->SetActorLocation(FVector(0,0,7000),false,nullptr,ETeleportType::TeleportPhysics);TestFalse(TEXT("High ramp and teleport flight is not interrupted"),Rescue->RestoreToArenaIfNeeded(3));
    Rescue->SetActorLocation(FVector(ACRBowl::HalfLength+ACRBowl::OuterApron+2400,0,800),false,nullptr,ETeleportType::TeleportPhysics);TestFalse(TEXT("Boundary grace allows brief excursion"),Rescue->RestoreToArenaIfNeeded(1));TestTrue(TEXT("Escaped car returns after grace"),Rescue->RestoreToArenaIfNeeded(1.1f));
    TestTrue(TEXT("Rescue finishes inside outer boundary"),ACRBowl::BoundaryDistance(Rescue->GetActorLocation())<ACRBowl::OuterApron);Rescue->Destroy();
    for(int Seed=0;Seed<5;++Seed)
    {
        FMath::RandInit(1309+Seed);CRPickups::Spawn(W);TArray<ACRPowerup*> Orbs;int Zones[3]={},Kinds[int(ECRPickupKind::Tomato)+1]={},RocketZones[3]={};
        for(TActorIterator<ACRPowerup> It(W);It;++It){Orbs.Add(*It);++Zones[It->SpawnZone];++Kinds[int(It->Kind)];if(It->Kind==ECRPickupKind::Rocket)++RocketZones[It->SpawnZone];}
        TestEqual(TEXT("Controlled total pickup count"),Orbs.Num(),92);
        TestEqual(TEXT("Three tomato spheres"),Kinds[int(ECRPickupKind::Tomato)],3);
        TestEqual(TEXT("Two Mirage decoy spheres"),Kinds[int(ECRPickupKind::MirageDecoys)],2);
        TestEqual(TEXT("Four crimson rhino spheres"),Kinds[int(ECRPickupKind::Ram)],4);
        TestEqual(TEXT("Four circular EMP spheres"),Kinds[int(ECRPickupKind::EMP)],4);
        TestEqual(TEXT("Only three rare bomb spheres"),Kinds[int(ECRPickupKind::PassBomb)],3);
        for(int i=1;i<=15;++i)TestEqual(TEXT("Bounded quantity of each ability"),Kinds[i],i==int(ECRPickupKind::Repair)||i==int(ECRPickupKind::Rocket)?12:4);
        for(int i=0;i<3;++i)TestEqual(TEXT("Rockets remain available in all three regions"),RocketZones[i],4);
        for(int i=0;i<3;++i)TestTrue(TEXT("Centre, bank and outside fence all populated"),Zones[i]>=8);
        for(int i=0;i<Orbs.Num();++i)for(int j=i+1;j<Orbs.Num();++j)TestTrue(TEXT("Spacing includes inactive reserved respawn points"),FVector::Dist2D(Orbs[i]->GetActorLocation(),Orbs[j]->GetActorLocation())>=(Orbs[i]->Kind==Orbs[j]->Kind?2399:1249));
        if(!Orbs.IsEmpty()){const FVector Old=Orbs[0]->GetActorLocation();TestTrue(TEXT("Respawn finds new distributed location"),Orbs[0]->Relocate());TestTrue(TEXT("Respawn changes location"),!Old.Equals(Orbs[0]->GetActorLocation(),1));}
        for(auto* O:Orbs)if(O->Kind==ECRPickupKind::Rocket)
        {
            const int Region=O->SpawnZone;TestTrue(TEXT("Rocket finds a replacement position in its region"),O->Relocate());
            TestEqual(TEXT("Rocket relocation preserves regional supply"),O->SpawnZone,Region);
            const float Edge=ACRBowl::BoundaryDistance(O->GetActorLocation());
            TestTrue(TEXT("Rocket physically stays in its assigned region"),Region==0?Edge<=-2600:Region==1?(Edge>=-2450&&Edge<=-450):(Edge>=350&&Edge<=ACRBowl::OuterApron-450));
        }
        if(Seed==0)for(auto* O:Orbs)if(O->Kind==ECRPickupKind::Rocket)
        {
            auto* C=Car(O->GetActorLocation());auto* D=W->SpawnActor<ACRDriver>(O->GetActorLocation(),FRotator::ZeroRotator,Spawn);D->Vehicle=C;
            TestTrue(TEXT("Rocket can be picked up by a driver"),O->Collect(D));TestEqual(TEXT("Rocket is equipped"),D->HeldAbility,ECRPickupKind::Rocket);
            TestTrue(TEXT("Rocket respawn is ten seconds"),FMath::IsNearlyEqual(O->ReadyAt-W->GetTimeSeconds(),10.f,.01f));TestFalse(TEXT("Collected rocket is unavailable"),O->Available());
            D->Destroy();C->Destroy();Tick(599);TestFalse(TEXT("Rocket cannot be farmed before its cooldown"),O->Available());Tick(3);
            TestTrue(TEXT("Rocket returns after ten seconds"),O->Available()&&!O->bRelocateOnReady);break;
        }
        AddInfo(FString::Printf(TEXT("Seed=%d count=%d zones=%d/%d/%d"),Seed,Orbs.Num(),Zones[0],Zones[1],Zones[2]));
        for(auto* O:Orbs)O->Destroy();
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
