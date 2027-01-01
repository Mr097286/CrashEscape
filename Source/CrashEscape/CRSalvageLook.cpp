#include "CRSalvageLook.h"
#include "CRGame.h"
#include "CRMovingFleetData.h"
#include "CRBonnetCuts.h"
#include "CRFleetPanelData.h"
#include "CRVehicleStyles.h"
#include "CRPhysicsAudio.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"

namespace
{
constexpr float FitTime=.35f;
const FName SplitTag(TEXT("CR_MagnetBonnet"));
FName PanelTag(int Slot){return FName(*FString::Printf(TEXT("CR_MagneticMount%d"),Slot));}
float Stamp(const ACRVehicle& Car)
{
    auto* W=Car.GetWorld();const auto* State=W->GetGameState();
    return float(State?State->GetServerWorldTimeSeconds():W->GetTimeSeconds());
}
int32 Axle(const CRMovingFleet::FModel* M,int32 Wheel)
{
    if(M)for(int32 I=0;I<M->Count;++I)
        if(M->Parts[I].Type==2&&Wheel--==0)return I;
    return INDEX_NONE;
}
UStaticMeshComponent* Mount(ACRVehicle& V,int32 Slot)
{
    if(Slot>=7)
    {
        if(V.HasJumpKartModel())return V.JumpKartParts.IsValidIndex(Slot-5)?V.JumpKartParts[Slot-5].Get():nullptr;
        const int32 I=Axle(CRMovingFleet::Find(V.Kind),Slot-7);
        return V.MechanicalParts.IsValidIndex(I)?V.MechanicalParts[I].Get():nullptr;
    }
    if(Slot==2&&CRBonnetCuts::Find(int(V.Kind)))return V.FindComponentByTag<UStaticMeshComponent>(TEXT("CR_LiftBonnet"));
    return V.PanelComponent(Slot);
}
bool Missing(ACRVehicle& Car,int32 Slot)
{
    if(Slot>=7)return Car.HasJumpKartModel()?bool(Car.DetachedModules&(1u<<(Slot-5))):Car.IsMechanicalWheelMissing(Slot-7);
    if(Slot==2&&CRBonnetCuts::Find(int32(Car.Kind)))return (Car.DetachedModules&(1u<<30))!=0;
    return Car.IsPanelDetached(Slot);
}
UStaticMesh* SourceMesh(ECRVehicleKind Kind,int32 Slot)
{
    if(Slot>=7)
    {
        const auto* M=CRMovingFleet::Find(Kind);
        const int32 I=Axle(M,Slot-7);
        if(I>=0)return LoadObject<UStaticMesh>(nullptr,M->Parts[I].Path);
    }
    else if(Slot>=0)
    {
        if(Slot==2)if(auto* Cut=CRBonnetCuts::Find(int32(Kind)))
        {
            const FString Path=Cut->Asset(true);
            return LoadObject<UStaticMesh>(nullptr,*(Path+TEXT(".")+FPaths::GetCleanFilename(Path)));
        }
        if(auto* Layout=CRFleetPanels::Find(Kind);Layout&&Layout->Parts[Slot].Path)
            return LoadObject<UStaticMesh>(nullptr,Layout->Parts[Slot].Path);
    }
    return nullptr;
}
}

