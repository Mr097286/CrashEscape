#include "CRArenaFeatures.h"
#include "CRPolishFX.h"
#include "CRGame.h"
#include "CRBowl.h"
#include "CRMeteorEvent.h"
#include "CRBossEncounter.h"
#include "ProceduralMeshComponent.h"
#include "KismetProceduralMeshLibrary.h"
#include "Components/SceneComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "CRPhysicsAudio.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    float Clock(const AActor* Actor){const auto* S=Actor->GetWorld()->GetGameState();return S?S->GetServerWorldTimeSeconds():Actor->GetWorld()->GetTimeSeconds();}
    bool Active(UWorld* World){const auto* S=World->GetGameState<ACRGameState>();return S&&!S->bLobby&&!S->bOver;}
    void Colour(UStaticMeshComponent* Part,FLinearColor C,bool FX=false)
    {
        auto* Base=LoadObject<UMaterialInterface>(nullptr,FX?TEXT("/Game/Prototype/M_ArenaFX.M_ArenaFX"):TEXT("/Game/Prototype/M_Prototype.M_Prototype"));
        if(!Base)return;auto* M=UMaterialInstanceDynamic::Create(Base,Part);M->SetVectorParameterValue(TEXT("Color"),C);M->SetScalarParameterValue(TEXT("Opacity"),FX?.7f:1.f);Part->SetMaterial(0,M);
    }
}

