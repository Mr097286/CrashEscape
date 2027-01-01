#include "CRGame.h"
#include "CRVehicleContactDiagnostics.h"
#include "CRBridgeQADriver.h"
#include "CRConceptBowl.h"
#include "CRMovingFleetData.h"
#include "CRConceptRoute.h"
#include "CRDriveProfiles.h"
#include "CRGameplayExperiments.h"
#include "CRDrivingSurface.h"
#include "CRPickups.h"
#include "AIController.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#include "ProceduralMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "PhysicsEngine/BodySetup.h"
#include "Interface_CollisionDataProviderCore.h"
#include "Chaos/TriangleMeshImplicitObject.h"
#if WITH_EDITOR
#include "UObject/SavePackage.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#endif
#include "Chaos/Convex.h"

#if !UE_BUILD_SHIPPING
namespace CRVehicleContactDiagnostics
{
namespace
{
TSet<TWeakObjectPtr<ACRVehicle>> Observed;
TArray<FHit> Pending;
int32 CurrentFrame=-1;
FString Quote(FString Text){return TEXT("\"")+Text.Replace(TEXT("\""),TEXT("\"\""))+TEXT("\"");}
}
FString FHit::CsvHeader()
{
    return TEXT("frame,time,kind,car,contact_component,other_actor,other_class,other_component,other_object_type,other_collision,other_physics_response,face,initial_overlap,normal_x,normal_y,normal_z,impulse_x,impulse_y,impulse_z,point_x,point_y,point_z,before_vx,before_vy,before_vz,after_vx,after_vy,after_vz,applied_throttle,car_x,car_y,car_z,car_pitch,car_yaw,car_roll,car_sx,car_sy,car_sz");
}
FString FHit::Csv() const
{
    return FString::Printf(TEXT("%d,%.6f,%d,%s,%s,%s,%s,%s,%d,%d,%d,%d,%d,%.6f,%.6f,%.6f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.4f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f"),
        Frame,Time,Kind,*Quote(Car),*Quote(ContactComponent),*Quote(OtherActor),*Quote(OtherClass),*Quote(OtherComponent),
        OtherObjectType,OtherCollision,OtherPhysicsResponse,Face,InitialOverlap,Normal.X,Normal.Y,Normal.Z,Impulse.X,Impulse.Y,Impulse.Z,
        Point.X,Point.Y,Point.Z,BeforeVelocity.X,BeforeVelocity.Y,BeforeVelocity.Z,AfterVelocity.X,AfterVelocity.Y,AfterVelocity.Z,AppliedThrottle,CarLocation.X,CarLocation.Y,CarLocation.Z,CarRotation.Pitch,CarRotation.Yaw,CarRotation.Roll,CarScale.X,CarScale.Y,CarScale.Z);
}
void Reset(){Observed.Reset();Pending.Reset();CurrentFrame=-1;}
void Observe(ACRVehicle* Car){if(Car)Observed.Add(Car);}
void SetFrame(int32 Frame){CurrentFrame=Frame;}
TArray<FHit> Drain(){auto Result=MoveTemp(Pending);Pending.Reset();return Result;}
void Record(ACRVehicle* Car,UPrimitiveComponent* ContactComponent,AActor* Other,
    UPrimitiveComponent* OtherComponent,const FVector& Impulse,const FHitResult& Hit,const FVector& BeforeVelocity)
{
    if(!Observed.Contains(TWeakObjectPtr<ACRVehicle>(Car)))return;
    FHit& Event=Pending.AddDefaulted_GetRef();Event.Frame=CurrentFrame;Event.Time=Car->GetWorld()->GetTimeSeconds();
    Event.Kind=int32(Car->Kind);Event.Car=Car->GetName();Event.ContactComponent=GetNameSafe(ContactComponent);
    Event.OtherActor=Other?Other->GetPathName():TEXT("None");Event.OtherClass=Other?Other->GetClass()->GetName():TEXT("None");
    Event.OtherComponent=GetNameSafe(OtherComponent);Event.Face=Hit.FaceIndex;Event.InitialOverlap=Hit.bStartPenetrating;
    Event.Normal=Hit.ImpactNormal;Event.Point=Hit.ImpactPoint;Event.Impulse=Impulse;
    Event.BeforeVelocity=BeforeVelocity;Event.AfterVelocity=Car->GetVelocity();Event.AppliedThrottle=Car->AppliedThrottle();
    const FTransform Pose=Car->Collision->BodyInstance.GetUnrealWorldTransform();Event.CarLocation=Pose.GetLocation();Event.CarRotation=Pose.Rotator();Event.CarScale=Car->GetActorScale3D();
    if(OtherComponent){Event.OtherObjectType=OtherComponent->GetCollisionObjectType();Event.OtherCollision=uint8(OtherComponent->GetCollisionEnabled());Event.OtherPhysicsResponse=OtherComponent->GetCollisionResponseToChannel(ECC_PhysicsBody);}
}
}
#endif

