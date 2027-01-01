#include "CRGame.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CRBonnetResponse.h"
#include "CRGameplayExperiments.h"
#include "CRImpactLoad.h"
#include "CRMovingFleetData.h"
#include "CRPhaseEcho.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRoofTailTest,"CrashEscape.Damage.RoofAndTail",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRoofTailTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
    State->StartTime=-3;State->EndTime=1000;State->GameplayFeatures=CRGameplay::All;
    W->BeginPlay();State->HandleBeginPlay();
    FActorSpawnParameters S;S.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    int32 Checks=0;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        auto* Car=W->SpawnActor<ACRVehicle>(FVector(90,60,3500+100*Checks),FRotator(0,39,0),S);
        if(!TestNotNull(TEXT("vehicle"),Car))continue;
        Car->Configure(Model.Kind);
        const auto* Shell=Car->MechanicalParts[0].Get();
        if(!TestTrue(TEXT("fleet shell"),Shell&&Shell->GetStaticMesh())){Car->Destroy();continue;}
        const auto Zone=CRDentZones::ForVehicle(*Car,*Shell);
        const FBox& Face=Zone.RearBumper;
        const auto Cabin=CRMovingFleet::IntegratedHull(Model.Kind);
        const auto Half=Cabin.GetScale3D();
        for(bool Roof:{false,true})for(double Side:{-1.,1.})
        {
            const FString Id=FString::Printf(TEXT("kind=%d roof=%d side=%d "),int32(Car->Kind),int32(Roof),int32(Side));
            const FVector At=Roof?Cabin.GetLocation()+Half*FVector(-.13,Side*.47,1.):
                Face.GetCenter()+Face.GetExtent()*FVector(-1.,Side*.65,.22);
            const auto Strike=[&](float Strength)
            {
                const CRImpactLoad::FSample Load{Car,Roof?-FVector::UpVector:FVector::ForwardVector,
                    FVector::ZeroVector,Strength<5.f?600.f:2160.f};
                TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&Load);
                TGuardValue<bool> Animate(Car->bCrushingContact,true);
                Car->AddDent(Car->GetActorTransform().TransformPosition(At),Strength);
            };
            Car->RepairAtGarage();
            const auto Mounts=Car->PanelWear;
            const float Health=Car->Health;
            Strike(3.f);
            TestTrue(Id+TEXT("tap stays local"),Car->DentMotionCount<=1&&Car->DentMotion[0].Target.Size()<4.);
            Car->RepairAtGarage();
            Strike(36.f);
            if(!TestEqual(Id+TEXT("one authoritative dent"),Car->Dents.Num(),1))continue;
            const auto Mark=Car->Dents[0];
            const auto& Hit=Car->DentMotion[0];
            TestTrue(Id+TEXT("broad progressive motion"),Car->bAnimatingDents&&Car->DentMotionCount>=2&&Hit.Radius>=67.f);
            TestTrue(Id+TEXT("roof crushes down, tail shortens forward"),Roof?
                Hit.Target.Z<-7.&&Side*Hit.Target.Y<-.18:Hit.Target.X>Mark.Push.X+.5);
            TestTrue(Id+TEXT("bonnet latch unaffected"),CRBonnetResponse::Opening(*Car,Zone.Hood).Index==INDEX_NONE);
            bool Follow=false;
            for(int32 I=1;I<Car->DentMotionCount;++I)
            {
                const auto& Fold=Car->DentMotion[I];
                TestTrue(Id+TEXT("only a real hit can crack or scratch"),Fold.Paint==0.f&&Fold.Delay>0.f);
                TestTrue(Id+TEXT("remote front edge stays unloaded"),Fold.Point.X+Fold.Radius<Zone.FrontBumper.Max.X);
                Follow|=Roof?Fold.Target.Z<-.2:Fold.Target.X>.2;
            }
            TestTrue(Id+TEXT("neighbouring structure moves with impact"),Follow);
            Car->AdvanceDentAnimation(.56f);
            const auto Data=Shell->GetCustomPrimitiveData().Data;
            TestTrue(Id+TEXT("settled, no extra HP or mount loss"),!Car->bAnimatingDents&&Car->PanelWear==Mounts&&Car->Health==Health);
            Car->Dents.Reset();Car->RefreshDents();
            Car->Dents.Add(Mark);Car->RefreshDents();
            TestTrue(Id+TEXT("one replicated mark reproduces the entire fold"),Data==Shell->GetCustomPrimitiveData().Data);
            if(Side>0.)
            {
                auto* Phase=Car->PhaseEcho.Get();
                Phase->bPhased=true;Phase->OnPhaseChanged();Car->RefreshDents();
                Phase->bPhased=false;Phase->OnPhaseChanged();Car->RefreshDents();
                TestTrue(Id+TEXT("exit from phase retains all loaded panels"),Data==Shell->GetCustomPrimitiveData().Data);
            }
            Car->RepairAtGarage();
            TestTrue(Id+TEXT("garage resets the material"),Car->DentMotionCount==0&&Car->Dents.IsEmpty()
                &&!Shell->GetCustomPrimitiveData().Data.ContainsByPredicate([](float X){return X!=0.f;}));
            ++Checks;
        }
        Car->Destroy();
    }
    TestEqual(TEXT("Both sides, roof and rear on each model"),Checks,76);

    // Check an inverted chassis through the ordinary ground callback.
    // Two equally fast slides have wildly different normal compression.
    auto* Floor=W->SpawnActor<AActor>();
    auto* Road=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Road);
    Road->SetBoxExtent(FVector(8000,8000,30));Road->SetCollisionProfileName(TEXT("BlockAll"));Road->RegisterComponent();
    for(float Vertical:{850.f,2190.f})
    {
        auto* Car=W->SpawnActor<ACRVehicle>(FVector(0,0,3500),FRotator(0,0,180),S);
        Car->Configure(ECRVehicleKind::Hornet);Car->bCoasting=true;
        Car->Collision->SetPhysicsLinearVelocity(FVector(1600,0,-Vertical));
        Car->PhysicsDrive(1.f/60.f);
        const FVector Solved(1250.,0.,30.);
        Car->Collision->SetPhysicsLinearVelocity(Solved);
        const auto Cabin=CRMovingFleet::IntegratedHull(Car->Kind);
        const FVector P=Car->GetActorTransform().TransformPosition(Cabin.GetLocation()+Cabin.GetScale3D()*FVector(0,.64,1.));
        Car->PhysicsHit(Car->Collision,Floor,Road,FVector(0,0,1350000),FHitResult(Floor,Road,P,FVector::UpVector));
        TestTrue(TEXT("ground normal controls rollover crush"),Vertical>1300.f?
            Car->Dents.Num()==1&&Car->DentMotion[0].Target.Z<-10.:Car->Dents.IsEmpty());
        TestTrue(TEXT("roof travel does not increase health loss or apply a second impulse"),
            Car->MaxHealth()-Car->Health<4.5f&&Car->GetVelocity().Equals(Solved,.01));
        Car->Destroy();
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
