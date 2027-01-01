#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CRPolishFX.generated.h"
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UPointLightComponent;
class UProceduralMeshComponent;
class ACRVehicle;
class ACRDriver;

// One local renderer per world. Cosmetic particles never collide or replicate.
UCLASS()
class CRASHESCAPE_API ACRPolishFX : public AActor
{
    GENERATED_BODY()
public:
    ACRPolishFX();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float Delta) override;
    static ACRPolishFX* Get(UWorld* World);
    static bool NearView(UWorld* World,const FVector& Point,float Distance=6500);
    enum EKind : uint8 {Smoke,Dust,Spark,Fire,Water,Skid,Electric,Ring,Portal,MudTrack,MeteorFire,MeteorSmoke,Count};
    enum EEvent : uint8 {Impact,Explosion,Launch,Landing,Shield,Boost,Arm,Spring,Teleport,Pickup,LandingSilent,VehicleExplosion,FootPulse,RocketBurst,FuelBurst};
    static void Burst(UWorld* World,const FVector& Point,EEvent Event,float Strength=1,const FVector& Normal=FVector::UpVector);
    static void Trail(UWorld* World,const FVector& Point,const FVector& Velocity,EKind Kind,float Size=1);
    static void MeteorTrail(UWorld* World,const FVector& Point,const FVector& Behind);
    static void MeteorImpact(UWorld* World,const FVector& Point);
    static void Contact(UWorld* World,const FVector& Point,const FVector& Out,const FVector& Motion,float Strength,uint8 Surface,uint8 Type=0);
    static void Magnet(UWorld* World,AActor* Source,AActor* Target);
    void Nitro(ACRVehicle& Car,const FVector& LocalNozzle,bool Twin);
    void Mark(const FVector& A,const FVector& B,const FVector& Normal,float Width=20,float Strength=1,bool Dirt=false);
    bool Wet(const FVector& Point) const;
    int32 ParticleCount() const {return Particles.Num();}
    int32 ContactChipCount() const {return ContactChips.Num();}
    static constexpr int32 Budget=640;
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> FXLayers;
    UPROPERTY() TObjectPtr<UPointLightComponent> BlastLight;
private:
    struct FBit {FVector Position,Velocity,Size;FQuat Rotation=FQuat::Identity;float Age=0,Life=1,Growth=0,Gravity=0,Opacity=1;uint8 Kind=0;bool bFresh=true;};
    struct FArc {TWeakObjectPtr<AActor> Source,Target;float Age=0;};
    struct FPuddle {FTransform Frame;FVector Center,Extent;};
    TArray<FBit> Particles;
    struct FContact {FVector Point;float Time;uint8 Type;};
    TArray<FContact> RecentContacts;
    TArray<FArc> Arcs;
    struct FNitro
    {
        TWeakObjectPtr<ACRVehicle> Car;
        TWeakObjectPtr<ACRDriver> Driver;
        FVector Nozzle=FVector::ZeroVector;
        float Age=0,Phase=0,Speed=0;
        bool Twin=false;
    };
    TArray<FNitro> Jets;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> JetMesh;
    TArray<FVector> JetVertices;
    TArray<FColor> JetColors;
    int32 JetCapacity=0;
    void DrawNitro(float Delta,const FVector& Eye);
    TArray<FPuddle> Puddles;
    int32 MarkCount=0;
    float BlastLightLeft=0,BlastLightPeak=0;
    bool bNewBlastLight=false;
    int32 Rendered[Count]={};
    TArray<FTransform> FrameTransforms[Count];
    TArray<float> FrameCustomData[Count];
    TArray<FTransform> NewLayerInstances;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> ContactLayers[2];
    struct FContactChip
    {
        FVector Position,Velocity,Size,Spin;
        FQuat Rotation;
        float Age=0,Life=1;
        int32 Layer=0;
        bool bBounced=false,bResting=false,bFresh=true;
    };
    static constexpr int32 ContactBudget=96;
    TArray<FContactChip> ContactChips;
    TArray<FTransform> ContactTransforms[2];
    TArray<float> ContactFade[2];
    int32 ContactRendered[2]={};
    FRandomStream ContactRandom{58073};
    void EmitContactChips(const FVector& Point,const FVector& Normal,const FVector& Along,float Strength);
    void TickContactChips(float Delta);
    void UpdateLayer(UInstancedStaticMeshComponent* Component,TArray<FTransform>& Transforms,const TArray<float>& CustomData,int32 Used,int32& PreviouslyUsed);
    FRandomStream Random{31791};
    void Add(EKind Kind,const FVector& Position,const FVector& Velocity,const FVector& Size,float Life,float Growth=0,float Gravity=0,const FQuat& Rotation=FQuat::Identity,float Opacity=1);
    void ReserveBurst(int32 Slots);
};
