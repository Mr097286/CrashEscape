#include "CRGame.h"
#include "CRBowl.h"
#include "CRWindingTrack.h"
#include "CRDestructibleProp.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "ProceduralMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Misc/AutomationTest.h"
#include "AIController.h"
#if WITH_EDITOR
#include "StaticMeshCompiler.h"
#endif
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRTrackExpansionTest,"CrashEscape.Gameplay.TrackExpansion",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRTrackExpansionTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_TrackExpansion")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();W->SpawnActor<ACRBowl>();auto* Track=W->SpawnActor<ACRWindingTrack>();
    auto Tick=[&](int N){for(int i=0;i<N;++i){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}};
    float Length=0,MinR=FLT_MAX;int32 Missing=0;Tick(2);
    for(int32 i=0;i<384;++i)
    {
        const float T=i/384.f;const FVector P=ACRWindingTrack::CircuitPoint(T),Prev=ACRWindingTrack::CircuitPoint(T-1/384.f),Next=ACRWindingTrack::CircuitPoint(T+1/384.f),Right=ACRWindingTrack::CircuitRight(T);
        Length+=FVector::Dist2D(P,Next);const float Angle=FMath::Acos(FMath::Clamp(float(FVector::DotProduct((P-Prev).GetSafeNormal2D(),(Next-P).GetSafeNormal2D())),-1.f,1.f));
        if(Angle>.0001f)MinR=FMath::Min(MinR,float(FVector::Dist2D(P,Next))/Angle);
        for(float Side:{-750.f,0.f,750.f})
        {
            const FVector Q=P+Right*Side;FHitResult H;TestTrue(TEXT("Road stays inside expanded outer barrier"),ACRBowl::BoundaryDistance(Q)<ACRBowl::OuterApron-150);
            if(!W->LineTraceSingleByChannel(H,Q+FVector(0,0,200),Q-FVector(0,0,200),ECC_Visibility)||H.ImpactNormal.Z<.98f)++Missing;
        }
    }
    TestEqual(TEXT("Both road edges and centre have continuous level collision"),Missing,0);
    TestTrue(TEXT("Curve radii leave room for full width without folds"),MinR>ACRWindingTrack::HalfRoadWidth*1.3f);
    TestTrue(TEXT("Winding circuit has substantial length"),Length>65000&&Length<120000);
    TestFalse(TEXT("Road overlay does not add tyre-catching collision seams"),Track->Road->GetProcMeshSection(0)->bEnableCollision);
    AddInfo(FString::Printf(TEXT("Circuit length %.1f m, narrowest radius %.1f m, surface checks=1152"),Length/100,MinR/100));
    FActorSpawnParameters Cars;Cars.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for(ECRVehicleKind Kind:{ECRVehicleKind::Nitro,ECRVehicleKind::Ram,ECRVehicleKind::Tricycle,ECRVehicleKind::Klin,ECRVehicleKind::Armored,ECRVehicleKind::Muscle})
    {
        const FVector P=ACRWindingTrack::CircuitPoint(0)+FVector(0,0,90),Forward=ACRWindingTrack::CircuitPoint(.001f)-P;
        auto* Car=W->SpawnActor<ACRVehicle>(P,Forward.GetSafeNormal2D().Rotation(),Cars);Car->Configure(Kind);if(Kind==ECRVehicleKind::Tricycle)Car->SetActorScale3D(FVector(1.5));Car->ParkOnGround();
        auto* D=W->SpawnActor<ACRDriver>(P+FVector(250,0,30),FRotator::ZeroRotator,Cars);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Enter car on expanded circuit"),D->Enter(Car));
        int32 Goal=1,Frames=0;float MinUp=1,MaxZ=0;
        while(Goal<=128&&Frames++<11000)
        {
            const FVector Target=ACRWindingTrack::CircuitPoint(Goal/128.f);
            if(FVector::Dist2D(Car->GetActorLocation(),Target)<450){++Goal;continue;}
            Car->DriveToward(Target-Car->GetActorLocation());Car->SetDriveInput(Car->GetVelocity().Size2D()>1400?-.35f:.7f,Car->SteeringInput);Tick(1);
            MinUp=FMath::Min(MinUp,float(Car->GetActorUpVector().Z));MaxZ=FMath::Max(MaxZ,float(Car->GetActorLocation().Z));
        }
        AddInfo(FString::Printf(TEXT("Circuit drive kind=%d waypoints=%d/128 frames=%d health=%.1f min_up=%.2f max_z=%.1f"),int(Kind),Goal-1,Frames,Car->Health,MinUp,MaxZ));
        TestEqual(TEXT("Actual vehicle completes winding lap"),Goal,129);TestTrue(TEXT("Winding lap stays upright and on ground"),MinUp>.75f&&MaxZ<(Kind==ECRVehicleKind::Tricycle?200:150));TestTrue(TEXT("No invisible impact damage on road"),Car->Health>Car->MaxHealth()*.98f);
        D->Destroy();AI->Destroy();Car->Destroy();
    }
    TArray<UStaticMesh*> Meshes;for(const TCHAR* Path:{TEXT("/Game/Environment/Barrier/SM_BarrierIntact.SM_BarrierIntact"),TEXT("/Game/Environment/Barrier/SM_BarrierChipped.SM_BarrierChipped"),TEXT("/Game/Environment/Barrier/SM_BarrierBreached.SM_BarrierBreached"),TEXT("/Game/Environment/Toy/Meshes/SM_P03_Fence.SM_P03_Fence"),TEXT("/Game/Environment/Toy/Meshes/SM_P04_TyreBarrier.SM_P04_TyreBarrier")})Meshes.Add(LoadObject<UStaticMesh>(nullptr,Path));
