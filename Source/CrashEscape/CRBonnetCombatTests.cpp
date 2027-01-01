#include "CRGame.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CRBonnetResponse.h"
#include "CRGameplayExperiments.h"
#include "CRImpactLoad.h"
#include "CRMovingFleetData.h"
#include "CRPanelDebris.h"
#include "CRPhaseEcho.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRBonnetCombat,"CrashEscape.Damage.BonnetCombat",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRBonnetCombat::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
    State->StartTime=-3;State->EndTime=1000;State->GameplayFeatures=CRGameplay::All;
    W->BeginPlay();State->HandleBeginPlay();
    FActorSpawnParameters S;S.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    int32 Cars=0,Released=0;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        const FString Id=FString::Printf(TEXT("COMBAT_BONNET kind=%d "),int32(Model.Kind));
        auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,3500+1000*Cars),FRotator::ZeroRotator,S);
        if(!TestNotNull(Id+TEXT("vehicle"),C))continue;
        C->Configure(Model.Kind);
        if(!TestTrue(Id+TEXT("main body"),C->HasMechanicalModel()&&C->MechanicalParts[0]&&C->MechanicalParts[0]->GetStaticMesh()))
        {C->Destroy();continue;}
        const auto Z=CRDentZones::ForVehicle(*C,*C->MechanicalParts[0]);
        const auto Lost=[&](){return Z.HasSeparateHood?C->IsPanelDetached(2):CRBonnetResponse::Lost(*C);};
        const auto Plate=[&](){return Z.HasSeparateHood?C->PanelComponent(2):
            C->FindComponentByTag<UStaticMeshComponent>(FName(TEXT("CR_LiftBonnet")));};
        auto Impact=[&](float Speed,float Strain,double Slip)
        {
            const FVector P=C->GetActorTransform().TransformPosition(Z.FrontBumper.GetCenter());
            const CRImpactLoad::FSample Load{C,FVector(-1,0,0),FVector(0,Slip,0),Speed};
            TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&Load);
            C->Damage(C->MaxHealth()*.017f,P,false,0,false,C->MaxHealth()*Strain);
            C->AdvanceDentAnimation(.51f);
        };
        auto CountDebris=[&]()
        {
            int32 N=0;
            for(TActorIterator<ACRPanelDebris> It(W);It;++It)
            {
                if(It->GetOwner()!=C||!It->PanelMesh||!It->PanelMesh->GetName().EndsWith(TEXT("_Bonnet")))continue;
                ++N;
                TestTrue(Id+TEXT("real physical lid released"),It->Mesh->IsSimulatingPhysics());
                if(!Z.HasSeparateHood)
                {
                    auto* Skin=It->FindComponentByTag<UStaticMeshComponent>(FName(TEXT("CR_FlyingBonnet")));
                    TestTrue(Id+TEXT("traced body panel retained"),Skin&&Skin->GetStaticMesh()==It->PanelMesh.Get()&&Skin->IsVisible());
                }
            }
            return N;
        };
        Impact(1100.f,.10f,.98);Impact(1250.f,.10f,-.95);
        TestTrue(Id+TEXT("repeated scrapes do not release latch"),!Lost()&&
            (Z.HasSeparateHood?C->PanelWear[2]==0:!Plate()||!Plate()->GetVisibleFlag()));
        C->RepairAtGarage();
        Impact(2110.f,.245f,.12);
        const auto Load=CRBonnetResponse::Opening(*C,Z.Hood);
        TestTrue(Id+TEXT("strong hit opens the bonnet"),!Lost()&&Plate()&&Plate()->GetVisibleFlag()&&Plate()->GetRelativeRotation().Pitch>1.);
        TestTrue(Id+TEXT("permanent sheet twist follows slip"),Load.Index>=0&&Load.Twist<0.);
        if(Load.Index>=0)
        {
            const auto& Data=C->MechanicalParts[0]->GetCustomPrimitiveData().Data;
            const int32 Slot=Load.Index*8;
            // Decode CR_ImpactGlass's gain exactly like the material does.
            TestTrue(Id+TEXT("glass propagation reaches a forceful contact"),Data.IsValidIndex(Slot+7)&&
                FMath::Fmod(FMath::FloorToFloat(Data[Slot+7]*128.f)/128.f,4.f)>1.10f&&Data[Slot+3]>50.f);
        }
        Impact(900.f,.08f,.94);
        TestFalse(Id+TEXT("a touch cannot tear a loaded hinge"),Lost());
        Impact(2110.f,.245f,.12);
        TestTrue(Id+TEXT("repeated straight compression stays hinged"),!Lost()&&CountDebris()==0);
        Impact(3060.f,.249f,Cars%2?.74:-.74);
        if(TestTrue(Id+TEXT("second oblique load tears previously folded hinges"),Lost()&&(!Plate()||!Plate()->GetVisibleFlag())))++Released;
        TestEqual(Id+TEXT("one released bonnet"),CountDebris(),1);
        Impact(3360.f,.249f,0.);
        TestEqual(Id+TEXT("no duplicate debris"),CountDebris(),1);
        C->RepairAtGarage();
        TestTrue(Id+TEXT("repair resets load, missing state and cracks"),!Lost()&&C->Dents.IsEmpty()&&C->DentMotionCount==0);
        if(!Z.HasSeparateHood)
        {
            C->Tags.AddUnique(TEXT("CR_MagnetBonnet"));
            C->Refresh();C->RefreshDents();
            TestTrue(Id+TEXT("salvaged bonnet sits on hinge at zero load"),Plate()&&Plate()->GetVisibleFlag()&&
                Plate()->GetRelativeRotation().IsNearlyZero(.01));
            C->Tags.Remove(TEXT("CR_MagnetBonnet"));C->Refresh();
        }
        Impact(3420.f,.249f,0.);
        TestTrue(Id+TEXT("single severe straight impact bends without release"),!Lost()&&CountDebris()==1);
        Impact(3400.f,.249f,0.);
        TestFalse(Id+TEXT("even a hard repeat needs a transverse load"),Lost());
        C->RepairAtGarage();
        Impact(3420.f,.249f,.76);
        TestTrue(Id+TEXT("fresh hinges survive a severe oblique first hit"),!Lost()&&CountDebris()==1);
        ++Cars;
        C->Destroy();
    }
    TestEqual(TEXT("All production contours"),Cars,19);
    TestEqual(TEXT("All hinge types release"),Released,19);
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    return true;
}
#endif
