#include "CRConceptRoute.h"
#include "CRGame.h"
#include "CRBowl.h"
#include "CRWindingTrack.h"
#include "CRChaosAbilities.h"
#include "CRPickups.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "AIController.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#if WITH_EDITOR
#include "Editor.h"
#include "FileHelpers.h"
#endif
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
namespace
{
TArray<int32> RouteLayerSections(ACRConceptRoute* Route,int32 Layer)
{
    TArray<int32> Result;
    for(int32 Section=0;Section<Route->Road->GetNumSections();++Section)
    {
        // Rebuild stores ground layers in 0/1/2 and elevated spans in 200+chunk*3+layer.
        if(Section!=Layer&&(Section<200||(Section-200)%3!=Layer))continue;
        const auto* Mesh=Route->Road->GetProcMeshSection(Section);
        if(Mesh&&!Mesh->ProcIndexBuffer.IsEmpty())Result.Add(Section);
    }
    return Result;
}
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRConceptArenaTest,"CrashEscape.Gameplay.ConceptArena",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRConceptArenaTest::RunTest(const FString&)
{
    FString AuditMap=TEXT("Maps/CrashBowl.umap");
    FParse::Value(FCommandLine::Get(),TEXT("CRMapAudit="),AuditMap);
    if(!FEditorFileUtils::LoadMap(FPaths::Combine(FPaths::ProjectContentDir(),AuditMap),false,true))return false;
    auto* SourceWorld=GEditor->GetEditorWorldContext().World();
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_ConceptArenaQA")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);State->EndTime=100000;W->BeginPlay();State->HandleBeginPlay();W->SpawnActor<ACRBowl>();
    TArray<ACRConceptRoute*> Routes;
    for(TActorIterator<ACRConceptRoute> It(SourceWorld);It;++It)
    {
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* A=W->SpawnActor<ACRConceptRoute>(It->GetActorLocation(),It->GetActorRotation(),P);
        A->Points=It->Points;A->Width=It->Width;A->Zone=It->Zone;A->bDirt=It->bDirt;A->bJump=It->bJump;A->bRails=It->bRails;A->bSupports=It->bSupports;A->WaterDistances=It->WaterDistances;A->NoSupportFrom=It->NoSupportFrom;A->NoSupportTo=It->NoSupportTo;A->DeckThickness=It->DeckThickness;A->TunnelFrom=It->TunnelFrom;A->TunnelTo=It->TunnelTo;A->AdjacentRoadPoints=It->AdjacentRoadPoints;A->Rebuild();if(A->Zone>0)Routes.Add(A);
    }
    Routes.Sort([](const ACRConceptRoute& A,const ACRConceptRoute& B){return A.Zone<B.Zone;});
    for(auto* R:Routes)R->Rebuild(); // Resolve joins after every neighbouring section exists.
    // Include original scenery too: an old fence or tree can block a new road.
    for(TActorIterator<AStaticMeshActor> It(SourceWorld);It;++It)
    {
        if(!It->GetActorEnableCollision()||It->GetStaticMeshComponent()->GetCollisionEnabled()==ECollisionEnabled::NoCollision)continue;
        auto* A=W->SpawnActor<AStaticMeshActor>(It->GetActorLocation(),It->GetActorRotation());
        A->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
        A->GetStaticMeshComponent()->SetStaticMesh(It->GetStaticMeshComponent()->GetStaticMesh());A->SetActorScale3D(It->GetActorScale3D());
        A->GetStaticMeshComponent()->SetCollisionProfileName(It->GetStaticMeshComponent()->GetCollisionProfileName());
        A->GetStaticMeshComponent()->SetCollisionEnabled(It->GetStaticMeshComponent()->GetCollisionEnabled());
        A->GetStaticMeshComponent()->SetCollisionResponseToChannels(It->GetStaticMeshComponent()->GetCollisionResponseToChannels());
    }
    for(TActorIterator<ACRDestructibleProp> It(SourceWorld);It;++It)
    {
        auto* A=W->SpawnActor<ACRDestructibleProp>(It->GetActorLocation(),It->GetActorRotation());
        A->Kind=It->Kind;A->IntactMesh=It->IntactMesh;A->DamageStage=It->DamageStage;
        A->SetActorScale3D(It->GetActorScale3D());A->Rebuild();
    }
    auto Tick=[&](int N){for(int i=0;i<N;++i){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}};Tick(3);
    TestEqual(TEXT("All authored route pieces are present"),Routes.Num(),12);
    int Missing=0,Folds=0,Outside=0,Zones=0,Samples=0,TopSectionCount=0,SpanTopTriangles=0;float MaxSlope=0;TSet<int> Seen;
    for(auto* R:Routes)
    {
        const int BeforeMissing=Missing,BeforeFolds=Folds;Seen.Add(R->Zone);const float Length=R->RouteLength();
        const TArray<int32> TopSections=RouteLayerSections(R,0);
        TestFalse(TEXT("Each route exposes a drivable top surface"),TopSections.IsEmpty());
        for(int32 Section:TopSections)
        {
            const auto* M=R->Road->GetProcMeshSection(Section);++TopSectionCount;
            if(Section>=200)SpanTopTriangles+=M->ProcIndexBuffer.Num()/3;
            TestTrue(FString::Printf(TEXT("Drivable top has collision zone=%d section=%d"),R->Zone,Section),M->bEnableCollision);
            AddInfo(FString::Printf(TEXT("ROUTE_TOP_SECTION zone=%d section=%d triangles=%d collision=%d"),R->Zone,Section,M->ProcIndexBuffer.Num()/3,M->bEnableCollision));
        }
        for(float D=40;D<Length-40;D+=140)
        {
            const FVector P=R->RoutePoint(D),F=R->RouteDirection(D),Right(-F.Y,F.X,0);MaxSlope=FMath::Max(MaxSlope,FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(F.Z),F.Size2D())));
            for(float S:{-.7f,0.f,.7f})
            {
                const float HalfWidth=R->Width*.5f*(R->Zone==6?(.43f+.57f*FMath::Clamp(FMath::Min(D,Length-D)/4500.f,0.f,1.f))*(1.05f+.13f*FMath::Sin(D/740)+.09f*FMath::Sin(D/310)):1.f);
                FVector Q=P+Right*(S*HalfWidth);
                // Interpolate the visible tessellated road, including its dirt camber,
                // rather than assuming the analytic centre-line height is the lane height.
                const FVector L=R->Road->GetComponentTransform().InverseTransformPosition(Q);bool Found=false;int32 FoundSection=INDEX_NONE;
                auto Cross2=[](FVector A,FVector B){return A.X*B.Y-A.Y*B.X;};
                for(int32 Section:TopSections)
                {
                    const auto* M=R->Road->GetProcMeshSection(Section);
                    for(int i=0;i<M->ProcIndexBuffer.Num();i+=3)
                    {
                        const FVector A=M->ProcVertexBuffer[M->ProcIndexBuffer[i]].Position,B=M->ProcVertexBuffer[M->ProcIndexBuffer[i+1]].Position,C=M->ProcVertexBuffer[M->ProcIndexBuffer[i+2]].Position;
                        const double Den=Cross2(B-A,C-A);if(FMath::Abs(Den)<.01)continue;
                        const double U=Cross2(L-A,C-A)/Den,V=Cross2(B-A,L-A)/Den;
                        if(U>=-1.e-8&&V>=-1.e-8&&U+V<=1.00000001){Q.Z=R->Road->GetComponentTransform().TransformPosition(A+(B-A)*U+(C-A)*V).Z;Found=true;FoundSection=Section;break;}
                    }
                    if(Found)break;
                }
                const int WasMissing=Missing;FHitResult H;++Samples;FCollisionQueryParams Params;Params.bTraceComplex=true;
                if(Found)
                {
                    bool Contact=R->Road->LineTraceComponent(H,Q+FVector(0,0,5),Q-FVector(0,0,5),Params)&&FMath::Abs(H.ImpactPoint.Z-Q.Z)<=1;
                    // A zero-width ray exactly on a shared float-precision edge
                    // can miss both triangles; verify that seam with a 5 mm probe.
                    if(!Contact)Contact=W->SweepSingleByChannel(H,Q+FVector(0,0,5),Q-FVector(0,0,5),FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(.5f),Params)&&H.GetActor()==R&&FMath::Abs(H.ImpactPoint.Z-Q.Z)<=1;
                    if(!Contact)++Missing;
                }
                else
                {
                    // The branch stops at the pavement edge. Its former overlap
                    // is intentionally supplied by the main road's ground collider.
                    bool Junction=false;
                    for(int32 J=0;J<768&&!Junction;++J)Junction=FVector::Dist2D(Q,FMath::ClosestPointOnSegment(Q,ACRWindingTrack::CircuitPoint(J/768.f),ACRWindingTrack::CircuitPoint((J+1)/768.f)))<805;
                    for(auto* Main:Routes)if(Main!=R&&(Main->Zone==7||(R->Zone==6&&Main->Zone==5&&!Main->bJump)))Junction|=FVector::Dist2D(Q,Main->RoutePoint(Main->NearestDistance(Q)))<Main->Width*.5f+5;
                    // These clipped junctions are owned by the main pavement.
                    // The untrimmed route spline may still be up to 220 cm above
                    // that pavement; probe the owner height, not the removed deck.
                    if(Junction&&(R->bDirt||Q.Z<ACRBowl::HeightAt(Q)+220))Q.Z=ACRBowl::HeightAt(Q)+.8f;
                    bool SharedDeck=false;
                    for(auto* Other:Routes)if(Other!=R&&!Other->bDirt&&Other->Road->LineTraceComponent(H,Q+FVector(0,0,20),Q-FVector(0,0,40),Params)&&FMath::Abs(H.ImpactPoint.Z-Q.Z)<10){SharedDeck=true;break;}
                    if(!SharedDeck&&(!Junction||Q.Z>ACRBowl::HeightAt(Q)+20||!W->LineTraceSingleByChannel(H,Q+FVector(0,0,20),Q-FVector(0,0,40),ECC_Visibility,Params)||FMath::Abs(H.ImpactPoint.Z-ACRBowl::HeightAt(Q))>5)){++Missing;AddInfo(FString::Printf(TEXT("GROUND_MISSING junction=%d hit=%d actor=%s impact=%s expected=%.3f"),Junction,H.bBlockingHit,*GetNameSafe(H.GetActor()),*H.ImpactPoint.ToString(),ACRBowl::HeightAt(Q)));}
                }
                if(Missing>WasMissing)AddInfo(FString::Printf(TEXT("MISSING zone=%d D=%.2f side=%.2f found=%d section=%d pos=%s"),R->Zone,D,S,Found,FoundSection,*Q.ToString()));
                if(ACRBowl::BoundaryDistance(Q)>ACRBowl::OuterApron-50)++Outside;
            }
        }
        for(int32 Section:TopSections)if(const auto* M=R->Road->GetProcMeshSection(Section))for(int i=0;i<M->ProcIndexBuffer.Num();i+=3)
        {
            const FVector A=M->ProcVertexBuffer[M->ProcIndexBuffer[i]].Position,B=M->ProcVertexBuffer[M->ProcIndexBuffer[i+1]].Position,C=M->ProcVertexBuffer[M->ProcIndexBuffer[i+2]].Position;
            if(FVector::CrossProduct(B-A,C-A).Z>=-.01f){++Folds;AddInfo(FString::Printf(TEXT("FOLD zone=%d section=%d area=%.8f A=%s B=%s C=%s"),R->Zone,Section,FVector::CrossProduct(B-A,C-A).Z,*A.ToString(),*B.ToString(),*C.ToString()));}
        }
        AddInfo(FString::Printf(TEXT("ROUTE zone=%d length=%.1fm width=%.1fm jump=%d missing=%d folds=%d"),R->Zone,Length/100,R->Width/100,R->bJump,Missing-BeforeMissing,Folds-BeforeFolds));
    }
    TestEqual(TEXT("Seven distinct concept zones"),Seen.Num(),7);TestEqual(TEXT("Every road lane has matching continuous collision"),Missing,0);TestEqual(TEXT("No inverted or folded drivable triangles"),Folds,0);TestEqual(TEXT("All road edges stay within outer barrier"),Outside,0);TestTrue(TEXT("Grades are under 32 degrees"),MaxSlope<32);
    TestTrue(TEXT("Supported elevated top sections are included in geometry QA"),SpanTopTriangles>0);
    AddInfo(FString::Printf(TEXT("CONCEPT_GEOMETRY samples=%d missing=%d folds=%d outside=%d slope=%.2f top_sections=%d span_top_triangles=%d"),Samples,Missing,Folds,Outside,MaxSlope,TopSectionCount,SpanTopTriangles));
    int SweepCount=0,Blockers=0,InwardSides=0;
    for(auto* R:Routes)
    {
        if(!R->bDirt)for(int32 Section:RouteLayerSections(R,1))if(const auto* M=R->Road->GetProcMeshSection(Section))for(int i=0;i<M->ProcIndexBuffer.Num();i+=3)
        {
            const FVector A=M->ProcVertexBuffer[M->ProcIndexBuffer[i]].Position,B=M->ProcVertexBuffer[M->ProcIndexBuffer[i+1]].Position,C=M->ProcVertexBuffer[M->ProcIndexBuffer[i+2]].Position;
            const FVector Centre=R->GetActorTransform().TransformPosition((A+B+C)/3),N=R->GetActorTransform().TransformVectorNoScale(-FVector::CrossProduct(B-A,C-A).GetSafeNormal());
            const FVector Out=Centre-R->RoutePoint(R->NearestDistance(Centre));
            if(FMath::Abs(N.Z)<.7f&&Out.Size2D()>R->Width*.45f&&FVector::DotProduct(N,Out.GetSafeNormal2D())<-.3f)++InwardSides;
        }
        if(R->bDirt)continue;
        for(float Lane:{-.55f,0.f,.55f})for(float D=200;D<R->RouteLength()-300;D+=180)
        {
            const FVector F=R->RouteDirection(D),Right(-F.Y,F.X,0),A=R->RoutePoint(D)+Right*(Lane*R->Width*.5)+FVector(0,0,100),B=R->RoutePoint(D+160)+Right*(Lane*R->Width*.5)+FVector(0,0,100);
            FHitResult H;FCollisionQueryParams Q;Q.bTraceComplex=true;++SweepCount;
            if(W->SweepSingleByObjectType(H,A,B,F.Rotation().Quaternion(),FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionShape::MakeBox(FVector(140,80,25)),Q)&&H.ImpactNormal.Z<.5f)
            {if(Blockers++<8)AddInfo(FString::Printf(TEXT("ROUTE_BLOCKER zone=%d D=%.0f side=%.2f actor=%s hitzone=%d component=%s normal=%s pos=%s"),R->Zone,D,Lane,*GetNameSafe(H.GetActor()),Cast<ACRConceptRoute>(H.GetActor())?Cast<ACRConceptRoute>(H.GetActor())->Zone:-1,*GetNameSafe(H.GetComponent()),*H.ImpactNormal.ToString(),*H.ImpactPoint.ToString()));}
        }
    }
    TestEqual(TEXT("Blue deck side faces point outward"),InwardSides,0);TestEqual(TEXT("Three full driving lanes have no hidden blocking seams"),Blockers,0);
    AddInfo(FString::Printf(TEXT("CONCEPT_SWEEPS count=%d blockers=%d inward_sides=%d"),SweepCount,Blockers,InwardSides));
    int CoplanarRails=0,OverlappingPavement=0,BridgeEdgeSamples=0,BridgeLaneContacts=0;
    float BridgeEdgeGap=0;TSet<int32> ComparedBridgeEdges;
    for(auto* R:Routes)
    {
        for(int32 Section:{6,7})if(const auto* M=R->Road->GetProcMeshSection(Section))for(int32 I=0;I<M->ProcIndexBuffer.Num();I+=3)
        {
            float MinHeight=FLT_MAX,MaxHeight=-FLT_MAX;
            for(int32 J=0;J<3;++J){const FVector P=R->GetActorTransform().TransformPosition(M->ProcVertexBuffer[M->ProcIndexBuffer[I+J]].Position);const float H=P.Z-R->RoutePoint(R->NearestDistance(P)).Z;MinHeight=FMath::Min(MinHeight,H);MaxHeight=FMath::Max(MaxHeight,H);}
            const FVector A=M->ProcVertexBuffer[M->ProcIndexBuffer[I]].Position,B=M->ProcVertexBuffer[M->ProcIndexBuffer[I+1]].Position,C=M->ProcVertexBuffer[M->ProcIndexBuffer[I+2]].Position;
            // A thin vertical taper face cannot overlap the horizontal asphalt.
            if(FMath::Abs(FVector::CrossProduct(B-A,C-A).GetSafeNormal().Z)>.9f&&FMath::Abs(MinHeight)<.05f&&FMath::Abs(MaxHeight)<.05f)++CoplanarRails;
        }
        if(!R->bDirt)if(const auto* M=R->Road->GetProcMeshSection(0))for(int32 I=0;I<M->ProcIndexBuffer.Num();I+=3)
        {
            FVector P=FVector::ZeroVector;for(int32 J=0;J<3;++J)P+=R->GetActorTransform().TransformPosition(M->ProcVertexBuffer[M->ProcIndexBuffer[I+J]].Position)/3;
            if(P.Z>ACRBowl::HeightAt(P)+5)continue;
            for(int32 J=0;J<768;++J)if(FVector::Dist2D(P,FMath::ClosestPointOnSegment(P,ACRWindingTrack::CircuitPoint(J/768.f),ACRWindingTrack::CircuitPoint((J+1)/768.f)))<795){++OverlappingPavement;break;}
        }
        for(auto* Other:Routes)if(Other!=R&&R->Zone==1&&Other->Zone==2&&Other->bJump)
        {
            const FVector Joint=R->RoutePoint(R->RouteLength());
            if(FVector::Dist(Joint,Other->RoutePoint(0))<1)
            {
                const TArray<int32> OtherTopSections=RouteLayerSections(Other,0);
                const FVector Incoming=R->GetActorTransform().TransformVectorNoScale(R->Points.Last()-R->Points[R->Points.Num()-2]).GetSafeNormal2D();
                const FVector Outgoing=Other->GetActorTransform().TransformVectorNoScale(Other->Points[1]-Other->Points[0]).GetSafeNormal2D();
                const FVector Tangent=(Incoming+Outgoing).GetSafeNormal2D();
                const FVector Right(-Tangent.Y,Tangent.X,0);
                const float SharedWidth=FMath::Min(R->Width,Other->Width);
                for(int32 Section:RouteLayerSections(R,0))if(const auto* A=R->Road->GetProcMeshSection(Section))for(const auto& Vertex:A->ProcVertexBuffer)
                {
                    const FVector P=R->GetActorTransform().TransformPosition(Vertex.Position);
                    if(FMath::Abs(FVector::DotProduct(P-Joint,Tangent))>.02f||FMath::Abs(FVector::Dist(P,Joint)-SharedWidth*.5f)>.1f)continue;
                    ++BridgeEdgeSamples;ComparedBridgeEdges.Add(FVector::DotProduct(P-Joint,Right)<0?-1:1);
                    float Best=FLT_MAX;
                    for(int32 OtherSection:OtherTopSections)if(const auto* B=Other->Road->GetProcMeshSection(OtherSection))for(const auto& Q:B->ProcVertexBuffer)Best=FMath::Min(Best,float(FVector::Dist(P,Other->GetActorTransform().TransformPosition(Q.Position))));
                    BridgeEdgeGap=FMath::Max(BridgeEdgeGap,Best);
                }
                FCollisionQueryParams Query(SCENE_QUERY_STAT(LegacyBridgeSeam),true);
                for(float Lane:{-.7f,0.f,.7f})for(float Along:{-4.f,4.f})
                {
                    const FVector Sample=Joint+Tangent*Along+Right*(Lane*SharedWidth*.5f);
                    auto* Road=Along<0?R->Road.Get():Other->Road.Get();
                    FHitResult Hit;
                    if(Road->LineTraceComponent(Hit,Sample+FVector(0,0,5),Sample-FVector(0,0,5),Query)&&
                        FMath::Abs(Hit.ImpactPoint.Z-Joint.Z)<2.f)++BridgeLaneContacts;
                }
            }
        }
    }
    TestEqual(TEXT("No collapsed rail faces overlap the asphalt"),CoplanarRails,0);
    TestEqual(TEXT("Ground approaches stop at the main pavement edge"),OverlappingPavement,0);
    TestTrue(TEXT("Bridge 01 and jump 02 share both edge vertices"),BridgeEdgeSamples>=2&&ComparedBridgeEdges.Num()==2&&BridgeEdgeGap<.1f);
    TestEqual(TEXT("Both sides of the bridge and takeoff seam support all three lanes"),BridgeLaneContacts,6);
    AddInfo(FString::Printf(TEXT("CONCEPT_JUNCTIONS coplanar_rails=%d pavement_overlaps=%d bridge_gap_cm=%.3f bridge_edge_samples=%d bridge_edges=%d bridge_lane_contacts=%d"),CoplanarRails,OverlappingPavement,BridgeEdgeGap,BridgeEdgeSamples,ComparedBridgeEdges.Num(),BridgeLaneContacts));
    int ShoreEdges=0;float MaxShoreGap=0;
    for(auto* R:Routes)if(R->Zone==6)if(const auto* M=R->Road->GetProcMeshSection(3))
    {
        TMap<uint64,int> Edges;
        for(int I=0;I<M->ProcIndexBuffer.Num();I+=3)for(int J=0;J<3;++J){const uint32 A=M->ProcIndexBuffer[I+J],B=M->ProcIndexBuffer[I+(J+1)%3];++Edges.FindOrAdd((uint64(FMath::Min(A,B))<<32)|FMath::Max(A,B));}
        for(const auto& Edge:Edges)if(Edge.Value==1)
        {
            const FVector P=R->GetActorTransform().TransformPosition((M->ProcVertexBuffer[uint32(Edge.Key>>32)].Position+M->ProcVertexBuffer[uint32(Edge.Key)].Position)*.5f);
            FHitResult H;FCollisionQueryParams Q;Q.bTraceComplex=true;++ShoreEdges;
            if(R->Road->LineTraceComponent(H,P+FVector(0,0,200),P-FVector(0,0,500),Q)){const float Gap=FMath::Abs(P.Z-H.ImpactPoint.Z);if(Gap>MaxShoreGap&&Gap>3)AddInfo(FString::Printf(TEXT("SHORE_GAP pos=%s gap=%.4f"),*P.ToString(),Gap));MaxShoreGap=FMath::Max(MaxShoreGap,Gap);}else{if(MaxShoreGap<1000)AddInfo(FString::Printf(TEXT("SHORE_MISSING pos=%s"),*P.ToString()));MaxShoreGap=1000;}
        }
    }
    TestTrue(TEXT("Dirt pools meet their banks without abruptly cut floating edges"),ShoreEdges>0&&MaxShoreGap<3);
    AddInfo(FString::Printf(TEXT("CONCEPT_SHORES edges=%d maximum_gap_cm=%.3f"),ShoreEdges,MaxShoreGap));

    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    int Trials=0;
    // Jump trials use the playable roster at production scale. Keep the earlier
    // damaged pickup and oversized trike as additional stress cases on ordinary roads.
    constexpr ECRVehicleKind JumpFleet[]={ECRVehicleKind::Rocket,ECRVehicleKind::Armored,ECRVehicleKind::Hornet,ECRVehicleKind::Klin};
    constexpr ECRVehicleKind RoadFleet[]={ECRVehicleKind::Nitro,ECRVehicleKind::Trap,ECRVehicleKind::Tricycle,ECRVehicleKind::Klin};
    for(auto* R:Routes)
    {
        if(R->RouteLength()<2000)continue;
        for(int Fleet=0;Fleet<UE_ARRAY_COUNT(JumpFleet);++Fleet)
        {
            const bool Damaged=!R->bJump&&Fleet==1;
            const ECRVehicleKind Kind=R->bJump?JumpFleet[Fleet]:RoadFleet[Fleet];
            ++Trials;
            const float StartD=FMath::Min(200.f,R->RouteLength()*.08f);const FVector F=R->RouteDirection(StartD);
            // Low entrances are approached from the real surrounding ground,
            // so a curb or hidden end-cap cannot be skipped by the fixture.
            const FVector Start=(R->RoutePoint(0).Z<100?R->RoutePoint(0)-R->RouteDirection(10).GetSafeNormal2D()*450:R->RoutePoint(StartD))+FVector(0,0,130);
            auto* Car=W->SpawnActor<ACRVehicle>(Start,F.GetSafeNormal2D().Rotation(),Spawn);Car->Configure(Kind);if(Kind==ECRVehicleKind::Tricycle)Car->SetActorScale3D(FVector(1.5));Car->ParkOnGround();
            if(Damaged){Car->ImpactCount=6;Car->Damage(Car->MaxHealth()*.6f);Car->BreakMechanicalParts(1u<<1,FVector::ZeroVector);TestTrue(TEXT("Damaged climb includes actual wheel loss"),Car->MissingMechanicalWheels()==1);}
            const float StartHealth=Car->Health;
            auto* Driver=W->SpawnActor<ACRDriver>(Car->GetActorLocation()+FVector(0,270,80),FRotator::ZeroRotator,Spawn);auto* AI=W->SpawnActor<AAIController>();AI->Possess(Driver);
            TestTrue(TEXT("Driver enters QA vehicle"),Driver->Enter(Car));
            float Progress=StartD,MinUp=1,Air=0,MaxSide=0;int Frames=0;bool Flew=false,Landed=false;
            const int Limit=FMath::CeilToInt(R->RouteLength()/550*60)+600;
            while(Frames++<Limit)
            {
                const FVector P=Car->GetActorLocation();const float Near=R->NearestDistance(P);Progress=FMath::Max(Progress,Near);
                FVector Goal=R->DirtDrivingPoint(FMath::Min(R->RouteLength(),Near+650));
                // Aim beyond a launch lip: aiming at the final vertex brakes
                // before the rear wheels clear the ramp and is not a jump run.
                if(R->bJump&&Near+650>R->RouteLength())Goal+=R->RouteDirection(R->RouteLength()-10).GetSafeNormal2D()*(Near+650-R->RouteLength()+300);
                Car->DriveToward(Flew?R->RouteDirection(R->RouteLength()-10):Goal-P);
                const float TargetSpeed=R->bJump?2250.f:R->bDirt?1250.f:1400.f;
                if(Car->GetVelocity().Size2D()>TargetSpeed)Car->SetDriveInput(-.15f,Car->SteeringInput);
                Tick(1);MinUp=FMath::Min(MinUp,float(Car->GetActorUpVector().Z));
                if(!Flew)MaxSide=FMath::Max(MaxSide,float(FVector::Dist2D(P,R->RoutePoint(Near))));
                if(R->bJump&&Progress>R->RouteLength()-250&&Car->GroundedWheels==0)Flew=true;
                if(Flew){Air+=1.f/60;if(Air>.2f&&Car->GroundedWheels>=2){Landed=true;break;}}
                else if(!R->bJump&&Progress>R->RouteLength()-220)break;
                if(Car->Health<=0||P.Z<-500||MinUp<.1f)break;
            }
            AddInfo(FString::Printf(TEXT("CONCEPT_DRIVE zone=%d kind=%d length=%.0f progress=%.0f frames=%d up=%.2f lateral=%.0f air=%.2f landed=%d HP=%.1f/%.1f pos=%s"),R->Zone,int(Kind),R->RouteLength(),Progress,Frames,MinUp,MaxSide,Air,Landed,Car->Health,Car->MaxHealth(),*Car->GetActorLocation().ToString()));
            TestTrue(TEXT("Vehicle completes route without getting stuck"),Progress>R->RouteLength()-300);
            TestTrue(TEXT("No spontaneous overturn on authored route"),MinUp>.4f);TestTrue(TEXT("Road traversal retains vehicle integrity"),Car->Health>StartHealth*.65f);
            if(R->bJump)TestTrue(TEXT("Jump supplies flight and a real landing"),Flew&&Landed&&Air>.25f&&Air<3.5f);
            Driver->Destroy();Car->Destroy();AI->Destroy();Tick(3);
        }
    }
    // Also drive the lower circuit with the actual overhead routes, tunnel walls
    // and landscaping present, so supports cannot silently block the normal lap.
    for(auto Kind:{ECRVehicleKind::Nitro,ECRVehicleKind::Tricycle,ECRVehicleKind::Klin})
    {
        const FVector P=ACRWindingTrack::CircuitPoint(.25f)+FVector(0,0,120);
        const FVector F=(ACRWindingTrack::CircuitPoint(.251f)-P).GetSafeNormal2D();
        auto* Car=W->SpawnActor<ACRVehicle>(P,F.Rotation(),Spawn);Car->Configure(Kind);if(Kind==ECRVehicleKind::Tricycle)Car->SetActorScale3D(FVector(1.5));Car->ParkOnGround();
        auto* Driver=W->SpawnActor<ACRDriver>(Car->GetActorLocation()+FVector(0,270,80),FRotator::ZeroRotator,Spawn);auto* AI=W->SpawnActor<AAIController>();AI->Possess(Driver);TestTrue(TEXT("Enter lower-circuit QA vehicle"),Driver->Enter(Car));
        int Goal=1,Frames=0,TiltGoal=0;float MinUp=1;FVector TiltPoint=FVector::ZeroVector;
        while(Goal<=192&&Frames++<15000)
        {
            const FVector Target=ACRWindingTrack::CircuitPoint(.25f+Goal/192.f);
            if(FVector::Dist2D(Car->GetActorLocation(),Target)<480){++Goal;continue;}
            Car->DriveToward(Target-Car->GetActorLocation());Car->SetDriveInput(Car->GetVelocity().Size2D()>1300?-.3f:.7f,Car->SteeringInput);Tick(1);
            const float Up=Car->GetActorUpVector().Z;
            if(Up<MinUp){TiltPoint=Car->GetActorLocation();TiltGoal=Goal;}
            MinUp=FMath::Min(MinUp,Up);
        }
        AddInfo(FString::Printf(TEXT("CONCEPT_LOWER_CIRCUIT goals=%d/192 HP=%.1f up=%.2f pos=%s"),Goal-1,Car->Health,MinUp,*Car->GetActorLocation().ToString()));
        AddInfo(FString::Printf(TEXT("CONCEPT_LAP_TILT goal=%d pos=%s"),TiltGoal,*TiltPoint.ToString()));
        TestEqual(TEXT("Circuit and tunnel stay passable with concept structures"),Goal,193);TestTrue(TEXT("Circuit does not overturn or damage the car"),MinUp>.75f&&Car->Health>Car->MaxHealth()*.95f);
        Driver->Destroy();AI->Destroy();Car->Destroy();Tick(3);
    }
    // Functional barrel collision: oil is spawned only after a meaningful impact.
    for(auto Kind:{ECRVehicleKind::Trap,ECRVehicleKind::Tricycle,ECRVehicleKind::Klin})
    for(int Trial=0;Trial<2;++Trial)
    {
        const FVector Start(Trial?-14700:-10700,0,150),Goal(Trial?-10700:-14700,0,150);
        auto* Car=W->SpawnActor<ACRVehicle>(Start,(Goal-Start).Rotation(),Spawn);Car->Configure(Kind);if(Kind==ECRVehicleKind::Tricycle)Car->SetActorScale3D(FVector(1.5));Car->ParkOnGround();
        auto* D=W->SpawnActor<ACRDriver>(Car->GetActorLocation()+FVector(0,270,80),FRotator::ZeroRotator,Spawn);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Enter tunnel crossing car"),D->Enter(Car));
        for(int Frame=0;Frame<600&&FVector::Dist2D(Car->GetActorLocation(),Goal)>300;++Frame){Car->DriveToward(Goal-Car->GetActorLocation());Tick(1);}
        TestTrue(TEXT("Side gateway passes through both tunnel walls in both directions"),FVector::Dist2D(Car->GetActorLocation(),Goal)<300);D->Destroy();AI->Destroy();Car->Destroy();Tick(3);
    }
    CRPickups::Spawn(W);int Orbs=0,OuterOrbs=0,RouteOrbs=0,MirageOrbs=0,RocketZones[3]={},MysteryZones[3]={};
    for(TActorIterator<ACRPowerup> It(W);It;++It){++Orbs;OuterOrbs+=ACRBowl::BoundaryDistance(It->GetActorLocation())>350;RouteOrbs+=It->GetActorLocation().Z>600;MirageOrbs+=It->Kind==ECRPickupKind::MirageDecoys;if(It->Kind==ECRPickupKind::Rocket)++RocketZones[It->SpawnZone];if(It->Kind==ECRPickupKind::PassBomb)++MysteryZones[It->SpawnZone];}
    TestEqual(TEXT("Expanded arena supplies 92 spheres"),Orbs,92);TestTrue(TEXT("Outer circuit remains well supplied"),OuterOrbs>=32);TestTrue(TEXT("Raised routes receive pickups"),RouteOrbs>=3);
    TestEqual(TEXT("Expanded arena includes two Mirage decoy spheres"),MirageOrbs,2);
    for(int Region=0;Region<3;++Region)TestEqual(TEXT("Actual concept geometry has one mystery sphere in each region"),MysteryZones[Region],1);
    for(int Region=0;Region<3;++Region)TestEqual(TEXT("Actual concept geometry has four rockets in each region"),RocketZones[Region],4);
    AddInfo(FString::Printf(TEXT("CONCEPT_PICKUPS total=%d outer=%d elevated=%d"),Orbs,OuterOrbs,RouteOrbs));
    auto* Barrel=W->SpawnActor<ACRConceptOilBarrel>(FVector(0,-11500,95),FRotator::ZeroRotator,Spawn);
    auto* TestCar=W->SpawnActor<ACRVehicle>(FVector(600,-11500,120),FRotator::ZeroRotator,Spawn);TestCar->Configure(ECRVehicleKind::Nitro);
    TestFalse(TEXT("Light contacts don't break oil drums"),Barrel->ReceiveImpact(100,Barrel->GetActorLocation(),TestCar));
    TestTrue(TEXT("Strong contact ruptures oil drum"),Barrel->ReceiveImpact(1200,Barrel->GetActorLocation(),TestCar));
    int Oils=0;for(TActorIterator<ACRRoadTrap> It(W);It;++It)Oils+=It->Kind==ECRPickupKind::Oil;
    TestEqual(TEXT("Rupture creates three oil patches"),Oils,3);TestFalse(TEXT("No invisible collider remains in spilled barrel"),Barrel->Mesh->IsCollisionEnabled());
    AddInfo(FString::Printf(TEXT("CONCEPT_QA_DONE real_drive_trials=%d"),Trials));
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif

