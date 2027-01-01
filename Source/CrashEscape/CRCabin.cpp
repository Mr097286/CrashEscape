#include "CRCabin.h"
#include "CRGame.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

#if !UE_BUILD_SHIPPING
#include "Camera/CameraActor.h"
#include "CRBonnetResponse.h"
#include "Foundry/CRFoundryLamps.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Camera/CameraComponent.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#endif

#if WITH_DEV_AUTOMATION_TESTS
#include "CRBombShard.h"
#include "CRFleetPanelData.h"
#include "CRMovingFleetData.h"
#include "CRVehicleUnderbody.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#endif

namespace CRCabin
{
namespace
{
using K=ECRVehicleKind;
using V=FVector;
constexpr int Edges=18;
struct FPane
{
    K Kind;
    int Side;
    V Axis,Centre;
    V Middle[Edges],Outer[Edges];
};
const FPane Panes[]={
#include "CRCabinGlass.inl"
};
const FName GlassTag(TEXT("CR_FracturedGlazing"));

// Live glass always stays on the original opaque body. Follow the four
// existing mesh-local dent channels without claiming or changing any slot.
V Deform(V P,TConstArrayView<float> Data)
{
    V D=V::ZeroVector;
    double W=0.;
    for(int I=0;I+7<FMath::Min(32,Data.Num());I+=8)
    {
        if(Data[I+3]<=.01)continue;
        const V Q=(P-V(Data[I],Data[I+1],Data[I+2]))/Data[I+3];
        const double Fall=FMath::Square(FMath::Max(0.,1.-Q.SizeSquared()));
        D+=V(Data[I+4],Data[I+5],Data[I+6])*Fall;
        W+=Fall;
    }
    return P+D/FMath::Max(1.,W);
}

struct FGlass : FProcMeshSection
{
    uint32 Add(V P,V N,FColor Dye)
    {
        auto& A=ProcVertexBuffer.AddDefaulted_GetRef();
        A.Position=P;A.Normal=N;A.Color=Dye;
        A.Tangent=FProcMeshTangent(((FMath::Abs(N.Z)<.89?V::UpVector:V::RightVector)^N).GetSafeNormal(),false);
        SectionLocalBox+=P;
        return uint32(ProcVertexBuffer.Num()-1);
    }
    void Face(V A,V B,V C,V N,FColor Dye)
    {
        const uint32 I=Add(A,N,Dye);Add(B,N,Dye);Add(C,N,Dye);
        if((((C-A)^(B-A))|N)>0.)ProcIndexBuffer.Append({I,I+1,I+2});
        else ProcIndexBuffer.Append({I,I+2,I+1});
    }
    void Line(V A,V B,V N,double Width,FColor Dye)
    {
        const V D=(N^(B-A)).GetSafeNormal()*Width;
        const V H=N*.14;
        Face(A+D+H,A-D+H,B-D*.65+H,N,Dye);
        Face(A+D+H,B-D*.65+H,B+D*.65+H,N,Dye);
    }
    void Pane(const FPane& Glass,TConstArrayView<float> Data,int Seed,bool Wreck)
    {
        const V N=Glass.Axis.GetSafeNormal();
        FRandomStream Stream(Seed);
        const V H=N*(Wreck?.58:.76);
        const V Centre=Deform(Glass.Centre,Data)+H;
        V Mid[Edges],Rim[Edges],Split[Edges];
        const FColor White(132,170,186),Ice(66,108,134),Fine(38,68,93);
        for(int I=0;I<Edges;++I)
        {
            Mid[I]=Deform(Glass.Middle[I],Data)+H;
            Rim[I]=Deform(Glass.Outer[I],Data)+H;
            Split[I]=FMath::Lerp(Centre,Mid[I],double(Stream.FRandRange(.21f,.54f)));
        }
        // The burnt shell loses its original colour. Restore dark glass
        // inside its measured gasket only. Live panes keep their paint shader.
        const V Origin=FMath::Lerp(Centre,Mid[Seed%Edges],.32);
        for(int I=0;I<Edges;++I)
        {
            const int J=(I+1)%Edges;
            if(Wreck)
            {
                const FColor Smoked(2,7,12);
                Face(Centre,Mid[I],Mid[J],N,Smoked);
                Face(Mid[I],Rim[I],Rim[J],N,Smoked);
                Face(Mid[I],Rim[J],Mid[J],N,Smoked);
            }
            if(I%2==0)
            {
                const V Kink=FMath::Lerp(Split[I],Split[J],.29);
                const V Elbow=FMath::Lerp(Mid[I],Mid[J],.13);
                const V Tip=FMath::Lerp(Mid[I],Rim[I],double(Stream.FRandRange(.48f,.98f)));
                Line(Origin,Kink,N,.32,White);Line(Kink,Elbow,N,.21,Ice);
                Line(Elbow,Tip,N,.15,Ice);
                Line(Elbow,FMath::Lerp(Mid[J],Rim[J],.27),N,.11,Fine);
                if(I%4==0)Line(Elbow,Mid[J],N,.11,Fine);
            }
            if(Stream.FRand()>.22f)Line(Split[I],Split[J],N,.15,Ice);
            if(Stream.FRand()>.49f)Line(Mid[I],Mid[J],N,.095,Fine);
            if(I%3==0)
                Face(Origin+N*.19,FMath::Lerp(Origin,Split[I],.25)+N*.19,
                     FMath::Lerp(Origin,Split[J],.36)+N*.19,N,White);
        }
    }
};

int32 Broken(const ACRVehicle& Car)
{
    if(Car.Health<=0.f)return 255;
    int32 Mask=0;
    for(const auto& D:Car.Dents)
    {
        const double Load=D.Push.Size();
        if(Load<(Car.Kind==K::Armored?8.3:10.4))continue;
        int Best=INDEX_NONE,J=0;
        double Distance=FMath::Square(79.);
        for(const auto& Pane:Panes)if(Pane.Kind==Car.Kind)
        {
            const double Gap=V::DistSquared(Pane.Centre,D.Point);
            if(Gap<Distance&&-(D.Push|Pane.Axis)>Load*.34){Distance=Gap;Best=J;}
            ++J;
        }
        if(Best>=0)Mask|=1<<Best;
    }
    return Mask;
}

void Apply(AActor& Owner,UStaticMeshComponent* Shell,K Kind,int32 Mask,bool Burnt)
{
    auto* Trim=Owner.FindComponentByTag<UProceduralMeshComponent>(GlassTag);
    if(!Mask||!Shell||!Shell->GetStaticMesh())
    {
        if(Trim)Trim->SetVisibility(false);
        return;
    }
    const auto& Data=Shell->GetCustomPrimitiveData().Data;
    // Rebuild only on a changed contact, donor or phase transition.
    const uint32 Hash=Data.IsEmpty()?0:FCrc::MemCrc32(Data.GetData(),Data.Num()*sizeof(float));
    const float Stamp[]={float(Hash&65535),float(Hash>>16),float(Mask),float(uint8(Kind))};
    if(Trim&&Trim->GetAttachParent()==Shell&&Trim->GetCustomPrimitiveData().Data.Num()>=4&&
        FMemory::Memcmp(Trim->GetCustomPrimitiveData().Data.GetData(),Stamp,sizeof(Stamp))==0)
    {
        Trim->SetVisibility(true);
        return;
    }
    FGlass Batch;
    int J=0;
    for(const auto& Pane:Panes)if(Pane.Kind==Kind)
    {
        if(Mask&(1<<J))Batch.Pane(Pane,Data,8191+int32(Kind)*67+J*101,Burnt);
        ++J;
    }
    if(!Batch.ProcVertexBuffer.Num())return;
    if(!Trim)
    {
        Trim=NewObject<UProceduralMeshComponent>(&Owner,NAME_None,RF_Transient);
        Owner.AddInstanceComponent(Trim);
        Trim->ComponentTags.Add(GlassTag);
        Trim->SetupAttachment(Shell);
        Trim->SetMobility(EComponentMobility::Movable);
        Trim->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Trim->BodyInstance.bAutoWeld=false;
        Trim->SetGenerateOverlapEvents(false);
        Trim->SetCanEverAffectNavigation(false);
        Trim->SetReceivesDecals(false);
        Trim->SetCastShadow(false);
        Trim->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_Surface.M_Surface")));
        Trim->RegisterComponent();
    }
    else if(Trim->GetAttachParent()!=Shell)
        Trim->AttachToComponent(Shell,FAttachmentTransformRules::SnapToTargetIncludingScale);
    Batch.bEnableCollision=false;
    Trim->SetProcMeshSection(0,Batch);
    Trim->SetCustomPrimitiveDataFloatArray(0,MakeConstArrayView(Stamp));
    Trim->SetVisibility(true);
}
}

void Refresh(ACRVehicle& Car)
{
    if(Car.GetNetMode()==NM_DedicatedServer)return;
    const bool Active=Car.HasMechanicalModel()&&!Car.bBombShattered&&!Car.IsPhasing();
    auto* Shell=Car.FleetPanels.IsValidIndex(7)?Car.FleetPanels[7].Get():nullptr;
    if(Active&&(!Shell||!Shell->GetVisibleFlag()||!Shell->GetStaticMesh()))Shell=Car.MechanicalParts[0].Get();
    Apply(Car,Shell,Car.Kind,Active?Broken(Car):0,false);
}

void Wreck(UStaticMeshComponent& Shell,K Kind)
{
    Apply(*Shell.GetOwner(),&Shell,Kind,255,true);
}

#if !UE_BUILD_SHIPPING
void Inspect(ACRVehicle& Car,ACameraActor& Camera)
{
    const FPane* Front=nullptr;
    for(const auto& Pane:Panes)if(Pane.Kind==Car.Kind){Front=&Pane;break;}
    if(!Front)return;
    static double Next=0.;
    static int32 Step=0;
    const double Now=Car.GetWorld()->GetTimeSeconds();
    if(Step>=4)
    {
        if(!FScreenshotRequest::IsScreenshotRequested()&&Now>=Next)FPlatformMisc::RequestExit(false);
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("CRImpactPaintQA"))){
        static int32 Applied=-1;
        if(Applied!=Step){
            Applied=Step;
            if(Step==1){
                auto& Mark=Car.Dents.AddDefaulted_GetRef();Mark.Point=Front->Centre;Mark.Push=Front->Axis*-14.;
                Car.RefreshFleetPanels(true);Car.RefreshDents();
            }
            if(Step==2){
                Car.DetachedModules|=CRBonnetResponse::CutDetached;Car.RefreshFleetPanels(true);Car.RefreshDents();
            }
            if(Step==3)Car.RepairAtGarage();
            CRFoundryLamps::Race(Car);
        }
        if(Now>=Next&&Next>0.){
            auto* Lamps=Car.FindComponentByTag<UProceduralMeshComponent>(TEXT("CR_TesakHinge"));
            const bool Raised=Lamps&&Lamps->IsVisible();
            auto* Body=Car.MechanicalParts[0].Get();
            auto* Core=Car.FleetPanels[7].Get();
            const auto* Paint=Cast<UMaterialInstanceDynamic>(Body->GetMaterial(0));
            const bool Panels=Core&&Core->GetVisibleFlag();
            float Skin=-1;
            if(Paint)Paint->GetScalarParameterValue(FMaterialParameterInfo(TEXT("Skin")),Skin);
            const bool Success=(Step==0||Step==3||Panels)&&Paint&&Skin==2.f&&
                (!Panels||Core->GetMaterial(0)==Paint)&&Raised==(Step!=2);
            UE_LOG(LogTemp,Display,TEXT("CR_PAINT_TEST stage=%d skin=%.1f panels=%d lamps=%d pass=%d"),Step,Skin,int(Panels),int(Raised),int(Success));
        }
    }
    else if(Step>=1)Apply(Car,Car.FleetPanels[7]->GetVisibleFlag()?Car.FleetPanels[7].Get():Car.MechanicalParts[0].Get(),Car.Kind,255,false);
    const auto Frame=Car.MechanicalParts[0]->GetComponentTransform();
    const V Target=Frame.TransformPosition({Front->Centre.X-54.,0.,Front->Centre.Z});
    const V Offset=Step==2?V(53,-284,42):Step==3?V(-365,-93,83):V(393,-74,74);
    const V Eye=Target+Frame.TransformVector(Offset);
    Camera.SetActorLocationAndRotation(Eye,(Target-Eye).Rotation());
    Camera.GetCameraComponent()->SetFieldOfView(Step==2?48.f:42.f);
    if(Next<=0)Next=Now+1.6;
    if(Now<Next||FScreenshotRequest::IsScreenshotRequested())return;
    static const TCHAR* Views[]={TEXT("Intact"),TEXT("Front"),TEXT("Side"),TEXT("Rear")};
    const FString Name=FString::Printf(TEXT("Cabin-%02d-%s.png"),int32(Car.Kind),Views[Step]);
    FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Screenshots")/Name,false,false);
    ++Step;Next=Now+.87;
}
#endif

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRGlazingTest,"CrashEscape.Damage.Cabin",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRGlazingTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
    State->StartTime=-3;State->EndTime=1000;
    W->BeginPlay();State->HandleBeginPlay();
    FActorSpawnParameters S;S.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    int32 Checked=0,Count=0,MaxTriangles=0;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        const FString Id=FString::Printf(TEXT("Glazing %d "),int32(Model.Kind));
        auto* Car=W->SpawnActor<ACRVehicle>(FVector(90,60,3500+100*Checked),FRotator(0,39,0),S);
        Car->Configure(Model.Kind);
        auto Glass=[&](){return Car->FindComponentByTag<UProceduralMeshComponent>(GlassTag);};
        TestNull(Id+TEXT("intact vehicle draws no damage layer"),Glass());
        auto* Body=Car->MechanicalParts[0].Get();
        auto* Base=Body->GetMaterial(0);
        const FPane* Front=nullptr;
        int Sides=0;
        for(const auto& Pane:Panes)if(Pane.Kind==Model.Kind)
        {
            if(!Front)Front=&Pane;
            Sides|=1<<Pane.Side;
            ++Count;
        }
        if(!TestTrue(Id+TEXT("front and both sides"),Front&&(Sides&13)==13)){Car->Destroy();continue;}
        if(Model.Kind!=K::Klin&&Model.Kind!=K::Rocket&&Model.Kind!=K::Virazh)
            TestTrue(Id+TEXT("authored rear window"),(Sides&2)!=0);
        FCRDent& Mark=Car->Dents.AddDefaulted_GetRef();
        Mark.Point=Front->Centre;Mark.Push=Front->Axis*-4.;
        Car->RefreshDents();
        TestNull(Id+TEXT("minor chips retain original glass"),Glass());
        Mark.Push=Front->Axis*-14.;Car->RefreshDents();
        if(!TestTrue(Id+TEXT("strike cracks the nearest pane"),Broken(*Car)==1&&Glass()&&Glass()->IsVisible()))
        {Car->Destroy();continue;}
        TestTrue(Id+TEXT("base paint remains opaque and unchanged"),Body->GetMaterial(0)==Base&&
            Base&&Base->GetBlendMode()==BLEND_Opaque);
        Car->RepairAtGarage();
        TestTrue(Id+TEXT("repair clears fractures"),!Glass()->IsVisible());
        Car->Health=0;CRVehicleUnderbody::RefreshCritical(*Car);
        auto* Sec=Glass()->GetProcMeshSection(0);
        TestTrue(Id+TEXT("failure cracks the full glazing"),Glass()->IsVisible()&&Sec&&
            Glass()->GetCustomPrimitiveData().Data[2]==255.f);
        Car->bBombShattered=true;Car->RefreshBombWreck();
        TestFalse(Id+TEXT("donor layer disappears with shattered body"),Glass()->IsVisible());
        auto* Shard=W->SpawnActor<ACRBombShard>(Car->GetActorLocation(),FRotator::ZeroRotator,S);
        Shard->Asset=Body->GetStaticMesh();Shard->bCharredHull=true;Shard->RefreshShard();
        auto* Dark=Shard->FindComponentByTag<UProceduralMeshComponent>(GlassTag);
        if(TestTrue(Id+TEXT("opaque wreck glass follows the charred hull"),Dark&&Dark->IsVisible()&&
            Dark->GetAttachParent()==Shard->Mesh&&Dark->GetMaterial(0)&&Dark->GetMaterial(0)->GetBlendMode()==BLEND_Opaque&&
            Dark->GetCollisionEnabled()==ECollisionEnabled::NoCollision&&Dark->GetProcMeshSection(0)))
        {
            const auto* Data=Dark->GetProcMeshSection(0);
            MaxTriangles=FMath::Max(MaxTriangles,Data->ProcIndexBuffer.Num()/3);
            for(const auto& Pane:Panes)if(Pane.Kind==Model.Kind)
            {
                const V Test=FMath::Lerp(Pane.Centre,Pane.Middle[2],.22)+V(.05,.01,.03);
                bool Solid=false;
                for(int I=0;I<Data->ProcIndexBuffer.Num();I+=3)
                {
                    V Hit,N;
                    if(FMath::SegmentTriangleIntersection(Test-Pane.Axis*5.,Test+Pane.Axis*5.,
                        Data->ProcVertexBuffer[Data->ProcIndexBuffer[I]].Position,
                        Data->ProcVertexBuffer[Data->ProcIndexBuffer[I+1]].Position,
                        Data->ProcVertexBuffer[Data->ProcIndexBuffer[I+2]].Position,Hit,N))
                    {Solid=true;break;}
                }
                TestTrue(Id+TEXT("no opening through a burnt pane"),Solid);
            }
            ++Checked;
        }
        Shard->Destroy();Car->Destroy();
    }
    AddInfo(FString::Printf(TEXT("CR_GLAZING checked=%d panes=%d max_triangles=%d"),Checked,Count,MaxTriangles));
    TestEqual(TEXT("All body variants"),Checked,19);
    TestTrue(TEXT("Wreck glass triangle budget"),MaxTriangles<1700);
    W->bIsTearingDown=true;W->EndPlay(EEndPlayReason::Quit);
    GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
}

