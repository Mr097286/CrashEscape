#pragma once

struct FProcMeshSection;

namespace CRMountainUV
{
    // Batches are in Unreal centimetres. The pass also applies a horizontal scale at upload.
    void Strata(FProcMeshSection& Section, double TileHeightMetres = 13., double XYScale = 1.);
    void Scree(FProcMeshSection& Section, double TileHeightMetres = 7.);
}
