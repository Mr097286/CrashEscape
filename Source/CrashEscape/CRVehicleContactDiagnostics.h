#pragma once
#include "CoreMinimal.h"
class ACRVehicle;
class AActor;
struct FHitResult;
class UPrimitiveComponent;
#if !UE_BUILD_SHIPPING
// Opt-in observers only. Never changes collision, input, velocity or timing.
namespace CRVehicleContactDiagnostics
{
struct FHit
{
    int32 Frame=-1,Kind=-1,Face=INDEX_NONE;
    double Time=0;
    FString Car,ContactComponent,OtherActor,OtherClass,OtherComponent;
    FVector Normal=FVector::ZeroVector,Impulse=FVector::ZeroVector,Point=FVector::ZeroVector;
    FVector BeforeVelocity=FVector::ZeroVector,AfterVelocity=FVector::ZeroVector;
    FVector CarLocation=FVector::ZeroVector; FRotator CarRotation=FRotator::ZeroRotator; FVector CarScale=FVector::OneVector;
    float AppliedThrottle=0;
    uint8 OtherObjectType=0,OtherCollision=0,OtherPhysicsResponse=0;
    bool InitialOverlap=false;
    static FString CsvHeader();
    FString Csv() const;
};
bool ReplaceMirageHullForQA(const FString& File);
bool ReplaceFleetHullForQA(int32 Kind,const FString& File);
void Reset();
void Observe(ACRVehicle* Car);
void SetFrame(int32 Frame);
TArray<FHit> Drain();
void Record(ACRVehicle* Car,UPrimitiveComponent* ContactComponent,AActor* Other,
    UPrimitiveComponent* OtherComponent,const FVector& Impulse,const FHitResult& Hit,const FVector& BeforeVelocity);
}
#endif
