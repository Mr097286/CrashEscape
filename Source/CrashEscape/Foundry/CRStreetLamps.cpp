#include "CRStreetLamps.h"
#include "ProceduralMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"

namespace
{
    const FVector CourseLampFoot(-144.4,46.45,-767.3);

    // In the same unscaled local frame as the Fab shaft. The base is
    // 98.6 cm across here and the shaft tapers from 33 to 23 cm.
    void FitLampHardware(AActor* Owner,const TArray<FTransform>& Instances,float Distance)
    {
        auto* Metal=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CourseSteel.M_CourseSteel"));
        if(!Metal)return;
        constexpr int ChunkSize=16;
        for(int First=0;First<Instances.Num();First+=ChunkSize)
        {
            FProcMeshSection Skin;
            Skin.bEnableCollision=false;
            for(int Index=First;Index<FMath::Min(First+ChunkSize,Instances.Num());++Index)
            {
                const FTransform& Pose=Instances[Index];
                const FVector Up=FVector::UpVector;
                auto Cone=[&](FVector A,FVector B,double Bottom,double Top,uint32 RGB,int N=10)
                {
                    const FVector Axis=(B-A).GetSafeNormal();
                    const FVector X=(FVector::RightVector^Axis).GetSafeNormal(),Y=Axis^X;
                    const FColor Ink=FLinearColor::FromSRGBColor(FColor(uint8(RGB>>16),uint8(RGB>>8),uint8(RGB))).ToFColor(false);
                    const double Slope=(Bottom-Top)/(B-A).Size();
                    const uint32 Start=Skin.ProcVertexBuffer.Num();
                    for(int I=0;I<N;++I)
                    {
                        const double T=2.*UE_DOUBLE_PI*I/N;
                        const FVector Radial=X*FMath::Cos(T)+Y*FMath::Sin(T);
                        const FVector Normal=Pose.TransformVectorNoScale((Radial+Axis*Slope).GetSafeNormal());
                        const auto Tangent=FProcMeshTangent(Pose.TransformVectorNoScale(Axis^Radial),false);
                        for(int J=0;J<2;++J)
                        {
                            auto& V=Skin.ProcVertexBuffer.AddDefaulted_GetRef();
                            V.Position=Pose.TransformPosition(CourseLampFoot+(J?B:A)+Radial*(J?Top:Bottom));
                            V.Normal=Normal;V.Tangent=Tangent;V.Color=Ink;
                            V.UV0=FVector2D(double(I)/N,double(J));
                            Skin.SectionLocalBox+=V.Position;
                        }
                        const uint32 U=Start+2*I,V=Start+2*((I+1)%N);
                        Skin.ProcIndexBuffer.Append({U,U+1,V+1,U,V+1,V});
                    }
                };
                constexpr uint32 Dark=0x304355,Zinc=0xb3c3cf,Gold=0xffac2a;
                auto Sleeve=[&](double A,double B,double R0,double R1,uint32 Dye){
                    Cone(Up*A,Up*B,R0,R1,Dye);
                };
                // Flared steel shoe, replaceable crash sleeve, and two
                // retroreflective bands clear of the top of the rail.
                Sleeve(26.,55.,43.,23.,Dark);
                Sleeve(55.,343.,23.,20.,0x485d72);
                Sleeve(343.,350.,20.,22.,Zinc);
                Sleeve(350.,381.,22.,22.,Gold);
                Sleeve(381.,399.,22.,21.,Dark);
                Sleeve(399.,415.,21.,21.,0xffebc3);
                Sleeve(415.,424.,21.,15.,Zinc);
                // Closed triangular knee brace transfers the overhang to
                // a collar. Both ends are buried inside the curved lamp.
                Sleeve(1191.,1197.,12.,16.,Zinc);
                Sleeve(1197.,1236.,16.,16.,Dark);
                Sleeve(1236.,1241.,16.,11.,Zinc);
                const FVector Joint(180.,0.,1398.);
                Cone(Up*1211.,Joint,8.5,6.1,0x637b8e,7);
                const FVector Along=FVector::ForwardVector;
                Cone(Joint-Along*24.,Joint-Along*19.,8.,15.,Zinc,8);
                Cone(Joint-Along*19.,Joint+Along*19.,15.,15.,Dark,8);
                Cone(Joint+Along*19.,Joint+Along*24.,15.,8.,Zinc,8);
            }
            auto* Detail=NewObject<UProceduralMeshComponent>(Owner,NAME_None,RF_Transient);
            Detail->SetupAttachment(Owner->GetRootComponent());
            Detail->SetMobility(Owner->GetRootComponent()->Mobility);
            Detail->SetCollisionProfileName(TEXT("NoCollision"));
            Detail->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Detail->SetGenerateOverlapEvents(false);
            Detail->SetCanEverAffectNavigation(false);
            Detail->SetReceivesDecals(false);
            Detail->SetCastShadow(false);
            Detail->SetCullDistance(FMath::Min(15000.f,Distance));
            Detail->SetMaterial(0,Metal);
            Detail->SetProcMeshSection(0,Skin);
            Detail->RegisterComponent();
        }
    }
}