#if !UE_BUILD_SHIPPING
namespace
{
bool BridgeReplaceDiagnosticHull(const FString& File,int32 Kind=28)
{
    // Opt-in native A/B only. The supplied hull encloses the original render vertices;
    // only the explicit editor CRSaveMirageHull repair flag can save an asset.
    if(Kind!=15&&(Kind<26||Kind>28))return false;
    const auto* Model=CRMovingFleet::Find(ECRVehicleKind(Kind));if(!Model)return false;
    UStaticMesh* Mesh=LoadObject<UStaticMesh>(nullptr,Model->Parts[0].Path);
    TArray<FString> Lines;if(!Mesh||!Mesh->GetBodySetup()||!FFileHelper::LoadFileToStringArray(Lines,*File))return false;
    TArray<FVector> Points;
    for(const FString& Line:Lines){TArray<FString> XYZ;Line.ParseIntoArray(XYZ,TEXT(","),false);if(XYZ.Num()==3)Points.Add(FVector(FCString::Atod(*XYZ[0]),FCString::Atod(*XYZ[1]),FCString::Atod(*XYZ[2])));}
    if(Points.Num()<4||Points.Num()>4096)return false;
    auto* Body=Mesh->GetBodySetup();const int32 Previous=Body->AggGeom.ConvexElems.IsEmpty()?0:Body->AggGeom.ConvexElems[0].VertexData.Num();
    const double Start=FPlatformTime::Seconds();Body->InvalidatePhysicsData();Body->AggGeom.ConvexElems.Reset();
    auto& Hull=Body->AggGeom.ConvexElems.AddDefaulted_GetRef();Hull.VertexData=MoveTemp(Points);Hull.UpdateElemBox();Body->CreatePhysicsMeshes();
    UE_LOG(LogTemp,Display,TEXT("CR_BRIDGE_QA_HULL file=%s previous=%d input_vertices=%d cooked_vertices=%d cook_ms=%.3f"),*File,Previous,Hull.VertexData.Num(),Hull.GetChaosConvexMesh()?Hull.GetChaosConvexMesh()->NumVertices():0,(FPlatformTime::Seconds()-Start)*1000.);
#if WITH_EDITOR
    if(FParse::Param(FCommandLine::Get(),TEXT("CRSaveMirageHull"))||FParse::Param(FCommandLine::Get(),TEXT("CRSaveFleetHull")))
    {
        // Explicit offline repair only. Never regenerate or save in ordinary gameplay.
        if((Hull.VertexData.Num()<4||Hull.VertexData.Num()>128)||!Hull.GetChaosConvexMesh()||!Mesh->GetRenderData()||Mesh->GetRenderData()->LODResources.IsEmpty())return false;
        TArray<FPlane> Planes;Hull.GetPlanes(Planes);
        const auto& Positions=Mesh->GetRenderData()->LODResources[0].VertexBuffers.PositionVertexBuffer;
        double MaxOutside=-DBL_MAX;
        for(uint32 I=0;I<Positions.GetNumVertices();++I)
            for(const FPlane& Plane:Planes)MaxOutside=FMath::Max(MaxOutside,Plane.PlaneDot(FVector(Positions.VertexPosition(I))));
        if(Planes.Num()<4||MaxOutside>.02)
        {UE_LOG(LogTemp,Error,TEXT("CR_MIRAGE_HULL_SAVE_REJECTED source_vertices=%u max_outside_cm=%.8f"),Positions.GetNumVertices(),MaxOutside);return false;}
        UPackage* Package=Mesh->GetOutermost();Package->FullyLoad();Mesh->MarkPackageDirty();
        FSavePackageArgs Args;Args.TopLevelFlags=RF_Public|RF_Standalone;Args.SaveFlags=SAVE_NoError;
        const FString Filename=FPackageName::LongPackageNameToFilename(Package->GetName(),FPackageName::GetAssetPackageExtension());
        const bool Saved=UPackage::SavePackage(Package,Mesh,*Filename,Args);
        const FString Report=FString::Printf(TEXT("{\"saved\":%s,\"asset\":\"%s\",\"source_vertices\":%u,\"hull_vertices\":%d,\"max_outside_cm\":%.8f,\"render_geometry_modified\":false}\n"),Saved?TEXT("true"):TEXT("false"),*Mesh->GetPathName(),Positions.GetNumVertices(),Hull.VertexData.Num(),MaxOutside);
        FString SaveReport=FPaths::ProjectDir()/TEXT("Recovery/MirageHull_2026-11-19/native-save.json");FParse::Value(FCommandLine::Get(),TEXT("CRHullSaveReport="),SaveReport);
        FFileHelper::SaveStringToFile(Report,*SaveReport);
        UE_LOG(LogTemp,Display,TEXT("CR_MIRAGE_HULL_SAVED ok=%d file=%s vertices=%d source_vertices=%u max_outside_cm=%.8f"),Saved,*Filename,Hull.VertexData.Num(),Positions.GetNumVertices(),MaxOutside);
        return Saved;
    }
#endif
    return Hull.GetChaosConvexMesh()!=nullptr;
}
void BridgeDumpGeometry(ACRConceptRoute* Route,ACRVehicle* Car,const FString& Folder)
{
    auto SaveMesh=[&](const TCHAR* Name,const TArray<FVector>& Vertices,const TArray<int32>& Indices)
    {
        TArray<FString> Rows;Rows.Reserve(Vertices.Num()+Indices.Num()/3+1);Rows.Add(TEXT("# read-only native Unreal collision/render data; centimetres"));
        for(const FVector& V:Vertices)Rows.Add(FString::Printf(TEXT("v %.8f %.8f %.8f"),V.X,V.Y,V.Z));
        for(int32 I=0;I+2<Indices.Num();I+=3)Rows.Add(FString::Printf(TEXT("f %d %d %d"),Indices[I]+1,Indices[I+1]+1,Indices[I+2]+1));
        FFileHelper::SaveStringArrayToFile(Rows,*(Folder/Name));
    };
    TArray<FVector> Vertices;TArray<int32> Indices;
    for(int32 Section=0;Section<Route->Road->GetNumSections();++Section)if(const auto* Mesh=Route->Road->GetProcMeshSection(Section);Mesh&&Mesh->bEnableCollision)
    {
        const int32 Base=Vertices.Num();
        for(const auto& V:Mesh->ProcVertexBuffer)Vertices.Add(Route->Road->GetComponentTransform().TransformPosition(V.Position));
        for(int32 I:Mesh->ProcIndexBuffer)Indices.Add(Base+I);
    }
    SaveMesh(TEXT("road-render-collision-sections.obj"),Vertices,Indices);
    FTriMeshCollisionData Raw;Route->Road->GetPhysicsTriMeshData(&Raw,true);Vertices.Reset();Indices.Reset();
    for(const auto& V:Raw.Vertices)Vertices.Add(Route->Road->GetComponentTransform().TransformPosition(FVector(V)));
    for(const auto& T:Raw.Indices)Indices.Append({T.v0,T.v1,T.v2});
    SaveMesh(TEXT("road-collision-provider.obj"),Vertices,Indices);
    int32 Cooked=0;
    if(const auto* Body=Route->Road->GetBodySetup())for(const auto& Mesh:Body->TriMeshGeometries)if(Mesh)
    {
        Vertices.Reset();Indices.Reset();const auto& P=Mesh->Particles();const auto& T=Mesh->Elements();
        for(int32 I=0;I<int32(P.Size());++I)Vertices.Add(Route->Road->GetComponentTransform().TransformPosition(FVector(P.GetX(I))));
        if(T.RequiresLargeIndices())for(const auto& F:T.GetLargeIndexBuffer())Indices.Append({int32(F[0]),int32(F[1]),int32(F[2])});
        else for(const auto& F:T.GetSmallIndexBuffer())Indices.Append({int32(F[0]),int32(F[1]),int32(F[2])});
        SaveMesh(*FString::Printf(TEXT("road-cooked-%d.obj"),Cooked++),Vertices,Indices);
    }
    const auto* Part=Car->MechanicalParts[0].Get();const UStaticMesh* Asset=Part->GetStaticMesh();
    const FTransform Frame=Part->GetComponentTransform().GetRelativeTransform(Car->GetActorTransform());
    if(Asset&&Asset->GetRenderData()&&!Asset->GetRenderData()->LODResources.IsEmpty())
    {
        Vertices.Reset();Indices.Reset();const auto& LOD=Asset->GetRenderData()->LODResources[0];
        for(uint32 I=0;I<LOD.VertexBuffers.PositionVertexBuffer.GetNumVertices();++I)Vertices.Add(Frame.TransformPosition(FVector(LOD.VertexBuffers.PositionVertexBuffer.VertexPosition(I))));
        const auto Buffer=LOD.IndexBuffer.GetArrayView();for(int32 I=0;I<Buffer.Num();++I)Indices.Add(int32(Buffer[I]));
        SaveMesh(TEXT("car-body-render-local.obj"),Vertices,Indices);
    }
    if(Asset&&Asset->GetBodySetup())for(int32 I=0;I<Asset->GetBodySetup()->AggGeom.ConvexElems.Num();++I)
    {
        const auto& Hull=Asset->GetBodySetup()->AggGeom.ConvexElems[I];Vertices.Reset();Indices=Hull.GetChaosConvexIndices();
        for(const FVector& V:Hull.VertexData)Vertices.Add(Frame.TransformPosition(Hull.GetTransform().TransformPosition(V)));
        SaveMesh(*FString::Printf(TEXT("car-shell-convex-local-%d.obj"),I),Vertices,Indices);
    }
    const FString Report=FString::Printf(TEXT("{\"route_length_cm\":%.4f,\"raw_vertices\":%d,\"raw_triangles\":%d,\"fast_cook\":%s,\"deformable\":%s,\"disable_active_edge_precompute\":%s,\"cooked_meshes\":%d,\"smooth_edges\":%s,\"car_scale\":%.4f}\n"),
        Route->RouteLength(),Raw.Vertices.Num(),Raw.Indices.Num(),Raw.bFastCook?TEXT("true"):TEXT("false"),Raw.bDeformableMesh?TEXT("true"):TEXT("false"),
        Raw.bDisableActiveEdgePrecompute?TEXT("true"):TEXT("false"),Cooked,Car->Collision->BodyInstance.bSmoothEdgeCollisions?TEXT("true"):TEXT("false"),Car->GetActorScale3D().X);
    FFileHelper::SaveStringToFile(Report,*(Folder/TEXT("native-mesh-metadata.json")));
}
}
#endif

