#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CRYardBase.generated.h"

class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

// Only the mechanism state and released bodies are networked. Each client
// constructs the same local chassis around the replicated mounting point.
UCLASS(Abstract, NotPlaceable)
class CRASHESCAPE_API ACRYardBase : public AActor
{
    GENERATED_BODY()
public:
    ACRYardBase();
    virtual void BeginPlay() override;
protected:
    USceneComponent* Pivot(FVector Pos,USceneComponent* Parent=nullptr);
    UStaticMeshComponent* Block(FVector Pos,FVector Size,FColor Color,bool Solid=false,FRotator Rot=FRotator::ZeroRotator,USceneComponent* Parent=nullptr);
    UStaticMeshComponent* Round(FVector Pos,FVector Size,FColor Color,bool Solid=false,FRotator Rot=FRotator::ZeroRotator,USceneComponent* Parent=nullptr);
private:
    UStaticMeshComponent* Part(UStaticMesh* Mesh,FVector Pos,FVector Size,FColor Color,bool Solid,FRotator Rot,USceneComponent* Parent);
    UPROPERTY() TObjectPtr<UStaticMesh> YardBox;
    UPROPERTY() TObjectPtr<UStaticMesh> YardCylinder;
    UPROPERTY() TObjectPtr<UMaterialInterface> YardPaint;
    UPROPERTY(Transient) TMap<uint32,TObjectPtr<UMaterialInterface>> Paints;
};

namespace CRYard
{
    void Install(UWorld* World);
}