#if WITH_EDITOR
    bool Installed=true;for(auto* Mesh:Meshes)Installed&=TestNotNull(TEXT("Required expansion mesh is installed"),Mesh);
    if(!Installed){W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return false;}
    FStaticMeshCompilingManager::Get().FinishCompilation(Meshes);
#endif
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;auto* Source=W->SpawnActor<AActor>();
    auto Prop=[&](ECRPropKind Kind,FVector P){auto* A=W->SpawnActor<ACRDestructibleProp>(P,FRotator::ZeroRotator,Spawn);A->Kind=Kind;A->IntactMesh=nullptr;A->SetActorScale3D(Kind==ECRPropKind::Concrete?FVector(4,.45,1.4):FVector(1));A->Rebuild();return A;};
    auto* Concrete=Prop(ECRPropKind::Concrete,FVector(0,0,70));Tick(2);
    auto Blocks=[&](){FHitResult H;return W->LineTraceSingleByChannel(H,FVector(0,-250,65),FVector(0,250,65),ECC_Visibility);};
    TestTrue(TEXT("Concrete obstacle initially collides"),Blocks());Concrete->ReceiveImpact(400,FVector(0,0,70),Source);TestEqual(TEXT("Light contact preserves prop"),int(Concrete->DamageStage),0);
    Concrete->ReceiveImpact(1200,FVector(0,0,70),Source);TestEqual(TEXT("First impact creates chip"),int(Concrete->DamageStage),1);Concrete->ReceiveImpact(1200,FVector(0,0,70),Source);TestEqual(TEXT("Duplicate contacts cannot advance stage"),int(Concrete->DamageStage),1);
    Tick(50);Concrete->ReceiveImpact(1200,FVector(0,0,70),Source);TestEqual(TEXT("Second impact creates breach"),int(Concrete->DamageStage),2);
    Tick(50);Concrete->ReceiveImpact(1200,FVector(0,0,70),Source);TestEqual(TEXT("Third impact breaks obstacle"),int(Concrete->DamageStage),3);TestFalse(TEXT("Destroyed prop leaves no invisible wall"),Blocks());
    auto* Fast=Prop(ECRPropKind::Concrete,FVector(900,0,70));TestTrue(TEXT("Fast ram opens concrete immediately"),Fast->ReceiveImpact(2450,Fast->GetActorLocation(),Source));
    for(auto Kind:{ECRPropKind::Fence,ECRPropKind::Tyres}){auto* A=Prop(Kind,FVector(-1200,int(Kind)*650,0));TestTrue(TEXT("Wood and tyres break on a normal ram"),A->ReceiveImpact(900,A->GetActorLocation(),Source));TestEqual(TEXT("Soft prop collision removed"),A->Mesh->GetCollisionEnabled(),ECollisionEnabled::NoCollision);}
    auto* BlastTarget=Prop(ECRPropKind::Fence,FVector(2000,0,ACRBowl::HeightAt(FVector(2000,0,0))+2));ACRDestructibleProp::Blast(W,BlastTarget->Mesh->Bounds.Origin+FVector(0,-100,20),360,32.5f,Source);TestEqual(TEXT("Rocket-sized blast destroys nearby fence"),int(BlastTarget->DamageStage),3);
    auto* Protected=Prop(ECRPropKind::Fence,FVector(3000,0,0));S->bLobby=true;Protected->ReceiveImpact(2500,Protected->GetActorLocation(),Source);TestEqual(TEXT("Lobby does not accumulate destruction"),int(Protected->DamageStage),0);
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
