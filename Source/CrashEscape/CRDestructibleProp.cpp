#include "CRDestructibleProp.h"
#include "CRDerbyTraces.h"
#include "CRPhysicsAudio.h"
#include "CRGame.h"
#include "CRBombShard.h"
#include "CRPanelDebris.h"
#include "CRBowl.h"
#include "CRConceptBowl.h"
#include "CRPolishFX.h"
#include "CRChaosAbilities.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
ACRDestructibleProp::ACRDestructibleProp()
{
    bReplicates=true;bAlwaysRelevant=true;NetUpdateFrequency=3;
    Mesh=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DestructibleMesh"));SetRootComponent(Mesh);
    Mesh->SetMobility(EComponentMobility::Movable);Mesh->SetCollisionProfileName(TEXT("BlockAll"));Mesh->SetCanEverAffectNavigation(true);
    WoodContact=CreateDefaultSubobject<UBoxComponent>(TEXT("WoodContact"));WoodContact->SetupAttachment(Mesh);
    WoodContact->SetCollisionEnabled(ECollisionEnabled::NoCollision);WoodContact->SetCollisionObjectType(ECC_WorldStatic);
    WoodContact->SetCollisionResponseToAllChannels(ECR_Block);WoodContact->SetCollisionResponseToChannel(ECC_GameTraceChannel2,ECR_Ignore);
    WoodContact->SetGenerateOverlapEvents(false);WoodContact->SetCanEverAffectNavigation(false);
    Stump=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BrokenTreeStump"));Stump->SetupAttachment(Mesh);Stump->SetCollisionEnabled(ECollisionEnabled::NoCollision);Stump->SetCanEverAffectNavigation(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));Stump->SetStaticMesh(Cylinder.Object);Stump->SetVisibility(false);
    RubberTyres=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("ArenaRubberTyres"));RubberTyres->SetupAttachment(Mesh);RubberTyres->SetCollisionProfileName(TEXT("BlockAll"));RubberTyres->SetGenerateOverlapEvents(false);RubberTyres->SetCanEverAffectNavigation(false);
}
void ACRDestructibleProp::OnConstruction(const FTransform& T){Super::OnConstruction(T);Rebuild();}
void ACRDestructibleProp::BeginPlay()
{
    Super::BeginPlay();
    if(HasAuthority()&&Kind!=ECRPropKind::Concrete&&Kind!=ECRPropKind::Rock)
    {
        Mesh->SetNotifyRigidBodyCollision(true);
        if(bArenaRubberFence)RubberTyres->SetNotifyRigidBodyCollision(true);
    }
    Rebuild();
}

