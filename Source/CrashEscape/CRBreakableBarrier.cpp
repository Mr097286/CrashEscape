#include "CRBowl.h"
#include "CRWorkshopStart.h"
#include "CRConceptBowl.h"
#include "CRGame.h"
#include "CRPolishFX.h"
#include "CRArenaFeatures.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "CRDestructibleProp.h"
#include "CRPhysicsAudio.h"
#include "ProceduralMeshComponent.h"
#include "Net/UnrealNetwork.h"

void ACRBowl::RebuildBarriers()
{
    UInstancedStaticMeshComponent* BarrierLayers[]={BreakableBarrier,ChippedBarrier,BreachedBarrier};
    const TCHAR* Names[]={TEXT("Intact"),TEXT("Chipped"),TEXT("Breached")};
    const bool Concept=CRConceptBowl::IsActive(GetWorld());
    auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_BreakableBarrier.M_BreakableBarrier"));
    if(Concept)
        if(auto* Yellow=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/ConceptBowl/MI_ConceptWall.MI_ConceptWall")))Material=Yellow;
    for(int32 i=0;i<3;++i)
    {
        auto* C=BarrierLayers[i];C->SetMobility(EComponentMobility::Movable);C->ClearInstances();C->SetNumCustomDataFloats(1);
        C->SetRemoveSwap();
        C->ComponentTags.AddUnique(TEXT("CR_ArenaBarrier"));
        const FString Path=FString::Printf(TEXT("/Game/Environment/Barrier/SM_Barrier%s.SM_Barrier%s"),Names[i],Names[i]);
        if(auto* Mesh=LoadObject<UStaticMesh>(nullptr,*Path))C->SetStaticMesh(Mesh);
        if(Material)C->SetMaterial(0,Material);
    }
    WallSegments.Init(FWallSegment(),192);
    AppliedWallStages.Init(255,48);
    ApplyBarrierDamage();
}
void ACRBowl::ApplyBarrierDamage()
{
    if(WallSegments.Num()!=192){RebuildBarriers();return;}
    const bool Concept=CRConceptBowl::IsActive(GetWorld());
    bool PaintChanged=false;
    for(int32 Group=0;Group<48;++Group)
    {
        const uint8 Damage=BarrierDamage.IsValidIndex(Group)?BarrierDamage[Group]:0;
        const uint8 Slot=Damage&&BarrierHitSlots.IsValidIndex(Group)?BarrierHitSlots[Group]:1;
        const uint8 State=Damage*4+Slot;
        if(AppliedWallStages[Group]==State)continue;
        UpdateWallSection(Group,Concept);
        AppliedWallStages[Group]=State;
        PaintChanged=true;
    }
    if(Concept&&PaintChanged)CRConceptBowl::RebuildWallPaint(*this);
}
void ACRBowl::UpdateWallSection(int32 Group,bool Concept)
{
    // Keep every untouched collider alive. Instance IDs survive swapping the
    // last panel into a gap, including two adjacent losses in the same frame.
    UInstancedStaticMeshComponent* WallLayers[]={BreakableBarrier,ChippedBarrier,BreachedBarrier};
    auto Perimeter=[Concept](float Angle){return Concept?CRConceptBowl::Point(Angle,1):PointOnPerimeter(Angle);};
    const float WallHeight=Concept?CRConceptBowl::WallHeight:130.f;
    const float WallDepth=Concept?2*CRConceptBowl::WallHalfDepth:36.f;
    const int32 Damage=BarrierDamage.IsValidIndex(Group)?BarrierDamage[Group]:0;
    const int32 Slot=BarrierHitSlots.IsValidIndex(Group)?BarrierHitSlots[Group]:1;
    const int32 Adjacent=Slot==3?2:Slot+1;
    for(int32 S=Group*4;S<Group*4+4;++S)
    {
        FWallSegment& Panel=WallSegments[S];
        const int32 Shape=Damage>=3?3:Damage&&S%4==Slot?Damage:Damage==2&&S%4==Adjacent?1:0;
        if(Panel.Layer!=Shape)
        {
            if(Panel.Instance.IsValid())WallLayers[Panel.Layer]->RemoveInstanceById(Panel.Instance);
            Panel=FWallSegment();
            if(Shape==3)continue;
            const FVector A=Perimeter(2*PI*S/192),B=Perimeter(2*PI*(S+1)/192),Mid=(A+B)*.5;
            if(!Concept&&(FMath::Abs(Mid.X)<850||FMath::Abs(Mid.Y)<850))continue;
            const FTransform Pose((B-A).Rotation(),Mid+FVector(0,0,WallHeight*.5f),
                FVector(FVector::Dist(A,B)/100,WallDepth/100,WallHeight/100));
            Panel.Instance=WallLayers[Shape]->AddInstanceById(Pose);
            Panel.Layer=Shape;
        }
        if(Panel.Instance.IsValid())WallLayers[Shape]->SetCustomDataValueById(Panel.Instance,0,float(Damage)/3);
    }
}
bool ACRBowl::HitBarrier(const FVector& Point,float Closing,AActor* Source)
{
    if(CRWorkshopStart::Active(GetWorld()))return false;
    const auto* State=GetWorld()->GetGameState<ACRGameState>();
    if(!HasAuthority()||!State||State->bLobby||State->bOver||State->bWaitingForHost||
        !FMath::IsFinite(Closing)||Point.ContainsNaN()||Closing<850||!Source)return false;
    const FVector Local=GetActorTransform().InverseTransformPosition(Point);
    const bool Concept=CRConceptBowl::IsActive(GetWorld());
    const float Edge=Concept?(CRConceptBowl::Radius(Local)-1)*CRConceptBowl::HalfWidth:BoundaryDistance(Local);
    const float Rim=Concept?CRConceptBowl::RimHeight:RimHeight;
    const float Top=Rim+(Concept?CRConceptBowl::WallHeight:130.f);
    if(FMath::Abs(Edge)>65||Local.Z<Rim-15||Local.Z>Top+15)return false;
    const float Now=GetWorld()->GetTimeSeconds();for(auto It=BarrierHitCooldown.CreateIterator();It;++It)if(!It.Key().IsValid()||It.Value()<=Now)It.RemoveCurrent();
    if(BarrierHitCooldown.Contains(Source))return false;
    const float Direction=Concept?CRConceptBowl::Angle(Local):FMath::Atan2(Local.Y,Local.X);
    const float Angle=FMath::Fmod(Direction+2*PI,2*PI);
    const int32 Segment=FMath::Clamp(FMath::FloorToInt(Angle/(2*PI)*192),0,191),Section=Segment/4;
    if(BarrierDamage.Num()!=48)BarrierDamage.SetNumZeroed(48);
    if(BarrierHitSlots.Num()!=48)BarrierHitSlots.SetNumZeroed(48);
    if(BarrierDamage[Section]>=3)return false;BarrierHitCooldown.Add(Source,Now+1.2f);
    if(!BarrierDamage[Section])BarrierHitSlots[Section]=Segment%4;
    // Perpendicular impact speed, so a fast scrape does not destroy the barrier.
    BarrierDamage[Section]=Closing>=2350?3:FMath::Min(3,int32(BarrierDamage[Section])+(Closing>2000?2:1));
    ApplyBarrierDamage();ForceNetUpdate();BarrierBreakCue(Point,BarrierDamage[Section]);
    return BarrierDamage[Section]>=3;
}
void ACRBowl::BarrierBreakCue_Implementation(FVector_NetQuantize Point,uint8 Stage)
{
    if(!ACRPolishFX::NearView(GetWorld(),Point,5000))return;
    const FVector Local=GetActorTransform().InverseTransformPosition(Point);
    const bool Concept=CRConceptBowl::IsActive(GetWorld());
    const float Angle=Concept?CRConceptBowl::Angle(Local):FMath::Atan2(Local.Y,Local.X);
    const auto Perimeter=[Concept](float A){return Concept?CRConceptBowl::Point(A,1):PointOnPerimeter(A);};
    const FVector Tangent=Perimeter(Angle+.012f)-Perimeter(Angle-.012f);
    const FVector Out=GetActorQuat().RotateVector(FVector(Tangent.Y,-Tangent.X,0).GetSafeNormal());
    ACRPolishFX::Burst(GetWorld(),Point,ACRPolishFX::LandingSilent,.35f+Stage*.21f);
    UCRPhysicsAudio::Cue(GetWorld(),Point,TEXT("StoneBreak"),.28f+Stage*.28f);
    ACRPropFragments::EmitWall(GetWorld(),Point,Out,Stage);
}
void ACRBowl::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME(ACRBowl,BarrierDamage);DOREPLIFETIME(ACRBowl,BarrierHitSlots);DOREPLIFETIME(ACRBowl,MeteorCraters);}
