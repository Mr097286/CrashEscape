#include "CRGameplayExperiments.h"
#include "CRPhaseEcho.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRBayLinerTest,"CrashEscape.Damage.DetachedBay",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRBayLinerTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
    State->StartTime=-3;State->EndTime=1000;State->GameplayFeatures=CRGameplay::All;
    W->BeginPlay();State->HandleBeginPlay();
    FActorSpawnParameters S;S.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const auto Crosses=[](const FProcMeshSection& Part,FVector A,FVector B)
    {
        const auto& V=Part.ProcVertexBuffer;
        const auto& I=Part.ProcIndexBuffer;
        for(int32 J=0;J+2<I.Num();J+=3)
        {
            FVector P,N;
            if(FMath::SegmentTriangleIntersection(A,B,V[I[J]].Position,V[I[J+1]].Position,V[I[J+2]].Position,P,N))return true;
        }
        return false;
    };
    int32 Covered=0,Probes=0,Triangles=0;
    for(const auto& Cut:CRBonnetCuts::Fleet)
    {
        const auto Id=FString::Printf(TEXT("bay kind=%d "),Cut.Kind);
        auto* Car=W->SpawnActor<ACRVehicle>(FVector(105,0,3200+700*Covered),FRotator(0,51,0),S);
        if(!TestNotNull(Id+TEXT("chassis"),Car))continue;
        Car->Configure(ECRVehicleKind(Cut.Kind));
        if(Cut.IsTrim()){Car->PanelWear.Init(0,11);Car->PanelWear[2]=100;}
        else Car->DetachedModules|=CRBonnetResponse::CutDetached;
        Car->RefreshFleetPanels(true);Car->RefreshDents();
        CRVehicleUnderbody::RefreshCritical(*Car);
        auto* Bay=Car->FindComponentByTag<UProceduralMeshComponent>(FName(TEXT("CR_EngineCompartment")));
        constexpr int32 Index=CRVehicleUnderbody::FEngineKit::Count;
        const auto* Liner=Bay?Bay->GetProcMeshSection(Index):nullptr;
        if(!TestTrue(Id+TEXT("stolen lid leaves a visible opaque basin even without dents"),Bay&&Bay->IsVisible()
            &&!Bay->bHiddenInGame&&Liner&&Liner->bSectionVisible&&!Liner->bEnableCollision
            &&Bay->GetMaterial(Index)&&Bay->GetMaterial(Index)->GetBlendMode()==BLEND_Opaque))
        {Car->Destroy();continue;}
        int32 Faces=0;
        for(int32 I=0;I<Bay->GetNumSections();++I)if(const auto* M=Bay->GetProcMeshSection(I))Faces+=M->ProcIndexBuffer.Num()/3;
        Triangles=FMath::Max(Triangles,Faces);
        TestTrue(Id+TEXT("complete compartment stays within the mobile triangle budget"),Faces>0&&Faces<1300);
        const double Z=Liner->SectionLocalBox.Min.Z+3.;
        for(double T:{.21,.47,.73})
        {
            const double X=FMath::Lerp(Cut.Rear,Cut.Front,T);
            const double Half=FMath::Lerp(Cut.RearWidth,Cut.FrontWidth,T);
            for(double Side:{-1.,1.})
            {
                const double Y=Side*Half*.64;
                TestTrue(Id+TEXT("floor closes outboard sightlines"),
                    Crosses(*Liner,{X,Y,Z+150.},{X,Y,Z-120.}));
                TestTrue(Id+TEXT("side return is opaque"),
                    Crosses(*Liner,{X,Side*3.,Z},{X,Side*185.,Z}));
                TestTrue(Id+TEXT("nose has a backing"),
                    Crosses(*Liner,{X,Side*Half*.22,Z},{Cut.Front+55.,Side*Half*.22,Z}));
                Probes+=3;
            }
        }
        TestFalse(Id+TEXT("no plate over the engine"),Crosses(*Liner,
            {FMath::Lerp(Cut.Rear,Cut.Front,.43),2.,Z+185.},{FMath::Lerp(Cut.Rear,Cut.Front,.43),2.,Z+8.}));
        Car->PhaseEcho->bPhased=true;Car->PhaseEcho->OnPhaseChanged();
        TestTrue(Id+TEXT("phase conceals opaque surfaces"),!Bay->IsVisible()||Bay->bHiddenInGame);
        Car->PhaseEcho->bPhased=false;Car->PhaseEcho->OnPhaseChanged();Car->RefreshDents();
        TestTrue(Id+TEXT("exiting phase restores missing hood basin"),Bay->IsVisible()&&!Bay->bHiddenInGame);
        Car->RepairAtGarage();
        TestFalse(Id+TEXT("closed hood has no liner on display"),Bay->IsVisible());
        Car->Destroy();++Covered;
    }
    TestEqual(TEXT("All bonnet contours"),Covered,19);
    AddInfo(FString::Printf(TEXT("BAY_SEAL cars=%d clear_checks=%d max_triangles=%d"),Covered,Probes,Triangles));
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