void ACRDestructibleProp::NotifyHit(UPrimitiveComponent* MyComp,AActor* Other,UPrimitiveComponent* OtherComp,bool bSelfMoved,
    FVector HitLocation,FVector HitNormal,FVector NormalImpulse,const FHitResult& Hit)
{
    Super::NotifyHit(MyComp,Other,OtherComp,bSelfMoved,HitLocation,HitNormal,NormalImpulse,Hit);
    if(!HasAuthority()||DamageStage>=3||Kind==ECRPropKind::Concrete||Kind==ECRPropKind::Rock||
        !IsValid(Other)||!IsValid(OtherComp)||Hit.bStartPenetrating||!Hit.bBlockingHit||
        NormalImpulse.IsNearlyZero()||NormalImpulse.ContainsNaN()||HitNormal.ContainsNaN())return;

    // Cars resolve their own contacts. Let only substantial independent rigid
    // bodies transmit an impact, never trim, wheels or decorative chips.
    const auto* Slab=Cast<ACRPanelDebris>(Other);
    const auto* Wreck=Cast<ACRBombShard>(Other);
    const bool Tree=Other->IsA<AStaticMeshActor>()&&Other->ActorHasTag(TEXT("CR_PropDebris"));
    if(!(Slab&&Slab->bStructural)&&!(Wreck&&Wreck->bCharredHull)&&!Tree)return;
    const auto* Round=GetWorld()->GetGameState<ACRGameState>();
    if(!Round||Round->IsStarting())return;
    // A fallen crown is welded to its trunk. Use their shared mass even
    // when Chaos returns the welded child as the shape at the contact.
    auto* Body=Cast<UPrimitiveComponent>(Other->GetRootComponent());
    if(!Body||!Body->IsSimulatingPhysics())return;
    const float Mass=Body->GetMass();
    if(!FMath::IsFinite(Mass)||Mass<120.f)return;
    const FVector Normal=HitNormal.GetSafeNormal();
    const double J=FMath::Abs(FVector::DotProduct(NormalImpulse,Normal));
    // J²/(2m) is the transferred normal energy estimate for a fixed target.
    // Express it as the equivalent closing speed of our 1100 kg reference car.
    // Support impulses and tangential sliding must not demolish props.
    if(J<Mass*200.)return;
    const float EquivalentSpeed=float(J/FMath::Sqrt(Mass*1100.));
    ResolveImpact(EquivalentSpeed,HitLocation,Other,false,Normal);
}
void ACRDestructibleProp::Rebuild()
{
    WoodContact->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    if(bArenaRubberFence&&Kind==ECRPropKind::Fence){RebuildRubberFence();return;}
    RubberTyres->ClearInstances();RubberTyres->SetVisibility(false);RubberTyres->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    const bool Broken=DamageStage>=3;Mesh->SetVisibility(!Broken);Mesh->SetCollisionEnabled(Broken?ECollisionEnabled::NoCollision:ECollisionEnabled::QueryAndPhysics);
    Stump->SetVisibility(Broken&&Kind==ECRPropKind::Tree);
    if(Kind==ECRPropKind::Tree&&IntactMesh)
    {
        const float Radius=FMath::Clamp(float(IntactMesh->GetBounds().BoxExtent.X*.15),25.f,65.f);
        Stump->SetRelativeLocation(FVector(0,0,22));Stump->SetRelativeScale3D(FVector(Radius/50,Radius/50,.44));
        if(Broken&&(!Stump->GetMaterial(0)||!Stump->GetMaterial(0)->IsA<UMaterialInstanceDynamic>()))
        {auto* M=UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype")),this);M->SetVectorParameterValue(TEXT("Color"),FLinearColor(.24f,.11f,.025f));Stump->SetMaterial(0,M);}
    }
    if(Kind==ECRPropKind::OilBarrel)
        for(const auto& Child:Mesh->GetAttachChildren())
            if(Child&&Child.Get()!=RubberTyres.Get()&&Child->IsA<UInstancedStaticMeshComponent>())Child->SetVisibility(!Broken);
    if(Broken)return;
    const TCHAR* Path=Kind==ECRPropKind::Fence?TEXT("/Game/Environment/Toy/Meshes/SM_P03_Fence.SM_P03_Fence"):Kind==ECRPropKind::Tyres?TEXT("/Game/Environment/Toy/Meshes/SM_P04_TyreBarrier.SM_P04_TyreBarrier"):TEXT("/Game/Environment/Barrier/SM_BarrierIntact.SM_BarrierIntact");
    if(!IntactMesh)IntactMesh=LoadObject<UStaticMesh>(nullptr,Path);
    // The low fence rail and oak trunk must participate in vehicle queries
    // even before streamed render geometry has created its Chaos bodies.
    const bool Rail=Kind==ECRPropKind::Fence&&IntactMesh&&IntactMesh->GetFName()==TEXT("SM_P03_Fence");
    const bool Oak=Kind==ECRPropKind::Tree&&IntactMesh&&IntactMesh->GetFName()==TEXT("SM_T01_Oak");
    if(Rail||Oak)
    {
        WoodContact->SetRelativeLocation(Rail?FVector(0,35,80):FVector(0,0,76));
        WoodContact->SetBoxExtent(Rail?FVector(175,15,27):FVector(33,33,74));
        WoodContact->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    }
    UStaticMesh* Display=IntactMesh;
    if(Kind==ECRPropKind::Concrete&&DamageStage){const TCHAR* Name=DamageStage==1?TEXT("Chipped"):TEXT("Breached");Display=LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/Environment/Barrier/SM_Barrier%s.SM_Barrier%s"),Name,Name));}
    Mesh->SetStaticMesh(Display);Mesh->SetCollisionObjectType(ECC_WorldStatic);Mesh->SetCollisionResponseToAllChannels(ECR_Block);
    if(Kind!=ECRPropKind::Concrete&&Kind!=ECRPropKind::Rock)Mesh->SetCollisionResponseToChannel(ECC_GameTraceChannel2,ECR_Ignore);
}
bool ACRDestructibleProp::ReceiveImpact(float Closing,const FVector& Point,AActor* Source)
{
    return ResolveImpact(Closing,Point,Source,false);
}
bool ACRDestructibleProp::ResolveImpact(float Closing,const FVector& Point,AActor* Source,bool bBlast,FVector ContactDirection)
{
    const auto* S=GetWorld()->GetGameState<ACRGameState>();const float Now=GetWorld()->GetTimeSeconds();
    const float Threshold=bArenaRubberFence?620.f:Kind==ECRPropKind::Rock?1400.f:Kind==ECRPropKind::Tree?550.f:Kind==ECRPropKind::Concrete?850.f:Kind==ECRPropKind::Fence?300.f:650.f;
    if(!FMath::IsFinite(Closing)||Closing<=0||Point.ContainsNaN())return false;
    const auto* Car=bBlast?nullptr:Cast<ACRVehicle>(Source);
    const float Severity=Closing*(Car?FMath::Sqrt(FMath::Clamp(Car->Collision->GetMass()/1100.f,.35f,2.2f)):1.f);
    if(!HasAuthority()||!Source||DamageStage>=3||Now<NextImpact||!S||S->bLobby||S->bOver||S->bWaitingForHost||Severity<Threshold)return false;
    NextImpact=Now+.8f;
    DamageStage=Kind!=ECRPropKind::Concrete||Severity>=2250?3:FMath::Min(3,int(DamageStage)+(Severity>1800?2:1));
    if(Kind==ECRPropKind::Tree&&Car&&Car->Driver)
        for(const FName& Tag:Tags)if(Tag.ToString().StartsWith(TEXT("CR_TreeID_")))if(auto* Mode=GetWorld()->GetAuthGameMode<ACRGameMode>())Mode->TriggerTreeAmbush(FCString::Atoi(*Tag.ToString().RightChop(10)),GetActorLocation(),Car->Driver);
    // Blast origin belongs to the explosion, not the driver's current position
    // or heading. Keep the visual contact on the struck prop, even at range.
    const FTransform Pose=Mesh->GetComponentTransform();
    const FVector Contact=IntactMesh?Pose.TransformPosition(IntactMesh->GetBoundingBox().GetClosestPointTo(Pose.InverseTransformPosition(Point))):Point;
    FVector Direction=bBlast?Mesh->Bounds.Origin-Point:!ContactDirection.IsNearlyZero()?ContactDirection:
        Car?Car->PreContactVelocity():Source->GetVelocity();
    Direction=Direction.GetSafeNormal2D();
    if(Direction.IsNearlyZero())Direction=(Mesh->Bounds.Origin-Point).GetSafeNormal2D();
    if(Direction.IsNearlyZero())Direction=GetActorForwardVector().GetSafeNormal2D();
    const FVector Incoming=Direction*FMath::Min(Closing,2400.f);
    if(Kind==ECRPropKind::OilBarrel)
    {
        const FVector Side=FVector::CrossProduct(FVector::UpVector,Direction);
        for(int i=0;i<3;++i)
        {
            FVector P=GetActorLocation()+Direction*(i*130-45)+Side*(i==1?-85:85);FHitResult H;
            FCollisionQueryParams Q(SCENE_QUERY_STAT(BarrelSpill),false,this);Q.AddIgnoredActor(Source);
            if(GetWorld()->LineTraceSingleByObjectType(H,P+FVector(0,0,250),P-FVector(0,0,400),FCollisionObjectQueryParams(ECC_WorldStatic),Q))
            {
                auto* Oil=GetWorld()->SpawnActorDeferred<ACRRoadTrap>(ACRRoadTrap::StaticClass(),FTransform(H.ImpactNormal.Rotation(),H.ImpactPoint+H.ImpactNormal*3),this,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
                if(Oil){Oil->Kind=ECRPickupKind::Oil;Oil->BornAt=S->GetServerWorldTimeSeconds();Oil->FinishSpawning(FTransform(FRotator::ZeroRotator,H.ImpactPoint+H.ImpactNormal*3));}
            }
        }
    }
    // Emit while the intact component still retains its original bounds.
    if(bArenaRubberFence&&DamageStage>=3)ReleaseRubberFence(Incoming);
    BreakCue(Contact,DamageStage,Incoming);Rebuild();ForceNetUpdate();return DamageStage>=3;
}
void ACRDestructibleProp::Blast(UWorld* W,const FVector& Point,float Radius,float Power,AActor* Source)
{
    if(!W||!Source||!Source->HasAuthority()||Point.ContainsNaN()||!FMath::IsFinite(Radius)||Radius<=0||!FMath::IsFinite(Power)||Power<=0)return;
    TArray<ACRDestructibleProp*> Hits;
    for(TActorIterator<ACRDestructibleProp> It(W);It;++It)if(It->DamageStage<3&&It->Mesh->Bounds.GetBox().ComputeSquaredDistanceToPoint(Point)<FMath::Square(Radius))
    {
        FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(DestructibleBlast),false,*It);Q.AddIgnoredActor(Source);
        if(!W->LineTraceSingleByObjectType(H,Point,It->Mesh->Bounds.Origin,FCollisionObjectQueryParams(ECC_WorldStatic),Q))Hits.Add(*It);
    }
    // Resolve visibility first: one blast cannot tunnel through several layers of cover.
    for(auto* P:Hits)P->ResolveImpact(FMath::Clamp(Power*40,900.f,2600.f),Point,Source,true);
    for(TActorIterator<ACRBowl> It(W);It;++It)
    {
        const FVector Local=It->GetActorTransform().InverseTransformPosition(Point);
        const bool Concept=CRConceptBowl::IsActive(W);
        const FVector WallFoot=Concept?CRConceptBowl::Point(CRConceptBowl::Angle(Local),1.f)
            :ACRBowl::PointOnPerimeter(FMath::Atan2(Local.Y,Local.X));
        const float MarkZ=Concept?FMath::Clamp(float(Local.Z-WallFoot.Z),0.f,CRConceptBowl::WallHeight):65.f;
        const FVector Wall=It->GetActorTransform().TransformPosition(WallFoot+FVector(0,0,MarkZ));
        if(FVector::DistSquared(Wall,Point)<FMath::Square(Radius))It->HitBarrier(Wall,FMath::Clamp(Power*40,900.f,2600.f),Source);
    }
}
void ACRDestructibleProp::BreakCue_Implementation(FVector_NetQuantize Point,uint8 Stage,FVector_NetQuantize Incoming)
{
    const bool Visible=GetNetMode()!=NM_DedicatedServer&&ACRPolishFX::NearView(GetWorld(),Point,6500);
    const bool FellTree=HasAuthority()&&Kind==ECRPropKind::Tree&&IntactMesh&&Stage==3;
    if(!Visible&&!FellTree)return;
    if(Visible)
    {
        const float Strength=FMath::Clamp(float(Incoming.Size2D()/2100.),.25f,1.f);
        const bool Timber=Kind==ECRPropKind::Tree||Kind==ECRPropKind::Fence;
        const bool Tyres=bArenaRubberFence||Kind==ECRPropKind::Tyres;
        const auto* Cue=Tyres?TEXT("Rubber"):Timber?TEXT("WoodBreak"):Kind==ECRPropKind::OilBarrel?TEXT("Canister"):TEXT("StoneBreak");
        UCRPhysicsAudio::Cue(GetWorld(),Point,Cue,.3f+Strength*.5f+Stage*.07f);
        ACRPropFragments::Emit(*this,Point,Incoming,Stage);
    }
    if(!FellTree)return;
    int32 Count=0;for(TActorIterator<AStaticMeshActor> It(GetWorld());It;++It)Count+=It->ActorHasTag(TEXT("CR_PropDebris"));
    if(Count<16)
    {
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Tree=GetWorld()->SpawnActor<AStaticMeshActor>(GetActorLocation()+FVector(0,0,12),GetActorRotation(),P);
        if(Tree)
        {
            Tree->SetReplicates(true);Tree->SetReplicateMovement(true);Tree->Tags.Add(TEXT("CR_PropDebris"));auto* C=Tree->GetStaticMeshComponent();C->SetMobility(EComponentMobility::Movable);C->SetIsReplicated(true);C->SetStaticMesh(IntactMesh);Tree->SetActorScale3D(GetActorScale3D());
            for(int32 M=0;M<Mesh->GetNumMaterials();++M)C->SetMaterial(M,Mesh->GetMaterial(M));
            C->SetCanEverAffectNavigation(false);C->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);C->SetCollisionObjectType(ECC_PhysicsBody);C->SetCollisionResponseToAllChannels(ECR_Ignore);C->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
            C->SetCollisionResponseToChannel(ECC_PhysicsBody,ECR_Block);C->SetCollisionResponseToChannel(ECC_Vehicle,ECR_Block);
            C->SetCollisionResponseToChannel(ECC_Pawn,ECR_Block);C->BodyInstance.bUseCCD=true;
            C->SetSimulatePhysics(true);C->SetMassOverrideInKg(NAME_None,205,true);C->SetLinearDamping(.35f);C->SetAngularDamping(.8f);
            // The standing-tree hull mostly covers its trunk/base. A welded
            // crown gives the fallen tree both realistic mass distribution and
            // support against the ground, without changing driving collision.
            const auto Bounds=IntactMesh->GetBounds();
            const float RootMassHeight=C->GetComponentTransform().InverseTransformPosition(C->GetCenterOfMass()).Z;
            C->SetCenterOfMass(FVector(0,0,FMath::Max(0.f,float(Bounds.Origin.Z-Bounds.BoxExtent.Z*.25)-RootMassHeight)));
            // Wide palm fronds must not create a sphere reaching below the roots.
            const float CrownRadius=FMath::Max(20.f,FMath::Min(float(FMath::Max(Bounds.BoxExtent.X,Bounds.BoxExtent.Y))*.72f,float(Bounds.BoxExtent.Z)*.65f));
            auto* Crown=NewObject<USphereComponent>(Tree,TEXT("FallenTreeCrown"));Crown->SetupAttachment(C);
            Crown->SetSphereRadius(CrownRadius);Crown->SetRelativeLocation(FVector(Bounds.Origin.X,Bounds.Origin.Y,Bounds.Origin.Z+Bounds.BoxExtent.Z-CrownRadius));
            Crown->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);Crown->SetCollisionObjectType(ECC_PhysicsBody);
            Crown->SetCollisionResponseToAllChannels(ECR_Ignore);Crown->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
            Crown->SetCanEverAffectNavigation(false);Crown->SetGenerateOverlapEvents(false);
            // Welded shapes retain their own mass override; keep the total at
            // 260 kg instead of letting a foliage sphere outweigh the trunk.
            Crown->BodyInstance.SetMassOverride(55,true);Crown->RegisterComponent();Crown->WeldTo(C,NAME_None,true);
            FVector Fall=Incoming.GetSafeNormal2D();if(Fall.IsNearlyZero())Fall=(GetActorLocation()-Point).GetSafeNormal2D();if(Fall.IsNearlyZero())Fall=GetActorForwardVector();
            C->SetPhysicsLinearVelocity(Fall*180+FVector(0,0,45));C->SetPhysicsAngularVelocityInDegrees(FVector::CrossProduct(FVector::UpVector,Fall)*110);Tree->SetLifeSpan(8);
        }
    }
}

