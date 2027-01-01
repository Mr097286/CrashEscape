#include "CRRocketScar.h"
#include "CRGroundDamage.h"
#include "CRGame.h"
#include "CRDrivingSurface.h"
#include "CRDestructibleProp.h"
#include "CRTrackProp.h"
#include "Components/DecalComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/GameStateBase.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
#include "TimerManager.h"
#include "ProceduralMeshComponent.h"

namespace
{
float Clock(UWorld* W){return W->GetGameState()?W->GetGameState()->GetServerWorldTimeSeconds():W->GetTimeSeconds();}
bool Accept(const FHitResult& H)
{
    auto* A=H.GetActor();auto* C=H.GetComponent();
    if(!H.bBlockingHit||!IsValid(A)||!IsValid(C)||!C->IsCollisionEnabled()||H.ImpactPoint.ContainsNaN()||H.ImpactNormal.ContainsNaN()||H.ImpactNormal.IsNearlyZero())return false;
    if(A->IsA<ACRVehicle>()||A->IsA<APawn>())return false;
    if(auto* P=Cast<ACRDestructibleProp>(A);P&&P->DamageStage>=3)return false;
    return true;
}
}
ACRRocketScar::ACRRocketScar()
{
    bReplicates=true;bAlwaysRelevant=true;SetReplicateMovement(true);NetUpdateFrequency=2;
    PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.TickInterval=.5f;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("ScarRoot")));
    Mark=CreateDefaultSubobject<UDecalComponent>(TEXT("BlastScar"));Mark->SetupAttachment(RootComponent);Mark->SetFadeScreenSize(.001f);Mark->SetSortOrder(1);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> M(TEXT("/Game/Prototype/Impacts/M_RocketScar.M_RocketScar"));Material=M.Object;
    Fractures=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("FracturedGround"));Fractures->SetupAttachment(RootComponent);
    Fractures->SetCollisionEnabled(ECollisionEnabled::NoCollision);Fractures->SetCastShadow(false);Fractures->SetReceivesDecals(false);Fractures->SetCanEverAffectNavigation(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> F(TEXT("/Game/Prototype/Meteor/M_MeteorScorch.M_MeteorScorch"));Fractures->SetMaterial(0,F.Object);
}
ACRRocketScar* ACRRocketScar::Impact(UWorld* W,const FHitResult& Hit,AActor* Projectile,float SizeMultiplier)
{
    if(!W||W->GetNetMode()==NM_Client||!Hit.bBlockingHit||Hit.ImpactPoint.ContainsNaN())return nullptr;
    FHitResult H=Hit;
    if(Accept(H)&&H.GetComponent()->GetCollisionObjectType()==ECC_WorldStatic)
    {
        // Blast damage may already have replaced a fence/barrier instance.
        // Bind the mark to the surviving surface, not the pre-explosion mesh.
        FHitResult Surviving;FCollisionQueryParams Q(SCENE_QUERY_STAT(RocketScorchSurvivor),false,Projectile);Q.bReturnPhysicalMaterial=true;
        if(W->LineTraceSingleByObjectType(Surviving,H.ImpactPoint+H.ImpactNormal*16,H.ImpactPoint-H.ImpactNormal*65,FCollisionObjectQueryParams(ECC_WorldStatic),Q))H=Surviving;
        else H.bBlockingHit=false;
    }
    if(!Accept(H))
    {
        // A car or destroyed fence can leave scorch on nearby ground, never a
        // floating stamp where its vanished collider used to be.
        FCollisionQueryParams Q(SCENE_QUERY_STAT(RocketScorchGround),false,Projectile);Q.AddIgnoredActor(Hit.GetActor());Q.bReturnPhysicalMaterial=true;
        if(!W->LineTraceSingleByObjectType(H,Hit.ImpactPoint+FVector(0,0,8),Hit.ImpactPoint-FVector(0,0,280),FCollisionObjectQueryParams(ECC_WorldStatic),Q)||!Accept(H))return nullptr;
    }
    const bool Small=H.GetComponent()->IsSimulatingPhysics()||H.GetActor()->IsA<ACRTrackProp>();
    const auto Type=CRSurface::At(H);const bool Soft=!Small&&H.ImpactNormal.Z>.35&&(Type==CRSurface::Dirt||Type==CRSurface::Mud||Type==CRSurface::Grass);
    const float R=Small?FMath::Clamp(float(H.GetComponent()->Bounds.BoxExtent.GetMin())*.8f,14.f,48.f):(Soft?240.f:H.ImpactNormal.Z>.35?185.f:75.f)*FMath::Clamp(SizeMultiplier,.5f,5.f);
    const bool Dent=!Small&&ACRGroundDamage::Impact(W,H,R);
    TArray<ACRRocketScar*> Existing;
    for(TActorIterator<ACRRocketScar> It(W);It;++It)if(!It->IsActorBeingDestroyed())
    {
        if(It->Receiver==H.GetActor()&&FVector::DistSquared(It->GetActorLocation(),H.ImpactPoint)<FMath::Square(R*.2f)&&FVector::DotProduct(-It->GetActorForwardVector(),H.ImpactNormal)>.9f)
        {if(It->Radius>=R*.95f)return *It;It->Destroy();continue;}
        Existing.Add(*It);
    }
    if(Existing.Num()>=Budget)
    {
        Existing.Sort([](const auto& A,const auto& B){return A.BornAt<B.BornAt;});
        for(int I=0;I<=Existing.Num()-Budget;++I)Existing[I]->Destroy();
    }
    FVector Tangent=FVector::VectorPlaneProject(FVector::ForwardVector,H.ImpactNormal).GetSafeNormal();
    if(Tangent.IsNearlyZero())Tangent=FVector::VectorPlaneProject(FVector::RightVector,H.ImpactNormal).GetSafeNormal();
    Tangent=Tangent.RotateAngleAxis(FMath::FRandRange(0.f,360.f),H.ImpactNormal);
    float Projection=Small?4.f:Dent?40.f:10.f;
    if(!Small)
    {
        const FVector Across=FVector::CrossProduct(H.ImpactNormal,Tangent);
        FCollisionQueryParams Q(SCENE_QUERY_STAT(RocketScorchFit),true,Projectile);
        for(int X=-1;X<=1;++X)for(int Y=-1;Y<=1;++Y)
        {
            const FVector P=H.ImpactPoint+Tangent*(X*R*.8f)+Across*(Y*R*.8f);FHitResult Fit;
            if(H.GetComponent()->LineTraceComponent(Fit,P+H.ImpactNormal*70,P-H.ImpactNormal*70,Q))
                Projection=FMath::Max(Projection,float(FMath::Abs(FVector::DotProduct(Fit.ImpactPoint-H.ImpactPoint,H.ImpactNormal)))+8);
        }
    }
    const FTransform Frame(FRotationMatrix::MakeFromXZ(-H.ImpactNormal,Tangent).ToQuat(),H.ImpactPoint+H.ImpactNormal*.5f);
    auto* S=W->SpawnActorDeferred<ACRRocketScar>(StaticClass(),Frame,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);if(!S)return nullptr;
    S->Surface=Small?2:Soft?1:0;S->Variant=FMath::RandHelper(4);S->Radius=R;S->Depth=FMath::Clamp(Projection,4.f,65.f);S->BornAt=Clock(W);S->Receiver=H.GetActor();S->ReceiverComponent=H.GetComponent();S->bTrackedReceiver=true;
    S->FinishSpawning(Frame);
    // Loose canisters carry their own mark when they roll. Static terrain stays
    // world-aligned, including hidden collision tiles beneath the visible road.
    if(Small&&H.GetActor()->GetIsReplicated())S->AttachToComponent(H.GetActor()->GetRootComponent(),FAttachmentTransformRules::KeepWorldTransform);
    return S;
}
void ACRRocketScar::BeginPlay(){Super::BeginPlay();Rebuild();if(HasAuthority())SetLifeSpan(Duration);else SetActorTickEnabled(false);}
void ACRRocketScar::Rebuild()
{
    if(!HasActorBegunPlay()||GetNetMode()==NM_DedicatedServer||!Material)return;
    auto* M=UMaterialInstanceDynamic::Create(Material,Mark);M->SetScalarParameterValue(TEXT("Variant"),Variant);
    M->SetVectorParameterValue(TEXT("Tint"),Surface==1?FLinearColor(.24,.16,.085):Surface==2?FLinearColor(.11,.105,.10):FLinearColor(.24,.23,.21));
    M->SetScalarParameterValue(TEXT("Relief"),Surface==2?.5f:Surface==1?.32f:.55f);
    Mark->SetDecalMaterial(M);Mark->DecalSize=FVector(Depth,Radius,Radius);
    BuildFractures();
    const float Age=FMath::Max(0.f,Clock(GetWorld())-BornAt);Mark->SetFadeOut(FMath::Max(0.f,Duration-15-Age),FMath::Max(.1f,FMath::Min(15.f,Duration-Age)),false);
    // The physical depression is immediate; reveal the soot as the initial
    // fire clears, also avoiding an uncompiled decal rectangle in editor play.
    Mark->SetVisibility(Age>=.7f);
    if(Age<.7f)
    {
        FTimerHandle Reveal;
        GetWorldTimerManager().SetTimer(Reveal,FTimerDelegate::CreateWeakLambda(this,[this](){Mark->SetVisibility(true);FractureSignature=0;BuildFractures();}),.7f-Age,false);
    }
}
void ACRRocketScar::BuildFractures()
{
    if(Surface==2||(-GetActorForwardVector()).Z<.4)return;
    const uint32 Signature=HashCombine(GetTypeHash(Radius),HashCombine(GetTypeHash(Surface),GetTypeHash(Variant)));
    if(Signature==FractureSignature)return;FractureSignature=Signature;
    TArray<FVector> V,N;TArray<FVector2D> UV;TArray<int32> Indices;TArray<FLinearColor> Colors;
    const FVector Up=-GetActorForwardVector(),X=GetActorRightVector(),Y=GetActorUpVector(),Center=GetActorLocation();
    FCollisionQueryParams Q(SCENE_QUERY_STAT(BlastFractures),true,this);FRandomStream Random(331+Variant*113);
    auto OnGround=[&](FVector P,FVector& Out)->bool
    {
        FHitResult H;if(!GetWorld()->LineTraceSingleByObjectType(H,P+Up*80,P-Up*100,FCollisionObjectQueryParams(ECC_WorldStatic),Q)||FVector::DotProduct(H.ImpactNormal,Up)<.6f)return false;
        Out=GetActorTransform().InverseTransformPosition(H.ImpactPoint+H.ImpactNormal*.6f);return true;
    };
    auto Crack=[&](FVector A,FVector B,float Width)
    {
        const FVector Side=FVector::CrossProduct((B-A).GetSafeNormal(),Up)*Width;FVector P[4];
        if(!OnGround(A-Side,P[0])||!OnGround(A+Side,P[1])||!OnGround(B+Side*.65,P[2])||!OnGround(B-Side*.65,P[3]))return;
        const int Id=V.Num();for(auto Pos:P){V.Add(Pos);N.Add(FVector(-1,0,0));UV.Add(FVector2D::ZeroVector);Colors.Add(Surface==1?FLinearColor(.028,.017,.008,.88):FLinearColor(.018,.022,.025,.95));}
        Indices.Append({Id,Id+1,Id+2,Id,Id+2,Id+3});
    };
    if(Surface==1)
    {
        // Loose earth scatters small dark clods; long radial pavement cracks
        // make soil look like a rigid plate and stretch far beyond the crater.
        for(int K=0;K<56;++K)
        {
            const float Angle=Random.FRandRange(0,2*PI),Reach=Radius*Random.FRandRange(.72f,1.32f),Size=Random.FRandRange(2.f,8.f);
            const FVector Rad=X*FMath::Cos(Angle)+Y*FMath::Sin(Angle),Side=FVector::CrossProduct(Rad,Up),P=Center+Rad*Reach;
            FVector Tri[3];if(!OnGround(P-Rad*Size-Side*Size,Tri[0])||!OnGround(P+Rad*Size*1.6f,Tri[1])||!OnGround(P+Side*Size*.8f,Tri[2]))continue;
            const int Id=V.Num();const float Shade=Random.FRandRange(.08f,.20f);
            for(auto Pos:Tri){V.Add(Pos);N.Add(FVector(-1,0,0));UV.Add(FVector2D::ZeroVector);Colors.Add(FLinearColor(Shade,Shade*.66f,Shade*.33f,.72f));}
            Indices.Append({Id,Id+1,Id+2});
        }
    }
    for(int K=0;Surface==0&&K<9;++K)
    {
        const float A=2*PI*(K+Random.FRandRange(-.35f,.35f))/9;const FVector Rad=X*FMath::Cos(A)+Y*FMath::Sin(A),Side=FVector::CrossProduct(Rad,Up);
        FVector P=Center+Rad*Radius*.48;const float Reach=Radius*Random.FRandRange(.85f,1.24f);
        for(int J=1;J<=8;++J)
        {
            const float U=J/8.f;const FVector Next=Center+Rad*FMath::Lerp(Radius*.48f,Reach,U)+Side*Random.FRandRange(-Radius*.035f,Radius*.035f);
            Crack(P,Next,FMath::Lerp(2.4f,.4f,U)*(Surface==1?1.4f:1.f));
            if(J==3||J==5){const FVector Fork=Next+Rad*Radius*.14+Side*Radius*Random.FRandRange(-.16f,.16f);Crack(Next,Fork,1.2f);}
            P=Next;
        }
    }
    Fractures->CreateMeshSection_LinearColor(0,V,Indices,N,UV,Colors,TArray<FProcMeshTangent>(),false);
}
void ACRRocketScar::Tick(float Delta)
{
    Super::Tick(Delta);if(!HasAuthority()||!bTrackedReceiver)return;
    auto* A=Receiver.Get();auto* P=Cast<ACRDestructibleProp>(A);
    auto* C=ReceiverComponent.Get();
    if(!IsValid(A)||A->IsActorBeingDestroyed()||(P&&P->DamageStage>=3)||!IsValid(C)||!C->IsCollisionEnabled()){Destroy();return;}
    if(Surface!=2)
    {
        FHitResult H;const FVector N=-GetActorForwardVector(),At=GetActorLocation();
        if(!C->LineTraceComponent(H,At+N*16,At-N*(Depth+16),FCollisionQueryParams(SCENE_QUERY_STAT(RocketScorchReceiver),true,this)))Destroy();
    }
}
void ACRRocketScar::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME_CONDITION(ACRRocketScar,Surface,COND_InitialOnly);DOREPLIFETIME_CONDITION(ACRRocketScar,Variant,COND_InitialOnly);
    DOREPLIFETIME_CONDITION(ACRRocketScar,Radius,COND_InitialOnly);DOREPLIFETIME_CONDITION(ACRRocketScar,Depth,COND_InitialOnly);DOREPLIFETIME_CONDITION(ACRRocketScar,BornAt,COND_InitialOnly);
}
