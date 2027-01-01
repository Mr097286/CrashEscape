#include "CRPickups.h"
#include "CRPassBomb.h"
#include "CRMysteryPickup.h"
#include "CRGameplayExperiments.h"
#include "CRAbilityIconGeometry.h"
#include "CRBowl.h"
#include "CRWorkshopStart.h"
#include "CRConceptBowl.h"
#include "CRWindingTrack.h"
#include "CRConceptRoute.h"
#include "CRPolishFX.h"
#include "CRArenaFeatures.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/BoxComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "AIController.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "Navigation/PathFollowingComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "ProceduralMeshComponent.h"
namespace
{
    bool Live(UWorld* W){const auto* S=W->GetGameState<ACRGameState>();return S&&!S->bOver&&!S->bLobby&&!S->bWaitingForHost;}
}
FString CRPickups::Name(ECRPickupKind K)
{
    static const TCHAR* Names[]={TEXT("Подбери сферу"),TEXT("Ускорение"),TEXT("Щит"),TEXT("Банан-приманка"),TEXT("Ракетный залп"),TEXT("Мина"),TEXT("Прыжок"),TEXT("Магнит"),TEXT("Гравитационный всплеск"),TEXT("Пружинная ловушка"),TEXT("Дымовая завеса"),TEXT("Мгновенный ремонт"),TEXT("Телепорт-ловушка"),TEXT("Атака обезьян"),TEXT("Масло"),TEXT("Фазовое эхо"),TEXT("Загадочная сфера"),TEXT("Импульс"),TEXT("Багровый носорог"),TEXT("Мираж"),TEXT("Помидор")};
    static_assert(UE_ARRAY_COUNT(Names)==int32(ECRPickupKind::Tomato)+1);
    const int32 Index=int32(K);
    return Names[Index<UE_ARRAY_COUNT(Names)?Index:0];
}
ECRPickupKind ACRDriver::AbilityForHUD() const
{
    if(Vehicle&&Vehicle->IsPhasing())return ECRPickupKind::PhaseEcho;
    if(CRGameplay::Enabled(GetWorld(),CRGameplay::AbilityCues)&&Vehicle&&HeldAbility==ECRPickupKind::None){if(Time()<Vehicle->ShieldUntil)return ECRPickupKind::Shield;if(Time()<BoostUntil)return ECRPickupKind::Boost;}
    return HeldAbility;
}
float ACRDriver::ActiveAbilityRemaining() const
{
    if(!Vehicle)return 0;if(Vehicle->IsPhasing())return Vehicle->PhaseRemaining();
    if(HeldAbility==ECRPickupKind::None&&CRGameplay::Enabled(GetWorld(),CRGameplay::AbilityCues))
    {if(Time()<Vehicle->ShieldUntil)return Vehicle->ShieldUntil-Time();if(Time()<BoostUntil)return BoostUntil-Time();}return 0;
}
FString ACRDriver::PickupName() const{return CRPickups::Name(AbilityForHUD());}
void ACRDriver::Hurt(float Amount,const FString& Reason)
{
    if(!HasAuthority()||bDead||Vehicle||Amount<=0||Time()<ProtectedUntil||!Live(GetWorld()))return;
    HumanHealth=FMath::Max(0.f,HumanHealth-Amount);LastDamageReason=Reason;DamageNoticeUntil=Time()+2;
    if(HumanHealth<=0)Kill();else ProtectedUntil=Time()+.8f;
    ForceNetUpdate();
}
ACRPowerup::ACRPowerup()
{
    bReplicates=true;SetReplicateMovement(true);PrimaryActorTick.bCanEverTick=true;
    Visual=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Orb"));SetRootComponent(Visual);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Ball(TEXT("/Engine/BasicShapes/Sphere.Sphere"));Visual->SetStaticMesh(Ball.Object);
    Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);Visual->SetCanEverAffectNavigation(false);Visual->SetRelativeScale3D(FVector(1.15f));
    Label=CreateDefaultSubobject<UTextRenderComponent>(TEXT("AbilityName"));Label->SetupAttachment(Visual);Label->SetRelativeLocation(FVector(0,0,75));Label->SetWorldSize(24);Label->SetHorizontalAlignment(EHTA_Center);
    Icon=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("AbilityIcon"));Icon->SetupAttachment(Visual);Icon->SetCollisionEnabled(ECollisionEnabled::NoCollision);Icon->SetCanEverAffectNavigation(false);Icon->SetCastShadow(false);
}
void ACRPowerup::BeginPlay(){Super::BeginPlay();RefreshPickup();}
bool ACRPowerup::Available() const
{
    const auto* S=GetWorld()->GetGameState<ACRGameState>();return S&&Live(GetWorld())&&S->GetServerWorldTimeSeconds()>=ReadyAt&&(Kind!=ECRPickupKind::Banana||S->Monkeys>0)&&(Kind!=ECRPickupKind::Repair||!S->bOvertime);
}
void ACRPowerup::RefreshPickup()
{
    if(GetNetMode()==NM_DedicatedServer)return;
    if(auto* Shell=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Prototype/Abilities/SM_PickupShell.SM_PickupShell")))Visual->SetStaticMesh(Shell);
    Visual->SetRelativeScale3D(FVector(1.15f));Visual->SetCastShadow(false);
    if(auto* Base=LoadObject<UMaterialInterface>(nullptr,Kind==ECRPickupKind::Magnet?
        TEXT("/Game/Prototype/Abilities/M_MagnetPickup.M_MagnetPickup"):TEXT("/Game/Prototype/Selected/M_PickupBurgundy.M_PickupBurgundy")))Visual->SetMaterial(0,Base);
    if(Kind==ECRPickupKind::Ram)
        if(auto* Art=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Abilities/M_RamConceptSphere.M_RamConceptSphere")))Visual->SetMaterial(0,Art);
    if(Kind==ECRPickupKind::Tomato)
        if(auto* Skin=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype")))
            if(auto* M=Visual->CreateDynamicMaterialInstance(0,Skin))M->SetVectorParameterValue(TEXT("Color"),FLinearColor(1.48f,.012f,.008f));
    Icon->SetRelativeScale3D(FVector(Kind==ECRPickupKind::Magnet||Kind==ECRPickupKind::Tomato?.82f:.66f));
    // The engine's distance-field world font has a Latin atlas; the HUD retains
    // full Russian names. Keep world labels legible instead of missing glyphs.
    static const TCHAR* Labels[]={TEXT(""),TEXT("BOOST"),TEXT("SHIELD"),TEXT("LURE"),TEXT("ROCKET"),TEXT("MINE"),TEXT("JUMP"),TEXT("MAGNET"),TEXT("SHOCKWAVE"),TEXT("SPRING"),TEXT("SMOKE"),TEXT("REPAIR"),TEXT("TELEPORT"),TEXT("MONKEYS"),TEXT("OIL"),TEXT("PHASE ECHO"),TEXT("?"),TEXT("EMP"),TEXT("RAM"),TEXT("MIRAGE"),TEXT("TOMATO")};
    static_assert(UE_ARRAY_COUNT(Labels)==int32(ECRPickupKind::Tomato)+1);
    const int32 Index=int32(Kind);
    if(Label){Label->SetText(FText::FromString(Labels[Index<UE_ARRAY_COUNT(Labels)?Index:0]));Label->SetWorldSize(18);}
    // White silhouettes remain distinguishable even when colours are hard to tell apart.
    TArray<FVector> Vertices;TArray<int32> Triangles;TArray<FVector2D> UV;
    CRAbilityIcons::Build(Kind,Vertices,Triangles,&UV);
    Icon->CreateMeshSection_LinearColor(0,Vertices,Triangles,TArray<FVector>(),UV,TArray<FLinearColor>(),TArray<FProcMeshTangent>(),false);
    const TCHAR* IconPath=Kind==ECRPickupKind::Ram?TEXT("/Game/Prototype/Abilities/M_RamRhinoIcon.M_RamRhinoIcon"):Kind==ECRPickupKind::Oil?TEXT("/Game/Prototype/Selected/Abilities/M_OilDrop.M_OilDrop"):Kind==ECRPickupKind::EMP?TEXT("/Game/Prototype/Selected/Abilities/M_StarCascadeIcon.M_StarCascadeIcon"):Kind==ECRPickupKind::Shockwave?TEXT("/Game/Prototype/Selected/Abilities/M_AmberGravityIcon.M_AmberGravityIcon"):TEXT("/Game/Prototype/Selected/M_PickupIcon.M_PickupIcon");
    if(auto* Base=LoadObject<UMaterialInterface>(nullptr,IconPath))Icon->SetMaterial(0,Base);
}
bool ACRPowerup::Collect(ACRDriver* D)
{
    if(!HasAuthority()||!Available()||!D||D->bDead||!D->Vehicle||D->Vehicle->Health<=0||(Kind!=ECRPickupKind::Repair&&D->FreeAbilitySlot()==INDEX_NONE)||FVector::Dist2D(GetActorLocation(),D->GetActorLocation())>250||FMath::Abs(GetActorLocation().Z-D->GetActorLocation().Z)>180)return false;
    FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(PickupSight),false,this);Q.AddIgnoredActor(D);Q.AddIgnoredActor(D->Vehicle);
    if(GetWorld()->LineTraceSingleByObjectType(H,GetActorLocation(),D->GetActorLocation(),FCollisionObjectQueryParams(ECC_WorldStatic),Q))return false;
    if(Kind==ECRPickupKind::Repair)
    {
        auto* Car=D->Vehicle.Get();
        const bool Needed=Car->Health<Car->MaxHealth()||Car->DetachedMechanical||Car->DetachedModules||Car->PanelWear.ContainsByPredicate([](uint8 Wear){return Wear>0;});
        if(!Needed)return false;
        Car->RepairAtGarage();Car->RepairPickupCue();D->PickupNotice=TEXT("Машина полностью отремонтирована");
    }
    else
    {
        const int32 Slot=D->FreeAbilitySlot();if(!D->StoreAbility(Kind))return false;
        D->PickupNotice=FString::Printf(TEXT("Получено: %s · %s — применить"),*CRPickups::Name(Kind),ACRDriver::AbilitySlotKey(Slot));
    }
    PickupRibbonCue();D->PickupNoticeUntil=D->Time()+3;D->ForceNetUpdate();
    if(ActorHasTag(TEXT("CR_BossReward"))){ReadyAt=FLT_MAX;Destroy();return true;}
    ReadyAt=GetWorld()->GetTimeSeconds()+(Kind==ECRPickupKind::PassBomb?60.f:Kind==ECRPickupKind::Rocket?10.f:18.f);bRelocateOnReady=true;ForceNetUpdate();return true;
}
void ACRPowerup::PickupRibbonCue_Implementation()
{
    ACRPolishFX::Burst(GetWorld(),GetActorLocation(),ACRPolishFX::Pickup,.7f);
}
void ACRPowerup::Tick(float Delta)
{
    Super::Tick(Delta);const float Now=GetWorld()->GetTimeSeconds();if(HasAuthority()&&bRelocateOnReady&&Now>=ReadyAt){if(Relocate())bRelocateOnReady=false;else ReadyAt=Now+1;}const bool Show=Available();Visual->SetVisibility(Show);if(Label)Label->SetVisibility(Show);
    // The ram's original concept contains its emblem, facets and glass together.
    Icon->SetVisibility(Show&&Kind!=ECRPickupKind::Ram);
    if(Show&&Label)if(auto* PC=GetWorld()->GetFirstPlayerController()){FVector P;FRotator R;PC->GetPlayerViewPoint(P,R);Label->SetWorldRotation((P-Label->GetComponentLocation()).Rotation());const float LabelRange=Kind==ECRPickupKind::Teleport?2200.f:Kind==ECRPickupKind::Magnet?1550.f:900.f;Label->SetVisibility(FVector::DistSquared(P,GetActorLocation())<FMath::Square(LabelRange));}
    if(Show)if(auto* PC=GetWorld()->GetFirstPlayerController()){FVector P;FRotator R;PC->GetPlayerViewPoint(P,R);const FVector Direction=(P-GetActorLocation()).GetSafeNormal();Icon->SetWorldLocationAndRotation(GetActorLocation()+Direction*60,Direction.Rotation());}
    if(HasAuthority()&&Show&&Now>NextCheck){NextCheck=Now+.1f;for(TActorIterator<ACRDriver> It(GetWorld());It;++It)if(Collect(*It))break;}
}
void ACRPowerup::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME(ACRPowerup,Kind);DOREPLIFETIME(ACRPowerup,ReadyAt);}
namespace
{
    const FName ExposedRepairTag(TEXT("CR_ExposedRepair"));

    bool HasExposedRepair(UWorld* World,const ACRPowerup* Ignore)
    {
        for(TActorIterator<ACRPowerup> It(World);It;++It)
            if(*It!=Ignore&&It->Kind==ECRPickupKind::Repair&&It->ActorHasTag(ExposedRepairTag)
                &&!It->bRelocateOnReady&&It->Available())return true;
        return false;
    }

    bool HasOpenApproaches(UWorld* World,const FVector& Position,const AActor* Floor,bool Concept,const FCollisionQueryParams& Query)
    {
        const bool Workshop=CRWorkshopStart::Active(World);
        constexpr double ApproachDistance=1600;
        constexpr double ApproachHeight=160;
        const FCollisionObjectQueryParams StaticObjects(ECC_WorldStatic);
        const FVector Start=Position+FVector(0,0,ApproachHeight-110);
        FHitResult Hit;
        if(World->LineTraceSingleByObjectType(Hit,Start,Start+FVector(0,0,1800),StaticObjects,Query))return false;

        const FVector Directions[]={FVector::ForwardVector,FVector::BackwardVector,FVector::RightVector,FVector::LeftVector};
        int32 Open=0;
        for(const FVector& Direction:Directions)
        {
            FVector Approach=Position+Direction*ApproachDistance;
            if(Workshop&&CRWorkshopStart::Edge(Approach)>-140.)continue;
            Approach.Z=Workshop?0.:Concept?CRConceptBowl::HeightAt(Approach):ACRBowl::HeightAt(Approach);
            if(!World->LineTraceSingleByObjectType(Hit,Approach+FVector(0,0,350),Approach-FVector(0,0,250),StaticObjects,Query)
                ||Hit.GetActor()!=Floor||Hit.ImpactNormal.Z<.85f||FMath::Abs(Hit.ImpactPoint.Z+110-Position.Z)>220
                ||(!Workshop&&!Concept&&ACRBowl::IsWaterAt(Hit.ImpactPoint)))continue;

            const FVector End=Hit.ImpactPoint+FVector(0,0,ApproachHeight);
            if(!World->SweepSingleByObjectType(Hit,Start,End,FQuat::Identity,StaticObjects,FCollisionShape::MakeSphere(110),Query)
                &&++Open==3)return true;
        }
        return false;
    }

// Sample only the flat driveable surfaces of Mountain Workshop.
// The launch bridge and elevated return ramp are excluded by the ground
// test below, as are scenery and raised machine parts on the garage apron.
FVector WorkshopSupplyPoint(int32 Zone,int32 Attempt,bool Exposed,ECRPickupKind Kind)
{
    const double A=FMath::FRandRange(0.f,2.f*PI);
    if(Zone==0)
    {
        const double Scale=Exposed?FMath::FRandRange(.18f,.58f):FMath::Sqrt(FMath::FRand())*.82;
        return CRWorkshopStart::Perimeter(A)*Scale;
    }
    if(Zone==1)
        return CRWorkshopStart::Perimeter(A)*FMath::FRandRange(.85f,.943f);
    if(Kind!=ECRPickupKind::Teleport)
    {
        if(Attempt%9==2)
        {
            const FTransform Gate=CRWorkshopStart::Gate(FMath::RandHelper(CRWorkshopStart::Gates));
            // Leave all three staging lanes and their driver positions clear.
            return Gate.TransformPosition(FVector(-FMath::FRandRange(2240.f,3230.f),
                FMath::FRandRange(-590.f,590.f),0.));
        }
        if(Attempt%9==5)
            return FVector(FMath::FRandRange(11950.f,16140.f),FMath::FRandRange(-3070.f,3070.f),0.);
    }
    const double Offset=FMath::FRandRange(-600.f,600.f);
    return FVector((11600.+Offset)*FMath::Cos(A),(9600.+Offset)*FMath::Sin(A),0.);
}

bool FindPickupSpawn(UWorld* W,int32 Zone,FVector& Position,const AActor* Ignore,ECRPickupKind Kind,bool Exposed)
{
    float BestScore=-1;FVector Best=FVector::ZeroVector;
    const bool Workshop=CRWorkshopStart::Active(W);
    const bool Concept=!Workshop&&CRConceptBowl::IsActive(W);
    TArray<ACRConceptRoute*> ScenicRoutes;
    if(!Workshop&&Zone==2)for(TActorIterator<ACRConceptRoute> It(W);It;++It)if(It->Zone>0&&It->RouteLength()>2000)ScenicRoutes.Add(*It);
    // Relocation searches more of the gaps among reserved points.
    const int32 Attempts=Exposed?96:Ignore?960:240;
    for(int32 Try=0;Try<Attempts;++Try)
    {
        FVector P;
        if(Workshop)
        {
            P=WorkshopSupplyPoint(Zone,Try,Exposed,Kind);
            // GameMode can scatter pickups before the interactive props start.
            // Reserve both moving decks, the gantries and the outer loading pads.
            bool Occupied=false;
            for(double Deg:{108.,252.})
            {
                const auto Rim=CRWorkshopStart::Perimeter(FMath::DegreesToRadians(Deg));
                const auto Q=Rim.Rotation().UnrotateVector(P-Rim);
                if(FMath::Abs(Q.Y)<710.&&Q.X>(Deg==108.?-330.:-2230.)&&Q.X<(Deg==108.?1950.:2890.))Occupied=true;
            }
            if(Zone==2)
            {
                const double Angle=FMath::Atan2(P.Y/9600.,P.X/11600.);
                const double R=FMath::Sqrt(FMath::Square(P.Y/9600.)+FMath::Square(P.X/11600.));
                for(double Deg:{37.,166.,203.,321.})
                    if(FMath::Abs(FMath::FindDeltaAngleRadians(Angle,FMath::DegreesToRadians(Deg)))<.158&&R>.976)Occupied=true;
            }
            if(Occupied)continue;
            if(Exposed&&Ignore&&FVector::DistSquared2D(P,Ignore->GetActorLocation())<FMath::Square(1800.))continue;
        }
        else
        {
            if(Exposed)
            {
                const float Angle=FMath::FRandRange(0,2*PI),Radius=FMath::FRandRange(.18f,.58f);
                P=Concept?CRConceptBowl::Point(Angle,Radius)
                    :FVector(ACRBowl::HalfLength*Radius*FMath::Cos(Angle),ACRBowl::HalfWidth*Radius*FMath::Sin(Angle),0);
                if(Ignore&&FVector::DistSquared2D(P,Ignore->GetActorLocation())<FMath::Square(1800.))continue;
            }
            else P=FVector(FMath::FRandRange(-10300.f,10300.f),FMath::FRandRange(-8300.f,8300.f),0);
            if(Zone==2)P=ACRBowl::PointOnPerimeter(FMath::FRandRange(0,2*PI),-FMath::FRandRange(2400.f,ACRBowl::OuterApron-900));
            if(Zone==2&&Try%3!=0){const float T=FMath::FRand();P=ACRWindingTrack::CircuitPoint(T)+ACRWindingTrack::CircuitRight(T)*FMath::FRandRange(-500.f,500.f);}
            if(!Exposed&&Concept&&Zone!=2)
                P=CRConceptBowl::Point(FMath::FRandRange(0,2*PI),Zone==0?FMath::FRandRange(.12f,.63f):FMath::FRandRange(.81f,.95f));
            const bool OnScenicRoute=Zone==2&&ScenicRoutes.Num()>0&&(Concept||Try%4==0);
            if(Concept&&Zone==2&&!OnScenicRoute)continue;
            if(OnScenicRoute){auto* R=ScenicRoutes[FMath::RandHelper(ScenicRoutes.Num())];P=R->RoutePoint(R->RouteLength()*FMath::FRandRange(.18f,.72f));}
            // The outer teleport belongs to a driven route, not the distant empty apron.
            if(Kind==ECRPickupKind::Teleport&&Zone==2&&!OnScenicRoute&&Try%3==0)continue;
            const float Edge=ACRBowl::BoundaryDistance(P);
            if(!Concept&&(Zone==0?(Edge>-2600):Zone==1?(Edge<-2450||Edge>-450):(Edge<350||Edge>ACRBowl::OuterApron-450)))continue;
            if(!OnScenicRoute&&!Concept)P.Z=ACRBowl::HeightAt(P);
        }
        FCollisionQueryParams Q(SCENE_QUERY_STAT(RandomPickup),false,Ignore);FHitResult H;
        if(!W->LineTraceSingleByObjectType(H,P+FVector(0,0,350),P-FVector(0,0,1800),FCollisionObjectQueryParams(ECC_WorldStatic),Q)||H.ImpactNormal.Z<.8f)continue;
        if(Exposed&&(!Cast<ACRBowl>(H.GetActor())||H.ImpactNormal.Z<.93f))continue;
        if(FMath::Abs(H.ImpactPoint.Z-P.Z)>100||(!Workshop&&!Concept&&ACRBowl::IsWaterAt(H.ImpactPoint)))continue;
        if(Workshop)
        {
            if(!Cast<ACRBowl>(H.GetActor())||FMath::Abs(H.ImpactPoint.Z)>12.)continue;
        }
        else if(auto* R=Cast<ACRConceptRoute>(H.GetActor());R&&R->ContainsWater(H.ImpactPoint))continue;
        P=H.ImpactPoint+FVector(0,0,110);
        if(W->OverlapBlockingTestByChannel(P+FVector(0,0,90),FQuat::Identity,ECC_Pawn,FCollisionShape::MakeBox(FVector(230,160,90)),Q))continue;
        float Nearest=5000;bool Near=false;
        for(TActorIterator<ACRPowerup> It(W);It;++It)if(*It!=Ignore)
        {
            const float Dist=FVector::Dist2D(P,It->GetActorLocation());
            const float Min=Kind!=ECRPickupKind::None&&Kind==It->Kind?2400.f:1250.f;
            if(Dist<Min){Near=true;break;}Nearest=FMath::Min(Nearest,Dist);
        }
        if(!Near&&Nearest>BestScore&&(!Exposed||HasOpenApproaches(W,P,H.GetActor(),Concept,Q))){BestScore=Nearest;Best=P;}
        if(BestScore>2200&&Try>50)break;
    }
    if(BestScore<0)return false;Position=Best;return true;
}
}

bool CRPickups::FindSpawn(UWorld* W,int32 Zone,FVector& Position,const AActor* Ignore,ECRPickupKind Kind)
{
    return FindPickupSpawn(W,Zone,Position,Ignore,Kind,false);
}

bool ACRPowerup::Relocate()
{
    // Keep these supplies in their assigned region after collection.
    if(Kind==ECRPickupKind::Rocket||Kind==ECRPickupKind::PassBomb||Kind==ECRPickupKind::Teleport)
    {
        FVector P;if(!CRPickups::FindSpawn(GetWorld(),SpawnZone,P,this,Kind))return false;
        SetActorLocation(P);ForceNetUpdate();return true;
    }
    auto* World=GetWorld();
    if(Kind==ECRPickupKind::Repair)
    {
        const auto* Round=World->GetGameState<ACRGameState>();
        FVector Position;
        // Occasionally make an existing repair sphere contestable from several sides.
        if(Round&&!Round->bOvertime&&Live(World)&&FMath::RandRange(0,3)==0&&!HasExposedRepair(World,this)
            &&FindPickupSpawn(World,0,Position,this,Kind,true))
        {
            SpawnZone=0;
            Tags.AddUnique(ExposedRepairTag);
            SetActorLocation(Position);
            ForceNetUpdate();
            return true;
        }
    }
    const int32 Roll=FMath::RandRange(0,7),First=Roll<2?0:Roll==2?1:2;
    for(int32 i=0;i<3;++i)
    {
        FVector Position;
        const int32 Zone=(First+i)%3;
        if(!CRPickups::FindSpawn(World,Zone,Position,this,Kind))continue;
        SpawnZone=Zone;
        Tags.Remove(ExposedRepairTag);
        SetActorLocation(Position);
        ForceNetUpdate();
        return true;
    }
    return false;
}
void CRPickups::Spawn(UWorld* W)
{
    for(TActorIterator<ACRPowerup> It(W);It;++It)return;
    // Place rockets, mystery orbs, teleports, Mirages and tomatoes before the
    // random pool fills the available space.
    TArray<ECRPickupKind> Kinds;for(int32 i=1;i<=15;++i)if(ECRPickupKind(i)!=ECRPickupKind::Rocket&&ECRPickupKind(i)!=ECRPickupKind::Teleport)for(int32 Copy=0;Copy<4;++Copy)Kinds.Add(ECRPickupKind(i));for(int32 i=0;i<8;++i)Kinds.Add(ECRPickupKind::Repair);
    for(int32 i=0;i<4;++i){Kinds.Add(ECRPickupKind::EMP);Kinds.Add(ECRPickupKind::Ram);}
    for(int32 i=Kinds.Num()-1;i>0;--i)Kinds.Swap(i,FMath::RandRange(0,i));
    for(int32 i=0;i<12;++i)Kinds.Insert(ECRPickupKind::Rocket,0);
    for(int32 i=0;i<3;++i)Kinds.Insert(ECRPickupKind::PassBomb,12+i);
    const int32 TeleportZones[]={0,0,1,2};
    for(int32 i=0;i<4;++i)Kinds.Insert(ECRPickupKind::Teleport,15+i);
    constexpr int32 MirageStart=15+UE_ARRAY_COUNT(TeleportZones);
    const int32 MirageZones[]={1,2};
    for(int32 i=0;i<UE_ARRAY_COUNT(MirageZones);++i)Kinds.Insert(ECRPickupKind::MirageDecoys,MirageStart+i);
    constexpr int32 TomatoStart=MirageStart+UE_ARRAY_COUNT(MirageZones);
    for(int32 Zone=0;Zone<3;++Zone)Kinds.Insert(ECRPickupKind::Tomato,TomatoStart+Zone);
    int32 Count=0;for(int32 i=0;i<Kinds.Num();++i)
    {
        const ECRPickupKind Kind=Kinds[i];
        const bool ReservedTeleport=Kind==ECRPickupKind::Teleport;
        int32 First;
        if(i<15)First=i%3;
        else if(ReservedTeleport)First=TeleportZones[i-15];
        else if(Kind==ECRPickupKind::MirageDecoys)First=MirageZones[i-MirageStart];
        else if(Kind==ECRPickupKind::Tomato)First=i-TomatoStart;
        else
        {
            // Preserve the zone sequence of the existing random pool.
            const int32 Slot=i-TomatoStart;
            First=Slot%8<2?0:Slot%8==2?1:2;
        }
        FVector P;
        int32 Zone=First;
        bool Found=false;
        for(int32 Try=0;Try<(ReservedTeleport?1:3)&&!Found;++Try){Zone=(First+Try)%3;Found=FindSpawn(W,Zone,P,nullptr,Kind);}
        if(!Found){UE_LOG(LogTemp,Warning,TEXT("CR_PICKUP_NO_SPACE kind=%d zone=%d"),int32(Kind),First);continue;}
        if(auto* Orb=W->SpawnActor<ACRPowerup>(P,FRotator::ZeroRotator)){Orb->SpawnZone=Zone;Orb->Kind=Kind;Orb->RefreshPickup();++Count;}
    }
    int32 RocketZones[3]={},PortalZones[3]={};for(TActorIterator<ACRPowerup> It(W);It;++It){if(It->Kind==ECRPickupKind::Rocket)++RocketZones[FMath::Clamp(It->SpawnZone,0,2)];if(It->Kind==ECRPickupKind::Teleport)++PortalZones[FMath::Clamp(It->SpawnZone,0,2)];}
    UE_LOG(LogTemp,Display,TEXT("CR_PICKUPS_READY count=%d rockets=%d/%d/%d teleports=%d/%d/%d randomized=1 min_gap=12.5m same_kind_gap=24m"),Count,RocketZones[0],RocketZones[1],RocketZones[2],PortalZones[0],PortalZones[1],PortalZones[2]);
}
ACRBananaLure::ACRBananaLure()
{
    bReplicates=true;SetReplicateMovement(true);PrimaryActorTick.bCanEverTick=true;
    Visual=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Banana"));SetRootComponent(Visual);Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);Visual->SetCanEverAffectNavigation(false);
}
void ACRBananaLure::BeginPlay()
{
    Super::BeginPlay();Visual->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Props/Banana/SM_Banana.SM_Banana")));ExpiresAt=GetWorld()->GetTimeSeconds()+7;if(HasAuthority())SetLifeSpan(7);
}
bool ACRBananaLure::Throw(ACRDriver* D,const FVector& Target)
{
    FVector Offset=(Target-D->GetActorLocation()).GetClampedToMaxSize2D(1800);if(Offset.Size2D()<200)Offset=D->GetActorForwardVector()*450;
    FVector P=D->GetActorLocation()+FVector(Offset.X,Offset.Y,0);FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(BananaLanding),false,D);if(D->Vehicle)Q.AddIgnoredActor(D->Vehicle);
    if(!D->GetWorld()->LineTraceSingleByObjectType(H,P+FVector(0,0,900),P-FVector(0,0,2000),FCollisionObjectQueryParams(ECC_WorldStatic),Q)||H.ImpactNormal.Z<.65f)return false;
    P=H.ImpactPoint+FVector(0,0,12);FNavLocation Goal;auto* Nav=FNavigationSystem::GetCurrent<UNavigationSystemV1>(D->GetWorld());
    if(!Nav||!Nav->ProjectPointToNavigation(P,Goal,FVector(100,100,100)))return false;
    FActorSpawnParameters S;S.Owner=D;S.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    return D->GetWorld()->SpawnActor<ACRBananaLure>(P,FRotator::ZeroRotator,S)!=nullptr;
}
bool ACRBananaLure::Attract(ACRMonkey* M)
{
    if(!HasAuthority()||!Live(GetWorld())||!M||M->bDead||M->Vehicle||GetWorld()->GetTimeSeconds()>ExpiresAt||(Claimed.IsValid()&&Claimed!=M)||FVector::Dist2D(GetActorLocation(),M->GetActorLocation())>2100)return false;
    auto* AI=Cast<AAIController>(M->GetController());if(!AI)return false;
    if(!Claimed.IsValid())
    {
        auto* Path=UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(),M->GetActorLocation(),GetActorLocation(),M);
        if(!Path||!Path->IsValid()||Path->IsPartial()||Path->GetPathLength()>3000)return false;Claimed=M;
    }
    if(FVector::Dist2D(GetActorLocation(),M->GetActorLocation())<140){AI->StopMovement();return true;}
    return AI->MoveToLocation(GetActorLocation(),80,false,true,true,false,nullptr,false)!=EPathFollowingRequestResult::Failed;
}
void ACRBananaLure::Tick(float Delta){Super::Tick(Delta);if(HasAuthority()&&!Live(GetWorld()))Destroy();}
