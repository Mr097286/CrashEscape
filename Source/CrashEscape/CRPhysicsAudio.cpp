#include "CRPhysicsAudio.h"
#include "CRContactFoley.h"
#include "CRGameplayExperiments.h"
#include "CRGame.h"
#include "CRDentZones.h"
#include "CRDrivingSurface.h"
#include "CRDriveProfiles.h"
#include "CRMonkeyAssets.h"
#include "CRPolishFX.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundWave.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundConcurrency.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

namespace
{
struct FRecordedBank {const TCHAR* Bank;const TCHAR* Group;};
const FRecordedBank RecordedBanks[]={
    {TEXT("FootConcrete"),TEXT("footstep_concrete")},{TEXT("FootGrass"),TEXT("footstep_grass")},
    {TEXT("FootWood"),TEXT("footstep_wood")},{TEXT("FootDirt"),TEXT("impactSoft_medium")},
    {TEXT("WoodLight"),TEXT("impactWood_light")},{TEXT("WoodHeavy"),TEXT("impactWood_heavy")},
    {TEXT("Canister"),TEXT("impactTin_medium")},{TEXT("BodyHit"),TEXT("impactPunch_medium")}
};
const TCHAR* FeedbackSounds[]={
    TEXT("/Game/Audio/FX/SW_Engine.SW_Engine"),
    TEXT("/Game/Audio/FX/SW_Explosion.SW_Explosion"),
    TEXT("/Game/Audio/FX/SW_Impact.SW_Impact"),
    TEXT("/Game/Audio/FX/SW_ImpactConcrete.SW_ImpactConcrete"),
    TEXT("/Game/Audio/FX/SW_ImpactWood.SW_ImpactWood"),
    TEXT("/Game/Audio/FX/SW_RocketLaunch.SW_RocketLaunch"),
    TEXT("/Game/Audio/FX/SW_Boost.SW_Boost"),
    TEXT("/Game/Audio/FX/SW_Shield.SW_Shield"),
    TEXT("/Game/Audio/FX/SW_OrbCatch.SW_OrbCatch"),
    TEXT("/Game/Audio/FX/SW_Magnet.SW_Magnet"),
    TEXT("/Game/Audio/FX/SW_Arm.SW_Arm"),
    TEXT("/Game/Audio/FX/SW_PortalExit.SW_PortalExit"),
    TEXT("/Game/Audio/FX/SW_PhaseReturn.SW_PhaseReturn"),
    CRMonkeyAssets::Chatter
};
const TCHAR* VehicleAttenuation=TEXT("/Game/Audio/FX/SA_Vehicles.SA_Vehicles");

USoundWave* LoadWaveIfInstalled(const FString& Asset)
{
    const FSoftObjectPath Path(Asset);
    if(auto* Wave=Cast<USoundWave>(Path.ResolveObject()))return Wave;
    if(!FPackageName::DoesPackageExist(Path.GetLongPackageName()))return nullptr;
    return Cast<USoundWave>(Path.TryLoad());
}

const TCHAR* RecordedGroup(FName Bank)
{for(const auto& Entry:RecordedBanks)if(Bank==Entry.Bank)return Entry.Group;return nullptr;}
}
FString UCRPhysicsAudio::Path(const FString& N)
{
    if(N.StartsWith(TEXT("SW_Contact_")))return TEXT("/Game/Audio/FX/Physics/Bodywork/")+N+TEXT(".")+N;
    if(N.StartsWith(TEXT("SW_Kenney_")))
    {
        FString Group=N.Mid(10);int32 Split;
        if(Group.FindLastChar('_',Split))Group.LeftInline(Split);
        return TEXT("/Game/Audio/FX/KenneyImpact/")+Group+TEXT("/")+N+TEXT(".")+N;
    }
    return TEXT("/Game/Audio/FX/Physics/")+N+TEXT(".")+N;
}
void UCRPhysicsAudio::WarmPaths(TArray<FSoftObjectPath>& Paths)
{
    for(FName Bank:CRContactFoley::Banks)
        for(int I=0;I<3;++I)Paths.Add(FSoftObjectPath(Path(FString::Printf(TEXT("SW_Contact_%s_%d"),*Bank.ToString(),I))));
    for(const TCHAR* Bank:{TEXT("Stone"),TEXT("Wood"),TEXT("WoodBreak"),TEXT("StoneBreak"),TEXT("Splash")})
        for(int I=0;I<3;++I)Paths.Add(FSoftObjectPath(Path(FString::Printf(TEXT("SW_Phys_%s_%d"),Bank,I))));
    for(const TCHAR* Bank:{TEXT("Road"),TEXT("Dirt"),TEXT("Grass"),TEXT("Mud"),TEXT("Skid")})Paths.Add(FSoftObjectPath(Path(FString::Printf(TEXT("SW_Phys_%sLoop"),Bank))));
    // The remaining 90 imported variants are a reserve library, not warmup work.
    for(const auto& Entry:RecordedBanks)for(int I=0;I<5;++I)
        Paths.Add(FSoftObjectPath(Path(FString::Printf(TEXT("SW_Kenney_%s_%03d"),Entry.Group,I))));
}
void UCRPhysicsAudio::FeedbackPaths(TArray<FSoftObjectPath>& Paths)
{
    for(const TCHAR* Asset:FeedbackSounds)Paths.Emplace(Asset);
    Paths.Emplace(VehicleAttenuation);
    for(const TCHAR* Event:{TEXT("Repair"),TEXT("Warning"),TEXT("Monkey")})
        Paths.Emplace(FString::Printf(TEXT("/Game/Audio/FX/SW_%s.SW_%s"),Event,Event));
}

