#include "CRPolishFX.h"
#include "CRGame.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#include "HAL/PlatformTime.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPolishSafety,"CrashEscape.FX.PolishSafety",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPolishSafety::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_FX_Safety")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;auto* PC=W->SpawnActor<APlayerController>();W->BeginPlay();S->HandleBeginPlay();
    TestNotNull(TEXT("Test camera exists"),PC);auto* FX=ACRPolishFX::Get(W);TestNotNull(TEXT("Local cosmetic renderer"),FX);
    if(FX)
    {
        for(int32 i=0;i<1200;++i)ACRPolishFX::Trail(W,FVector(100,0,30),FVector::ZeroVector,ACRPolishFX::Smoke);
        TestTrue(TEXT("Emission actually occurred"),FX->ParticleCount()>0);TestTrue(TEXT("Stress emission is bounded"),FX->ParticleCount()<=ACRPolishFX::Budget);TestFalse(TEXT("Cosmetic renderer does not replicate"),FX->GetIsReplicated());
        for(auto C:FX->FXLayers){TestEqual(TEXT("No invisible particle collisions"),C->GetCollisionEnabled(),ECollisionEnabled::NoCollision);TestFalse(TEXT("No navigation obstruction"),C->CanEverAffectNavigation());TestNotNull(TEXT("Cookable material exists"),C->GetMaterial(0));}
        for(int32 i=0;i<210;++i){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}
        TestEqual(TEXT("All expired particles released"),FX->ParticleCount(),0);
        TestFalse(TEXT("Empty renderer sleeps"),FX->IsActorTickEnabled());
        for(auto C:FX->FXLayers)for(int I=0;I<C->GetInstanceCount();++I){FTransform T;C->GetInstanceTransform(I,T);TestTrue(TEXT("Expired pooled instances are hidden"),T.GetScale3D().IsNearlyZero());}
        auto* Ground=W->SpawnActor<AActor>();
        auto* Surface=NewObject<UBoxComponent>(Ground);
        Ground->SetRootComponent(Surface);
        Surface->SetBoxExtent(FVector(500,500,25));
        Surface->SetCollisionProfileName(TEXT("BlockAll"));
        Surface->SetWorldLocation(FVector(0,0,-25));
        Surface->RegisterComponent();
        for(int I=0;I<400;++I)FX->Mark(FVector(100,0,0),FVector(130,0,0),FVector::UpVector,20,1,(I%2)!=0);
        TestEqual(TEXT("Asphalt and mud share a bounded mark budget"),FX->ParticleCount(),240);TestTrue(TEXT("New marks wake renderer"),FX->IsActorTickEnabled());
        FX->Tick(.02f);FX->Tick(19.f);TestEqual(TEXT("All long-lived marks expire"),FX->ParticleCount(),0);TestFalse(TEXT("Mark expiry sleeps renderer"),FX->IsActorTickEnabled());
        ACRPolishFX::Trail(W,FVector(100,0,30),FVector::ZeroVector,ACRPolishFX::Smoke);FX->Tick(.02f);
        FTransform Reused;FX->FXLayers[ACRPolishFX::Smoke]->GetInstanceTransform(0,Reused);TestTrue(TEXT("Reused instance is visible after waking"),Reused.GetScale3D().SizeSquared()>0);
        auto* Source=W->SpawnActor<AActor>();auto* Target=W->SpawnActor<AActor>();FX->Tick(4);
        ACRPolishFX::Magnet(W,Source,Target);TestTrue(TEXT("Magnet arc wakes an empty renderer"),FX->IsActorTickEnabled());FX->Tick(.02f);FX->Tick(1);
        TestFalse(TEXT("Finished arc sleeps renderer"),FX->IsActorTickEnabled());
        TestTrue(TEXT("Repeated lookup returns this world's renderer"),ACRPolishFX::Get(W)==FX);
        ACRPolishFX::Burst(W,FVector(100,0,30),ACRPolishFX::VehicleExplosion);FX->Tick(.4f);
        FTransform Flash;FX->FXLayers[ACRPolishFX::Fire]->GetInstanceTransform(0,Flash);
        TestTrue(TEXT("First flash is drawn even when the preceding frame hitched"),Flash.GetScale3D().SizeSquared()>0);
        TestTrue(TEXT("Fuel flash illuminates the nearby car and ground"),FX->BlastLight->Intensity>10000);
        TestTrue(TEXT("Wide flash reaches past the body"),Flash.GetScale3D().X>4.);
        for(int I=0;I<12;++I)FX->Tick(.05f);
        TestTrue(TEXT("Delayed plumes and second roll overlap"),FX->FXLayers[ACRPolishFX::MeteorFire]->GetInstanceCount()>=15&&
            FX->FXLayers[ACRPolishFX::MeteorSmoke]->GetInstanceCount()>=10);
        FX->Tick(5);TestEqual(TEXT("Vehicle explosion cleans up its cosmetic particles"),FX->ParticleCount(),0);
        TestEqual(TEXT("Explosion light switches off after the flash"),FX->BlastLight->Intensity,0.f);
        ACRPolishFX::Burst(W,FVector(100,0,30),ACRPolishFX::RocketBurst);
        FX->Tick(.03f);
        TestTrue(TEXT("Rocket ability gets its own short radial fan"),FX->ParticleCount()>=43&&FX->ParticleCount()<=56);
        FX->Tick(5);TestEqual(TEXT("Rocket smoke clears"),FX->ParticleCount(),0);
        ACRPolishFX::Burst(W,FVector(100,0,78),ACRPolishFX::FuelBurst);
        TestEqual(TEXT("Fuel column, skirt and smoke stay bounded"),FX->ParticleCount(),53);
        FX->Tick(.01f);FX->Tick(1.7f);
        TestTrue(TEXT("Delayed fuel flames persist past the first shock"),FX->ParticleCount()>12);
        FX->Tick(5);TestEqual(TEXT("Fuel clears before respawn"),FX->ParticleCount(),0);
        for(int I=0;I<ACRPolishFX::Budget;++I)ACRPolishFX::Trail(W,FVector(100,0,30),FVector::ZeroVector,ACRPolishFX::Smoke);
        const double StressBegin=FPlatformTime::Seconds();
        for(int I=0;I<20;++I)ACRPolishFX::Burst(W,FVector(100+I*10,0,30),ACRPolishFX::VehicleExplosion);
        AddInfo(FString::Printf(TEXT("TOON_FX_20_BLASTS_MS %.3f"),(FPlatformTime::Seconds()-StressBegin)*1000.));
        TestTrue(TEXT("Twenty concurrent blasts stay inside the fixed particle budget"),FX->ParticleCount()<=ACRPolishFX::Budget);
        FX->Tick(.02f);FX->FXLayers[ACRPolishFX::Fire]->GetInstanceTransform(0,Flash);
        TestTrue(TEXT("A new crash still has a visible fire flash when old smoke filled the pool"),Flash.GetScale3D().SizeSquared()>0);
        FX->Tick(5);TestEqual(TEXT("Stress bursts release all particles"),FX->ParticleCount(),0);
        ACRPolishFX::Trail(W,FVector(100,0,30),FVector::ZeroVector,ACRPolishFX::Electric,.8f);
        TestEqual(TEXT("Disabled engine emits an actual five-segment electrical arc"),FX->ParticleCount(),5);
        FX->Tick(.02f);TestTrue(TEXT("Electrical arc renders on its own layer"),FX->FXLayers[ACRPolishFX::Electric]->GetInstanceCount()>=5);
        FX->Tick(.3f);TestEqual(TEXT("Electrical arc expires without leaving permanent geometry"),FX->ParticleCount(),0);
        FX->Destroy();auto* Replacement=ACRPolishFX::Get(W);TestTrue(TEXT("Destroyed cached renderer is replaced"),Replacement&&Replacement!=FX);
        auto* Other=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_FX_SecondWorld")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(Other);Other->InitializeActorsForPlay(FURL());
        auto* OtherFX=ACRPolishFX::Get(Other);TestTrue(TEXT("Cache isolates simultaneous worlds"),OtherFX&&OtherFX!=Replacement&&OtherFX->GetWorld()==Other);
        GEngine->DestroyWorldContext(Other);Other->DestroyWorld(false);TestTrue(TEXT("Destroying another world leaves first renderer intact"),ACRPolishFX::Get(W)==Replacement);
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
