#include "CRConceptRoute.h"
#include "CRPhysicsAudio.h"
#include "CRGame.h"
#include "CRPolishFX.h"
#include "CRPanelDebris.h"
#include "CRBridgeFractureData.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/BoxComponent.h"
#include "ProceduralMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

namespace
{
// The replicated damage list uses nonnegative rail IDs and negative support /
// span IDs, so late-joining clients reconstruct exactly the same missing parts.
TMap<TWeakObjectPtr<ACRConceptRoute>,TArray<FTransform>> IntactSupports;
TMap<TWeakObjectPtr<ACRConceptRoute>,double> SupportCooldown;
const TArray<FTransform>& SupportLayout(ACRConceptRoute* Route)
{
    for(auto It=IntactSupports.CreateIterator();It;++It)if(!It.Key().IsValid())It.RemoveCurrent();
    for(auto It=SupportCooldown.CreateIterator();It;++It)if(!It.Key().IsValid())It.RemoveCurrent();
    auto* Found=IntactSupports.Find(Route);if(Found)return *Found;
    auto& Layout=IntactSupports.Add(Route);
    for(int I=0;I<Route->Piers->GetInstanceCount();++I){FTransform T;Route->Piers->GetInstanceTransform(I,T);Layout.Add(T);}return Layout;
 }
// Rails and deck use different section lengths. Clip at the actual failed span
// boundaries so that no supported rail is removed and no rail floats in mid-air.
void RemoveRailSpan(ACRConceptRoute* Route,float Begin,float End)
{
    struct FVertex { FProcMeshVertex V; float D; };
    auto Clip=[](const TArray<FVertex>& Input,float Limit,bool Below)
    {
        TArray<FVertex> Out;if(Input.IsEmpty())return Out;
        FVertex A=Input.Last();bool AInside=Below?A.D<=Limit:A.D>=Limit;
        for(const FVertex& B:Input)
        {
            const bool BInside=Below?B.D<=Limit:B.D>=Limit;
            if(AInside!=BInside)
            {
                const float T=(Limit-A.D)/(B.D-A.D);FVertex C=A;C.D=Limit;
                C.V.Position=FMath::Lerp(A.V.Position,B.V.Position,T);
                C.V.Normal=FMath::Lerp(A.V.Normal,B.V.Normal,T).GetSafeNormal();
                C.V.UV0=FMath::Lerp(A.V.UV0,B.V.UV0,T);
                C.V.Tangent.TangentX=FMath::Lerp(A.V.Tangent.TangentX,B.V.Tangent.TangentX,T).GetSafeNormal();
                Out.Add(C);
            }
            if(BInside)Out.Add(B);A=B;AInside=BInside;
        }
        return Out;
    };
    for(int Section=0;Section<Route->Guardrails->GetNumSections();++Section)
    {
        const FProcMeshSection* S=Route->Guardrails->GetProcMeshSection(Section);
        if(!S||S->ProcIndexBuffer.IsEmpty())continue;
        TArray<float> Dist;float Min=MAX_flt,Max=-MAX_flt;
        for(const auto& V:S->ProcVertexBuffer)
        {
            const float D=Route->NearestDistance(Route->GetActorTransform().TransformPosition(V.Position));
            Dist.Add(D);Min=FMath::Min(Min,D);Max=FMath::Max(Max,D);
        }
        if(Max<=Begin+.01f||Min>=End-.01f)continue;
        const bool Collision=S->bEnableCollision;
        TArray<FVector> Pos,Normals;TArray<FVector2D> UV;TArray<FColor> Colors;
        TArray<FProcMeshTangent> Tangents;TArray<int32> Indices;
        auto Append=[&](const TArray<FVertex>& Poly)
        {
            for(int J=1;J+1<Poly.Num();++J)
            {
                if(FVector::CrossProduct(Poly[J].V.Position-Poly[0].V.Position,Poly[J+1].V.Position-Poly[0].V.Position).SizeSquared()<.0001)continue;
                for(int K:{0,J,J+1})
                {const auto& V=Poly[K].V;Indices.Add(Pos.Num());Pos.Add(V.Position);Normals.Add(V.Normal);UV.Add(V.UV0);Colors.Add(V.Color);Tangents.Add(V.Tangent);}
            }
        };
        for(int I=0;I+2<S->ProcIndexBuffer.Num();I+=3)
        {
            TArray<FVertex> Triangle;
            for(int J=0;J<3;++J){const int K=S->ProcIndexBuffer[I+J];Triangle.Add({S->ProcVertexBuffer[K],Dist[K]});}
            Append(Clip(Triangle,Begin,true));Append(Clip(Triangle,End,false));
        }
        if(Indices.IsEmpty())Route->Guardrails->ClearMeshSection(Section);
        else Route->Guardrails->CreateMeshSection(Section,Pos,Indices,Normals,UV,Colors,Tangents,Collision);
    }
}
// Only the authority creates substantial rubble. Existing replicated panel
// actors provide collision, movement replication and supported-piece cleanup.
void ReleaseStructure(ACRConceptRoute* Route,int Chunk,const TArray<FTransform>& Pillars)
{
    if(!Route->HasAuthority())return;
    int Count=0;for(TActorIterator<ACRPanelDebris> It(Route->GetWorld());It;++It)if(It->bStructural)++Count;
    auto Piece=[&](const FTransform& T,float Mass,const TCHAR* Family,int Index,UMaterialInterface* Material)
    {
        if(Count>=96)return;
        const FString Name=FString::Printf(TEXT("SM_Bridge%s_%d"),Family,Index);
        auto* FragmentMesh=LoadObject<UStaticMesh>(nullptr,*(TEXT("/Game/Environment/BridgeFractures/")+Name+TEXT(".")+Name));
        if(!FragmentMesh)return;
        auto* A=Route->GetWorld()->SpawnActorDeferred<ACRPanelDebris>(ACRPanelDebris::StaticClass(),T,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if(!A)return;++Count;A->bStructural=true;A->PartMass=Mass;
        // Preserve the road on top; the separate cut-face slot exposes concrete.
        A->PanelMaterial=Material;
        A->FinishSpawning(T);A->LaunchPanel(FragmentMesh,FVector::ZeroVector);
        // Gravity and subsequent contacts provide momentum, not a launch effect.
        A->Mesh->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
    };
    const float Begin=Chunk*800.f,End=FMath::Min(Begin+800.f,Route->RouteLength());
    const FVector P0=Route->RoutePoint(Begin),P1=Route->RoutePoint(End),Forward=(P1-P0).GetSafeNormal();
    const FVector Right=FVector::CrossProduct(FVector::UpVector,Forward).GetSafeNormal();
    const FQuat Rotation=FRotationMatrix::MakeFromXY(Forward,Right).ToQuat();
    const FVector Scale((P1-P0).Size()/800.f,Route->Width/1450.f,Route->DeckThickness/110.f);
    const FVector SpanCentre=(P0+P1)*.5-FVector(0,0,Route->DeckThickness*.5);
    for(int I=0;I<6;++I)
    {
        const auto& Data=CRBridgeFracture::Slab[I];
        const FVector Centre=SpanCentre+Rotation.RotateVector(Data.Centre*Scale);
        Piece(FTransform(Rotation,Centre,Scale),4200*Data.Fraction,TEXT("Slab"),I,Route->Road->GetMaterial(0));
    }
    for(int I=0;I<4;++I)
    {
        const auto& Data=CRBridgeFracture::Rail[I];
        const FVector Centre=(P0+P1)*.5+Rotation.RotateVector(FVector(Data.Centre.X*Scale.X,FMath::Sign(Data.Centre.Y)*(Route->Width*.5-8),Data.Centre.Z-55));
        Piece(FTransform(Rotation,Centre,FVector(Scale.X,1,1)),600*Data.Fraction,TEXT("Rail"),I,nullptr);
    }
    for(const FTransform& Pillar:Pillars)for(int Z=0;Z<3;++Z)
    {
        const auto& Data=CRBridgeFracture::Pier[Z];
        const FVector TemplateToCube(100.f/220,100.f/220,100.f/600);
        FTransform Fragment=Pillar;
        Fragment.SetLocation(Pillar.TransformPosition(Data.Centre*TemplateToCube));
        Fragment.SetScale3D(Pillar.GetScale3D()*TemplateToCube);
        Piece(Fragment*Route->GetActorTransform(),900*Data.Fraction,TEXT("Pier"),Z,nullptr);
    }
}
}

void ACRConceptRoute::ApplyRailDamage()
{
    if(BrokenRailPanels.ContainsByPredicate([](int32 P){return P<=-100000;}))
    {
        const auto Layout=SupportLayout(this);Piers->ClearInstances();
        for(int I=0;I<Layout.Num();++I)if(!BrokenRailPanels.Contains(-200000-I))
        {
            if(BrokenRailPanels.Contains(-100000-I)&&Layout[I].GetScale3D().Z>2)
            {
                // Two displaced sections expose a fracture before the span fails.
                for(int Half=0;Half<2;++Half)
                {
                    FTransform T=Layout[I];FVector Scale=T.GetScale3D();Scale.Z*=.49f;
                    T.SetLocation(Layout[I].TransformPosition(FVector(Half?2.f:0,0,Half?25.f:-25.f)));
                    T.SetScale3D(Scale);Piers->AddInstance(T);
                }
            }
            else Piers->AddInstance(Layout[I]);
        }
    }
    for(int32 Panel:BrokenRailPanels)
    {
        if(Panel<=-300000)
        {
            const int32 Chunk=-300000-Panel;
            for(int Layer=0;Layer<3;++Layer)Road->ClearMeshSection(200+Chunk*3+Layer);
            RemoveRailSpan(this,Chunk*800.f,FMath::Min((Chunk+1)*800.f,RouteLength()));
            continue;
        }
        if(Panel<0)continue;
        if(Guardrails->GetProcMeshSection(Panel*2))Guardrails->ClearMeshSection(Panel*2);
        if(Guardrails->GetProcMeshSection(Panel*2+1))Guardrails->ClearMeshSection(Panel*2+1);
    }
}
bool ACRConceptRoute::BreakRail(const FVector& Point,float Closing,AActor* Source)
{
    const auto* S=GetWorld()->GetGameState<ACRGameState>();
    if(!HasAuthority()||!Source||!S||S->bLobby||S->bOver||S->bWaitingForHost||!FMath::IsFinite(Closing)||Point.ContainsNaN())return false;
    // Use the same mass-weighted impact severity as other destructible props.
    if(const auto* Car=Cast<ACRVehicle>(Source))Closing*=FMath::Sqrt(FMath::Clamp(Car->Collision->GetMass()/1100.f,.35f,2.2f));
    if(Closing<650)return false;
    const FVector Local=GetActorTransform().InverseTransformPosition(Point);float Best=FMath::Square(160.f);int32 Panel=INDEX_NONE;
    if(bSupports&&!bDirt&&Closing>=1700)
    {
        const auto& Layout=SupportLayout(this);int32 Support=INDEX_NONE;double Distance=FMath::Square(130.);
        for(int I=0;I<Layout.Num();++I)if(Layout[I].GetScale3D().Z>2&&!BrokenRailPanels.Contains(-200000-I))
        {
            const FVector Q=Layout[I].InverseTransformPosition(Local);
            const double D=(Local-Layout[I].TransformPosition(Q.BoundToBox(FVector(-50),FVector(50)))).SizeSquared();
            if(D<Distance){Distance=D;Support=I;}
        }
        const double Now=GetWorld()->GetTimeSeconds();
        if(Support!=INDEX_NONE&&(!SupportCooldown.Contains(this)||SupportCooldown[this]<Now))
        {
            SupportCooldown.Add(this,Now+.9);const bool Collapse=Closing>=2500||BrokenRailPanels.Contains(-100000-Support);
            BrokenRailPanels.AddUnique(-100000-Support);
            if(Collapse)
            {
                BrokenRailPanels.AddUnique(-200000-Support);
                const int Chunk=FMath::FloorToInt(NearestDistance(GetActorTransform().TransformPosition(Layout[Support].GetLocation()))/800.f);
                const bool NewSpan=!BrokenRailPanels.Contains(-300000-Chunk);
                BrokenRailPanels.AddUnique(-300000-Chunk);
                TArray<FTransform> FailedPillars;
                for(int J=0;J<Layout.Num();++J)if(Layout[J].GetScale3D().Z>2&&
                    FMath::FloorToInt(NearestDistance(GetActorTransform().TransformPosition(Layout[J].GetLocation()))/800.f)==Chunk)
                {
                    BrokenRailPanels.AddUnique(-200000-J);FailedPillars.Add(Layout[J]);
                }
                // Footings remain on the ground; both supports of this span fail.
                // Remove the intact colliders before creating rubble in their place.
                ApplyRailDamage();
                if(NewSpan)ReleaseStructure(this,Chunk,FailedPillars);
            }
            else ApplyRailDamage();
            ForceNetUpdate();RailBreakCue(Point,Source->GetVelocity().GetSafeNormal2D());
            UE_LOG(LogTemp,Display,TEXT("CR_BRIDGE_SUPPORT damage=%d support=%d route=%s"),Collapse?2:1,Support,*GetName());return Collapse;
        }
    }
    for(int32 I=0;I<Guardrails->GetNumSections();I+=2)if(const auto* Section=Guardrails->GetProcMeshSection(I);Section&&!Section->ProcVertexBuffer.IsEmpty())
    {const float Distance=Section->SectionLocalBox.ComputeSquaredDistanceToPoint(Local);if(Distance<Best){Best=Distance;Panel=I/2;}}
    if(Panel==INDEX_NONE)return false;
    BrokenRailPanels.AddUnique(Panel);
    // A strike at a panel joint must leave a car-width opening, not a sliver.
    for(int32 Neighbour:{Panel-2,Panel+2})if(Neighbour>=0)
        if(const auto* Section=Guardrails->GetProcMeshSection(Neighbour*2);Section&&!Section->ProcVertexBuffer.IsEmpty()&&Section->SectionLocalBox.ComputeSquaredDistanceToPoint(Local)<FMath::Square(130.f))BrokenRailPanels.AddUnique(Neighbour);
    ApplyRailDamage();ForceNetUpdate();RailBreakCue(Point,Source->GetVelocity().GetSafeNormal2D());return true;
}
void ACRConceptRoute::RailBreakCue_Implementation(FVector_NetQuantize Point,FVector_NetQuantizeNormal Direction)
{
    if(!ACRPolishFX::NearView(GetWorld(),Point,6500))return;
    ACRPolishFX::Burst(GetWorld(),Point,ACRPolishFX::LandingSilent,.45f);UCRPhysicsAudio::Cue(GetWorld(),Point,TEXT("MetalHeavy"),.8f);
}
void ACRConceptRoute::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME(ACRConceptRoute,BrokenRailPanels);}
