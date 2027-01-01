#include "CRGame.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CRDentZones.h"
#include "CRMovingFleetData.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRDentSpreadTest,"CrashEscape.Damage.AdjacentPanels",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FCRDentSpreadTest::RunTest(const FString&)
{
    UWorld* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();
    W->SetGameState(State);
    State->EndTime=1000;
    W->BeginPlay();
    State->HandleBeginPlay();
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    int32 Checked=0;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        const FString Id=FString::Printf(TEXT("kind=%d "),int32(Model.Kind));
        auto* Car=W->SpawnActor<ACRVehicle>(FVector(180,-90,410),FRotator(0,37,0),Spawn);
        if(!TestNotNull(Id+TEXT("spawned"),Car))continue;
        Car->Configure(Model.Kind);
        auto* Shell=Car->HasMechanicalModel()?Car->MechanicalParts[0].Get():nullptr;
        if(!TestTrue(Id+TEXT("vehicle mesh"),Shell&&Shell->GetStaticMesh()))
        {Car->Destroy();continue;}
        const auto ToCar=Shell->GetComponentTransform().GetRelativeTransform(Car->GetActorTransform());
        const FBox Bounds=Shell->GetStaticMesh()->GetBoundingBox().TransformBy(ToCar);
        const auto Zones=CRDentZones::ForVehicle(*Car,*Shell);
        const auto Wear=Car->PanelWear;
        const float Health=Car->Health;
        // Feed fixed replicated contacts to the real material path. This
        // isolates visual load transfer from impact strength randomisation.
        for(double Side:{-1.,1.})
        for(int32 Case=0;Case<4;++Case)
        {
            const FString Label=Id+FString::Printf(TEXT("case=%d side=%d "),Case,int32(Side));
            const double End=Case==0?1.:-1.;
            const FBox& Face=Case==0?Zones.FrontBumper:Zones.RearBumper;
            FCRDent D;
            if(Case<2)
            {
                D.Point=Face.GetCenter()+Face.GetExtent()*FVector(End,.75*Side,.22);
                D.Push=FVector(-End,.55*Side,-.17).GetSafeNormal()*12.;
            }
            else if(Case==2)
            {
                D.Point=Bounds.GetCenter()+Bounds.GetExtent()*FVector(0.,Side*.52,.94);
                D.Push=FVector(0.,0.,-12.);
            }
            else
            {
                D.Point=Bounds.GetCenter()+Bounds.GetExtent()*FVector(0.,Side*.98,0.);
                D.Push=FVector(0.,-12.*Side,0.);
            }
            Car->Dents.Reset();
            Car->Dents.Add(D);
            Car->RefreshDents();
            Car->AdvanceDentAnimation(.5f);
            const auto& Data=Shell->GetCustomPrimitiveData().Data;
            if(!TestTrue(Label+TEXT("adjacent fold uploaded"),Data.Num()>=16&&Data[11]>0.f))continue;
            const FVector P=ToCar.TransformPosition(FVector(Data[8],Data[9],Data[10]));
            const FVector V=ToCar.TransformVector(FVector(Data[12],Data[13],Data[14]));
            const double Radius=Data[11]*ToCar.GetScale3D().GetAbs().GetMin();
            TestTrue(Label+TEXT("only the struck side moves inward"),
                Side*(P.Y-Bounds.GetCenter().Y)>Radius&&Side*V.Y<-.5);
            TestTrue(Label+TEXT("secondary fold stays clear of peak and is unpainted"),
                FVector::Dist(P,D.Point)>Radius&&Data[15]==0.f&&V.Size()<D.Push.Size()*.5);
            if(Case==2)TestTrue(Label+TEXT("closer roof pillar sinks"),P.Z<D.Point.Z&&V.Z<0.);
            TestTrue(Label+TEXT("same dent, health and mounts"),Car->Dents.Num()==1
                &&Car->Dents[0].Point==D.Point&&Car->Dents[0].Push==D.Push
                &&Car->PanelWear==Wear&&Car->Health==Health);
            ++Checked;
        }
        Car->Destroy();
    }
    TestEqual(TEXT("Both sides, four contact regions across active models"),
        Checked,8*int32(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)));
    W->EndPlay(EEndPlayReason::Quit);
    GEngine->DestroyWorldContext(W);
    W->DestroyWorld(false);
    return true;
}
#endif