void UCRPhysicsAudio::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    // Clients have no authority GameMode to run local match warmup.
    if(World.GetNetMode()==NM_Client)Prepare();
}

void UCRPhysicsAudio::Prepare()
{
    if(bPrepared||GetWorld()->GetNetMode()==NM_DedicatedServer)return;
    bPrepared=true;
    TArray<FSoftObjectPath> Paths;
    WarmPaths(Paths);
    for(const FSoftObjectPath& Path:Paths)Wave(FName(*Path.GetAssetName()));
    for(const TCHAR* Asset:FeedbackSounds)FeedbackWave(Asset);
    FeedbackWave(TEXT("/Game/Audio/FX/SW_Repair.SW_Repair"));
    FeedbackWave(TEXT("/Game/Audio/FX/SW_Warning.SW_Warning"));
    FeedbackWave(TEXT("/Game/Audio/FX/SW_Monkey.SW_Monkey"));
    Settings();
}

USoundWave* UCRPhysicsAudio::FeedbackWave(const TCHAR* Asset)
{
    const FName Key(Asset);
    if(auto* Found=FeedbackWaves.Find(Key))return Found->Get();
    auto* Wave=LoadWaveIfInstalled(Asset);
    if(!Wave)
    {
        if(Key==TEXT("/Game/Audio/FX/SW_Repair.SW_Repair"))Wave=FeedbackWave(TEXT("/Game/Audio/FX/SW_Arm.SW_Arm"));
        else if(Key==TEXT("/Game/Audio/FX/SW_Warning.SW_Warning"))Wave=FeedbackWave(TEXT("/Game/Audio/FX/SW_Shield.SW_Shield"));
        else if(Key==TEXT("/Game/Audio/FX/SW_Monkey.SW_Monkey"))Wave=FeedbackWave(TEXT("/Game/Audio/FX/SW_ImpactWood.SW_ImpactWood"));
    }
    FeedbackWaves.Add(Key,Wave);
    return Wave;
}

void UCRPhysicsAudio::PlayFeedback(const FVector& Point,const TCHAR* Asset,float Gain)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(CR_FeedbackAudio);
    const float Volume=FMath::Clamp(Gain*1.78f,0.f,1.25f)*CRPresentation::Current().EffectsVolume;
    if(Volume<=0||!ACRPolishFX::NearView(GetWorld(),Point,4500))return;
    if(auto* Sound=FeedbackWave(Asset))
    {
        Settings();
        UGameplayStatics::PlaySoundAtLocation(GetWorld(),Sound,Point,FRotator::ZeroRotator,Volume,1.f,0.f,FeedbackAttenuation,Impacts);
    }
}

