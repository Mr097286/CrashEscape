#pragma once

#include "CoreMinimal.h"

class AActor;
class UProceduralMeshComponent;

namespace CRRaceCableFX
{
    /** Keep one visual with each launcher slot. Hide between shots. */
    struct FVisual
    {
        TWeakObjectPtr<UProceduralMeshComponent> Line;
        TWeakObjectPtr<UProceduralMeshComponent> Head;
        TArray<FVector> Positions,Normals;
        TArray<FColor> Colors;
        double LastAge=-1.;
        double Drop=0.,Bow=0.,Load=0.;
    };

    /** World-space sockets in centimetres. No physics or lifetime decisions here. */
    void Draw(AActor& Owner,FVisual& Visual,FVector Start,FVector End,double RestLength,double Age,bool Taut);
    void Hide(FVisual& Visual);
}