ACRArenaStation::ACRArenaStation()
{
    bReplicates=true;PrimaryActorTick.bCanEverTick=true;NetUpdateFrequency=5;
    Scene=CreateDefaultSubobject<USceneComponent>(TEXT("StationRoot"));SetRootComponent(Scene);
    GroundMarking=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("GroundMarking"));GroundMarking->SetupAttachment(Scene);GroundMarking->SetCollisionEnabled(ECollisionEnabled::NoCollision);GroundMarking->SetCanEverAffectNavigation(false);GroundMarking->SetCastShadow(false);
    Bumper=CreateDefaultSubobject<UBoxComponent>(TEXT("LeverBumper"));Bumper->SetupAttachment(Scene);Bumper->SetBoxExtent(FVector(75,75,70));Bumper->SetRelativeLocation(FVector(0,0,70));
    Bumper->SetCollisionProfileName(TEXT("BlockAll"));Bumper->CanCharacterStepUpOn=ECB_No;Bumper->SetCanEverAffectNavigation(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    for(int32 i=0;i<5;++i){auto* P=CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("StationPart%d"),i));P->SetupAttachment(Scene);P->SetStaticMesh(Cube.Object);P->SetCollisionEnabled(ECollisionEnabled::NoCollision);P->SetCanEverAffectNavigation(false);Parts.Add(P);}
    Meteor=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Meteor"));Meteor->SetupAttachment(Scene);Meteor->SetStaticMesh(Sphere.Object);Meteor->SetCollisionEnabled(ECollisionEnabled::NoCollision);Meteor->SetCanEverAffectNavigation(false);Meteor->SetRelativeScale3D(FVector(2.4));Meteor->SetVisibility(false);
    Label=CreateDefaultSubobject<UTextRenderComponent>(TEXT("StationLabel"));Label->SetupAttachment(Scene);Label->SetHorizontalAlignment(EHTA_Center);Label->SetWorldSize(32);Label->SetTextRenderColor(FColor(130,240,210));
}
void ACRArenaStation::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);const bool Repair=Kind==ECRArenaStationKind::Repair;
    Bumper->SetCollisionEnabled(Repair?ECollisionEnabled::NoCollision:ECollisionEnabled::QueryAndPhysics);
    // Text render components are stripped when loading a map on a dedicated server.
    if(IsRunningDedicatedServer()||GetNetMode()==NM_DedicatedServer)return;
    for(int32 i=0;i<5;++i)
    {
        auto* P=Parts[i].Get();P->SetVisibility(!Repair);P->SetRelativeRotation(FRotator::ZeroRotator);
        if(Repair)
        {
            P->SetRelativeLocation(i<2?FVector(0,i?290:-290,8):i<4?FVector(i==2?360:-360,0,8):FVector(0,0,4));
            P->SetRelativeScale3D(i<2?FVector(7.3,.12,.08):i<4?FVector(.12,5.8,.08):FVector(1.3,1.3,.05));
        }
        else
        {
            static const FVector Positions[]={FVector(0,0,12),FVector(0,0,65),FVector(0,0,170),FVector(0,0,240),FVector(0,0,252)};
            static const FVector Scales[]={FVector(1.9,1.9,.22),FVector(1.35,1.35,.9),FVector(.18,.18,1.3),FVector(.9,.35,.35),FVector(.48,.39,.13)};
            P->SetRelativeLocation(Positions[i]);P->SetRelativeScale3D(Scales[i]);
        }
        Colour(P,Repair?FLinearColor(.04,.75,.48):i<2?FLinearColor(.06,.09,.12):FLinearColor(1,.22,.015));
    }
    if(Label)
    {
        Label->SetRelativeLocation(FVector(0,0,Repair?250:330));
        Label->SetText(FText::FromString(Repair?TEXT("REPAIR\nSTOP HERE - 5s"):TEXT("METEOR\nHIT WITH CAR")));
    }
    Colour(Meteor,FLinearColor(1,.16,.015),true);
    ProjectGroundMarking();
}
void ACRArenaStation::ProjectGroundMarking()
{
    GroundMarking->ClearAllMeshSections();if(Kind!=ECRArenaStationKind::Repair)return;
    TArray<FVector> V;TArray<int32> I;TArray<FVector2D> UV;
    ACRBowl* Bowl=nullptr;for(TActorIterator<ACRBowl> It(GetWorld());It;++It){Bowl=*It;break;}
    const FTransform T=GetActorTransform();
    auto Project=[&](FVector P)
    {
        P=T.TransformPosition(P);FHitResult Hit;FCollisionQueryParams Q(SCENE_QUERY_STAT(RepairMarking),true,this);
        if(Bowl&&Bowl->GetRootComponent()->IsA<UPrimitiveComponent>()&&Cast<UPrimitiveComponent>(Bowl->GetRootComponent())->LineTraceComponent(Hit,P+FVector(0,0,3000),P-FVector(0,0,4000),Q))P=Hit.ImpactPoint+Hit.ImpactNormal*1.5;
        else if(GetWorld()->LineTraceSingleByObjectType(Hit,P+FVector(0,0,500),P-FVector(0,0,3000),FCollisionObjectQueryParams(ECC_WorldStatic),Q))P=Hit.ImpactPoint+Hit.ImpactNormal*1.5;
        return T.InverseTransformPosition(P);
    };
    auto Strip=[&](FVector A,FVector B,float Width)
    {
        const FVector Side=FVector::CrossProduct((B-A).GetSafeNormal(),FVector::UpVector)*Width*.5;
        const int32 Steps=FMath::CeilToInt(FVector::Dist(A,B)/35);
        for(int32 S=0;S<Steps;++S)
        {
            FVector P=FMath::Lerp(A,B,float(S)/Steps),R=FMath::Lerp(A,B,float(S+1)/Steps);const int32 N=V.Num();
            V.Append({Project(P-Side),Project(P+Side),Project(R+Side),Project(R-Side)});I.Append({N,N+2,N+1,N,N+3,N+2});UV.Append({FVector2D(0,0),FVector2D(0,1),FVector2D(1,1),FVector2D(1,0)});
        }
    };
    Strip(FVector(-360,-290,0),FVector(360,-290,0),12);Strip(FVector(360,-290,0),FVector(360,290,0),12);
    Strip(FVector(360,290,0),FVector(-360,290,0),12);Strip(FVector(-360,290,0),FVector(-360,-290,0),12);
    Strip(FVector(-65,0,0),FVector(65,0,0),130);
    TArray<FVector> N;TArray<FProcMeshTangent> Tangents;UKismetProceduralMeshLibrary::CalculateTangentsForMesh(V,I,UV,N,Tangents);
    GroundMarking->CreateMeshSection_LinearColor(0,V,I,N,UV,TArray<FLinearColor>(),Tangents,false);
    if(auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype"))){auto* M=UMaterialInstanceDynamic::Create(Base,this);M->SetVectorParameterValue(TEXT("Color"),FLinearColor(.04,.75,.48));GroundMarking->SetMaterial(0,M);}
}
void ACRArenaStation::BeginPlay(){Super::BeginPlay();OnConstruction(GetActorTransform());}
bool ACRArenaStation::ContainsCar(const ACRVehicle* Car) const
{
    if(!Car)return false;const FVector P=GetActorTransform().InverseTransformPosition(Car->GetActorLocation());return FMath::Abs(P.X)<315&&FMath::Abs(P.Y)<245&&FMath::Abs(P.Z)<240;
}
bool ACRArenaStation::CanRepair(const ACRVehicle* Car) const
{
    const auto* State=GetWorld()->GetGameState<ACRGameState>();if(State&&(State->bOvertime||State->bOver))return false;
    return Kind==ECRArenaStationKind::Repair&&Car&&Car->Health>0&&Clock(this)>=CooldownUntil&&(Car->Health<Car->MaxHealth()-.1f||Car->DetachedMechanical||Car->DetachedModules);
}
bool ACRArenaStation::TriggerMeteor(ACRDriver* Driver)
{
    const float Now=Clock(this);
    if(!HasAuthority()||!Active(GetWorld())||Kind!=ECRArenaStationKind::Meteor||!Driver||!Driver->Vehicle||Driver->bDead||ImpactAt>0||Now<CooldownUntil||FVector::Dist2D(Driver->GetActorLocation(),GetActorLocation())>550)return false;
    return ScheduleMeteor();
}
bool ACRArenaStation::ScheduleMeteor()
{
    const float Now=Clock(this);if(!HasAuthority()||!Active(GetWorld())||Kind!=ECRArenaStationKind::Meteor||ImpactAt>0||Now<CooldownUntil)return false;
    const auto* Encounter=GetWorld()->GetSubsystem<UCRBossEncounter>();if(!Encounter||!Encounter->CanSchedule())return false;
    LandingPoint=GetActorTransform().TransformPosition(MeteorLandingOffset);
    FHitResult Hit;FCollisionQueryParams Query(SCENE_QUERY_STAT(MeteorGround),false,this);
    if(GetWorld()->LineTraceSingleByObjectType(Hit,LandingPoint+FVector(0,0,2500),LandingPoint-FVector(0,0,3000),FCollisionObjectQueryParams(ECC_WorldStatic),Query))LandingPoint=Hit.ImpactPoint;
    else LandingPoint.Z=ACRBowl::HeightAt(LandingPoint);
    LandingPoint=ACRMeteorEvent::FindLandingPoint(GetWorld(),LandingPoint);
    ImpactAt=Now+FMath::Max(4.f,MeteorWarningSeconds);bImpactSpawned=false;NextCue=Now;
    const FTransform T(FRotator::ZeroRotator,LandingPoint);
    auto* Event=GetWorld()->SpawnActorDeferred<ACRMeteorEvent>(ACRMeteorEvent::StaticClass(),T,this,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if(!Event){ImpactAt=0;return false;}
    Event->ImpactPoint=LandingPoint;Event->StartedAt=Now;Event->ImpactTime=ImpactAt;Event->FinishSpawning(T);
    CooldownUntil=ImpactAt+FMath::Max(20.f,CooldownSeconds);ForceNetUpdate();return true;
}
void ACRArenaStation::StationCue_Implementation(uint8 Cue,FVector_NetQuantize Point)
{
    if(Cue==0)ACRFeedback::Sound(GetWorld(),Point,TEXT("/Game/Audio/FX/SW_Repair.SW_Repair"),.7f);
    else if(Cue==1)ACRFeedback::Sound(GetWorld(),Point,TEXT("/Game/Audio/FX/SW_Warning.SW_Warning"),.6f);
    else {ACRFeedback::Emit(GetWorld(),Point,0,2.2f);ACRFeedback::Sound(GetWorld(),Point,TEXT("/Game/Audio/FX/SW_Impact.SW_Impact"),1.4f);}
}
void ACRArenaStation::LandMeteor()
{
    // The event owns the authoritative impact, crater and delayed boss sequence.
    ImpactAt=0;Progress=0;ForceNetUpdate();
}
void ACRArenaStation::Tick(float Delta)
{
    Super::Tick(Delta);const float Now=Clock(this);const bool Repair=Kind==ECRArenaStationKind::Repair;
    if(HasAuthority()&&Active(GetWorld()))
    {
        if(Repair)
        {
            ACRVehicle* Candidate=Repairing;
            if(!Candidate||!CanRepair(Candidate)||!ContainsCar(Candidate)||!Candidate->Driver)Candidate=nullptr;
            if(!Candidate&&Now>NextSearch)
            {NextSearch=Now+.25f;for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)if(CanRepair(*It)&&ContainsCar(*It)&&It->Driver){Candidate=*It;break;}}
            if(Candidate!=Repairing){Repairing=Candidate;Progress=0;}
            if(Candidate&&Candidate->Driver->GetVelocity().Size2D()<35&&(Candidate->UsesRigidBody()?Candidate->GroundedWheels>0:!Candidate->Driver->GetCharacterMovement()->IsFalling())&&Now-Candidate->LastHitTime>1)
            {
                Progress=FMath::Min(1.f,Progress+Delta/FMath::Max(1.f,RepairSeconds));
                if(Progress>=1){Candidate->RepairAtGarage();CooldownUntil=Now+FMath::Max(10.f,CooldownSeconds);Progress=0;Repairing=nullptr;StationCue(0,GetActorLocation());ForceNetUpdate();}
            }
            else Progress=0;
        }
        else if(ImpactAt>0)
        {
            if(Now>=ImpactAt&&!bImpactSpawned){bImpactSpawned=true;LandMeteor();}
            else if(Now>=NextCue){NextCue=Now+1;StationCue(1,LandingPoint);}
        }
    }
    if(GetNetMode()==NM_DedicatedServer||!Label)return;
    if(auto* PC=GetWorld()->GetFirstPlayerController()){FVector Eye;FRotator R;PC->GetPlayerViewPoint(Eye,R);Label->SetWorldRotation((Eye-Label->GetComponentLocation()).Rotation());}
    if(Repair){const auto* State=GetWorld()->GetGameState<ACRGameState>();Label->SetText(FText::FromString(State&&State->bOvertime?FString(TEXT("REPAIR OFFLINE\nFINAL STAGE")):Now<CooldownUntil?FString::Printf(TEXT("REPAIR - %.0fs"),CooldownUntil-Now):Progress>0?FString::Printf(TEXT("REPAIR - %.0f%%\nSTAY STILL"),Progress*100):FString(TEXT("REPAIR\nSTOP HERE - 5s"))));}
    else
    {
        const float Left=ImpactAt-Now;Meteor->SetVisibility(false);
        if(ImpactAt>0&&Left>0)
        {
            // The event projects a circular warning onto the actual uneven ground.
            Label->SetText(FText::FromString(FString::Printf(TEXT("METEOR - %.0fs\nCLEAR THE RED ZONE!"),FMath::CeilToFloat(Left))));
        }
        else
        {
            Parts[4]->SetRelativeLocation(FVector(0,0,252));Parts[4]->SetRelativeScale3D(FVector(.48,.39,.13));
            const auto* State=GetWorld()->GetGameState<ACRGameState>();const auto* Encounter=GetWorld()->GetSubsystem<UCRBossEncounter>();
            Label->SetText(FText::FromString(State&&State->bOvertime?FString(TEXT("METEOR OFFLINE\nFINAL STAGE")):Encounter&&Encounter->LivingBoss()?FString(TEXT("BOSS ACTIVE\nDEFEAT THE BOSS")):Now<CooldownUntil?FString::Printf(TEXT("METEOR - %.0fs"),CooldownUntil-Now):FString(TEXT("METEOR\nHIT WITH CAR"))));
        }
        Parts[2]->SetRelativeRotation(FRotator(Now<CooldownUntil?45:0,0,0));
    }
}
void ACRArenaStation::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME(ACRArenaStation,CooldownUntil);DOREPLIFETIME(ACRArenaStation,Progress);DOREPLIFETIME(ACRArenaStation,ImpactAt);DOREPLIFETIME(ACRArenaStation,LandingPoint);DOREPLIFETIME(ACRArenaStation,Repairing);
}