void CRSalvageLook::Clear(ACRVehicle& V)
{
    if(!V.HasAuthority())return;
    TInlineComponentArray<UCRSalvageLook*> Parts(&V);
    for(auto* P:Parts)P->DestroyComponent();
}
void CRSalvageLook::Install(ACRVehicle& V,int32 Slot,ECRVehicleKind Donor,int32 DonorSlot,FVector SourcePos)
{
    if(!V.HasAuthority()||Slot<0||Slot>10||SourcePos.ContainsNaN())return;
    TInlineComponentArray<UCRSalvageLook*> Parts(&V);
    for(auto* Old:Parts)if(Old->Slot==Slot)Old->DestroyComponent();
    auto* L=NewObject<UCRSalvageLook>(&V);
    L->Slot=Slot;L->DonorSlot=DonorSlot;
    L->Model=uint8(Donor);L->Receiver=uint8(V.Kind);
    L->From=SourcePos;L->Started=Stamp(V);
    L->RegisterComponent();V.ForceNetUpdate();
}
UCRSalvageLook::UCRSalvageLook()
{
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.TickGroup=TG_PostPhysics;
}
void UCRSalvageLook::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UCRSalvageLook,Slot);
    DOREPLIFETIME(UCRSalvageLook,DonorSlot);
    DOREPLIFETIME(UCRSalvageLook,Model);
    DOREPLIFETIME(UCRSalvageLook,Receiver);
    DOREPLIFETIME(UCRSalvageLook,Started);
    DOREPLIFETIME(UCRSalvageLook,From);
}
void UCRSalvageLook::Unmask()
{
    if(Masked.IsValid())Masked->SetHiddenInGame(bWasHidden,false);
    Masked.Reset();
}
void UCRSalvageLook::OnComponentDestroyed(bool bHierarchy)
{
    if(!bHierarchy)
    {
        Unmask();
        if(IsValid(Piece))Piece->DestroyComponent();
        if(bFitted&&Slot>=0&&Slot<7)if(auto* Car=Cast<ACRVehicle>(GetOwner());IsValid(Car)&&!Car->IsActorBeingDestroyed())
        {
            if(bSplit)Car->Tags.Remove(SplitTag);
            Car->Tags.Remove(PanelTag(Slot));
            Car->RefreshFleetPanels();
            Car->RefreshDents();
        }
    }
    Super::OnComponentDestroyed(bHierarchy);
}
void UCRSalvageLook::TickComponent(float Delta,ELevelTick Type,FActorComponentTickFunction* Tick)
{
    Super::TickComponent(Delta,Type,Tick);
    auto* C=Cast<ACRVehicle>(GetOwner());
    if(!C||Slot<0||Slot>10||Receiver==255||Model==255)return;
    const float Age=Stamp(*C)-Started;
    const bool Lost=Missing(*C,Slot);
    if(C->Health<=0||C->bBombShattered||uint8(C->Kind)!=Receiver||(Lost&&(bFitted||Age>FitTime+.2f)))
    {
        if(Piece)Piece->SetVisibility(false);
        if(C->HasAuthority())DestroyComponent();
        return;
    }
    if(Age>=FitTime&&!Lost&&!bFitted)
    {
        bFitted=true;
        if(Slot==2&&CRBonnetCuts::Find(Receiver))
        {
            bSplit=true;C->Tags.AddUnique(SplitTag);
        }
        if(Slot<7)
        {
            // The common pristine mesh has no detachable panel. Keep its split
            // counterpart active before resolving this part's display socket.
            C->Tags.AddUnique(PanelTag(Slot));
            C->RefreshFleetPanels(true);C->RefreshDents();
        }
        if(Age<.58f&&C->GetNetMode()!=NM_DedicatedServer)
            UCRPhysicsAudio::Cue(GetWorld(),C->GetActorLocation(),TEXT("MetalHeavy"),.26f,1.35f);
    }
    if(C->GetNetMode()==NM_DedicatedServer)return;
    auto* Host=Mount(*C,Slot);
    if(!Piece)
    {
        Raw=SourceMesh(ECRVehicleKind(Model),DonorSlot);
        if(!Raw&&Host)Raw=Host->GetStaticMesh();
        if(!Raw)return;
        Piece=NewObject<UStaticMeshComponent>(C);Piece->SetupAttachment(C->VisualRoot);
        Piece->SetMobility(EComponentMobility::Movable);Piece->SetCanEverAffectNavigation(false);
        Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);Piece->SetGenerateOverlapEvents(false);
        Piece->ComponentTags.Add(TEXT("CR_MagneticPart"));
        Piece->SetStaticMesh(Raw);Piece->SetReceivesDecals(false);Piece->RegisterComponent();
        if(Slot<7)
        {
            if(auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype")))
            {
                Paint=UMaterialInstanceDynamic::Create(Base,this);
                const auto& Finish=CRVehicleStyles::Get(Model,0);
                const FColor Colour=Model==Receiver?Finish.Accent:Finish.Paint;
                Paint->SetVectorParameterValue(TEXT("Color"),FLinearColor::FromSRGBColor(Colour));
            }
        }
    }
    if(C->IsPhasing()||C->IsTeleporting()||C->IsHidden()||
        (bFitted&&(!Host||!Host->GetStaticMesh()||!Host->GetVisibleFlag())))
    {
        Piece->SetVisibility(false);return;
    }
    Piece->SetVisibility(true);
    // Keep an actual donor rim, rolling with the receiver's suspension.
    // Sheet metal is formed to the receiving seam on arrival. It follows
    // the car's hinge and the native piece underneath never double-renders.
    const bool Wheel=Slot>=7;
    UStaticMesh* Geometry=bFitted&&!Wheel?Host->GetStaticMesh().Get():Raw.Get();
    if(Piece->GetStaticMesh()!=Geometry)Piece->SetStaticMesh(Geometry);
    if(Paint)for(int32 I=0;I<Piece->GetNumMaterials();++I)
        if(Piece->GetMaterial(I)!=Paint)Piece->SetMaterial(I,Paint);
    const auto Box=Geometry->GetBounds();
    FQuat Q=C->VisualRoot->GetComponentQuat();
    FVector Scale=C->GetActorScale3D();
    FVector Centre=C->GetActorTransform().TransformPosition({122.,0.,46.});
    if(Host&&Host->GetStaticMesh())
    {
        const FTransform MountFrame=Host->GetComponentTransform();
        const auto Native=Host->GetStaticMesh()->GetBounds();
        Centre=MountFrame.TransformPosition(Native.Origin);
        Q=MountFrame.GetRotation();Scale=MountFrame.GetScale3D();
        if(Box.BoxExtent.GetMin()>.2&&Geometry!=Host->GetStaticMesh())
        {
            FVector Fit=Native.BoxExtent/Box.BoxExtent;
            if(Wheel)Fit.X=Fit.Z;
            Scale*=Fit;
        }
    }
    if(bFitted)
    {
        if(Masked.Get()!=Host){Unmask();Masked=Host;bWasHidden=Host->bHiddenInGame;}
        if(!Host->bHiddenInGame)Host->SetHiddenInGame(true,false);
    }
    else
    {
        const double U=FMath::Clamp(double(Age/FitTime),0.,1.);
        const double T=U*U*(3.-2.*U);
        const double Curve=4.*U*(1.-U);
        Centre=FMath::Lerp(FVector(From),Centre,T)+FVector(0,0,Curve*(Wheel?142.:198.));
        Q=Q*FQuat(FVector::RightVector,(1.-T)*(Wheel?4.8:1.75))*FQuat(FVector::UpVector,.57*Curve);
    }
    Piece->SetWorldTransform(FTransform(Q,Centre-Q.RotateVector(Box.Origin*Scale),Scale));
}