FCRStreetLamps::FCRStreetLamps()
{
    if(!FApp::CanEverRender())return;
    const TCHAR* Package=TEXT("/Game/Fab/Street_Lamp/street_lamp/StaticMeshes/street_lamp");
    if(!FPackageName::DoesPackageExist(Package))return;
    Mesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Fab/Street_Lamp/street_lamp/StaticMeshes/street_lamp.street_lamp"));
    if(Mesh&&(!Mesh->GetMaterial(0)||!Mesh->GetMaterial(1)))Mesh=nullptr;
}

bool FCRStreetLamps::Place(FVector Base,FVector Inward,double LensHeight,FVector& Lens)
{
    if(!Mesh)return false;
    // Street Lamp by Krayton Gaming. The imported pivot is in midair.
    // Values measured at the foot of the shaft and material slot 1.
    const FVector Diffuser(209.65,46.3,614.05);
    const double Scale=LensHeight/(Diffuser.Z-CourseLampFoot.Z);
    const FQuat Orientation=Inward.GetSafeNormal2D().Rotation().Quaternion();
    const FVector Pivot=Base-Orientation.RotateVector(CourseLampFoot*Scale);
    const FTransform Pose(Orientation,Pivot,FVector(Scale));
    Instances.Add(Pose);
    Lens=Pose.TransformPosition(Diffuser);
    return true;
}

void FCRStreetLamps::Install(AActor* Owner,float CullDistance)
{
    if(Instances.IsEmpty())return;
    auto* Batch=NewObject<UInstancedStaticMeshComponent>(Owner,TEXT("CourseStreetLamps"),RF_Transient);
    Batch->SetMobility(EComponentMobility::Static);
    Batch->SetupAttachment(Owner->GetRootComponent());
    Batch->SetCollisionProfileName(TEXT("NoCollision"));
    Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Batch->SetGenerateOverlapEvents(false);
    Batch->SetCanEverAffectNavigation(false);
    Batch->SetReceivesDecals(false);
    Batch->SetCastShadow(true);
    Batch->SetStaticMesh(Mesh);
    // A single shared diffuser keeps the original texture and a warm core.
    // The existing course halos never require one dynamic light per pole.
    if(auto* Core=Batch->CreateDynamicMaterialInstance(1))
        Core->SetVectorParameterValue(TEXT("EmissiveFactor"),FLinearColor(3.2f,2.1f,1.08f));
    Batch->SetCullDistances(FMath::RoundToInt(CullDistance*.91f),FMath::RoundToInt(CullDistance));
    Batch->AddInstances(Instances,false,false,false);
    Batch->RegisterComponent();
    FitLampHardware(Owner,Instances,CullDistance);
    UE_LOG(LogTemp,Display,TEXT("Course Street Lamp: %d instances"),Instances.Num());
}
