#include "CRRunoverFX.h"
#include "CRGame.h"
#include "CRDrivingSurface.h"
#include "Components/DecalComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"

namespace
{
struct FStyle {uint8 Tile,Tracks;float Width,Length,Opacity;};
// The concept families include plain pools, fans, broken/curved smears and tread transfers.
const FStyle Styles[16]={
    {0,0,170,165,.92f},{1,0,155,300,.90f},{0,3,160,180,.92f},{3,0,165,210,.85f},
    {2,0,245,155,.92f},{6,0,155,310,.91f},{4,0,220,200,.92f},{5,0,155,320,.91f},
    {0,1,165,170,.91f},{0,3,185,175,.92f},{4,3,205,185,.90f},{13,2,170,240,.88f},
    {8,0,180,210,.92f},{9,0,145,260,.84f},{10,3,180,210,.76f},{11,0,205,190,.97f}
};
static_assert(UE_ARRAY_COUNT(Styles)==ACRRunoverFX::VariantCount);
}

int32 UCRRunoverFXSystem::NextVariant()
{
    if(Bag.IsEmpty())
    {
        for(int I=0;I<ACRRunoverFX::VariantCount;++I)Bag.Add(I);
        for(int I=Bag.Num()-1;I>0;--I)Bag.Swap(I,FMath::RandRange(0,I));
        if(Bag.Last()==LastVariant)Bag.Swap(0,Bag.Num()-1);
    }
    LastVariant=Bag.Pop();return LastVariant;
}
void UCRRunoverFXSystem::Register(ACRRunoverFX* Event)
{
    Events.RemoveAll([](const auto& E){return !E.IsValid()||E->IsActorBeingDestroyed();});
    while(Events.Num()>=MaxEvents){if(Events[0].IsValid())Events[0]->Destroy();Events.RemoveAt(0);}
    Events.Add(Event);
}
ACRRunoverFX::ACRRunoverFX()
{
    bReplicates=true;bAlwaysRelevant=true;SetReplicateMovement(false);SetNetUpdateFrequency(12);SetMinNetUpdateFrequency(2);
    PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.TickGroup=TG_PostPhysics;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("RunoverRoot")));
    BodyEcho=CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("CharacterEcho"));BodyEcho->SetupAttachment(RootComponent);
    BodyEcho->SetCollisionEnabled(ECollisionEnabled::NoCollision);BodyEcho->SetGenerateOverlapEvents(false);
    BodyEcho->SetCanEverAffectNavigation(false);BodyEcho->SetCastShadow(false);BodyEcho->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> M(TEXT("/Game/Prototype/Runover/M_RunoverDecal.M_RunoverDecal"));
    DecalMaterial=M.Object;
}
float ACRRunoverFX::Age() const
{
    const auto* S=GetWorld()->GetGameState();return FMath::Max(0.f,(S?S->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds())-StartedAt);
}
ACRRunoverFX* ACRRunoverFX::Spawn(UWorld* W,const FVector& Point,const FVector& Velocity,ACRVehicle* Car,ACRDriver* Person,int32 Override,bool Radial)
{
    if(!W||W->GetNetMode()==NM_Client||Point.ContainsNaN()||Velocity.ContainsNaN())return nullptr;
    auto* System=W->GetSubsystem<UCRRunoverFXSystem>();if(!System)return nullptr;
    const FTransform Frame(FRotator::ZeroRotator,Point);
    auto* E=W->SpawnActorDeferred<ACRRunoverFX>(StaticClass(),Frame,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if(!E)return nullptr;
    E->Variant=Override==INDEX_NONE?System->NextVariant():FMath::Clamp(Override,0,VariantCount-1);
    E->Seed=FMath::Rand();E->ImpactVelocity=Velocity;E->Victim=Person;E->bRadial=Radial;E->TrackCar=Radial?nullptr:Car;
    E->StartedAt=W->GetGameState()?W->GetGameState()->GetServerWorldTimeSeconds():W->GetTimeSeconds();
    E->TrackMode=Radial?0:Styles[E->Variant].Tracks;
    E->DragPoint=Point;E->VisualDragPoint=Point;E->DragDirection=Velocity.GetSafeNormal2D();
    if(Car){E->PreviousCarPosition=E->PreviousDragCar=Car->GetActorLocation();E->DragOffset=Car->GetActorTransform().InverseTransformPosition(Point);}
    E->LastDragStamp=Point;
    FHitResult Ground;
    if(E->GroundAt(Point,30,350,Ground))
    {
        E->DragPoint=Ground.ImpactPoint;E->LastDragStamp=Ground.ImpactPoint;E->DragNormal=Ground.ImpactNormal;
        FRandomStream R(E->Seed);const auto& Style=Styles[E->Variant];
        FVector Dir=Velocity.GetSafeNormal2D();if(Dir.IsNearlyZero())Dir=FVector::ForwardVector;
        E->DragDirection=Dir;
        Dir=Dir.RotateAngleAxis(R.FRandRange(-12,12),Ground.ImpactNormal);
        const float Scale=R.FRandRange(.90f,1.12f);
        E->AppendStamp(Ground,Dir,Radial?FVector2D(205,205)*Scale:FVector2D(Style.Width,Style.Length)*Scale,Radial?11:Style.Tile,Style.Opacity);
        if(Radial)
        {
            // Separate round splashes, never tread prints or a directional runover stripe.
            const FVector N=Ground.ImpactNormal,T=FVector::VectorPlaneProject(Dir,N).GetSafeNormal(),B=FVector::CrossProduct(N,T);
            for(int I=0;I<12;++I)
            {
                const float A=(I+R.FRandRange(-.28f,.28f))*2*PI/12;
                const FVector Out=T*FMath::Cos(A)+B*FMath::Sin(A);
                const FVector P=Ground.ImpactPoint+Out*R.FRandRange(85,165);FHitResult H;
                if(E->GroundAt(P,65,95,H)&&FMath::Abs(FVector::DotProduct(H.ImpactPoint-Ground.ImpactPoint,N))<60)
                {
                    // Do not project a blood patch through a wall to the next surface.
                    if(W->LineTraceTestByObjectType(Ground.ImpactPoint+N*35,H.ImpactPoint+H.ImpactNormal*35,FCollisionObjectQueryParams(ECC_WorldStatic)))continue;
                    const float Size=R.FRandRange(22,48);E->AppendStamp(H,Out,FVector2D(Size,Size),7,R.FRandRange(.65f,.88f));
                }
            }
        }
    }
    E->FinishSpawning(Frame);System->Register(E);return E;
}
void ACRRunoverFX::BeginPlay()
{
    Super::BeginPlay();Rebuild();StartEcho();
    if(HasAuthority())SampleTyres();
}
bool ACRRunoverFX::GroundAt(const FVector& Point,float Above,float Below,FHitResult& H) const
{
    FCollisionQueryParams Q(SCENE_QUERY_STAT(RunoverGround),false,this);Q.bReturnPhysicalMaterial=true;
    if(TrackCar.IsValid())Q.AddIgnoredActor(TrackCar.Get());if(Victim)Q.AddIgnoredActor(Victim);
    // Static terrain only: a car, loose tyre or character cannot carry a floating stain.
    return GetWorld()->LineTraceSingleByObjectType(H,Point+FVector(0,0,Above),Point-FVector(0,0,Below),FCollisionObjectQueryParams(ECC_WorldStatic),Q)
        &&H.ImpactNormal.Z>.45f;
}
bool ACRRunoverFX::AppendStamp(const FHitResult& H,const FVector& Direction,FVector2D Size,int32 Tile,float Opacity)
{
    if(Stamps.Num()>=MaxStamps||H.ImpactPoint.ContainsNaN()||H.ImpactNormal.ContainsNaN())return false;
    const auto Surface=CRSurface::At(H);const bool Absorb=Surface==CRSurface::Dirt||Surface==CRSurface::Grass||Surface==CRSurface::Mud;
    FCRRunoverStamp S;S.Position=H.ImpactPoint+H.ImpactNormal*.6f;S.Normal=H.ImpactNormal;
    FVector Tangent=FVector::VectorPlaneProject(Direction,H.ImpactNormal).GetSafeNormal();
    if(Tangent.IsNearlyZero())Tangent=FVector::VectorPlaneProject(FVector::ForwardVector,H.ImpactNormal).GetSafeNormal();
    S.Direction=Tangent;S.Size=Size;S.Tile=FMath::Clamp(Tile,0,15);S.Opacity=Opacity*(Absorb?.88f:1.f);
    S.Tint=Variant==3||Variant==13?FLinearColor(.55f,.46f,.53f):Absorb?FLinearColor(.90f,.75f,.66f):FLinearColor(1.f,.84f,.87f);
    // A centre normal alone clips large stamps across a crest or change of grade.
    // Fit only to the receiving ground component, so a nearby prop or an upper
    // bridge deck cannot expand the projection. Small tyre prints keep their shallow volume.
    if(FMath::Max(Size.X,Size.Y)>80)
    {
        const FVector Across=FVector::CrossProduct(H.ImpactNormal,Tangent);
        for(int X=-2;X<=2;++X)for(int Y=-2;Y<=2;++Y)
        {
            const FVector P=H.ImpactPoint+Across*(X*.25f*Size.X)+Tangent*(Y*.25f*Size.Y);
            FHitResult Ground;
            if(GroundAt(P,130,130,Ground)&&Ground.GetComponent()==H.GetComponent())
            {
                const float Offset=FMath::Abs(FVector::DotProduct(Ground.ImpactPoint-FVector(S.Position),H.ImpactNormal));
                S.ProjectionDepth=FMath::Clamp(FMath::Max(S.ProjectionDepth,Offset+6.f),16.f,96.f);
            }
        }
    }
    Stamps.Add(S);Rebuild();ForceNetUpdate();return true;
}
void ACRRunoverFX::Rebuild()
{
    if(!HasActorBegunPlay()||GetNetMode()==NM_DedicatedServer||!DecalMaterial)return;
    while(Decals.Num()<Stamps.Num())
    {
        const auto& S=Stamps[Decals.Num()];
        auto* D=NewObject<UDecalComponent>(this);D->SetupAttachment(RootComponent);D->SetMobility(EComponentMobility::Movable);
        D->DecalSize=FVector(FMath::Clamp(S.ProjectionDepth,16.f,96.f),S.Size.X*.5,S.Size.Y*.5);D->SetFadeScreenSize(.001f);D->SetSortOrder(3);
        auto* M=UMaterialInstanceDynamic::Create(DecalMaterial,D);M->SetScalarParameterValue(TEXT("Tile"),S.Tile);
        M->SetScalarParameterValue(TEXT("Opacity"),S.Opacity);M->SetVectorParameterValue(TEXT("Tint"),S.Tint);D->SetDecalMaterial(M);
        D->SetWorldLocationAndRotation(S.Position,FRotationMatrix::MakeFromXZ(-FVector(S.Normal),FVector(S.Direction)).ToQuat());
        D->RegisterComponent();Decals.Add(D);
    }
}
void ACRRunoverFX::SampleDrag()
{
    auto* C=TrackCar.Get();
    if(!HasAuthority()||!Victim||bRadial||bDragStopped||Age()>=BodyDuration)return;
    auto Stop=[&](int Reason){bDragStopped=true;if(FParse::Param(FCommandLine::Get(),TEXT("CRPedestrianQA")))UE_LOG(LogTemp,Display,TEXT("CR_DRAG_STOP reason=%d age=%.3f distance=%.2f stamps=%d car=%s drag=%s up=%.2f"),Reason,Age(),DragDistance,Stamps.Num(),C?*C->GetActorLocation().ToString():TEXT("none"),*FVector(DragPoint).ToString(),C?C->GetActorUpVector().Z:0);};
    if(!C||C->IsPhasing()||C->GetActorUpVector().Z<.5f||DragDistance>=420){Stop(1);return;}
    const FVector CarPoint=C->GetActorLocation();
    const float Step=FVector::Dist(CarPoint,PreviousDragCar);PreviousDragCar=CarPoint;
    // A jump/teleport must never draw a stripe across empty space or another deck.
    if(Step>175){Stop(2);return;}
    const FVector Target=C->GetActorTransform().TransformPosition(DragOffset);
    FHitResult Ground;
    // Suspension pitch changes the bumper height, but must not lift the ground probe.
    FVector Probe=Target;Probe.Z=DragPoint.Z;
    if(!GroundAt(Probe,75,100,Ground)||Target.Z-Ground.ImpactPoint.Z>110||FMath::Abs(Ground.ImpactPoint.Z-DragPoint.Z)>Step*.8f+18)
    {Stop(3);return;}
    const FVector Travel=Ground.ImpactPoint-FVector(DragPoint);
    const float Distance=Travel.Size2D();if(Distance<.15f)return;
    DragDistance+=Distance;DragPoint=Ground.ImpactPoint;DragNormal=Ground.ImpactNormal;DragDirection=Travel.GetSafeNormal2D();
    const FVector Trail=Ground.ImpactPoint-LastDragStamp;const float Length=Trail.Size2D();
    if(Length>=30&&Stamps.Num()<MaxStamps)
    {
        const int Steps=FMath::Clamp(FMath::CeilToInt(Length/32.f),1,5);
        for(int I=0;I<Steps;++I)
        {
            const FVector Mid=LastDragStamp+Trail*((I+.5f)/Steps);FHitResult H;
            if(GroundAt(Mid,40,55,H))AppendStamp(H,Trail.GetSafeNormal(),FVector2D(72,Length/Steps+60),1,.86f);
        }
        LastDragStamp=Ground.ImpactPoint;
    }
    ForceNetUpdate();
}
void ACRRunoverFX::SampleTyres()
{
    auto* C=TrackCar.Get();if(!HasAuthority()||!C||!TrackMode||Stamps.IsEmpty()||Stamps.Num()>=MaxStamps||Age()>3.5f||TrackDistance>520)return;
    if(Victim&&Age()<BodyDuration&&Stamps.Num()>=MaxStamps-14)return; // Reserve room for the moving body trail.
    const FVector P=C->GetActorLocation();const float Moved=FVector::Dist(P,PreviousCarPosition);
    const float Travel=FVector::Dist2D(P,PreviousCarPosition);PreviousCarPosition=P;
    if(Moved>300||C->IsPhasing()||C->GetActorUpVector().Z<.5f){TrackCar.Reset();return;}
    // Vertical suspension movement and brief hops do not spend tyre-transfer distance.
    TrackDistance+=Travel;if(C->Kind==ECRVehicleKind::Hover)return;
    const FVector Forward=C->GetActorForwardVector();const bool Reverse=FVector::DotProduct(C->GetVelocity(),Forward)<0;
    const FVector Direction=(Reverse?-Forward:Forward).GetSafeNormal2D();
    float Trailing=Reverse?-FLT_MAX:FLT_MAX;
    for(int I=0;I<C->WheelCount();++I){const float X=C->PhysicsContact(I).X;Trailing=Reverse?FMath::Max(Trailing,X):FMath::Min(Trailing,X);}
    for(int I=0;I<C->WheelCount();++I)
    {
        const FVector Local=C->PhysicsContact(I);
        if(FMath::Abs(Local.X-Trailing)>8)continue;
        const bool Missing=C->HasJumpKartModel()?(C->DetachedModules&(1u<<(I+2)))!=0:C->IsMechanicalWheelMissing(I);
        if(Missing||(TrackMode==1&&Local.Y>5)||(TrackMode==2&&Local.Y< -5))continue;
        FVector Foot=C->GetActorTransform().TransformPosition(Local);FHitResult H;
        if(!GroundAt(Foot,60,38,H)){WheelWasGrounded[I]=false;continue;}
        if(!WheelWasGrounded[I]){PreviousWheel[I]=H.ImpactPoint;WheelWasGrounded[I]=true;continue;}
        const float Distance=FVector::Dist2D(H.ImpactPoint,PreviousWheel[I]);
        if(Distance<28)continue;
        // Gaps caused by takeoff, teleport or packet-sized movement never become a connecting stripe.
        if(Distance>175){PreviousWheel[I]=H.ImpactPoint;continue;}
        const int N=FMath::Clamp(FMath::CeilToInt(Distance/36.f),1,4);
        for(int Step=1;Step<=N;++Step)
        {
            const FVector At=FMath::Lerp(PreviousWheel[I],H.ImpactPoint,float(Step)/N);FHitResult Ground;
            if(!GroundAt(At,25,38,Ground))continue;
            if(!EmittedWheel[I]&&Stamps.Num())
            {
                const FVector FromStain=At-FVector(Stamps[0].Position);
                const FVector Along=FVector(ImpactVelocity).GetSafeNormal2D(),Side(-Along.Y,Along.X,0);
                if(FMath::Abs(FVector::DotProduct(FromStain,Along))>Stamps[0].Size.Y*.5f+35||FMath::Abs(FVector::DotProduct(FromStain,Side))>Stamps[0].Size.X*.5f+60)continue;
            }
            if(EmittedWheel[I]&&FVector::DistSquared2D(At,LastStampPosition[I])<FMath::Square(26.f))continue;
            // The atlas tread footprint runs across its tile: rotate the stamp ninety degrees.
            const FVector Across=FVector::CrossProduct(Ground.ImpactNormal,Direction).GetSafeNormal();
            if(AppendStamp(Ground,Across,FVector2D(43,29),14+(Seed&1),.80f*FMath::Clamp(1.f-TrackDistance/620.f,.12f,1.f)))
            {LastStampPosition[I]=At;EmittedWheel[I]=true;}
        }
        PreviousWheel[I]=H.ImpactPoint;
    }
}
void ACRRunoverFX::StartEcho()
{
    if(bEchoStarted||bEchoFinished||!Victim||GetNetMode()==NM_DedicatedServer)return;
    if(Age()>=BodyDuration){bEchoFinished=true;return;}
    auto* Source=Victim->GetMesh();if(!Source||!Source->GetSkeletalMeshAsset())return;
    BodyEcho->SetSkinnedAssetAndUpdate(Source->GetSkeletalMeshAsset());BodyEcho->SetWorldTransform(Source->GetComponentTransform());
    BodyEcho->CopyPoseFromSkeletalComponent(Source);EchoInitial=Source->GetComponentTransform();EchoHeading=Victim->GetActorRotation().Yaw;VisualDragPoint=DragPoint;
    // Imported animation bounds contain empty space. Fit the pose's bones instead
    // of its conservative render box, without a blocking GPU readback on impact.
    for(int I=0;I<BodyEcho->GetNumBones();++I)
    {
        const FName Bone=BodyEcho->GetBoneName(I);const FString Name=Bone.ToString().ToLower();
        if(Name.Contains(TEXT("root"))||Name.Contains(TEXT("armature")))continue;
        const FVector P=BodyEcho->GetBoneTransformByName(Bone,EBoneSpaces::ComponentSpace).GetLocation();
        if(P.IsNearlyZero())continue;
        const float R=Name.Contains(TEXT("head"))?18.f:Name.Contains(TEXT("spine"))||Name.Contains(TEXT("pelvis"))?11.f:5.f;
        EchoSupportPoints.Add(FVector4(P,R));
    }
    for(int I=0;I<Source->GetNumMaterials();++I)
    {
        auto* Original=Source->GetMaterial(I);if(!Original)continue;
        FString Name=TEXT("M_Fade")+Original->GetMaterial()->GetPathName().Replace(TEXT("/"),TEXT("_")).Replace(TEXT("."),TEXT("_"));
        // Only a subset of drivers ships a fade variant. Avoid a failing
        // synchronous load during a collision when the original is needed.
        const FString Package=TEXT("/Game/Prototype/Runover/Fades/")+Name;
        const FString Path=Package+TEXT(".")+Name;
        auto* Fade=FindObject<UMaterialInterface>(nullptr,*Path);
        if(!Fade&&FPackageName::DoesPackageExist(Package))Fade=LoadObject<UMaterialInterface>(nullptr,*Path);
        if(Fade)
        {
            auto* Dynamic=UMaterialInstanceDynamic::Create(Fade,this);Dynamic->CopyMaterialUniformParameters(Original);
            Dynamic->SetScalarParameterValue(TEXT("RunoverFade"),1);BodyEcho->SetMaterial(I,Dynamic);BodyMaterials.Add(Dynamic);
        }
        else BodyEcho->SetMaterial(I,Original);
    }
    BodyEcho->SetVisibility(true);bEchoStarted=true;
}
bool ACRRunoverFX::EchoVisible() const{return BodyEcho&&BodyEcho->IsVisible();}
void ACRRunoverFX::Tick(float Delta)
{
    Super::Tick(Delta);const float T=Age();
    if(HasAuthority()){SampleDrag();SampleTyres();}
    if(GetNetMode()!=NM_DedicatedServer&&!bEchoFinished)
    {
        StartEcho();
        if(bEchoStarted&&T<BodyDuration)
        {
            VisualDragPoint=HasAuthority()?FVector(DragPoint):FMath::VInterpTo(VisualDragPoint,FVector(DragPoint),Delta,24.f);
            const FVector Normal=FVector(DragNormal).GetSafeNormal(UE_SMALL_NUMBER,FVector::UpVector);
            FVector Dir=FVector::VectorPlaneProject(FVector(DragDirection),Normal).GetSafeNormal();
            if(Dir.IsNearlyZero())
            {
                FVector Tangent;
                Normal.FindBestAxisVectors(Dir,Tangent);
            }
            const float Fall=FMath::SmoothStep(0.f,bRadial?.10f:.14f,T);
            const FQuat Roll(FVector::CrossProduct(Normal,Dir).GetSafeNormal(),1.50f*Fall);
            const FQuat GroundAlign=FQuat::FindBetweenNormals(FVector::UpVector,Normal);
            const FQuat Heading=FRotator(0,Dir.Rotation().Yaw-EchoHeading,0).Quaternion();
            FTransform Pose=EchoInitial;Pose.SetRotation((Roll*GroundAlign*Heading*EchoInitial.GetRotation()).GetNormalized());Pose.SetLocation(FVector::ZeroVector);
            // Fit the copied pose onto the ground, without a launch impulse or an upward arc.
            const auto Bounds=BodyEcho->CalcBounds(Pose);
            float Low=FVector::DotProduct(Bounds.Origin,Normal)-FVector::DotProduct(Bounds.BoxExtent,Normal.GetAbs());
            if(EchoSupportPoints.Num()>5)
            {
                Low=FLT_MAX;
                for(const FVector4& P:EchoSupportPoints)Low=FMath::Min(Low,float(FVector::DotProduct(Pose.TransformPosition(FVector(P)),Normal)-P.W));
            }
            Pose.SetLocation(VisualDragPoint-FVector::VectorPlaneProject(Bounds.Origin,Normal)+Normal*(2.f-Low));BodyEcho->SetWorldTransform(Pose);
            const float Fade=1-FMath::SmoothStep(.38f,BodyDuration,T);for(auto& M:BodyMaterials)M->SetScalarParameterValue(TEXT("RunoverFade"),Fade);
        }
        else if(T>=BodyDuration){BodyEcho->SetVisibility(false);BodyEcho->SetComponentTickEnabled(false);bEchoFinished=true;}
    }
    if(T>BodyDuration)SetActorTickInterval(.06f);
    if(T>3.6f){TrackCar.Reset();SetActorTickEnabled(false);if(HasAuthority())SetNetDormancy(DORM_DormantAll);}
}
void ACRRunoverFX::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ACRRunoverFX,Variant);DOREPLIFETIME(ACRRunoverFX,Seed);DOREPLIFETIME(ACRRunoverFX,bRadial);DOREPLIFETIME(ACRRunoverFX,StartedAt);
    DOREPLIFETIME(ACRRunoverFX,ImpactVelocity);DOREPLIFETIME(ACRRunoverFX,Victim);DOREPLIFETIME(ACRRunoverFX,Stamps);
    DOREPLIFETIME(ACRRunoverFX,DragPoint);DOREPLIFETIME(ACRRunoverFX,DragNormal);DOREPLIFETIME(ACRRunoverFX,DragDirection);
}
