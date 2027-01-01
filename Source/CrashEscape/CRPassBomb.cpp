#include "CRPassBomb.h"
#include "CRTrio.h"
#include "CRArenaFeatures.h"
#include "CRPolishFX.h"
#include "CRCombatAbilities.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
bool Live(UWorld* W){const auto* S=W?W->GetGameState<ACRGameState>():nullptr;return S&&!S->bLobby&&!S->bOver&&!S->bWaitingForHost;}
void Cosmetic(UPrimitiveComponent* C){C->SetCollisionEnabled(ECollisionEnabled::NoCollision);C->SetCanEverAffectNavigation(false);C->SetCastShadow(false);}
bool Occupied(ACRVehicle* C){return IsValid(C)&&IsValid(C->Driver)&&!C->Driver->bDead&&C->Driver->Vehicle==C;}
bool Eligible(ACRVehicle* C){return Occupied(C)&&C->Health>0&&!C->IsPhasing()&&!ACRPassBomb::ForCar(C);}
}
ACRPassBomb::ACRPassBomb()
{
    bReplicates=true;bAlwaysRelevant=true;SetReplicateMovement(true);SetNetUpdateFrequency(30);
    PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.TickGroup=TG_PostPhysics;
    auto* Root=CreateDefaultSubobject<USceneComponent>(TEXT("Root"));SetRootComponent(Root);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    Ball=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BombSphere"));Ball->SetupAttachment(Root);Ball->SetStaticMesh(Sphere.Object);Ball->SetRelativeScale3D(FVector(.46));Cosmetic(Ball);
    Ember=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FuseEmber"));Ember->SetupAttachment(Root);Ember->SetStaticMesh(Sphere.Object);Ember->SetRelativeScale3D(FVector(.1));Cosmetic(Ember);
    Fuse=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("BurningFuse"));Fuse->SetupAttachment(Root);Cosmetic(Fuse);
    Countdown=CreateDefaultSubobject<UTextRenderComponent>(TEXT("Countdown"));Countdown->SetupAttachment(Root);Countdown->SetHorizontalAlignment(EHTA_Center);Countdown->SetWorldSize(31);Countdown->SetTextRenderColor(FColor(255,165,76));Cosmetic(Countdown);
}
float ACRPassBomb::Clock() const{const auto* S=GetWorld()->GetGameState<ACRGameState>();return S?S->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();}
float ACRPassBomb::Remaining() const{return ExpiresAt>0?FMath::Max(0.f,ExpiresAt-Clock()):0.f;}
ACRPassBomb* ACRPassBomb::ForCar(const ACRVehicle* C)
{
    if(!C||!C->GetWorld())return nullptr;
    for(TActorIterator<ACRPassBomb> It(C->GetWorld());It;++It)if(!It->bFinished&&It->Carrier==C)return *It;
    return nullptr;
}
void ACRPassBomb::BeginPlay()
{
    Super::BeginPlay();FlightEnds=Clock()+2.2f;
    if(GetNetMode()!=NM_DedicatedServer)
    {
        Ball->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_PickupBurgundy.M_PickupBurgundy")));
        Soot=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Abilities/M_PassBombSoot.M_PassBombSoot"));
        Fuse->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Abilities/M_PassBombFuse.M_PassBombFuse")));
        if(auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Abilities/M_SoftFX.M_SoftFX")))
        {auto* M=UMaterialInstanceDynamic::Create(Base,this);M->SetVectorParameterValue(TEXT("Color"),FLinearColor(12,2.8,.2));M->SetScalarParameterValue(TEXT("Opacity"),1);Ember->SetMaterial(0,M);}
    }
    RefreshCarrier();
}
bool ACRPassBomb::Throw(ACRDriver* D,const FVector& Aim)
{
    if(!D||!D->HasAuthority()||!D->Vehicle||D->bDead||!Live(D->GetWorld())||Aim.ContainsNaN()||D->Vehicle->IsPhasing())return false;
    auto* C=D->Vehicle.Get();const FVector Origin=C->GetActorLocation()+FVector(0,0,80);
    FVector Direction=(Aim-Origin).GetSafeNormal();if(Direction.IsNearlyZero())Direction=C->GetActorForwardVector();
    const FVector Start=Origin+Direction*290;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(BombMuzzle),false,D);Q.AddIgnoredActor(C);FHitResult H;
    // Never materialize a projectile through a wall or a nearby car.
    FVector Muzzle=Start;
    if(D->GetWorld()->SweepSingleByChannel(H,Origin,Start,FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(23),Q))Muzzle=H.Location-Direction*5;
    if(FVector::DotProduct(Muzzle-Origin,Direction)<30)return false;
    const FTransform T(Direction.Rotation(),Muzzle);
    auto* B=D->GetWorld()->SpawnActorDeferred<ACRPassBomb>(StaticClass(),T,D,D,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);if(!B)return false;
    B->SourceCar=C;B->FlightVelocity=Direction*3000+C->GetVelocity()*.35;B->FinishSpawning(T);return true;
}
bool ACRPassBomb::AttachToCar(ACRVehicle* C)
{
    if(!HasAuthority()||bFinished||!Live(GetWorld())||!Eligible(C)||(!bKnockout&&Clock()<C->ShieldUntil))return false;
    if(Carrier||(ExpiresAt>0&&Clock()>=ExpiresAt)||CRTrio::Allied(Cast<ACRDriver>(GetInstigator()),C->Driver))return false;
    Carrier=C;ExpiresAt=Clock()+(bKnockout?8.f:Duration);NextTransfer=Clock()+(bKnockout?.04f:.65f);FlightVelocity=FVector::ZeroVector;
    RefreshCarrier();ForceNetUpdate();
    if(C->Driver){C->Driver->PickupNotice=TEXT("На машине бомба! Передай её столкновением");C->Driver->PickupNoticeUntil=Clock()+3;C->Driver->ForceNetUpdate();}
    BurstCue(C->GetActorLocation()+FVector(0,0,100),false);return true;
}
bool ACRPassBomb::TryTransfer(ACRVehicle* C)
{
    if(!HasAuthority()||bFinished||!Live(GetWorld())||!Occupied(Carrier)||!Eligible(C)||Clock()<NextTransfer||Remaining()<=0||(!bKnockout&&Clock()<C->ShieldUntil)||C==Carrier)return false;
    if(CRTrio::Allied(Carrier->Driver,C->Driver)||(C==PreviousCarrier&&!bPreviousSeparated))return false;
    auto* Old=Carrier.Get();PreviousCarrier=Old;bPreviousSeparated=false;Carrier=C;NextTransfer=Clock()+.65f;
    // ExpiresAt deliberately stays untouched, including the final fraction of a second.
    RefreshCarrier();ForceNetUpdate();
    if(Old->Driver){Old->Driver->PickupNotice=TEXT("Бомба передана");Old->Driver->PickupNoticeUntil=Clock()+1.5f;Old->Driver->ForceNetUpdate();}
    if(C->Driver){C->Driver->PickupNotice=TEXT("БОМБА! Столкнись с другой машиной");C->Driver->PickupNoticeUntil=Clock()+2;C->Driver->ForceNetUpdate();}
    BurstCue(C->GetActorLocation()+FVector(0,0,100),false);return true;
}
void ACRPassBomb::Contact(ACRVehicle* A,ACRVehicle* B)
{
    if(!A||!B||!A->HasAuthority()||A==B)return;
    if(auto* Bomb=ForCar(A)){Bomb->TryTransfer(B);return;}
    if(auto* Bomb=ForCar(B))Bomb->TryTransfer(A);
}
void ACRPassBomb::ClearCoat()
{
    for(auto& C:Coats)if(IsValid(C.Mesh)&&C.Mesh->GetMaterial(C.Slot)==Soot)C.Mesh->SetMaterial(C.Slot,C.Previous);
    Coats.Reset();PaintedCar.Reset();
}
void ACRPassBomb::RefreshCarrier()
{
    ClearCoat();if(!IsValid(Carrier))return;
    PaintedCar=Carrier;FBox Body(ForceInit);
    TInlineComponentArray<UStaticMeshComponent*> Meshes(Carrier);
    for(auto* Mesh:Meshes)if(Mesh->IsVisible()&&!Mesh->bHiddenInGame&&Mesh!=Carrier->ShieldBubble&&Mesh->GetStaticMesh())
    {
        Body+=Mesh->GetStaticMesh()->GetBoundingBox().TransformBy(Mesh->GetComponentTransform().GetRelativeTransform(Carrier->GetActorTransform()));
        // Opaque temporary slots work on Nanite imports too. The original MIDs,
        // textures and damage parameters are retained and restored on transfer.
        if(Soot)for(int32 Slot=0;Slot<Mesh->GetNumMaterials();++Slot){FCRBombCoat C;C.Mesh=Mesh;C.Slot=Slot;C.Previous=Mesh->GetMaterial(Slot);Coats.Add(C);Mesh->SetMaterial(Slot,Soot);}
    }
    FuseBase=FVector(0,0,Body.IsValid?FMath::Clamp(Body.Max.Z,90.,300.)+1:180);
    Ball->SetVisibility(false);UpdateVisual();
}
void ACRPassBomb::UpdateVisual()
{
    if(GetNetMode()==NM_DedicatedServer)return;
    const bool Attached=IsValid(Carrier);Ball->SetVisibility(!Attached);Countdown->SetVisibility(Attached);Fuse->SetVisibility(Attached);Ember->SetVisibility(Attached);
    if(!Attached)return;
    if(PaintedCar!=Carrier)RefreshCarrier();
    for(auto& C:Coats)if(IsValid(C.Mesh)&&C.Mesh->GetMaterial(C.Slot)!=Soot){C.Previous=C.Mesh->GetMaterial(C.Slot);C.Mesh->SetMaterial(C.Slot,Soot);}
    SetActorTransform(Carrier->GetActorTransform());
    const float Fraction=FMath::Clamp(Remaining()/(bKnockout?8.f:Duration),0.f,1.f);const int Segments=16,Sides=6;
    TArray<FVector> V,N;TArray<FVector2D> UV;TArray<int32> T;
    auto Curve=[&](float S){return FuseBase+FVector(34*FMath::Sin(S*1.7f),12*FMath::Sin(S*2.2f),S*76);};
    for(int I=0;I<=Segments;++I)
    {
        const float S=float(I)/Segments*Fraction;const FVector P=Curve(S),D=(Curve(S+.01f)-P).GetSafeNormal();
        const FVector X=FVector::CrossProduct(D,FVector::RightVector).GetSafeNormal(),Y=FVector::CrossProduct(D,X);
        for(int J=0;J<Sides;++J){const float A=J*2*PI/Sides;const FVector Normal=X*FMath::Cos(A)+Y*FMath::Sin(A);V.Add(P+Normal*3.3);N.Add(Normal);UV.Add(FVector2D(S,J/float(Sides)));}
        if(I)for(int J=0;J<Sides;++J){const int A=(I-1)*Sides+J,B=(I-1)*Sides+(J+1)%Sides,C=I*Sides+J,Dd=I*Sides+(J+1)%Sides;T.Append({A,C,B,B,C,Dd});}
    }
    Fuse->CreateMeshSection_LinearColor(0,V,T,N,UV,TArray<FLinearColor>(),TArray<FProcMeshTangent>(),false);
    const FVector Tip=Curve(Fraction);Ember->SetRelativeLocation(Tip);Ember->SetRelativeScale3D(FVector(.085f+.035f*FMath::Square(FMath::Sin(Clock()*28))));
    Countdown->SetWorldLocation(Carrier->GetActorTransform().TransformPosition(FuseBase+FVector(0,0,135)));
    // The world-space distance font is numeric/Latin; localized instructions
    // remain in the HUD, where the full Cyrillic font is available.
    Countdown->SetText(FText::FromString(FString::Printf(TEXT("%.1f"),Remaining())));
    if(auto* PC=GetWorld()->GetFirstPlayerController()){FVector P;FRotator R;PC->GetPlayerViewPoint(P,R);Countdown->SetWorldRotation((P-Countdown->GetComponentLocation()).Rotation());Countdown->SetVisibility(FVector::DistSquared(P,Countdown->GetComponentLocation())<FMath::Square(4500.f));}
    const FVector WorldTip=GetActorTransform().TransformPosition(Tip);
    if(Clock()>NextSpark){NextSpark=Clock()+.10f;ACRPolishFX::Trail(GetWorld(),WorldTip,FVector(FMath::Sin(Clock()*19)*40,20,75),ACRPolishFX::Spark,.35f);ACRPolishFX::Trail(GetWorld(),WorldTip,FVector(0,0,35),ACRPolishFX::Smoke,.10f);}
    if(Clock()>NextBeep){NextBeep=Clock()+(Remaining()<3?.27f:.85f);ACRFeedback::Sound(GetWorld(),WorldTip,TEXT("/Game/Audio/FX/SW_Arm.SW_Arm"),.13f);}
}
void ACRPassBomb::Explode()
{
    if(!HasAuthority()||bFinished)return;bFinished=true;
    auto* C=Carrier.Get();ClearCoat();
    if(IsValid(C)&&C->Health>0)
    {
        if(C->Driver){C->Driver->LastDamageReason=TEXT("Взрыв переданной бомбы");C->Driver->DamageNoticeUntil=Clock()+3;}
        // Vehicle destruction emits the explosion once for every damage source.
        C->Damage(C->MaxHealth()*10,C->GetActorLocation(),false,0,true);
        UE_LOG(LogTemp,Display,TEXT("CR_PASS_BOMB_EXPLODED car=%s health=%.0f"),*C->GetName(),C->Health);
    }
    Destroy();
}
void ACRPassBomb::Tick(float Delta)
{
    Super::Tick(Delta);
    if(HasAuthority())
    {
        if(!Live(GetWorld())||(ExpiresAt>0&&(!IsValid(Carrier)||(!bKnockout&&Carrier->Health<=0)))){Destroy();return;}
        if(Carrier)
        {
            if(!PreviousCarrier.IsValid())bPreviousSeparated=true;
            else if(!bPreviousSeparated)
            {
                const float R=Carrier->Collision->GetScaledBoxExtent().Size2D()+PreviousCarrier->Collision->GetScaledBoxExtent().Size2D()+40;
                // The chassis box excludes the projecting wheels and bumpers. A
                // sustained scrape must end before a return pass becomes legal.
                const float Separation=bKnockout?FMath::Max(R,790.f):R;
                bPreviousSeparated=FVector::DistSquared2D(Carrier->GetActorLocation(),PreviousCarrier->GetActorLocation())>FMath::Square(Separation);
            }
            if(Remaining()<=0&&!bKnockout){Explode();return;}
        }
        else
        {
            if(Clock()>FlightEnds){Destroy();return;}
            FCollisionQueryParams Q(SCENE_QUERY_STAT(PassBombFlight),false,this);Q.AddIgnoredActor(SourceCar);Q.AddIgnoredActor(GetInstigator());
            FHitResult H;const FVector P=GetActorLocation(),End=P+FlightVelocity*Delta;
            if(GetWorld()->SweepSingleByChannel(H,P,End,FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(24),Q))
            {
                auto* C=Cast<ACRVehicle>(H.GetActor());if(!C)if(auto* D=Cast<ACRDriver>(H.GetActor()))C=D->Vehicle;
                if(!AttachToCar(C)){if(C&&Clock()<C->ShieldUntil)C->ShieldImpact(H.ImpactPoint);BurstCue(H.ImpactPoint,false);Destroy();return;}
            }
            else SetActorLocation(End);
        }
    }
    UpdateVisual();
}
void ACRPassBomb::BurstCue_Implementation(FVector_NetQuantize P,bool Explosion){ACRPolishFX::Burst(GetWorld(),P,Explosion?ACRPolishFX::Explosion:ACRPolishFX::Arm,Explosion?1.8f:.8f);}
void ACRPassBomb::EndPlay(const EEndPlayReason::Type Reason){ClearCoat();Super::EndPlay(Reason);}
void ACRPassBomb::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME(ACRPassBomb,Carrier);DOREPLIFETIME(ACRPassBomb,ExpiresAt);DOREPLIFETIME(ACRPassBomb,FlightVelocity);DOREPLIFETIME(ACRPassBomb,SourceCar);}
bool ACRPassBomb::DriveBot(ACRDriver* D)
{
    if(!D||!D->Vehicle||!D->HasAuthority()||!ForCar(D->Vehicle))return false;
    auto* Own=D->Vehicle.Get();ACRVehicle* Best=nullptr;float Score=FMath::Square(5500.f);
    for(TActorIterator<ACRVehicle> It(D->GetWorld());It;++It)
    {
        if(*It==Own||!Eligible(*It)||CRTrio::Allied(D,It->Driver)||D->Time()<It->ShieldUntil)continue;
        const FVector Offset=It->GetActorLocation()-Own->GetActorLocation();if(FMath::Abs(Offset.Z)>300)continue;
        float Dist=Offset.SizeSquared2D();if(Dist>=Score)continue;
        FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(BombBotSight),false,D);Q.AddIgnoredActor(Own);Q.AddIgnoredActor(*It);
        if(D->GetWorld()->LineTraceSingleByObjectType(H,Own->GetActorLocation()+FVector(0,0,65),It->GetActorLocation()+FVector(0,0,65),FCollisionObjectQueryParams(ECC_WorldStatic),Q))continue;
        Best=*It;Score=Dist;
    }
    if(!Best)return false;
    D->AbandonBotRepair(false);D->DriveBotTo(Best->GetActorLocation()+Best->GetVelocity()*.18,0,false);return true;
}