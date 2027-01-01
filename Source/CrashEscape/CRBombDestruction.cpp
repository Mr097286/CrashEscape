#include "CRGame.h"
#include "CRRunoverFX.h"
#include "CRBombShard.h"
#include "CRPersistentDebris.h"
#include "CRFleetPanelData.h"
#include "CRMovingFleetData.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/InstancedStaticMeshComponent.h"

void ACRVehicle::RefreshBombWreck()
{
    if(!bBombShattered)return;
    SetActorHiddenInGame(true);SetActorEnableCollision(false);SetActorTickEnabled(false);
    TInlineComponentArray<UPrimitiveComponent*> Primitives(this);
    for(auto* P:Primitives){P->SetVisibility(false);P->SetSimulatePhysics(false);P->SetCollisionEnabled(ECollisionEnabled::NoCollision);}
}
void ACRVehicle::ShatterFromBomb()
{
    if(!HasAuthority()||bBombShattered)return;
    CancelPortalTransit();CriticalExplodesAt=0;
    for(TActorIterator<ACRDriver> It(GetWorld());It;++It)if(It->SideGrip.Car==this)It->ReleaseSideGrip(FVector::ZeroVector,true);
    // The burnt shell retains the original chassis mesh and settles under gravity.
    // Only the wheels and visible bolt-on pieces leave the shell.
    struct FPiece { UStaticMesh* Asset; FTransform Transform; };
    TOptional<FPiece> Hull;
    TArray<FPiece,TInlineAllocator<16>> Pieces;
    const auto* PanelModel=CRFleetPanels::Find(Kind);
    const auto* Body=HasMechanicalModel()?MechanicalParts[0].Get():HasJumpKartModel()?JumpKartChassis.Get():Parts[0].Get();
    if(FleetPanels[7]->GetVisibleFlag()&&FleetPanels[7]->GetStaticMesh())
        Hull=FPiece{FleetPanels[7]->GetStaticMesh(),FleetPanels[7]->GetComponentTransform()};
    else if(PanelModel&&PanelModel->Parts[7].Path&&!HasJumpKartModel())
    {
        const FTransform Frame=VisualRoot->GetComponentTransform();
        auto MakePiece=[&Frame](const CRFleetPanels::FPart& Part)->TOptional<FPiece>
        {
            if(!Part.Path)return {};
            auto* Asset=LoadObject<UStaticMesh>(nullptr,Part.Path);
            if(!Asset)return {};
            FTransform T=Frame;
            T.SetLocation(Frame.TransformPosition(Part.Offset));
            return FPiece{Asset,T};
        };
        Hull=MakePiece(PanelModel->Parts[7]);
        if(Hull.IsSet())for(int32 Slot=0;Slot<7;++Slot)
            if(auto Part=MakePiece(PanelModel->Parts[Slot]);Part.IsSet())Pieces.Add(Part.GetValue());
    }
    TInlineComponentArray<UStaticMeshComponent*> Sources(this);
    for(auto* Mesh:Sources)
    {
        // A lifted bonnet replaces the donor visually. Reuse its original
        // collision hull for the wreck rather than spawning a second body.
        if(Mesh->ComponentHasTag(TEXT("CR_LiftBody"))||Mesh->ComponentHasTag(TEXT("CR_LiftBonnet")))continue;
        if(Mesh==Body&&Mesh->GetVisibleFlag()&&Mesh->bHiddenInGame&&!Hull.IsSet()&&Mesh->GetStaticMesh())
            Hull=FPiece{Mesh->GetStaticMesh(),Mesh->GetComponentTransform()};
        if(!Mesh->IsVisible()||Mesh->bHiddenInGame||Mesh==ShieldBubble||!Mesh->GetStaticMesh())continue;
        if(WheelJoints.Contains(Mesh)||WheelBrakes.Contains(Mesh)||Mesh==TrackLinks)continue;
        const FPiece Piece{Mesh->GetStaticMesh(),Mesh->GetComponentTransform()};
        if(Mesh==FleetPanels[7]||Mesh==Body||Mesh==ImportedVehicleMesh||Mesh==TrapPickupMesh)
        {
            if(!Hull.IsSet())Hull=Piece;
            continue;
        }
        if(Pieces.Num()<14)Pieces.Add(Piece);
    }
    const FVector Origin=GetActorLocation(),Velocity=GetVelocity(),Travel=Velocity.GetClampedToMaxSize(1400)*.35;
    auto Spawn=[this](const FPiece& Part,bool bHull)
    {
        auto* Shard=GetWorld()->SpawnActorDeferred<ACRBombShard>(ACRBombShard::StaticClass(),Part.Transform,this,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if(!Shard)return Shard;
        Shard->Asset=Part.Asset;Shard->bCharredHull=bHull;
        Shard->FinishSpawning(Part.Transform);
        return Shard;
    };
    if(Hull.IsSet())
        if(auto* Shell=Spawn(Hull.GetValue(),true))
            Shell->Launch(Velocity.GetClampedToMaxSize(900)*.55,Collision->GetPhysicsAngularVelocityInDegrees().GetClampedToMaxSize(95)*.5);

    FRandomStream Random(9217+uint8(Kind)*97+ImpactCount);
    int32 Spawned=0;
    for(const auto& Part:Pieces)
    {
        auto* Shard=Spawn(Part,false);
        if(!Shard)continue;
        const FVector Centre=Part.Transform.TransformPosition(Part.Asset->GetBoundingBox().GetCenter());
        FVector Out=(Centre-Origin).GetSafeNormal2D();
        if(FMath::Abs(GetActorTransform().InverseTransformPosition(Centre).Y)<20)
            Out=(Out*.5+GetActorRightVector()*(Spawned%2?.85:-.85)).GetSafeNormal2D();
        Shard->Launch(Travel+Out*Random.FRandRange(260,580)+FVector(0,0,Random.FRandRange(150,325)),
            Random.VRand()*Random.FRandRange(85,220));
        ++Spawned;
    }
    Health=0;bBombShattered=true;ExplodeWreck();auto* Ejected=Driver.Get();
    if(Ejected)
    {
        const FVector Seat=Ejected->GetActorLocation();
        Ejected->ExitVehicle(true);
        // Exit normally grants grace time. It cannot save the occupant of an
        // already exploding vehicle; ordinary voluntary exits keep protection.
        Ejected->ProtectedUntil=0;
        Ejected->LastDamageReason=TEXT("Взрыв машины");
        Ejected->Kill();
        if(Ejected->bDead)ACRRunoverFX::Spawn(GetWorld(),Seat,Travel,this,Ejected,11,true);
        Ejected->ForceNetUpdate();
    }
    RefreshBombWreck();CRDebris::Schedule(this,CRDebris::Lifetime(0,true));ForceNetUpdate();
    UE_LOG(LogTemp,Display,TEXT("CR_BOMB_SHATTER kind=%d pieces=%d charred_hull=%d driver=%d"),uint8(Kind),Spawned,Hull.IsSet()?1:0,Ejected?1:0);
}
