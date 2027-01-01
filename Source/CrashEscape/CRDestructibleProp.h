#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CRDestructibleProp.generated.h"
class UBoxComponent;
class UStaticMeshComponent;
class UStaticMesh;
class UInstancedStaticMeshComponent;
UENUM(BlueprintType)
enum class ECRPropKind:uint8 { Fence,Concrete,Tyres,OilBarrel,Tree,Rock };
UCLASS()
class CRASHESCAPE_API ACRDestructibleProp : public AActor
{
    GENERATED_BODY()
public:
    ACRDestructibleProp();
    virtual void OnConstruction(const FTransform& T) override;
    virtual void BeginPlay() override;
    virtual void NotifyHit(UPrimitiveComponent* MyComp,AActor* Other,UPrimitiveComponent* OtherComp,bool bSelfMoved,
        FVector HitLocation,FVector HitNormal,FVector NormalImpulse,const FHitResult& Hit) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Mesh;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Stump;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> RubberTyres;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Destruction") bool bArenaRubberFence=false;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Destruction") ECRPropKind Kind=ECRPropKind::Fence;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Destruction") TObjectPtr<UStaticMesh> IntactMesh;
    UPROPERTY(ReplicatedUsing=Rebuild,VisibleAnywhere,Category="Destruction") uint8 DamageStage=0;
    UFUNCTION(CallInEditor,BlueprintCallable,Category="Destruction") void Rebuild();
    bool ReceiveImpact(float Closing,const FVector& Point,AActor* Source);
    static void Blast(UWorld* W,const FVector& Point,float Radius,float Power,AActor* Source);
    UFUNCTION(NetMulticast,Unreliable) void BreakCue(FVector_NetQuantize Point,uint8 Stage,FVector_NetQuantize Incoming=FVector::ZeroVector);
private:
    UPROPERTY() TObjectPtr<UBoxComponent> WoodContact;
    bool ResolveImpact(float Closing,const FVector& Point,AActor* Source,bool bBlast,FVector ContactDirection=FVector::ZeroVector);
    void RebuildRubberFence();
    void ReleaseRubberFence(const FVector& Incoming);
    float NextImpact=0;
};

// Local, shared batches. Only the large gameplay debris (fallen trunks and
// detached rubber fences) needs rigid bodies and network movement.
UCLASS(NotPlaceable,Transient)
class ACRPropFragments : public AActor
{
    GENERATED_BODY()
public:
    ACRPropFragments();
    virtual void Tick(float DeltaSeconds) override;
    static void EmitWall(UWorld* World,const FVector& Point,const FVector& Outward,uint8 Stage);
    static void Emit(const ACRDestructibleProp& Prop,const FVector& Point,const FVector& Incoming,uint8 Stage);
    int32 ActiveCount() const { return Pieces.Num(); }
    static constexpr int32 Budget=96;
private:
    enum ELayer : uint8 { Wood,Stone,Rubber,Oil,Drum,Wall,Board,Post,ConcreteFace,LayerCount };
    static ACRPropFragments* FindOrSpawn(UWorld* World);
    void Spray(ELayer Material,const FVector& Point,const FVector& Incoming,uint8 Stage,const ACRDestructibleProp* Prop);
    struct FPiece
    {
        FVector Centre,Velocity,Axis,Scale;
        FVector RestNormal=FVector::UpVector;
        FQuat Rotation;
        float Spin=0,Age=0,Life=0;
        ELayer Layer=Wood;
        uint8 Bounces=0;
        bool bSection=false;
    };
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> FragmentLayers;
    TArray<FPiece> Pieces;
    TArray<FTransform> Transforms[LayerCount];
    int32 LastCount[LayerCount]={};
};
