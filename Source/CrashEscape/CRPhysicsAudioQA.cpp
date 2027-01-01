#include "CRPhysicsAudio.h"
#include "CRGame.h"
#include "CRDentZones.h"
#include "CRContactFoley.h"
#include "CRTrackProp.h"
#include "CRDestructibleProp.h"
#include "CRGameplayExperiments.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Camera/CameraActor.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/App.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Sound/SoundSubmix.h"

void CRPhysicsAudioQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRPhysicsAudioQA")))return;
    // Offscreen QA has no foreground window. Keep only this test process audible.
    FApp::SetUnfocusedVolumeMultiplier(1.f);FApp::SetVolumeMultiplier(1.f);
    auto* W=PC->GetWorld();const float Now=W->GetTimeSeconds();
    static int Stage=0,Index=0;static float At=0;static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACRTrackProp> Prop;static TWeakObjectPtr<ACRDestructibleProp> Breakable;
    static TWeakObjectPtr<UAudioComponent> Loop;
    const FVector Point(0,0,8000);
    static const bool Contacts=FParse::Param(FCommandLine::Get(),TEXT("CRContactDemo"));
    if(Stage==0&&Now>6)
    {
        if(auto* GM=W->GetAuthGameMode())GM->SetActorTickEnabled(false);
        for(TActorIterator<AActor> It(W);It;++It)
        {
            if(*It!=PC)It->SetActorTickEnabled(false);
            TArray<UAudioComponent*> Components;It->GetComponents(Components);for(auto* A:Components)A->Stop();
        }
        auto* Camera=W->SpawnActor<ACameraActor>(Point+FVector(-150,0,110),FRotator(-15,0,0));PC->SetViewTarget(Camera);PC->SetAudioListenerOverride(Camera->GetRootComponent(),FVector::ZeroVector,FRotator::ZeroRotator);
        auto* State=W->GetGameState<ACRGameState>();State->bLobby=State->bOver=false;State->EndTime=Now+300;
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Car=W->SpawnActor<ACRVehicle>(Point,FRotator::ZeroRotator,P);Car->SetActorTickEnabled(false);Car->Collision->SetSimulatePhysics(false);Car->SetActorEnableCollision(false);Car->FindComponentByClass<UCRSurfaceAudio>()->SetComponentTickEnabled(false);
        Prop=W->SpawnActor<ACRTrackProp>(Point,FRotator::ZeroRotator,P);Breakable=W->SpawnActor<ACRDestructibleProp>(Point,FRotator::ZeroRotator,P);
        auto* A=NewObject<UAudioComponent>(Car.Get());A->bAutoActivate=false;A->RegisterComponent();A->SetWorldLocation(Point);W->GetSubsystem<UCRPhysicsAudio>()->Configure(A);Loop=A;
        if(Contacts)
        {
            State->GameplayFeatures|=CRGameplay::ImpactCues;
            Car->Configure(ECRVehicleKind::Kometa);
            Car->Collision->SetSimulatePhysics(false);
            Car->SetActorEnableCollision(false);
            Car->SetActorTickEnabled(false);
            Car->FindComponentByClass<UCRSurfaceAudio>()->SetComponentTickEnabled(false);
        }
        UAudioMixerBlueprintLibrary::StartRecordingOutput(W,Contacts?38:28);At=Now;Stage=1;
    }
    if(Stage==1&&Now-At>(Index==20?.49f:Index==21?.32f:Index==22?.27f:1.2f))
    {
        switch(Index)
        {
        case 0:Car->ImpactFeedback(Point,.22f,0);break;
        case 1:Car->ImpactFeedback(Point,1.f,0);break;
        case 2:Car->ImpactFeedback(Point,.8f,1);break;
        case 3:Car->ImpactFeedback(Point,.8f,2);break;
        case 4:Car->ImpactFeedback(Point,.8f,3);break;
        case 5:Breakable->Kind=ECRPropKind::Fence;Breakable->BreakCue(Point,3);break;
        case 6:Breakable->Kind=ECRPropKind::Concrete;Breakable->BreakCue(Point,3);break;
        case 7:Prop->bRubber=false;Prop->ContactCue(.18f,FVector::UpVector);break;
        case 8:Car->ScrapeFeedback(Point,.8f,0);break;
        case 9:UCRPhysicsAudio::Cue(W,Point,TEXT("Splash"),.8f);break;
        case 10:case 11:case 12:
        {
            const auto Zones=CRDentZones::ForVehicle(*Car.Get(),*Car->MechanicalParts[0]);
            const auto& Box=Index==11?Zones.Hood:Zones.FrontBumper;
            const FVector Offset=Index==11?FVector(-.45,0.,.65):FVector(.55,.70,.25);
            Car->ImpactFeedback(Car->GetActorTransform().TransformPosition(Box.GetCenter()+Box.GetExtent()*Offset),
                Index==10?.48f:Index==11?.65f:1.04f,Index==12?0xc0:0x80);
            break;
        }
        case 13:UCRPhysicsAudio::Cue(W,Point,TEXT("Plastic"),.8f,.65f);break;
        case 14:Car->PanelTearFeedback(Point);break;
        case 15:UCRPhysicsAudio::Cue(W,Point,TEXT("MetalHeavy"),.82f,.89f);break;
        case 16:UCRPhysicsAudio::Cue(W,Point,TEXT("Grind"),.91f,.36f);break;
        case 17:case 18:
            UCRPhysicsAudio::Cue(W,Point,CRContactFoley::LandingBank(Index==17?CRSurface::Asphalt:CRSurface::Dirt),.894f,.90f);
            break;
        case 19:case 20:case 21:
            Prop->bRubber=true;Prop->ContactCue(Index==19?.178f:Index==20?.09f:.046f,FVector::UpVector);
            break;
        case 22:UCRPhysicsAudio::Cue(W,Point,TEXT("RollTire"),.61f,.32f);break;
        }
        UE_LOG(LogTemp,Display,TEXT("CR_AUDIO_QA_EVENT %d cues=%d"),Index,W->GetSubsystem<UCRPhysicsAudio>()->Played);
        ++Index;At=Now;if(Index==(Contacts?23:10)){Stage=Contacts?4:2;Index=0;}
    }
    if(Stage==2&&Now-At>.4f)
    {
        const TCHAR* Names[]={TEXT("Road"),TEXT("Dirt"),TEXT("Grass"),TEXT("Mud"),TEXT("Skid")};
        Loop->Stop();Loop->SetSound(W->GetSubsystem<UCRPhysicsAudio>()->Wave(FName(*FString::Printf(TEXT("SW_Phys_%sLoop"),Names[Index]))));Loop->SetVolumeMultiplier(.24f);Loop->Play();
        UE_LOG(LogTemp,Display,TEXT("CR_AUDIO_QA_LOOP %s"),Names[Index]);At=Now;Stage=3;
    }
    if(Stage==3&&Now-At>2.f){Loop->FadeOut(.12f,0);++Index;At=Now;Stage=Index<5?2:4;}
    if(Stage==4&&Now-At>(Contacts?1.1f:.5f))
    {
        const int Count=W->GetSubsystem<UCRPhysicsAudio>()->Played;
        FString Output=FPaths::ProjectDir()/TEXT("QA/PhysicsAudio-and-Drag-2026-10-09/");
        FParse::Value(FCommandLine::Get(),TEXT("CRAudioProofFolder="),Output);
        UAudioMixerBlueprintLibrary::StopRecordingOutput(W,EAudioRecordingExportType::WavFile,TEXT("physics-interactions-engine"),FPaths::ConvertRelativePathToFull(Output));
        UE_LOG(LogTemp,Display,TEXT("CR_AUDIO_QA_RECORDED cues=%d"),Count);check(Count>=(Contacts?23:10));Stage=5;At=Now;
    }
    if(Stage==5&&Now-At>2){UE_LOG(LogTemp,Display,TEXT("CR_AUDIO_QA_OK"));FPlatformMisc::RequestExitWithStatus(false,0);Stage=6;}
    if(Now>50){UE_LOG(LogTemp,Error,TEXT("CR_AUDIO_QA_TIMEOUT stage=%d"),Stage);FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}