USoundWave* UCRPhysicsAudio::Wave(FName Name)
{
    if(auto* Found=Waves.Find(Name))return Found->Get();
    auto* Sound=LoadWaveIfInstalled(Path(Name.ToString()));Waves.Add(Name,Sound);return Sound;
}
FName UCRPhysicsAudio::Select(FName Bank)
{
    const TCHAR* Group=RecordedGroup(Bank);const int Count=Group?5:3;
    int32& Previous=LastVariant.FindOrAdd(Bank,-1);
    // Uniform selection among all variants except the immediately previous one.
    int32 Next=FMath::RandRange(0,Previous<0?Count-1:Count-2);
    if(Previous>=0&&Next>=Previous)++Next;Previous=Next;
    if(Group)return FName(*FString::Printf(TEXT("SW_Kenney_%s_%03d"),Group,Next));
    if(CRContactFoley::HasBank(Bank))return FName(*FString::Printf(TEXT("SW_Contact_%s_%d"),*Bank.ToString(),Next));
    return FName(*FString::Printf(TEXT("SW_Phys_%s_%d"),*Bank.ToString(),Next));
}
void UCRPhysicsAudio::Settings()
{
    if(Attenuation)return;
    Attenuation=NewObject<USoundAttenuation>(this);auto& A=Attenuation->Attenuation;
    A.bAttenuate=true;A.bSpatialize=true;A.AttenuationShape=EAttenuationShape::Sphere;A.AttenuationShapeExtents=FVector(160);A.FalloffDistance=3500;
    LocalImpactAttenuation=NewObject<USoundAttenuation>(this);
    LocalImpactAttenuation->Attenuation=A;
    LocalImpactAttenuation->Attenuation.AttenuationShapeExtents=FVector(650);
    const FSoftObjectPath FeedbackPath(VehicleAttenuation);
    FeedbackAttenuation=Cast<USoundAttenuation>(FeedbackPath.ResolveObject());
    if(!FeedbackAttenuation&&FPackageName::DoesPackageExist(FeedbackPath.GetLongPackageName()))
        FeedbackAttenuation=Cast<USoundAttenuation>(FeedbackPath.TryLoad());
    if(!FeedbackAttenuation)FeedbackAttenuation=LocalImpactAttenuation;
    Impacts=NewObject<USoundConcurrency>(this);Impacts->Concurrency.MaxCount=18;Impacts->Concurrency.ResolutionRule=EMaxConcurrentResolutionRule::StopQuietest;
    Impacts->Concurrency.VoiceStealReleaseTime=.045f;
    Loops=NewObject<USoundConcurrency>(this);Loops->Concurrency.MaxCount=20;Loops->Concurrency.ResolutionRule=EMaxConcurrentResolutionRule::StopFarthestThenOldest;
    Loops->Concurrency.VoiceStealReleaseTime=.15f;
}
void UCRPhysicsAudio::Configure(UAudioComponent* C)
{Settings();C->bAllowSpatialization=true;C->AttenuationSettings=Attenuation;C->ConcurrencySet.Add(Loops);}
void UCRPhysicsAudio::Play(const FVector& P,FName Bank,float Strength,float Gain,bool bLocalImpact)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(CR_PhysicsAudio);
    const float EffectsLevel=CRPresentation::Current().EffectsVolume;
    if(!GetWorld()||GetWorld()->GetNetMode()==NM_DedicatedServer||P.ContainsNaN()||!FMath::IsFinite(Strength)||!FMath::IsFinite(Gain)||Strength<.025f||Gain<=0||EffectsLevel<=0||!ACRPolishFX::NearView(GetWorld(),P,4200))return;
    // A pile of rolling tyres must leave room for the player's next crash.
    const float Now=GetWorld()->GetTimeSeconds();
    Recent.RemoveAll([Now](const FRecent& R){return Now<R.Time||Now-R.Time>.60f;});
    const bool Roll=Bank==TEXT("RollTire"), Rubber=Bank==TEXT("Rubber");
    const bool Grind=Bank==TEXT("Grind");
    const float Gap=Roll?.58f:Grind?.285f:Bank==TEXT("Rattle")?.23f:.075f;
    const float Range=Roll?580.f:Grind?390.f:150.f;
    int32 Burst=0,Similar=0;
    for(const auto& R:Recent)
    {
        const float Age=Now-R.Time;
        if(Age<=.075f)++Burst;
        if(R.Bank!=Bank||Age>Gap)continue;
        if(FVector::DistSquared(R.Point,P)<FMath::Square(Range))return;
        ++Similar;
    }
    if((Roll&&Similar>=3)||(Rubber&&Similar>=4)||Burst>=(bLocalImpact?15:12))return;
    if(auto* Sound=Wave(Select(Bank)))
    {
        Settings();Recent.Add({Bank,P,Now});++Played;
        // Lower the pitch slightly under compression. Keep tiny debris quiet
        // and preserve the original mix for footsteps and other existing banks.
        const bool Contact=CRContactFoley::HasBank(Bank);
        const float Level=Contact?(.055f+.86f*FMath::Sqrt(FMath::Min(Strength,1.f)))*Gain:
            (.12f+.66f*Strength)*Gain*1.40f;
        const float Pitch=Contact?FMath::Lerp(1.05f,.91f,FMath::Min(1.f,Strength))*FMath::FRandRange(.967f,1.033f):
            FMath::FRandRange(.94f,1.06f);
        UGameplayStatics::PlaySoundAtLocation(GetWorld(),Sound,P,FRotator::ZeroRotator,FMath::Min(Level,1.15f)*EffectsLevel,Pitch,0,bLocalImpact?LocalImpactAttenuation.Get():Attenuation.Get(),Impacts);
    }
}
void UCRPhysicsAudio::Cue(UWorld* W,const FVector& P,FName Bank,float Strength,float Gain)
{if(W&&W->GetNetMode()!=NM_DedicatedServer)if(auto* S=W->GetSubsystem<UCRPhysicsAudio>())S->Play(P,Bank,Strength,Gain);}
void UCRPhysicsAudio::Impact(UWorld* W,const FVector& P,uint8 Material,float Strength,bool bLocalImpact)
{
    if(!W||W->GetNetMode()==NM_DedicatedServer)return;
    const FName Bank=Material==1?TEXT("Rubber"):Material==2?TEXT("Stone"):Material==3?
        (Strength>.5f?TEXT("WoodHeavy"):TEXT("WoodLight")):(Strength>=.8f?TEXT("MetalHeavy"):Strength>=.36f?TEXT("Metal"):TEXT("MetalLight"));
    if(auto* Audio=W->GetSubsystem<UCRPhysicsAudio>())
        Audio->Play(P,Bank,Strength,bLocalImpact?1.13f:.91f,bLocalImpact);
}

