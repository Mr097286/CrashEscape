#pragma once
#include "CRGame.h"
#include "Widgets/SLeafWidget.h"

namespace CRMinimap
{
    constexpr float HalfRange=14000.f;
    // North is world +X. Roads, positions and headings use the same basis.
    FVector2D Project(FVector World,FVector Center,FVector2D Size,float Range=HalfRange);
    FVector2D Direction(float Yaw);
    FVector2D ClampMarker(FVector2D Point,FVector2D Size,bool& bAtEdge);
    bool IsParticipant(const ACRDriver* Driver);
    FCRMinimapParticipant Sample(const ACRDriver* Driver);
    struct FTriangle { FVector A,B,C; FLinearColor Color; FBox2D Bounds; };
    struct FGeometryCache
    {
        TArray<FTriangle> Triangles;
        int32 Bowls=0,Roads=0,Bridges=0;
        void Build(UWorld* World);
    };
}

class SCRMinimap : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SCRMinimap) {}
        SLATE_ARGUMENT(TWeakObjectPtr<ACRController>,Controller)
        SLATE_ATTRIBUTE(TWeakObjectPtr<ACRDriver>,Subject)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args);
    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(218,218); }
    virtual void Tick(const FGeometry&,double,float) override;
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry&,const FSlateRect&,FSlateWindowElementList&,int32,const FWidgetStyle&,bool) const override;
    struct FMarker { int32 Id=0; FVector Position=FVector::ZeroVector; float Yaw=0; bool bOnFoot=false; };
    const TArray<FMarker>& VisibleParticipants() const { return Markers; }
    FVector CenterPosition() const { return Center; }
    const CRMinimap::FGeometryCache& MapGeometry() const { return Map; }
private:
    TWeakObjectPtr<ACRController> Controller;
    TAttribute<TWeakObjectPtr<ACRDriver>> Subject;
    TWeakObjectPtr<UWorld> CachedWorld;
    CRMinimap::FGeometryCache Map;
    TArray<FMarker> Markers;
    FCRMinimapFrame Previous,Current;
    FVector Center=FVector::ZeroVector;
    float Arrival=0,SelfYaw=0;
    int32 SelfId=0;
    bool bHasSubject=false,bSelfOnFoot=false;
};
