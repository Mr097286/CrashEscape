#include "CRPhaseEcho.h"
#include "CRPassBomb.h"
#include "CRPhysicsMeshReady.h"
#include "CRGame.h"
#include "CRVehicleUnderbody.h"
#include "CRGameplayExperiments.h"
#include "CRArenaFeatures.h"
#include "CRBowl.h"
#include "CRScenery.h"
#include "CRConceptRoute.h"
#include "CRWindingTrack.h"
#include "CRStuntRamp.h"
#include "CRChaosAbilities.h"
#include "CRDestructibleProp.h"
#include "CRTrackProp.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "PhysicsEngine/BodySetup.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

namespace
{
struct FEdge {FVector A,B;};
TMap<TWeakObjectPtr<UStaticMesh>,TArray<FEdge>> EdgeCache;
void ColliderEdges(UStaticMesh* Mesh,TArray<FEdge>& Out)
{
    // Cooked panels need not retain a second copy of all render vertices.
    // An edge belongs to two distinct convex face planes, so face
    // triangulation diagonals never become glowing lines.
    if(const auto* Body=Mesh->GetBodySetup())for(const auto& Box:Body->AggGeom.BoxElems)
    {
        const FVector Half(Box.X*.5,Box.Y*.5,Box.Z*.5);
        const FTransform Frame=Box.GetTransform();
        for(int Corner=0;Corner<8;++Corner)for(int Axis=0;Axis<3;++Axis)if((Corner&(1<<Axis))==0)
        {
            FVector Start((Corner&1)?Half.X:-Half.X,(Corner&2)?Half.Y:-Half.Y,(Corner&4)?Half.Z:-Half.Z);
            FVector End=Start;End[Axis]=Half[Axis];
            Out.Add({Frame.TransformPosition(Start),Frame.TransformPosition(End)});
        }
    }
    if(const auto* Body=Mesh->GetBodySetup())for(const auto& Hull:Body->AggGeom.ConvexElems)
    {
        TArray<FPlane> Planes;Hull.GetPlanes(Planes);
        for(int A=0;A<Hull.VertexData.Num();++A)for(int B=A+1;B<Hull.VertexData.Num();++B)
        {
            FVector FirstNormal=FVector::ZeroVector;bool Crease=false;
            for(const auto& Plane:Planes)
            {
                if(FMath::Abs(Plane.PlaneDot(Hull.VertexData[A]))>.2||FMath::Abs(Plane.PlaneDot(Hull.VertexData[B]))>.2)continue;
                const FVector Normal=Plane.GetNormal().GetSafeNormal();
                if(FirstNormal.IsNearlyZero())FirstNormal=Normal;
                else if(FMath::Abs(FVector::DotProduct(FirstNormal,Normal))<.999){Crease=true;break;}
            }
            const FVector Start=Hull.GetTransform().TransformPosition(Hull.VertexData[A]);
            const FVector End=Hull.GetTransform().TransformPosition(Hull.VertexData[B]);
            if(Crease&&FVector::DistSquared(Start,End)>64)Out.Add({Start,End});
        }
    }
}
// Cache geometric creases, not every triangle: triangulation diagonals never glow.
const TArray<FEdge>& MeshEdges(UStaticMesh* Mesh)
{
    // An editor load can still be cooking this panel's convex data. Never
    // cache an empty outline just because that asynchronous build is pending.
    CRReadyPhysicsMesh(Mesh);
    if(const auto* Found=EdgeCache.Find(Mesh))return *Found;
    for(auto It=EdgeCache.CreateIterator();It;++It)if(!It.Key().IsValid())It.RemoveCurrent();
    auto& Out=EdgeCache.Add(Mesh);
    if(!Mesh)return Out;
    if(!Mesh->bAllowCPUAccess||!Mesh->GetRenderData()||Mesh->GetRenderData()->LODResources.IsEmpty())
    {
        ColliderEdges(Mesh,Out);
        Out.Sort([](const FEdge& A,const FEdge& B){return FVector::DistSquared(A.A,A.B)>FVector::DistSquared(B.A,B.B);});
        if(Out.Num()>650)Out.SetNum(650);
        return Out;
    }
    const auto& LOD=Mesh->GetRenderData()->LODResources[0];
    const auto& Buffer=LOD.VertexBuffers.PositionVertexBuffer;
    TArray<FVector> Positions;TArray<uint32> Welded;TMap<FIntVector,uint32> Weld;
    for(uint32 I=0;I<Buffer.GetNumVertices();++I)
    {
        const FVector P(Buffer.VertexPosition(I));const FIntVector K(FMath::RoundToInt(P.X*10),FMath::RoundToInt(P.Y*10),FMath::RoundToInt(P.Z*10));
        uint32* Found=Weld.Find(K);if(Found)Welded.Add(*Found);else{const uint32 N=Positions.Add(P);Weld.Add(K,N);Welded.Add(N);}
    }
    struct FFaceEdge{uint32 A,B;FVector Normal;bool Crease=false;int Count=1;};
    TMap<uint64,FFaceEdge> Edges;TArray<uint32> Indices;LOD.IndexBuffer.GetCopy(Indices);
    for(int32 I=0;I+2<Indices.Num();I+=3)
    {
        const uint32 A=Welded[Indices[I]],B=Welded[Indices[I+1]],C=Welded[Indices[I+2]];
        const FVector N=FVector::CrossProduct(Positions[B]-Positions[A],Positions[C]-Positions[A]).GetSafeNormal();if(N.IsNearlyZero())continue;
        const uint32 Face[3]={A,B,C};for(int E=0;E<3;++E)
        {
            const uint32 X=FMath::Min(Face[E],Face[(E+1)%3]),Y=FMath::Max(Face[E],Face[(E+1)%3]);const uint64 Key=(uint64(X)<<32)|Y;
            if(auto* Old=Edges.Find(Key)){Old->Crease|=FVector::DotProduct(Old->Normal,N)<.78;Old->Count++;}
            else Edges.Add(Key,{X,Y,N,false,1});
        }
    }
    for(const auto& Pair:Edges){const auto& E=Pair.Value;if((E.Crease||E.Count==1)&&FVector::DistSquared(Positions[E.A],Positions[E.B])>64)Out.Add({Positions[E.A],Positions[E.B]});}
    // A completely smooth source can lack hard render creases. Use its
    // cooked outer contour rather than losing the phase outline entirely.
    if(Out.IsEmpty())ColliderEdges(Mesh,Out);
    Out.Sort([](const FEdge& A,const FEdge& B){return FVector::DistSquared(A.A,A.B)>FVector::DistSquared(B.A,B.B);});
    if(Out.Num()>650)Out.SetNum(650);return Out;
}
void Line(TArray<FVector>& V,TArray<int32>& T,const FVector& A,const FVector& B,float Width)
{
    const FVector D=(B-A).GetSafeNormal();if(D.IsNearlyZero())return;
    const FVector Side=FVector::CrossProduct(D,FMath::Abs(D.Z)>.9?FVector::RightVector:FVector::UpVector).GetSafeNormal()*Width;
    for(FVector S:{Side,FVector::CrossProduct(D,Side)}){const int32 I=V.Num();V.Append({A-S,A+S,B+S,B-S});T.Append({I,I+1,I+2,I,I+2,I+3});}
}
void Cosmetic(UPrimitiveComponent* C){C->SetCollisionEnabled(ECollisionEnabled::NoCollision);C->SetGenerateOverlapEvents(false);C->SetCanEverAffectNavigation(false);C->SetCastShadow(false);}

// Keep gameplay visibility separate from this local, temporary render mask.
// In particular, never turn a repaired or detached panel back on at expiry.
const FName PhaseHiddenTag(TEXT("CR_PhaseHiddenDetail"));
void HidePhaseDetail(UMeshComponent& Mesh)
{
    if(Mesh.bHiddenInGame)return;
    Mesh.ComponentTags.AddUnique(PhaseHiddenTag);
    Mesh.SetHiddenInGame(true);
}
void RestorePhaseParts(ACRVehicle* Car,TArray<FCRPhasePart>& Parts,UMaterialInterface* Phase)
{
    for(auto& P:Parts)if(IsValid(P.Mesh))
    {
        // A replicated repair or skin change may already have replaced a slot.
        const int32 Count=FMath::Min(P.Materials.Num(),P.Mesh->GetNumMaterials());
        for(int32 I=0;I<Count;++I)
            if(P.Mesh->GetMaterial(I)==Phase)P.Mesh->SetMaterial(I,P.Materials[I]);
        P.Mesh->SetCastShadow(P.Shadow);
    }
    Parts.Reset();
    if(!IsValid(Car)||Car->GetNetMode()==NM_DedicatedServer)return;
    TInlineComponentArray<UMeshComponent*,96> Meshes(Car);
    for(auto* M:Meshes)
        if(M->ComponentTags.Remove(PhaseHiddenTag))M->SetHiddenInGame(false);
}
bool PhaseShell(const UStaticMeshComponent* M,const ACRVehicle& Car)
{
    return M&&M->IsVisible()&&!M->bHiddenInGame&&M->GetStaticMesh()&&
        M!=Car.ShieldBubble&&!M->IsA<UInstancedStaticMeshComponent>();
}
}

