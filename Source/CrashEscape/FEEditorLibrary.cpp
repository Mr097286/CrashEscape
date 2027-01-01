#include "FEEditorLibrary.h"
#include "CRBowl.h"
#include "CRCharacters.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavigationSystem.h"
#include "NavigationData.h"
#include "Animation/BlendSpace1D.h"
#include "UObject/UnrealType.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "UObject/Package.h"
#if WITH_EDITOR
#include "ActorFactories/ActorFactory.h"
#include "Builders/CubeBuilder.h"
#endif

bool UFEEditorLibrary::PrepareNavigation(UObject* WorldContext)
{
#if WITH_EDITOR
    UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull);
    if (!World || World->IsGameWorld()) return false;
    ANavMeshBoundsVolume* Volume = nullptr;
    for (TActorIterator<ANavMeshBoundsVolume> It(World); It; ++It) { Volume = *It; break; }
    if (!Volume) Volume = World->SpawnActor<ANavMeshBoundsVolume>(FVector(0,0,150), FRotator::ZeroRotator);
    if (!Volume) return false;
    auto* Builder = NewObject<UCubeBuilder>(Volume);
    Builder->X = 2*(ACRBowl::HalfLength+ACRBowl::OuterApron+700);
    Builder->Y = 2*(ACRBowl::HalfWidth+ACRBowl::OuterApron+700);
    Builder->Z = 2200;
    UActorFactory::CreateBrushForVolumeActor(Volume, Builder);
    Volume->SetActorScale3D(FVector::OneVector);
    Volume->SetActorLabel(TEXT("Arena_NavigationBounds"));
    Volume->SetActorLocation(FVector(0,0,600));
    Volume->ReregisterAllComponents();
    if (auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
    {
        Nav->OnNavigationBoundsUpdated(Volume);
        Nav->RemoveNavigationBuildLock(ENavigationBuildLock::AsyncLoadLock);
        Nav->Build();
        for(TActorIterator<ANavigationData> It(World);It;++It)It->EnsureBuildCompletion();
    }
    UE_LOG(LogTemp, Display, TEXT("FE_NAV_BOUNDS %s"), *Volume->GetComponentsBoundingBox(true).GetSize().ToString());
    return Volume->GetComponentsBoundingBox(true).GetSize().X > 12000;
#else
    return false;
#endif
}

