#include "CRCombatAbilities.h"
#include "CRMovingFleetData.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRSpringContacts,"CrashEscape.Physics.SpringContactScenarios",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRSpringContacts::RunTest(const FString&)
{
    struct Result{float Peak=0,Roll=0,Pitch=0,MinUp=1,Speed=0;bool Hit=false;};
    Result Samples[3][6];int Run=0;
    for(int FPS:{30,60,120})
    {
        auto* W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
        auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);State->EndTime=10000;State->StartTime=-10;W->BeginPlay();State->HandleBeginPlay();
        auto* Ground=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(Ground);Ground->SetRootComponent(B);B->SetBoxExtent(FVector(100000,100000,30));B->SetWorldLocation(FVector(0,0,-30));B->SetCollisionProfileName(TEXT("BlockAll"));B->SetCollisionObjectType(ECC_WorldStatic);B->SetMobility(EComponentMobility::Static);B->RegisterComponent();
        auto Tick=[&](){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/FPS);};
        for(int Case=0;Case<6;++Case)
        {
            const FVector Origin(Case*12000,0,0);const bool Reverse=Case==4,Sideways=Case==5;
            const float Y=Case==2?205:Case==3?-205:0,Speed=Case==0?160:1800;
            // Start the lateral slide close enough to reach the plate before tyre grip stops it.
            auto* C=W->SpawnActor<ACRVehicle>(Origin+FVector(Case==0?0:Sideways?-300:Reverse?650:-650,Y,150),FRotator(0,Sideways?90:0,0));C->Configure(ECRVehicleKind::Muscle);C->ParkOnGround();
            for(int I=0;I<FPS/3;++I)Tick();const FVector Start=C->GetActorLocation();
            // The enlarged Muscle can straddle a normal plate. Keep that real
            // miss as a negative case; positive loading needs a plate under tyres.
            float HalfTrack=0;
            for(int Wheel=0;Wheel<C->WheelCount();++Wheel)
                HalfTrack=FMath::Max(HalfTrack,float(FMath::Abs(C->GetActorTransform().TransformVector(C->PhysicsContact(Wheel)).Y)));
            if(Case==0)
            {
                const FTransform NarrowFrame(Origin+FVector(0,0,2));
                auto* Narrow=W->SpawnActorDeferred<ACRCombatEffect>(ACRCombatEffect::StaticClass(),NarrowFrame);
                Narrow->Kind=ECRPickupKind::SpringTrap;Narrow->BornAt=W->GetTimeSeconds()-1;Narrow->FinishSpawning(NarrowFrame);
                bool AllOutside=true;
                for(int Wheel=0;Wheel<C->WheelCount();++Wheel)
                {
                    const FVector Foot=NarrowFrame.InverseTransformPosition(C->GetActorTransform().TransformPosition(C->PhysicsContact(Wheel)));
                    AllOutside&=FMath::Abs(Foot.Y)>143;
                }
                TestTrue(TEXT("Standard plate is between the enlarged Muscle tyres"),AllOutside);
                TestFalse(TEXT("A centred car straddling the plate receives no chassis-only launch"),Narrow->TrySpring(C,Start-FVector(700,0,0)));
                TestTrue(TEXT("Straddled plate remains armed"),Narrow->TriggeredAt<0);
                AddInfo(FString::Printf(TEXT("SPRING_STRADDLE fps=%d half_track=%.3f plate_half_width=143 triggered=%.3f"),FPS,HalfTrack,Narrow->TriggeredAt));
                Narrow->Destroy();
            }
            // Scale the visible support plate too, so the positive bilateral
            // fixture has twelve centimetres of support beyond each tyre centre.
            const float PlateScaleY=FMath::Max(1.f,(HalfTrack+12.f)/143.f);
            const FTransform Frame(FQuat::Identity,Origin+FVector(0,0,2),FVector(1,PlateScaleY,1));
            auto* Trap=W->SpawnActorDeferred<ACRCombatEffect>(ACRCombatEffect::StaticClass(),Frame);Trap->Kind=ECRPickupKind::SpringTrap;Trap->BornAt=W->GetTimeSeconds()-1;Trap->FinishSpawning(Frame);TWeakObjectPtr<ACRCombatEffect> TrapRef=Trap;
            AddInfo(FString::Printf(TEXT("SPRING_SUPPORT fps=%d case=%d half_track=%.3f plate_half_width=%.3f"),FPS,Case,HalfTrack,143.f*PlateScaleY));
            C->bCoasting=true;C->Collision->SetEnableGravity(true);C->Collision->WakeAllRigidBodies();C->Collision->SetPhysicsLinearVelocity(FVector(Reverse?-Speed:Speed,0,0));
            Result& R=Samples[Run][Case];float HitAt=0;
            for(int I=0;I<FPS*6;++I)
            {
                Tick();if(!R.Hit&&TrapRef.IsValid()&&TrapRef->TriggeredAt>=0){R.Hit=true;HitAt=W->GetTimeSeconds();}
                if(!R.Hit)continue;
                R.Peak=FMath::Max(R.Peak,float(C->GetActorLocation().Z-Start.Z));R.MinUp=FMath::Min(R.MinUp,float(C->GetActorUpVector().Z));
                if(W->GetTimeSeconds()-HitAt<.16f)
                {
                    const FVector Spin=FRotator(0,Sideways?90:0,0).UnrotateVector(C->Collision->GetPhysicsAngularVelocityInRadians());
                    if(FMath::Abs(Spin.X)>FMath::Abs(R.Roll))R.Roll=Spin.X;if(FMath::Abs(Spin.Y)>FMath::Abs(R.Pitch))R.Pitch=Spin.Y;
                    R.Speed=FMath::Max(R.Speed,float(C->GetVelocity().Size2D()));
                }
            }
            AddInfo(FString::Printf(TEXT("SPRING_CONTACT fps=%d case=%d hit=%d height=%.1f roll=%.3f pitch=%.3f min_up=%.3f speed=%.1f final_z=%.1f"),FPS,Case,R.Hit,R.Peak,R.Roll,R.Pitch,R.MinUp,R.Speed,C->GetActorLocation().Z));
            TestTrue(TEXT("Wheel entry triggers the plate"),R.Hit);TestTrue(TEXT("Launch is bounded and vehicle returns to the ground"),R.Peak>250&&R.Peak<900&&C->GetActorLocation().Z<220);
            TestTrue(TEXT("No NaN or excessive angular velocity after landing"),!C->GetActorLocation().ContainsNaN()&&C->Collision->GetPhysicsAngularVelocityInRadians().Size()<4.5);
            if(Case==0)TestTrue(TEXT("Slow centred loading stays comparatively level"),FMath::Abs(R.Roll)<.25f&&FMath::Abs(R.Pitch)<.7f);
            if(Case==2||Case==3)TestTrue(TEXT("Fast single-side entry can roll the chassis past ninety degrees"),R.MinUp<0);
            C->Destroy();if(TrapRef.IsValid())TrapRef->Destroy();
        }
        TestTrue(TEXT("Opposite plate edges produce opposite roll"),Samples[Run][2].Roll*Samples[Run][3].Roll<-.5f);
        TestTrue(TEXT("Reverse and forward entries produce opposite pitch"),Samples[Run][1].Pitch*Samples[Run][4].Pitch<-.5f);
        TestTrue(TEXT("A sideways entry rolls about the vehicle's own length"),FMath::Abs(Samples[Run][5].Roll)>1.f);
        for(const auto& Model:CRMovingFleet::ActiveModels)
        {
            const int Kind=int(Model.Kind);const FVector P(0,10000,150);auto* Fleet=W->SpawnActor<ACRVehicle>(P,FRotator::ZeroRotator);Fleet->Configure(ECRVehicleKind(Kind));Fleet->ParkOnGround();
            for(int I=0;I<10;++I)Tick();const FVector At=Fleet->GetActorLocation();
            int FrontWheel=0;
            for(int Wheel=1;Wheel<Fleet->WheelCount();++Wheel)
                if(Fleet->PhysicsContact(Wheel).X>Fleet->PhysicsContact(FrontWheel).X)FrontWheel=Wheel;
            const FVector FrontTyre=Fleet->GetActorTransform().TransformPosition(Fleet->PhysicsContact(FrontWheel));
            // Each positive fleet sweep crosses a real front contact patch.
            // A wide car's chassis centre can pass between all four tyres.
            const FTransform Frame(FVector(At.X,FrontTyre.Y,2));auto* Spring=W->SpawnActorDeferred<ACRCombatEffect>(ACRCombatEffect::StaticClass(),Frame);Spring->Kind=ECRPickupKind::SpringTrap;Spring->BornAt=W->GetTimeSeconds()-1;Spring->FinishSpawning(Frame);TWeakObjectPtr<ACRCombatEffect> SpringRef=Spring;
            AddInfo(FString::Printf(TEXT("SPRING_FLEET_SUPPORT kind=%d fps=%d wheel=%d tyre=%s plate=%s"),Kind,FPS,FrontWheel,*FrontTyre.ToString(),*Frame.GetLocation().ToString()));
            Fleet->Collision->SetPhysicsLinearVelocity(FVector(2000,0,0));
            TestTrue(TEXT("Swept front-axle hit works for every fleet model"),Spring->TrySpring(Fleet,At-FVector(700,0,0)));
            float Peak=0,Spin=0,MinUp=1;
            for(int F=0;F<FPS*4;++F){Tick();Peak=FMath::Max(Peak,float(Fleet->GetActorLocation().Z-At.Z));MinUp=FMath::Min(MinUp,float(Fleet->GetActorUpVector().Z));if(F<FPS/5)Spin=FMath::Max(Spin,float(Fleet->Collision->GetPhysicsAngularVelocityInRadians().Size()));}
            AddInfo(FString::Printf(TEXT("SPRING_FLEET_FAST kind=%d fps=%d height=%.1f spin=%.3f min_up=%.3f end_z=%.1f"),Kind,FPS,Peak,Spin,MinUp,Fleet->GetActorLocation().Z));
            TestTrue(TEXT("All chassis receive bounded rotation and land without falling through the ground"),Spin>.5f&&Spin<4.3f&&Peak>250&&Peak<900&&Fleet->GetActorLocation().Z>0&&Fleet->GetActorLocation().Z<260);
            Fleet->Destroy();if(SpringRef.IsValid())SpringRef->Destroy();
        }
        // Nearby bodies, flying cars and a shield must not receive a false launch.
        auto* C=W->SpawnActor<ACRVehicle>(FVector(80000,320,150),FRotator::ZeroRotator);C->Configure(ECRVehicleKind::Nitro);C->ParkOnGround();
        const FTransform Frame(FVector(80000,0,2));auto* Trap=W->SpawnActorDeferred<ACRCombatEffect>(ACRCombatEffect::StaticClass(),Frame);Trap->Kind=ECRPickupKind::SpringTrap;Trap->BornAt=W->GetTimeSeconds()-1;Trap->FinishSpawning(Frame);TWeakObjectPtr<ACRCombatEffect> TrapRef=Trap;
        TestFalse(TEXT("Passing beside the plate does not trigger"),Trap->TrySpring(C,C->GetActorLocation()));
        C->SetActorLocation(FVector(80000,0,650),false,nullptr,ETeleportType::TeleportPhysics);TestFalse(TEXT("Flying over the plate does not trigger"),Trap->TrySpring(C,C->GetActorLocation()));
        C->SetActorLocation(FVector(80000,0,90),false,nullptr,ETeleportType::TeleportPhysics);C->ShieldUntil=W->GetTimeSeconds()+10;TestTrue(TEXT("Shield consumes the trap"),Trap->TrySpring(C,C->GetActorLocation()));Tick();TestTrue(TEXT("Shield prevents upward launch"),C->GetVelocity().Z<100);
        W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);++Run;
    }
    for(int Case=0;Case<6;++Case)for(int RunIndex:{0,2})
    {
        TestTrue(TEXT("Contact roll is stable across 30, 60 and 120 FPS"),FMath::Abs(Samples[RunIndex][Case].Roll-Samples[1][Case].Roll)<.55f);
        TestTrue(TEXT("Contact pitch is stable across 30, 60 and 120 FPS"),FMath::Abs(Samples[RunIndex][Case].Pitch-Samples[1][Case].Pitch)<.65f);
    }
    return true;
}
#endif