UCRPhaseEcho::UCRPhaseEcho(){PrimaryComponentTick.bCanEverTick=true;PrimaryComponentTick.bStartWithTickEnabled=false;PrimaryComponentTick.TickGroup=TG_PrePhysics;SetIsReplicatedByDefault(true);}
bool UCRPhaseEcho::HasOutlineGeometry(UStaticMesh* Mesh){return !MeshEdges(Mesh).IsEmpty();}
void UCRPhaseEcho::BeginPlay(){Super::BeginPlay();Car=Cast<ACRVehicle>(GetOwner());if(Car)Car->AddTickPrerequisiteComponent(this);}
float UCRPhaseEcho::Clock() const{const auto* S=GetWorld()->GetGameState<ACRGameState>();return S?S->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();}
float UCRPhaseEcho::Remaining() const{return bPhased?FMath::Max(0.f,EndsAt-Clock()):0.f;}
float UCRPhaseEcho::DriveMultiplier() const
{
    if(!bPhased)return 1.f;const float Now=Clock();return 1.f+.30f*FMath::SmoothStep(0.f,.35f,Now-StartedAt)*FMath::SmoothStep(0.f,.45f,EndsAt-Now);
}
bool UCRPhaseEcho::IsSupport(const UPrimitiveComponent* C)
{
    if(!C)return false;if(C->ComponentHasTag(TEXT("CR_PhaseSupport")))return true;
    const auto* A=C->GetOwner();if(!A)return false;
    if(const auto* V=Cast<ACRBowl>(A))return C==V->Surface;
    if(const auto* V=Cast<ACRScenery>(A))return C==V->Ground;
    if(const auto* V=Cast<ACRConceptRoute>(A))return C==V->Road;
    if(const auto* V=Cast<ACRWindingTrack>(A))return C==V->Road;
    if(const auto* V=Cast<ACRStuntRamp>(A))return C==V->Surface;
    return A->ActorHasTag(TEXT("CR_PhaseSupport"));
}
void UCRPhaseEcho::SetPhaseCollision(bool Enabled)
{
    if(!Car||bCollisionApplied==Enabled)return;
    if(Enabled)
    {
        // Saved map components may have the old ignore-all response. Phase
        // bypasses vehicles and light props, not the terrain, walls or bridge rails.
        for(TActorIterator<AActor> It(GetWorld());It;++It)
        {
            TInlineComponentArray<UPrimitiveComponent*> Components(*It);
            const auto* Prop=Cast<ACRDestructibleProp>(*It);
            const bool Passable=It->IsA<ACRVehicle>()||It->IsA<ACRDriver>()||It->IsA<ACRTrackProp>()
                ||(Prop&&Prop->Kind!=ECRPropKind::Concrete&&Prop->Kind!=ECRPropKind::Rock);
            for(auto* C:Components){const auto Response=!IsSupport(C)&&Passable?ECR_Ignore:ECR_Block;if(C->GetCollisionResponseToChannel(Channel)!=Response)C->SetCollisionResponseToChannel(Channel,Response);}
        }
    }
    UBoxComponent* Bodies[]={Car->Collision,Car->CabinCollision};
    for(int I=0;I<2;++I)if(auto* B=Bodies[I])
    {
        if(Enabled){SavedResponses[I]=B->GetCollisionResponseToChannels();SavedTypes[I]=B->GetCollisionObjectType();B->SetCollisionObjectType(Channel);B->SetCollisionResponseToAllChannels(ECR_Ignore);B->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);B->SetCollisionResponseToChannel(ECC_WorldDynamic,ECR_Block);}
        else{B->SetCollisionObjectType(SavedTypes[I]);B->SetCollisionResponseToChannels(SavedResponses[I]);}
    }
    // Imported shell shares the chassis response while phased; otherwise its
    // newly added convex shapes would keep colliding after the root goes ghost.
    if(auto* Shell=Car->FindComponentByTag<UStaticMeshComponent>(TEXT("CR_FleetShellCollision")))
    {
        Shell->SetCollisionObjectType(Car->Collision->GetCollisionObjectType());
        Shell->SetCollisionResponseToChannels(Car->Collision->GetCollisionResponseToChannels());
        // The restored belt handles contacts with vehicles. Keep the imported
        // shell's independent terrain profile after leaving phase.
        if(!Enabled&&Car->Kind!=ECRVehicleKind::Ram)
            Shell->SetCollisionResponseToChannel(ECC_PhysicsBody,ECR_Ignore);
    }
    bCollisionApplied=Enabled;
}
bool UCRPhaseEcho::IsClear(const FTransform& Transform) const
{
    if(!Car)return false;FCollisionQueryParams Q(SCENE_QUERY_STAT(PhaseExit),false,Car);if(Car->Driver)Q.AddIgnoredActor(Car->Driver);
    FCollisionObjectQueryParams Objects;for(auto C:{ECC_WorldStatic,ECC_WorldDynamic,ECC_PhysicsBody,ECC_Pawn})Objects.AddObjectTypesToQuery(C);
    for(auto* B:{Car->Collision.Get(),Car->CabinCollision.Get()})
    {
        const FTransform Local=B->GetComponentTransform().GetRelativeTransform(Car->GetActorTransform());const FTransform At=Local*Transform;
        TArray<FOverlapResult> Hits;GetWorld()->OverlapMultiByObjectType(Hits,At.GetLocation(),At.GetRotation(),Objects,FCollisionShape::MakeBox(B->GetScaledBoxExtent()+FVector(3)),Q);
        for(const auto& H:Hits)
        {
            auto* C=H.GetComponent();if(!C||IsSupport(C)||C->GetCollisionResponseToChannel(ECC_PhysicsBody)!=ECR_Block)continue;
            if(const auto* V=Cast<ACRVehicle>(H.GetActor());V&&V->IsPhasing())continue;
            return false;
        }
    }
    if(auto* Shell=Car->FindComponentByTag<UStaticMeshComponent>(TEXT("CR_FleetShellCollision")))
    {
        const FBox Bounds=Shell->GetStaticMesh()->GetBoundingBox();TArray<FOverlapResult> Hits;
        GetWorld()->OverlapMultiByObjectType(Hits,Transform.TransformPosition(Bounds.GetCenter()),Transform.GetRotation(),Objects,FCollisionShape::MakeBox(Bounds.GetExtent()*Transform.GetScale3D()+FVector(3)),Q);
        for(const auto& H:Hits)
        {
            auto* C=H.GetComponent();if(!C||IsSupport(C)||C->GetCollisionResponseToChannel(ECC_PhysicsBody)!=ECR_Block)continue;
            if(const auto* V=Cast<ACRVehicle>(H.GetActor());V&&V->IsPhasing())continue;
            return false;
        }
    }
    return true;
}
bool UCRPhaseEcho::Activate()
{
    if(!Car)Car=Cast<ACRVehicle>(GetOwner());const auto* S=GetWorld()->GetGameState<ACRGameState>();
    if(!Car||!Car->HasAuthority()||bPhased||Car->IsTeleporting()||!Car->Driver||Car->Health<=0||!Car->UsesRigidBody()||!S||S->bOver||S->bLobby||S->bWaitingForHost||!IsClear(Car->GetActorTransform()))return false;
    if(ACRPassBomb::ForCar(Car))return false;
    ClearVisuals();LastClear=Car->GetActorTransform();ClearHistory.Reset();ClearHistory.Add(LastClear);StartedAt=Clock();EndsAt=StartedAt+Duration;bPhased=true;CRChaos::ShakeMonkeys(Car);Car->OilUntil=0;
    OnPhaseChanged();Car->ForceNetUpdate();return true;
}
void UCRPhaseEcho::Finish()
{
    // Usually restore at the exact current transform. If time expires inside
    // an obstacle, use the last clear point actually driven through, never an
    // invented destination or a vertical teleport. Momentum stays unchanged.
    if(!IsClear(Car->GetActorTransform()))
    {
        if(!IsClear(LastClear))
        {
            bool Found=false;
            for(int I=ClearHistory.Num()-1;I>=0;--I)if(IsClear(ClearHistory[I])){LastClear=ClearHistory[I];Found=true;break;}
            if(!Found)return; // Only if the entire recorded route is occupied: retain safe collision until a point clears.
        }
        const FVector V=Car->Collision->GetPhysicsLinearVelocity(),Spin=Car->Collision->GetPhysicsAngularVelocityInRadians();
        Car->SetActorTransform(LastClear,false,nullptr,ETeleportType::TeleportPhysics);Car->Collision->SetPhysicsLinearVelocity(V);Car->Collision->SetPhysicsAngularVelocityInRadians(Spin);
    }
    bPhased=false;OnPhaseChanged();Car->ForceNetUpdate();
}
void UCRPhaseEcho::OnPhaseChanged()
{
    if(!Car)Car=Cast<ACRVehicle>(GetOwner());if(!Car)return;
    SetPhaseCollision(bPhased);SetComponentTickEnabled(true);
    if(bPhased)
    {
        // A replicated re-entry can arrive before the previous trail fades.
        if(EndedVisualAt>=0)ClearVisuals();
        EndedVisualAt=-1;bEndWarningPlayed=false;
        CRVehicleUnderbody::RefreshCritical(*Car);
        if(!BodyMaterial)BuildVisuals();
    }
    else
    {
        EndedVisualAt=Clock();
        RestorePhaseParts(Car,Originals,BodyMaterial);
        if(LiveEdges)LiveEdges->SetVisibility(false);
        CRVehicleUnderbody::RefreshCritical(*Car);
    }
}
void UCRPhaseEcho::BuildVisuals()
{
    if(GetNetMode()==NM_DedicatedServer)return;
    auto* Body=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Abilities/M_PhaseBody.M_PhaseBody"));
    auto* Edge=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Abilities/M_PhaseEdge.M_PhaseEdge"));if(!Body||!Edge)return;
    BodyMaterial=UMaterialInstanceDynamic::Create(Body,this);EdgeMaterial=UMaterialInstanceDynamic::Create(Edge,this);
    TInlineComponentArray<UMeshComponent*,96> Meshes(Car.Get());
    TArray<FVector> V;TArray<int32> T;
    for(auto* Part:Meshes)
    {
        auto* M=Cast<UStaticMeshComponent>(Part);
        if(!M||M==Car->ShieldBubble||M->IsA<UInstancedStaticMeshComponent>())
        {
            if(Part->IsVisible()||M==Car->ShieldBubble)HidePhaseDetail(*Part);
            continue;
        }
        if(!PhaseShell(M,*Car))continue;
        FCRPhasePart P;P.Mesh=M;P.Shadow=M->CastShadow;for(int I=0;I<M->GetNumMaterials();++I){P.Materials.Add(M->GetMaterial(I));M->SetMaterial(I,BodyMaterial);}Originals.Add(P);M->SetCastShadow(false);
        const FTransform Frame=M->GetComponentTransform().GetRelativeTransform(Car->GetActorTransform());
        for(const auto& E:MeshEdges(M->GetStaticMesh()))Line(V,T,Frame.TransformPosition(E.A),Frame.TransformPosition(E.B),.28f);
    }
    LiveEdges=NewObject<UProceduralMeshComponent>(Car);LiveEdges->SetupAttachment(Car->GetRootComponent());Cosmetic(LiveEdges);LiveEdges->RegisterComponent();
    LiveEdges->CreateMeshSection_LinearColor(0,V,T,TArray<FVector>(),TArray<FVector2D>(),TArray<FLinearColor>(),TArray<FProcMeshTangent>(),false);LiveEdges->SetMaterial(0,EdgeMaterial);
    for(int E=0;E<3;++E)
    {
        auto* A=GetWorld()->SpawnActor<AActor>();auto* Root=NewObject<USceneComponent>(A);A->SetRootComponent(Root);Root->RegisterComponent();
        auto* M=UMaterialInstanceDynamic::Create(Body,this);M->SetScalarParameterValue(TEXT("Opacity"),0);EchoMaterials.Add(M);
        auto* EM=UMaterialInstanceDynamic::Create(Edge,this);EM->SetScalarParameterValue(TEXT("Opacity"),0);EchoEdges.Add(EM);
        for(const auto& P:Originals)
        {
            auto* C=NewObject<UStaticMeshComponent>(A);C->SetupAttachment(Root);C->SetStaticMesh(P.Mesh->GetStaticMesh());C->SetRelativeTransform(P.Mesh->GetComponentTransform().GetRelativeTransform(Car->GetActorTransform()));Cosmetic(C);C->RegisterComponent();
            for(int I=0;I<C->GetNumMaterials();++I)C->SetMaterial(I,M);
        }
        auto* Lines=NewObject<UProceduralMeshComponent>(A);Lines->SetupAttachment(Root);Cosmetic(Lines);Lines->RegisterComponent();Lines->CreateMeshSection_LinearColor(0,V,T,TArray<FVector>(),TArray<FVector2D>(),TArray<FLinearColor>(),TArray<FProcMeshTangent>(),false);Lines->SetMaterial(0,EM);
        A->SetActorHiddenInGame(true);Echoes.Add(A);EchoBorn.Add(-100);
    }
    LastEcho=Car->GetActorLocation();NextEcho=Clock()+.12f;EchoSlot=0;
}
void UCRPhaseEcho::UpdateVisuals(float Delta)
{
    const float Now=Clock();
    if(bPhased&&BodyMaterial)
    {
        // Model components, injury state and phase replicate independently.
        // Rebuild geometry only if the set of visible shell pieces changed.
        // A material-only refresh needs no geometry work.
        TInlineComponentArray<UMeshComponent*,96> Meshes(Car.Get());
        int32 Matched=0;
        bool Changed=false;
        for(auto* Part:Meshes)
        {
            if(Part==LiveEdges||Part->bHiddenInGame||!Part->IsVisible())continue;
            auto* M=Cast<UStaticMeshComponent>(Part);
            if(!PhaseShell(M,*Car)){if(!M||M->GetStaticMesh())HidePhaseDetail(*Part);continue;}
            auto* Saved=Originals.FindByPredicate([M](const FCRPhasePart& P){return P.Mesh==M;});
            if(!Saved||Saved->Materials.Num()!=M->GetNumMaterials()){Changed=true;break;}
            ++Matched;
            for(int32 I=0;I<Saved->Materials.Num();++I)if(M->GetMaterial(I)!=BodyMaterial)
            {
                Saved->Materials[I]=M->GetMaterial(I);
                M->SetMaterial(I,BodyMaterial);
            }
        }
        if(Changed||Matched!=Originals.Num())
        {
            ClearVisuals();
            BuildVisuals();
            if(!BodyMaterial)return;
        }
        const bool Cues=CRGameplay::Enabled(GetWorld(),CRGameplay::AbilityCues);
        const float Blend=FMath::SmoothStep(0.f,.3f,Now-StartedAt)*FMath::SmoothStep(0.f,Cues?.65f:.28f,EndsAt-Now);
        if(Cues&&!bEndWarningPlayed&&EndsAt-Now<.65f){bEndWarningPlayed=true;ACRFeedback::Sound(GetWorld(),Car->GetActorLocation(),TEXT("/Game/Audio/FX/SW_PhaseReturn.SW_PhaseReturn"),.4f);}
        BodyMaterial->SetScalarParameterValue(TEXT("Opacity"),FMath::Lerp(.85f,.15f,Blend));EdgeMaterial->SetScalarParameterValue(TEXT("Opacity"),FMath::Lerp(.2f,.85f,Blend));
        if(Echoes.Num()&&Now>=NextEcho&&FVector::DistSquared(LastEcho,Car->GetActorLocation())>FMath::Square(130.f))
        {
            auto* A=Echoes[EchoSlot].Get();A->SetActorTransform(Car->GetActorTransform());A->SetActorHiddenInGame(false);EchoBorn[EchoSlot]=Now;
            EchoSlot=(EchoSlot+1)%Echoes.Num();LastEcho=Car->GetActorLocation();NextEcho=Now+.23f;
        }
    }
    for(int I=0;I<Echoes.Num();++I)
    {
        const float Fade=FMath::Clamp(1.f-(Now-EchoBorn[I])/.7f,0.f,1.f);EchoMaterials[I]->SetScalarParameterValue(TEXT("Opacity"),Fade*.18f);EchoEdges[I]->SetScalarParameterValue(TEXT("Opacity"),Fade*.72f);Echoes[I]->SetActorHiddenInGame(Fade<=0);
    }
}
void UCRPhaseEcho::TickComponent(float Delta,ELevelTick Type,FActorComponentTickFunction* Function)
{
    Super::TickComponent(Delta,Type,Function);if(!Car)return;
    if(bPhased&&Car->HasAuthority())
    {
        const auto* S=GetWorld()->GetGameState<ACRGameState>();
        if(IsClear(Car->GetActorTransform()))
        {
            LastClear=Car->GetActorTransform();
            if(ClearHistory.IsEmpty()||FVector::DistSquared(ClearHistory.Last().GetLocation(),LastClear.GetLocation())>FMath::Square(75.f))
            {
                // Keep the start plus spaced samples of the actual driven trajectory.
                if(ClearHistory.Num()>=256)ClearHistory.RemoveAt(1);
                ClearHistory.Add(LastClear);
            }
        }
        if(Clock()>=EndsAt||!IsValid(Car->Driver)||Car->Health<=0||!S||S->bOver||S->bLobby||S->bWaitingForHost)Finish();
    }
    UpdateVisuals(Delta);
    if(!bPhased&&EndedVisualAt>=0&&Clock()-EndedVisualAt>.7f){ClearVisuals();SetComponentTickEnabled(false);}
}
void UCRPhaseEcho::ClearVisuals()
{
    RestorePhaseParts(Car,Originals,BodyMaterial);
    for(auto A:Echoes)if(IsValid(A))A->Destroy();Echoes.Reset();EchoMaterials.Reset();EchoEdges.Reset();EchoBorn.Reset();
    if(LiveEdges){LiveEdges->DestroyComponent();LiveEdges=nullptr;}BodyMaterial=nullptr;EdgeMaterial=nullptr;
}
void UCRPhaseEcho::EndPlay(const EEndPlayReason::Type Reason){SetPhaseCollision(false);ClearVisuals();Super::EndPlay(Reason);}
void UCRPhaseEcho::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME(UCRPhaseEcho,bPhased);DOREPLIFETIME(UCRPhaseEcho,StartedAt);DOREPLIFETIME(UCRPhaseEcho,EndsAt);}