#if !UE_BUILD_SHIPPING
namespace CRVehicleContactDiagnostics { bool ReplaceMirageHullForQA(const FString& File){return BridgeReplaceDiagnosticHull(File);} bool ReplaceFleetHullForQA(int32 Kind,const FString& File){return BridgeReplaceDiagnosticHull(File,Kind);} }
#endif

// Opt-in native gameplay recording. Velocity is applied once on the run-up;
// ordinary Chaos contacts and steering carry the car onto the saved bridge.
void CRBridgeDriveProof(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    static TWeakObjectPtr<ACRVehicle> Car;
    static TWeakObjectPtr<ACRConceptRoute> Bridge;
    static TWeakObjectPtr<ACameraActor> Camera;
    static FString Output;
    static int32 Frame=-48,CaptureFrames=192,ProofFPS=24;
    static float ProofThrottle=0,InitialSpeed=3000;
    static bool SmoothEdges=false,RequireFullRoute=false;
    static bool Started=false, Finished=false;
    static float MinUp=1, MaxProgress=0, MinLip=3000, InitialHP=0, MaxSide=0;
    static int32 LipSamples=0, SupportSamples=0, MissingSupport=0, HitEvents=0, HorizontalHitEvents=0;
    static float PreviousSpeed=0,MaxUncommandedLoss=0,ExitAlong=-1000;
    static int32 HardRoadHits=0;
    static TArray<FString> Timeline{TEXT("frame,time,progress_cm,side_cm,speed_cm_s,forward_cm_s,vertical_cm_s,speed_change_cm_s,requested_throttle,applied_throttle,steering,rack_deg,gear,rpm,engine_disabled,grounded_wheels,pitch,roll,up_z,health,gameplay_impacts,hit_events,deck_hit,deck_z,deck_nx,deck_ny,deck_nz,deck_face,w0_x,w0_y,w0_z,w0_travel,w0_support,w0_nz,w1_x,w1_y,w1_z,w1_travel,w1_support,w1_nz,w2_x,w2_y,w2_z,w2_travel,w2_support,w2_nz,w3_x,w3_y,w3_z,w3_travel,w3_support,w3_nz,car_x,car_y,car_z,velocity_x,velocity_y,velocity_z,car_scale")};
    static TArray<FString> Contacts{CRVehicleContactDiagnostics::FHit::CsvHeader()};
    auto* W=PC->GetWorld();auto* S=W->GetGameState<ACRGameState>();
    if(Finished||!S||!PC->GetPawn()||PC->bMenuMap||W->GetTimeSeconds()<5)return;
    if(!Started)
    {
        for(TActorIterator<ACRConceptRoute> It(W);It;++It)
            if(It->ActorHasTag(TEXT("CR_ConceptBowlBridge"))) {Bridge=*It;break;}
        if(!Bridge.IsValid())return;
        Output=(FPaths::ProjectSavedDir() / TEXT("QA/BridgeDriveProof"));
        FParse::Value(FCommandLine::Get(),TEXT("CRBridgeDriveOutput="),Output);
        FParse::Value(FCommandLine::Get(),TEXT("CRBridgeProofFPS="),ProofFPS);ProofFPS=FMath::Clamp(ProofFPS,15,120);Frame=-2*ProofFPS;
        FParse::Value(FCommandLine::Get(),TEXT("CRBridgeProofFrames="),CaptureFrames);CaptureFrames=FMath::Clamp(CaptureFrames,48,2400);
        FParse::Value(FCommandLine::Get(),TEXT("CRBridgeProofThrottle="),ProofThrottle);ProofThrottle=FMath::Clamp(ProofThrottle,-1.f,1.f);
        float InitialKmh=108;FParse::Value(FCommandLine::Get(),TEXT("CRBridgeInitialKmh="),InitialKmh);InitialSpeed=FMath::Max(0.f,InitialKmh/.036f);
        SmoothEdges=FParse::Param(FCommandLine::Get(),TEXT("CRBridgeSmoothEdges"));RequireFullRoute=FParse::Param(FCommandLine::Get(),TEXT("CRBridgeRequireFullRoute"));
        IFileManager::Get().MakeDirectory(*Output,true);
        PC->ConsoleCommand(TEXT("EnableAllScreenMessages"));GEngine->ClearOnScreenDebugMessages();
        FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./ProofFPS);
        GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=ProofFPS;
        S->EndTime=W->GetTimeSeconds()+600;
        for(TActorIterator<ACRDriver> It(W);It;++It)
        {
            if(It->Vehicle)It->ExitVehicle(false);
            It->SetActorHiddenInGame(true);It->SetActorEnableCollision(false);
            It->SetActorTickEnabled(false);It->SetActorLocation(FVector(-18000,-18000,400));
        }
        for(TActorIterator<ACRVehicle> It(W);It;++It)It->Destroy();
        for(TActorIterator<ACRPowerup> It(W);It;++It)It->Destroy();
        const FVector Heading=Bridge->RouteDirection(5).GetSafeNormal2D();
        FVector Position=Bridge->RoutePoint(0)-Heading*950;
        Position.Z=CRConceptBowl::HeightAt(Position)+300;
        FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        int32 ProofKind=int32(ECRVehicleKind::MirageCar);FParse::Value(FCommandLine::Get(),TEXT("CRBridgeProofKind="),ProofKind);
        FString HullFile;
        if(FParse::Value(FCommandLine::Get(),TEXT("CRBridgeHullVertices="),HullFile)&&!BridgeReplaceDiagnosticHull(HullFile,ProofKind))
        {UE_LOG(LogTemp,Error,TEXT("CR_BRIDGE_QA_HULL_FAILED"));Finished=true;FPlatformMisc::RequestExitWithStatus(false,1);return;}
        Car=W->SpawnActor<ACRVehicle>(Position,Heading.Rotation(),Spawn);
        if(ProofKind<0||ProofKind>=int32(ECRVehicleKind::Count)){Finished=true;FPlatformMisc::RequestExitWithStatus(false,1);return;}
        Car->Configure(ECRVehicleKind(ProofKind));Car->ParkOnGround();
        auto* Driver=W->SpawnActor<ACRDriver>(Car->GetActorLocation()+FVector(0,260,40),FRotator::ZeroRotator,Spawn);
        auto* AI=W->SpawnActor<AAIController>();AI->Possess(Driver);
        if(!Driver->Enter(Car.Get())){UE_LOG(LogTemp,Error,TEXT("CR_BRIDGE_DRIVE_SEAT_FAILED"));Finished=true;FPlatformMisc::RequestExitWithStatus(false,1);return;}
        Driver->SetActorTickEnabled(false);Driver->SetActorHiddenInGame(true);
        Camera=W->SpawnActor<ACameraActor>();Camera->GetCameraComponent()->SetFieldOfView(62);
        Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
        if(SmoothEdges)Car->Collision->BodyInstance.SetSmoothEdgeCollisionsEnabled(true);
        BridgeDumpGeometry(Bridge.Get(),Car.Get(),Output);
        FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"mass_kg\":%.6f,\"inertia\":\"%s\",\"mass_space\":\"%s\",\"com\":\"%s\",\"hull_file\":\"%s\"}\n"),Car->Collision->GetMass(),*Car->Collision->BodyInstance.GetBodyInertiaTensor().ToString(),*Car->Collision->BodyInstance.GetMassSpaceLocal().ToString(),*Car->Collision->GetCenterOfMass().ToString(),*HullFile.Replace(TEXT("\\"),TEXT("/"))),*(Output/TEXT("native-mass-metadata.json")));
        CRVehicleContactDiagnostics::Reset();CRVehicleContactDiagnostics::Observe(Car.Get());
        InitialHP=Car->Health;Started=true;
    }
    if(!Car.IsValid()||!Bridge.IsValid()||!Camera.IsValid())return;
    CRVehicleContactDiagnostics::SetFrame(Frame);
    const auto Events=CRVehicleContactDiagnostics::Drain();
    for(const auto& Event:Events){Contacts.Add(Event.Csv());++HitEvents;if(!Event.InitialOverlap&&FMath::Abs(Event.Normal.Z)<.5f)++HorizontalHitEvents;if(Event.Frame>=0&&Event.OtherComponent==TEXT("VisibleRoadAndCollision")&&Event.Impulse.Size()/FMath::Max(1.f,Car->Collision->GetMass())>100&&FMath::Abs(Event.Normal.Z)<.8f)++HardRoadHits;}
    const FVector Location=Car->GetActorLocation();
    const float Progress=Bridge->NearestDistance(Location);
    const FVector Forward=Car->GetActorForwardVector().GetSafeNormal2D();
    const FVector Right(-Forward.Y,Forward.X,0);
    const FVector Focus=Location+FVector(0,0,70),Eye=Focus-Forward*1000+Right*820+FVector(0,0,520);
    Camera->SetActorLocationAndRotation(Eye,(Focus-Eye).Rotation());PC->SetViewTarget(Camera.Get());
    const FVector Goal=Bridge->RoutePoint(FMath::Min(Bridge->RouteLength(),Progress+1100));
    const FVector Local=Car->GetActorTransform().InverseTransformVectorNoScale(Goal-Location);
    float Front=-FLT_MAX,Rear=FLT_MAX;
    for(int32 Wheel=0;Wheel<Car->WheelCount();++Wheel){const float X=Car->PhysicsContact(Wheel).X;Front=FMath::Max(Front,X);Rear=FMath::Min(Rear,X);}
    const float Wheelbase=(Front-Rear)*Car->GetActorScale3D().X;
    const float Curvature=2.f*Local.Y/FMath::Max(1.,Local.SizeSquared2D());
    const float Rack=FMath::RadiansToDegrees(FMath::Atan(Wheelbase*Curvature));
    const auto& Profile=CRDriveProfiles::Get(Car->Kind);
    float FrontWidth=0,RearWidth=0,ContactZ=0;
    for(int32 Wheel=0;Wheel<Car->WheelCount();++Wheel){const FVector P=Car->PhysicsContact(Wheel);if(P.X>0)FrontWidth=FMath::Max(FrontWidth,float(FMath::Abs(P.Y)));else RearWidth=FMath::Max(RearWidth,float(FMath::Abs(P.Y)));ContactZ+=P.Z/Car->WheelCount();}
    const FVector COM=Car->GetActorTransform().InverseTransformPosition(Car->Collision->GetCenterOfMass());
    const float Weight=FMath::Clamp((float(COM.X)-Rear)/(Front-Rear),.25f,.75f);
    const float Rollover=FMath::Clamp(.90f*FMath::Lerp(RearWidth,FrontWidth,Weight)/FMath::Max(25.f,float(COM.Z)-ContactZ),.28f,1.50f);
    const float SurfaceGrip=CRGameplay::SurfaceResponse(W,Car->Kind,CRSurface::EType(Car->DrivingSurface)).Grip;
    const float SpeedForward=FVector::DotProduct(Car->GetVelocity(),Car->GetActorForwardVector());
    const float SpeedSide=FVector::DotProduct(Car->GetVelocity(),Car->GetActorRightVector());
    const float Laden=FMath::SmoothStep(1150.f,1500.f,Profile.Mass)*FMath::SmoothStep(250.f,1050.f,FMath::Abs(SpeedForward));
    const float Limit=(1.f-.14f*Laden)*FMath::Abs(W->GetGravityZ())*FMath::Min3(1.36f*Profile.Agility,Rollover,SurfaceGrip);
    const float ParkingLock=FMath::Clamp(34.f*Profile.Agility+5.f,32.f,42.f);
    const float SafeRack=FMath::Min(ParkingLock,FMath::RadiansToDegrees(FMath::Atan(Limit*Wheelbase/FMath::Max(1.f,SpeedForward*SpeedForward+SpeedSide*SpeedSide))));
    Car->SetDriveInput(Frame<0?0:ProofThrottle,Frame<0?0:FMath::Clamp(Rack/FMath::Max(.1f,SafeRack),-1.f,1.f));
    if(RequireFullRoute&&Frame>=0)
    {
        const float Length=Bridge->RouteLength();const FVector Exit=CRBridgeQA::Point(Bridge.Get(),Length,false),ExitDir=(Exit-CRBridgeQA::Point(Bridge.Get(),Length-100,false)).GetSafeNormal2D();
        ExitAlong=FVector::DotProduct(Location-Exit,ExitDir);float Along=Progress;
        if(Progress<100)Along=FVector::DotProduct(Location-CRBridgeQA::Point(Bridge.Get(),0,false),Bridge->RouteDirection(5).GetSafeNormal2D());
        if(Progress>Length-100)Along=Length+ExitAlong;
        CRBridgeQA::Drive(Car.Get(),Bridge.Get(),Along,false);
        if(Progress>Length-80&&ExitAlong>=350)CaptureFrames=FMath::Min(CaptureFrames,Frame+1);
    }
    // Exact reproduction of the published clip: one explicit launch impulse
    // and ZERO gas afterwards. The CSV distinguishes a coast stop from a hit.
    if(Frame==0){if(InitialSpeed>0)Car->Collision->SetPhysicsLinearVelocity(Bridge->RouteDirection(5).GetSafeNormal2D()*InitialSpeed);UE_LOG(LogTemp,Display,TEXT("CR_BRIDGE_EXPLICIT_INITIAL_VELOCITY frame=0 cm_s=%.3f applications=%d gas=%.3f smooth_edges=%d"),InitialSpeed,InitialSpeed>0?1:0,ProofThrottle,SmoothEdges);}
    const FVector Velocity=Car->GetVelocity();
    const float Speed=Velocity.Size2D(),Side=FVector::Dist2D(Location,Bridge->RoutePoint(Progress));
    FHitResult Deck;FCollisionQueryParams DeckQuery(SCENE_QUERY_STAT(BridgeProofDeck),true);DeckQuery.bReturnFaceIndex=true;
    const bool DeckHit=Bridge->Road->LineTraceComponent(Deck,Location+FVector(0,0,100),Location-FVector(0,0,650),DeckQuery);
    FString Row=FString::Printf(TEXT("%d,%.6f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.4f,%.4f,%.4f,%.4f,%d,%.2f,%d,%d,%.4f,%.4f,%.6f,%.3f,%d,%d,%d,%.3f,%.6f,%.6f,%.6f,%d"),
        Frame,W->GetTimeSeconds(),Progress,Side,Speed,FVector::DotProduct(Velocity,Car->GetActorForwardVector()),Velocity.Z,Speed-PreviousSpeed,
        Car->ThrottleInput,Car->AppliedThrottle(),Car->SteeringInput,Car->FrontSteerAngle,int32(Car->CurrentGear),Car->EngineRPM,Car->IsEngineDisabled(),Car->GroundedWheels,
        Car->GetActorRotation().Pitch,Car->GetActorRotation().Roll,Car->GetActorUpVector().Z,Car->Health,Car->ImpactCount,Events.Num(),DeckHit,
        DeckHit?Deck.ImpactPoint.Z:0.,DeckHit?Deck.ImpactNormal.X:0.,DeckHit?Deck.ImpactNormal.Y:0.,DeckHit?Deck.ImpactNormal.Z:0.,DeckHit?Deck.FaceIndex:INDEX_NONE);
    for(int32 Wheel=0;Wheel<4;++Wheel)
    {
        const FVector Foot=Car->GetActorTransform().TransformPosition(Car->PhysicsContact(Wheel));
        FHitResult Support;FCollisionQueryParams Query(SCENE_QUERY_STAT(BridgeProofWheel),true,Car.Get());
        const bool Supported=Wheel<Car->WheelCount()&&W->LineTraceSingleByObjectType(Support,Foot+FVector(0,0,100),Foot-FVector(0,0,180),FCollisionObjectQueryParams(ECC_WorldStatic),Query);
        Row+=FString::Printf(TEXT(",%.3f,%.3f,%.3f,%.4f,%d,%.6f"),Foot.X,Foot.Y,Foot.Z,Car->WheelTravel[Wheel],Supported,Supported?Support.ImpactNormal.Z:0.);
    }
    Row+=FString::Printf(TEXT(",%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f"),Location.X,Location.Y,Location.Z,Velocity.X,Velocity.Y,Velocity.Z,Car->GetActorScale3D().X);
    Timeline.Add(Row);if(Frame>0&&Car->ThrottleInput>=-.05f)MaxUncommandedLoss=FMath::Max(MaxUncommandedLoss,PreviousSpeed-Speed);PreviousSpeed=Speed;
    GEngine->AddOnScreenDebugMessage(198831,.2f,FColor::White,FString::Printf(TEXT("BRIDGE  %.1f km/h   GAS %.2f (applied %.2f)   %.0f m   wheel contacts %d"),Speed*.036f,Car->ThrottleInput,Car->AppliedThrottle(),Progress*.01f,Car->GroundedWheels),false,FVector2D(1.2f));
    if(Frame>=0&&Frame<CaptureFrames)
    {
        MaxProgress=FMath::Max(MaxProgress,Progress);MinUp=FMath::Min(MinUp,float(Car->GetActorUpVector().Z));
        const float Along=FVector::DotProduct(Location-Bridge->RoutePoint(0),Bridge->RouteDirection(5).GetSafeNormal2D());
        if(Along>-300&&Along<800){++LipSamples;MinLip=FMath::Min(MinLip,float(Car->GetVelocity().Size2D()));}
        if(Progress>50&&Progress<Bridge->RouteLength()-50)
        {
            MaxSide=FMath::Max(MaxSide,float(FVector::Dist2D(Location,Bridge->RoutePoint(Progress))));
            FHitResult Hit;FCollisionQueryParams Query;Query.bTraceComplex=true;++SupportSamples;
            if(!Bridge->Road->LineTraceComponent(Hit,Location+FVector(0,0,100),Location-FVector(0,0,650),Query))++MissingSupport;
        }
        FScreenshotRequest::RequestScreenshot(Output/FString::Printf(TEXT("frame-%06d.png"),Frame),false,false);
    }
    ++Frame;
    if(Frame==CaptureFrames+1)
    {
        const bool Passed=LipSamples>2&&SupportSamples>10&&MissingSupport==0&&MaxSide<300&&MaxProgress>(RequireFullRoute?Bridge->RouteLength()-400:3000)&&(!RequireFullRoute||ExitAlong>=350)&&(InitialSpeed>0?MinLip>1200:MinLip>100)&&MinUp>.7f&&Car->Health>=InitialHP*.98f&&HardRoadHits==0&&MaxUncommandedLoss<100;
        FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"passed\":%s,\"fps\":%d,\"frames\":%d,\"initial_kmh\":%.2f,\"minimum_lip_kmh\":%.2f,\"progress_cm\":%.2f,\"minimum_up\":%.3f,\"health\":%.2f,\"initial_health\":%.2f}\n"),Passed?TEXT("true"):TEXT("false"),ProofFPS,CaptureFrames,InitialSpeed*.036f,MinLip*.036f,MaxProgress,MinUp,Car->Health,InitialHP),*(Output/TEXT("recording.json")));
        FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"frames\":%d,\"requested_throttle\":%.4f,\"initial_cm_s\":%.4f,\"velocity_applications\":%d,\"smooth_edges\":%s,\"require_full_route\":%s,\"route_length_cm\":%.3f}\n"),
            CaptureFrames,ProofThrottle,InitialSpeed,InitialSpeed>0?1:0,SmoothEdges?TEXT("true"):TEXT("false"),RequireFullRoute?TEXT("true"):TEXT("false"),Bridge->RouteLength()),*(Output/TEXT("controls.json")));
        FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"full_route\":%s,\"exit_cm\":%.3f,\"hard_road_hits\":%d,\"maximum_uncommanded_speed_loss_cm_s\":%.4f,\"quality_limit_cm_s\":100,\"normal_input_driver\":%s}\n"),RequireFullRoute?TEXT("true"):TEXT("false"),ExitAlong,HardRoadHits,MaxUncommandedLoss,RequireFullRoute?TEXT("true"):TEXT("false")),*(Output/TEXT("quality.json")));
        FFileHelper::SaveStringArrayToFile(Timeline,*(Output/TEXT("frames.csv")));
        FFileHelper::SaveStringArrayToFile(Contacts,*(Output/TEXT("contacts.csv")));
        UE_LOG(LogTemp,Display,TEXT("CR_BRIDGE_COAST_DIAGNOSTIC frames=%d hit_events=%d horizontal_hit_events=%d final_speed=%.3f requested_gas=%.3f applied_gas=%.3f rpm=%.1f"),Timeline.Num(),HitEvents,HorizontalHitEvents,Speed,Car->ThrottleInput,Car->AppliedThrottle(),Car->EngineRPM);
        UE_LOG(LogTemp,Display,TEXT("CR_BRIDGE_DRIVE_TRACKING lip_samples=%d support_samples=%d missing_support=%d max_side=%.1f"),LipSamples,SupportSamples,MissingSupport,MaxSide);
        UE_LOG(LogTemp,Display,TEXT("CR_BRIDGE_FULL_DIAGNOSTIC full_route=%d exit_cm=%.1f hard_road_hits=%d max_uncommanded_loss_cm_s=%.3f"),RequireFullRoute,ExitAlong,HardRoadHits,MaxUncommandedLoss);
        Finished=true;UE_LOG(LogTemp,Display,TEXT("CR_BRIDGE_DRIVE_PROOF_%s progress=%.1f lip=%.1f up=%.3f"),Passed?TEXT("OK"):TEXT("FAILED"),MaxProgress,MinLip,MinUp);
        FPlatformMisc::RequestExitWithStatus(false,Passed?0:1);
    }
#endif
}
