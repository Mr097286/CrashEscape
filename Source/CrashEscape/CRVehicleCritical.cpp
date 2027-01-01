#include "CRGame.h"
#include "CRPolishFX.h"
#include "CRVehicleUnderbody.h"
#include "CRPhysicsAudio.h"
#include "CRArenaFeatures.h"
#include "Components/BoxComponent.h"

void ACRVehicle::BeginCriticalFailure()
{
    if(!HasAuthority()||bBombShattered||IsCritical())return;
    // Server owns the hidden escape window. Fire and smoke communicate danger.
    Health=0;bCoasting=true;bHandbrake=false;SetDriveInput(0,0);
    if(Driver)Driver->SetRecoveryHeld(false);
    const auto* S=GetWorld()->GetGameState<ACRGameState>();
    CriticalExplodesAt=(S?S->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds())+3.f;
    CRVehicleUnderbody::RefreshCritical(*this);
    NextCriticalFX=0;ForceNetUpdate();
}

void ACRVehicle::UpdateCriticalFailure()
{
    const bool bCritical=IsCritical();
    const auto* S=GetWorld()->GetGameState<ACRGameState>();
    const float Now=S?S->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();
    if(bCritical&&HasAuthority()&&Now>=CriticalExplodesAt){ShatterFromBomb();return;}
    if(GetNetMode()==NM_DedicatedServer||!S||S->bLobby||S->bOver)return;
    const float Remaining=Health/MaxHealth();
    if(Remaining>.55f||(!bCritical&&Health<=0))return;
    if(!ACRPolishFX::NearView(GetWorld(),GetActorLocation(),4500))return;

    const bool bBurning=bCritical||Remaining<=.22f;
    const float Heat=bCritical?1.f-FMath::Clamp((CriticalExplodesAt-Now)/3.f,0.f,1.f):FMath::Clamp(1.f-Remaining/.22f,0.f,1.f)*.35f;
    const auto Extent=Collision->GetUnscaledBoxExtent();
    const bool bRearEngine=Kind==ECRVehicleKind::Klin||Kind==ECRVehicleKind::Kometa||Kind==ECRVehicleKind::Virazh;
    const FVector Engine=VisualRoot->GetComponentTransform().TransformPosition(FVector(Extent.X*(bRearEngine?-.60:.63),0,Extent.Z*.67));
    const FVector Motion=GetVelocity()*.11;
    if(Now>=NextSmoke)
    {
        NextSmoke=Now+(bCritical?.085f:bBurning?.13f:.21f);
        const FVector Behind=GetActorForwardVector()*(bRearEngine?21.f:-21.f);
        ACRPolishFX::Trail(GetWorld(),Engine+Behind+FVector(0,0,16),Motion+FVector(0,0,105),ACRPolishFX::MeteorSmoke,bBurning?.78f+Heat*.48f:.42f+(.55f-Remaining)*.85f);
    }
    if(bBurning&&Now>=NextCriticalFX)
    {
        NextCriticalFX=Now+(bCritical?.06f:.14f);
        ACRPolishFX::Trail(GetWorld(),Engine+FVector(0,0,15),Motion+FVector(0,0,105+Heat*70),ACRPolishFX::MeteorFire,bCritical?.71f+Heat*.51f:.52f+Heat*.30f);
        if(bCritical&&Heat>.35f)
            ACRPolishFX::Trail(GetWorld(),Engine+GetActorRightVector()*25.f,Motion+FVector(0,0,120),ACRPolishFX::MeteorFire,.43f+Heat*.3f);
    }
}
