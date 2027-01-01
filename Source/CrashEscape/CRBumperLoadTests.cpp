#include "CRGame.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CRDentZones.h"
#include "CRGameplayExperiments.h"
#include "CRMovingFleetData.h"
#include "CRPhaseEcho.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRBumperLoadTest,"CrashEscape.Damage.BumperLoad",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FCRBumperLoadTest::RunTest(const FString&)
{
    auto* World=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    auto* State=World->SpawnActor<ACRGameState>();
    World->SetGameState(State);
    State->StartTime=-10;
    State->EndTime=10000;
    State->GameplayFeatures=CRGameplay::All;
    World->BeginPlay();
    State->HandleBeginPlay();
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    int32 Pairs=0,Protected=0,CheckedBodies=0,LiftedBodies=0,Repaired=0,Phased=0;
    const FName BonnetTag(TEXT("CR_LiftBonnet")),BodyTag(TEXT("CR_LiftBody"));
    const auto CurrentCore=[](ACRVehicle& Car)
    {
        return Car.FleetPanels[7]->GetVisibleFlag()?Car.FleetPanels[7].Get():Car.MechanicalParts[0].Get();
    };
    const auto Visible=[](const UStaticMeshComponent* M)
    {
        return IsValid(M)&&M->IsRegistered()&&M->IsVisible()&&!M->bHiddenInGame&&M->GetStaticMesh();
    };
    const auto NoLift=[&](ACRVehicle& Car)
    {
        return Visible(CurrentCore(Car))&&!Visible(Car.FindComponentByTag<UStaticMeshComponent>(BonnetTag))
            &&!Visible(Car.FindComponentByTag<UStaticMeshComponent>(BodyTag));
    };
    const auto CheckLift=[&](ACRVehicle& Car,const FString& Id)
    {
        const auto* Core=CurrentCore(Car);
        const auto* Bonnet=Car.FindComponentByTag<UStaticMeshComponent>(BonnetTag);
        const auto* Body=Car.FindComponentByTag<UStaticMeshComponent>(BodyTag);
        TestTrue(Id+TEXT("original shell masked during lift"),Core->bHiddenInGame);
        if(!TestTrue(Id+TEXT("lifted bonnet and cut body visible"),Visible(Bonnet)&&Visible(Body)))return;
        TestTrue(Id+TEXT("bonnet leading edge rotates up"),Bonnet->GetRelativeRotation().Pitch>0.);
        const auto& Source=Core->GetCustomPrimitiveData().Data;
        for(const auto* M:{Bonnet,Body})
        {
            const auto& Data=M->GetCustomPrimitiveData().Data;
            TestTrue(Id+M->GetName()+TEXT(" preserves all four dent channels"),
                Source.Num()>=32&&Data.Num()>=32&&FMemory::Memcmp(Source.GetData(),Data.GetData(),32*sizeof(float))==0);
            TestTrue(Id+M->GetName()+TEXT(" adds no collision"),M->GetCollisionEnabled()==ECollisionEnabled::NoCollision);
        }
    };

    // Both the full shell and separate panels receive vehicle dents in their own
    // mesh space. Inspect the material input of the part actually being shown.
    const auto CheckBody=[&](ACRVehicle& Car,const FString& Id)
    {
        const auto* Shell=Car.MechanicalParts[0].Get();
        const auto Zones=CRDentZones::ForVehicle(Car,*Shell);
        const auto* Core=CurrentCore(Car);
        if(!Zones.HasSeparateHood){CheckLift(Car,Id);++LiftedBodies;}
        const auto* Bumper=Car.PanelComponent(0);
        const auto* Hood=Zones.HasSeparateHood?Car.PanelComponent(2):Car.FindComponentByTag<UStaticMeshComponent>(BonnetTag);
        if(!Bumper||!Bumper->IsVisible())Bumper=Zones.HasSeparateHood?Core:Car.FindComponentByTag<UStaticMeshComponent>(BodyTag);
        if(!TestNotNull(Id+TEXT("visible nose"),Bumper))return;
        if(!Hood||!Hood->IsVisible())Hood=Core;
        const bool NoseHit=Car.Dents.ContainsByPredicate([&](const FCRDent& D)
        {
            return D.Push.X<-2.&&CRDentZones::OnBumper(Zones.FrontBumper,D.Point,1.);
        });
        const bool HoodHit=Car.Dents.ContainsByPredicate([&](const FCRDent& D)
        {
            return D.Push.Z<-2.&&CRDentZones::OnHood(Zones.Hood,D.Point);
        });
        TestTrue(Id+TEXT("independent bumper and hood contacts"),Car.Dents.Num()>=2&&NoseHit&&HoodHit);
        const auto& RailData=Bumper->GetCustomPrimitiveData().Data;
        const auto& SheetData=Hood->GetCustomPrimitiveData().Data;
        const auto ToBody=Bumper->GetComponentTransform().GetRelativeTransform(Car.GetActorTransform());
        // The shader deforms the open lid in donor space before hinge rotation.
        const auto ToSheet=(Zones.HasSeparateHood?Hood:Core)->GetComponentTransform().GetRelativeTransform(Car.GetActorTransform());
        double Crush=0.,Sink=0.,Lift=0.;
        for(int32 I=0;I+7<RailData.Num()&&I<32;I+=8)
        {
            if(RailData[I+3]<=0.f||RailData[I+7]<=0.f)continue;
            const FVector P=ToBody.TransformPosition(FVector(RailData[I],RailData[I+1],RailData[I+2]));
            const FVector V=ToBody.TransformVector(FVector(RailData[I+4],RailData[I+5],RailData[I+6]));
            if(CRDentZones::OnBumper(Zones.FrontBumper,P,1.))Crush=FMath::Max(Crush,-V.X);
        }
        for(int32 I=0;I+7<SheetData.Num()&&I<32;I+=8)
        {
            if(SheetData[I+3]<=0.f)continue;
            const FVector P=ToSheet.TransformPosition(FVector(SheetData[I],SheetData[I+1],SheetData[I+2]));
            const FVector V=ToSheet.TransformVector(FVector(SheetData[I+4],SheetData[I+5],SheetData[I+6]));
            if(!Zones.Hood.ExpandBy(1.).IsInsideOrOn(P))continue;
            if(SheetData[I+7]>0.f)Sink=FMath::Max(Sink,-V.Z);
            else Lift=FMath::Max(Lift,V.Z);
        }
        TestTrue(Id+TEXT("visible bumper material compresses"),Bumper->IsVisible()&&Crush>2.);
        TestTrue(Id+TEXT("visible hood material depresses"),Hood->IsVisible()&&Sink>2.);
        TestTrue(Id+TEXT("raised crease in bonnet material"),Lift>1.);
        AddInfo(Id+FString::Printf(TEXT("dents=%d bumper_cm=%.3f hood_cm=%.3f ridge_cm=%.3f"),
            Car.Dents.Num(),Crush,Sink,Lift));
        ++CheckedBodies;
    };

    for(const auto& Model:CRMovingFleet::ActiveModels)
    for(int32 Case=0;Case<3;++Case)
    {
        const bool Upper=Case==1,Shielded=Case==2;
        const FString Id=FString::Printf(TEXT("BUMPER_LOAD kind=%d case=%s "),int32(Model.Kind),
            Upper?TEXT("box"):Shielded?TEXT("shield"):TEXT("rail"));
        const FVector Origin(0,-15000,3000);
        auto* A=World->SpawnActor<ACRVehicle>(Origin,FRotator::ZeroRotator,Spawn);
        auto* B=World->SpawnActor<ACRVehicle>(Origin+FVector(800,0,0),FRotator(0,180,0),Spawn);
        if(!TestTrue(Id+TEXT("both cars spawned"),A&&B))
        {
            if(A)A->Destroy();
            if(B)B->Destroy();
            continue;
        }
        A->Configure(Model.Kind);
        B->Configure(Model.Kind);
        if(!TestTrue(Id+TEXT("active mechanical bodies"),A->HasMechanicalModel()&&B->HasMechanicalModel()
            &&A->UsesRigidBody()&&B->UsesRigidBody()&&A->CabinCollision&&B->CabinCollision))
        {A->Destroy();B->Destroy();continue;}
        A->bCoasting=B->bCoasting=true;
        const auto Zones=CRDentZones::ForVehicle(*A,*A->MechanicalParts[0]);
        const FVector Half=A->CabinCollision->GetUnscaledBoxExtent();
        const FVector Point=Upper
            ?A->CabinCollision->GetComponentTransform().TransformPosition(FVector(Half.X,0.,.36*Half.Z))
            :A->GetActorTransform().TransformPosition(Zones.FrontBumper.GetCenter());
        // Mirror the same nose around the solver point so the second callback
        // is the same contact on a stationary vehicle, not an arbitrary hit.
        B->SetActorLocation(Origin+FVector(2.*(Point.X-Origin.X),2.*(Point.Y-Origin.Y),0.),
            false,nullptr,ETeleportType::TeleportPhysics);
        const auto Prepare=[&](float Speed)
        {
            A->Collision->SetPhysicsLinearVelocity(FVector(Speed,0.,0.));
            B->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
            A->PhysicsDrive(1.f/60.f);
            B->PhysicsDrive(1.f/60.f);
        };
        const auto Notify=[&](bool Reverse,float Speed)
        {
            auto* First=Reverse?B:A;
            auto* Second=Reverse?A:B;
            FHitResult Hit;
            Hit.ImpactPoint=Point;
            Hit.ImpactNormal=Reverse?FVector(1,0,0):FVector(-1,0,0);
            // Equal masses, stationary target. Impulse is reduced mass * speed.
            const FVector Impulse=Hit.ImpactNormal*(.5*First->Collision->GetMass()*Speed);
            First->PhysicsHit(Upper?First->CabinCollision.Get():First->Collision.Get(),Second,
                Upper?Second->CabinCollision.Get():Second->Collision.Get(),Impulse,Hit);
        };
        if(Shielded)B->ShieldUntil=1000.f;
        else
        {
            const float TapHP=A->Health+B->Health;
            for(float Tap:{350.f,500.f,725.f,725.f})
            {
                Prepare(Tap);
                Notify(Upper,Tap);
                Notify(!Upper,Tap);
            }
            TestEqual(Id+TEXT("repeated light contacts spare both cars"),A->Health+B->Health,TapHP);
            TestTrue(Id+TEXT("soft touch does not crush the front"),A->Dents.IsEmpty()&&B->Dents.IsEmpty());
        }
        // No world tick, repair, cooldown reset or time jump between contacts.
        const float InitialA=A->Health,InitialB=B->Health;
        Prepare(1750.f);
        Notify(Upper,1750.f);
        const float AfterA=A->Health,AfterB=B->Health;
        const auto MarksA=A->MechanicalParts[0]->GetCustomPrimitiveData().Data;
        const auto MarksB=B->MechanicalParts[0]->GetCustomPrimitiveData().Data;
        Notify(!Upper,1750.f);
        TestTrue(Id+TEXT("reverse notification cannot double HP damage"),A->Health==AfterA&&B->Health==AfterB);
        TestTrue(Id+TEXT("reverse notification cannot deepen dents"),
            MarksA==A->MechanicalParts[0]->GetCustomPrimitiveData().Data&&MarksB==B->MechanicalParts[0]->GetCustomPrimitiveData().Data);
        TestTrue(Id+TEXT("attacker takes collision damage"),AfterA<InitialA);
        TestTrue(Id+TEXT("both cars can withstand repeated rams"),
            InitialA-AfterA<=A->MaxHealth()*.075f+.01f&&InitialB-AfterB<=B->MaxHealth()*.205f+.01f);
        if(Shielded)
        {
            TestTrue(Id+TEXT("shield protects stationary target"),B->Health==B->MaxHealth()&&
                B->Dents.IsEmpty()&&B->ShieldFlashUntil>World->GetTimeSeconds());
            ++Protected;
        }
        else
        {
            TestTrue(Id+TEXT("hard contact immediately follows tap"),AfterB<InitialB);
            // The checks below measure the final deformation, after springback.
            A->AdvanceDentAnimation(.5f);
            B->AdvanceDentAnimation(.5f);
            CheckBody(*A,Id+TEXT("moving "));
            CheckBody(*B,Id+TEXT("stationary "));
            if(!Zones.HasSeparateHood)
            {
                A->RepairAtGarage();
                TestTrue(Id+TEXT("repair restores original shell and hides both lift meshes"),NoLift(*A)&&A->Dents.IsEmpty());
                ++Repaired;
                // Clear the other hull from the contact before asking the
                // real phase ability to validate the stationary car's exit.
                A->SetActorLocation(Origin-FVector(4000,0,0),false,nullptr,ETeleportType::TeleportPhysics);
                auto* Driver=World->SpawnActor<ACRDriver>(B->GetActorLocation()+FVector(0,-300,30),
                    FRotator::ZeroRotator,Spawn);
                auto* Phase=B->PhaseEcho.Get();
                if(TestTrue(Id+TEXT("damaged target activates phase"),Driver&&Driver->Enter(B)&&Phase&&Phase->Activate()))
                {
                    TestTrue(Id+TEXT("phase uses original shell only"),B->IsPhasing()&&NoLift(*B));
                    Phase->EndsAt=-1.f;
                    Phase->TickComponent(1.f/60.f,LEVELTICK_All,&Phase->PrimaryComponentTick);
                    TestFalse(Id+TEXT("normal phase expiry"),B->IsPhasing());
                    CheckLift(*B,Id+TEXT("after phase "));
                    ++Phased;
                }
                if(Driver)Driver->Destroy();
            }
            ++Pairs;
        }
        A->Destroy();
        B->Destroy();
    }
    const int32 Count=int32(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels));
    TestEqual(TEXT("Two front heights per car"),Pairs,Count*2);
    TestEqual(TEXT("Check both struck vehicles"),CheckedBodies,Count*4);
    TestEqual(TEXT("Shield case for each car"),Protected,Count);
    TestEqual(TEXT("Sixteen integrated bonnets, two heights and both sides"),LiftedBodies,16*2*2);
    TestEqual(TEXT("Integrated bonnet repairs at both heights"),Repaired,16*2);
    TestEqual(TEXT("Integrated bonnet phase cycles at both heights"),Phased,16*2);
    AddInfo(FString::Printf(TEXT("BUMPER_LOAD_TOTAL cars=%d pairs=%d bodies=%d shields=%d lifted=%d repaired=%d phased=%d"),
        Count,Pairs,CheckedBodies,Protected,LiftedBodies,Repaired,Phased));
    World->EndPlay(EEndPlayReason::Quit);
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return true;
}
#endif