bool FCRBumperMotion::Advance(const FVector& Point,float Delta)
{
    Age+=Delta;
    if(Samples==0||Delta<=.003f||Delta>.12f||FVector::DistSquared(Point,PreviousPoint)>FMath::Square(440.))
    {
        *this=FCRBumperMotion{};
        PreviousPoint=Point;
        Samples=1;
        return false;
    }
    const float Rise=float(Point.Z-PreviousPoint.Z)/Delta;
    const float Shock=FMath::Abs(Rise-PreviousRise);
    PreviousPoint=Point;
    PreviousRise=Rise;
    const bool HitBump=Samples>=2&&Age>=.36f&&Shock>80.f;
    Samples=2;
    if(HitBump)
    {
        Energy=FMath::Clamp((Shock-62.f)/160.f,.22f,1.f);
        Age=FMath::Min(.027f,Delta*.65f);
    }
    return HitBump;
}

float FCRBumperMotion::Shake() const
{
    if(Age>=.30f)return 0.f;
    const float Envelope=1.f-Age/.30f;
    return 1.20f*Energy*FMath::Sin(Age*38.f)*Envelope*Envelope;
}

void UCRSurfaceAudio::UpdateBumperRattle(const ACRVehicle& Car,bool Running,float Delta)
{
    UStaticMeshComponent* Part=nullptr;
    int32 DentIndex=INDEX_NONE;
    if(Running&&Car.HasMechanicalModel()&&!Car.IsTeleporting())
    {
        double Strongest=0.;
        for(int32 Index=0;Index<Car.Dents.Num();++Index)
        {
            const auto& Dent=Car.Dents[Index];
            if(!CRDentZones::IsFoldedCorner(Dent)||Car.IsPanelDetached(Dent.Point.X>0?0:1))continue;
            const double Strength=Dent.Push.SizeSquared();
            if(Strength>Strongest)
            {
                Strongest=Strength;
                DentIndex=Index;
            }
        }
        if(Car.Dents.IsValidIndex(DentIndex))
        {
            Part=Car.PanelComponent(Car.Dents[DentIndex].Point.X>0?0:1);
            if(!Part||!Part->IsVisible())
                Part=Car.FleetPanels[7]->IsVisible()?Car.FleetPanels[7].Get():Car.MechanicalParts[0].Get();
            if(!Part||!Part->IsVisible())DentIndex=INDEX_NONE;
        }
    }
    const auto Write=[&Car](UStaticMeshComponent* Mesh,int32 Index,float Shake)
    {
        // The active crush owns the same four material channels. The normal
        // rattle resumes once it reaches its exact permanent displacement.
        if(Car.bAnimatingDents||!Mesh||!Car.Dents.IsValidIndex(Index))return;
        const auto& Dent=Car.Dents[Index];
        const FTransform T=Mesh->GetComponentTransform();
        const double DepthLimit=FMath::Max(Dent.Push.Size(),Car.Kind==ECRVehicleKind::Armored?8.:12.);
        const FVector Push=(Dent.Push+FVector(0,.25*FMath::Sign(Dent.Push.Y)*Shake,Shake)).GetClampedToMaxSize(DepthLimit);
        const FVector Local=T.InverseTransformVector(Car.GetActorTransform().TransformVector(Push));
        // The animation must preserve the lamp tag from the last RefreshDents.
        const auto& Data=Mesh->GetCustomPrimitiveData().Data;
        const float Strength=Data.IsValidIndex(Index*8+7)?Data[Index*8+7]:CRDentZones::Wear(Dent);
        Mesh->SetCustomPrimitiveDataVector4(Index*8+4,FVector4(Local,Strength));
    };
    if(Part!=BumperPart.Get()||DentIndex!=BumperDent)
    {
        if(PreviousBumperShake!=0.f)Write(BumperPart.Get(),BumperDent,0.f);
        BumperMotion=FCRBumperMotion{};
        BumperPart=Part;
        BumperDent=DentIndex;
        PreviousBumperShake=0.f;
    }
    if(DentIndex==INDEX_NONE)return;
    const FVector Point=Car.GetActorTransform().TransformPosition(Car.Dents[DentIndex].Point);
    if(BumperMotion.Advance(Point,Delta)&&CRGameplay::Enabled(GetWorld(),CRGameplay::ImpactCues))
        UCRPhysicsAudio::Cue(GetWorld(),Point,TEXT("Rattle"),BumperMotion.Energy,.25f);
    const float Shake=BumperMotion.Shake();
    // The static dent remains in place. Briefly write its displacement while the corner settles.
    if(FMath::Abs(Shake-PreviousBumperShake)>.025f||(Shake==0.f&&PreviousBumperShake!=0.f))
    {
        Write(Part,DentIndex,Shake);
        PreviousBumperShake=Shake;
    }
}

