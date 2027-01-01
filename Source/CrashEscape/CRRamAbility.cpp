#include "CRRamAbility.h"
#include "CRTrio.h"
#include "CRGame.h"
#include "CRPairSeparation.h"
#include "CRDestructibleProp.h"
#include "CRPassBomb.h"
#include "CRPolishFX.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Net/UnrealNetwork.h"
#include "EngineUtils.h"

namespace
{
constexpr float RamTail=.35f;
constexpr float PairWindow=1.2f;
float Clock(UWorld* W){const auto* S=W->GetGameState<ACRGameState>();return S?S->GetServerWorldTimeSeconds():W->GetTimeSeconds();}
FBox Hull(ACRVehicle* C)
{
    FBox B(ForceInit);TInlineComponentArray<UStaticMeshComponent*> Parts(C);
    for(auto* P:Parts)if(P!=C->ShieldBubble&&P->IsVisible()&&!P->bHiddenInGame&&P->GetStaticMesh()&&P->IsAttachedTo(C->VisualRoot))
        B+=P->GetStaticMesh()->GetBoundingBox().TransformBy(P->GetComponentTransform().GetRelativeTransform(C->GetActorTransform()));
    return B.IsValid?B:FBox(-C->Collision->GetScaledBoxExtent(),C->Collision->GetScaledBoxExtent());
}
}
ACRRamAbility::ACRRamAbility()
{
    bReplicates=true;bAlwaysRelevant=true;NetUpdateFrequency=30;PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.TickGroup=TG_PostPhysics;
    Hologram=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("RamBumper"));SetRootComponent(Hologram);
    Hologram->SetCollisionEnabled(ECollisionEnabled::NoCollision);Hologram->SetCastShadow(false);Hologram->SetReceivesDecals(false);Hologram->SetCanEverAffectNavigation(false);
    Glow=CreateDefaultSubobject<UPointLightComponent>(TEXT("CrimsonGlow"));Glow->SetupAttachment(Hologram);Glow->SetCastShadows(false);Glow->SetLightColor(FLinearColor(1,.075,.012));Glow->SetAttenuationRadius(500);Glow->SetIntensity(0);
}
float ACRRamAbility::Remaining() const{return FMath::Max(0.f,BornAt+Duration-Clock(GetWorld()));}
bool ACRRamAbility::IsArmed() const{return IsValid(Source)&&Source->Health>0&&HitAt<0&&Remaining()>0&&!Source->IsPhasing()&&!Source->IsTeleporting()&&Source->Driver&&!Source->Driver->bDead;}
ACRRamAbility* ACRRamAbility::ForCar(const ACRVehicle* Car)
{
    if(!IsValid(Car))return nullptr;
    for(TActorIterator<ACRRamAbility> I(Car->GetWorld());I;++I)
        if(I->Source==Car&&!I->IsActorBeingDestroyed()&&(I->HitAt<0.f||Clock(Car->GetWorld())-I->HitAt<RamTail))return *I;
    return nullptr;
}
bool ACRRamAbility::Activate(ACRDriver* D)
{
    if(!D||!D->HasAuthority()||D->bDead||!D->Vehicle)return false;
    auto* W=D->GetWorld();auto* S=W->GetGameState<ACRGameState>();auto* C=D->Vehicle.Get();
    if(!S||S->bOver||S->bLobby||S->bWaitingForHost||C->Health<=0||C->IsPhasing()||C->IsTeleporting()||ForCar(C))return false;
    auto* R=W->SpawnActorDeferred<ACRRamAbility>(StaticClass(),C->GetActorTransform(),D,D,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);if(!R)return false;
    const FBox B=Hull(C);R->Source=C;R->BornAt=D->Time();
    R->HalfSize=FVector(FMath::Clamp(B.GetExtent().X*.20,26.,49.),FMath::Clamp(B.GetExtent().Y*1.07,48.,250.),FMath::Clamp(B.GetExtent().Z*.57,34.,64.));
    R->LocalCenter=FVector(B.Max.X+R->HalfSize.X*.52,B.GetCenter().Y,FMath::Max(-C->WheelBottom()+R->HalfSize.Z*1.12+22.,B.GetCenter().Z-R->HalfSize.Z*.20));
    R->FinishSpawning(C->GetActorTransform());R->SetLifeSpan(Duration+.3f);R->AddTickPrerequisiteActor(C);R->ForceNetUpdate();return true;
}
bool ACRRamAbility::Strike(AActor* Other,const FVector& Point,float Closing)
{
    if(!HasAuthority()||!IsArmed()||!IsValid(Other)||Other==Source||Other==Source->Driver||!FMath::IsFinite(Closing)||Closing<350)return false;
    const FVector F=Source->GetActorForwardVector();
    const FVector Toward=(Point-Source->GetActorLocation()).GetSafeNormal2D();
    const float Forward=FMath::Max(float(FVector::DotProduct(Source->GetVelocity(),F)),float(FVector::DotProduct(Source->PreContactVelocity(),F)));
    if(Forward<250||FVector::DotProduct(F,Toward)<.60f)return false;
    auto* Victim=Cast<ACRVehicle>(Other);
    if(Victim&&(Victim->Health<=0||Victim->IsPhasing()||Victim->IsTeleporting()))return false;
    // A front sweep can fire before the physical hull settles. Keep an
    // invisible receipt for this pair only, independent of the VFX lifetime.
    HitAt=Clock(GetWorld());LastTarget=Other;ForceNetUpdate();SetLifeSpan(Victim?PairWindow:RamTail);
    if(Victim)
    {
        const bool Friendly=CRTrio::Allied(Source->Driver,Victim->Driver);
        if(!Friendly)ACRPassBomb::Contact(Source,Victim);
        const float M1=FMath::Max(1.f,Source->Collision->GetMass()),M2=FMath::Max(1.f,Victim->Collision->GetMass());
        const bool Shield=Victim->ShieldUntil>HitAt;
        auto* Guard=ForCar(Victim);const bool HeadOnGuard=Guard&&Guard->IsArmed()&&FVector::DotProduct(Victim->GetActorForwardVector(),-F)>.65f;
        const float Strength=Shield?.12f:HeadOnGuard?.45f:1.f;
        const float Extra=FMath::Clamp(Closing*.60f,220.f,850.f)*Strength;
        const FVector Axis=F.GetSafeNormal2D();
        for(auto* C:{Source.Get(),Victim}){C->bCoasting=true;C->Collision->SetEnableGravity(true);C->Collision->WakeAllRigidBodies();C->ForceNetUpdate();}
        CRPairSeparation::Apply(*Source->Collision,*Victim->Collision,Axis,Point,Axis*Closing,0.,Extra);
        // Keep the recoil and one spent ram receipt. No friendly bodywork,
        // detonation, shield consumption, reward or opponent marker.
        if(Friendly){ImpactCue(Point);return true;}
        const float Energy=.5f*(M1*M2/(M1+M2))*FMath::Square(Closing*.01f);
        const float Damage=FMath::Clamp(14.f+Energy/1600.f,14.f,64.f)*Strength;
        if(Shield)Victim->ShieldImpact(Point);
        else if(!HeadOnGuard)Victim->Damage(Damage,Point);
        // Physical recoil and audiovisual feedback do not wear the empowered
        // bumper, spend its HP, bend panels or detach wheels.
        Source->ImpactFeedback(Point,FMath::Clamp(Extra/1150.f,.18f,.72f));
        if(Source->Driver)
        {
            ++Source->Driver->RamHits;
            Source->Driver->PickupNotice=Shield?TEXT("Таран остановлен щитом"):HeadOnGuard?TEXT("Встречный таран"):TEXT("Багровый носорог · Попадание!");
            Source->Driver->PickupNoticeUntil=HitAt+2;
            Source->Driver->ForceNetUpdate();
        }
        if(Victim->Driver&&!Shield&&!HeadOnGuard){Victim->Driver->LastDamageReason=TEXT("Багровый носорог");Victim->Driver->DamageNoticeUntil=HitAt+2;Victim->Driver->ForceNetUpdate();}
        if(HeadOnGuard)
        {
            Guard->HitAt=HitAt;Guard->LastTarget=Source;Guard->ForceNetUpdate();Guard->SetLifeSpan(PairWindow);
            Victim->ImpactFeedback(Point,.28f);
            if(Victim->Driver)
            {
                ++Victim->Driver->RamHits;
                Victim->Driver->PickupNotice=TEXT("Встречный таран");
                Victim->Driver->PickupNoticeUntil=HitAt+2;
                Victim->Driver->ForceNetUpdate();
            }
        }
    }
    else
    {
        if(auto* P=Cast<ACRDestructibleProp>(Other))P->ReceiveImpact(Closing*1.65f,Point,Source);
        if(auto* P=Cast<UPrimitiveComponent>(Other->GetRootComponent());P&&P->IsSimulatingPhysics())P->AddImpulseAtLocation(F*FMath::Min(P->GetMass()*Closing*.8f,Source->Collision->GetMass()*600.f),Point);
        Source->Damage(FMath::Clamp(Closing*.003f,1.f,7.f),Point,true);
    }
    ImpactCue(Point);return true;
}
bool ACRRamAbility::ResolveContact(ACRVehicle* Car,AActor* Other,const FHitResult& Hit)
{
    auto* Target=Cast<ACRVehicle>(Other);
    ACRRamAbility* A=nullptr;
    ACRRamAbility* B=nullptr;
    for(TActorIterator<ACRRamAbility> It(Car->GetWorld());It;++It)
    {
        if(It->IsActorBeingDestroyed())continue;
        const bool Mine=It->Source==Car;
        if(!Mine&&(!Target||It->Source!=Target))continue;
        if(It->HitAt>=0.f)
        {
            if(It->LastTarget==(Mine?Other:Car)&&Clock(Car->GetWorld())-It->HitAt<(Target?PairWindow:RamTail))return true;
            continue;
        }
        if(Mine)A=*It;else B=*It;
    }
    if(!A&&!B)return false;
    if(FMath::Abs(Hit.ImpactNormal.Z)>.6f)return false;
    const FVector OV=Target?Target->PreContactVelocity():Other->GetVelocity();
    const float Closing=FMath::Max(0.f,float(FVector::DotProduct(Car->PreContactVelocity()-OV,-Hit.ImpactNormal)));
    if(A&&A->Strike(Other,Hit.ImpactPoint,Closing))return true;
    return B&&B->Strike(Car,Hit.ImpactPoint,Closing);
}
void ACRRamAbility::SweepFront()
{
    const FVector Center=Source->GetActorTransform().TransformPosition(LocalCenter);
    const FVector Velocity=Source->GetVelocity();
    if(bHavePrevious&&FVector::DistSquared(Center,PreviousCenter)<FMath::Square(1200.f))
    {
        FCollisionQueryParams Q(SCENE_QUERY_STAT(RamBumperSweep),false,this);Q.AddIgnoredActor(Source);if(Source->Driver)Q.AddIgnoredActor(Source->Driver);
        TArray<FHitResult> Hits;
        GetWorld()->SweepMultiByChannel(Hits,PreviousCenter,Center+Source->GetActorForwardVector()*2,Source->GetActorQuat(),ECC_Visibility,FCollisionShape::MakeBox(HalfSize*FVector(.9,.98,.92)),Q);
        for(const auto& H:Hits)
        {
            auto* Other=H.GetActor();if(!Other||Other->IsA<ACRDriver>()||FMath::Abs(H.ImpactNormal.Z)>.65f)continue;
            // A glancing side contact cannot spend the front bumper charge.
            if(!H.ImpactNormal.IsNearlyZero()&&FVector::DotProduct(-H.ImpactNormal,Source->GetActorForwardVector())<.35f)continue;
            const FVector Point=H.bStartPenetrating?Center+Source->GetActorForwardVector()*HalfSize.X:FVector(H.ImpactPoint);
            const float Closing=FVector::DotProduct(Velocity-Other->GetVelocity(),Source->GetActorForwardVector());
            if(Strike(Other,Point,Closing))break;
            // The first solid surface occludes targets further along the sweep.
            if(H.bBlockingHit)break;
        }
    }
    PreviousCenter=Center;bHavePrevious=true;
}
void ACRRamAbility::ImpactCue_Implementation(FVector Point)
{
    if(GetNetMode()==NM_DedicatedServer)return;
    ACRPolishFX::Burst(GetWorld(),Point,ACRPolishFX::Impact,1.7f);
}
void ACRRamAbility::Tick(float Delta)
{
    Super::Tick(Delta);const float Now=Clock(GetWorld());auto* S=GetWorld()->GetGameState<ACRGameState>();
    if(HitAt>=0.f&&Now-HitAt>=RamTail)
    {
        Hologram->SetVisibility(false);Glow->SetIntensity(0);SetActorTickEnabled(false);return;
    }
    if(!IsValid(Source)||Source->Health<=0||!Source->Driver||Source->IsPhasing()||Source->IsTeleporting()||!S||S->bOver||S->bLobby)
    {Hologram->SetVisibility(false);Glow->SetIntensity(0);if(HasAuthority())Destroy();return;}
    SetActorLocationAndRotation(Source->GetActorTransform().TransformPosition(LocalCenter),Source->GetActorRotation());
    if(HasAuthority()&&IsArmed())SweepFront();
    if(GetNetMode()==NM_DedicatedServer)return;
    if(!bBuilt)BuildVisual();
    const float Fade=FMath::SmoothStep(0.f,.14f,Now-BornAt)*(HitAt>=0?1-FMath::SmoothStep(0.f,.24f,Now-HitAt):FMath::SmoothStep(0.f,.22f,Remaining()));
    for(int I=0;I<2;++I)if(auto* M=Cast<UMaterialInstanceDynamic>(Hologram->GetMaterial(I)))M->SetScalarParameterValue(TEXT("Fade"),Fade);
    Hologram->SetVisibility(Fade>.001);Glow->SetIntensity(Fade*4500);Glow->SetRelativeLocation(FVector(HalfSize.X+20,0,30));
    if(Fade>.3f&&FMath::FloorToInt((Now-BornAt)*18)!=FMath::FloorToInt((Now-BornAt-Delta)*18))
    {
        const float Y=FMath::Sin((Now-BornAt)*43)*HalfSize.Y;
        const FVector P=GetActorTransform().TransformPosition(FVector(HalfSize.X+2,Y,HalfSize.Z*.6));
        ACRPolishFX::Trail(GetWorld(),P,Source->GetVelocity()*.65+GetActorForwardVector()*80+FVector(0,0,35),ACRPolishFX::Spark,.75f);
    }
}
void ACRRamAbility::BuildVisual()
{
    TArray<FVector> V,N;TArray<int32> Indices;TArray<FVector2D> UV;TArray<FLinearColor> Colors;
    auto Box=[&](FVector Center,FVector E,float Bevel)
    {
        for(int Axis=0;Axis<3;++Axis)for(int Sign:{-1,1})
        {
            const int A=(Axis+1)%3,B=(Axis+2)%3;const int Base=V.Num();
            auto Coord=[&](int Index,double Ext){const double Samples[]={-Ext,-Ext+Bevel*.3,-Ext+Bevel,0,Ext-Bevel,Ext-Bevel*.3,Ext};return Samples[Index];};
            for(int Y=0;Y<7;++Y)for(int X=0;X<7;++X)
            {
                FVector P=FVector::ZeroVector;P[Axis]=Sign*E[Axis];P[A]=Coord(X,E[A]);P[B]=Coord(Y,E[B]);
                const FVector Inner(FMath::Clamp(P.X,-E.X+Bevel,E.X-Bevel),FMath::Clamp(P.Y,-E.Y+Bevel,E.Y-Bevel),FMath::Clamp(P.Z,-E.Z+Bevel,E.Z-Bevel));
                const FVector Normal=(P-Inner).GetSafeNormal();V.Add(Center+Inner+Normal*Bevel);N.Add(Normal);UV.Add(FVector2D((P[A]/E[A]+1)*.5,(P[B]/E[B]+1)*.5));
                const float Edge=FMath::Max(FMath::Abs(P[A])/(E[A]+.001),FMath::Abs(P[B])/(E[B]+.001));Colors.Add(FLinearColor(FMath::SmoothStep(.84f,1.f,Edge),0,0,1));
            }
            for(int Y=0;Y<6;++Y)for(int X=0;X<6;++X){int I=Base+Y*7+X;if(Sign>0)Indices.Append({I,I+1,I+8,I,I+8,I+7});else Indices.Append({I,I+8,I+1,I,I+7,I+8});}
        }
    };
    const float W=HalfSize.Y,H=HalfSize.Z,D=HalfSize.X;
    Box(FVector::ZeroVector,FVector(D,W-10,H*.88),10);
    for(int Sign:{-1,1})
    {
        Box(FVector(-D*.25,Sign*(W-15),0),FVector(D*1.25,19,H),9);
        Box(FVector(D*.77,Sign*W*.48,0),FVector(17,15,H*1.10),8);
    }
    Hologram->CreateMeshSection_LinearColor(0,V,Indices,N,UV,Colors,TArray<FProcMeshTangent>(),false);
    if(auto* M=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Abilities/M_RamBody.M_RamBody")))Hologram->SetMaterial(0,UMaterialInstanceDynamic::Create(M,this));
    bBuilt=true;
}
void ACRRamAbility::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME(ACRRamAbility,Source);DOREPLIFETIME(ACRRamAbility,BornAt);DOREPLIFETIME(ACRRamAbility,HitAt);DOREPLIFETIME(ACRRamAbility,LocalCenter);DOREPLIFETIME(ACRRamAbility,HalfSize);}