void CRConceptArenaVisuals(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRConceptArenaVisuals")))return;
    auto* W=PC->GetWorld();const float Now=W->GetTimeSeconds();static int Stage=0;static float At=0;static TWeakObjectPtr<ACameraActor> View;
    const FVector Focuses[]={{0,-4000,0},{14700,1500,700},{4900,11900,800},{-1800,9600,400},{-12900,-400,650},{-5000,-9700,400},{1000,-11700,180},{12200,-9900,100}};
    const FVector Offsets[]={{1600,-40000,23500},{3700,-5100,3800},{3800,-4200,2500},{3700,-5100,3300},{-4400,-4300,2800},{2800,-5300,3000},{1500,-14200,10200},{4100,-4500,3300}};
    if(Stage==0&&Now>5){View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(60);PC->ConsoleCommand(TEXT("r.SetRes 1920x1080w"));Stage=1;At=Now;}
    if(Stage>=1&&Stage<=16)
    {
        const int Index=(Stage-1)/2;
        if(Stage%2==1){View->GetCameraComponent()->SetFieldOfView(Index==0?46:60);View->SetActorLocationAndRotation(Focuses[Index]+Offsets[Index],(-Offsets[Index]).Rotation());PC->SetViewTarget(View.Get());At=Now;++Stage;}
        else if(Now-At>1){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),FString::Printf(TEXT("concept-arena-%02d.png"),Index)),false,false);At=Now;++Stage;}
    }
    if(Stage==17&&Now-At>.5f){UE_LOG(LogTemp,Display,TEXT("CR_CONCEPT_VISUALS_OK eight_views=1"));FPlatformMisc::RequestExitWithStatus(false,0);}
#endif
}
