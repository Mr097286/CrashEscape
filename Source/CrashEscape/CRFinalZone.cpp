#include "CRFinalZone.h"
#include "CRGame.h"
#include "CRFinaleRules.h"
#include "CRBowl.h"
#include "CRGameplayExperiments.h"
#include "EngineUtils.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"

float ACRGameState::FinalZoneRadius() const
{
    if(!bOvertime||(GameplayFeatures&CRGameplay::FinalZone)==0)return FLT_MAX;
    const float T=FMath::Clamp((GetServerWorldTimeSeconds()-FinalZoneStartedAt-CRFinale::WarningSeconds)/CRFinale::ShrinkSeconds,0.f,1.f);
    return FMath::Lerp(CRFinale::StartRadius,CRFinale::EndRadius,T);
}
bool ACRGameState::OutsideFinalZone(const FVector& P) const{return P.SizeSquared2D()>FMath::Square(FinalZoneRadius());}
void ACRGameMode::UpdateFinalZone(float Delta)
{
    auto* S=GetGameState<ACRGameState>();const float Now=GetWorld()->GetTimeSeconds();
    if(!S||!S->bOvertime||S->bOver||S->bLobby||S->bWaitingForHost||!CRGameplay::Enabled(GetWorld(),CRGameplay::FinalZone)||Now<NextZoneDamage)return;
    NextZoneDamage=Now+CRFinale::DamagePeriod;
    // A full opening warning, then damage at a fixed rate independent of FPS.
    if(Now<S->FinalZoneStartedAt+CRFinale::DamageGraceSeconds)return;
    for(TActorIterator<ACRDriver> It(GetWorld());It;++It)
    {
        auto* D=*It;if(D->bDead||D->IsA<ACRMonkey>()||!D->GetController()||!S->OutsideFinalZone(D->GetActorLocation()))continue;
        D->LastDamageReason=TEXT("Вне безопасной зоны");D->DamageNoticeUntil=Now+1;
        if(D->Vehicle)D->Vehicle->Damage(D->Vehicle->MaxHealth()*CRFinale::CarDamageFraction,{},false,4);
        else D->Hurt(CRFinale::FootDamage, TEXT("Вне безопасной зоны"));
    }
}
ACRFinalZone::ACRFinalZone()
{
    bReplicates=true;bAlwaysRelevant=true;PrimaryActorTick.bCanEverTick=true;
    Border=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("FinalBoundary"));SetRootComponent(Border);
    Border->SetCollisionEnabled(ECollisionEnabled::NoCollision);Border->SetCanEverAffectNavigation(false);Border->SetCastShadow(false);
}
void ACRFinalZone::Tick(float Delta)
{
    Super::Tick(Delta);const auto* S=GetWorld()->GetGameState<ACRGameState>();
    if(!S||!S->bOvertime||S->bOver||!CRGameplay::Enabled(GetWorld(),CRGameplay::FinalZone)){Border->SetVisibility(false);return;}
    if(GetNetMode()==NM_DedicatedServer)return;
    const float Now=S->GetServerWorldTimeSeconds();if(Now<NextShape)return;NextShape=Now+.12f;
    Border->SetVisibility(true);const float Radius=S->FinalZoneRadius();
    if(Border->GetNumSections()==0)
    {
        // Resolve the telegraph once when the ring first appears.
        const FSoftObjectPath Path(TEXT("/Game/Prototype/Abilities/M_CombatTelegraph.M_CombatTelegraph"));
        auto* Base=Cast<UMaterialInterface>(Path.ResolveObject());
        if(!Base&&FPackageName::DoesPackageExist(Path.GetLongPackageName()))
            Base=Cast<UMaterialInterface>(Path.TryLoad());
        if(!Base)Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype"));
        if(auto* Material=Base?Border->CreateDynamicMaterialInstance(0,Base):nullptr)
        {
            Material->SetVectorParameterValue(TEXT("Color"),FLinearColor(.8f,.055f,.09f,1.f));
            Material->SetScalarParameterValue(TEXT("Opacity"),.65f);
        }
    }
    TArray<FVector> V;TArray<int32> I;TArray<FVector2D> UV;TArray<FLinearColor> Colors;
    constexpr int Segments=128;
    for(int K=0;K<=Segments;++K)
    {
        const float A=K*2*PI/Segments;const FVector Dir(FMath::Cos(A),FMath::Sin(A),0);
        const FVector P=Dir*Radius;FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(FinalBoundary),false,this);
        const float Z=GetWorld()->LineTraceSingleByObjectType(H,P+FVector(0,0,3000),P-FVector(0,0,1200),FCollisionObjectQueryParams(ECC_WorldStatic),Q)?float(H.ImpactPoint.Z):ACRBowl::HeightAt(P);
        V.Add(P-Dir*16+FVector(0,0,Z+8));V.Add(P+Dir*16+FVector(0,0,Z+8));
        UV.Append({FVector2D(K/8.f,0),FVector2D(K/8.f,1)});Colors.Append({FLinearColor(.8f,.055f,.09f,1),FLinearColor(.8f,.055f,.09f,1)});
        if(K){const int N=(K-1)*2;I.Append({N,N+1,N+3,N,N+3,N+2});}
    }
    Border->CreateMeshSection_LinearColor(0,V,I,TArray<FVector>(),UV,Colors,TArray<FProcMeshTangent>(),false);
}
