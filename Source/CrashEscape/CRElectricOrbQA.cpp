#include "CRGame.h"
#include "CRPickups.h"
#include "CRAbilityIconGeometry.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "Components/LightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/DirectionalLight.h"
#include "EngineUtils.h"
#include "ShaderCompiler.h"
#include "Materials/Material.h"
#include "MaterialShared.h"
#include "SceneInterface.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "Misc/App.h"

void CRElectricOrbVisuals(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRElectricOrbVisuals")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    static int Stage=0;static float At=0;static TWeakObjectPtr<ACameraActor> View;static TWeakObjectPtr<ACRVehicle> Car;
    static TArray<TWeakObjectPtr<ACRPowerup>> Orbs;static TArray<TPair<TWeakObjectPtr<ADirectionalLight>,float>> Sun;
    const float Now=W->GetTimeSeconds();
    if(Stage>0&&Stage<8)if(auto* S=W->GetGameState<ACRGameState>())S->Monkeys=1;
    const bool Film=FParse::Param(FCommandLine::Get(),TEXT("CRElectricOrbFilm"));
    const bool Rhino=FParse::Param(FCommandLine::Get(),TEXT("CRRamLogoReview"));
    const bool Before=FParse::Param(FCommandLine::Get(),TEXT("CRRamLogoBefore"));
    static int32 FilmFrame=0;
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),Name),true,false);};
    auto Close=[&](){const FVector P=Orbs[0]->GetActorLocation(),O(0,-440,120);View->SetActorLocationAndRotation(P+O,(-O).Rotation());View->GetCameraComponent()->SetFieldOfView(48);};
    if(Stage==0&&Now>7)
    {
        for(TActorIterator<ACRPowerup> It(W);It;++It){It->SetActorHiddenInGame(true);if(Rhino)It->ReadyAt=FLT_MAX;}
        if(auto* S=W->GetGameState<ACRGameState>())S->Monkeys=1;
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        if(D->Vehicle)D->ExitVehicle(false);
        Car=W->SpawnActor<ACRVehicle>(FVector(-3300,-800,100),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Rocket);Car->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,-260,80));check(D->Enter(Car.Get()));D->HeldAbility=Rhino?ECRPickupKind::Ram:ECRPickupKind::Shield;
        for(int32 I=0;I<14;++I)
        {
            const FVector Position(-2300+(I%7)*155,-450+(I/7)*220,180+(I/7)*155);
            auto* Orb=W->SpawnActor<ACRPowerup>(Position,FRotator::ZeroRotator,P);Orb->Kind=Rhino&&I==0?ECRPickupKind::Ram:ECRPickupKind(I==0?2:I==1?1:I+1);Orb->RefreshPickup();Orbs.Add(Orb);
            check(Orb->Visual->GetMaterial(0)&&Orb->Visual->GetMaterial(0)->GetName()==(Orb->Kind==ECRPickupKind::Ram?TEXT("M_RamConceptSphere"):Orb->Kind==ECRPickupKind::Magnet?TEXT("M_MagnetPickup"):TEXT("M_PickupBurgundy")));
            check(Orb->Visual->GetCollisionEnabled()==ECollisionEnabled::NoCollision);
            TArray<FVector> V;TArray<int32> T;TArray<FVector2D> UV;CRAbilityIcons::Build(Orb->Kind,V,T,&UV);check(V.Num()>0&&T.Num()>0&&T.Num()%3==0&&UV.Num()==V.Num());
            for(auto Tex:UV)check(FMath::IsFinite(Tex.X)&&Tex.Y>=0&&Tex.Y<=1);
            for(int32 J=0;J<T.Num();J+=3){check(V.IsValidIndex(T[J])&&V.IsValidIndex(T[J+1])&&V.IsValidIndex(T[J+2]));check(FVector::CrossProduct(V[T[J+1]]-V[T[J]],V[T[J+2]]-V[T[J]]).SizeSquared()>KINDA_SMALL_NUMBER);}
            Orb->SetActorHiddenInGame(I>0);
        }
        View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetConstraintAspectRatio(false);Close();PC->SetViewTarget(View.Get());
        if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
        Stage=1;At=Now;
    }
    if(Stage==1&&Now-At>1)
    {
        // A newly spawned component submits its material resource on the first rendered frame.
        if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
        auto* Resource=Orbs[0]->Visual->GetMaterial(0)->GetMaterialResource(W->Scene->GetShaderPlatform());
        UE_LOG(LogTemp,Display,TEXT("CR_ELECTRIC_SHADER resource=%d map=%d complete=%d"),Resource!=nullptr,Resource&&Resource->GetGameThreadShaderMap(),Resource&&Resource->IsGameThreadShaderMapComplete());
        check(Resource&&Resource->GetGameThreadShaderMap()&&Resource->GetGameThreadShaderMap()->IsValidForRendering());
        auto* Glyph=Orbs[0]->Icon->GetMaterial(0)->GetMaterialResource(W->Scene->GetShaderPlatform());check(Glyph&&Glyph->GetGameThreadShaderMap()&&Glyph->GetGameThreadShaderMap()->IsValidForRendering());
#if WITH_EDITOR
        check(Resource->GetCompileErrors().IsEmpty());
#endif
        if(Film){FApp::SetFixedDeltaTime(1.0/30.0);FApp::SetUseFixedTimeStep(true);}
        Shot(Rhino?(Before?TEXT("ram-logo-before.png"):TEXT("ram-logo-corrected.png")):TEXT("electric-11-sun.png"));Stage=Film?10:2;At=Now;return;
    }
    if(Stage==10)
    {
        Shot(*FString::Printf(TEXT("ElectricFilm/frame-%04d.png"),FilmFrame++));
        if(FilmFrame>=120){Stage=2;At=Now;}
    }
    if(Stage==2&&Now-At>.9f)
    {
        if(Rhino)
        {
            const FVector P=Orbs[0]->GetActorLocation(),O(0,-1100,320);
            View->SetActorLocationAndRotation(P+O,(-O).Rotation());
            Stage=30;At=Now;return;
        }
        Shot(TEXT("electric-11-motion.png"));Stage=3;At=Now;
    }
    if(Stage==3&&Now-At>.3f)
    {
        for(TActorIterator<ADirectionalLight> It(W);It;++It){Sun.Add({*It,It->GetLightComponent()->Intensity});It->GetLightComponent()->SetIntensity(0);}
        Stage=4;At=Now;
    }
    if(Stage==4&&Now-At>1){Shot(TEXT("electric-11-shade.png"));Stage=5;At=Now;}
    if(Stage==5&&Now-At>.3f)
    {
        for(auto& Light:Sun)if(Light.Key.IsValid())Light.Key->GetLightComponent()->SetIntensity(Light.Value);
        for(auto O:Orbs)O->SetActorHiddenInGame(false);
        const FVector Focus(-1840,-340,240),Offset(0,-1550,550);View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());View->GetCameraComponent()->SetFieldOfView(54);Stage=6;At=Now;
    }
    if(Stage==6&&Now-At>1){Shot(TEXT("electric-11-all-abilities.png"));Stage=7;At=Now;}
    if(Stage==7&&Now-At>.3f)
    {
        D->HeldAbility=ECRPickupKind::None;Orbs[0]->SetActorLocation(Car->GetActorLocation()+FVector(80,0,100));
        check(Orbs[0]->Collect(D));check(D->HeldAbility==ECRPickupKind::Shield);check(!Orbs[0]->Available());
        UE_LOG(LogTemp,Display,TEXT("CR_ELECTRIC_ORBS_VISUALS_OK style=11 icons=14 collection=1 sun_and_shade=1 animated_material=1"));
        if(FParse::Param(FCommandLine::Get(),TEXT("CRRibbonsFinish")))
        {
            Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();const FVector Focus=Car->GetActorLocation()+FVector(0,0,65),Offset(650,-900,420);
            View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());View->GetCameraComponent()->SetFieldOfView(45);Stage=20;At=Now;
        }
        else{FPlatformMisc::RequestExitWithStatus(false,0);Stage=8;}
    }
    if(Stage==20&&Now-At>1){Shot(TEXT("ribbons-trap-clean.png"));Stage=21;At=Now;}
    if(Stage==21&&Now-At>.3f)
    {
        const FVector Focus=Car->GetActorLocation()+FVector(0,0,55),Offset(500,-650,900);View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());Stage=22;At=Now;
    }
    if(Stage==22&&Now-At>.6f){Shot(TEXT("ribbons-trap-roof.png"));Stage=23;At=Now;}
    if(Stage==23&&Now-At>.3f)
    {
        const FVector Focus(0,0,0),Offset(17000,-24000,23000);View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());View->GetCameraComponent()->SetFieldOfView(57);Stage=24;At=Now;
    }
    if(Stage==24&&Now-At>.8f){Shot(TEXT("ribbons-lighting-soft.png"));Stage=25;At=Now;}
    if(Stage==25&&Now-At>.3f){for(auto& L:Sun)if(L.Key.IsValid())L.Key->GetLightComponent()->SetIntensity(4.5f);Stage=26;At=Now;}
    if(Stage==26&&Now-At>.8f){Shot(TEXT("ribbons-lighting-before.png"));Stage=27;At=Now;}
    if(Stage==27&&Now-At>.3f){UE_LOG(LogTemp,Display,TEXT("CR_RIBBONS_VISUALS_OK glyphs=14 uv=1 shaders=1 trap=1 lighting=1"));FPlatformMisc::RequestExitWithStatus(false,0);Stage=28;}
    if(Stage==30&&Now-At>.8f){Shot(TEXT("ram-concept-game-distance.png"));Stage=31;At=Now;}
    if(Stage==31&&Now-At>.4f)
    {
        const FVector P=Orbs[0]->GetActorLocation(),O(380,-270,160);
        View->SetActorLocationAndRotation(P+O,(-O).Rotation());Stage=32;At=Now;
    }
    if(Stage==32&&Now-At>.8f){Shot(TEXT("ram-concept-side.png"));Stage=33;At=Now;}
    if(Stage==33&&Now-At>.4f)
    {
        check(!Orbs[0]->Icon->IsVisible());
        check(D->HeldAbility==ECRPickupKind::Ram);
        UE_LOG(LogTemp,Display,TEXT("CR_RAM_LOGO_REVIEW_OK original_concept_texture=1 distance=1 side_view=1 hud=1"));
        FPlatformMisc::RequestExitWithStatus(false,0);Stage=34;
    }
    if(Now>65){UE_LOG(LogTemp,Error,TEXT("CR_ELECTRIC_ORBS_VISUALS_FAILED stage=%d"),Stage);FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
