#pragma once
#include "GameFramework/Actor.h"
#include "Engine/World.h"
#include "ProceduralMeshComponent.h"

// Uncooked standalone travel reruns native construction for disk-loaded actors.
// Their procedural sections and collision are already serialized in the map.
// Editor edits, fresh spawns, empty sections and explicit runtime reconstruction
// must still execute the generator.
inline bool CRReuseSavedGeometry(const AActor* Actor,UProceduralMeshComponent* Mesh)
{
    if(!Actor->HasAnyFlags(RF_WasLoaded)||!Actor->GetWorld()||!Actor->GetWorld()->IsGameWorld()||Actor->HasActorBegunPlay())return false;
    const auto* Section=Mesh?Mesh->GetProcMeshSection(0):nullptr;
    return Section&&Section->ProcVertexBuffer.Num()>0&&Section->ProcIndexBuffer.Num()>=3;
}