bool UFEEditorLibrary::BuildCharacterLocomotion(UAnimSequence* Walk,UAnimSequence* Run,UAnimSequence* Sprint)
{
    return BuildLocomotionForCharacter(Walk,Run,Sprint,LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/Characters/ClayRunner/SK_ClayRunner.SK_ClayRunner")),TEXT("/Game/Characters/ClayRunner"));
}
bool UFEEditorLibrary::BuildLocomotionForCharacter(UAnimSequence* Walk,UAnimSequence* Run,UAnimSequence* Sprint,USkeletalMesh* Mesh,const FString& Folder)
{
#if WITH_EDITOR
    if(!Walk||!Run||!Sprint||!Mesh||Walk->GetSkeleton()!=Run->GetSkeleton()||Sprint->GetSkeleton()!=Run->GetSkeleton())return false;
    UPackage* IdlePackage=CreatePackage(*(Folder+TEXT("/A_Idle")));
    auto* Idle=DuplicateObject<UAnimSequence>(Walk,IdlePackage,TEXT("A_Idle"));Idle->SetFlags(RF_Public|RF_Standalone);
    TArray<FName> Names;Walk->GetDataModel()->GetBoneTrackNames(Names);
    TArray<FTransform> ReferenceComponents;
    if(Mesh)for(int32 I=0;I<Mesh->GetRefSkeleton().GetNum();++I)
    {
        FTransform T=Mesh->GetRefSkeleton().GetRefBonePose()[I];const int32 Parent=Mesh->GetRefSkeleton().GetParentIndex(I);
        if(Parent>=0)T=T*ReferenceComponents[Parent];ReferenceComponents.Add(T);
    }
    auto& Controller=Idle->GetController();Controller.OpenBracket(FText::FromString(TEXT("Create idle pose")),false);
    Controller.SetNumberOfFrames(1,false);
    for(FName Name:Names)
    {
        TArray<FTransform> Transforms;Walk->GetDataModel()->GetBoneTrackTransforms(Name,TArray<FFrameNumber>{FFrameNumber(0)},Transforms);
        // Keep relaxed arms, but use the model's neutral pelvis and leg chain, not a frozen step.
        const FString Bone=Name.ToString().ToLower();
        // Meshy's supplied run has bent, opposing arms. Derive a relaxed standing
        // pose from its own bind skeleton instead of freezing one running frame.
        // The FBX importer strips the Mixamo namespace in these delivered rigs.
        const bool MeshyRig=Mesh&&(Mesh->GetRefSkeleton().FindBoneIndex(TEXT("hips"))!=INDEX_NONE||Bone.StartsWith(TEXT("mixamorig")));
        const bool StandardRig=Mesh&&Mesh->GetRefSkeleton().FindBoneIndex(TEXT("upperarm_l"))!=INDEX_NONE;
        if((MeshyRig||StandardRig)&&Transforms.Num())
        {
            const int32 I=Mesh->GetRefSkeleton().FindBoneIndex(Name);
            if(I!=INDEX_NONE)
            {
                Transforms[0]=Mesh->GetRefSkeleton().GetRefBonePose()[I];
                if(Bone.EndsWith(TEXT("leftarm"))||Bone.EndsWith(TEXT("rightarm"))||Bone==TEXT("upperarm_l")||Bone==TEXT("upperarm_r"))
                {
                    const int32 Parent=Mesh->GetRefSkeleton().GetParentIndex(I);
                    int32 Child=INDEX_NONE;for(int32 J=I+1;J<ReferenceComponents.Num();++J)if(Mesh->GetRefSkeleton().GetParentIndex(J)==I){Child=J;break;}
                    if(Parent>=0&&Child!=INDEX_NONE)
                    {
                        const FVector Axis=(ReferenceComponents[Child].GetLocation()-ReferenceComponents[I].GetLocation()).GetSafeNormal();
                        const float Side=ReferenceComponents[I].GetLocation().X>=0?1.f:-1.f;
                        const FVector Outward=FVector(Axis.X,Axis.Y,0).GetSafeNormal();
                        const FVector Desired=StandardRig?Outward*.20f+FVector(0,0,-1):FVector(Side*.20f,0,-1);
                        const FQuat Adjust=FQuat::FindBetweenNormals(Axis,Desired.GetSafeNormal());
                        Transforms[0].SetRotation(ReferenceComponents[Parent].GetRotation().Inverse()*Adjust*ReferenceComponents[I].GetRotation());
                    }
                }
            }
        }
        if(Mesh&&(Bone==TEXT("pelvis")||Bone.EndsWith(TEXT("hips"))||Bone.Contains(TEXT("thigh"))||Bone.Contains(TEXT("calf"))||Bone.EndsWith(TEXT("upleg"))||Bone.EndsWith(TEXT("leg"))||Bone.Contains(TEXT("foot"))||Bone.Contains(TEXT("ball"))||Bone.Contains(TEXT("toe"))))
        {
            const int32 Index=Mesh->GetRefSkeleton().FindBoneIndex(Name);
            if(Index!=INDEX_NONE&&Transforms.Num())Transforms[0]=Mesh->GetRefSkeleton().GetRefBonePose()[Index];
        }
        if(Transforms.Num())Controller.SetBoneTrackKeys(Name,TArray<FVector3f>{FVector3f(Transforms[0].GetTranslation()),FVector3f(Transforms[0].GetTranslation())},TArray<FQuat4f>{FQuat4f(Transforms[0].GetRotation()),FQuat4f(Transforms[0].GetRotation())},TArray<FVector3f>{FVector3f(Transforms[0].GetScale3D()),FVector3f(Transforms[0].GetScale3D())},false);
    }
    Controller.CloseBracket(false);Idle->MarkPackageDirty();
    auto* Blend=NewObject<UBlendSpace1D>(CreatePackage(*(Folder+TEXT("/BS_Locomotion"))),TEXT("BS_Locomotion"),RF_Public|RF_Standalone);
    Blend->SetSkeleton(Run->GetSkeleton());
    auto* Property=FindFProperty<FStructProperty>(UBlendSpace::StaticClass(),TEXT("BlendParameters"));if(!Property)return false;
    auto* Parameter=Property->ContainerPtrToValuePtr<FBlendParameter>(Blend,0);
    Parameter->DisplayName=TEXT("Speed");Parameter->Min=0;Parameter->Max=520;Parameter->GridNum=8;
    Blend->InterpolationParam[0].InterpolationTime=.12f;Blend->TargetWeightInterpolationSpeedPerSec=8;
    Blend->AddSample(Idle,FVector(0,0,0));Blend->AddSample(Walk,FVector(150,0,0));Blend->AddSample(Run,FVector(360,0,0));Blend->AddSample(Sprint,FVector(520,0,0));
    Blend->ValidateSampleData();Blend->ResampleData();Blend->MarkPackageDirty();return Blend->GetNumberOfBlendSamples()==4;
#else
    return false;
#endif
}


bool UFEEditorLibrary::BuildMirageLocomotion(UAnimSequence* Idle,UAnimSequence* Walk,UAnimSequence* Run,USkeletalMesh* Mesh)
{
#if WITH_EDITOR
    if(!Mesh||!Idle||!Walk||!Run)return false;
    auto* Skeleton=Mesh->GetSkeleton();
    if(!Skeleton||Idle->GetSkeleton()!=Skeleton||Walk->GetSkeleton()!=Skeleton||Run->GetSkeleton()!=Skeleton)
        return false;

    const FString PackagePath=CRCharacters::GameplayAssetFolder(CRCharacters::MirageSelection)+TEXT("/BS_Locomotion");
    auto* Blend=LoadObject<UBlendSpace1D>(nullptr,*(PackagePath+TEXT(".BS_Locomotion")),nullptr,LOAD_NoWarn|LOAD_Quiet);
    if(Blend&&Blend->GetSkeleton()!=Skeleton)return false;
    if(!Blend)
    {
        Blend=NewObject<UBlendSpace1D>(CreatePackage(*PackagePath),TEXT("BS_Locomotion"),RF_Public|RF_Standalone);
        Blend->SetSkeleton(Skeleton);
    }

    const auto* Property=FindFProperty<FStructProperty>(UBlendSpace::StaticClass(),TEXT("BlendParameters"));
    if(!Property)return false;
    auto* Speed=Property->ContainerPtrToValuePtr<FBlendParameter>(Blend,0);
    Speed->DisplayName=TEXT("Speed");
    Speed->Min=0.f;
    Speed->Max=CRCharacters::MirageRunSpeed;
    Speed->GridNum=6;
    Blend->InterpolationParam[0].InterpolationTime=.12f;
    Blend->TargetWeightInterpolationSpeedPerSec=8.f;

    for(int32 Sample=Blend->GetNumberOfBlendSamples()-1;Sample>=0;--Sample)
        Blend->DeleteSample(Sample);
    if(Blend->AddSample(Idle,FVector::ZeroVector)==INDEX_NONE||
       Blend->AddSample(Walk,FVector(CRCharacters::MirageWalkSpeed,0,0))==INDEX_NONE||
       Blend->AddSample(Run,FVector(CRCharacters::MirageRunSpeed,0,0))==INDEX_NONE)
        return false;
    Blend->ValidateSampleData();
    Blend->ResampleData();
    Blend->MarkPackageDirty();
    return Blend->GetNumberOfBlendSamples()==3;
#else
    return false;
#endif
}

bool UFEEditorLibrary::TransferLocomotion(UAnimSequence* Source,USkeletalMesh* SourceMesh,UAnimSequence* Target,USkeletalMesh* TargetMesh)
{
#if WITH_EDITOR
    if(!Source||!SourceMesh||!Target||!TargetMesh||Source==Target||
       Source->GetSkeleton()!=SourceMesh->GetSkeleton()||Target->GetSkeleton()!=TargetMesh->GetSkeleton())return false;
    const auto& Src=SourceMesh->GetRefSkeleton();
    const auto& Dst=TargetMesh->GetRefSkeleton();
    const auto* Model=Source->GetDataModel();
    if(!Model||Model->GetNumberOfKeys()<3)return false;
    auto Key=[](FName Name)
    {
        FString Bone=Name.ToString().ToLower();
        Bone.RemoveFromStart(TEXT("mixamorig:"));
        Bone.RemoveFromStart(TEXT("mixamorig_"));
        const TPair<const TCHAR*,const TCHAR*> Equivalents[]={
            {TEXT("pelvis"),TEXT("hips")},{TEXT("spine_01"),TEXT("spine")},{TEXT("spine_02"),TEXT("spine1")},{TEXT("spine_03"),TEXT("spine2")},
            {TEXT("neck_01"),TEXT("neck")},{TEXT("clavicle_l"),TEXT("leftshoulder")},{TEXT("clavicle_r"),TEXT("rightshoulder")},
            {TEXT("upperarm_l"),TEXT("leftarm")},{TEXT("upperarm_r"),TEXT("rightarm")},{TEXT("lowerarm_l"),TEXT("leftforearm")},{TEXT("lowerarm_r"),TEXT("rightforearm")},
            {TEXT("hand_l"),TEXT("lefthand")},{TEXT("hand_r"),TEXT("righthand")},{TEXT("thigh_l"),TEXT("leftupleg")},{TEXT("thigh_r"),TEXT("rightupleg")},
            {TEXT("calf_l"),TEXT("leftleg")},{TEXT("calf_r"),TEXT("rightleg")},{TEXT("foot_l"),TEXT("leftfoot")},{TEXT("foot_r"),TEXT("rightfoot")},
            {TEXT("ball_l"),TEXT("lefttoebase")},{TEXT("ball_r"),TEXT("righttoebase")}};
        for(const auto& Pair:Equivalents)if(Bone==Pair.Key)return FName(Pair.Value);
        return FName(*Bone);
    };
    auto ComponentRest=[](const FReferenceSkeleton& Skeleton)
    {
        TArray<FTransform> Out;
        for(int32 I=0;I<Skeleton.GetNum();++I)
        {
            const auto& Local=Skeleton.GetRefBonePose()[I];
            const int32 Parent=Skeleton.GetParentIndex(I);
            Out.Add(Parent==INDEX_NONE?Local:Local*Out[Parent]);
        }
        return Out;
    };
    const auto SrcRest=ComponentRest(Src),DstRest=ComponentRest(Dst);
    TMap<FName,int32> SrcIndex,DstIndex;
    for(int I=0;I<Src.GetNum();++I)SrcIndex.Add(Key(Src.GetBoneName(I)),I);
    for(int I=0;I<Dst.GetNum();++I)DstIndex.Add(Key(Dst.GetBoneName(I)),I);
    const FName Required[]={TEXT("hips"),TEXT("leftupleg"),TEXT("rightupleg"),TEXT("leftleg"),TEXT("rightleg"),TEXT("leftfoot"),TEXT("rightfoot"),TEXT("leftarm"),TEXT("rightarm")};
    for(FName Bone:Required)if(!SrcIndex.Contains(Bone)||!DstIndex.Contains(Bone))return false;
    auto Across=[](const TMap<FName,int32>& Indices,const TArray<FTransform>& Rest){
        return (Rest[Indices.FindChecked(TEXT("rightarm"))].GetLocation()-Rest[Indices.FindChecked(TEXT("leftarm"))].GetLocation()).GetSafeNormal2D();
    };
    const FQuat Align=FQuat::FindBetweenNormals(Across(SrcIndex,SrcRest),Across(DstIndex,DstRest));
    const int32 SourceKeys=Model->GetNumberOfKeys();
    TArray<TArray<FTransform>> Tracks;
    Tracks.SetNum(Src.GetNum());
    for(int32 I=0;I<Src.GetNum();++I)
        if(Model->IsValidBoneTrackName(Src.GetBoneName(I)))Model->GetBoneTrackTransforms(Src.GetBoneName(I),Tracks[I]);
    const int32 SourceHips=SrcIndex.FindChecked(TEXT("hips")),TargetHips=DstIndex.FindChecked(TEXT("hips"));
    const double HeightRatio=FMath::Clamp(DstRest[TargetHips].GetLocation().Z/FMath::Max(1.,SrcRest[SourceHips].GetLocation().Z),.7,1.4);
    const auto* TargetData=Target->GetDataModel();
    if(!TargetData)return false;
    // Preserve the destination's compression rate and interpolate the source across the whole loop.
    const double Duration=(SourceKeys-1)*Model->GetFrameRate().AsInterval();
    const int32 Frames=FMath::Max(1,FMath::RoundToInt(Duration*TargetData->GetFrameRate().AsDecimal()));
    TArray<TArray<FVector3f>> Positions,Scales;
    TArray<TArray<FQuat4f>> Rotations;
    Positions.SetNum(Dst.GetNum());Scales.SetNum(Dst.GetNum());Rotations.SetNum(Dst.GetNum());
    TArray<FTransform> SrcPose,DstPose;
    SrcPose.SetNum(Src.GetNum());DstPose.SetNum(Dst.GetNum());
    for(int32 Frame=0;Frame<=Frames;++Frame)
    {
        const double SourceFrame=double(Frame)*(SourceKeys-1)/Frames;
        const int32 First=FMath::FloorToInt(SourceFrame);
        const int32 Next=FMath::Min(First+1,SourceKeys-1);
        const float Alpha=float(SourceFrame-First);
        for(int32 I=0;I<Src.GetNum();++I)
        {
            FTransform Local=Src.GetRefBonePose()[I];
            if(Tracks[I].IsValidIndex(Next))Local.Blend(Tracks[I][First],Tracks[I][Next],Alpha);
            else if(Tracks[I].Num()==1)Local=Tracks[I][0];
            const int Parent=Src.GetParentIndex(I);
            SrcPose[I]=Parent==INDEX_NONE?Local:Local*SrcPose[Parent];
        }
        for(int32 I=0;I<Dst.GetNum();++I)
        {
            const FName Bone=Key(Dst.GetBoneName(I));
            const int Parent=Dst.GetParentIndex(I);
            const FTransform ParentPose=Parent==INDEX_NONE?FTransform::Identity:DstPose[Parent];
            FTransform Local=Dst.GetRefBonePose()[I];
            if(const int32* J=SrcIndex.Find(Bone);J&&Bone!=TEXT("root"))
            {
                const FQuat Delta=SrcPose[*J].GetRotation()*SrcRest[*J].GetRotation().Inverse();
                const FQuat Rotation=Align*Delta*Align.Inverse()*DstRest[I].GetRotation();
                Local.SetRotation((ParentPose.GetRotation().Inverse()*Rotation).GetNormalized());
            }
            if(I==TargetHips)
            {
                const double Bob=FMath::Clamp((SrcPose[SourceHips].GetLocation().Z-SrcRest[SourceHips].GetLocation().Z)*HeightRatio,-14.,10.);
                Local.AddToTranslation(ParentPose.InverseTransformVector(FVector(0,0,Bob)));
            }
            DstPose[I]=Local*ParentPose;
            Positions[I].Add(FVector3f(Local.GetLocation()));Rotations[I].Add(FQuat4f(Local.GetRotation()));Scales[I].Add(FVector3f(Local.GetScale3D()));
        }
    }
    auto& Controller=Target->GetController();
    Controller.OpenBracket(FText::FromString(TEXT("Retarget locomotion")),false);
    Controller.SetNumberOfFrames(FFrameNumber(Frames),false);
    bool Valid=true;
    for(int I=0;I<Dst.GetNum();++I)
    {
        const FName Name=Dst.GetBoneName(I);
        if(!TargetData->IsValidBoneTrackName(Name))Controller.AddBoneCurve(Name,false);
        Valid&=Controller.SetBoneTrackKeys(Name,Positions[I],Rotations[I],Scales[I],false);
    }
    Controller.CloseBracket(false);
    if(Valid)Target->MarkPackageDirty();
    return Valid;
#else
    return false;
#endif
}
