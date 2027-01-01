#include "CRPhysicsAudio.h"
#include "CRDentZones.h"
#include "CRGame.h"
#include "CRGameplayExperiments.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#include "Sound/SoundWave.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CRContactFoley.h"
#include "CRDrivingSurface.h"
#include "CREngineDSP.h"
#include "CRMovingFleetData.h"
#include "Components/BoxComponent.h"
#include "Misc/SecureHash.h"
#include <initializer_list>

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRTyreFoleyTest,"CrashEscape.Audio.Physics.BrakeAndSkid",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRTyreFoleyTest::RunTest(const FString&)
{
    for(int32 Hz:{15,25,60,120})
    {
        const float Dt=1.f/Hz;
        FCRTyreFoley T;
        for(int32 I=0;I<Hz;++I)T.Advance(Dt,2350,190,.18f,-.2f,4,false,true);
        TestTrue(TEXT("Light braking loads the road without a squeal"),T.Brake>0.f&&T.Brake<.1f&&T.Skid==0.f);
        for(int32 I=0;I<Hz;++I)T.Advance(Dt,2100,0,.08f,-1,3,false,true);
        TestTrue(TEXT("Straight braking with grip stays below the skid threshold"),T.Brake>.99f&&T.Skid==0.f);
        T.Advance(Dt,1750,700,.95f,0,3,false,true);
        TestEqual(TEXT("One bad contact cannot trigger a screech"),T.Skid,0.f);
        for(int32 I=0;I<Hz/4;++I)T.Advance(Dt,1600,-720,.93f,0,3,true,true);
        TestTrue(TEXT("A real slide opens the tyre voice"),T.Skid>.90f);
        for(int32 I=0;I<2*Hz;++I)T.Advance(Dt,1600,-720,.93f,0,3,true,true);
        TestTrue(TEXT("A prolonged slide quietens"),T.Skid>.35f&&T.Skid<.45f);
        T.Advance(Dt,1600,-720,.93f,0,3,true,false);
        TestTrue(TEXT("Air, grass and mud discard asphalt history"),T.Brake==0.f&&T.Skid==0.f&&T.SlideTime==0.f);
        for(int32 I=0;I<Hz;++I)T.Advance(Dt,-1200,0,.05f,-1,-1,false,true);
        TestTrue(TEXT("Reverse throttle is not braking"),T.Brake==0.f&&T.Skid==0.f);
        for(int32 I=0;I<Hz;++I)T.Advance(Dt,-1200,0,.05f,1,-1,false,true);
        TestTrue(TEXT("Reverse service brake works without a skid"),T.Brake>.99f&&T.Skid==0.f);
        for(int32 I=0;I<Hz;++I)T.Advance(Dt,50,0,1,0,0,true,true);
        TestTrue(TEXT("A locked wheel at parking speed is quiet"),T.Brake<.001f&&T.Skid==0.f);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRMotorReleaseTest,"CrashEscape.Audio.Physics.ExhaustRelease",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRMotorReleaseTest::RunTest(const FString&)
{
    using namespace CREngineDSP;
    for(const auto& P:Profiles)
    {
        FVoice Motor;
        Motor.Init(P,19);
        int16 Scratch[480];
        auto Step=[&](int32 Blocks,float RPM,float Gas,bool Shift=false)
        {
            const auto Packet=Demand(RPM,Gas,Shift,false);
            for(int32 I=0;I<Blocks;++I)Motor.Render(Scratch,UE_ARRAY_COUNT(Scratch),Packet);
        };
        const FString Id=FString::Printf(TEXT("kind %d "),P.Kind);
        Step(30,850,1);
        Step(10,850,0);
        TestEqual(Id+TEXT("idle blip produces no overrun"),Motor.Release,0.f);
        Step(50,5300,1);
        Step(10,3800,1,true);
        TestTrue(Id+TEXT("gear change cuts torque without venting"),Motor.Release==0.f&&Motor.Clutch<.7f);
        Step(45,5300,1);
        Step(1,5100,0);
        const float Rise=Motor.Release;
        Step(6,4900,0);
        const float Crest=Motor.Release;
        TestTrue(Id+TEXT("throttle lift has a rounded onset"),Rise>.1f&&Crest>Rise&&Crest<1.f);
        Step(130,3000,0);
        TestTrue(Id+TEXT("lifting once leaves no sustained crackle"),Motor.Release<Crest*.025f);
        Step(50,5400,1);
        Step(6,5000,0);
        Step(12,5200,1);
        TestTrue(Id+TEXT("back on throttle clears the stored charge"),Motor.Release<.04f);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPhysicsAudioBank,"CrashEscape.Audio.Physics.BankAndLimits",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPhysicsAudioBank::RunTest(const FString&)
{
    UWorld* W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);W->BeginPlay();State->HandleBeginPlay();
    W->SpawnActor<APlayerController>();
    auto* Audio=W->GetSubsystem<UCRPhysicsAudio>();TArray<FSoftObjectPath> Paths;UCRPhysicsAudio::WarmPaths(Paths);
    TestEqual(TEXT("Only active sounds are included in warmup, not the reserve library"),Paths.Num(),105);
    TSet<FString> WarmNames;
    for(const auto& Path:Paths)
    {
        WarmNames.Add(Path.ToString());
        auto* Wave=Cast<USoundWave>(Path.TryLoad());
        if(TestNotNull(*Path.ToString(),Wave))
        {TestTrue(TEXT("Usable short mono sound"),Wave->NumChannels==1&&Wave->Duration>.08f&&Wave->Duration<6.f);TestEqual(TEXT("Only rolling/skid textures loop"),bool(Wave->bLooping),Path.ToString().Contains(TEXT("Loop")));}
    }
    TestEqual(TEXT("No duplicate warmup entries"),WarmNames.Num(),Paths.Num());
    for(const TCHAR* Bank:{TEXT("Metal"),TEXT("MetalLight"),TEXT("MetalHeavy"),TEXT("Rubber"),TEXT("Scrape"),
        TEXT("Hood"),TEXT("Bumper"),TEXT("Plastic"),TEXT("Lens"),TEXT("Tear"),TEXT("Touchdown"),
        TEXT("SoftLand"),TEXT("RollTire"),TEXT("Grind"),TEXT("Rattle")})
    {
        TSet<FName> Names;
#if WITH_EDITOR
        TSet<FString> Recordings;
#endif
        for(int32 I=0;I<3;++I)
        {
            const FString Name=FString::Printf(TEXT("SW_Contact_%s_%d"),Bank,I);
            const FString Path=FString::Printf(TEXT("/Game/Audio/FX/Physics/Bodywork/%s.%s"),*Name,*Name);
            Names.Add(FName(*Name));
            TestTrue(Name+TEXT(" preloaded from Bodywork"),WarmNames.Contains(Path));
            auto* Wave=Audio->Wave(FName(*Name));
            if(!TestNotNull(Name,Wave))continue;
            TestEqual(Name+TEXT(" resolves to its own wave"),Wave->GetPathName(),Path);
#if WITH_EDITOR
            // Asset names and compression GUIDs can differ even when the
            // variants are copies of one recording. Check the source PCM.
            TArray<uint8> Samples;
            uint32 Rate=0;
            uint16 Channels=0;
            const bool Decoded=Wave->GetImportedSoundWaveData(Samples,Rate,Channels);
            if(TestTrue(Name+TEXT(" contains mono PCM"),Decoded&&Rate>0&&Channels==1&&!Samples.IsEmpty()))
            {
                TestTrue(Name+TEXT(" is not silent"),Samples.ContainsByPredicate([](uint8 Byte){return Byte!=0;}));
                Recordings.Add(FMD5::HashBytes(Samples.GetData(),Samples.Num()));
            }
#endif
        }
#if WITH_EDITOR
        TestEqual(FString(Bank)+TEXT(" has three distinct PCM recordings"),Recordings.Num(),3);
#endif
        FName Last=NAME_None;
        for(int I=0;I<15;++I)
        {
            const FName Next=Audio->Select(FName(Bank));
            TestTrue(FString(Bank)+TEXT(" picks a loaded variation without an immediate repeat"),Names.Contains(Next)&&Next!=Last);
            Last=Next;
        }
    }
    {
        const TCHAR* CatchPath=TEXT("/Game/Audio/FX/SW_OrbCatch.SW_OrbCatch");
        TArray<FSoftObjectPath> Feedback;
        UCRPhysicsAudio::FeedbackPaths(Feedback);
        TestTrue(TEXT("Pickup sound is warmed with the event bank"),Feedback.Contains(FSoftObjectPath(CatchPath)));
        auto* Pickup=Audio->FeedbackWave(CatchPath);
        if(TestNotNull(TEXT("Pickup sound loads"),Pickup))
        {
            TestTrue(TEXT("One short mono capture, independent of the shield"),
                Pickup->Duration>.60f&&Pickup->Duration<.80f&&Pickup->NumChannels==1&&!Pickup->bLooping&&
                Pickup!=Audio->FeedbackWave(TEXT("/Game/Audio/FX/SW_Shield.SW_Shield")));
#if WITH_EDITOR
            TArray<uint8> Samples;
            uint32 Rate=0;
            uint16 Channels=0;
            if(TestTrue(TEXT("Pickup contains mono 48 kHz source PCM"),
                Pickup->GetImportedSoundWaveData(Samples,Rate,Channels)&&Channels==1&&Rate==48000&&Samples.Num()>57600))
            {
                int32 Peak=0,Onset=0,Step=0,Last=0;
                double RiseEnergy=0.,BodyEnergy=0.,TailEnergy=0.;
                for(int32 I=0;I+1<Samples.Num();I+=2)
                {
                    const int32 V=int16(uint16(Samples[I])|(uint16(Samples[I+1])<<8));
                    Peak=FMath::Max(Peak,FMath::Abs(V));
                    if(I<1920)Onset=FMath::Max(Onset,FMath::Abs(V));
                    // Equal 40 ms windows on the rise, crest and diffuse tail.
                    const int32 Frame=I/2;
                    const double Power=double(V)*V;
                    if(Frame<1920)RiseEnergy+=Power;
                    if(Frame>=4800&&Frame<6720)BodyEnergy+=Power;
                    if(Frame>=21120&&Frame<23040)TailEnergy+=Power;
                    Step=FMath::Max(Step,FMath::Abs(V-Last));
                    Last=V;
                }
                TestTrue(TEXT("Glass pickup starts softly without a sharp attack, peak below -4 dB"),
                    Onset<650&&Step<2600&&Peak>16000&&Peak<20500);
                TestTrue(TEXT("Soft rise to 100 ms and a continuing, quieter tail at 440 ms"),
                    RiseEnergy<BodyEnergy*.015&&TailEnergy>BodyEnergy*.02&&TailEnergy<BodyEnergy*.21);
            }
#endif
        }
    }
    for(const TCHAR* Event:{TEXT("Repair"),TEXT("Warning"),TEXT("Monkey")})
        TestNotNull(TEXT("A missing optional recording gets an audible fallback"),
            Audio->FeedbackWave(*FString::Printf(TEXT("/Game/Audio/FX/SW_%s.SW_%s"),Event,Event)));
    for(const TCHAR* Bank:{TEXT("FootConcrete"),TEXT("FootGrass"),TEXT("FootWood"),TEXT("FootDirt"),TEXT("WoodLight"),TEXT("WoodHeavy"),TEXT("Canister"),TEXT("BodyHit")})
    {
        FName Previous=NAME_None;
        for(int I=0;I<25;++I){FName Next=Audio->Select(Bank);TestTrue(TEXT("Recorded contact avoids immediate repetition"),Next!=Previous);TestNotNull(TEXT("Five-variant bank resolves"),Audio->Wave(Next));Previous=Next;}
    }
    Audio->Play(FVector::ZeroVector,TEXT("MetalLight"),.5f);const int Once=Audio->Played;
    TestEqual(TEXT("Nearby cue accepted"),Once,1);
    for(int I=0;I<10;++I)Audio->Play(FVector::ZeroVector,TEXT("MetalLight"),.5f);
    TestEqual(TEXT("Duplicate contact callbacks are suppressed"),Audio->Played,Once);
    Audio->Play(FVector(50000,0,0),TEXT("MetalHeavy"),1);
    Audio->Play(FVector::ZeroVector,TEXT("MetalHeavy"),0);
    TestEqual(TEXT("Distant and zero-energy contacts are silent"),Audio->Played,Once);
    auto* C=W->SpawnActor<ACRVehicle>();TestNotNull(TEXT("Every vehicle class receives the surface audio component"),C->FindComponentByClass<UCRSurfaceAudio>());
    TestNotNull(TEXT("Vehicle receives the real tyre screech"),C->TyreAudio->Sound.Get());
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFootstepRules,"CrashEscape.Audio.Physics.FootstepRules",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFootstepRules::RunTest(const FString&)
{
    for(int FPS:{30,60,120})
    {
        FCRFootstepCadence C;int Steps=0;C.Advance(FVector::ZeroVector,true);
        for(int I=1;I<=FPS*3;++I)Steps+=C.Advance(FVector(420.f*I/FPS,0,0),true);
        TestEqual(TEXT("Distance cadence is independent of frame rate"),Steps,12);
        for(int I=0;I<30;++I)TestFalse(TEXT("Standing still has no contacts"),C.Advance(FVector(1260,0,0),true));
        TestFalse(TEXT("Teleport does not emit a contact"),C.Advance(FVector(20000,0,0),true));
        TestFalse(TEXT("Inactive motion is silent"),C.Advance(FVector(20110,0,0),false));
        TestFalse(TEXT("Activation starts with fresh travel"),C.Advance(FVector(20120,0,0),true));
    }
    UWorld* W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);W->BeginPlay();State->HandleBeginPlay();State->bLobby=State->bOver=State->bWaitingForHost=false;
    W->SpawnActor<APlayerController>();
    auto* Floor=W->SpawnActor<AStaticMeshActor>();auto* Mesh=Floor->GetStaticMeshComponent();Mesh->SetMobility(EComponentMobility::Movable);
    TestTrue(TEXT("Test floor mesh is installed after BeginPlay"),Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"))));
    Floor->SetActorScale3D(FVector(40,40,.2));Floor->SetActorLocation(FVector(0,0,-10));
    Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);Mesh->SetCollisionObjectType(ECC_WorldStatic);Mesh->SetCollisionResponseToAllChannels(ECR_Block);
    FHitResult FloorTrace;TestTrue(TEXT("Test world has a queryable floor"),W->LineTraceSingleByObjectType(FloorTrace,FVector(300,0,100),FVector(300,0,-30),FCollisionObjectQueryParams(ECC_WorldStatic)));
    FHitResult H(Floor,Mesh,FVector::ZeroVector,FVector::UpVector);
    TestEqual(TEXT("Road maps to concrete footsteps"),UCRFootstepAudio::BankAt(H),FName(TEXT("FootConcrete")));
    Floor->Tags.Add(TEXT("CR_SurfaceDirt"));TestEqual(TEXT("Dirt uses a soft contact, not concrete"),UCRFootstepAudio::BankAt(H),FName(TEXT("FootDirt")));Floor->Tags.Reset();
    Floor->Tags.Add(TEXT("CR_SurfaceMud"));TestEqual(TEXT("Mud uses soft contact with a separately mixed splash"),UCRFootstepAudio::BankAt(H),FName(TEXT("FootDirt")));Floor->Tags.Reset();
    auto* Wood=NewObject<UPhysicalMaterial>(W);Wood->SurfaceType=SurfaceType6;H.PhysMaterial=Wood;
    TestEqual(TEXT("Wood physical material has its own recording"),UCRFootstepAudio::BankAt(H),FName(TEXT("FootWood")));
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* D=W->SpawnActor<ACRDriver>(FVector(200,0,100),FRotator::ZeroRotator,P);D->SetActorTickEnabled(false);
    auto* Move=D->GetCharacterMovement();Move->SetComponentTickEnabled(false);Move->SetMovementMode(MOVE_Walking);Move->Velocity=FVector(300,0,0);
    auto* Foot=D->FindComponentByClass<UCRFootstepAudio>();
    if(TestNotNull(TEXT("Players and inherited AI have footstep audio"),Foot))
    {
        auto* Audio=W->GetSubsystem<UCRPhysicsAudio>();
        for(const TCHAR* Group:{TEXT("footstep_concrete"),TEXT("footstep_grass"),TEXT("footstep_wood"),TEXT("impactSoft_medium")})
            for(int I=0;I<5;++I)TestNotNull(TEXT("Every footstep variant is present on disk and loads"),Audio->Wave(FName(*FString::Printf(TEXT("SW_Kenney_%s_%03d"),Group,I))));
        const int HeardBefore=Audio->Played;
        auto Walk=[&](){for(int I=0;I<5;++I){D->AddActorWorldOffset(FVector(30,0,0),false);Foot->TickComponent(.1f,LEVELTICK_All,nullptr);}};
        Walk();TestTrue(TEXT("Grounded movement produces a footstep"),Foot->StepsPlayed>0);TestTrue(TEXT("Foot contact plays a loaded sound, not just increments a counter"),Audio->Played>HeardBefore);const int Before=Foot->StepsPlayed;
        Move->SetMovementMode(MOVE_Falling);Walk();TestEqual(TEXT("No footsteps while airborne"),Foot->StepsPlayed,Before);
        Move->SetMovementMode(MOVE_Walking);D->bDead=true;Walk();TestEqual(TEXT("No footsteps for a dead character"),Foot->StepsPlayed,Before);D->bDead=false;
        State->bLobby=true;Walk();TestEqual(TEXT("No footsteps in the garage/lobby"),Foot->StepsPlayed,Before);State->bLobby=false;
        State->bWaitingForHost=true;Walk();TestEqual(TEXT("No footsteps before host starts play"),Foot->StepsPlayed,Before);State->bWaitingForHost=false;
        D->Vehicle=W->SpawnActor<ACRVehicle>();Walk();TestEqual(TEXT("Driving never plays walking recordings"),Foot->StepsPlayed,Before);
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRBodyworkAudioRules,"CrashEscape.Audio.Physics.BodyworkZonesAndRattle",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRBodyworkAudioRules::RunTest(const FString&)
{
    FCRBumperMotion Motion;
    FVector Point(0,0,12);
    for(int Step=0;Step<18;++Step)
    {
        Point+=FVector(24,0,.7);
        TestFalse(TEXT("Constant uphill motion does not rattle the bumper"),Motion.Advance(Point,.04f));
    }
    Point+=FVector(24,0,8);
    TestTrue(TEXT("A short jolt excites the bumper motion"),Motion.Advance(Point,.04f));
    TestTrue(TEXT("The rattle has a visible but bounded displacement"),Motion.Shake()>.25f&&Motion.Shake()<=1.2f);
    for(int Step=0;Step<9;++Step)
    {
        Point+=FVector(24,0,0);
        TestFalse(TEXT("A single jolt produces one rattle"),Motion.Advance(Point,.04f));
    }
    TestEqual(TEXT("The bumper settles exactly at the existing dent"),Motion.Shake(),0.f);
    TestFalse(TEXT("A teleport is discarded as an invalid motion sample"),Motion.Advance(Point+FVector(2000,0,100),.04f));

    UWorld* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();
    W->SetGameState(State);
    W->BeginPlay();
    State->HandleBeginPlay();
    State->GameplayFeatures|=CRGameplay::ImpactCues;
    W->SpawnActor<APlayerController>();
    auto* Audio=W->GetSubsystem<UCRPhysicsAudio>();
    auto* Car=W->SpawnActor<ACRVehicle>();
    Car->Configure(ECRVehicleKind::MirageCar);
    if(TestTrue(TEXT("The one-piece Mirage shell is available"),Car->HasMechanicalModel()))
    {
        const auto Zones=CRDentZones::ForVehicle(*Car,*Car->MechanicalParts[0]);
        FVector Hood=Zones.Hood.GetCenter();
        Hood.Z=FMath::Lerp(Zones.Hood.Min.Z,Zones.Hood.Max.Z,.75);
        FVector Bumper=Zones.FrontBumper.GetCenter();
        Bumper.Y+=Zones.FrontBumper.GetExtent().Y*.70;
        const auto CheckBank=[&](const FVector& Local,uint8 Surface,FName Bank,const TCHAR* Message)
        {
            W->TimeSeconds+=.25;
            const FVector Point=Car->GetActorTransform().TransformPosition(Local);
            const int32 Before=Audio->Played;
            Car->ImpactFeedback(Point,.6f,Surface);
            TestEqual(Message,Audio->Played,Before+1);
            Audio->Play(Point,Bank,.6f);
            TestEqual(TEXT("The expected zone bank was already played"),Audio->Played,Before+1);
        };
        CheckBank(Hood,0,TEXT("Hood"),TEXT("Metal hood contact uses the hood recording"));
        CheckBank(Bumper,0,TEXT("Bumper"),TEXT("Metal bumper contact uses the bumper recording"));
        CheckBank(Hood,1,TEXT("Rubber"),TEXT("Rubber overrides the hood zone"));
        CheckBank(Bumper,2,TEXT("Stone"),TEXT("Stone overrides the bumper zone"));
        CheckBank(Hood,3,TEXT("WoodHeavy"),TEXT("Wood overrides the hood zone"));

        Car->AddDent(Car->GetActorTransform().TransformPosition(Bumper),30.f);
        TestTrue(TEXT("The same bumper region creates a dent eligible to rattle"),
            Car->Dents.ContainsByPredicate([](const FCRDent& Dent){return CRDentZones::IsFoldedCorner(Dent);}));
        Car->RepairAtGarage();
        TestTrue(TEXT("Repair removes every rattle source"),Car->Dents.IsEmpty());
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFleetContactAudio,"CrashEscape.Audio.Physics.FleetContactsAndLandings",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFleetContactAudio::RunTest(const FString&)
{
    UWorld* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();
    W->SetGameState(State);
    W->BeginPlay();
    State->HandleBeginPlay();
    State->bLobby=State->bOver=State->bWaitingForHost=false;
    State->GameplayFeatures|=CRGameplay::ImpactCues;
    W->SpawnActor<APlayerController>();
    auto* Audio=W->GetSubsystem<UCRPhysicsAudio>();
    for(const auto Surface:{CRSurface::Asphalt,CRSurface::Dirt,CRSurface::Mud,CRSurface::Grass,CRSurface::Rubber})
    {
        const bool Soft=Surface==CRSurface::Dirt||Surface==CRSurface::Mud||Surface==CRSurface::Grass;
        TestEqual(FString::Printf(TEXT("Landing surface %d"),int(Surface)),
            CRContactFoley::LandingBank(Surface),FName(Soft?TEXT("SoftLand"):TEXT("Touchdown")));
    }

    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    TSet<uint8> Tested;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        const FString Id=FString::Printf(TEXT("kind=%d "),int(Model.Kind));
        auto* Car=W->SpawnActor<ACRVehicle>(FVector(0,0,350),FRotator::ZeroRotator,Spawn);
        if(!TestNotNull(Id+TEXT("vehicle"),Car))continue;
        Car->Configure(Model.Kind);
        if(!TestTrue(Id+TEXT("mechanical shell"),Car->HasMechanicalModel()&&Car->MechanicalParts[0]&&
            Car->MechanicalParts[0]->GetStaticMesh()))
        {
            Car->Destroy();
            continue;
        }
        const auto Zones=CRDentZones::ForVehicle(*Car,*Car->MechanicalParts[0]);
        const FVector Hood=Zones.Hood.GetCenter()+Zones.Hood.GetExtent()*FVector(-.45,0.,.65);
        const FVector Corner=Zones.FrontBumper.GetCenter()+Zones.FrontBumper.GetExtent()*FVector(.55,.70,.25);
        TestTrue(Id+TEXT("hood probe"),CRDentZones::ImpactAreaAt(*Car,Zones,Hood)==CRDentZones::EImpactArea::Hood);
        TestTrue(Id+TEXT("bumper probe"),CRDentZones::ImpactAreaAt(*Car,Zones,Corner)==CRDentZones::EImpactArea::Bumper);

        const auto Hit=[&](const TCHAR* Label,const FVector& Local,float Strength,uint8 Flags,
            std::initializer_list<const TCHAR*> Expected)
        {
            // Advance just the test world's contact clock. No vehicle physics
            // tick or other audio source should run between these probes.
            W->TimeSeconds+=.25;
            const FVector Point=Car->GetActorTransform().TransformPosition(Local);
            const int32 Before=Audio->Played;
            Car->ImpactFeedback(Point,Strength,Flags);
            const int32 After=Audio->Played;
            TestEqual(Id+Label+TEXT(" cue count"),After-Before,int32(Expected.size()));
            // A second cue at the same instant is suppressed only if that
            // particular bank actually played. Check each layer separately.
            for(const TCHAR* Bank:Expected)
            {
                Audio->Play(Point,FName(Bank),Strength);
                TestEqual(Id+Label+TEXT(" played ")+Bank,Audio->Played,After);
            }
        };
        Hit(TEXT("light contact"),Hood,.12f,0,{TEXT("MetalLight")});
        Hit(TEXT("hood"),Hood,.60f,0,{TEXT("Hood")});
        Hit(TEXT("bumper"),Corner,.60f,0,{TEXT("Bumper")});
        Hit(TEXT("heavy hood"),Hood,.90f,0,{TEXT("MetalHeavy"),TEXT("Hood")});
        Hit(TEXT("broken lamp"),Corner,.90f,0x40,{TEXT("MetalHeavy"),TEXT("Bumper"),TEXT("Lens")});

        // Simulate the velocity samples consumed by UpdateDrivingFX. The test
        // world contains no soft ground, so the first wheel contact is hard.
        W->TimeSeconds+=.25;
        Car->GroundedWheels=0;
        Car->Collision->SetPhysicsLinearVelocity(FVector(0,0,-650));
        for(int Step=0;Step<5;++Step)Car->UpdateDrivingFX(.05f);
        Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
        Car->GroundedWheels=4;
        const int32 Before=Audio->Played;
        Car->UpdateDrivingFX(.05f);
        TestEqual(Id+TEXT("touchdown accepted"),Audio->Played,Before+1);
        Audio->Play(Car->GetActorLocation()-Car->GetActorUpVector()*Car->WheelBottom(),TEXT("Touchdown"),.65f);
        TestEqual(Id+TEXT("touchdown used the hard landing bank"),Audio->Played,Before+1);
        W->TimeSeconds+=.25;
        Car->UpdateDrivingFX(.05f);
        TestEqual(Id+TEXT("settled wheels stay silent"),Audio->Played,Before+1);
        Tested.Add(uint8(Model.Kind));
        Car->Destroy();
    }
    TestEqual(TEXT("Every selectable model was exercised"),Tested.Num(),19);
    W->EndPlay(EEndPlayReason::Quit);
    GEngine->DestroyWorldContext(W);
    W->DestroyWorld(false);
    return true;
}
#endif
