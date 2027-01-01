#include "CRMeteorEvent.h"
#include "CRBowl.h"
#include "CRBossEncounter.h"
#include "CRArenaFeatures.h"
#include "CRDestructibleProp.h"
#include "CRPolishFX.h"
#include "CRTrackProp.h"
#include "ProceduralMeshComponent.h"
#include "KismetProceduralMeshLibrary.h"
#include "Components/PointLightComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "AIController.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"

namespace
{
float ServerClock(const AActor* A){const auto* S=A->GetWorld()->GetGameState();return S?S->GetServerWorldTimeSeconds():A->GetWorld()->GetTimeSeconds();}
void BuildStone(UProceduralMeshComponent* Mesh,float Radius,int32 Seed,int32 Sides,int32 Rings)
{
    FRandomStream R(Seed);TArray<FVector> Pits,Cuts;TArray<float> PitWidths,PitDepths,CutDistances;
    // Broad fracture planes give the stone a broken mineral silhouette. Small, isolated
    // ablation pits replace the overlapping deep bowls that looked like folded rubber.
    for(int32 K=0;K<24;++K){Cuts.Add(R.VRand());CutDistances.Add(R.FRandRange(.91f,1.10f));}
    for(int32 K=0;K<38;++K)
    {Pits.Add(R.VRand());PitWidths.Add(K<10?R.FRandRange(.012f,.036f):R.FRandRange(.0018f,.006f));PitDepths.Add(K<10?R.FRandRange(.12f,.21f):R.FRandRange(.025f,.065f));}
    if(Seed==71)
    {
        // The three larger cavities on the exposed crust follow the approved rock reference.
        Pits[0]=FVector(.35f,-.78f,.50f).GetSafeNormal();PitWidths[0]=.023f;PitDepths[0]=.25f;
        Pits[1]=FVector(-.10f,-.72f,.68f).GetSafeNormal();PitWidths[1]=.016f;PitDepths[1]=.21f;
        Pits[2]=FVector(.65f,-.55f,.38f).GetSafeNormal();PitWidths[2]=.012f;PitDepths[2]=.18f;
    }
    TArray<FVector> V,N;TArray<FVector2D> UV;TArray<int32> I;TArray<FLinearColor> C;TArray<FProcMeshTangent> T;
    for(int32 Y=0;Y<=Rings;++Y)for(int32 X=0;X<=Sides;++X)
    {
        const float A=2*PI*X/Sides,B=PI*Y/Rings;
        const FVector D(FMath::Cos(A)*FMath::Sin(B),FMath::Sin(A)*FMath::Sin(B),FMath::Cos(B));
        float Shape=1.12f+.10f*FMath::PerlinNoise3D(D*2.6f+FVector(Seed*.03f));
        for(int32 K=0;K<Cuts.Num();++K)
        {const float Facing=FVector::DotProduct(D,Cuts[K]);if(Facing>.01f)Shape=FMath::Min(Shape,CutDistances[K]/Facing);}
        float Cavity=0;
        for(int32 K=0;K<Pits.Num();++K)
        {
            const float Q=FMath::Clamp(1.f-float(1-FVector::DotProduct(D,Pits[K]))/PitWidths[K],0.f,1.f);
            const float Bowl=FMath::SmoothStep(.04f,.34f,Q)*(.72f+.28f*Q);
            Shape-=PitDepths[K]*Bowl;Cavity=FMath::Max(Cavity,Bowl);
        }
        Shape+=.015f*FMath::PerlinNoise3D(D*18.f)+.006f*FMath::PerlinNoise3D(D*43.f);
        V.Add(D*FVector(1.08f,1.05f,.86f)*Radius*FMath::Max(.57f,Shape));UV.Add(FVector2D(float(X)/Sides,float(Y)/Rings));
        C.Add(FLinearColor(FMath::SmoothStep(.12f,.9f,float(D.X)),Cavity,0,1));
    }
    for(int32 Y=0;Y<Rings;++Y)for(int32 X=0;X<Sides;++X)
    {const int32 A=Y*(Sides+1)+X,B=A+1,Ci=A+Sides+1,D=Ci+1;if(Y>0)I.Append({A,B,Ci});if(Y<Rings-1)I.Append({B,D,Ci});}
    // Linear-time area-weighted normals: the detailed porous rock must not stall spawning.
    N.Init(FVector::ZeroVector,V.Num());
    for(int32 K=0;K<I.Num();K+=3){const int32 A=I[K],B=I[K+1],Ci=I[K+2];const FVector Face=FVector::CrossProduct(V[B]-V[Ci],V[A]-V[Ci]);N[A]+=Face;N[B]+=Face;N[Ci]+=Face;}
    for(int32 Y=1;Y<Rings;++Y){const int32 A=Y*(Sides+1),B=A+Sides;N[A]=N[B]=N[A]+N[B];}
    for(int32 Y:{0,Rings}){FVector Pole=FVector::ZeroVector;for(int32 X=0;X<=Sides;++X)Pole+=N[Y*(Sides+1)+X];for(int32 X=0;X<=Sides;++X)N[Y*(Sides+1)+X]=Pole;}
    for(int32 K=0;K<N.Num();++K)
    {
        N[K].Normalize();const float A=2*PI*(K%(Sides+1))/Sides;
        const FVector AlongU(-1.08f*FMath::Sin(A),1.05f*FMath::Cos(A),0);
        T.Add(FProcMeshTangent(FVector::VectorPlaneProject(AlongU,N[K]).GetSafeNormal(),false));
    }
    Mesh->CreateMeshSection_LinearColor(0,V,I,N,UV,C,T,false);
    Mesh->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Meteor/M_MeteorRock.M_MeteorRock")));
    if(auto* M=Mesh->CreateDynamicMaterialInstance(0))
    {
        M->SetVectorParameterValue(TEXT("HeatAxis"),FLinearColor(.65f,0,-.76f,0));
        M->SetScalarParameterValue(TEXT("HeatLevel"),Seed>=300?1.25f:1.f);
    }
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);Mesh->SetCanEverAffectNavigation(false);
}
}