void FCRTyreFoley::Advance(float Delta,float Forward,float Side,float Slip,float Pedal,int32 Gear,
    bool Handbrake,bool OnRoad)
{
    if(!OnRoad){*this=FCRTyreFoley{};return;}
    const float Speed=FMath::Sqrt(Forward*Forward+Side*Side);
    // In reverse, positive throttle applies the service brakes. Accelerating
    // backwards and coasting through neutral must not sound like braking.
    const float Opposing=Gear*Pedal<0.f&&Forward*Pedal<0.f?FMath::Abs(Pedal):0.f;
    const float Pressure=Handbrake?1.f:FMath::SmoothStep(.05f,1.f,Opposing);
    const float Target=Pressure*FMath::SmoothStep(85.f,940.f,Speed);
    Brake+=(Target-Brake)*(1.f-FMath::Exp(-Delta*(Target>Brake?16.f:10.f)));

    // WheelSlip is measured at the contact patches. A speed-dependent
    // lateral threshold keeps gentle high-speed cornering quiet.
    const float Lateral=FMath::SmoothStep(215.f,680.f,FMath::Abs(Side));
    const float Angle=FMath::SmoothStep(.10f,.29f,FMath::Abs(Side)/FMath::Max(Speed,400.f));
    const float Slide=FMath::Max(Lateral*Angle,FMath::SmoothStep(.31f,.90f,Slip));
    const float Energy=Slide*FMath::SmoothStep(360.f,990.f,Speed);
    // Reject a one-frame contact twitch. Long slides settle to a softer rasp.
    SlideTime=Energy>.04f?FMath::Min(2.f,SlideTime+(SlideTime>0.f?Delta:FMath::Min(Delta,.04f))):0.f;
    Skid=Energy*FMath::SmoothStep(.05f,.14f,SlideTime)*
        (1.f-.60f*FMath::SmoothStep(.34f,1.35f,SlideTime));
}

