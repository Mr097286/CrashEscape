#include "CRMeteorEvent.h"
#include "CRBowl.h"
#include "CRArenaFeatures.h"
#include "CRPolishFX.h"
#include "ProceduralMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRMeteorSequenceTest,"CrashEscape.Gameplay.MeteorSequence",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRMeteorSequenceTest::RunTest(const FString&)
{
    UWorld* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("MeteorTest")));
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;S->bLobby=false;
    auto* Bowl=W->SpawnActor<ACRBowl>();auto* PC=W->SpawnActor<APlayerController>();
    W->BeginPlay();S->HandleBeginPlay();
    auto* Station=W->SpawnActor<ACRArenaStation>();Station->Kind=ECRArenaStationKind::Meteor;Station->MeteorWarningSeconds=4;Station->OnConstruction(Station->GetTransform());
    TestTrue(TEXT("Schedule accepted"),Station->ScheduleMeteor());TestFalse(TEXT("Duplicate schedule rejected"),Station->ScheduleMeteor());
    ACRMeteorEvent* Event=nullptr;for(TActorIterator<ACRMeteorEvent> It(W);It;++It)Event=*It;TestNotNull(TEXT("Replicated event created"),Event);
    if(Event)
    {
        const bool Imported=Event->ConceptRock->GetStaticMesh()!=nullptr;
        AddInfo(FString::Printf(TEXT("METEOR_APPEARANCE selected=%s optional_imported_mesh=%d"),Imported?TEXT("supplied_static_mesh"):TEXT("procedural_natural_stone"),Imported));
        if(Imported)
        {
            TestTrue(TEXT("Selected imported meteor contains render triangles"),Event->ConceptRock->GetStaticMesh()->GetNumLODs()>0&&Event->ConceptRock->GetStaticMesh()->GetNumTriangles(0)>0);
            TestNotNull(TEXT("Selected imported meteor material is installed"),Event->ConceptRock->GetMaterial(0));
        }
        else
        {
            const auto* Stone=Event->Rock->GetProcMeshSection(0);
            if(TestNotNull(TEXT("Supported natural-stone fallback contains a mesh section"),Stone))
            {
                TestTrue(TEXT("Fallback meteor has nonempty indexed geometry"),Stone->ProcVertexBuffer.Num()>0&&Stone->ProcIndexBuffer.Num()>0&&Stone->ProcIndexBuffer.Num()%3==0);
                bool Outward=true,ValidIndices=true;TMap<FIntVector,uint32> Positions;TArray<uint32> Weld;
                for(const auto& Vertex:Stone->ProcVertexBuffer)
                {
                    Outward&=!Vertex.Position.ContainsNaN()&&!Vertex.Normal.ContainsNaN()&&FVector::DotProduct(Vertex.Position,Vertex.Normal)>0;
                    const FIntVector Key(FMath::RoundToInt(Vertex.Position.X*100),FMath::RoundToInt(Vertex.Position.Y*100),FMath::RoundToInt(Vertex.Position.Z*100));
                    if(const auto* Found=Positions.Find(Key))Weld.Add(*Found);else{const uint32 Index=Positions.Num();Positions.Add(Key,Index);Weld.Add(Index);}
                }
                TMap<uint64,int32> Edges;
                for(int32 Triangle=0;Triangle+2<Stone->ProcIndexBuffer.Num();Triangle+=3)
                {
                    uint32 V[3];bool Valid=true;
                    for(int32 Corner=0;Corner<3;++Corner){const uint32 Index=Stone->ProcIndexBuffer[Triangle+Corner];Valid&=Index<uint32(Weld.Num());if(Index<uint32(Weld.Num()))V[Corner]=Weld[Index];}
                    ValidIndices&=Valid;if(!Valid||V[0]==V[1]||V[1]==V[2]||V[0]==V[2])continue;
                    for(int32 Corner=0;Corner<3;++Corner){uint32 A=V[Corner],B=V[(Corner+1)%3];if(A>B)Swap(A,B);++Edges.FindOrAdd((uint64(A)<<32)|B);}
                }
                int32 UnpairedEdges=0;for(const auto& Edge:Edges)UnpairedEdges+=Edge.Value!=2;
                TestTrue(TEXT("Fallback meteor has valid outward finite surface vertices"),Outward&&ValidIndices);
                TestEqual(TEXT("Fallback meteor surface is closed after welding its UV seam"),UnpairedEdges,0);
            }
            TestNotNull(TEXT("Selected natural-stone material is installed"),Event->Rock->GetMaterial(0));
        }
        const FVector P=Event->ImpactPoint;
        auto Trace=[&](const FVector& At,FHitResult& H){FCollisionQueryParams Q;return W->LineTraceSingleByObjectType(H,At+FVector(0,0,2000),At-FVector(0,0,2000),FCollisionObjectQueryParams(ECC_WorldStatic),Q)&&H.GetActor()==Bowl;};
        FHitResult Before,After,FarBefore,FarAfter;TestTrue(TEXT("Original floor hit"),Trace(P,Before));Trace(P+FVector(1400,0,0),FarBefore);
        const FVector Start=CRMeteor::FlightPosition(P,0),Middle=CRMeteor::FlightPosition(P,.5f),End=CRMeteor::FlightPosition(P,1);
        TestTrue(TEXT("Diagonal descending trajectory"),Start.Z>Middle.Z&&Middle.Z>End.Z&&FVector::Dist2D(Start,End)>6000);
        TestTrue(TEXT("Rock finishes at impact, not beneath arena"),FMath::IsNearlyEqual(float(End.Z-P.Z),410.f,1.f));
        TestTrue(TEXT("Smooth rim meets original terrain"),FMath::Abs(CRMeteor::CraterOffset(P+FVector(1100,0,0),P))<.01f);
        auto* Near=W->SpawnActor<ACRVehicle>(P+FVector(450,0,200),FRotator::ZeroRotator);Near->Collision->SetSimulatePhysics(false);Near->SetActorTickEnabled(false);const float Health=Near->Health;
        auto* Far=W->SpawnActor<ACRVehicle>(P+FVector(1800,0,200),FRotator::ZeroRotator);Far->Collision->SetSimulatePhysics(false);Far->SetActorTickEnabled(false);const float FarHealth=Far->Health;
        auto Tick=[&](float Seconds){for(int K=0;K<FMath::CeilToInt(Seconds*60);++K){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}};
        Tick(3.5f);
        TestTrue(TEXT("Exactly the selected meteor representation is visible during flight"),Imported?Event->ConceptRock->IsVisible()&&!Event->Rock->IsVisible():Event->Rock->IsVisible()&&!Event->ConceptRock->IsVisible());
        TestFalse(TEXT("No premature impact"),Event->bImpacted);TestEqual(TEXT("No premature crater"),Bowl->MeteorCraters.Num(),0);
        TestTrue(TEXT("Ground warning built before impact"),Event->Warning->GetNumSections()>0);TestEqual(TEXT("Warning never blocks vehicles"),Event->Warning->GetCollisionEnabled(),ECollisionEnabled::NoCollision);
        Tick(.65f);TestTrue(TEXT("Impact occurred"),Event->bImpacted);TestEqual(TEXT("One crater"),Bowl->MeteorCraters.Num(),1);
        TestTrue(TEXT("Physical floor remains traceable"),Trace(P,After));TestTrue(TEXT("Collision floor lowered by crater"),Before.ImpactPoint.Z-After.ImpactPoint.Z>200);
        Trace(P+FVector(1400,0,0),FarAfter);TestTrue(TEXT("Outside terrain unchanged"),FMath::Abs(FarAfter.ImpactPoint.Z-FarBefore.ImpactPoint.Z)<1);
        TestTrue(TEXT("Nearby empty vehicle damaged too"),Near->Health<Health);TestEqual(TEXT("Distant vehicle safe"),Far->Health,FarHealth);
        TestNull(TEXT("Boss waits for dust before emerging"),Event->SpawnedBoss.Get());
        Tick(.85f);auto* Boss=Cast<ACRMeteorBoss>(Event->SpawnedBoss);TestNotNull(TEXT("Boss created after delay"),Boss);
        if(Boss){TestTrue(TEXT("Boss emerges visibly over time"),Boss->IsEmerging());TestEqual(TEXT("No hidden collision during emergence"),Boss->GetCapsuleComponent()->GetCollisionEnabled(),ECollisionEnabled::NoCollision);TestTrue(TEXT("Boss starts underneath crater floor"),Boss->GetActorLocation().Z<Boss->RiseFloor.Z);}
        Tick(3.f);if(Boss){TestFalse(TEXT("Emergence finished"),Boss->IsEmerging());TestEqual(TEXT("Boss can walk and fight after rising"),Boss->GetCharacterMovement()->MovementMode.GetValue(),MOVE_Walking);TestFalse(TEXT("Boss cannot steal a vehicle"),Boss->Enter(Far));}
        int Count=0;for(TActorIterator<ACRMeteorBoss> It(W);It;++It)++Count;TestEqual(TEXT("Exactly one boss"),Count,1);
        const float HP=Near->Health;Tick(.3f);TestEqual(TEXT("Impact damage not repeated every frame"),Near->Health,HP);
        TestFalse(TEXT("Repeat crater does not stack"),Bowl->AddMeteorCrater(P));TestEqual(TEXT("Still one crater"),Bowl->MeteorCraters.Num(),1);
        FHitResult Repeat;Trace(P,Repeat);TestTrue(TEXT("Depth unchanged on duplicate impact"),FMath::Abs(Repeat.ImpactPoint.Z-After.ImpactPoint.Z)<1);
        TestTrue(TEXT("Particle budget remains bounded"),ACRPolishFX::Get(W)->ParticleCount()<=ACRPolishFX::Budget);
        TestNotNull(TEXT("Selected meteor material remains available"),Imported?Event->ConceptRock->GetMaterial(0):Event->Rock->GetMaterial(0));TestNotNull(TEXT("Scorch material installed"),Bowl->MeteorScorch->GetMaterial(0));
        TestEqual(TEXT("Sixteen physical cosmetic fragments"),Event->Fragments.Num(),16);
        Tick(3.f);
        TArray<FVector> Debris;for(const auto& Fragment:Event->Fragments)Debris.Add(Fragment->GetComponentLocation());
        Tick(.3f);
        for(int32 K=0;K<Debris.Num();++K)TestTrue(TEXT("Stone fragments settle instead of endlessly bouncing"),FVector::Dist(Debris[K],Event->Fragments[K]->GetComponentLocation())<2.f);
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRMeteorDynamicsTest,"CrashEscape.Gameplay.MeteorDynamics",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRMeteorDynamicsTest::RunTest(const FString&)
{
    const FVector Point(500,-800,120);
    for(int32 K=0;K<20;++K)
    {
        const float T=K/20.f,Dt=.01f;
        const FVector A=CRMeteor::FlightVelocity(T),B=CRMeteor::FlightVelocity(T+Dt);
        TestTrue(TEXT("Fall always descends"),A.Z<0);
        TestTrue(TEXT("Horizontal momentum stays constant"),FMath::Abs(B.X-A.X)<.01&&FMath::Abs(B.Y-A.Y)<.01);
        TestTrue(TEXT("Vertical acceleration is gravity"),FMath::IsNearlyEqual(float((B.Z-A.Z)/(Dt*CRMeteor::FlightSeconds)),-980.f,.1f));
        const FVector Secant=(CRMeteor::FlightPosition(Point,T+Dt)-CRMeteor::FlightPosition(Point,T))/(Dt*CRMeteor::FlightSeconds);
        TestTrue(TEXT("Trajectory agrees with velocity"),Secant.Equals((A+B)*.5,.15));
    }
    const FVector V(800,160,-700),N=FVector::UpVector,Bounce=CRMeteor::DebrisBounce(V,N);
    TestTrue(TEXT("Impact sends debris out of the surface"),FVector::DotProduct(Bounce,N)>0);
    TestTrue(TEXT("Stone loses most energy on contact"),Bounce.SizeSquared()<V.SizeSquared()*.35);
    TestTrue(TEXT("Restitution is low, not rubbery"),FMath::IsNearlyEqual(float(Bounce.Z),119.f,.1f));
    const FVector Slope=FVector(.3,0,1).GetSafeNormal();
    TestTrue(TEXT("Sloping crater normal respected"),FVector::DotProduct(CRMeteor::DebrisBounce(V,Slope),Slope)>=0);
    TestTrue(TEXT("Separating velocity is not bounced twice"),CRMeteor::DebrisBounce(FVector(0,0,10),N).Equals(FVector(0,0,10)));
    return true;
}
#endif
