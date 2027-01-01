#pragma once
#include "CoreMinimal.h"

class AActor;
class ACRVehicle;
class UProceduralMeshComponent;
class UPrimitiveComponent;
namespace CRPolarIce
{
    struct FTile
    {
        TWeakObjectPtr<UProceduralMeshComponent> Deck,Cracks,Shards,Details;
        FVector Centre=FVector::ZeroVector;
        int32 Wear=0;
        float BreakAt=-1.f,OpenAt=-1.f;
    };
    struct FContact
    {
        int32 Cell=INDEX_NONE;
        float LastSeen=-1.f,LastSpeed=0.f,LastBodyHit=-1.f;
    };
    struct FState
    {
        TArray<FTile> Tiles;
        TMap<TWeakObjectPtr<ACRVehicle>,FContact> Contacts;
        bool bBuilt=false;
    };
    void Build(AActor& Owner,FState& State);
    void Impact(FState& State,ACRVehicle& Car,UPrimitiveComponent* Deck,float Time,double Closing);
    void Tick(FState& State,TConstArrayView<ACRVehicle*> Cars,float Time,float Dt);
}