FVector CRMeteor::FlightPosition(const FVector& Point,float Progress)
{
    const float T=FMath::Clamp(Progress,0.f,1.f);
    // Ballistic motion with constant horizontal velocity and 980 cm/s^2 gravity.
    // Warning time is independent of flight time; the rock never slows near impact.
    return Point+FVector(0,0,410)+FVector(-7200,3000,5800)*(1-T)
        +FVector(0,0,.5f*980*FlightSeconds*FlightSeconds*T*(1-T));
}
FVector CRMeteor::FlightVelocity(float Progress)
{
    const float T=FMath::Clamp(Progress,0.f,1.f);
    return -FVector(-7200,3000,5800)/FlightSeconds+FVector(0,0,.5f*980*FlightSeconds*(1-2*T));
}
FVector CRMeteor::DebrisBounce(const FVector& Velocity,const FVector& Normal)
{
    const FVector N=Normal.GetSafeNormal();const float Inward=FVector::DotProduct(Velocity,N);
    if(Inward>=0)return Velocity;
    // Broken stone absorbs most energy. Friction arrests sliding after a short hop.
    return (Velocity-N*Inward)*.54f-N*Inward*.17f;
}

ACRMeteorEvent::ACRMeteorEvent()
{
    bReplicates=true;bAlwaysRelevant=true;NetUpdateFrequency=8;PrimaryActorTick.bCanEverTick=true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("MeteorRoot")));
    Rock=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("NaturalMeteor"));Rock->SetupAttachment(RootComponent);Rock->SetCollisionEnabled(ECollisionEnabled::NoCollision);Rock->SetCanEverAffectNavigation(false);
    ConceptRock=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ConceptMeteor"));ConceptRock->SetupAttachment(RootComponent);ConceptRock->SetCollisionEnabled(ECollisionEnabled::NoCollision);ConceptRock->SetCanEverAffectNavigation(false);
    Warning=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("ImpactWarning"));Warning->SetupAttachment(RootComponent);Warning->SetCollisionEnabled(ECollisionEnabled::NoCollision);Warning->SetCanEverAffectNavigation(false);Warning->SetCastShadow(false);
    Glow=CreateDefaultSubobject<UPointLightComponent>(TEXT("MeteorHeat"));Glow->SetupAttachment(RootComponent);Glow->SetLightColor(FLinearColor(1,.19f,.025f));Glow->SetIntensity(16000);Glow->SetAttenuationRadius(1700);Glow->SetCastShadows(false);
}
void ACRMeteorEvent::BeginPlay()
{
    Super::BeginPlay();
    if(GetNetMode()!=NM_DedicatedServer)
    {
        if(auto* Mesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Prototype/Meteor/SM_Meteor_Concept.SM_Meteor_Concept")))
        {ConceptRock->SetStaticMesh(Mesh);ConceptRock->CreateDynamicMaterialInstance(0);}
        else BuildStone(Rock,430,71,128,96);
        for(int32 K=0;K<24;++K)
        {auto* P=NewObject<UProceduralMeshComponent>(this);P->SetupAttachment(RootComponent);P->RegisterComponent();BuildStone(P,12+(K*19)%35,300+K,12,8);FlightChips.Add(P);}
    }
    if(HasAuthority())SetLifeSpan(FMath::Max(1.f,ImpactTime-ServerClock(this))+13);
}
void ACRMeteorEvent::BuildWarning()
{
    ACRBowl* Bowl=nullptr;for(TActorIterator<ACRBowl> It(GetWorld());It;++It){Bowl=*It;break;}
    TArray<FVector> V,N;TArray<FVector2D> UV;TArray<int32> I;
    for(int32 K=0;K<=128;++K)for(int32 Edge=0;Edge<2;++Edge)
    {
        const float A=2*PI*K/128;FVector P=ImpactPoint+FVector(FMath::Cos(A),FMath::Sin(A),0)*(1140+Edge*16.f);
        FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(MeteorWarning),true);
        if(Bowl&&Bowl->TraceSurface(H,P+FVector(0,0,2000),P-FVector(0,0,2000),Q))P=H.ImpactPoint;
        V.Add(GetActorTransform().InverseTransformPosition(P+FVector(0,0,2)));N.Add(FVector::UpVector);UV.Add(FVector2D(float(K)/128,Edge));
    }
    for(int32 K=0;K<128;++K){const int32 A=K*2;I.Append({A,A+2,A+1,A+1,A+2,A+3});}
    Warning->CreateMeshSection_LinearColor(0,V,I,N,UV,TArray<FLinearColor>(),TArray<FProcMeshTangent>(),false);
    if(auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_ArenaFX.M_ArenaFX")))
    {auto* M=UMaterialInstanceDynamic::Create(Base,this);M->SetVectorParameterValue(TEXT("Color"),FLinearColor(1.8f,.075f,.009f));Warning->SetMaterial(0,M);}
}
FVector ACRMeteorEvent::FindLandingPoint(UWorld* W,const FVector& Requested)
{
    for(TActorIterator<ACRBowl> It(W);It;++It)
    {
        auto* Bowl=*It;FVector Local=Bowl->GetActorTransform().InverseTransformPosition(Requested);
        TArray<FVector> Candidates;Candidates.Add(Local);
        for(int32 Ring=1;Ring<=4;++Ring)for(int32 K=0;K<12;++K){const float A=K*2*PI/12;Candidates.Add(Local+FVector(FMath::Cos(A),FMath::Sin(A),0)*(Ring*750.f));}
        Candidates.Append({FVector(0,0,0),FVector(0,2700,0),FVector(3200,0,0)});
        for(FVector P:Candidates)
        {
            if(ACRBowl::BoundaryDistance(P)>-3600)continue;
            bool Water=false;for(int K=0;K<ACRBowl::PuddleCount();++K)if(FVector::Dist2D(P,ACRBowl::PuddleCentre(K))<1650){Water=true;break;}if(Water)continue;
            P=Bowl->GetActorTransform().TransformPosition(P);FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(MeteorLanding),true);
            if(Bowl->TraceSurface(H,P+FVector(0,0,5000),P-FVector(0,0,5000),Q))return H.ImpactPoint;
        }
        Local=ACRBowl::ClampToArena(Local,4000);Local.Z=ACRBowl::HeightAt(Local);return Bowl->GetActorTransform().TransformPosition(Local);
    }
    FHitResult H;FCollisionQueryParams Q;
    if(W->LineTraceSingleByObjectType(H,Requested+FVector(0,0,5000),Requested-FVector(0,0,5000),FCollisionObjectQueryParams(ECC_WorldStatic),Q))return H.ImpactPoint;
    return Requested;
}
void ACRMeteorEvent::Impact()
{
    if(bImpacted)return;bImpacted=true;
    for(TActorIterator<ACRBowl> It(GetWorld());It;++It)It->AddMeteorCrater(ImpactPoint);
    for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)
    {
        auto* Car=*It;const float D=FVector::Dist(Car->GetActorLocation(),ImpactPoint);
        if(D>1150||Car->Health<=0||Car->IsPhasing())continue;
        const float Power=1-FMath::Clamp(D/1150.f,0.f,1.f);
        if(Car->UsesRigidBody()&&Car->Collision->IsSimulatingPhysics()&&ServerClock(this)>=Car->ShieldUntil)
        {Car->bCoasting=true;Car->Collision->SetEnableGravity(true);Car->Collision->WakeAllRigidBodies();Car->Collision->AddImpulse((FVector::VectorPlaneProject(Car->GetActorLocation()-ImpactPoint,FVector::UpVector).GetSafeNormal()*400+FVector(0,0,115))*Power*Car->Collision->GetMass());}
        Car->Damage(65*Power,ImpactPoint);
    }
    for(TActorIterator<ACRDriver> It(GetWorld());It;++It)if(!It->bDead&&!It->Vehicle)
    {const float D=FVector::Dist(It->GetActorLocation(),ImpactPoint);if(D<1000)It->Hurt(80*(1-D/1000),TEXT("Удар метеорита"));}
    ACRDestructibleProp::Blast(GetWorld(),ImpactPoint+FVector(0,0,100),1200,65,this);
    for(TActorIterator<ACRTrackProp> It(GetWorld());It;++It)
    {
        const float Distance=FVector::Dist(It->GetActorLocation(),ImpactPoint);if(Distance>1300||!It->Body->IsSimulatingPhysics())continue;
        It->Body->WakeAllRigidBodies();It->Body->AddImpulse(((It->GetActorLocation()-ImpactPoint).GetSafeNormal2D()*480+FVector(0,0,210))*It->Body->GetMass()*(1-Distance/1400));It->ForceNetUpdate();
    }
    ForceNetUpdate();UE_LOG(LogTemp,Display,TEXT("CR_METEOR_IMPACT point=%s"),*ImpactPoint.ToString());
}
void ACRMeteorEvent::SpawnBoss()
{
    bBossAttempted=true;
    if(auto* Encounter=GetWorld()->GetSubsystem<UCRBossEncounter>();Encounter&&Encounter->LivingBoss())return;
    FVector Floor=ImpactPoint;
    for(TActorIterator<ACRBowl> It(GetWorld());It;++It)
    {FHitResult H;FCollisionQueryParams Q;if(It->TraceSurface(H,Floor+FVector(0,0,1000),Floor-FVector(0,0,1200),Q)){Floor=H.ImpactPoint;break;}}
    const FTransform T(FRotator::ZeroRotator,Floor+FVector(0,0,230));
    auto* Boss=GetWorld()->SpawnActorDeferred<ACRMeteorBoss>(ACRMeteorBoss::StaticClass(),T,this,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if(Boss)
    {
        Boss->RiseFloor=Floor;Boss->RiseStartedAt=ImpactTime+CRMeteor::RiseDelay;Boss->ProtectedUntil=Boss->RiseStartedAt+CRMeteor::RiseDuration+.2f;
        Boss->StaggerUntil=Boss->ProtectedUntil;Boss->FinishSpawning(T);SpawnedBoss=Boss;ForceNetUpdate();
        UE_LOG(LogTemp,Display,TEXT("CR_METEOR_BOSS_EMERGING floor=%s"),*Floor.ToString());
    }
}
void ACRMeteorEvent::ImpactVisuals()
{
    bImpactVisuals=true;if(GetNetMode()==NM_DedicatedServer)return;
    ACRPolishFX::MeteorImpact(GetWorld(),ImpactPoint);
    FRandomStream R(913);
    for(int32 K=0;K<16;++K)
    {
        auto* P=NewObject<UProceduralMeshComponent>(this);P->SetupAttachment(RootComponent);P->RegisterComponent();
        const float Size=R.FRandRange(25,68);BuildStone(P,Size,100+K,10,7);Fragments.Add(P);
        const float A=K*2*PI/16;const FVector Out(FMath::Cos(A),FMath::Sin(A),0);
        FDebrisState State;State.Radius=Size*.94f;State.Position=ImpactPoint+FVector(0,0,Size+65)+Out*R.FRandRange(50,160);
        State.Velocity=Out*R.FRandRange(280,680)+FVector(0,0,R.FRandRange(450,880))
            +FVector::VectorPlaneProject(CRMeteor::FlightVelocity(1),FVector::UpVector)*.16f;
        State.Rotation=FRotator(K*27,K*71,K*29);State.Spin=FRotator(R.FRandRange(-140,140),R.FRandRange(-190,190),R.FRandRange(-160,160));
        FragmentStates.Add(State);
    }
}
void ACRMeteorEvent::UpdateDebris(float Age)
{
    constexpr float Step=1.f/120;
    const float Target=FMath::Clamp(Age,0.f,8.f);
    // Fixed substeps produce the same ballistic path at 30/60/120 render FPS.
    while(FragmentSimulatedAge+Step<=Target)
    {
        for(auto& S:FragmentStates)
        {
            if(S.bResting)continue;
            const FVector End=S.Position+S.Velocity*Step-FVector(0,0,490*Step*Step);
            S.Velocity.Z-=980*Step;
            FHitResult Hit;FCollisionQueryParams Q(SCENE_QUERY_STAT(MeteorDebris),true,this);
            if(GetWorld()->SweepSingleByObjectType(Hit,S.Position,End,FQuat::Identity,FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionShape::MakeSphere(S.Radius),Q))
            {
                S.Position=Hit.Location+Hit.ImpactNormal*.6f;S.Velocity=CRMeteor::DebrisBounce(S.Velocity,Hit.ImpactNormal);S.Spin*=.43f;++S.Contacts;
                if(Hit.ImpactNormal.Z>.4f&&(S.Velocity.SizeSquared()<FMath::Square(95.f)||S.Contacts>=4))
                {S.bResting=true;S.Velocity=FVector::ZeroVector;S.Spin=FRotator::ZeroRotator;}
            }
            else S.Position=End;
            S.Rotation+=S.Spin*Step;
        }
        FragmentSimulatedAge+=Step;
    }
    for(int32 K=0;K<Fragments.Num();++K)
    {
        const auto& S=FragmentStates[K];Fragments[K]->SetWorldLocationAndRotation(S.Position,S.Rotation);
        Fragments[K]->SetWorldScale3D(FVector(FMath::Clamp((11-Age)/3.f,0.f,1.f)));
        if(auto* M=Cast<UMaterialInstanceDynamic>(Fragments[K]->GetMaterial(0)))M->SetScalarParameterValue(TEXT("HeatLevel"),FMath::Max(.025f,FMath::Exp(-Age*.38f)));
    }
}
void ACRMeteorEvent::Tick(float Delta)
{
    Super::Tick(Delta);const float Now=ServerClock(this),Age=Now-ImpactTime;
    if(ImpactTime<=0){Rock->SetVisibility(false);ConceptRock->SetVisibility(false);Glow->SetVisibility(false);Warning->SetVisibility(false);return;}
    const auto* State=GetWorld()->GetGameState<ACRGameState>();
    if(HasAuthority()&&State&&(State->bOver||State->bLobby||State->bWaitingForHost)){Destroy();return;}
    if(HasAuthority()&&Age>=0)
    {Impact();if(Age>=CRMeteor::RiseDelay&&!bBossAttempted)SpawnBoss();}
    if(GetNetMode()==NM_DedicatedServer)return;
    const bool Flying=Age>=-CRMeteor::FlightSeconds&&Age<0,Imported=ConceptRock->GetStaticMesh()!=nullptr;
    Rock->SetVisibility(Flying&&!Imported);ConceptRock->SetVisibility(Flying&&Imported);Glow->SetVisibility((Flying||Age>=0)&&Age<.45f);Warning->SetVisibility(Age<0);for(auto& Chip:FlightChips)Chip->SetVisibility(Flying);
    if(Age<0)
    {
        if(!Warning->GetNumSections())BuildWarning();
        if(auto* M=Cast<UMaterialInstanceDynamic>(Warning->GetMaterial(0)))M->SetScalarParameterValue(TEXT("Opacity"),.45f+.3f*FMath::Square(FMath::Sin(Age*7)));
        if(!Flying)return;
        const float FlightStart=ImpactTime-CRMeteor::FlightSeconds,Progress=(Now-FlightStart)/CRMeteor::FlightSeconds;
        const FVector P=CRMeteor::FlightPosition(ImpactPoint,Progress),Direction=CRMeteor::FlightVelocity(Progress).GetSafeNormal();
        FRotator Rotation=Direction.Rotation();Rotation.Roll=-18+(Now-FlightStart)*4;
        Rock->SetWorldLocationAndRotation(P,Rotation);ConceptRock->SetWorldLocationAndRotation(P,Rotation);Glow->SetWorldLocation(P+Direction*420);
        if(auto* M=Cast<UMaterialInstanceDynamic>(Imported?ConceptRock->GetMaterial(0):Rock->GetMaterial(0)))
        {
            // Heat remains on the lower leading face while the stone slowly rolls.
            const FVector Axis=Rotation.UnrotateVector((Direction*.18f-FVector::UpVector*.82f).GetSafeNormal());
            M->SetVectorParameterValue(TEXT("HeatAxis"),FLinearColor(Axis.X,Axis.Y,Axis.Z,0));
        }
        const FVector Side=FVector::CrossProduct(Direction,FVector::UpVector).GetSafeNormal(),Up=FVector::CrossProduct(Side,Direction);
        for(int32 K=0;K<FlightChips.Num();++K)
        {
            const float AgeOfChip=FMath::Fmod(Now-FlightStart+K*.173f,1.35f),A=K*2.399f,Spread=330+AgeOfChip*190;
            const float Earlier=(Now-FlightStart-AgeOfChip*.65f)/CRMeteor::FlightSeconds;
            const FVector Trail=CRMeteor::FlightPosition(ImpactPoint,Earlier);
            FlightChips[K]->SetWorldLocationAndRotation(Trail-Direction*160+Side*FMath::Cos(A)*Spread+Up*FMath::Sin(A)*Spread-FVector(0,0,90*AgeOfChip*AgeOfChip),FRotator(Now*46+K*21,Now*59,K*47));
            FlightChips[K]->SetWorldScale3D(FVector(FMath::Min(FMath::Clamp(AgeOfChip/.12f,0.f,1.f),FMath::Clamp((1.35f-AgeOfChip)/.25f,0.f,1.f))));
        }
        if(NextTrail<=0||NextTrail<Now-.15f)NextTrail=Now;
        for(int32 K=0;K<4&&Now>=NextTrail;++K)
        {const float T=(NextTrail-FlightStart)/CRMeteor::FlightSeconds;ACRPolishFX::MeteorTrail(GetWorld(),CRMeteor::FlightPosition(ImpactPoint,T),-CRMeteor::FlightVelocity(T).GetSafeNormal());NextTrail+=1.f/24;}
    }
    else
    {
        if(!bImpactVisuals){if(Age<1.5f)ImpactVisuals();else bImpactVisuals=true;}
        Glow->SetWorldLocation(ImpactPoint+FVector(0,0,190));Glow->SetIntensity(90000*FMath::Max(0.f,1-Age/.45f));
        UpdateDebris(Age);
    }
}
void ACRMeteorEvent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME(ACRMeteorEvent,ImpactPoint);DOREPLIFETIME(ACRMeteorEvent,StartedAt);DOREPLIFETIME(ACRMeteorEvent,ImpactTime);DOREPLIFETIME(ACRMeteorEvent,bImpacted);DOREPLIFETIME(ACRMeteorEvent,SpawnedBoss);}