ACRFeedback::ACRFeedback(){PrimaryActorTick.bCanEverTick=true;SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("FXRoot")));}
void ACRFeedback::Sound(UWorld* World,const FVector& Point,const TCHAR* Asset,float Volume)
{
    if(!World||World->GetNetMode()==NM_DedicatedServer)return;
    if(auto* Audio=World->GetSubsystem<UCRPhysicsAudio>())Audio->PlayFeedback(Point,Asset,Volume);
}
void ACRFeedback::Emit(UWorld* World,const FVector& Point,uint8 Style,float Strength)
{
    if(Style==0){ACRPolishFX::Burst(World,Point,ACRPolishFX::Impact,Strength);return;}
    if(Style==1){ACRPolishFX::Trail(World,Point,FVector(0,0,15),ACRPolishFX::Smoke,Strength);return;}
    if(Style==3){ACRPolishFX::Trail(World,Point,FVector(0,0,10),ACRPolishFX::Smoke,Strength);ACRPolishFX::Trail(World,Point,FVector(0,0,15),ACRPolishFX::Fire,Strength);return;}
    if(Style==4){ACRPolishFX::Burst(World,Point,ACRPolishFX::Explosion,Strength);return;}
    if(!World||World->GetNetMode()==NM_DedicatedServer)return;
    auto* PC=World->GetFirstPlayerController();if(!PC)return;FVector Eye;FRotator View;PC->GetPlayerViewPoint(Eye,View);if(FVector::DistSquared(Eye,Point)>FMath::Square(5500.f))return;
    int32 Count=0;for(TActorIterator<ACRFeedback> It(World);It;++It)if(++Count>=40)return;
    if(auto* FX=World->SpawnActor<ACRFeedback>(Point,FRotator::ZeroRotator))FX->Initialize(Style,Strength);
}
void ACRFeedback::Initialize(uint8 Style,float Strength)
{
    EffectStyle=Style;Duration=Style==1?1.1f:Style==2?.7f:Style==3?.4f:.65f;SetLifeSpan(Duration+.05f);
    auto* Mesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    const int32 Count=Style==4?10:Style==3?1:Style==0?8:Style==1?2:3;
    for(int32 i=0;i<Count;++i)
    {
        auto* P=NewObject<UStaticMeshComponent>(this);P->SetupAttachment(GetRootComponent());P->SetStaticMesh(Mesh);P->SetCollisionEnabled(ECollisionEnabled::NoCollision);P->SetCanEverAffectNavigation(false);P->SetCastShadow(false);P->RegisterComponent();
        const bool Dust=Style==1||Style==3||(Style==0&&i>3)||(Style==4&&i>4);
        P->SetRelativeScale3D(Dust?FVector(.3f*Strength):FVector(.075f,.075f,.13f)*Strength);
        Colour(P,Style==2?FLinearColor(1,.13,.005):Dust?FLinearColor(.19,.15,.1):FLinearColor(1,.65,.025),true);
        Bits.Add(P);Velocities.Add(Dust?FVector(FMath::FRandRange(-20.f,20.f),FMath::FRandRange(-20.f,20.f),70):FMath::VRand()*180*Strength+FVector(0,0,150));
        if(Style==3||Style==4)
        {
            P->SetRelativeScale3D(Style==3?FVector(.17):i==0?FVector(.65):Dust?FVector(.55):FVector(.035,.035,.3));
            auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Abilities/M_SoftFX.M_SoftFX"));
            if(Base){auto* M=UMaterialInstanceDynamic::Create(Base,P);M->SetVectorParameterValue(TEXT("Color"),Dust?FLinearColor(.22,.24,.25):FLinearColor(4,1.05,.05));M->SetScalarParameterValue(TEXT("Opacity"),Dust?.24f:.85f);P->SetMaterial(0,M);}
            Velocities.Last()=Style==3?FVector(0,0,32):i==0?FVector::ZeroVector:Dust?FMath::VRand()*100+FVector(0,0,80):FMath::VRand()*420;
            if(Style==4&&i>0&&!Dust)P->SetRelativeRotation(Velocities.Last().ToOrientationRotator()+FRotator(90,0,0));
        }
    }
}
void ACRFeedback::Tick(float Delta)
{
    Super::Tick(Delta);Age+=Delta;
    for(int32 i=0;i<Bits.Num();++i)
    {
        auto* P=Bits[i].Get();P->AddLocalOffset(Velocities[i]*Delta);if(EffectStyle==0&&i<4)Velocities[i].Z-=550*Delta;
        else P->SetRelativeScale3D(P->GetRelativeScale3D()+FVector(Delta*.35f));
        if(auto* M=Cast<UMaterialInstanceDynamic>(P->GetMaterial(0)))M->SetScalarParameterValue(TEXT("Opacity"),FMath::Max(0.f,1-Age/(EffectStyle==4&&i==0?.12f:Duration))*(EffectStyle==3?.22f:EffectStyle==4&&i>4?.3f:.6f));
    }
}

