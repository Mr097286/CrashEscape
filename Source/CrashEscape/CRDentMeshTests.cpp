#include "CRGame.h"
#include "CRDoorSkin.h"
#include "CRDentZones.h"
#include "CRImpactLoad.h"
#include "CRGameplayExperiments.h"
#include "CRMovingFleetData.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
namespace
{
// Decode the same fractional band as CRImpactFinish and CR_ImpactGlass.
int32 SurfacePatternFromData(float Packed)
{
    return FMath::FloorToInt(FMath::Frac(Packed*128.f)*256.f+.5f);
}

// CPU reference for the vertex path in Tools/build_impact_finish.py.
// The bevel is applied only to actual impacts, not to the raised lips.
float FoldPull(const FVector3f& Q,const FVector3f& Push,float Packed,float Fall)
{
    if(Fall<=0.f||Packed<=0.f)return Fall;
    const float Gain=FMath::FloorToFloat(Packed*128.f)/128.f-4.f*FMath::FloorToFloat(Packed*.25f);
    const int32 Pattern=SurfacePatternFromData(Packed);
    const float Seed=FMath::Frac(Pattern*.61803399f+.15f);
    const float Phase=FMath::Frac(Pattern*.381966f+.37f);
    const int32 Choice=Pattern%5;
    const FVector3f N=Push.GetAbs();
    const bool Top=N.Z>FMath::Max(N.X,N.Y),Door=N.Y>FMath::Max(N.X,N.Z);
    const float U=Top||Door?Q.X:Q.Y,V=Top?Q.Y:Q.Z;
    const FVector3f D=Push/FMath::Max(.01f,Push.Size());
    const float Angle=(Seed-.5f)*(Door?.58f:Top?.41f:.78f)+(Top?D.Y:-D.Z)
        +(Choice==1?.21f:Choice==3?-.24f:0.f);
    const float Strong=FMath::SmoothStep(.62f,1.94f,Gain);
    const float Scale=.62f+.38f*Strong;
    float X=(U-Angle*V)/Scale;
    float Y=(V+Angle*U)*1.22f/Scale;
    Y*=Seed<.42f?-1.f:1.f;
    X=(X+.10f*Y)*(Phase<.5f?1.f:-1.f);
    X*=Choice==0?1.31f:Choice==3?.84f:1.f;
    Y*=Choice==0?.78f:Choice==1?1.24f:1.f;
    const float Spread=.32f*X*X+FMath::Square(Y+.14f*X);
    return Fall*(1.f-.24f*Strong*FMath::SmoothStep(.025f,.80f,Spread));
}

// Replay the material's displacement including the raised crease and the
// normalization of overlapping radii. Inputs are in component coordinates.
FVector DentDisplacement(TConstArrayView<float> Data,const FVector& Vertex)
{
    FVector3f Delta=FVector3f::ZeroVector;
    float Weight=0.f;
    for(int32 I=0;I+7<FMath::Min(32,Data.Num());I+=8)
    {
        if(Data[I+3]<=.01f)continue;
        const FVector3f P(Data[I],Data[I+1],Data[I+2]);
        const FVector3f Push(Data[I+4],Data[I+5],Data[I+6]);
        const FVector3f Q=(FVector3f(Vertex)-P)/Data[I+3];
        const float Fall=FMath::Square(FMath::Clamp(1.f-Q.SizeSquared(),0.f,1.f));
        Delta+=Push*FoldPull(Q,Push,Data[I+7],Fall);
        Weight+=Fall;
    }
    return FVector(Delta/FMath::Max(1.f,Weight));
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRDentMesh,"CrashEscape.Damage.DentMeshSafety",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRDentMesh::RunTest(const FString&)
{
 auto* W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
 auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=1000;W->BeginPlay();S->HandleBeginPlay();int Checked=0;
 for(auto Kind:{ECRVehicleKind::Muscle,ECRVehicleKind::Klin,ECRVehicleKind::Tricycle,ECRVehicleKind::Armored,ECRVehicleKind::Ram})
 {
  auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,200),FRotator::ZeroRotator);C->Configure(Kind);
  TestTrue(TEXT("Actual imported body available"),C->HasMechanicalModel());if(!C->HasMechanicalModel()){C->Destroy();continue;}
  auto* Main=C->MechanicalParts[0].Get();const FBox B=Main->GetStaticMesh()->GetBoundingBox();
  const FVector Roof(B.GetCenter().X,B.GetCenter().Y,B.Max.Z);
  C->AddDent(Main->GetComponentTransform().TransformPosition(Roof),40);
  TestTrue(TEXT("Roof impact deforms the top of the shell inward"),
      C->Dents.Num()==1&&C->Dents[0].Push.Z<-4.&&FMath::Abs(C->Dents[0].Push.X)<.1);
  for(int Axis=0;Axis<3;++Axis)
  for(int Variant=0;Variant<5;++Variant)
  {
   C->Dents.Reset();
   for(int Hit=0;Hit<8;++Hit){FVector Point=B.GetCenter();if(Axis==0)Point.X=B.Max.X-8;else if(Axis==1)Point.Y=B.Max.Y-8;else Point.Z=B.Max.Z-2;if(Axis<2)Point.Z+=Hit%2?12:-12;C->AddDent(Main->GetComponentTransform().TransformPosition(Point),40);}
   // Cover all five folds on the same geometry, independent of the random
   // family assigned at spawn. Keep the actual impact strength and direction.
   for(int32 I=0;I<C->Dents.Num();++I)
       C->Dents[I].SurfacePattern=uint8(25+31*((Variant+I)%5));
   C->RefreshDents();
   TArray<UStaticMeshComponent*> Bodies;Bodies.Add(Main);for(auto P:C->FleetPanels)if(P&&P->IsVisible())Bodies.Add(P.Get());
   int Faces=0,Folded=0,WellFormedFolded=0,Collapsed=0;float MaxMove=0,MaxFlipArea=0,MaxFlipAspect=0;
   for(auto* Part:Bodies)
   {
    UStaticMesh* Mesh=Part->GetStaticMesh();if(!Mesh||!Mesh->GetRenderData()||Mesh->GetRenderData()->LODResources.IsEmpty())continue;
    const auto& LOD=Mesh->GetRenderData()->LODResources[0];const auto& VB=LOD.VertexBuffers.PositionVertexBuffer;
    if(!Mesh->bAllowCPUAccess)continue;
    TArray<FVector> Before,After;const FTransform T=Part->GetComponentTransform();
    const auto& Data=Part->GetCustomPrimitiveData().Data;
    if(!TestTrue(TEXT("Body material receives all four displacement channels"),Data.Num()>=32))continue;
    for(uint32 i=0;i<VB.GetNumVertices();++i)
    {
     const FVector V(VB.VertexPosition(i)),Delta=DentDisplacement(Data,V);
     Before.Add(V);After.Add(V+Delta);MaxMove=FMath::Max(MaxMove,float(T.TransformVector(Delta).Size()));TestFalse(TEXT("Deformation remains finite"),(V+Delta).ContainsNaN());
    }
    const auto Indices=LOD.IndexBuffer.GetArrayView();
    for(int i=0;i+2<Indices.Num();i+=3)
    {
     const int A=Indices[i],B0=Indices[i+1],D=Indices[i+2];const FVector N=FVector::CrossProduct(Before[B0]-Before[A],Before[D]-Before[A]);if(N.SizeSquared()<1.e-8)continue;
     const FVector M=FVector::CrossProduct(After[B0]-After[A],After[D]-After[A]);++Faces;if(M.SizeSquared()<N.SizeSquared()*.0001)++Collapsed;if(FVector::DotProduct(N,M)<=0){++Folded;MaxFlipArea=FMath::Max(MaxFlipArea,float(N.Size()*.5));const float Edge=FMath::Max3(FVector::DistSquared(Before[A],Before[B0]),FVector::DistSquared(Before[A],Before[D]),FVector::DistSquared(Before[B0],Before[D]));const float Aspect=float(N.Size())/FMath::Max(.0001f,Edge);MaxFlipAspect=FMath::Max(MaxFlipAspect,Aspect);if(Aspect>.05f)++WellFormedFolded;}
    }
   }
   AddInfo(FString::Printf(TEXT("DENT_MESH kind=%d axis=%d faces=%d flipped=%d maxMove=%.2f flipArea=%.6f flipAspect=%.6f"),int(Kind),Axis,Faces,Folded,MaxMove,MaxFlipArea,MaxFlipAspect));
   TestTrue(TEXT("Checks actual original triangles"),Faces>500);// Old imported meshes contain extremely thin slivers. Comparing their
   // old and bent normals misclassifies a small curved-surface change as a
   // reversal. Check conditioned faces and also reject collapsed geometry.
   TestEqual(TEXT("Dents preserve orientation of well-conditioned faces"),WellFormedFolded,0);TestEqual(TEXT("Dents do not collapse original triangles"),Collapsed,0);TestTrue(TEXT("Visible deformation is bounded"),MaxMove>5&&MaxMove<=24.1f);++Checked;
  }
  C->Destroy();
 }
 TestEqual(TEXT("Five families for each front, side and roof case"),Checked,75);W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRProgressiveCrush, "CrashEscape.Damage.ProgressiveCrush",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCRProgressiveCrush::RunTest(const FString&)
{
    UWorld* World=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    auto* State=World->SpawnActor<ACRGameState>();
    World->SetGameState(State);
    State->EndTime=1000;
    State->GameplayFeatures=CRGameplay::All;
    World->BeginPlay();
    State->HandleBeginPlay();

    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        const FString Label=FString::Printf(TEXT("kind=%d "),int32(Model.Kind));
        auto* Car=World->SpawnActor<ACRVehicle>(FVector(0,0,320),FRotator(0,33,0),Spawn);
        Car->Configure(Model.Kind);
        if(!TestTrue(Label+TEXT("body available"),Car->HasMechanicalModel()&&Car->MechanicalParts[0]->GetStaticMesh()))
        {
            Car->Destroy();
            continue;
        }
        auto* Shell=Car->MechanicalParts[0].Get();
        const auto Zones=CRDentZones::ForVehicle(*Car,*Shell);
        const FBox Bounds=Shell->GetStaticMesh()->GetBoundingBox().TransformBy(
            Shell->GetComponentTransform().GetRelativeTransform(Car->GetActorTransform()));
        FVector Roof=Bounds.GetCenter(),Left=Roof,Right=Roof;
        Roof.Z=Bounds.Max.Z;
        Left.Y=Bounds.Min.Y;
        Right.Y=Bounds.Max.Y;
        FVector Hood=Zones.Hood.GetCenter(),Corner=Zones.FrontBumper.GetCenter();
        Hood.Z=FMath::Lerp(Zones.Hood.Min.Z,Zones.Hood.Max.Z,.74);
        Corner.X=Zones.FrontBumper.Max.X;
        Corner.Y+=Zones.FrontBumper.GetExtent().Y*.71;
        const auto Hit=[&](const FVector& Local,float Dose,bool Defer=false)
        {
            Car->AddDent(Car->GetActorTransform().TransformPosition(Local),Dose,Defer);
        };
        // Strike the very same corner from two directions on a rotated car.
        for(double End:{-1.,1.})for(double Side:{-1.,1.})
        {
            const FBox& Box=End>0.?Zones.FrontBumper:Zones.RearBumper;
            FVector Point=Box.GetCenter();
            Point.X=End>0.?Box.Max.X:Box.Min.X;
            Point.Y+=Side*Box.GetExtent().Y*.72;
            for(bool Crosswise:{false,true})
            {
                Car->RepairAtGarage();
                const FQuat Orientation=Car->GetActorQuat();
                const FVector Normal=Orientation.RotateVector(Crosswise?FVector(0.,-Side,0.):FVector(-End,0.,0.));
                const auto Load=CRImpactLoad::Resolve(*Car,Orientation,Normal,Normal*1900.);
                TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&Load);
                Hit(Point,28.f,true);
                if(!TestEqual(Label+TEXT("one corner strike"),Car->Dents.Num(),1))continue;
                const auto& Dent=Car->Dents[0];
                if(Crosswise)TestTrue(Label+TEXT("side blow compresses the corner inward"),
                    -Side*Dent.Push.Y>FMath::Abs(Dent.Push.X));
                else TestTrue(Label+TEXT("end-on blow retains the raised bumper fold"),CRDentZones::IsFoldedCorner(Dent));
            }
        }
        // Read a fixed point on the visible surface over a series of hits.
        // The shader must progressively deepen the crease after the first hit.
        for(const FVector& Local:{Hood,Corner,Roof,Left,Right})
        {
            Car->RepairAtGarage();
            double Previous=0.;
            int32 OriginalPattern=INDEX_NONE;
            for(int32 N=0;N<3;++N)
            {
                Hit(Local,28.f);
                if(!TestEqual(Label+TEXT("same strike stays in one slot"),Car->Dents.Num(),1))break;
                auto* Body=Shell;
                if(Car->FleetPanels[7]->IsVisible())
                {
                    Body=Car->FleetPanels[7].Get();
                    if(Local==Hood&&Zones.HasSeparateHood&&Car->PanelComponent(2))Body=Car->PanelComponent(2);
                    if(Local==Corner&&Car->PanelComponent(0))Body=Car->PanelComponent(0);
                }
                const FVector Sample=Body->GetComponentTransform().InverseTransformPosition(
                    Car->GetActorTransform().TransformPosition(Local));
                if(N==0)OriginalPattern=int32(Car->Dents[0].SurfacePattern);
                TestTrue(Label+TEXT("the first pattern is within the supported range"),
                    OriginalPattern>=0&&OriginalPattern<250);
                TestEqual(Label+TEXT("repeat impact preserves original surface pattern"),
                    int32(Car->Dents[0].SurfacePattern),OriginalPattern);
                const auto Snapshot=Body->GetCustomPrimitiveData().Data;
                if(!TestTrue(Label+TEXT("body has a complete dent slot"),Snapshot.Num()>=8))break;
                TestEqual(Label+TEXT("material decodes the original dent pattern"),
                    SurfacePatternFromData(Snapshot[7]),OriginalPattern);
                Car->RefreshDents();
                TestTrue(Label+TEXT("refresh reproduces identical material data"),
                    Snapshot==Body->GetCustomPrimitiveData().Data);
                const double Movement=DentDisplacement(Snapshot,Sample).Size();
                TestTrue(Label+TEXT("material displacement increases through three strikes"),Movement>Previous+.02);
                Previous=Movement;
            }
        }
        Car->RepairAtGarage();
        Hit(Hood,28.f,true);
        Hit(Corner,28.f,true);
        TestTrue(Label+TEXT("combined blow defers presentation until both dents are ready"),
            DentDisplacement(Shell->GetCustomPrimitiveData().Data,Hood).IsNearlyZero());
        Car->RefreshDents();
        TestTrue(Label+TEXT("combined blow updates the body in one pass"),
            DentDisplacement(Shell->GetCustomPrimitiveData().Data,Hood).Size()>2.);
        Hit(Roof,28.f);
        Hit(Left,28.f);
        const auto Saved=Car->Dents;
        const auto Material=Shell->GetCustomPrimitiveData().Data;
        Hit(Right,3.f);
        Hit(Right,28.f);
        if(TestEqual(Label+TEXT("four independent contacts are preserved"),Saved.Num(),4)
            &&TestEqual(Label+TEXT("the new side remains in history"),Car->Dents.Num(),5)
            &&TestEqual(Label+TEXT("material budget remains bounded"),int(Car->DentMotionCount),4))
        {
            uint32 UsedMetal=0,UsedGlass=0;
            for(int32 I=0;I<4;++I)
            {
                const int32 Pattern=Saved[I].SurfacePattern;
                const uint32 Fold=1u<<(Pattern%5),Pane=1u<<((Pattern/5)%5);
                TestTrue(Label+TEXT("active dents have distinct metal and glass families"),
                    !(UsedMetal&Fold)&&!(UsedGlass&Pane));
                UsedMetal|=Fold;
                UsedGlass|=Pane;
                if(TestTrue(Label+TEXT("full dent slot uploaded"),Material.IsValidIndex(I*8+7)))
                    TestEqual(Label+TEXT("material preserves each surface pattern"),
                        SurfacePatternFromData(Material[I*8+7]),Pattern);
                TestTrue(Label+TEXT("a fifth equal or lighter hit cannot transplant a crease"),
                    Saved[I].Point.Equals(Car->Dents[I].Point)&&Saved[I].Push.Equals(Car->Dents[I].Push)
                    &&Saved[I].SurfacePattern==Car->Dents[I].SurfacePattern);
            }
            TestTrue(Label+TEXT("no visual popping on equal overflow"),Material==Shell->GetCustomPrimitiveData().Data);
            Hit(Hood,28.f);
            TestTrue(Label+TEXT("a full bodywork budget still permits deeper existing dents"),
                Car->Dents[0].Push.Size()>Saved[0].Push.Size());
        }
        Car->RepairAtGarage();
        Hit(Hood,28.f);Hit(Corner,28.f);Hit(Roof,28.f);Hit(Left,3.f);Hit(Right,28.f);
        TestTrue(Label+TEXT("a hard hit may still replace a shallow scrape"),
            Car->Dents.Num()==5&&Car->Dents[3].Point.Y>0.&&Car->Dents[4].Point.Y<0.);
        Car->Destroy();
    }
    World->EndPlay(EEndPlayReason::Quit);
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRDirectionalCrush, "CrashEscape.Damage.DirectionalCrush",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCRDirectionalCrush::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);
    S->StartTime=-10;S->EndTime=1000;S->GameplayFeatures=CRGameplay::All;
    W->BeginPlay();S->HandleBeginPlay();
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        const FString Id=FString::Printf(TEXT("kind=%d "),int32(Model.Kind));
        auto* Car=W->SpawnActor<ACRVehicle>(FVector(0,0,500),FRotator(0,37,0),Spawn);
        Car->Configure(Model.Kind);
        auto* Body=Car->MechanicalParts[0].Get();
        if(!TestTrue(Id+TEXT("body available"),Body&&Body->GetStaticMesh())){Car->Destroy();continue;}
        const FTransform T=Car->GetActorTransform();
        const auto Z=CRDentZones::ForVehicle(*Car,*Body);
        const FBox B=Body->GetStaticMesh()->GetBoundingBox().TransformBy(Body->GetComponentTransform().GetRelativeTransform(T));
        auto Hit=[&](FVector Point,FVector Normal)
        {
            const FVector N=T.TransformVectorNoScale(Normal);
            const auto Sample=CRImpactLoad::Resolve(*Car,T.GetRotation(),N,N*2250.);
            TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&Sample);
            Car->Damage(Car->MaxHealth()*.06f,T.TransformPosition(Point),false,0,false,Car->MaxHealth()*.25f);
        };
        for(double Side:{-1.,1.})
        {
            for(double End:{-1.,1.})
            {
                Car->RepairAtGarage();
                const FBox& Box=End>0?Z.FrontBumper:Z.RearBumper;
                Hit(Box.GetCenter()+Box.GetExtent()*FVector(End,.72*Side,.25),FVector(-End,0,0));
                const uint8 Lamp=(End>0?1:4)*(Side>0?1:2);
                const FString Label=Id+FString::Printf(TEXT("corner=%d "),int32(Lamp));
                TestEqual(Label+TEXT("only impacted lamp region"),CRDentZones::DamagedLamps(*Car),Lamp);
                TestTrue(Label+TEXT("end crushed inward"),Car->Dents.Num()>0&&Car->Dents[0].Push.X*End<-6.);
            }
            Car->RepairAtGarage();
            Hit(B.GetCenter()+B.GetExtent()*FVector(0,Side,0),FVector(0,-Side,0));
            TestTrue(Id+TEXT("side stays local"),Car->Dents.Num()==1&&Car->Dents[0].Push.Y*Side<-6.&&!CRDentZones::DamagedLamps(*Car));
        }
        Car->RepairAtGarage();
        Hit(B.GetCenter()+B.GetExtent()*FVector(0,0,1),FVector(0,0,-1));
        TestTrue(Id+TEXT("falling object depresses roof"),Car->Dents.Num()==1&&Car->Dents[0].Push.Z<-6.&&!CRDentZones::DamagedLamps(*Car));
        Car->RepairAtGarage();
        const FVector Front=Z.FrontBumper.GetCenter()+Z.FrontBumper.GetExtent()*FVector(1,0,0);
        Hit(Front,FVector(-1,0,0));
        Car->AdvanceDentAnimation(.5f); // Measure the permanent profile.
        const auto& Data=Body->GetCustomPrimitiveData().Data;
        TestTrue(Id+TEXT("bonnet has compressed front and raised ridge"),Car->Dents.Num()==2&&
            Data.Num()>=24&&Data[14]<-5.f&&Data[22]>5.f&&Data[16]<Data[8]);
        if(Z.HasSeparateHood)
        {
            TestTrue(Id+TEXT("first compression loosens the latch"),!Car->IsPanelDetached(2)&&Car->PanelWear[2]>=40);
            Hit(Front,FVector(-1,0,0));
            TestTrue(Id+TEXT("repeated straight compression retains both hinges"),!Car->IsPanelDetached(2)&&Car->PanelWear[2]>=40);
        }
        Car->RepairAtGarage();
        TestTrue(Id+TEXT("fully repaired"),!Car->IsPanelDetached(2)&&Car->Dents.IsEmpty()&&!CRDentZones::DamagedLamps(*Car));
        Car->Destroy();
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRHoodVariety,"CrashEscape.Damage.HoodVariety",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRHoodVariety::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);
    S->StartTime=-10;S->EndTime=1000;S->GameplayFeatures=CRGameplay::All;
    W->BeginPlay();S->HandleBeginPlay();
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    constexpr int32 Variants=5, NX=17, NY=21;
    int32 Cars=0,Pairs=0,Ridges=0,ShearPairs=0,VerticalHits=0;
    double FleetMin=DBL_MAX,FleetMax=0.;
    double MinShear=DBL_MAX,MaxShear=0.;
    int32 UnderHits=0;
    double MinMiddle=DBL_MAX,MaxMiddle=-DBL_MAX,MinLip=DBL_MAX,MaxLip=-DBL_MAX;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        const FString Id=FString::Printf(TEXT("kind=%d "),int32(Model.Kind));
        auto* Car=W->SpawnActor<ACRVehicle>(FVector(180,-90,410),FRotator(0,37,0),Spawn);
        if(!TestNotNull(Id+TEXT("spawned"),Car))continue;
        Car->Configure(Model.Kind);
        if(!TestTrue(Id+TEXT("shell loaded"),Car->HasMechanicalModel()&&Car->MechanicalParts[0]->GetStaticMesh()))
        {Car->Destroy();continue;}
        auto* Shell=Car->MechanicalParts[0].Get();
        const auto Zones=CRDentZones::ForVehicle(*Car,*Shell);
        const FBox& Box=Zones.Hood;
        const FVector Centre=Box.GetCenter(),Half=Box.GetExtent();
        const FVector Strike=Centre+Half*FVector(.42,0.,.70);
        const auto Health=Car->Health;
        Car->AddDent(Car->GetActorTransform().TransformPosition(Strike),35.f);
        if(!TestTrue(Id+TEXT("one hood impact"),Car->Dents.Num()==1&&CRDentZones::OnHood(Box,Car->Dents[0].Point)))
        {Car->Destroy();continue;}
        const FCRDent Source=Car->Dents[0];
        auto* Lid=Car->FindComponentByTag<UStaticMeshComponent>(FName(TEXT("CR_LiftBonnet")));
        auto* Body=Zones.HasSeparateHood?Car->PanelComponent(2):Lid;
        if(!Body||!Body->IsVisible())Body=Car->FleetPanels[7]->IsVisible()?Car->FleetPanels[7].Get():Shell;
        if(!TestTrue(Id+TEXT("visible bonnet or body"),Body&&Body->IsVisible()&&Body->GetStaticMesh()))
        {Car->Destroy();continue;}
        const auto* Anchor=(Body==Lid&&Lid)?Lid->GetAttachParent():static_cast<USceneComponent*>(Body);
        const auto MeshToCar=Anchor->GetComponentTransform().GetRelativeTransform(Car->GetActorTransform());
        // A shared sampling plane at the impact height isolates actual mesh displacement
        // from paint, camera angle, lighting, and the panel's rigid transform.
        TArray<FVector> Samples;
        for(int32 X=0;X<NX;++X)for(int32 Y=0;Y<NY;++Y)
        {
            const FVector P(FMath::Lerp(Box.Min.X,Box.Max.X,double(X)/(NX-1)),
                FMath::Lerp(Box.Min.Y,Box.Max.Y,double(Y)/(NY-1)),Strike.Z);
            Samples.Add(MeshToCar.InverseTransformPosition(P));
        }
        TArray<double> Profiles[Variants];
        double MinPeak=DBL_MAX,MaxPeak=0.;
        for(int32 V=0;V<Variants;++V)
        {
            const uint8 Pattern=uint8(25+31*V);
            Car->Dents[0].SurfacePattern=Pattern;
            Car->RefreshDents();
            const auto Data=Body->GetCustomPrimitiveData().Data;
            if(!TestTrue(Id+TEXT("requested family reaches mesh"),
                Data.Num()>=8&&SurfacePatternFromData(Data[7])==Pattern))break;
            for(const auto& P:Samples)
                Profiles[V].Add(MeshToCar.TransformVector(DentDisplacement(Data,P)).Z);
            Car->RefreshDents();
            TestTrue(Id+TEXT("repeated refresh keeps the exact displacement input"),
                Data==Body->GetCustomPrimitiveData().Data);
            TestTrue(Id+TEXT("changing shape preserves HP, point and load"),
                Health==Car->Health&&Car->Dents.Num()==1&&Car->Dents[0].Point==Source.Point&&Car->Dents[0].Push==Source.Push);
            for(int32 Earlier=0;Earlier<V;++Earlier)
            {
                double Peak=0.;
                for(int32 I=0;I<Samples.Num();++I)
                {
                    const double Diff=FMath::Abs(Profiles[V][I]-Profiles[Earlier][I]);
                    if(!FMath::IsFinite(Diff)){AddError(Id+TEXT("nonfinite hood profile"));break;}
                    Peak=FMath::Max(Peak,Diff);
                }
                TestTrue(Id+FString::Printf(TEXT("folds %d and %d differ by at least 5 mm"),Earlier,V),Peak>=.5);
                MinPeak=FMath::Min(MinPeak,Peak);MaxPeak=FMath::Max(MaxPeak,Peak);
                ++Pairs;
            }
        }
        // An axial load also creates a second, raised slot on a high hood hit.
        // Check the ridge in the car's frame independently of the fold family.
        for(int32 Side:{-1,0,1})
        {
            Car->RepairAtGarage();
            const FVector Hit=Strike+FVector(0,Side*.27*Half.Y,0);
            const CRImpactLoad::FSample Load{Car,FVector(-1,0,0),FVector::ZeroVector};
            TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&Load);
            Car->AddDent(Car->GetActorTransform().TransformPosition(Hit),35.f);
            const auto& Data=Shell->GetCustomPrimitiveData().Data;
            if(!TestTrue(Id+TEXT("a strong hood load creates a raised ridge"),
                Data.Num()>=16&&Data[11]>0&&Data[14]>0&&Data[15]==0))continue;
            const FVector Ridge=Shell->GetComponentTransform().GetRelativeTransform(Car->GetActorTransform())
                .TransformPosition(FVector(Data[8],Data[9],Data[10]));
            const double Lateral=Ridge.Y-Centre.Y;
            TestTrue(Id+TEXT("ridge follows the struck side behind the impact"),
                Ridge.X<Hit.X&&(Side?Side*Lateral>Half.Y*.1:FMath::Abs(Lateral)<.01));
            ++Ridges;
        }
        // Reverse the shear without moving the contact or changing impact dose.
        // Use the same cosmetic family for the two loads and the vertical control.
        double LateralCm[2]={};
        int32 Recorded=0;
        for(int32 Sign:{-1,1,0})
        {
            Car->RepairAtGarage();
            const FVector Normal=Sign?FVector(-1,0,0):FVector(0,0,-1);
            const CRImpactLoad::FSample Load{Car,Normal,FVector(0,Sign*.75,0)};
            TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&Load);
            Car->AddDent(Car->GetActorTransform().TransformPosition(Strike),35.f,true);
            if(!TestTrue(Id+TEXT("one fixed central contact"),Car->Dents.Num()==1&&
                Car->Dents[0].Point.Equals(Source.Point,.01)&&Car->Dents[0].Push.Z<-5.))continue;
            Car->Dents[0].SurfacePattern=25;
            Car->RefreshDents();
            const auto& Data=Shell->GetCustomPrimitiveData().Data;
            const FTransform Local=Shell->GetComponentTransform().GetRelativeTransform(Car->GetActorTransform());
            if(!TestTrue(Id+TEXT("hood load reaches mesh"),Data.Num()>=8&&Data[3]>0.))continue;
            if(Sign==0)
            {
                // Side lips can rise on a falling-object dent. Only a central
                // positive peak trailing the strike is an axial buckle.
                bool CentralRidge=false;
                for(int32 I=8;I+7<Data.Num()&&I<32;I+=8)
                {
                    if(Data[I+3]<=0.f||Data[I+7]!=0.f||Data[I+6]<=0.f)continue;
                    const FVector P=Local.TransformPosition(FVector(Data[I],Data[I+1],Data[I+2]));
                    CentralRidge|=P.X<Strike.X-.10*Half.X&&FMath::Abs(P.Y-Centre.Y)<.20*Half.Y;
                }
                TestFalse(Id+TEXT("vertical hit leaves no central compression ridge"),CentralRidge);
                ++VerticalHits;
                continue;
            }
            if(!TestTrue(Id+TEXT("central shearing load raises the bonnet"),
                Data.Num()>=16&&Data[11]>0&&Data[14]>0&&Data[15]==0))continue;
            const FVector Ridge=Local.TransformPosition(FVector(Data[8],Data[9],Data[10]));
            LateralCm[Sign>0?1:0]=Ridge.Y-Centre.Y;
            TestTrue(Id+FString::Printf(TEXT("ridge follows shear sign %d"),Sign),
                Ridge.X<Strike.X&&Sign*(Ridge.Y-Centre.Y)>0.);
            ++Recorded;
        }
        const double ShearDelta=LateralCm[1]-LateralCm[0];
        if(Recorded==2)
        {
            TestTrue(Id+TEXT("reversing shear shifts the ridge at least 5% of half width"),
                ShearDelta>=.05*Half.Y);
            MinShear=FMath::Min(MinShear,ShearDelta);
            MaxShear=FMath::Max(MaxShear,ShearDelta);
            ++ShearPairs;
        }
        // A nose catching the bonnet from below reverses the order of the
        // raised and depressed regions. Test the combined displacement at
        // both centres, including the overlap of all active material slots.
        Car->RepairAtGarage();
        {
            const CRImpactLoad::FSample Load{Car,FVector(-.8,0,.6),FVector::ZeroVector};
            TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&Load);
            Car->AddDent(Car->GetActorTransform().TransformPosition(Strike),35.f,true);
        }
        if(TestEqual(Id+TEXT("one impact from below"),Car->Dents.Num(),1))
        {
            Car->Dents[0].SurfacePattern=25;
            Car->RefreshDents();
            const auto& Data=Body->GetCustomPrimitiveData().Data;
            const auto ToCar=Body->GetComponentTransform().GetRelativeTransform(Car->GetActorTransform());
            if(TestTrue(Id+TEXT("under-strike depresses panel and lifts front lip"),
                Data.Num()>=16&&Data[3]>0.f&&Data[11]>0.f&&Data[6]<0.f&&Data[14]>0.f&&
                SurfacePatternFromData(Data[7])==25&&Data[15]==0.f))
            {
                const FVector Middle(Data[0],Data[1],Data[2]);
                const FVector Lip(Data[8],Data[9],Data[10]);
                const double MiddleX=ToCar.TransformPosition(Middle).X;
                const double LipX=ToCar.TransformPosition(Lip).X;
                const double MiddleZ=ToCar.TransformVector(DentDisplacement(Data,Middle)).Z;
                const double LipZ=ToCar.TransformVector(DentDisplacement(Data,Lip)).Z;
                TestTrue(Id+TEXT("raised edge is ahead of the contact towards the nose"),
                    LipX>Strike.X&&LipX>MiddleX);
                TestTrue(Id+TEXT("net bonnet centre displacement is down"),MiddleZ<0.);
                TestTrue(Id+TEXT("net leading edge displacement is up"),LipZ>0.);
                MinMiddle=FMath::Min(MinMiddle,MiddleZ);MaxMiddle=FMath::Max(MaxMiddle,MiddleZ);
                MinLip=FMath::Min(MinLip,LipZ);MaxLip=FMath::Max(MaxLip,LipZ);
                AddInfo(FString::Printf(TEXT("HOOD_UNDER kind=%d middle_cm=%.4f lip_cm=%.4f forward_cm=%.4f"),
                    int32(Model.Kind),MiddleZ,LipZ,LipX-Strike.X));
                ++UnderHits;
            }
        }
        AddInfo(FString::Printf(TEXT("HOOD_VARIETY kind=%d min_peak_cm=%.6f max_peak_cm=%.6f shear_minus_cm=%.3f shear_plus_cm=%.3f required_delta_cm=%.3f"),
            int32(Model.Kind),MinPeak,MaxPeak,LateralCm[0],LateralCm[1],.05*Half.Y));
        FleetMin=FMath::Min(FleetMin,MinPeak);FleetMax=FMath::Max(FleetMax,MaxPeak);
        Car->Destroy();++Cars;
    }
    TestEqual(TEXT("All playable bonnets"),Cars,int32(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)));
    TestEqual(TEXT("All ten distinct pairs per car"),Pairs,10*Cars);
    TestEqual(TEXT("Left, middle and right ridge checks"),Ridges,3*Cars);
    TestEqual(TEXT("Two opposite shears on each bonnet"),ShearPairs,Cars);
    TestEqual(TEXT("One vertical control per bonnet"),VerticalHits,Cars);
    TestEqual(TEXT("One under-strike per bonnet"),UnderHits,Cars);
    if(UnderHits>0)
        AddInfo(FString::Printf(TEXT("HOOD_UNDER_TOTAL cars=%d min_middle_cm=%.4f max_middle_cm=%.4f min_lip_cm=%.4f max_lip_cm=%.4f"),
            UnderHits,MinMiddle,MaxMiddle,MinLip,MaxLip));
    AddInfo(FString::Printf(TEXT("HOOD_SHEAR_TOTAL pairs=%d vertical=%d min_delta_cm=%.4f max_delta_cm=%.4f"),
        ShearPairs,VerticalHits,MinShear,MaxShear));
    AddInfo(FString::Printf(TEXT("HOOD_VARIETY_TOTAL cars=%d pairs=%d samples=%d ridges=%d min_peak_cm=%.6f max_peak_cm=%.6f"),
        Cars,Pairs,NX*NY,Ridges,FleetMin,FleetMax));
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFrontBodyworkAllCars, "CrashEscape.Damage.FrontBodyworkAllCars",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCRFrontBodyworkAllCars::RunTest(const FString&)
{
    auto* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    auto* State = World->SpawnActor<ACRGameState>();
    World->SetGameState(State);
    State->StartTime = -10;
    State->EndTime = 1000;
    State->GameplayFeatures = CRGameplay::All;
    World->BeginPlay();
    State->HandleBeginPlay();

    const auto VisibleBodyFor = [](const ACRVehicle& Car, bool Hood)
    {
        if (Hood)
            if (const auto* Layout = CRFleetPanels::Find(Car.Kind); Layout && Layout->Parts[2].Box.GetCenter().X > 0)
                if (auto* Panel = Car.PanelComponent(2); Panel && Panel->IsVisible())
                    return Panel;
        if (!Hood)
            if (auto* Bumper = Car.PanelComponent(0); Bumper && Bumper->IsVisible())
                return Bumper;
        if (Car.FleetPanels[7] && Car.FleetPanels[7]->IsVisible())
            return Car.FleetPanels[7].Get();
        return Car.MechanicalParts[0].Get();
    };
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    int32 Checked = 0;
    for (const auto& Model : CRMovingFleet::ActiveModels)
    for (const int32 Side : {0, -1, 1})
    {
        const bool Hood = Side == 0;
        const TCHAR* Area = Hood ? TEXT("hood") : Side < 0 ? TEXT("left bumper") : TEXT("right bumper");
        const FString Label = FString::Printf(TEXT("kind=%d %s: "), int32(Model.Kind), Area);
        auto* Car = World->SpawnActor<ACRVehicle>(FVector(0, 0, 240), FRotator(0, 27, 0), Spawn);
        if (!TestNotNull(Label + TEXT("registered vehicle spawns"), Car)) continue;
        Car->Configure(Model.Kind);
        if (!TestTrue(Label + TEXT("the complete visual shell is available"),
                Car->HasMechanicalModel() && Car->MechanicalParts[0] && Car->MechanicalParts[0]->GetStaticMesh()))
        {
            Car->Destroy();
            continue;
        }

        const auto Zones = CRDentZones::ForVehicle(*Car, *Car->MechanicalParts[0]);
        const auto* Layout = CRFleetPanels::Find(Car->Kind);
        const FBox& Zone = Hood ? Zones.Hood : Zones.FrontBumper;
        if (!TestTrue(Label + TEXT("the visual bodywork zone is valid"), Zone.IsValid != 0))
        {
            Car->Destroy();
            continue;
        }
        FVector Point = Zone.GetCenter();
        if (Hood)
        {
            Point.Y += Zone.GetExtent().Y * .31;
            Point.Z = FMath::Lerp(Zone.Min.Z, Zone.Max.Z, .74);
        }
        else
        {
            Point.X = FMath::Lerp(Zone.Min.X, Zone.Max.X, .90);
            Point.Y += Side * .72 * Zone.GetExtent().Y;
        }
        const FVector Hit = Car->GetActorTransform().TransformPosition(Point);
        const float Health = Car->Health;
        if (Hood)
        {
            double LastDepth = 0.;
            for (float Dose : {3.f, 13.f, 28.f})
            {
                Car->AddDent(Hit, Dose);
                if (TestEqual(Label + TEXT("one contact creates one saved dent"), Car->Dents.Num(), 1))
                {
                    const double Depth = Car->Dents[0].Push.Size();
                    TestTrue(Label + TEXT("taps, medium knocks and heavy hits are distinct"), Depth > LastDepth + .25);
                    LastDepth = Depth;
                }
                Car->RepairAtGarage();
            }
        }
        if (Hood && Layout && Layout->Parts[2].Path && Layout->Parts[2].Box.Max.X < 0)
        {
            Car->PanelWear[2] = 85;
            Car->RefreshFleetPanels(true);
            TestTrue(Label + TEXT("the rear wing is already detached"), Car->IsPanelDetached(2));
        }
        // Exercise the production damage path once per freshly spawned car.
        Car->Damage(28.f, Hit, true, 2);
        Car->AdvanceDentAnimation(.5f); // Compare the settled mesh to the stored hit.
        TestTrue(Label + TEXT("the impact deals noncritical damage"), Car->Health > 0 && Car->Health < Health);
        TestTrue(Label + TEXT("the bumper remains attached after one impact"), !Car->IsPanelDetached(0));

        const FCRDent* LocalDent = Car->Dents.FindByPredicate([&](const FCRDent& Dent)
        {
            return FVector::DistSquared(Point, Dent.Point) < FMath::Square(48.)
                && (Hood ? Dent.Push.Z < -2. : Dent.Push.X < -2. && Dent.Push.Y * Side > .5);
        });
        if (TestNotNull(Label + TEXT("registered impact deforms the struck area in the expected direction"), LocalDent))
        {
            const auto* Body = VisibleBodyFor(*Car, Hood);
            TestTrue(Label + TEXT("the deformed body mesh remains visible"), Body && Body->IsVisible());
            if (Body)
            {
                const auto& Data = Body->GetCustomPrimitiveData().Data;
                // The replicated hit is unchanged. For these outer bumper
                // contacts, the visible sheet transfers some load into the
                // wing above 6.1 cm. Check its settled vector and width in
                // vehicle space independently of the material upload path.
                FVector ExpectedPush = LocalDent->Push;
                float ExpectedRadius = CRDentZones::Radius(*LocalDent);
                const double Depth = ExpectedPush.Size();
                if (!Hood && Depth > 6.1)
                {
                    const double Blend = FMath::SmoothStep(6., 13., Depth);
                    const double Shear = FMath::Clamp((FMath::Abs(ExpectedPush.Y) + .44 * FMath::Abs(ExpectedPush.Z)) / Depth, 0., 1.);
                    ExpectedRadius *= float(1. + (.085 + .155 * Shear) * Blend);
                    ExpectedPush *= FVector(1. + .065 * Blend, 1. - .080 * Blend, 1.);
                }
                const FVector WorldPush = Car->GetActorTransform().TransformVector(ExpectedPush);
                bool ShaderInput = false;
                for (int32 Index = 0; Index + 6 < Data.Num(); Index += 8)
                {
                    const FVector LocalPush(Data[Index + 4], Data[Index + 5], Data[Index + 6]);
                    ShaderInput |= Data[Index + 3] > 0.f
                        && Body->GetComponentTransform().TransformVector(LocalPush).Equals(WorldPush, .10);
                }
                TestTrue(Label + TEXT("the visible part receives the local deformation in its shader data"), ShaderInput);
                const int32 PrimarySlot = 8 * int32(LocalDent - Car->Dents.GetData());
                const int32 RimSlot = 8 * Car->Dents.Num();
                if (TestTrue(Label + TEXT("the impact has room for a raised lip"), Data.Num() >= RimSlot + 8))
                {
                    const FVector Primary(Data[PrimarySlot+4], Data[PrimarySlot+5], Data[PrimarySlot+6]);
                    const FVector Rim(Data[RimSlot+4], Data[RimSlot+5], Data[RimSlot+6]);
                    const FVector Dist(Data[RimSlot]-Data[PrimarySlot], Data[RimSlot+1]-Data[PrimarySlot+1], Data[RimSlot+2]-Data[PrimarySlot+2]);
                    TestTrue(Label + TEXT("the rim rises opposite the crush, clear of the deepest point"),
                        FVector::DotProduct(Primary, Rim) < 0 && Dist.Size() > Data[RimSlot+3]
                        && Dist.Size() < Data[PrimarySlot+3] && Data[RimSlot+3] > 0.f && Rim.Size() < Primary.Size() * .5);
                    TestTrue(Label + TEXT("uniform vehicle scale preserves the local deformation footprint"),
                        FMath::IsNearlyEqual(Data[PrimarySlot+3], ExpectedRadius, .05f));
                }
            }
            AddInfo(FString::Printf(TEXT("FRONT_BODYWORK kind=%d area=%s impact=%s dent=%s push=%s"),
                int32(Model.Kind), Area, *Point.ToString(), *LocalDent->Point.ToString(), *LocalDent->Push.ToString()));
        }

        Car->RepairAtGarage();
        TestTrue(Label + TEXT("repair removes all saved deformation and restores health"),
            Car->Dents.IsEmpty() && FMath::IsNearlyEqual(Car->Health, Health));
        for (const auto& Panel : Car->FleetPanels)
        {
            if (!Panel || !Panel->GetStaticMesh()) continue;
            const auto& Data = Panel->GetCustomPrimitiveData().Data;
            for (int32 Index = 3; Index < FMath::Min(32, Data.Num()); Index += 8)
                TestEqual(Label + TEXT("repair clears even temporarily hidden panels"), Data[Index], 0.f);
        }
        if (const auto* Body = VisibleBodyFor(*Car, Hood))
        {
            const auto& Data = Body->GetCustomPrimitiveData().Data;
            bool ActiveDent = false;
            for (int32 Index = 3; Index < FMath::Min(32, Data.Num()); Index += 8)
                ActiveDent |= Data[Index] > 0.f;
            TestFalse(Label + TEXT("repair clears the visible material's dent radius"), ActiveDent);
        }

        if (Hood)
        {
            Car->ShieldUntil = World->GetTimeSeconds() + 10.f;
            // Vehicle-pair hits bypass the static-hit rate limiter but still obey the shield.
            Car->Damage(28.f, Hit, false, 1, false, 28.f);
            TestTrue(Label + TEXT("the shield blocks health and visual damage"),
                Car->Dents.IsEmpty() && FMath::IsNearlyEqual(Car->Health, Health));
        }
        ++Checked;
        Car->Destroy();
    }
    TestEqual(TEXT("Every active model exercised hood and both bumper corners"),
        Checked, 3 * int32(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)));
    World->EndPlay(EEndPlayReason::Quit);
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRDoorFold,"CrashEscape.Damage.DoorFold",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRDoorFold::RunTest(const FString&)
{
    // Independent surface probes from the original vehicle body triangles.
    // Rays parallel to Y, in car cm, rounded to the nearest cm. Each side
    // (-Y, +Y) stores |Y| at X=0 then at the six X values below, with three
    // heights per X. Zero skips a hole or an exposed inboard frame member.
    // Klin uses its narrow sill. A shell bounding box includes the arches.
    using K=ECRVehicleKind;
    struct FSkin { K Kind; int32 Z; uint8 Y[2][19]; };
    static constexpr int32 Xs[]={-43,-34,-25,25,34,43};
    static constexpr FSkin Skins[]={
        {K::Baklan,2,{{77,77,77,76,77,77,76,77,77,76,77,77,76,77,77,77,77,77,77},
                      {77,77,77,77,77,77,77,77,77,77,77,77,77,77,77,77,77,77,77}}},
        {K::Barracuda,2,{{107,107,106,105,107,106,107,107,106,107,107,106,105,107,106,105,107,106,105},
                         {108,108,107,106,108,107,107,108,107,107,108,107,106,108,107,106,108,107,106}}},
        {K::Bizon,2,{{101,101,101,100,101,101,101,101,101,100,101,101,100,101,101,100,101,101,100},
                     {101,101,101,101,101,101,101,101,101,101,101,101,101,101,101,101,101,101,100}}},
        {K::Forsazh,2,{{109,109,109,108,109,109,110,109,109,110,109,109,108,109,109,108,109,109,108},
                       {109,109,109,108,109,109,110,109,109,110,109,109,108,109,109,108,109,109,108}}},
        {K::Hornet,2,{{95,94,94,93,94,94,93,94,94,94,95,95,94,96,95,95,96,96,95},
                      {95,95,94,93,95,94,93,95,94,93,95,95,94,96,95,94,96,96,95}}},
        {K::Klyk,2,{{98,98,98,97,98,98,97,98,98,97,98,98,97,98,98,97,98,98,97},
                    {98,98,98,97,98,98,97,98,98,97,98,98,97,98,98,97,98,98,97}}},
        {K::Kometa,2,{{110,109,109,108,109,109,108,110,109,108,111,111,110,111,111,110,112,111,111},
                      {110,109,108,108,109,109,108,109,109,108,111,111,110,111,111,110,112,111,111}}},
        {K::Poloz,2,{{86,82,82,82,82,82,82,82,82,82,86,86,85,86,86,85,86,86,85},
                     {86,82,82,82,82,82,82,82,82,82,86,86,85,87,86,86,87,86,86}}},
        {K::Ricochet,2,{{109,109,109,109,109,109,109,109,109,109,109,109,109,109,109,109,109,109,109},
                        {109,109,109,109,109,109,109,109,109,109,109,109,109,109,109,109,109,109,109}}},
        {K::Tesak,-17,{{86,86,86,84,86,87,86,86,87,86,86,86,84,86,86,84,86,86,84},
                       {87,87,86,85,87,88,86,87,88,87,87,86,85,87,86,85,87,86,85}}},
        {K::Vector,2,{{115,114,114,114,115,114,114,115,115,114,115,115,115,115,115,115,115,115,115},
                      {115,115,114,114,115,115,114,115,115,115,115,115,115,115,115,115,115,115,115}}},
        {K::Virazh,2,{{96,83,84,104,95,95,101,93,93,99,97,97,95,98,97,95,99,98,96},
                      {96,83,84,105,88,88,104,91,91,97,98,97,95,99,97,95,99,98,95}}},
        {K::Muscle,2,{{117,120,120,120,119,117,117,117,117,117,117,117,117,117,117,117,117,118,117},
                      {117,120,120,120,119,117,118,117,117,118,117,118,117,117,118,117,117,118,118}}},
        {K::Armored,3,{{133,129,129,131,135,135,131,136,135,131,122,137,137,0,0,0,0,0,0},
                       {133,129,129,132,136,135,132,136,135,132,122,137,137,0,0,0,0,0,0}}},
        {K::Klin,-15,{{49,59,58,58,47,47,47,49,49,48,49,45,0,49,46,46,46,46,45},
                      {49,59,58,58,47,47,47,49,49,48,49,45,0,49,46,46,46,47,45}}},
        {K::Rocket,54,{{100,101,101,101,101,101,101,101,101,101,100,100,100,100,100,100,100,100,100},
                       {101,102,101,101,101,101,101,101,101,101,101,101,101,101,101,101,101,101,101}}},
        {K::BlackOrangeMuscle,-12,{{95,94,93,90,95,93,90,95,93,89,95,92,89,95,92,89,95,92,88},
                                   {95,95,93,91,95,93,90,95,93,89,95,92,89,95,93,89,95,93,89}}},
        {K::BlackOrangeMuscle43,-9,{{98,97,98,98,97,98,98,98,98,98,97,98,96,97,97,96,97,97,96},
                                    {95,93,93,94,93,94,94,94,94,94,96,97,95,96,97,95,96,97,95}}},
        {K::MirageCar,-6,{{90,88,88,88,88,89,89,89,89,89,91,91,91,91,91,91,92,92,91},
                          {90,88,89,89,89,89,89,89,89,89,91,91,91,91,92,91,92,92,91}}},
    };
    UWorld* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);
    S->StartTime=-10.f;S->EndTime=10000.f;S->GameplayFeatures=CRGameplay::All;
    W->BeginPlay();S->HandleBeginPlay();
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Striker=W->SpawnActor<ACRVehicle>(FVector(-800,0,600),FRotator::ZeroRotator,Spawn);
    Striker->Configure(K::Hornet);
    const auto Face=CRDentZones::ForVehicle(*Striker,*Striker->MechanicalParts[0]).FrontBumper;
    int32 Checked=0;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        const FSkin* Skin=nullptr;
        for(const auto& Entry:Skins)if(Entry.Kind==Model.Kind){Skin=&Entry;break;}
        if(!TestNotNull(TEXT("Measured door profile"),Skin))continue;
        auto* Car=W->SpawnActor<ACRVehicle>(FVector(400,-50,600),FRotator(0,29,0),Spawn);
        if(!TestNotNull(TEXT("Vehicle"),Car))continue;
        Car->Configure(Model.Kind);
        auto* Shell=Car->HasMechanicalModel()?Car->MechanicalParts[0].Get():nullptr;
        if(!TestTrue(TEXT("Mechanical shell"),Shell&&Shell->GetStaticMesh())){Car->Destroy();continue;}
        for(int32 I=0;I<2;++I)
        {
            Car->RepairAtGarage();
            const double Side=I?1.:-1.;
            const FVector Centre(0.,Side*Skin->Y[I][0],Skin->Z);
            const FVector Hit=Car->GetActorTransform().TransformPosition(Centre);
            const float Start=Car->Health;
            const float Dose=Car->MaxHealth()*.05f;
            // The test hit saturates the existing high-speed HP multiplier.
            const float ExpectedHP=Start-Dose*Car->PanelDamageMultiplier(Hit)*1.14f;
            const int32 Hits=Car->ImpactCount;
            const FString Id=FString::Printf(TEXT("DOOR_FOLD kind=%d side=%d "),int32(Car->Kind),int32(Side));
            {
                const CRImpactLoad::FSample Load{Car,FVector(0.,-Side,0.),FVector::ZeroVector,1950.f};
                TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&Load);
                Car->Damage(Dose,Hit,false,0,false,Car->MaxHealth()*.233f);
            }
            const float After=Car->Health;
            Car->AdvanceDentAnimation(.5f);
            TestTrue(Id+TEXT("one hit, no second health charge"),int32(Car->ImpactCount)==Hits+1
                &&Car->Dents.Num()==1&&After==Car->Health&&FMath::IsNearlyEqual(After,ExpectedHP,.01f));
            const FTransform Local=Shell->GetComponentTransform().GetRelativeTransform(Car->GetActorTransform());
            auto Displacement=[&](const FVector& P)
            {
                return Local.TransformVector(DentDisplacement(Shell->GetCustomPrimitiveData().Data,
                    Local.InverseTransformPosition(P)));
            };
            const double Inward=-Side*Displacement(Centre).Y;
            double Outward=-DBL_MAX;
            double FarMove=Displacement(FVector(0.,-Side*Skin->Y[1-I][0],Skin->Z)).Size();
            FVector Lip=FVector::ZeroVector;
            int32 Index=1;
            for(int32 X:Xs)for(int32 DZ:{0,7,14})
            {
                const uint8 NearY=Skin->Y[I][Index],FarY=Skin->Y[1-I][Index];
                ++Index;
                if(FarY)FarMove=FMath::Max(FarMove,Displacement(FVector(X,-Side*FarY,Skin->Z+DZ)).Size());
                if(!NearY)continue;
                const FVector P(X,Side*NearY,Skin->Z+DZ);
                const double Lift=Side*Displacement(P).Y;
                if(Lift>Outward){Outward=Lift;Lip=P;}
            }
            AddInfo(Id+FString::Printf(TEXT("in_cm=%.3f out_cm=%.3f opposite_cm=%.4f lip_x=%.0f lip_z=%.0f hp=%.2f->%.2f"),
                Inward,Outward,FarMove,Lip.X,Lip.Z,Start,Car->Health));
            TestTrue(Id+TEXT("metal pressed into door"),Inward>2.);
            TestTrue(Id+TEXT("net lip protrusion on measured skin"),Outward>.5);
            TestTrue(Id+TEXT("opposite side unchanged"),FarMove<.01);
            Car->RepairAtGarage();
            Car->AdvanceDentAnimation(.5f);
            TestTrue(Id+TEXT("repair clears dent and lip"),Car->Dents.IsEmpty()&&!Car->bAnimatingDents
                &&Displacement(Centre).IsNearlyZero(.01)&&Displacement(Lip).IsNearlyZero(.01)
                &&FMath::IsNearlyEqual(Car->Health,Car->MaxHealth(),.01f));
            {
                const auto Profile=CRDoor::DoorSkin(Model.Kind);
                const double Belt=Profile.BeltZ;
                const double Y=Centre.Y;
                auto Movement=[&](double X,double Z){return Displacement(FVector(X,Y,Z));};
                auto Impact=[&](double X,double Slide,float Body,double ZOffset=0.)
                {
                    const CRImpactLoad::FSample Load{Car,FVector(0.,-Side,0.),FVector(Slide,0.,0.),1950.f};
                    TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&Load);
                    const FVector Q=Car->GetActorTransform().TransformPosition(FVector(X,Y,Skin->Z+ZOffset));
                    Car->Damage(FMath::Min(Dose,Body*.25f),Q,false,0,false,Body);
                    Car->AdvanceDentAnimation(.5f);
                };
                Impact(0.,0.,Car->MaxHealth()*.233f);
                const double Waist=-Side*Movement(Profile.Front*.46,Profile.Height+(Belt-Profile.Height)*.60).Y;
                const double Floor=-Side*Movement(7.,Profile.SillZ+5.).Y;
                TestTrue(Id+TEXT("body takes load at waist and sill"),Waist>1.&&Floor>2.);
                const double Zlow=Profile.SillZ+6., Zhigh=Profile.BeltZ-7.;
                double AtSill[2]={},AtGlass[2]={};
                for(int32 H=0;H<2;++H)
                {
                    Car->RepairAtGarage();
                    const double Z=H?Zhigh:Zlow;
                    Impact(0.,0.,Car->MaxHealth()*.233f,Z-Skin->Z);
                    TestTrue(Id+TEXT("contact stays at the struck level"),
                        Car->Dents.Num()==1&&FMath::Abs(Car->Dents[0].Point.Z-Z)<.1);
                    AtSill[H]=-Side*Movement(6.,Zlow).Y;
                    AtGlass[H]=-Side*Movement(6.,Zhigh).Y;
                    TestTrue(Id+TEXT("height response stays local and finite"),!Movement(6.,Z).ContainsNaN()&&
                        Displacement(FVector(0.,-Y,Z)).IsNearlyZero(.01));
                }
                AddInfo(Id+FString::Printf(TEXT("lower_cm=%.2f/%.2f upper_cm=%.2f/%.2f"),AtSill[0],AtSill[1],AtGlass[0],AtGlass[1]));
                TestTrue(Id+TEXT("low hit concentrates on the sill and high hit on the belt"),
                    AtSill[0]>AtSill[1]+.5&&AtGlass[1]>AtGlass[0]+.5);
                // Supply the other car's actual bumper while the manifold reports
                // a point at mid-height. Exercise both ends of each measured panel.
                const FQuat Facing=Car->GetActorQuat()*FRotator(0.,-90.*Side,0.).Quaternion();
                for(int32 H=0;H<2;++H)
                {
                    Car->RepairAtGarage();
                    const double X=H?Profile.Front-6.:Profile.Rear+6.;
                    const double Z=H?Zhigh:Zlow;
                    const FVector Q=Car->GetActorTransform().TransformPosition(FVector(X,Y,Skin->Z));
                    const FVector Patch=Car->GetActorTransform().TransformPosition(FVector(X,Side*Profile.Width,Z));
                    const FVector Band=Face.GetCenter()+FVector(0.,0.,Face.GetExtent().Z*.55);
                    Striker->SetActorLocationAndRotation(Patch-Facing.RotateVector(Band*Striker->GetActorScale3D()),
                        Facing,false,nullptr,ETeleportType::TeleportPhysics);
                    CRImpactLoad::FSample Load{Car,FVector(0.,-Side,0.),FVector::ZeroVector,1950.f};
                    Load.Across=Striker;
                    TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&Load);
                    Car->AddDent(Q,Car->MaxHealth()*.233f);
                    TestTrue(Id+(H?TEXT("front high bumper band"):TEXT("rear low bumper band")),
                        Car->Dents.Num()==1&&FMath::Abs(Car->Dents[0].Point.Z-Z)<.15
                        &&FMath::Abs(Car->Dents[0].Point.X-X)<.15);
                }
                const double Latch=FMath::Max(Profile.Rear+2.,FMath::Min(-12.,Profile.Rear*.78));
                Car->RepairAtGarage();
                Impact(Latch,0.,3.f);
                TestTrue(Id+TEXT("tap keeps trailing edge seated"),
                    Car->DentMotionCount<=1&&Side*Movement(Profile.Rear+4.,Belt-4.).Y<.1);
                double Skew[2]={};
                for(int32 Way=0;Way<2;++Way)
                {
                    Car->RepairAtGarage();
                    Impact(0.,Way?.42:-.42,Car->MaxHealth()*.233f);
                    Skew[Way]=Movement(0.,Skin->Z).Z;
                }
                TestTrue(Id+TEXT("oblique fold follows signed slide"),Skew[0]<-1.&&Skew[1]>1.);
                Car->RepairAtGarage();
                Impact(Latch,0.,Car->MaxHealth()*.25f);
                const double First=Side*Movement(Profile.Rear+4.,Belt-2.).Y;
                const double LowFirst=Side*Movement(Profile.Rear+9.,Profile.SillZ+4.).Y;
                Impact(Latch,0.,Car->MaxHealth()*.25f);
                const double Second=Side*Movement(Profile.Rear+4.,Belt-2.).Y;
                const double LowSecond=Side*Movement(Profile.Rear+9.,Profile.SillZ+4.).Y;
                AddInfo(Id+FString::Printf(TEXT("waist=%.2f sill=%.2f oblique=%.2f/%.2f edge=%.2f->%.2f base=%.2f->%.2f"),
                    Waist,Floor,Skew[0],Skew[1],First,Second,LowFirst,LowSecond));
                if(Model.Kind==K::Armored||Model.Kind==K::Klin)
                    TestTrue(Id+TEXT("stiff shell or open chassis retains the sill"),Car->Dents.Num()==1&&LowSecond<LowFirst+1.);
                else TestTrue(Id+TEXT("second impact pulls the upper and lower trailing seam out"),
                    Car->Dents.Num()==1&&Second>First+1.&&LowSecond>LowFirst+2.&&Second>2.);
                TestTrue(Id+TEXT("second side still fixed"),Displacement(FVector(-30.,-Y,15.)).Size()<.01);
                Car->RepairAtGarage();
                TestTrue(Id+TEXT("latch and sill restored together"),
                    Car->Dents.IsEmpty()&&Movement(-31.,-13.).Size()<.01&&Movement(-38.,Belt-2.).Size()<.01);
            }
            ++Checked;
        }
        Car->Destroy();
    }
    Striker->Destroy();
    TestEqual(TEXT("Both doors of every active model"),Checked,2*int32(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)));
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    return true;
}
#endif
