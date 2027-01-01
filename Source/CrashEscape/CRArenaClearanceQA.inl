// Standalone inspection of the loaded derby map. Never alter live collision
// or move props out of the way to obtain a passing sample.
#include "CRConceptBowl.h"
#include "CRConceptRoute.h"
#include "CRWorkshopStart.h"
#include "CRWorkshopBoundary.h"
#include "CRSoftFloor.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/ShapeComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ProceduralMeshComponent.h"

namespace CRArenaClearance
{
static bool HasSkin(UPrimitiveComponent* C)
{
    if(!C||!C->IsRegistered()||!C->GetVisibleFlag()||C->bHiddenInGame||C->GetOwner()->IsHidden())return false;
    if(auto* Group=Cast<UInstancedStaticMeshComponent>(C);Group&&!Group->GetInstanceCount())return false;
    if(auto* Static=Cast<UStaticMeshComponent>(C))return Static->GetStaticMesh()!=nullptr;
    if(auto* Surface=Cast<UProceduralMeshComponent>(C)){
        for(int I=0;I<Surface->GetNumSections();++I)
            if(auto* Section=Surface->GetProcMeshSection(I);Section&&Section->bSectionVisible&&Section->ProcIndexBuffer.Num())return true;
        return false;
    }
    return C->IsA<UMeshComponent>();
}

static void Tick(UWorld* W)
{
    static TWeakObjectPtr<UWorld> Current;
    static int Phase=0,Errors=0;
    if(!W||W->GetNetMode()!=NM_Standalone)return;
    if(Current.Get()!=W){Current=W;Phase=Errors=0;}
    if(Phase>=2||W->GetTimeSeconds()<(Phase?8.f:2.f))return;
    ++Phase;
    int Solids=0,Skins=0,Proxies=0,Boundary=0,Unknown=0,Hits=0,Sweeps=0,Stale=0,Missing=0;
    TSet<UPrimitiveComponent*> Unmatched,Seen;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ArenaClearance),false);
    for(TActorIterator<AActor> It(W);It;++It)
    {
        auto* A=*It;
        if(A->IsA<APawn>()||A->IsA<ACRVehicle>()){Query.AddIgnoredActor(A);continue;}
        if(!A->GetActorEnableCollision())continue;
        TInlineComponentArray<UPrimitiveComponent*> Parts(A);
        for(auto* C:Parts)
        {
            if(!C->IsRegistered()||!C->IsCollisionEnabled()||C->GetCollisionResponseToChannel(ECC_PhysicsBody)!=ECR_Block)continue;
            if(auto* Group=Cast<UInstancedStaticMeshComponent>(C);Group&&!Group->GetInstanceCount())continue;
            if(auto* Static=Cast<UStaticMeshComponent>(C);Static&&!Static->GetStaticMesh())continue;
            ++Solids;
            if(auto* Surface=Cast<UProceduralMeshComponent>(C))
            {
                bool Cooked=false;
                for(int I=0;I<Surface->GetNumSections();++I)
                {
                    auto* S=Surface->GetProcMeshSection(I);
                    if(!S||!S->bEnableCollision||S->ProcIndexBuffer.IsEmpty())continue;
                    Cooked=true;
                    if(!S->bSectionVisible){
                        ++Stale;
                        UE_LOG(LogTemp,Display,TEXT("CR_CLEAR_SECTION owner=%s part=%s section=%d"),*A->GetName(),*C->GetName(),I);
                    }
                }
                if(!Cooked)continue;
            }
            if(HasSkin(C)){++Skins;continue;}
            // The workshop's perimeter bounds its wall and extends above
            // it to contain high jumps. It has separate boundary tests.
            if(A->IsA<ACRWorkshopBoundary>()&&C->IsA<UShapeComponent>()){++Boundary;continue;}
            // A hidden rigid body often drives a separate skin, e.g. a tyre.
            // Require a visible local counterpart, not just a visible owner.
            bool Covered=false;
            const FBox Body=C->Bounds.GetBox().ExpandBy(4.);
            for(auto* Piece:Parts)
                if(C!=Piece&&HasSkin(Piece)&&Piece->Bounds.GetBox().Intersect(Body)){Covered=true;break;}
            if(Covered){++Proxies;continue;}
            Unmatched.Add(C);
            if(++Unknown<=20)
                UE_LOG(LogTemp,Display,TEXT("CR_CLEAR_UNKNOWN owner=%s part=%s class=%s physics=%d location=%s extent=%s"),
                    *A->GetName(),*C->GetName(),*C->GetClass()->GetName(),int(C->IsPhysicsCollisionEnabled()),
                    *C->Bounds.Origin.ToString(),*C->Bounds.BoxExtent.ToString());
        }
    }
    auto Check=[&](FVector From,FVector To){
        FHitResult H;
        ++Sweeps;
        if(!W->SweepSingleByChannel(H,From,To,(To-From).Rotation().Quaternion(),ECC_PhysicsBody,
                FCollisionShape::MakeBox(FVector(142,78,32)),Query)||H.ImpactNormal.Z>.62)return;
        ++Hits;
        auto* C=H.GetComponent();
        if(!C||!Unmatched.Contains(C)||Seen.Contains(C))return;
        Seen.Add(C);
        UE_LOG(LogTemp,Display,TEXT("CR_CLEAR_HIT owner=%s part=%s location=%s"),*GetNameSafe(H.GetActor()),*GetNameSafe(C),*H.ImpactPoint.ToString());
    };
    const bool Workshop=CRWorkshopStart::Active(W),Oval=CRConceptBowl::IsActive(W);
    auto Floor=[&](FVector P){
        P.Z=Workshop?CRSoftFloor::Z(P.X,P.Y):Oval?CRConceptBowl::HeightAt(P):ACRBowl::HeightAt(P);
        return P;
    };
    TActorIterator<ACRBowl> Bowl(W);
    for(int I=0;I<96;++I)
    {
        const double A=2.*UE_DOUBLE_PI*I/96.;
        const FVector Dir=FVector(FMath::Cos(A)*(Oval?8400.:8000.),FMath::Sin(A)*6000.,0.);
        const FVector Lift(0,0,96);
        for(int R=0;R<40;++R)
        {
            const FVector P=Floor(Dir*(R*.05));
            Check(P+Lift,Floor(Dir*((R+1)*.05))+Lift);
            if(R<15&&Bowl)
            {
                FHitResult H;
                if(!Bowl->TraceSurface(H,P+Lift,P-Lift,Query))++Missing;
            }
        }
    }
    for(TActorIterator<ACRConceptRoute> It(W);It;++It)if(!It->bDirt)
    {
        const float Length=It->RouteLength();
        for(float D=200;D<Length-300;D+=180)
        {
            const FVector F=It->RouteDirection(D);
            for(double Lane:{-.55,0.,.55}){
                const FVector Offset=FVector(-F.Y,F.X,0.)*(Lane*It->Width*.5)+FVector(0,0,100);
                Check(It->RoutePoint(D)+Offset,It->RoutePoint(D+160)+Offset);
            }
        }
    }
    Errors+=Seen.Num()+Stale+Missing+int(!Bowl);
    UE_LOG(LogTemp,Display,TEXT("CR_CLEAR_RESULT map=%s pass=%d solids=%d skins=%d proxies=%d perimeter=%d unknown=%d sweeps=%d contacts=%d hidden_hits=%d stale_sections=%d missing_floor=%d errors=%d"),
        *W->GetMapName(),Phase,Solids,Skins,Proxies,Boundary,Unknown,Sweeps,Hits,Seen.Num(),Stale,Missing,Errors);
    if(Phase==2)FPlatformMisc::RequestExitWithStatus(false,Errors?1:0);
}
}
