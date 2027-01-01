#include "CRGame.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CRDentZones.h"
#include "CRImpactLoad.h"
#include "CRMovingFleetData.h"
#include "CRGameplayExperiments.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRDentMotionTest,"CrashEscape.Damage.ContactMotion",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRDentMotionTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);
    S->StartTime=-10.f;S->EndTime=10000.f;S->GameplayFeatures=CRGameplay::All;
    W->BeginPlay();S->HandleBeginPlay();
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    int32 Passes=0;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        auto* Car=W->SpawnActor<ACRVehicle>(FVector(400,-50,600),FRotator(0,29,0),Spawn);
        if(!TestNotNull(TEXT("Car"),Car))continue;
        Car->Configure(Model.Kind);
        if(!TestTrue(TEXT("Mechanical model"),Car->HasMechanicalModel()&&Car->MechanicalParts[0]&&
            Car->MechanicalParts[0]->GetStaticMesh())){Car->Destroy();continue;}
        auto* Shell=Car->MechanicalParts[0].Get();
        const auto Box=CRDentZones::ForVehicle(*Car,*Shell).FrontBumper;
        const FTransform Pose=Car->GetActorTransform();
        const FVector Hit=Pose.TransformPosition(Box.GetCenter()+Box.GetExtent()*FVector(1.,.72,.25));
        auto Strike=[&]()
        {
            const CRImpactLoad::FSample Load{Car,FVector(-1.,0.,0.),FVector(0,.15,0),1950.f};
            TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&Load);
            Car->Damage(Car->MaxHealth()*.05f,Hit,false,0,false,Car->MaxHealth()*.233f);
        };
        auto Depth=[&]()
        {
            const auto& Data=Shell->GetCustomPrimitiveData().Data;
            return Data.Num()>=8?FVector(Data[4],Data[5],Data[6]).Size():0.;
        };
        double Reference=0.;
        for(int32 FPS:{30,60,120})
        {
            const auto Id=FString::Printf(TEXT("CRUSH kind=%d fps=%d "),int32(Car->Kind),FPS);
            Car->RepairAtGarage();
            Strike();
            if(!TestTrue(Id+TEXT("live contact starts compression"),Car->bAnimatingDents&&Car->Dents.Num()>0&&Depth()>0.))
                continue;
            const auto Health=Car->Health;
            const auto Wear=Car->PanelWear;
            const FVector Stored=Car->Dents[0].Push;
            const auto Pattern=Car->Dents[0].SurfacePattern;
            const auto Paint=Shell->GetCustomPrimitiveData().Data[7];
            const double First=Depth();
            double Peak=First,Sample=0.;
            for(int32 I=1;I<=FPS/2;++I)
            {
                Car->AdvanceDentAnimation(1.f/FPS);
                const double D=Depth();
                if(I==FPS/15)Sample=D;
                Peak=FMath::Max(Peak,D);
                if(I==1)
                {
                    Car->RefreshDents();
                    TestTrue(Id+TEXT("refresh retains current progress"),FMath::Abs(Depth()-D)<.005);
                }
                if(Shell->GetCustomPrimitiveData().Data[7]!=Paint){AddError(Id+TEXT("paint encoding moved"));break;}
            }
            const double Final=Depth();
            if(FPS==30)Reference=Sample;
            TestTrue(Id+TEXT("same deformation at 66.7 ms"),FMath::Abs(Sample-Reference)<.025);
            TestTrue(Id+TEXT("short bounded rebound and permanent crease"),
                !Car->bAnimatingDents&&First<Final*.4&&Sample>First&&Peak>Final*1.022&&Peak<=Final*1.18);
            TestTrue(Id+TEXT("no hidden damage or surface reroll"),
                Car->Health==Health&&Car->PanelWear==Wear&&Car->Dents[0].SurfacePattern==Pattern&&Car->Dents[0].Push==Stored);
            AddInfo(Id+FString::Printf(TEXT("first=%.3f peak=%.3f settled=%.3f"),First,Peak,Final));
            ++Passes;
        }
        Car->RepairAtGarage();
        Strike();Car->AdvanceDentAnimation(.035f);
        const double Mid=Depth();
        Strike();
        TestTrue(TEXT("Another hit starts from current compression"),Depth()+.05>=Mid);
        Car->RepairAtGarage();Car->AdvanceDentAnimation(.1f);
        TestTrue(TEXT("Repair cancels the animation immediately"),!Car->bAnimatingDents&&Depth()<.001&&Car->Dents.IsEmpty());
        Car->ShieldUntil=100.f;
        Strike();
        TestTrue(TEXT("Shield never starts an animation"),!Car->bAnimatingDents&&Depth()<.001&&Car->Dents.IsEmpty());
        Car->Destroy();
    }
    TestEqual(TEXT("All models at three frame rates"),Passes,57);
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    return true;
}
#endif
