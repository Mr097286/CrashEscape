#include "CRGame.h"
#include "CRPolishFX.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRContactSprayTest,"CrashEscape.Feedback.ContactSpray",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRContactSprayTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);State->EndTime=10000;
    W->SpawnActor<APlayerController>();W->BeginPlay();State->HandleBeginPlay();
    auto* FX=ACRPolishFX::Get(W);
    if(TestNotNull(TEXT("Local impact renderer exists"),FX))
    {
        auto* Sparks=FX->FXLayers[ACRPolishFX::Spark].Get();
        const int32 WarmCapacity=Sparks->GetInstanceCount();
        const auto Inspect=[Sparks](auto Visit)
        {
            int32 Visible=0;
            for(int32 I=0;I<Sparks->GetInstanceCount();++I)
            {
                FTransform T;
                if(Sparks->GetInstanceTransform(I,T,true)&&T.GetScale3D().X>0)
                {
                    Visit(T);++Visible;
                }
            }
            return Visible;
        };
        const FVector N=FVector::ForwardVector;
        ACRPolishFX::Contact(W,FVector(100,0,90),N,FVector(0,1250,0),.55f,0,1);
        FX->Tick(.1f);
        const int32 Scrape=Inspect([this](const FTransform& T)
        {
            TestTrue(TEXT("Scrape sparks follow the trailing tangent"),T.GetRotation().GetAxisX().Y<-.8);
        });
        TestTrue(TEXT("Slide produces a compact trail"),Scrape>0&&Scrape<12);
        TestEqual(TEXT("Slide emits no broken panel fragments"),FX->ContactChipCount(),0);
        FX->Tick(2.f);
        for(uint8 Material:{uint8(1),uint8(3)})
        {
            ACRPolishFX::Contact(W,FVector(300*Material,0,90),N,FVector::ZeroVector,1,Material);
            FX->Tick(.02f);
            TestEqual(TEXT("Soft contacts display dust"),FX->ParticleCount(),3);
            TestEqual(TEXT("No metal chips from wood or rubber"),FX->ContactChipCount(),0);
            TestEqual(TEXT("No lingering sparks on soft contacts"),Inspect([](const FTransform&){}),0);
            FX->Tick(2.f);
        }
        for(int32 I=0;I<ACRPolishFX::Budget;++I)ACRPolishFX::Trail(W,FVector(150,0,90),FVector::ZeroVector,ACRPolishFX::Smoke);
        ACRPolishFX::Contact(W,FVector(600,0,90),N,FVector::ZeroVector,1.5f,0);
        FX->Tick(.25f);
        bool Left=false,Right=false;
        const int32 Crush=Inspect([&](const FTransform& T)
        {
            if(T.GetScale3D().X>.35)
            {
                Left|=T.GetTranslation().Y<0;
                Right|=T.GetTranslation().Y>0;
            }
        });
        TestTrue(TEXT("Heavy strike remains visible through a saturated pool"),Crush>Scrape&&Left&&Right);
        TestEqual(TEXT("First full strike fits the warmed spark layer"),Sparks->GetInstanceCount(),WarmCapacity);
        TestEqual(TEXT("Nearby impact reuses the existing pool"),FX->ParticleCount(),ACRPolishFX::Budget);
        TestTrue(TEXT("Hard impact leaves distinct fragments"),FX->ContactChipCount()>0);
        FX->Tick(4.f);
        TestFalse(TEXT("Renderer sleeps after the debris disappears"),FX->IsActorTickEnabled());
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    return true;
}
#endif