UCRSurfaceAudio::UCRSurfaceAudio(){PrimaryComponentTick.bCanEverTick=true;PrimaryComponentTick.TickInterval=.04f;PrimaryComponentTick.TickGroup=TG_PostPhysics;}
void UCRSurfaceAudio::BeginPlay()
{
    Super::BeginPlay();if(GetNetMode()==NM_DedicatedServer){SetComponentTickEnabled(false);return;}
    auto* C=Cast<ACRVehicle>(GetOwner());auto* S=GetWorld()->GetSubsystem<UCRPhysicsAudio>();if(!C||!S)return;
    for(int I=0;I<2;++I){auto* A=NewObject<UAudioComponent>(C);A->bAutoActivate=false;A->SetupAttachment(C->GetRootComponent());A->RegisterComponent();S->Configure(A);Rolling.Add(A);}
    S->Configure(C->TyreAudio);C->TyreAudio->SetSound(S->Wave(TEXT("SW_Phys_SkidLoop")));
    C->TyreAudio->SetLowPassFilterEnabled(true);
    C->TyreAudio->SetLowPassFilterFrequency(2300.f);
}
void UCRSurfaceAudio::Level(UAudioComponent* A,int I,float Target,float Pitch,float Delta)
{
    if(!A)return;
    const float Rate=Target>Levels[I]?12.f:17.f;
    Levels[I]+=(Target-Levels[I])*(1.f-FMath::Exp(-Rate*Delta));
    const float Volume=Levels[I]*CRPresentation::Current().EffectsVolume;
    if(Volume<=0.f||(Volume<.002f&&Target<=Levels[I]))
    {
        if(A->IsPlaying())A->Stop();
        return;
    }
    A->SetVolumeMultiplier(Volume);
    A->SetPitchMultiplier(Pitch);
    if(Target>.003f&&A->Sound&&!A->IsPlaying())A->FadeIn(.037f);
}
void UCRSurfaceAudio::TickComponent(float Delta,ELevelTick Tick,FActorComponentTickFunction* Function)
{
    Super::TickComponent(Delta,Tick,Function);auto* C=Cast<ACRVehicle>(GetOwner());if(!C||Rolling.Num()!=2)return;
    auto* S=GetWorld()->GetSubsystem<UCRPhysicsAudio>();auto* State=GetWorld()->GetGameState<ACRGameState>();
    const float Speed=C->GetVelocity().Size2D(),Now=GetWorld()->GetTimeSeconds();
    const bool Active=State&&!State->bLobby&&!State->bOver&&C->Health>0&&!C->IsPhasing()&&!C->IsTeleporting()&&(C->GroundedWheels>0||!C->HasAuthority())&&C->GetActorUpVector().Z>.45f&&C->Kind!=ECRVehicleKind::Hover&&ACRPolishFX::NearView(GetWorld(),C->GetActorLocation(),3600);
    bool Grounded=false;
    if(Active)
    {
        // Trace actual wheel contacts, including on remote cars whose solver is server-only.
        FCollisionQueryParams Q(SCENE_QUERY_STAT(SurfaceAudio),false,C);Q.bReturnPhysicalMaterial=true;if(C->Driver)Q.AddIgnoredActor(C->Driver);
        for(int I=0;I<C->WheelCount();++I)
        {
            if(C->IsMechanicalWheelMissing(I))continue;
            const FVector P=C->GetActorTransform().TransformPosition(C->PhysicsContact(I));FHitResult H;
            if(GetWorld()->LineTraceSingleByObjectType(H,P+FVector(0,0,55),P-FVector(0,0,80),FCollisionObjectQueryParams(ECC_WorldStatic),Q)&&H.ImpactNormal.Z>.4f)
            {Grounded=true;Surface=CRSurface::At(H);if(auto* FX=ACRPolishFX::Get(GetWorld());FX&&FX->Wet(H.ImpactPoint))Surface=CRSurface::Mud;break;}
        }
    }
    const bool Running=Active&&Grounded&&(Speed>60||C->WheelSlip>.12f);
    UpdateBumperRattle(*C,Running&&Speed>210.f,Delta);
    const float Motion=FMath::Clamp(Speed/1900.f+C->WheelSlip*.4f,0.f,1.f);
    const FName Name=Surface==CRSurface::Dirt?TEXT("SW_Phys_DirtLoop"):Surface==CRSurface::Grass?TEXT("SW_Phys_GrassLoop"):Surface==CRSurface::Mud?TEXT("SW_Phys_MudLoop"):TEXT("SW_Phys_RoadLoop");
    if(Running&&Current!=Name){Slot=1-Slot;Rolling[Slot]->Stop();Levels[Slot]=0;Rolling[Slot]->SetSound(S->Wave(Name));Current=Name;}
    const float Side=FMath::Abs(FVector::DotProduct(C->GetVelocity(),C->GetActorRightVector()));
    const float Forward=FVector::DotProduct(C->GetVelocity(),C->GetActorForwardVector());
    Tyres.Advance(Delta,Forward,Side,C->WheelSlip,C->ThrottleInput,C->CurrentGear,
        C->bHandbrake,Running&&Surface==CRSurface::Asphalt);
    const float Heavy=FMath::SmoothStep(780.f,1510.f,CRDriveProfiles::Get(C->Kind).Mass);
    // Load the existing road bed under braking, avoiding an extra looping
    // voice per car on a full grid. Loose surfaces retain their own beds.
    const float Road=Motion*.11f+Tyres.Brake*(.075f+.042f*Heavy);
    const float Roll=Surface==CRSurface::Asphalt?Road:Motion*.29f;
    const float RollPitch=.80f+Motion*.38f-Tyres.Brake*(.10f+.05f*Heavy);
    for(int I=0;I<2;++I)Level(Rolling[I],I,Running&&I==Slot?Roll:0.f,RollPitch,Delta);
    Level(C->TyreAudio,2,Tyres.Skid*.155f,.78f+Motion*.16f-.075f*Heavy,Delta);
    if(Running&&Surface==CRSurface::Mud&&Speed>220&&Now>SplashAt){S->Play(C->GetActorLocation(),TEXT("Splash"),Motion,.45f);SplashAt=Now+.55f;}
}