ACRPropFragments::ACRPropFragments()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.bStartWithTickEnabled=false;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("FragmentRoot")));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Chip(TEXT("/Game/Environment/Barrier/SM_BarrierFragment.SM_BarrierFragment"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Beam(TEXT("/Game/Environment/ArenaRubber04/SM_ArenaRubberRail.SM_ArenaRubberRail"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Tyre(TEXT("/Game/Environment/ArenaRubber04/SM_ArenaRubberTyre.SM_ArenaRubberTyre"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Timber(TEXT("/Game/Environment/ArenaRubber04/M_Wood.M_Wood"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Orange(TEXT("/Game/Environment/Toy/Materials/M_Toy_orange.M_Toy_orange"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Bark(TEXT("/Game/Environment/Toy/Materials/M_Toy_darkwood.M_Toy_darkwood"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> ConcretePaint(TEXT("/Game/Prototype/M_BreakableBarrier.M_BreakableBarrier"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Paint(TEXT("/Game/Prototype/M_Prototype.M_Prototype"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> WallPaint(TEXT("/Game/Environment/ConceptBowl/MI_ConceptWall.MI_ConceptWall"));
    Pieces.Reserve(Budget);
    for(int32 I=0;I<LayerCount;++I)
    {
        auto* C=CreateDefaultSubobject<UInstancedStaticMeshComponent>(*FString::Printf(TEXT("FractureLayer%d"),I));
        FragmentLayers.Add(C);
        C->SetupAttachment(RootComponent);
        C->SetMobility(EComponentMobility::Movable);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetCanEverAffectNavigation(false);
        C->SetGenerateOverlapEvents(false);
        C->SetStaticMesh(I==Stone||I==Wall||I==ConcreteFace?Chip.Object:I==Board||I==Post?Beam.Object:
            I==Rubber?Tyre.Object:I==Oil?Sphere.Object:Cube.Object);
        // The imported fracture prism uses its core slot for the cut faces.
        if(I==Wall||I==ConcreteFace)
            for(int32 Slot=0;Slot<C->GetNumMaterials();++Slot)
                C->SetMaterial(Slot,I==Wall?WallPaint.Object:ConcretePaint.Object);
        if(I==Board)C->SetMaterial(0,Orange.Object);
        if(I==Post)C->SetMaterial(0,Bark.Object);
        if(I==Wood)C->SetMaterial(0,Timber.Object);
        if(I==Oil||I==Drum)C->SetMaterial(0,Paint.Object);
        Transforms[I].Reserve(Budget);
    }
}

ACRPropFragments* ACRPropFragments::FindOrSpawn(UWorld* World)
{
    if(!World||World->GetNetMode()==NM_DedicatedServer)return nullptr;
    for(TActorIterator<ACRPropFragments> It(World);It;++It)return *It;
    return World->SpawnActor<ACRPropFragments>();
}

void ACRPropFragments::EmitWall(UWorld* World,const FVector& Point,const FVector& Outward,uint8 Stage)
{
    if(Stage==0||Stage>3||Point.ContainsNaN()||Outward.ContainsNaN())return;
    if(auto* FX=FindOrSpawn(World))
        FX->Spray(CRConceptBowl::IsActive(World)?Wall:Stone,Point,Outward.GetSafeNormal2D()*(700+550*Stage),Stage,nullptr);
}

void ACRPropFragments::Emit(const ACRDestructibleProp& Prop,const FVector& Point,const FVector& Incoming,uint8 Stage)
{
    const bool Timber=Prop.Kind==ECRPropKind::Tree||Prop.Kind==ECRPropKind::Fence;
    const ELayer Material=Timber?Wood:Prop.Kind==ECRPropKind::OilBarrel?Oil:Prop.Kind==ECRPropKind::Tyres?Rubber:Stone;
    if(auto* FX=FindOrSpawn(Prop.GetWorld()))FX->Spray(Material,Point,Incoming,Stage,&Prop);
}

void ACRPropFragments::Spray(ELayer Material,const FVector& Point,const FVector& Incoming,uint8 Stage,const ACRDestructibleProp* Prop)
{
    const bool Frame=Prop&&Prop->bArenaRubberFence;
    const float Power=FMath::Clamp(float(Incoming.Size2D()/2400.),.15f,1.f);
    const FVector Forward=Incoming.GetSafeNormal2D(UE_SMALL_NUMBER,Prop?Prop->GetActorForwardVector().GetSafeNormal2D():FVector::ForwardVector);
    const FVector Side=FVector::CrossProduct(FVector::UpVector,Forward);
    FRandomStream R(GetTypeHash(FIntVector(FMath::RoundToInt(Point.X),FMath::RoundToInt(Point.Y),Stage)));
    if(Material==Oil)
    {
        if(!Cast<UMaterialInstanceDynamic>(FragmentLayers[Oil]->GetMaterial(0)))
        {
            if(auto* M=FragmentLayers[Oil]->CreateDynamicMaterialInstance(0))M->SetVectorParameterValue(TEXT("Color"),FLinearColor(.017f,.012f,.026f));
            if(auto* M=FragmentLayers[Drum]->CreateDynamicMaterialInstance(0))M->SetVectorParameterValue(TEXT("Color"),FLinearColor(.65f,.32f,.028f));
        }
        ACRPolishFX::Contact(GetWorld(),Point,Forward,Incoming,Power,0,2);
    }
    else if(Prop)for(int32 I=0;I<2+Stage;++I)
        ACRPolishFX::Trail(GetWorld(),Point+Side*R.FRandRange(-24,24),Forward*(60+105*Power)+R.VRand()*72,
            ACRPolishFX::Dust,Material==Stone?.32f+.4f*Power:.18f+.21f*Power);

    // The full-size rubber fence already releases individual physical tyres.
    // A chipped barrier sheds small flakes first, then larger broken sections.
    const bool Rail=Prop&&!Frame&&Prop->Kind==ECRPropKind::Fence;
    const bool Span=Stage==3&&Prop&&(Rail||Prop->Kind==ECRPropKind::Concrete)&&Prop->Mesh->GetStaticMesh();
    if(Stage==3&&(Span||!Prop))
    {
        // Spawn the big pieces at the original board/slab centres before
        // kicking them apart. Their scale is in cm, independent of the
        // source pivot, the fracture mesh's native units or the road bank.
        const FQuat Basis=Prop?Prop->Mesh->GetComponentQuat():Side.Rotation().Quaternion();
        const FVector Along=Basis.GetAxisX();
        const FVector Across=FVector::DotProduct(Along,Side)<0?-Side:Side;
        const double Strength=.38+.62*Power;
        auto Throw=[&](ELayer Layer,const FVector& Centre,const FVector& Half,const FQuat& Orientation,
            double End,double Lift,double Push)
        {
            const UStaticMesh* Shape=FragmentLayers[Layer]->GetStaticMesh();
            if(!Shape||Half.GetMin()<=0)return;
            // In a pile-up, displace settled rubble or old splinters first.
            if(Pieces.Num()>=Budget)
            {
                int32 Oldest=0;
                auto Priority=[](const FPiece& P){return P.Age/P.Life+(P.Bounces==2?2.f:P.bSection?0.f:1.f);};
                for(int32 I=1;I<Pieces.Num();++I)
                    if(Priority(Pieces[I])>Priority(Pieces[Oldest]))Oldest=I;
                Pieces.RemoveAtSwap(Oldest,EAllowShrinking::No);
            }
            auto& P=Pieces.AddDefaulted_GetRef();
            P.Layer=Layer;P.bSection=true;P.Centre=Centre;
            P.Scale=Half/Shape->GetBounds().BoxExtent.ComponentMax(FVector(.1));
            P.Rotation=Orientation;
            P.Axis=(Forward*End+FVector::UpVector*R.FRandRange(-.8f,.8f)+R.VRand()*.55).GetSafeNormal();
            P.Spin=(Rail?R.FRandRange(4.5f,7.f):R.FRandRange(3.f,5.5f))*Strength;
            P.Velocity=Strength*(Forward*Push+Across*End*R.FRandRange(250,475)+FVector::UpVector*Lift);
            P.Life=R.FRandRange(3.55f,4.65f);
        };
        if(Rail)
        {
            // SM_P03_Fence: three 350 cm rails on the front of two dark posts.
            const FTransform Pose=Prop->Mesh->GetComponentTransform();
            const FVector Size=Pose.GetScale3D().GetAbs();
            const double BreakX=FMath::Clamp(Pose.InverseTransformPosition(Point).X,-86.,86.);
            for(int32 Row=0;Row<3;++Row)
            {
                const double Cut=BreakX+R.FRandRange(-23,23);
                for(double End:{-1.,1.})
                {
                    const double X=(Cut+175*End)*.5;
                    Throw(Board,Pose.TransformPosition(FVector(X,35,80+Row*79)),
                        FVector(FMath::Abs(X-Cut)*.97,15,27)*Size,Basis,End,
                        R.FRandRange(425,540)+Row*48,R.FRandRange(690,1000)-Row*90);
                }
            }
            const FQuat Upright=FRotationMatrix::MakeFromXZ(Basis.GetAxisZ(),Along).ToQuat();
            for(double End:{-1.,1.})
                Throw(Post,Pose.TransformPosition(FVector(182*End,0,165)),
                    FVector(133*Size.Z,29*Size.Y,26.5*Size.X),Upright,End,R.FRandRange(260,380),R.FRandRange(450,610));
        }
        else
        {
            // Two staggered courses of painted concrete with exposed grey core.
            // The perimeter uses a tangent to the wall at the point of impact.
            FVector Centre=Point;
            FVector Half(300,Material==Wall?CRConceptBowl::WallHalfDepth:18,Material==Wall?CRConceptBowl::WallHeight*.5:65.);
            if(Prop)
            {
                const auto Box=Prop->Mesh->GetStaticMesh()->GetBoundingBox();
                const auto& Pose=Prop->Mesh->GetComponentTransform();
                Centre=Pose.TransformPosition(Box.GetCenter());
                Half=Box.GetExtent()*Pose.GetScale3D().GetAbs();
            }
            const ELayer Outer=Material==Wall?Wall:ConcreteFace;
            for(int32 Row=0;Row<2;++Row)
            {
                const int32 Columns=Row?3:4;
                for(int32 J=0;J<Columns;++J)
                {
                    const double Offset=(2.*J+1)/Columns-1;
                    const double End=Offset==0?R.FRandRange(-.6,.6):FMath::Sign(Offset);
                    const FVector Position=Centre+Basis.RotateVector(FVector(Half.X*Offset,0,Half.Z*(Row?.48:-.48)));
                    Throw((J+Row)%3==0?Stone:Outer,Position,Half*FVector(.94/Columns,.93,.46),Basis,End,
                        R.FRandRange(295,415)+Row*170,R.FRandRange(455,725)+Row*118);
                }
            }
        }
    }
    const int32 Count=Frame?4:Material==Rubber?4:Material==Oil?17:3*Stage+FMath::RoundToInt(5*Power);
    for(int32 I=0;I<Count&&Pieces.Num()<Budget;++I)
    {
        const ELayer Layer=Material==Oil&&I%4==0?Drum:Material;
        const UStaticMesh* Shape=FragmentLayers[Layer]->GetStaticMesh();
        if(!Shape)continue;
        FPiece& P=Pieces.AddDefaulted_GetRef();
        P.Layer=Layer;
        const bool Large=(Stage==3&&I%3==0&&!Frame&&!Span);
        const float Width=Layer==Rubber?44.f:Layer==Wood?R.FRandRange(10,21)*(Large?2.7f:1.f):
            Layer==Oil?R.FRandRange(2,7):Layer==Drum?R.FRandRange(16,29):R.FRandRange(4,9)*(Large?3.f:Stage==2?1.6f:1.f);
        const FVector Aspect=Layer==Wood?FVector(1,.15,.11):Layer==Drum?FVector(1,.56,.035):
            Layer==Oil?FVector(1,.65,.65):Layer==Stone||Layer==Wall?FVector(1,.63,.78):FVector::OneVector;
        P.Scale=Aspect*(Width/FMath::Max(1.,Shape->GetBounds().BoxExtent.GetMax()));
        P.Centre=Point+R.VRand()*R.FRandRange(6,22)+FVector(0,0,Width*.45f);
        if(Layer==Rubber&&Prop)P.Centre=Prop->Mesh->Bounds.Origin+Prop->GetActorForwardVector()*(I%2?48:-48)+FVector(0,0,I>=2?22:-16);
        P.Rotation=Layer==Rubber&&Prop?Prop->GetActorQuat():R.VRand().Rotation().Quaternion();
        P.Axis=R.VRand();
        P.Spin=R.FRandRange(4,13);
        const float Speed=(.42f+.58f*Power)*(Large?.76f:1.f);
        const float Sign=Stage<3?-1.f:1.f;
        P.Velocity=(Forward*(Sign*R.FRandRange(175,520))+Side*R.FRandRange(-295,295)+FVector(0,0,R.FRandRange(180,440)))*Speed;
        if(Span)
        {
            // The contact itself is almost immediately hidden under the car.
            // Break the whole rail along its original axis, preserving the
            // slope of the track and sending both free ends past the fenders.
            const FVector Along=Prop->GetActorForwardVector();
            const float Length=Prop->Mesh->GetStaticMesh()->GetBoundingBox().GetExtent().X*FMath::Abs(Prop->GetActorScale3D().X);
            const float End=I%2?1.f:-1.f;
            const FVector Origin=Prop->Mesh->Bounds.Origin+Along*(End*Length*R.FRandRange(.36f,.80f));
            P.Centre=FMath::Lerp(P.Centre,Origin,R.FRandRange(.25f,.82f))+FVector(0,0,5);
            P.Velocity+=Along*(End*R.FRandRange(135,305))+Forward*(Power*R.FRandRange(140,365))+
                FVector(0,0,(Rail?240.:130.)*Power);
        }
        P.Life=Layer==Oil?1.35f:Layer==Rubber?4.5f:R.FRandRange(2.2f,3.8f);
    }
    SetActorTickEnabled(true);
}

void ACRPropFragments::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const float Dt=FMath::Min(DeltaSeconds,.08f);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PropFragmentBounce),false,this);
    const FCollisionObjectQueryParams StaticObjects(ECC_WorldStatic);
    for(auto& Batch:Transforms)Batch.Reset();
    for(int32 I=Pieces.Num()-1;I>=0;--I)
    {
        auto& P=Pieces[I];
        P.Age+=DeltaSeconds;
        if(P.Age>=P.Life){Pieces.RemoveAtSwap(I,EAllowShrinking::No);continue;}
        const auto Bounds=FragmentLayers[P.Layer]->GetStaticMesh()->GetBounds();
        const FVector Extent=Bounds.BoxExtent*P.Scale;
        if(P.Bounces<2)
        {
            P.Rotation=(FQuat(P.Axis,P.Spin*Dt)*P.Rotation).GetNormalized();
            P.Velocity.Z+=GetWorld()->GetGravityZ()*Dt;
            const FVector Next=P.Centre+P.Velocity*Dt;
            // A long plank can touch the road end-first even while its
            // centre is high above it. Test support against the bank normal.
            const FVector Reach(0,0,P.bSection?Extent.Size()*1.25:Extent.Z);
            FHitResult Hit;
            bool Contact=P.Velocity.Z<0&&GetWorld()->LineTraceSingleByObjectType(Hit,P.Centre,Next-Reach,StaticObjects,Query)&&Hit.ImpactNormal.Z>.45;
            double Support=Extent.Z;
            if(Contact&&P.bSection)
            {
                Support=FVector::DotProduct(Extent,P.Rotation.UnrotateVector(Hit.ImpactNormal).GetAbs());
                Contact=FVector::DotProduct(Next-Hit.ImpactPoint,Hit.ImpactNormal)<=Support;
            }
            if(Contact)
            {
                if(P.Layer==Oil){Pieces.RemoveAtSwap(I,EAllowShrinking::No);continue;}
                P.Velocity=P.Velocity.MirrorByVector(Hit.ImpactNormal)*(P.Layer==Rubber?.57:P.Layer==Board?.40:.28);
                P.Spin*=.5f;
                if(++P.Bounces==2)
                {
                    P.RestNormal=Hit.ImpactNormal;
                    const bool OnSide=P.bSection&&Extent.Y<Extent.Z;
                    Support=OnSide?Extent.Y:Extent.Z;
                    P.Rotation=OnSide?FRotationMatrix::MakeFromYX(P.RestNormal,P.Rotation.GetAxisX()).ToQuat():
                        FRotationMatrix::MakeFromZX(P.RestNormal,P.Rotation.GetAxisX()).ToQuat();
                }
                P.Centre=Hit.ImpactPoint+Hit.ImpactNormal*Support;
            }
            else P.Centre=Next;
        }
        // Only transfer grounded material. No extra physics or duplicate rendering.
        // Settle large wreckage into shallow fragments below vehicle clearance.
        if(P.Bounces==2&&P.Layer!=Oil&&P.Layer!=Rubber&&Extent.GetMax()>=8.&&P.Life-P.Age<=.42f)
        {
            if(auto* History=GetWorld()->GetSubsystem<UCRDerbyTraces>())
            {
                const FVector LocalUp=P.Rotation.UnrotateVector(P.RestNormal).GetAbs();
                const double Lift=FVector::DotProduct(Extent,LocalUp);
                const FVector Factor=FVector::OneVector-LocalUp*(1.-FMath::Min(1.,6./FMath::Max(.1,Lift)));
                const FVector RestScale=P.Scale*Factor;
                const FVector Pivot=P.Centre-P.RestNormal*FMath::Max(0.,Lift-6.)-P.Rotation.RotateVector(Bounds.Origin*RestScale);
                History->Settled(P.Layer,*FragmentLayers[P.Layer],FTransform(P.Rotation,Pivot,RestScale));
                Pieces.RemoveAtSwap(I,EAllowShrinking::No);
                continue;
            }
        }
        const FVector Scale=P.Scale*FMath::Clamp((P.Life-P.Age)/.42f,0.f,1.f);
        FVector Centre=P.Centre;
        if(P.Bounces==2)
            Centre-=P.RestNormal*FVector::DotProduct(Extent-Bounds.BoxExtent*Scale,P.Rotation.UnrotateVector(P.RestNormal).GetAbs());
        Transforms[P.Layer].Emplace(P.Rotation,Centre-P.Rotation.RotateVector(Bounds.Origin*Scale),Scale);
    }
    for(int32 I=0;I<LayerCount;++I)
    {
        auto& Batch=Transforms[I];
        const int32 Used=Batch.Num();
        if(!LastCount[I]&&!Used)continue;
        auto* Layer=FragmentLayers[I].Get();
        const FTransform Hidden(FQuat::Identity,FVector::ZeroVector,FVector::ZeroVector);
        const int32 Missing=Used-Layer->GetInstanceCount();
        if(Missing>0)
        {
            TArray<FTransform> NewSlots;
            NewSlots.Init(Hidden,Missing);
            Layer->AddInstances(NewSlots,false,false,false);
        }
        while(Batch.Num()<LastCount[I])Batch.Add(Hidden);
        Layer->BatchUpdateInstancesTransforms(0,Batch,true,false,true);
        LastCount[I]=Used;
    }
    if(Pieces.IsEmpty())SetActorTickEnabled(false);
}
void ACRDestructibleProp::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME(ACRDestructibleProp,DamageStage);}
