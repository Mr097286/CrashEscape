#include "CRPolishFX.h"
#include "Foundry/CRFoundryRoad.h"
#include "CRDerbyTraces.h"
#include "CRPhysicsAudio.h"
#include "CRGameplayExperiments.h"
#include "CRBowl.h"
#include "CRConceptBowl.h"
#include "CRConceptRoute.h"
#include "CRGame.h"
#include "CRArenaFeatures.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "EngineUtils.h"
#include "UObject/ConstructorHelpers.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

namespace
{
// Weak keys and values do not retain PIE/test worlds or actors across travel.
TMap<TWeakObjectPtr<UWorld>,TWeakObjectPtr<ACRPolishFX>> WorldFX;

// Fixed topology for a hot jet, its sheath, the pressure wake and the port.
// The two-sided additive material supports a separate colour and opacity
// at each vertex. None of the strips consume impact or tyre particle slots.
constexpr int32 NitroRows=11,NitroCols=7,NitroStrips=4,NitroPortLimit=10;
constexpr int32 NitroVerticesPerPort=NitroRows*NitroCols*NitroStrips;

// Hand off the same segment just once as it leaves the live FX pool.
template <typename T>
void RetireSkid(ACRPolishFX& FX,const T& P)
{
    if(P.Kind!=ACRPolishFX::Skid||P.Opacity<.28f)return;
    if(auto* History=FX.GetWorld()->GetSubsystem<UCRDerbyTraces>())
        History->Skid(*FX.FXLayers[ACRPolishFX::Skid],P.Position,P.Rotation,P.Size,P.Opacity);
}
}

