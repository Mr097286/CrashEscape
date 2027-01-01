#pragma once
#include "CoreMinimal.h"
class AActor;
struct FProcMeshSection;
class UWorld;
// Course data is scoped per game world so multiple editor sessions can coexist.
struct FCRTrack
{
    explicit FCRTrack(const UWorld* World);
    explicit FCRTrack(bool InRiver):River(InRiver){}
    bool River;
    bool Polar=false;
    double Length() const;
    FVector Point(double S,double Side=0.,double Up=0.) const;
    FRotator Rotation(double S) const;
    double Project(const FVector& P,double& Out) const;
    double Branch(double Fraction,double& Alpha) const;
    bool InBranch(double Fraction,double Side) const;
    void Build(AActor* Owner) const;
};
namespace CRFoundryRoad
{
    double Length();
    FVector World(double X,double Y,double Z);
    FVector Point(double DistanceCM, double OffsetRightCM=0, double UpCM=0);
    FRotator Rotation(double DistanceCM);
    double Project(const FVector& Position,double& OutRightCM);
    void Build(AActor* Owner);
    void OpenBypass(FProcMeshSection& Section,const FString& Kind);
}