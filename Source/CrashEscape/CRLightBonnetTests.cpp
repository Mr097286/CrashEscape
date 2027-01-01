#include "CRGame.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CRDentZones.h"
#include "CRGameplayExperiments.h"
#include "CRImpactLoad.h"
#include "CRMovingFleetData.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRBonnetLatchTest,"CrashEscape.Damage.BonnetLatch",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FCRBonnetLatchTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
    State->StartTime=-10.f;State->EndTime=10000.f;State->GameplayFeatures=CRGameplay::All;
    W->BeginPlay();State->HandleBeginPlay();
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const FName LidTag(TEXT("CR_LiftBonnet")),BodyTag(TEXT("CR_LiftBody"));
    const auto Visible=[](const UStaticMeshComponent* M)
    {
        return IsValid(M)&&M->GetStaticMesh()&&M->IsRegistered()&&M->IsVisible()&&!M->bHiddenInGame;
    };
    int32 Models=0,Separate=0,Light=0,Heavy=0,Repeated=0,Repaired=0;
    int32 LowImpulse=0,Unmeasured=0,MixedThenStrong=0;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        const FString Id=FString::Printf(TEXT("BONNET_LATCH kind=%d "),int32(Model.Kind));
        const FVector Origin(0,-15000,3000);
        auto* A=W->SpawnActor<ACRVehicle>(Origin,FRotator::ZeroRotator,Spawn);
        auto* B=W->SpawnActor<ACRVehicle>(Origin+FVector(800,0,0),FRotator(0,180,0),Spawn);
        if(!TestTrue(Id+TEXT("pair spawned"),A&&B))
        {
            if(A)A->Destroy();
            if(B)B->Destroy();
            continue;
        }
        A->Configure(Model.Kind);B->Configure(Model.Kind);
        if(!TestTrue(Id+TEXT("mechanical pair"),A->HasMechanicalModel()&&B->HasMechanicalModel()&&
            A->UsesRigidBody()&&B->UsesRigidBody()&&A->CabinCollision&&B->CabinCollision))
        {A->Destroy();B->Destroy();continue;}
        const auto Z=CRDentZones::ForVehicle(*A,*A->MechanicalParts[0]);
        const auto Core=[](ACRVehicle& C)
        {
            return C.FleetPanels[7]->GetVisibleFlag()?C.FleetPanels[7].Get():C.MechanicalParts[0].Get();
        };
        const auto Closed=[&](ACRVehicle& C,const FString& Name)
        {
            TestTrue(Name+TEXT("intact visible donor, no lifted mesh"),
                Visible(Core(C))&&!Visible(C.FindComponentByTag<UStaticMeshComponent>(LidTag))&&
                !Visible(C.FindComponentByTag<UStaticMeshComponent>(BodyTag)));
            // Slot 2 is a rear wing on several cars. Only a genuine hinged
            // bonnet uses this slot for its latch and rest transform.
            if(Z.HasSeparateHood)
            {
                const auto* Lid=C.PanelComponent(2);
                TestTrue(Name+TEXT("no latch wear"),C.PanelWear.IsValidIndex(2)&&C.PanelWear[2]==0);
                TestTrue(Name+TEXT("bonnet remains seated"),!C.IsPanelDetached(2)&&Visible(Lid)&&
                    Lid->GetRelativeRotation().IsNearlyZero(.01)&&
                    Lid->GetRelativeLocation().Equals(CRFleetPanels::Find(C.Kind)->Parts[2].Offset,.01));
            }
        };
        const auto Open=[&](ACRVehicle& C,const FString& Name)
        {
            C.AdvanceDentAnimation(.5f); // Hinge angle at rest, after compression and return.
            const auto* Lid=Z.HasSeparateHood?C.PanelComponent(2):C.FindComponentByTag<UStaticMeshComponent>(LidTag);
            TestTrue(Name+TEXT("strong hit raises the actual bonnet"),Visible(Lid)&&Lid->GetRelativeRotation().Pitch>1.);
            if(Z.HasSeparateHood)
                TestTrue(Name+TEXT("first strong hit loads but retains the hinge"),
                    C.PanelWear.IsValidIndex(2)&&C.PanelWear[2]>0&&!C.IsPanelDetached(2));
            else
                TestTrue(Name+TEXT("body split active"),Core(C)->bHiddenInGame&&Visible(C.FindComponentByTag<UStaticMeshComponent>(BodyTag)));
            TestTrue(Name+TEXT("separate permanent nose and bonnet deformations"),
                C.Dents.Num()>=2&&C.Dents.ContainsByPredicate([&](const FCRDent& D)
                {return D.Push.X<-2.&&CRDentZones::OnBumper(Z.FrontBumper,D.Point,1.);})&&
                C.Dents.ContainsByPredicate([&](const FCRDent& D)
                {return D.Push.Z<-5.&&CRDentZones::OnHood(Z.Hood,D.Point);}));
        };
        struct FContact { float Speed,OtherSpeed,DeltaV;bool Mixed=false; };
        const FContact Contacts[]={
            {1000.f,0.f,500.f},{1300.f,0.f,650.f},{1400.f,0.f,700.f},{1750.f,0.f,875.f},
            {1000.f,-1000.f,140.f},{1000.f,-1000.f,1000.f},
            {2000.f,0.f,140.f},{1750.f,0.f,875.f,true}};
        for(bool High:{false,true})
        for(const auto& Pass:Contacts)
        {
            const float Speed=Pass.Speed;
            const FString Case=Id+FString::Printf(TEXT("surface=%s closing=%.0f delta_v=%.0f mixed=%d "),
                High?TEXT("box"):TEXT("rail"),Speed-Pass.OtherSpeed,Pass.DeltaV,int32(Pass.Mixed));
            // Independent passes must not inherit a contact cooldown, dents
            // or panel wear from the preceding speed.
            A->Configure(Model.Kind);B->Configure(Model.Kind);
            A->bCoasting=B->bCoasting=true;
            const FVector Extent=A->CabinCollision->GetUnscaledBoxExtent();
            const FVector Point=High
                ?A->CabinCollision->GetComponentTransform().TransformPosition(FVector(Extent.X,0.,.36*Extent.Z))
                :A->GetActorTransform().TransformPosition(Z.FrontBumper.GetCenter());
            B->SetActorLocation(Origin+FVector(2.*(Point.X-Origin.X),2.*(Point.Y-Origin.Y),0.),
                false,nullptr,ETeleportType::TeleportPhysics);
            if(Pass.Mixed)
            {
                // A light crease carries axial direction. An unmeasured hit
                // at the same spot must not borrow this old opening moment.
                for(auto* C:{A,B})
                {
                    const FString Prefix=Case+(C==A?TEXT("moving "):TEXT("stationary "));
                    FVector Hood=Z.Hood.GetCenter();
                    Hood.X=FMath::Lerp(Z.Hood.Min.X,Z.Hood.Max.X,.72);
                    Hood.Z=FMath::Lerp(Z.Hood.Min.Z,Z.Hood.Max.Z,.85);
                    const FVector P=C->GetActorTransform().TransformPosition(Hood);
                    const FVector N=-C->GetActorForwardVector();
                    const auto Sample=CRImpactLoad::Resolve(*C,C->GetActorQuat(),N,N*1300.);
                    {
                        TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&Sample);
                        C->Damage(C->MaxHealth()*.025f,P,false,0,false,C->MaxHealth()*.14f);
                    }
                    TestTrue(Prefix+TEXT("one prior contact dents the hood"),C->Dents.Num()==1&&
                        C->Dents[0].Push.Z<-1.&&CRDentZones::OnHood(Z.Hood,C->Dents[0].Point));
                    Closed(*C,Prefix+TEXT("after first touch "));
                    for(int32 I=1;I<=(C==A?2:3);++I)
                    {
                        const FString Label=Prefix+FString::Printf(TEXT("unmeasured=%d "),I);
                        const float Previous=C->Health;
                        TestNull(Label+TEXT("no carried velocity sample"),CRImpactLoad::For(*C));
                        C->Damage(6.f,P);
                        TestTrue(Label+TEXT("small hit registered"),C->Health<Previous);
                        Closed(*C,Label);++Unmeasured;
                    }
                }
            }
            // In the mixed case retain the exact dents, latch and health of
            // both cars until this real impact, with no repair or time jump.
            A->Collision->SetPhysicsLinearVelocity(FVector(Speed,0.,0.));
            B->Collision->SetPhysicsLinearVelocity(FVector(Pass.OtherSpeed,0.,0.));
            A->PhysicsDrive(1.f/60.f);B->PhysicsDrive(1.f/60.f);
            const auto Notify=[&](bool Reverse)
            {
                auto* First=Reverse?B:A;
                auto* Second=Reverse?A:B;
                FHitResult Hit;
                Hit.ImpactPoint=Point;
                Hit.ImpactNormal=Reverse?FVector(1.,0.,0.):FVector(-1.,0.,0.);
                const FVector Impulse=Hit.ImpactNormal*(First->Collision->GetMass()*Pass.DeltaV);
                First->PhysicsHit(High?First->CabinCollision.Get():First->Collision.Get(),Second,
                    High?Second->CabinCollision.Get():Second->Collision.Get(),Impulse,Hit);
            };
            const float BeforeA=A->Health,BeforeB=B->Health;
            Notify(High);
            const float HA=A->Health,HB=B->Health;
            Notify(!High);
            TestTrue(Case+TEXT("mirror callback is not a second hit"),A->Health==HA&&B->Health==HB);
            for(auto* C:{A,B})
            {
                const FString Label=Case+(C==A?TEXT("moving "):Pass.OtherSpeed<0.f?TEXT("oncoming "):TEXT("stationary "));
                if(Pass.OtherSpeed<0.f||Pass.DeltaV<=140.f)
                {
                    // Isolate both gates: a fast skim with little impulse,
                    // and two modest approaches even with full transfer.
                    Closed(*C,Label);++LowImpulse;
                    continue;
                }
                if(Pass.Mixed)
                {
                    TestTrue(Label+TEXT("follow-up impact reached the car"),C->Health<(C==A?BeforeA:BeforeB));
                    Open(*C,Label);++MixedThenStrong;
                    continue;
                }
                if(Speed>=1300.f)
                    TestTrue(Label+TEXT("actual impact reached the body"),C->Health<C->MaxHealth()&&!C->Dents.IsEmpty());
                if(Speed<1450.f)
                {
                    Closed(*C,Label);++Light;
                }
                else
                {
                    Open(*C,Label);++Heavy;
                    C->RepairAtGarage();
                    Closed(*C,Label+TEXT("after repair "));
                    TestTrue(Label+TEXT("repair clears crushed panel data"),C->Dents.IsEmpty());++Repaired;
                }
            }
        }

        // Separate contacts at one point. Use a high enough bodywork dose
        // to expose any latch logic driven by accumulated dent depth alone.
        // On the second hit, the total approach speed exceeds 1450 cm/s
        // but only the component normal to the nose can load the latch.
        for(bool Hood:{false,true})
        {
            A->RepairAtGarage();
            const FTransform Pose=A->GetActorTransform();
            FVector Local=Z.FrontBumper.GetCenter();
            if(Hood)
            {
                Local=Z.Hood.GetCenter();
                Local.X=FMath::Lerp(Z.Hood.Min.X,Z.Hood.Max.X,.72);
                Local.Z=FMath::Lerp(Z.Hood.Min.Z,Z.Hood.Max.Z,.85);
            }
            const FVector Point=Pose.TransformPosition(Local);
            for(int32 I=0;I<3;++I)
            {
                const FString Label=Id+FString::Printf(TEXT("repeat=%d panel=%s "),I+1,Hood?TEXT("hood"):TEXT("bumper"));
                const FVector Velocity=Pose.TransformVectorNoScale(FVector(-1300.,I==1?1800.:0.,0.));
                const auto Sample=CRImpactLoad::Resolve(*A,Pose.GetRotation(),-A->GetActorForwardVector(),Velocity);
                const float Previous=A->Health;
                {
                    TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&Sample);
                    A->Damage(A->MaxHealth()*.025f,Point,false,0,false,A->MaxHealth()*.14f);
                }
                TestTrue(Label+TEXT("nonzero physical damage and local dent"),A->Health<Previous&&
                    A->Dents.ContainsByPredicate([&](const FCRDent& D)
                    {
                        return Hood?D.Push.Z<-1.&&CRDentZones::OnHood(Z.Hood,D.Point)
                            :D.Push.X<-1.&&CRDentZones::OnBumper(Z.FrontBumper,D.Point,1.);
                    }));
                Closed(*A,Label);++Repeated;
            }
        }
        if(Z.HasSeparateHood)++Separate;
        ++Models;A->Destroy();B->Destroy();
    }
    TestEqual(TEXT("All playable models"),Models,19);
    TestEqual(TEXT("All detachable bonnets"),Separate,3);
    TestEqual(TEXT("Light contacts on both vehicles"),Light,19*2*3*2);
    TestEqual(TEXT("Strong contacts on both vehicles"),Heavy,19*2*2);
    TestEqual(TEXT("Repaired bonnets"),Repaired,Heavy);
    TestEqual(TEXT("Three additional loads on each panel"),Repeated,19*2*3);
    TestEqual(TEXT("Low impulse or two modest approaches"),LowImpulse,19*2*2*3);
    TestEqual(TEXT("Every small hit without a velocity sample"),Unmeasured,19*2*(2+3));
    TestEqual(TEXT("A subsequent full impact still opens both bonnets"),MixedThenStrong,19*2*2);
    AddInfo(FString::Printf(TEXT("BONNET_LATCH_TOTAL cars=%d detachable=%d light=%d heavy=%d repaired=%d repeated=%d low_impulse=%d unmeasured=%d follow_up=%d"),
        Models,Separate,Light,Heavy,Repaired,Repeated,LowImpulse,Unmeasured,MixedThenStrong));
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    return true;
}
#endif
