#include "CREMPWave.h"
#include "CRGame.h"
#include "CRArenaFeatures.h"
#include "CRPolishFX.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "ProceduralMeshComponent.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
float Clock(UWorld* W){auto* S=W->GetGameState<ACRGameState>();return S?S->GetServerWorldTimeSeconds():W->GetTimeSeconds();}
}
ACREMPWave::ACREMPWave()
{
    bReplicates=true;bAlwaysRelevant=true;SetReplicateMovement(true);NetUpdateFrequency=30;PrimaryActorTick.bCanEverTick=true;
    Energy=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("CircularEnergy"));SetRootComponent(Energy);
    Energy->SetCollisionEnabled(ECollisionEnabled::NoCollision);Energy->SetCanEverAffectNavigation(false);Energy->SetCastShadow(false);
    Flash=CreateDefaultSubobject<UPointLightComponent>(TEXT("ElectricFlash"));Flash->SetupAttachment(Energy);Flash->SetRelativeLocation(FVector(0,0,100));
    Flash->SetCastShadows(false);Flash->SetLightColor(FLinearColor(.05,.32,1));Flash->SetAttenuationRadius(1500);Flash->SetIntensity(0);
    // Load this short effect before play; late shader setup can outlive the whole wave.
    if(!IsRunningCommandlet())
    {
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Game/Prototype/Selected/Abilities/M_EMPFilaments.M_EMPFilaments"));
    if(Material.Succeeded()){Energy->SetMaterial(0,Material.Object);Energy->SetMaterial(1,Material.Object);}
    }
}
float ACREMPWave::Age() const{return FMath::Max(0.f,Clock(GetWorld())-BornAt);}
bool ACREMPWave::Activate(ACRDriver* D)
{
    if(!D||!D->HasAuthority()||!D->Vehicle||D->bDead)return false;
    auto* C=D->Vehicle.Get();auto* S=D->GetWorld()->GetGameState<ACRGameState>();
    if(!S||S->bOver||S->bLobby||S->bWaitingForHost||C->Health<=0||C->IsPhasing()||C->IsTeleporting())return false;
    const FTransform T(FRotator::ZeroRotator,C->GetActorLocation());
    auto* Wave=D->GetWorld()->SpawnActorDeferred<ACREMPWave>(StaticClass(),T,D,D,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if(!Wave)return false;Wave->Source=C;Wave->BornAt=D->Time();Wave->FinishSpawning(T);return true;
}
void ACREMPWave::BeginPlay()
{
    Super::BeginPlay();
    if(HasAuthority())
    {
        SetLifeSpan(TravelTime+DisableSeconds+.30f);
        for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)PreviousPositions.Add(*It,It->GetActorLocation());
        Affect(0);
    }
    if(GetNetMode()!=NM_DedicatedServer)
    {
        if(Age()<Duration)ACRFeedback::Sound(GetWorld(),GetActorLocation(),TEXT("/Game/Audio/FX/SW_PortalExit.SW_PortalExit"),.65f);
        BuildVisual(Age());
    }
}
void ACREMPWave::Affect(float T)
{
    const float R=RadiusAt(T),OldR=RadiusAt(PreviousAge);
    for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)
    {
        auto* C=*It;const FVector P=C->GetActorLocation(),Local=P-GetActorLocation();
        const FVector Old=PreviousPositions.FindRef(C);const bool Known=PreviousPositions.Contains(C);PreviousPositions.Add(C,P);
        if(C==Source||Touched.Contains(C)||C->Health<=0||C->IsPhasing()||C->IsTeleporting())continue;
        // Check the moving shell against vehicle bounds, never repeatedly hit its cleared wake.
        const float Body=FMath::Min(180.f,float(C->Collision->GetScaledBoxExtent().Size2D()));
        const float D=Local.Size2D(),OldD=Known?FVector::Dist2D(Old,GetActorLocation()):D;
        if(FMath::Abs(Local.Z)>180||D-Body>R||FMath::Max(D,OldD)+Body<OldR)continue;
        Touched.Add(C);
        if(Clock(GetWorld())<C->ShieldUntil){C->ShieldImpact(P);continue;}
        FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(EMPLineOfSight),false,this);Q.AddIgnoredActor(C);Q.AddIgnoredActor(Source);
        if(C->Driver)Q.AddIgnoredActor(C->Driver);if(Source&&Source->Driver)Q.AddIgnoredActor(Source->Driver);
        if(GetWorld()->LineTraceSingleByObjectType(H,GetActorLocation()+FVector(0,0,35),P+FVector(0,0,35),FCollisionObjectQueryParams(ECC_WorldStatic),Q))continue;
        C->EngineDisabledUntil=FMath::Max(C->EngineDisabledUntil,Clock(GetWorld())+DisableSeconds);C->ForceNetUpdate();
    }
}
void ACREMPWave::Tick(float Delta)
{
    Super::Tick(Delta);const float T=Age();
    if(HasAuthority())
    {
        auto* S=GetWorld()->GetGameState<ACRGameState>();
        if(!S||S->bOver||S->bLobby||S->bWaitingForHost){Destroy();return;}
        if(PreviousAge<=TravelTime)Affect(FMath::Min(T,TravelTime));
    }
    if(GetNetMode()!=NM_DedicatedServer)BuildVisual(T);
    PreviousAge=T;
    if(T>TravelTime+DisableSeconds+.15f)SetActorTickEnabled(false);
}
void ACREMPWave::BuildVisual(float T)
{
    BuildContacts(T);
    const float Fade=FMath::SmoothStep(0.f,.055f,T)*(1-FMath::SmoothStep(.60f,Duration,T));
    Flash->SetIntensity(24000.f*Fade);
    if(T>=Duration){Energy->SetMeshSectionVisible(0,false);return;}Energy->SetMeshSectionVisible(0,true);
    const float Bottom=Source?-Source->WheelBottom()+7.f:-65.f;
    // Cache terrain support once. Interpolate the advancing plasma against it
    // so low crests neither vanish inside a mound nor float over a depression.
    constexpr int GroundSides=32,GroundRings=4;
    if(GroundSamples.IsEmpty())
    {
        FCollisionQueryParams Query(SCENE_QUERY_STAT(EMPWaveGround),false,this);Query.AddIgnoredActor(Source);
        for(int R=0;R<GroundRings;++R)for(int A=0;A<GroundSides;++A)
        {
            if(R==0&&A){const float CenterHeight=GroundSamples[0];GroundSamples.Add(CenterHeight);continue;}
            const float Angle=A*2*PI/GroundSides;
            const FVector P=GetActorLocation()+FVector(FMath::Cos(Angle),FMath::Sin(Angle),0)*R*400;
            FHitResult Hit;float Z=Bottom;
            if(GetWorld()->LineTraceSingleByObjectType(Hit,P+FVector(0,0,350),P-FVector(0,0,650),FCollisionObjectQueryParams(ECC_WorldStatic),Query))
            {
                const float Height=Hit.ImpactPoint.Z-GetActorLocation().Z+7;
                if(FMath::Abs(Height-Bottom)<260)Z=Height;
            }
            GroundSamples.Add(Z);
        }
    }
    auto Floor=[&](float Angle,float Radius)
    {
        const float Radial=FMath::Clamp(Radius/400.f,0.f,2.999f),Angular=FMath::Fmod(Angle/(2*PI)+2.f,1.f)*GroundSides;
        const int R=int(Radial),A=int(Angular)%GroundSides,B=(A+1)%GroundSides;
        return FMath::Lerp(FMath::Lerp(GroundSamples[R*GroundSides+A],GroundSamples[R*GroundSides+B],FMath::Frac(Angular)),FMath::Lerp(GroundSamples[(R+1)*GroundSides+A],GroundSamples[(R+1)*GroundSides+B],FMath::Frac(Angular)),FMath::Frac(Radial));
    };
    FVector Eye(0,-1500,900);FRotator View;if(auto* PC=GetWorld()->GetFirstPlayerController()){PC->GetPlayerViewPoint(Eye,View);Eye-=GetActorLocation();}
    auto& V=WaveVertices;auto& N=WaveNormals;auto& UV=WaveUV;auto& I=WaveIndices;auto& C=WaveColors;
    V.Reset();N.Reset();UV.Reset();I.Reset();C.Reset();
    V.Reserve(16000);N.Reserve(16000);UV.Reserve(16000);C.Reserve(16000);I.Reserve(60000);
    auto Ribbon=[&](const TArray<FVector>& Path,float Width,FLinearColor Color)
    {
        const int Base=V.Num();
        for(int J=0;J<Path.Num();++J)
        {
            const FVector Along=(Path[FMath::Min(J+1,Path.Num()-1)]-Path[FMath::Max(0,J-1)]).GetSafeNormal();
            const FVector Across=FVector::CrossProduct(Along,(Eye-Path[J]).GetSafeNormal()).GetSafeNormal();
            const float U=float(J)/(Path.Num()-1),Taper=FMath::Pow(FMath::Max(0.f,FMath::Sin(U*PI)),.35f);
            for(int E=0;E<3;++E){V.Add(Path[J]+Across*(E-1)*Width*Taper);N.Add(FVector::UpVector);UV.Add(FVector2D(U,E*.5f));auto Col=Color;Col.A*=E==1?Fade*Taper:0;C.Add(Col);}
            if(J)for(int E=0;E<2;++E){const int K=Base+J*3+E;I.Append({K-3,K,K+1,K-3,K+1,K-2});}
        }
    };
    // Three continuous rounded plasma crests emerge from the same origin.
    // Delayed inner crests expire first, so the clear wake grows from inside out.
    constexpr int Sides=128,Rows=13;
    for(int Layer=0;Layer<3;++Layer)
    {
        const float Local=T-Layer*.065f,Radius=RadiusAt(Local);
        const float Strength=FMath::SmoothStep(0.f,.04f,Local)*(1-Layer*.24f)*(1-FMath::SmoothStep(.42f-Layer*.025f,Duration-Layer*.14f,T));
        const float Width=FMath::Min(Radius*.54f,115.f+Layer*8.f),Height=FMath::Min(Radius*.62f,118.f-Layer*32.f);
        const int Base=V.Num();
        for(int A=0;A<=Sides;++A)for(int J=0;J<Rows;++J)
        {
            const float Angle=A*2*PI/Sides,U=float(J)/(Rows-1),B=U*PI;
            const float Ripple=(FMath::Sin(Angle*9-T*9+Layer)*8+FMath::Sin(Angle*17+U*6+T*7)*4)*FMath::SmoothStep(30.f,250.f,Radius);
            const float Rad=Radius+FMath::Cos(B)*Width+FMath::Sin(B)*Height*.35f+Ripple*FMath::Sin(B);
            const float H=Floor(Angle,Rad)+FMath::Sin(B)*Height*(.9f+.1f*FMath::Sin(Angle*7-T*5));
            V.Add(FVector(FMath::Cos(Angle)*Rad,FMath::Sin(Angle)*Rad,H));N.Add(FVector::UpVector);UV.Add(FVector2D(float(A)/Sides,U));
            C.Add(FLinearColor(.13f,.65f,1.f,Strength*.68f*FMath::Pow(FMath::Max(0.f,FMath::Sin(B)),.65f)));
            if(A&&J){const int K=Base+A*Rows+J;I.Append({K-Rows-1,K-1,K,K-Rows-1,K,K-Rows});}
        }
        // Stable branching discharges ride the curved front, rather than popping
        // into unrelated random locations every frame.
        for(int Arc=0;Arc<24;++Arc)
        {
            FRandomStream Rand(7907+Arc*317+Layer*1031);TArray<FVector> Path;
            const float Begin=Arc*2*PI/24+Layer*.08f+Rand.FRandRange(-.10f,.10f),Span=Rand.FRandRange(.21f,.42f);
            const float Phase=Rand.FRandRange(0.f,2*PI),Bend=Rand.FRandRange(1.f,3.f);
            const float Flicker=.78f+.22f*FMath::Sin(T*25+Arc*1.7f);
            for(int J=0;J<=12;++J)
            {
                const float U=J/12.f,A=Begin+Span*U,Noise=Rand.FRandRange(-1.f,1.f);
                const float R=Radius+Width*(.35f*FMath::Sin(U*PI*Bend+Phase)+.13f*FMath::Sin(U*PI*7+Phase))+Noise*7;
                const float Z=Floor(A,R)+Height*(.55f+.32f*FMath::Sin(U*PI))+Noise*8;
                Path.Add(FVector(FMath::Cos(A)*R,FMath::Sin(A)*R,Z));
            }
            Ribbon(Path,13.f,FLinearColor(.008f,.25f,1,Strength*.19f*Flicker));
            Ribbon(Path,1.4f,FLinearColor(.55f,.84f,1,Strength*.86f*Flicker));
            const FVector Anchor=Path[Rand.RandRange(3,8)],Radial=Anchor.GetSafeNormal2D(),Tangent(-Radial.Y,Radial.X,0);
            const FVector Branch=Radial*Rand.FRandRange(-85.f,85.f)+Tangent*Rand.FRandRange(-50.f,50.f)+FVector(0,0,Rand.FRandRange(-10.f,42.f));
            TArray<FVector> Fork;for(int J=0;J<5;++J)Fork.Add(Anchor+Branch*(J/4.f)+Radial*Rand.FRandRange(-7.f,7.f));
            Ribbon(Fork,.75f,FLinearColor(.28f,.63f,1,Strength*.58f));
        }
    }
    // Small trailing motes survive briefly outside the cleared center.
    FRandomStream Rand(21931);const float Radius=RadiusAt(T);
    for(int K=0;K<96;++K)
    {
        const float A=Rand.FRandRange(0.f,2*PI),Behind=Rand.FRandRange(0.f,100.f),H=Rand.FRandRange(12.f,140.f);
        const float R=FMath::Max(0.f,Radius-Behind);const FVector Dir(FMath::Cos(A),FMath::Sin(A),0),P=Dir*R+FVector(0,0,Floor(A,R)+H);
        Ribbon({P-FVector(0,0,3),P,P+FVector(0,0,4)},Rand.FRandRange(1.f,2.3f),FLinearColor(.10,.48,1,.65f));
    }
    if(!Energy->GetProcMeshSection(0)||Energy->GetProcMeshSection(0)->ProcVertexBuffer.Num()!=V.Num())Energy->CreateMeshSection_LinearColor(0,V,I,N,UV,C,TArray<FProcMeshTangent>(),false);
    else Energy->UpdateMeshSection_LinearColor(0,V,N,UV,C,TArray<FProcMeshTangent>(),false);
}
void ACREMPWave::BuildContacts(float T)
{
    TArray<FVector> V,N;TArray<int32> Indices;TArray<FVector2D> UV;TArray<FLinearColor> Colors;
    FVector Eye(0,-1500,900);FRotator View;if(auto* PC=GetWorld()->GetFirstPlayerController()){PC->GetPlayerViewPoint(Eye,View);Eye-=GetActorLocation();}
    for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)
    {
        auto* C=*It;const bool Emitter=C==Source&&T<.12f;
        if(!Emitter&&(!C->IsEngineDisabled()||C->EngineDisabledUntil<BornAt+2.f||FVector::DistSquared2D(C->GetActorLocation(),GetActorLocation())>FMath::Square(Range+500.f)))continue;
        if(C->Health<=0||C->IsPhasing()||C->IsTeleporting())continue;
        const float Fade=Emitter?1-T/.12f:FMath::Clamp((C->EngineDisabledUntil-Clock(GetWorld()))/.35f,0.f,1.f);
        const FBox Box=C->VisibleVehicleBounds();const FVector Center=Box.GetCenter(),Ext=Box.GetExtent()+FVector(7,7,4);
        FRandomStream Rand(7183+FMath::FloorToInt(T*18)*311+C->GetUniqueID()%97);
        for(int K=0;K<10;++K)
        {
            const float Sign=K%2?1.f:-1.f;const bool Side=K%4<2;
            const FVector A=Center+(Side?FVector(Rand.FRandRange(-.8f,.8f)*Ext.X,Sign*Ext.Y,Rand.FRandRange(-.7f,.4f)*Ext.Z):FVector(Sign*Ext.X,Rand.FRandRange(-.8f,.8f)*Ext.Y,Rand.FRandRange(-.6f,.5f)*Ext.Z));
            const FVector B=Center+(Side?FVector(Rand.FRandRange(-.8f,.8f)*Ext.X,Sign*Ext.Y,Rand.FRandRange(-.4f,.8f)*Ext.Z):FVector(Sign*Ext.X,Rand.FRandRange(-.8f,.8f)*Ext.Y,Rand.FRandRange(-.3f,.8f)*Ext.Z));
            TArray<FVector> Path;for(int J=0;J<9;++J){const float U=J/8.f;const FVector Local=FMath::Lerp(A,B,U)+Rand.VRand()*15*FMath::Sin(U*PI);Path.Add(C->GetActorTransform().TransformPosition(Local)-GetActorLocation());}
            for(int Layer=0;Layer<2;++Layer)
            {
                const int Base=V.Num();const float Width=Layer?.8f:5.f;
                for(int J=0;J<Path.Num();++J)
                {
                    const FVector Along=(Path[FMath::Min(J+1,8)]-Path[FMath::Max(0,J-1)]).GetSafeNormal();const FVector Across=FVector::CrossProduct(Along,(Eye-Path[J]).GetSafeNormal()).GetSafeNormal();
                    for(int W=0;W<3;++W){V.Add(Path[J]+Across*(W-1)*Width);N.Add(FVector::UpVector);UV.Add(FVector2D(J/8.f,W*.5f));Colors.Add(FLinearColor(Layer?.12f:.005f,Layer?.42f:.10f,1.f,W==1?Fade*(Layer?.75f:.2f):0));}
                    if(J)for(int W=0;W<2;++W){const int Id=Base+J*3+W;Indices.Append({Id-3,Id,Id+1,Id-3,Id+1,Id-2});}
                }
            }
        }
    }
    auto* Section=Energy->GetProcMeshSection(1);
    if(V.IsEmpty()){Energy->SetMeshSectionVisible(1,false);return;}
    if(!Section||Section->ProcVertexBuffer.Num()!=V.Num())Energy->CreateMeshSection_LinearColor(1,V,Indices,N,UV,Colors,TArray<FProcMeshTangent>(),false);
    else Energy->UpdateMeshSection_LinearColor(1,V,N,UV,Colors,TArray<FProcMeshTangent>(),false);
    Energy->SetMeshSectionVisible(1,true);
}
void ACREMPWave::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME(ACREMPWave,BornAt);DOREPLIFETIME(ACREMPWave,Source);}
bool ACRVehicle::IsEngineDisabled() const{return Health>0&&Clock(GetWorld())<EngineDisabledUntil;}