ACRPolishFX::ACRPolishFX()
{
    Particles.Reserve(Budget);RecentContacts.Reserve(48);Arcs.Reserve(8);
    for(int32 Layer=0;Layer<Count;++Layer)
    {
        FrameTransforms[Layer].Reserve(96);
        FrameCustomData[Layer].Reserve(192);
    }
    ContactChips.Reserve(ContactBudget);
    NewLayerInstances.Reserve(96);
    PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.bStartWithTickEnabled=false;SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("FXRoot")));
    // Sample the final chassis pose after Chaos sync, including at low FPS.
    PrimaryActorTick.TickGroup=TG_PostPhysics;
    JetMesh=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("NitroPlumes"));
    JetMesh->SetupAttachment(RootComponent);
    JetMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    JetMesh->SetGenerateOverlapEvents(false);
    JetMesh->SetCanEverAffectNavigation(false);
    JetMesh->SetCastShadow(false);
    JetMesh->SetReceivesDecals(false);
    JetMesh->SetVisibleInRayTracing(false);
    JetMesh->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> JetGlow(TEXT("/Game/Foundry/Scenery/M_Glow.M_Glow"));
    JetMesh->SetMaterial(0,JetGlow.Object);
    BlastLight=CreateDefaultSubobject<UPointLightComponent>(TEXT("FuelFlash"));BlastLight->SetupAttachment(RootComponent);
    BlastLight->SetMobility(EComponentMobility::Movable);BlastLight->SetCastShadows(false);BlastLight->SetIntensity(0);
    BlastLight->SetLightColor(FLinearColor(1.f,.48f,.12f));BlastLight->SetAttenuationRadius(700);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere")),Cube(TEXT("/Engine/BasicShapes/Cube.Cube")),Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
    for(int32 i=0;i<Count;++i)
    {
        auto* C=CreateDefaultSubobject<UInstancedStaticMeshComponent>(*FString::Printf(TEXT("FXLayer%d"),i));C->SetupAttachment(RootComponent);
        C->SetStaticMesh(i==Smoke||i==Dust||i==Skid||i==Fire||i==Ring||i==MudTrack||i==MeteorFire||i==MeteorSmoke?Plane.Object:i==Spark||i==Electric||i==Portal?Cube.Object:Sphere.Object);C->SetMobility(EComponentMobility::Movable);C->SetCollisionEnabled(ECollisionEnabled::NoCollision);C->SetGenerateOverlapEvents(false);C->SetCanEverAffectNavigation(false);C->SetCastShadow(false);C->SetNumCustomDataFloats(2);FXLayers.Add(C);
    }
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> ContactMetal(TEXT("/Game/Prototype/FX/M_ContactMetal.M_ContactMetal"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> ContactPlastic(TEXT("/Game/Prototype/FX/M_ContactPlastic.M_ContactPlastic"));
    for(int32 Layer=0;Layer<2;++Layer)
    {
        auto* C=CreateDefaultSubobject<UInstancedStaticMeshComponent>(Layer==0?TEXT("MetalContactChips"):TEXT("PlasticContactChips"));
        ContactLayers[Layer]=C;
        C->SetupAttachment(RootComponent);
        C->SetStaticMesh(Cube.Object);
        C->SetMaterial(0,Layer==0?ContactMetal.Object:ContactPlastic.Object);
        C->SetMobility(EComponentMobility::Movable);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetGenerateOverlapEvents(false);
        C->SetCanEverAffectNavigation(false);
        C->SetCastShadow(false);
        C->SetNumCustomDataFloats(1);
        ContactTransforms[Layer].Reserve(ContactBudget);
        ContactFade[Layer].Reserve(ContactBudget);
    }
}
void ACRPolishFX::BeginPlay()
{
    Super::BeginPlay();const TCHAR* Names[]={TEXT("Smoke"),TEXT("Dust"),TEXT("Spark"),TEXT("Fire"),TEXT("Water"),TEXT("Skid"),TEXT("Electric"),TEXT("Ring"),TEXT("Portal"),TEXT("MudTrack"),TEXT("MeteorFire"),TEXT("MeteorSmoke")};
    for(int32 i=0;i<Count;++i)
    {
        const bool Toon=i==Smoke||i==Dust||i==Spark||i==Fire||i==MeteorFire||i==MeteorSmoke;
        const FString MaterialName=FString::Printf(TEXT("M_FX%s%s"),Names[i],Toon?TEXT("Toon"):TEXT(""));
        auto* Material=LoadObject<UMaterialInterface>(nullptr,*(TEXT("/Game/Prototype/FX/")+MaterialName+TEXT(".")+MaterialName));
        if(!Material)Material=LoadObject<UMaterialInterface>(nullptr,*FString::Printf(TEXT("/Game/Prototype/FX/M_FX%s.M_FX%s"),Names[i],Names[i]));
        FXLayers[i]->SetMaterial(0,Material);
        // Warm both the shader and the instance capacity for a full impact
        // before the first short-lived spray is requested.
        NewLayerInstances.Init(FTransform(FQuat::Identity,FVector::ZeroVector,FVector::ZeroVector),i==Spark?32:i==Dust?12:i==MeteorFire?28:i==MeteorSmoke?19:1);
        FXLayers[i]->AddInstances(NewLayerInstances,false,false,false);
        FXLayers[i]->SetCustomDataValue(0,0,0.f,true);
    }
    // Prepare the common shard burst before the first contact.
    TArray<FTransform> HiddenChips;
    HiddenChips.Init(FTransform(FQuat::Identity,FVector::ZeroVector,FVector::ZeroVector),8);
    for(auto* Layer: {ContactLayers[0].Get(),ContactLayers[1].Get()})
        Layer->AddInstances(HiddenChips,false,false,false);
    LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Impacts/M_RocketScar.M_RocketScar"));
    for(TActorIterator<AActor> It(GetWorld());It;++It)
    {
        TArray<UStaticMeshComponent*> Meshes;It->GetComponents(Meshes);
        for(auto* M:Meshes)if(M->GetStaticMesh())
        {
            const bool IsPuddle=M->GetStaticMesh()->GetName().Contains(TEXT("Puddle"))||M->GetName().Contains(TEXT("Puddle"));if(!IsPuddle)continue;
            const auto B=M->GetStaticMesh()->GetBounds();
            auto AddPuddle=[&](const FTransform& T){Puddles.Add({T,B.Origin,B.BoxExtent*FVector(.58,.58,1)});};
            if(auto* Instances=Cast<UInstancedStaticMeshComponent>(M)){for(int32 i=0;i<Instances->GetInstanceCount();++i){FTransform T;Instances->GetInstanceTransform(i,T,true);AddPuddle(T);}}
            else AddPuddle(M->GetComponentTransform());
        }
    }
}
bool ACRPolishFX::NearView(UWorld* W,const FVector& P,float Distance)
{
    if(!W||W->GetNetMode()==NM_DedicatedServer)return false;
    auto* PC=W->GetFirstPlayerController();if(!PC)return false;FVector Eye;FRotator R;PC->GetPlayerViewPoint(Eye,R);return FVector::DistSquared(Eye,P)<FMath::Square(Distance);
}
ACRPolishFX* ACRPolishFX::Get(UWorld* W)
{
    if(!W||W->GetNetMode()==NM_DedicatedServer)return nullptr;
    if(const auto* Cached=WorldFX.Find(W);Cached&&Cached->IsValid()&&!Cached->Get()->IsActorBeingDestroyed())return Cached->Get();
    for(auto It=WorldFX.CreateIterator();It;++It)if(!It.Key().IsValid()||!It.Value().IsValid())It.RemoveCurrent();
    for(TActorIterator<ACRPolishFX> It(W);It;++It)if(!It->IsActorBeingDestroyed()){WorldFX.Add(W,*It);return *It;}
    auto* FX=W->SpawnActor<ACRPolishFX>();if(FX)WorldFX.Add(W,FX);return FX;
}
void ACRPolishFX::EndPlay(const EEndPlayReason::Type Reason)
{
    if(const auto* Cached=WorldFX.Find(GetWorld());Cached&&Cached->Get()==this)WorldFX.Remove(GetWorld());
    Super::EndPlay(Reason);
}
bool ACRPolishFX::Wet(const FVector& P) const
{
    if(!CRConceptBowl::IsActive(GetWorld())&&ACRBowl::IsWaterAt(P))return true;
    for(TActorIterator<ACRConceptRoute> It(GetWorld());It;++It)if(It->bDirt&&It->ContainsWater(P))return true;
    for(const auto& WaterPlane:Puddles){const FVector Q=WaterPlane.Frame.InverseTransformPosition(P)-WaterPlane.Center;const FVector E=WaterPlane.Extent;if(FMath::Abs(Q.Z)<E.Z+100&&FMath::Square(Q.X/FMath::Max(1.,E.X))+FMath::Square(Q.Y/FMath::Max(1.,E.Y))<1)return true;}return false;
}
void ACRPolishFX::Add(EKind K,const FVector& P,const FVector& V,const FVector& Size,float Life,float Growth,float Gravity,const FQuat& Rotation,float Opacity)
{
    const bool Track=K==Skid||K==MudTrack;
    if(MarkCount>0&&((Track&&MarkCount>=240)||(!Track&&Particles.Num()>=Budget)))
    {
        int32 Oldest=INDEX_NONE;float Age=-1;
        for(int32 I=0;I<Particles.Num();++I)if((Particles[I].Kind==Skid||Particles[I].Kind==MudTrack)&&Particles[I].Age>Age){Age=Particles[I].Age;Oldest=I;}
        if(Oldest!=INDEX_NONE)
        {
            RetireSkid(*this,Particles[Oldest]);
            Particles.RemoveAtSwap(Oldest,EAllowShrinking::No);
            --MarkCount;
        }
    }
    if(Particles.Num()>=Budget)return;FBit B;B.Kind=K;B.Position=P;B.Velocity=V;B.Size=Size;B.Life=Life;B.Growth=Growth;B.Gravity=Gravity;B.Rotation=Rotation;B.Opacity=Opacity;Particles.Add(B);
    if(Track)++MarkCount;SetActorTickEnabled(true);
}
void ACRPolishFX::ReserveBurst(int32 Slots)
{
    // Reclaim in bounded passes rather than rescanning the entire pool per
    // new spark. Keep short flashes and recently emitted streaks until last.
    const int32 Target=FMath::Max(0,Budget-Slots);
    if(Particles.Num()<=Target)return;
    for(int32 Pass=0;Pass<4&&Particles.Num()>Target;++Pass)
    {
        for(int32 I=0;I<Particles.Num()&&Particles.Num()>Target;)
        {
            const auto& P=Particles[I];
            const bool Mark=P.Kind==Skid||P.Kind==MudTrack;
            const bool Cloud=P.Kind==Smoke||P.Kind==MeteorSmoke||P.Kind==Dust;
            const int32 Priority=Mark?0:Cloud?1:P.Age>=P.Life*.55f?2:3;
            if(Priority>Pass){++I;continue;}
            if(Mark){RetireSkid(*this,P);--MarkCount;}
            Particles.RemoveAtSwap(I,EAllowShrinking::No);
        }
    }
}
void ACRPolishFX::Trail(UWorld* W,const FVector& P,const FVector& V,EKind K,float Size)
{
    if(!NearView(W,P,4500))return;auto* F=Get(W);if(!F)return;
    const FVector Jitter=F->Random.VRand()*12;
    if(K==Smoke)F->Add(K,P+(Size<.15f?Jitter*.2f:Jitter),V+FVector(0,0,52),FVector(85*Size),Size<.15f?.65f:2.8f,Size<.15f?12.f:65.f);
    if(K==MeteorSmoke)F->Add(K,P+Jitter*.65f,V+Jitter*2.f,FVector(88*Size),1.8f+Size*.75f,25+Size*30,0,FQuat::Identity,.54f+FMath::Min(.24f,Size*.22f));
    if(K==Dust)F->Add(K,P+Jitter,V+FVector(0,0,28),FVector(110*Size,70*Size,1),1.25f,65);
    if(K==Fire)F->Add(K,P,V,FVector(65*Size,38*Size,1),.16f,15);
    if(K==MeteorFire)F->Add(K,P+Jitter*.4f,V,FVector(135*Size,60*Size,1),.36f,35,0,FQuat::Identity,.8f);
    if(K==Spark)F->Add(K,P,V+F->Random.VRand()*65,FVector(20,3,3)*Size,.30f,0,140);
    if(K==Electric)
    {
        FVector A=P+Jitter;
        const FVector Along=F->Random.VRand();
        for(int I=0;I<5;++I)
        {
            const FVector B=A+Along*(22*Size)+F->Random.VRand()*(12*Size),Line=B-A;
            F->Add(K,(A+B)*.5,Line.GetSafeNormal()*4,FVector(Line.Size(),1.8*Size,1.8*Size),.15f,0,0,Line.Rotation().Quaternion(),.9f);A=B;
        }
    }
    if(K==Water)for(int32 i=0;i<3;++i)F->Add(K,P,V+F->Random.VRand()*100+FVector(0,0,160),FVector(5,5,14)*Size,.6f,0,550);
}
void ACRPolishFX::MeteorTrail(UWorld* W,const FVector& P,const FVector& Behind)
{
    if(!NearView(W,P,24000))return;auto* F=Get(W);if(!F)return;auto& R=F->Random;
    const FVector Side=FVector::CrossProduct(Behind,FVector::UpVector).GetSafeNormal(),Up=FVector::CrossProduct(Side,Behind);
    for(int K=0;K<5;++K)
    {
        const float A=R.FRandRange(0,2*PI);const FVector Radial=Side*FMath::Cos(A)+Up*FMath::Sin(A);
        // Flames start on the hot rock's shoulder and peel backwards, without a detached jet.
        const FVector At=P+Behind*(-170+K*235)+Radial*R.FRandRange(300,410);
        F->Add(MeteorFire,At,Behind*R.FRandRange(600,1150)+Radial*85,FVector(R.FRandRange(430,860),K<3?R.FRandRange(140,300):R.FRandRange(310,480),1),R.FRandRange(.32f,.55f),100,0,FQuat::Identity,.72f);
    }
    for(int K=0;K<1;++K)
    {
        const float Time=W->GetTimeSeconds();
        const FVector J=Side*(FMath::Sin(Time*3.7f)*290+R.FRandRange(-260,260))+Up*(FMath::Sin(Time*5.1f)*230+R.FRandRange(-200,200));
        const FVector At=P+Behind*R.FRandRange(1050,1500)+J;
        F->Add(MeteorSmoke,At,Behind*R.FRandRange(40,150)+J*.35f+FVector(0,0,90),FVector(R.FRandRange(600,1020)),R.FRandRange(2.8f,3.5f),R.FRandRange(240,370),0,FQuat::Identity,.86f);
    }
    for(int K=0;K<3;++K)
    {const FVector V=Behind*R.FRandRange(650,1250)+R.VRand()*250;F->Add(Spark,P+Behind*R.FRandRange(100,650)+R.VRand()*380,V,FVector(65,5,5),1.f,0,70);}
}
void ACRPolishFX::MeteorImpact(UWorld* W,const FVector& P)
{
    if(!NearView(W,P,24000))return;auto* F=Get(W);if(!F)return;auto& R=F->Random;
    F->Add(Ring,P+FVector(0,0,20),FVector::ZeroVector,FVector(700),.7f,2400,0,FQuat::Identity,.9f);
    for(int K=0;K<18;++K)
    {
        const float A=K*2*PI/18;const FVector Out(FMath::Cos(A),FMath::Sin(A),0);
        F->Add(Dust,P+Out*320+FVector(0,0,35),Out*R.FRandRange(250,450)+FVector(0,0,60),FVector(280),1.6f,130,0,FQuat::Identity,.65f);
        F->Add(MeteorSmoke,P+Out*520+FVector(0,0,60),Out*100+FVector(0,0,R.FRandRange(60,130)),FVector(280),3.4f,100,0,FQuat::Identity,.26f);
        F->Add(MeteorFire,P+Out*160+FVector(0,0,80),Out*130+FVector(0,0,120),FVector(350),.7f,150);
        F->Add(Spark,P+FVector(0,0,150),Out*R.FRandRange(450,950)+FVector(0,0,400),FVector(40,4,4),1.2f,0,650);
    }
    ACRFeedback::Sound(W,P,TEXT("/Game/Audio/FX/SW_Explosion.SW_Explosion"),1.5f);
    ACRFeedback::Sound(W,P,TEXT("/Game/Audio/FX/SW_Impact.SW_Impact"),1.f);
}
void ACRPolishFX::Mark(const FVector& A,const FVector& B,const FVector& N,float Width,float Strength,bool Dirt)
{
    const FVector D=B-A;if(D.SizeSquared()<16||D.SizeSquared()>FMath::Square(280.f))return;
    // A long chord across a curved ramp floats above its visible road. Project
    // short pieces onto the render triangles, and stop marks across a drop.
    const int Pieces=FMath::CeilToInt(D.Size()/30.f);
    FCollisionQueryParams Q(SCENE_QUERY_STAT(TyreMarkSurface),true,this);
    for(int I=0;I<Pieces;++I)
    {
        const FVector Mid=FMath::Lerp(A,B,(I+.5f)/Pieces);FHitResult H;
        if(!GetWorld()->LineTraceSingleByObjectType(H,Mid+FVector(0,0,35),Mid-FVector(0,0,35),FCollisionObjectQueryParams(ECC_WorldStatic),Q)||H.ImpactNormal.Z<.4f)continue;
        const FVector Along=FVector::VectorPlaneProject(D,H.ImpactNormal).GetSafeNormal();
        Add(Dirt?MudTrack:Skid,H.ImpactPoint+H.ImpactNormal*.3,FVector::ZeroVector,FVector(D.Size()/Pieces+1,Width,1),18,0,0,FRotationMatrix::MakeFromXZ(Along,H.ImpactNormal).ToQuat(),FMath::Clamp(Strength,.1f,1.f));
    }
}
void ACRPolishFX::Magnet(UWorld* W,AActor* Source,AActor* Target)
{
    if(!Source||!Target||!NearView(W,Source->GetActorLocation()))return;auto* F=Get(W);if(F&&F->Arcs.Num()<8){F->Arcs.Add({Source,Target,0});F->SetActorTickEnabled(true);}
}
void ACRPolishFX::Burst(UWorld* W,const FVector& P,EEvent Event,float Strength,const FVector& Normal)
{
    if(!NearView(W,P))return;auto* F=Get(W);if(!F)return;const float S=FMath::Clamp(Strength,.2f,2.f);auto& R=F->Random;
    if(Event==FuelBurst)
    {
        // Fuel has a rising narrow core above a low skirt. Stagger the
        // embers, flame and soot so the road becomes visible again first.
        F->ReserveBurst(53);
        F->BlastLightLeft=.18f;F->BlastLightPeak=44000*S;F->bNewBlastLight=true;
        F->BlastLight->SetWorldLocation(P+FVector(0,0,72));F->BlastLight->SetAttenuationRadius(730*S);
        F->BlastLight->SetIntensity(F->BlastLightPeak);
        F->Add(Fire,P,FVector(0,0,125),FVector(302*S),.18f,565);
        for(int I=0;I<16;++I)
        {
            const float A=(I+R.FRandRange(-.21f,.21f))*PI/8;
            const FVector Side(FMath::Cos(A),FMath::Sin(A),0);
            const bool Jet=I%2!=0;
            F->Add(MeteorFire,P+Side*(Jet?18:57),Side*(Jet?89:209)+FVector(0,0,Jet?R.FRandRange(295,457):R.FRandRange(50,102)),
                Jet?FVector(317,171,1)*S:FVector(195,147,1)*S,Jet?1.14f:.68f,77,Jet?117:80,FQuat::Identity,.95f);
            if(Jet)F->Particles.Last().Age=-.026f*I;
            F->Add(Spark,P,Side*R.FRandRange(188,565)+FVector(0,0,R.FRandRange(256,694)),FVector(16,3,3),R.FRandRange(.52f,1.27f),0,892);
            if(I<12)
            {
                F->Add(MeteorSmoke,P+Side*38.,Side*72+FVector(57,15,R.FRandRange(172,243)),FVector(153*S),R.FRandRange(2.4f,3.8f),68,0,FQuat::Identity,.79f);
                F->Particles.Last().Age=-R.FRandRange(.18f,.74f);
            }
            if(I<8)
            {
                F->Add(MeteorFire,P+Side*82.-FVector(0,0,40),Side*14.+FVector(0,0,98),FVector(128,97,1),.85f,53,30,FQuat::Identity,.91f);
                F->Particles.Last().Age=-.27f-.17f*I;
            }
        }
        ACRFeedback::Sound(W,P,TEXT("/Game/Audio/FX/SW_Explosion.SW_Explosion"),.83f);
    }
    else if(Event==VehicleExplosion||Event==RocketBurst)
    {
        // Stage each puff in the local bounded pool. No timers outlive a match.
        const bool Wreck=Event==VehicleExplosion;
        F->ReserveBurst(Wreck?86:56);
        F->BlastLightLeft=.18f;F->BlastLightPeak=(Wreck?63000.f:36500.f)*S;F->bNewBlastLight=true;
        F->BlastLight->SetWorldLocation(P+FVector(0,0,85));F->BlastLight->SetAttenuationRadius((Wreck?880.f:610.f)*S);
        F->BlastLight->SetIntensity(F->BlastLightPeak);
        auto Delay=[F](float Seconds){F->Particles.Last().Age=-Seconds;};
        auto Radial=[&R](int I,int Count)
        {
            const float A=(I+R.FRandRange(-.3f,.3f))*2.f*PI/Count;
            return FVector(FMath::Cos(A),FMath::Sin(A),0.);
        };
        F->Add(Fire,P,FVector(0,0,82),FVector((Wreck?442:302)*S),Wreck?.23f:.13f,630);
        if(Wreck)
        {
            // Wide skirt over the body, then a rising roll and smaller tongues
            // against the charred chassis after the first flash has cleared.
            for(int I=0;I<13;++I)
            {
                const FVector Out=Radial(I,13);
                F->Add(MeteorFire,P+Out*(73*S)+FVector(0,0,R.FRandRange(-34,42)),
                    Out*(R.FRandRange(187,292)*S)+FVector(0,0,R.FRandRange(95,235)),
                    FVector(286*S,238*S,1),R.FRandRange(.59f,.88f),138*S,68,FQuat::Identity,.97f);
            }
            for(int I=0;I<9;++I)
            {
                const FVector Out=Radial(I,9);
                F->Add(MeteorFire,P+Out*(50*S),Out*R.FRandRange(85,148)+FVector(0,0,R.FRandRange(264,425)),
                    FVector(298*S,241*S,1),R.FRandRange(.81f,1.14f),109*S,115,FQuat::Identity,.94f);
                Delay(R.FRandRange(.055f,.19f));
            }
            for(int I=0;I<6;++I)
            {
                const FVector Out=Radial(I,6);
                F->Add(MeteorFire,P+Out*(93*S)-FVector(0,0,48),Out*27.+FVector(0,0,R.FRandRange(92,167)),
                    FVector(192*S,120*S,1),R.FRandRange(.76f,1.13f),34,43,FQuat::Identity,.91f);
                Delay(.32f+I*.111f);
            }
        }
        else
        {
            // A short, sharp radial star and a dusty expanding ring distinguish
            // a rocket ability from the rolling vehicle fireball.
            F->Add(Ring,P+FVector(0,0,5),FVector(0,0,17),FVector(65*S),.37f,1960*S,0,FQuat::Identity,.86f);
            for(int I=0;I<11;++I)
            {
                const FVector Out=Radial(I,11);
                F->Add(MeteorFire,P+Out*28.,Out*R.FRandRange(334,540)+FVector(0,0,R.FRandRange(90,310)),
                    FVector(R.FRandRange(177,274)*S,87*S,1),R.FRandRange(.29f,.49f),87,190,FQuat::Identity,.96f);
            }
        }
        const int Plumes=Wreck?19:9;
        for(int I=0;I<Plumes;++I)
        {
            const FVector Out=Radial(I,Plumes);
            const bool High=Wreck&&I%3!=0;
            const FVector Drift=Out*(High?112.:165.)+FVector(High?38.:12.,0,High?R.FRandRange(178,242):R.FRandRange(91,148));
            F->Add(MeteorSmoke,P+Out*(Wreck?98.:54.),Drift,FVector(R.FRandRange(139,222)*S),
                High?R.FRandRange(3.2f,4.0f):R.FRandRange(1.52f,2.4f),High?85.f:60.f,0,FQuat::Identity,High?.79f:.59f);
            Delay(High?R.FRandRange(.21f,.66f):R.FRandRange(.04f,.21f));
        }
        for(int I=0;I<(Wreck?26:21);++I)
        {
            const FVector V=R.VRand()*R.FRandRange(330,820)+FVector(0,0,290);
            F->Add(Spark,P,V,FVector(Wreck?23.:32.,2.2,2.2),R.FRandRange(.30f,.96f),0,835);
        }
        FHitResult H;
        if(W->LineTraceSingleByObjectType(H,P+FVector(0,0,20),P-FVector(0,0,350),FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams()))
            for(int I=0;I<12;++I)
            {
                const FVector Out=FVector::VectorPlaneProject(Radial(I,12),H.ImpactNormal).GetSafeNormal();
                F->Add(Dust,H.ImpactPoint+Out*53+H.ImpactNormal*24,Out*R.FRandRange(301,443)+H.ImpactNormal*69,
                    FVector((Wreck?120:95)*S),Wreck?1.32f:.94f,86,0,FQuat::Identity,.58f);
            }
        ACRFeedback::Sound(W,P,TEXT("/Game/Audio/FX/SW_Explosion.SW_Explosion"),Wreck?.95f:.8f);
    }
    else if(Event==FootPulse)
    {
        F->Add(Ring,P+FVector(0,0,5),FVector::ZeroVector,FVector(80),.38f,2400,0,FQuat::Identity,.8f);
        for(int i=0;i<18;++i)
        {
            const FVector Out(FMath::Cos(i*2*PI/18),FMath::Sin(i*2*PI/18),0);
            F->Add(Electric,P+Out*35+FVector(0,0,18),Out*950,FVector(30,2,2),.35f,0,0,Out.Rotation().Quaternion(),.8f);
            F->Add(Dust,P+Out*50,Out*230+FVector(0,0,20),FVector(40),.5f,70,0,FQuat::Identity,.25f);
        }
        ACRFeedback::Sound(W,P,TEXT("/Game/Audio/FX/SW_Shield.SW_Shield"),.6f);
    }
    else if(Event==Explosion)
    {
        F->ReserveBurst(48);
        F->Add(Fire,P,FVector::ZeroVector,FVector(230*S),.18f,420);
        F->Add(Ring,P+FVector(0,0,8),FVector::ZeroVector,FVector(120*S),.5f,1700,0,FQuat::Identity,.7f);
        for(int32 i=0;i<8;++i)F->Add(Fire,P+R.VRand()*45,R.VRand()*220+FVector(0,0,140),FVector(R.FRandRange(115,190)*S),R.FRandRange(.38f,.65f),140);
        for(int32 i=0;i<10;++i)F->Add(Smoke,P+R.VRand()*50,R.VRand()*95+FVector(0,0,125),FVector(R.FRandRange(120,220)*S),R.FRandRange(2.4f,3.4f),75);
        for(int32 i=0;i<18;++i){const FVector V=R.VRand()*R.FRandRange(320,800)+FVector(0,0,230);F->Add(Spark,P,V,FVector(24,2.4,2.4)*S,R.FRandRange(.25,.8f),0,700);}
        FHitResult H;FCollisionQueryParams Q;if(W->LineTraceSingleByObjectType(H,P+FVector(0,0,30),P-FVector(0,0,650),FCollisionObjectQueryParams(ECC_WorldStatic),Q))
            for(int32 i=0;i<10;++i){const float A=i*2*PI/10;F->Add(Dust,H.ImpactPoint+FVector(0,0,12),FVector(FMath::Cos(A),FMath::Sin(A),.15)*220,FVector(80,80,40)*S,1.4f,70);}
        ACRFeedback::Sound(W,P,TEXT("/Game/Audio/FX/SW_Explosion.SW_Explosion"),.8f);
    }
    else if(Event==Pickup)
    {
        for(int32 i=0;i<14;++i){const FVector Rho=R.VRand();F->Add(Electric,P+Rho*35,Rho*110,FVector(13,1.5,1.5)*S,.28f,0,0,Rho.Rotation().Quaternion(),.7f);}
        ACRFeedback::Sound(W,P,TEXT("/Game/Audio/FX/SW_OrbCatch.SW_OrbCatch"),.36f);
    }
    else if(Event==Teleport)
    {
        for(int32 i=0;i<32;++i){float A=i*2*PI/32;FVector Radial(FMath::Cos(A),FMath::Sin(A),0);F->Add(Portal,P+Radial*230,Radial*120+FVector(0,0,R.FRandRange(200,600)),FVector(16,3,3),R.FRandRange(.45f,1.1f),0,450);}
        ACRFeedback::Sound(W,P,TEXT("/Game/Audio/FX/SW_Shield.SW_Shield"),.65f);
    }
    else if(Event==Impact)
    {
        for(int32 i=0;i<FMath::RoundToInt(12*S);++i){FVector V=R.VRand()*240+Normal*260+FVector(0,0,130);F->Add(Spark,P,V,FVector(22,2,2),R.FRandRange(.2,.55),0,600);}
        for(int32 i=0;i<3;++i)F->Add(Dust,P,R.VRand()*65+Normal*70,FVector(35*S),.8f,36);
    }
    else if(Event==Landing||Event==LandingSilent)
    {
        const FCRTrack Course(W);
        double Lateral=0.;
        const double Station=Course.Polar&&P.Z<520.?Course.Project(P,Lateral)/Course.Length():0.;
        const bool OnIce=Course.Polar&&Course.InBranch(Station,Lateral);
        const bool bWet=OnIce||F->Wet(P);
        if(OnIce)
        {
            for(int32 I=0;I<21;++I)
            {
                const float A=I*2.f*PI/21;
                const FVector Out(FMath::Cos(A),FMath::Sin(A),0);
                F->Add(Water,P+Out*85+FVector(0,0,9),Out*(155.f+7.f*I)*S+FVector(0,0,92+I*6),FVector(8,8,18)*S,.48f,0,620);
            }
        }
        else for(int32 i=0;i<12;++i){const float A=i*2*PI/12;F->Add(bWet?Water:Dust,P+FVector(FMath::Cos(A)*90,FMath::Sin(A)*90,10),FVector(FMath::Cos(A),FMath::Sin(A),.12)*140*S,FVector(55,55,25)*S,1.3f,45);}
        if(Event==Landing)UCRPhysicsAudio::Cue(W,P,bWet?TEXT("Splash"):TEXT("Rubber"),S,.75f);
    }
    else if(Event==Spring)
    {
        for(int I=0;I<12;++I){const float A=I*2*PI/12;const FVector Out(FMath::Cos(A),FMath::Sin(A),0);F->Add(Dust,P+Out*100,Out*160+FVector(0,0,95),FVector(55),.65f,40,0,FQuat::Identity,.38f);}
        for(int I=0;I<5;++I)F->Add(Spark,P+R.VRand()*100,R.VRand()*100+FVector(0,0,110),FVector(8,1,1),.2f,0,300);
        ACRFeedback::Sound(W,P,TEXT("/Game/Audio/FX/SW_Arm.SW_Arm"),.6f);UCRPhysicsAudio::Cue(W,P,TEXT("Metal"),.5f,.45f);
    }
    else if(Event==Shield||Event==Arm)
    {
        const bool WarmShield=Event==Shield&&CRGameplay::Enabled(W,CRGameplay::AbilityCues);
        for(int32 i=0;i<(WarmShield?6:10);++i)F->Add(WarmShield?Spark:Electric,P+R.VRand()*20,R.VRand()*180+Normal*90,FVector(WarmShield?9.f:14.f,2,2),.32f,0,Event==Spring?300:0);
        ACRFeedback::Sound(W,P,Event==Shield?TEXT("/Game/Audio/FX/SW_Shield.SW_Shield"):TEXT("/Game/Audio/FX/SW_Arm.SW_Arm"),.45f);
    }
    else if(Event==Boost)
    {
        // The ignition flash belongs to the moving outlet. An extra world
        // space launch puff would be left floating behind a fast chassis.
        ACRFeedback::Sound(W,P,TEXT("/Game/Audio/FX/SW_Boost.SW_Boost"),.55f);
    }
    else
    {
        F->Add(Fire,P,-Normal*120,FVector(100,55,55)*S,.16f,0,0,Normal.Rotation().Quaternion());
        for(int32 i=0;i<4;++i)F->Add(Smoke,P,R.VRand()*50-Normal*60,FVector(30*S),.7f,45);
        ACRFeedback::Sound(W,P,TEXT("/Game/Audio/FX/SW_RocketLaunch.SW_RocketLaunch"),.55f);
    }
}
void ACRPolishFX::UpdateLayer(UInstancedStaticMeshComponent* Component,TArray<FTransform>& Transforms,const TArray<float>& CustomData,int32 Used,int32& PreviouslyUsed)
{
    if(Used==0&&PreviouslyUsed==0)return;
    const FTransform Hidden(FQuat::Identity,FVector::ZeroVector,FVector::ZeroVector);
    for(int32 Index=Used;Index<PreviouslyUsed;++Index)Transforms.Add(Hidden);
    const int32 More=Used-Component->GetInstanceCount();
    if(More>0)
    {
        NewLayerInstances.Init(Hidden,More);
        Component->AddInstances(NewLayerInstances,false,false,false);
    }
    // UE 5.8 tracks both changes as instance updates without recreating the scene proxy.
    if(Used>0)Component->SetCustomData(0,Used-1,CustomData,false);
    Component->BatchUpdateInstancesTransforms(0,Transforms,true,false,true);
    PreviouslyUsed=Used;
}

void ACRPolishFX::Nitro(ACRVehicle& Car,const FVector& LocalNozzle,bool Twin)
{
    FNitro* Jet=Jets.FindByPredicate([&](const FNitro& E){return E.Car.Get()==&Car;});
    if(!Jet||Jet->Driver.Get()!=Car.Driver.Get())
    {
        if(!Jet)Jet=&Jets.AddDefaulted_GetRef();
        Jet->Car=&Car;
        Jet->Driver=Car.Driver.Get();
        Jet->Age=0.f;
        Jet->Phase=(Car.GetUniqueID()%73)*.29f;
        Jet->Speed=0.f;
    }
    Jet->Nozzle=LocalNozzle;
    Jet->Twin=Twin;
    SetActorTickEnabled(true);
}

void ACRPolishFX::DrawNitro(float Delta,const FVector& Eye)
{
    if(Jets.IsEmpty())return;
    TRACE_CPUPROFILER_EVENT_SCOPE(CR_NitroJets);
    const auto* State=GetWorld()->GetGameState<ACRGameState>();
    Jets.RemoveAllSwap([&](const FNitro& Entry)
    {
        const auto* Car=Entry.Car.Get();
        const auto* Driver=Entry.Driver.Get();
        return !State||State->bLobby||State->bOver||!Car||!Driver||Driver!=Car->Driver.Get()||
            Driver->Time()>=Driver->BoostUntil||Car->IsHidden()||Car->Health<=0||Car->IsEngineDisabled()||
            Car->IsPhasing()||Car->IsTeleporting()||FVector::DistSquared(Eye,Car->GetActorLocation())>FMath::Square(4700.);
    },EAllowShrinking::No);
    // A crowded grid cannot displace the local player's jets. Keep pairs
    // together, giving the remaining ports to the closest drivers.
    auto Priority=[&](const FNitro& E)
    {
        return E.Driver->IsPlayerControlled()&&E.Driver->IsLocallyControlled()
            ?-1.:FVector::DistSquared(Eye,E.Car->GetActorLocation());
    };
    Jets.Sort([&](const FNitro& A,const FNitro& B){return Priority(A)<Priority(B);});
    JetVertices.Reset();
    JetColors.Reset();
    const float FadeWindow=CRGameplay::Enabled(GetWorld(),CRGameplay::AbilityCues)?.4f:.16f;
    int32 Ports=0;
    for(FNitro& Jet:Jets)
    {
        const auto* Car=Jet.Car.Get();
        const auto* Driver=Jet.Driver.Get();
        const FTransform& Pose=Car->VisualRoot->GetComponentTransform();
        const FVector Back=-Pose.GetUnitAxis(EAxis::X),Right=Pose.GetUnitAxis(EAxis::Y),Up=Pose.GetUnitAxis(EAxis::Z);
        const FVector Motion=Car->UsesRigidBody()?Car->GetVelocity():Driver->GetVelocity();
        const float Speed=FMath::Clamp(float(Motion.Size2D())/5200.f,0.f,1.f);
        Jet.Speed=FMath::Lerp(Jet.Speed,Speed,1.f-FMath::Exp(-11.f*Delta));
        Jet.Phase=FMath::Fmod(Jet.Phase+Delta*(18.f+Jet.Speed*16.f),2.f*PI);
        const float Age=Jet.Age;
        Jet.Age+=Delta;
        const int32 Outlets=Jet.Twin?2:1;
        if(Ports+Outlets>NitroPortLimit)continue;
        Ports+=Outlets;
        const float Left=Driver->BoostUntil-Driver->Time();
        const float Rise=FMath::SmoothStep(0.f,.09f,Age);
        const float Kick=1.f-FMath::SmoothStep(.065f,.29f,Age);
        const float Fade=FMath::SmoothStep(0.f,FadeWindow,Left);
        const bool Local=Driver->IsPlayerControlled()&&Driver->IsLocallyControlled();
        const float Distance=float(FVector::Dist(Eye,Car->GetActorLocation()));
        const float Gain=Fade*(Local?1.f:.61f)*(1.f-FMath::SmoothStep(2900.f,4500.f,Distance));
        const float Slip=FMath::Clamp(float(Motion|Right)/2300.f,-1.f,1.f);
        for(int32 Port=0;Port<Outlets;++Port)
        {
            const float Sign=Port==0?1.f:-1.f;
            FVector LocalPort=Jet.Nozzle;
            LocalPort.Y*=Sign;
            const FVector Nozzle=Pose.TransformPosition(LocalPort);
            const FVector ToEye=(Eye-Nozzle).GetSafeNormal(1.e-5,Back);
            const FVector Side=FVector::CrossProduct(Back,ToEye).GetSafeNormal(1.e-5,Right);
            const float Phase=Jet.Phase+Port*2.35f;
            const float Length=(72.f+103.f*Jet.Speed)*(Jet.Twin?.86f:1.f)*(Local?1.f:.81f)
                *(.31f+.69f*Rise)*(1.f+Kick*.30f)*(.18f+.82f*Fade)
                *(1.f+.044f*FMath::Sin(Phase)+.028f*FMath::Sin(2.f*Phase+.4f));
            const float Radius=(Jet.Twin?9.f:11.5f)*(1.f+.30f*Kick)*(.44f+.56f*Fade);
            // Increasing speed straightens the hot gas. Only the far end
            // trails out to the side in a powerslide, keeping the base fixed.
            const FVector Bend=Right*(.039f*Sign-.18f*Slip)+Up*(.11f-.07f*Jet.Speed);
            // End-on, a ribbon can read as a thin line. A radial patch
            // at the nozzle gives the exhaust a visible throat in that view.
            const FVector Vertical=FVector::CrossProduct(ToEye,Side);
            for(int32 Row=0;Row<NitroRows;++Row)
                for(int32 Col=0;Col<NitroCols;++Col)
                {
                    const float X=2.f*Col/(NitroCols-1)-1.f,Y=2.f*Row/(NitroRows-1)-1.f;
                    const float Spot=FMath::Square(FMath::Max(0.f,1.f-X*X-Y*Y));
                    const float Opacity=Gain*Spot*(.68f+.3f*Kick);
                    JetVertices.Add(Nozzle+Back*4.+(Side*X+Vertical*Y)*(1.36f*Radius));
                    JetColors.Add(FColor(85,184,255,uint8(255.f*Opacity)));
                }
            for(int32 Strip=0;Strip<NitroStrips-1;++Strip)
            {
                const bool Core=Strip==0,Wake=Strip==2;
                const float Reach=Core?.67f:Wake?1.f+.6f*Jet.Speed:1.f;
                for(int32 Row=0;Row<NitroRows;++Row)
                {
                    const float T=float(Row)/(NitroRows-1),S=T*Reach;
                    const float Ripple=FMath::Sin(Phase-12.f*S);
                    const float Expand=FMath::SmoothStep(0.f,.19f,T);
                    const float Profile=(.65f+.35f*Expand)*(1.f-T*T)*(.97f+.07f*Ripple);
                    const float Width=Radius*(Wake?.8f+T*1.35f:Profile*(Core?.67f:1.55f));
                    const FVector Mid=Nozzle+(Back+Bend*S)*(Length*S)+Right*(Radius*.25f*S*S*Ripple);
                    const float Intensity=Gain*(1.f-T)*(Wake?.22f*Jet.Speed*Expand:Core?1.f:.69f)
                        *(1.f+.17f*Ripple*Expand);
                    for(int32 Col=0;Col<NitroCols;++Col)
                    {
                        const float X=2.f*Col/(NitroCols-1)-1.f;
                        const float Coverage=Wake?(Col==1||Col==5?1.f:0.f):FMath::Square(1.f-X*X);
                        const uint8 Alpha=uint8(255.f*FMath::Clamp(Intensity*Coverage,0.f,1.f));
                        JetVertices.Add(Mid+Side*(X*Width));
                        if(Core)JetColors.Add(FColor(uint8(255.f-157.f*T),uint8(255.f-68.f*T),uint8(255.f-90.f*Kick*(1.f-T)),Alpha));
                        else if(Wake)JetColors.Add(FColor(98,189,255,Alpha));
                        else JetColors.Add(FColor(uint8(22.f+75.f*T),uint8(163.f-141.f*T),255,Alpha));
                    }
                }
            }
        }
    }
    if(!Ports)
    {
        JetMesh->SetVisibility(false);
        return;
    }
    // Reuse a single draw and an unchanged index buffer. Any surplus ports
    // collapse to the first nozzle to avoid inflating the culling bounds.
    const bool Grow=Ports>JetCapacity;
    if(Grow)JetCapacity=FMath::Min(NitroPortLimit,FMath::Max(2,Ports*2));
    const FVector Spare=JetVertices[0];
    while(JetVertices.Num()<JetCapacity*NitroVerticesPerPort)
    {
        JetVertices.Add(Spare);
        JetColors.Add(FColor::Transparent);
    }
    if(Grow)
    {
        TArray<int32> Indices;
        Indices.Reserve(6*(NitroRows-1)*(NitroCols-1)*NitroStrips*JetCapacity);
        for(int32 Strip=0;Strip<NitroStrips*JetCapacity;++Strip)
            for(int32 Row=1;Row<NitroRows;++Row)
                for(int32 Col=1;Col<NitroCols;++Col)
                {
                    const int32 Top=(Strip*NitroRows+Row-1)*NitroCols+Col-1,Bottom=Top+NitroCols;
                    Indices.Append({Top,Bottom,Bottom+1,Top,Bottom+1,Top+1});
                }
        JetMesh->CreateMeshSection(0,JetVertices,Indices,TArray<FVector>(),TArray<FVector2D>(),JetColors,TArray<FProcMeshTangent>(),false);
    }
    else JetMesh->UpdateMeshSection(0,JetVertices,TArray<FVector>(),TArray<FVector2D>(),JetColors,TArray<FProcMeshTangent>());
    if(!JetMesh->IsVisible())JetMesh->SetVisibility(true);
}

void ACRPolishFX::Tick(float Delta)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(CR_PolishFX);
    TickContactChips(Delta);
    Super::Tick(Delta);if(GetNetMode()==NM_DedicatedServer)return;const float Dt=FMath::Min(Delta,.08f);int32 Used[Count]={};FVector Eye=FVector::ZeroVector;FRotator ViewRotation;if(auto* PC=GetWorld()->GetFirstPlayerController())PC->GetPlayerViewPoint(Eye,ViewRotation);
    DrawNitro(Delta,Eye);
    if(!bNewBlastLight)BlastLightLeft=FMath::Max(0.f,BlastLightLeft-Delta);bNewBlastLight=false;
    BlastLight->SetIntensity(BlastLightPeak*FMath::Square(BlastLightLeft/.18f));
    for(int32 Layer=0;Layer<Count;++Layer)
    {
        FrameTransforms[Layer].Reset();
        FrameCustomData[Layer].Reset();
    }
    for(int32 i=Particles.Num()-1;i>=0;--i)
    {
        auto& P=Particles[i];const float Step=P.bFresh?0.f:Dt;
        // Newly emitted particles did not exist during the preceding frame.
        // Counting that frame's delta here could erase the flash before drawing
        // it once, especially on the first explosion during shader preparation.
        if(!P.bFresh)P.Age+=Delta;P.bFresh=false;
        if(P.Age<0.f)continue;
        // At age 16/18 the live opacity has already fallen to 40%.
        if(P.Age>=P.Life||(P.Kind==Skid&&P.Opacity>=.28f&&P.Age>=P.Life-2.f))
        {
            if(P.Kind==Skid||P.Kind==MudTrack){RetireSkid(*this,P);--MarkCount;}
            Particles.RemoveAtSwap(i,EAllowShrinking::No);
            continue;
        }
        if(P.Kind==Smoke||P.Kind==Dust||P.Kind==MeteorSmoke)P.Velocity.X*=FMath::Exp(-.7f*Step),P.Velocity.Y*=FMath::Exp(-.7f*Step);
        P.Velocity.Z-=P.Gravity*Step;P.Position+=P.Velocity*Step;const float Fade=FMath::Clamp((P.Life-P.Age)/FMath::Min(.6f,P.Life*.6f),0.f,1.f);
        const FVector Size=P.Size+FVector(P.Growth*P.Age);if(P.Kind==Spark||P.Kind==Electric||P.Kind==Portal)P.Rotation=P.Velocity.Rotation().Quaternion();else if(P.Kind==Smoke||P.Kind==Dust||P.Kind==Fire||P.Kind==MeteorFire||P.Kind==MeteorSmoke)P.Rotation=FRotationMatrix::MakeFromZX((Eye-P.Position).GetSafeNormal(),P.Kind==MeteorFire?P.Velocity.GetSafeNormal():ViewRotation.RotateVector(FVector::RightVector)).ToQuat();
        ++Used[P.Kind];
        const bool Track=P.Kind==Skid||P.Kind==MudTrack;
        FrameTransforms[P.Kind].Emplace(P.Rotation,P.Position,Size/100);
        FrameCustomData[P.Kind].Add((Track?FMath::Clamp((P.Life-P.Age)/5.f,0.f,1.f):Fade)*P.Opacity);
        FrameCustomData[P.Kind].Add(Track?P.Size.X:P.Age/P.Life);
    }
    for(int32 i=Arcs.Num()-1;i>=0;--i)
    {
        auto& Arc=Arcs[i];Arc.Age+=Delta;if(Arc.Age>.65f||!Arc.Source.IsValid()||!Arc.Target.IsValid()){Arcs.RemoveAtSwap(i,EAllowShrinking::No);continue;}
        const FVector A=Arc.Source->GetActorLocation()+FVector(0,0,95),B=Arc.Target->GetActorLocation()+FVector(0,0,40);
        for(int32 Branch=0;Branch<2;++Branch)
        {
            FVector Last=A;for(int32 j=1;j<=14;++j){FVector Next=FMath::Lerp(A,B,j/14.f);if(j<14)Next+=FVector(0,FMath::Sin(Arc.Age*70+j*2+Branch)*24,FMath::Cos(Arc.Age*64+j+Branch)*22);const FVector D=Next-Last;
                ++Used[Electric];
                FrameTransforms[Electric].Emplace(D.Rotation(),(Next+Last)*.5,FVector(D.Size(),3.5,3.5)/100);
                FrameCustomData[Electric].Add(FMath::Clamp((.65f-Arc.Age)*5,0.f,1.f));
                FrameCustomData[Electric].Add(Arc.Age/.65f);
                Last=Next;
            }
        }
    }
    for(int32 Layer=0;Layer<Count;++Layer)
        UpdateLayer(FXLayers[Layer],FrameTransforms[Layer],FrameCustomData[Layer],Used[Layer],Rendered[Layer]);
    if(Particles.IsEmpty()&&Arcs.IsEmpty()&&Jets.IsEmpty()&&ContactChips.IsEmpty())SetActorTickEnabled(false);
}