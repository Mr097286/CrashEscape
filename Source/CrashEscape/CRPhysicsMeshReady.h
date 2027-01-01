#pragma once
#include "Engine/StaticMesh.h"
#if WITH_EDITOR
#include "StaticMeshCompiler.h"
#endif
// In editor builds an asynchronously compiled mesh may not yet have a body.
// Finish only this mesh before applying the one-shot launch velocity.
inline void CRReadyPhysicsMesh(UStaticMesh* Mesh)
{
#if WITH_EDITOR
    if(Mesh&&Mesh->IsCompiling())
    {
        UStaticMesh* Pending[]={Mesh};
        FStaticMeshCompilingManager::Get().FinishCompilation(Pending);
    }
#endif
}