ACRMeteorBoss::ACRMeteorBoss(const FObjectInitializer& Initializer):Super(Initializer)
{bMeteorMonster=true;HumanHealth=CRMeteor::BossHealth;Tags.Add(TEXT("CR_MeteorMonster"));Tags.Add(TEXT("CR_MeteorBoss"));bAlwaysRelevant=true;}
bool ACRMeteorBoss::IsEmerging() const{return RiseStartedAt>0&&ServerClock(this)<RiseStartedAt+CRMeteor::RiseDuration;}
void ACRMeteorBoss::BeginPlay()
{
    Super::BeginPlay();RefreshMeteorScale();
    if(IsEmerging()){GetCharacterMovement()->DisableMovement();GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);}
}
void ACRMeteorBoss::Tick(float Delta)
{
    if(HasAuthority()&&bDead)if(auto* Encounter=GetWorld()->GetSubsystem<UCRBossEncounter>())Encounter->Defeated(this);
    if(RiseStartedAt<=0){GetMesh()->SetVisibility(false);return;}
    if(IsEmerging())
    {
        GetMesh()->SetVisibility(true);const float T=FMath::Clamp((ServerClock(this)-RiseStartedAt)/CRMeteor::RiseDuration,0.f,1.f),Ease=T*T*(3-2*T);
        GetCharacterMovement()->DisableMovement();GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if(auto* AI=Cast<AAIController>(GetController()))AI->StopMovement();
        const float Half=GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        SetActorLocation(RiseFloor+FVector(0,0,Half+4-(1-Ease)*Half*2.15f),false,nullptr,ETeleportType::TeleportPhysics);
        GetMesh()->SetRelativeRotation(FRotator(-28*(1-Ease),-90,0));return;
    }
    if(!bReleased)
    {
        bReleased=true;GetMesh()->SetVisibility(true);GetMesh()->SetRelativeRotation(FRotator(0,-90,0));
        GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        if(HasAuthority()){ForceNetUpdate();UE_LOG(LogTemp,Display,TEXT("CR_METEOR_BOSS_READY"));}
    }
    Super::Tick(Delta);TickBossCombat(Delta);
}
void ACRMeteorBoss::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME(ACRMeteorBoss,RiseStartedAt);DOREPLIFETIME(ACRMeteorBoss,RiseFloor);DOREPLIFETIME(ACRMeteorBoss,BossAction);DOREPLIFETIME(ACRMeteorBoss,BossActionStarted);DOREPLIFETIME(ACRMeteorBoss,BossStrikeAt);DOREPLIFETIME(ACRMeteorBoss,BossActionEnds);DOREPLIFETIME(ACRMeteorBoss,BossAim);DOREPLIFETIME(ACRMeteorBoss,BossOrigin);}
