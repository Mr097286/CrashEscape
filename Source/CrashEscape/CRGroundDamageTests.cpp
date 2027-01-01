#include "CRGroundDamage.h"
#include "CRRocketScar.h"
#include "CRBowl.h"
#include "CRGame.h"
#include "CRWindingTrack.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRGroundDamageTest,"CrashEscape.Physics.RocketTerrainDepression",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRGroundDamageTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_GroundDentTest")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);State->EndTime=10000;W->BeginPlay();State->HandleBeginPlay();
    auto Trace=[&](FVector P,FVector N)
    {FHitResult H;W->LineTraceSingleByObjectType(H,P+N*80,P-N*80,FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams(SCENE_QUERY_STAT(DentTest),true));return H;};
    for(int Variant=0;Variant<3;++Variant)
    {
        auto* A=W->SpawnActor<AActor>();auto* Mesh=NewObject<UProceduralMeshComponent>(A);A->SetRootComponent(Mesh);Mesh->SetCollisionProfileName(TEXT("BlockAll"));Mesh->SetCollisionObjectType(ECC_WorldStatic);Mesh->RegisterComponent();
        const FTransform T(FRotator(Variant==1?24:0,Variant==1?19:0,0),FVector(Variant*6000,0,900));A->SetActorTransform(T);
        const TArray<FVector> V={FVector(-1800,-900,0),FVector(1800,-900,0),FVector(1800,900,0),FVector(-1800,900,0)};
        Mesh->CreateMeshSection(0,V,{0,1,2,0,2,3},{FVector::UpVector,FVector::UpVector,FVector::UpVector,FVector::UpVector},{FVector2D(0,0),FVector2D(10,0),FVector2D(10,5),FVector2D(0,5)},{},{},true);
        const FVector P=T.TransformPosition(FVector(35,27,0)),N=T.TransformVectorNoScale(FVector::UpVector);auto Hit=Trace(P,N);TestTrue(TEXT("Original bridge top is solid"),Hit.bBlockingHit);
        if(Variant==2)A->Tags.Add(TEXT("CR_SurfaceDirt"));
        auto* Scar=ACRRocketScar::Impact(W,Hit,nullptr);TestNotNull(TEXT("Impact retains its scorch"),Scar);
        const auto Dent=Trace(P,N);const float Depth=FVector::DotProduct(Hit.ImpactPoint-Dent.ImpactPoint,N);
        UE_LOG(LogTemp,Display,TEXT("CR_DENT_TEST surface=%d depth=%.2f vertices=%d"),Variant,Depth,Mesh->GetProcMeshSection(0)->ProcVertexBuffer.Num());
        TestTrue(TEXT("Larger rocket crater physically lowers by 24 to 35 cm"),Dent.bBlockingHit&&Depth>24&&Depth<35);
        TestTrue(TEXT("Outside crater road is unchanged"),Trace(P+T.TransformVectorNoScale(FVector(450,0,0)),N).ImpactPoint.Equals(P+T.TransformVectorNoScale(FVector(450,0,0)),.1));
        const auto* Section=Mesh->GetProcMeshSection(0);bool HasLoweredVertex=false;for(const auto& Vertex:Section->ProcVertexBuffer){HasLoweredVertex|=Vertex.Position.Z< -18;TestFalse(TEXT("Finite mesh and normals"),Vertex.Position.ContainsNaN()||Vertex.Normal.ContainsNaN());}
        TestTrue(TEXT("Visible road vertices lower along with collision"),HasLoweredVertex);
        ACRGroundDamage::Impact(W,Dent,110);TestTrue(TEXT("Repeated shot cannot drill through deck"),FVector::DotProduct(Hit.ImpactPoint-Trace(P,N).ImpactPoint,N)<36);
    }
    auto* Bowl=W->SpawnActor<ACRBowl>();Bowl->InitializeCraterCollision();
    const FVector Ground(-4000,0,ACRBowl::HeightAt(FVector(-4000,0,0)));const auto H=Trace(Ground,FVector::UpVector);
    TestTrue(TEXT("Arena collision tile receives rocket"),H.GetActor()==Bowl);
    TestTrue(TEXT("Arena accepts physical damage"),ACRGroundDamage::Impact(W,H,145));
    const float Before=Trace(Ground,FVector::UpVector).ImpactPoint.Z;
    TestTrue(TEXT("Tile collision is lowered"),Before<Ground.Z-18);
    TestTrue(TEXT("Later meteor is accepted"),Bowl->AddMeteorCrater(FVector(1600,0,0)));
    TestTrue(TEXT("Meteor rebuild preserves remote rocket hole"),FMath::Abs(Trace(Ground,FVector::UpVector).ImpactPoint.Z-Before)<.2);
    auto* Circuit=W->SpawnActor<ACRWindingTrack>();Circuit->Rebuild();
    const FVector Spot=ACRWindingTrack::CircuitPoint(.16f);
    const auto Original=Trace(FVector(Spot.X,Spot.Y,ACRBowl::HeightAt(Spot)),FVector::UpVector);
    TestTrue(TEXT("Circuit is supported physically by the bowl"),Original.GetActor()==Bowl);
    if(Original.GetActor()==Bowl)
    {
        TestTrue(TEXT("Circuit impact accepted"),ACRGroundDamage::Impact(W,Original,205));
        const auto Contact=Trace(Original.ImpactPoint,FVector::UpVector);
        auto CheckSurface=[&]()
        {
            const auto* Sec=Circuit->Road->GetProcMeshSection(0);
            FVector Visible=FVector::ZeroVector,Normal;bool Found=false;
            if(Sec)for(int K=0;K<Sec->ProcIndexBuffer.Num();K+=3)
            {
                auto V=[&](int J){return Circuit->Road->GetComponentTransform().TransformPosition(Sec->ProcVertexBuffer[Sec->ProcIndexBuffer[K+J]].Position);};
                if(FMath::SegmentTriangleIntersection(Original.ImpactPoint+FVector(0,0,65),Original.ImpactPoint-FVector(0,0,90),V(0),V(1),V(2),Visible,Normal)){Found=true;break;}
            }
            TestTrue(TEXT("Asphalt visible over wheel contact within 3 cm"),Found&&Contact.bBlockingHit&&FMath::Abs(Visible.Z-Contact.ImpactPoint.Z)<3.f);
            TestTrue(TEXT("Tyre contact and visible asphalt both inside dent"),Found&&Visible.Z<Original.ImpactPoint.Z-18.f);
        };
        CheckSurface();Circuit->Rebuild();CheckSurface();
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
