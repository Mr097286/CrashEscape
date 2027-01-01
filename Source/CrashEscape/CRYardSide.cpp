#include "CRYardSide.h"
#include "CRWorkshopStart.h"
#include "ProceduralMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "TimerManager.h"
#include "CRGame.h"
#include "CRPhysicsAudio.h"
#include "Components/BoxComponent.h"
#include "CRPolishFX.h"
#include "CRTrackProp.h"
#include "CRPersistentDebris.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace YardSteel
{
constexpr int32 StockCount=5;
const FColor Red(219,55,43), Gold(255,185,18), Ink(32,42,52), White(241,235,202), Chrome(156,174,184), Green(43,105,85);
}

ACRYardTyres::ACRYardTyres()
{
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Tyre(TEXT("/Game/Environment/ArenaRubber04/SM_ArenaRubberTyre.SM_ArenaRubberTyre"));
    Rubber=Tyre.Object;
    PrimaryActorTick.TickInterval=.035f;
    SetNetUpdateFrequency(8);
}
void ACRYardTyres::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ACRYardTyres,Released);
}

void ACRYardTyres::BeginPlay()
{
    Super::BeginPlay();
    using namespace YardSteel;
    // The local Y axis points across the road. Axles are parallel to X.
    const FRotator Grade(0,0,13);
    Block({0,0,103},{123,782,14},Ink,true,Grade);
    for(double X:{-57.,57.})
    {
        Block({X,0,126},{10,782,38},Red,true,Grade);
        Block({X,0,149},{11,780,8},White,false,Grade);
        for(double Y:{-346.,-104.,143.,341.})
        {
            const double H=102.-Y*.23087;
            Block({X,Y,H*.5},{15,15,H},Red,true);
            Block({X,Y,6},{30,32,12},Ink);
            Round({X*1.12,Y,H+21.},{10,10,6},Chrome,false,FRotator(90,0,0));
        }
    }
    Block({0,-397,233},{131,22,125},Red,true);
    Block({0,-399,323},{129,19,55},Ink);
    for(int I=-1;I<=1;++I)Block({I*38.,-388,323},{17,5,50},Gold,false,FRotator(33,0,0));
    // The stored tyres are visual until release, so a loaded rack costs no physics ticks.
    if(Rubber)
    {
        const double Radius=Rubber->GetBounds().BoxExtent.X;
        for(int I=0;I<StockCount;++I)
        {
            const double Y=284.-I*139.;
            auto* P=NewObject<UStaticMeshComponent>(this);
            P->SetStaticMesh(Rubber);
            P->SetupAttachment(RootComponent);
            P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            P->SetCanEverAffectNavigation(false);
            P->SetGenerateOverlapEvents(false);
            P->SetRelativeLocationAndRotation(FVector(0,Y,103.-Y*.23087+(Radius+9.)/Grade.Quaternion().GetAxisZ().Z),
                FQuat(FVector::ForwardVector,I*.74)*FRotator(90,0,0).Quaternion());
            P->RegisterComponent();
            P->SetVisibility(!Released);
            Stock.Add(P);
        }
    }
    Latch=Pivot({0,351,26});
    Block({0,0,42},{102,12,84},Gold,true,FRotator::ZeroRotator,Latch);
    for(double X:{-34.,0.,34.}) Block({X,7,43},{13,3,69},Ink,false,FRotator(17,0,0),Latch);
    // A drive-over actuator is offset from the solid frame.
    Block({0,566,3},{342,213,5},Ink);
    for(int I=-2;I<=2;++I)Block({I*60.,566,6},{32,189,2},Gold,false,FRotator(0,-18,0));
    for(double X:{-190.,190.})Round({X,436,26},{18,18,52},Gold);
    if(HasAuthority()&&CRWorkshopStart::Active(GetWorld()))
    {
        TInlineComponentArray<UStaticMeshComponent*> Parts(this);
        for(auto* P:Parts)if(P->GetCollisionEnabled()!=ECollisionEnabled::NoCollision)P->SetNotifyRigidBodyCollision(true);
    }
    OnRep_Released();
}
void ACRYardTyres::NotifyHit(UPrimitiveComponent* Mine,AActor* Other,UPrimitiveComponent* OtherPart,bool Moved,
    FVector Point,FVector Normal,FVector J,const FHitResult& Hit)
{
    Super::NotifyHit(Mine,Other,OtherPart,Moved,Point,Normal,J,Hit);
    auto* Vehicle=Cast<ACRVehicle>(Other);
    if(!HasAuthority()||Released||!Vehicle||!Vehicle->Collision||Vehicle->IsPhasing()||
        Vehicle->IsTeleporting()||!CRWorkshopStart::Active(GetWorld()))return;
    if(FMath::Max(FMath::Abs(Vehicle->PreContactVelocity()|Normal),
            J.Size()/FMath::Max(1.f,Vehicle->Collision->GetMass()))>250.)Spill();
}
void ACRYardTyres::OnRep_Released()
{
    if(!Latch)return;
    Lift=0.f;
    if(!Released)
    {
        Latch->SetRelativeRotation(FRotator::ZeroRotator);
        for(int I=0;I<Stock.Num();++I)
        {
            const double Y=284.-139.*I;
            Stock[I]->SetRelativeLocationAndRotation(FVector(0,Y,103.-Y*.23087+72.),
                FQuat(FVector::ForwardVector,I*.74)*FRotator(90,0,0).Quaternion());
            Stock[I]->SetVisibility(true);
        }
    }
    SetActorTickInterval(Released?0.f:.035f);
    TArray<USceneComponent*> Parts;
    Latch->GetChildrenComponents(false,Parts);
    if(!Parts.IsEmpty())
        if(auto* M=Cast<UPrimitiveComponent>(Parts[0]))
            M->SetCollisionEnabled(Released?ECollisionEnabled::NoCollision:ECollisionEnabled::QueryAndPhysics);
    SetActorTickEnabled(Released||HasAuthority());
}
void ACRYardTyres::Restock()
{
    if(!HasAuthority()||!Released)return;
    FCollisionObjectQueryParams Objects(ECC_PhysicsBody);
    Objects.AddObjectTypesToQuery(ECC_Pawn);
    Objects.AddObjectTypesToQuery(ECC_GameTraceChannel1);
    const auto Mouth=GetActorTransform().TransformPosition({0,351,68});
    if(GetWorld()->OverlapAnyTestByObjectType(Mouth,GetActorQuat(),Objects,FCollisionShape::MakeBox(FVector(77,79,80)),
        FCollisionQueryParams(SCENE_QUERY_STAT(YardRackOccupied),false,this)))
    {
        FTimerHandle Later;
        GetWorldTimerManager().SetTimer(Later,this,&ACRYardTyres::Restock,2.f,false);
        return;
    }
    Released=false;OnRep_Released();ForceNetUpdate();
}
void ACRYardTyres::Spill()
{
    if(!HasAuthority()||Released||Stock.IsEmpty())return;
    Released=true;OnRep_Released();ForceNetUpdate();
    FTimerHandle NextBatch;
    GetWorldTimerManager().SetTimer(NextBatch,this,&ACRYardTyres::Restock,42.f,false);
}
void ACRYardTyres::Tick(float Delta)
{
    Super::Tick(Delta);
    if(Released)
    {
        Lift+=Delta;
        Latch->SetRelativeRotation(FRotator(0,0,90*FMath::Min(1.f,Lift*7.8f)));
        // Feed the tyres to the mouth on a guided roller bed, then hand
        // each one to Chaos. Starting five touching bodies all at once
        // could tip the leading tyre into the slot and trap the others.
        bool Feeding=false;
        for(int32 I=0;I<Stock.Num();++I)
        {
            auto* P=Stock[I].Get();
            if(!P||!P->GetVisibleFlag())continue;
            const double Start=284.-139.*I;
            const double Y=FMath::Min(387.,Start+FMath::Max(0.f,Lift-.055f)*762.);
            P->SetRelativeLocationAndRotation(FVector(0,Y,103.-Y*.23087+72.),
                FQuat(FVector::ForwardVector,I*.74-(Y-Start)/61.)*FRotator(90,0,0).Quaternion());
            if(Y<387.){Feeding=true;continue;}
            P->SetVisibility(false);
            if(!HasAuthority())continue;
            const auto T=P->GetComponentTransform();
            auto* Wheel=GetWorld()->SpawnActorDeferred<ACRTrackProp>(ACRTrackProp::StaticClass(),T,this,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            if(!Wheel)continue;
            Wheel->PropMesh=Rubber;Wheel->bRubber=true;Wheel->MassKg=36;
            Wheel->Tags.Add(TEXT("CR_YardRubber"));
            Wheel->FinishSpawning(T);
            Wheel->Body->SetCollisionResponseToChannel(ECC_Pawn,ECR_Ignore);
            Wheel->Body->SetMaxDepenetrationVelocity(NAME_None,130);
            const double Speed=865.-I*25.;
            const double Spread[]={-85.,65.,-185.,180.,-8.};
            Wheel->Body->SetPhysicsLinearVelocity(GetActorQuat().RotateVector(FVector(Spread[I],Speed,64.)));
            Wheel->Body->SetPhysicsAngularVelocityInRadians(GetActorQuat().RotateVector(FVector(-Speed/61.,0.,0.)));
            CRDebris::Schedule(Wheel,55.f);
        }
        if(!Feeding&&Lift>.14f)
        {
            SetActorTickEnabled(false);
            UE_LOG(LogTemp,Display,TEXT("CR_YARD_SPILL wheels=%d"),Stock.Num());
        }
        return;
    }
    if(!HasAuthority()){SetActorTickEnabled(false);return;}
    for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)
    {
        if(It->Health<=0||It->IsPhasing()||It->IsTeleporting()||It->GetVelocity().SizeSquared2D()<FMath::Square(145.))continue;
        const FVector P=GetActorTransform().InverseTransformPosition(It->GetActorLocation());
        // The rear axle clears the trip plate before the first tyre rolls
        // out. This also mirrors correctly on a pass in reverse.
        const double Along=FVector::DotProduct(It->GetVelocity(),GetActorForwardVector());
        const double Cross=P.X*FMath::Sign(Along);
        if(FMath::Abs(Along)>120.&&Cross>150.&&Cross<420.&&FMath::Abs(P.Y-566.)<175.&&P.Z>-5.&&P.Z<230.)
        {Spill();break;}
    }
}

ACRYardBays::ACRYardBays()
{
    SetNetUpdateFrequency(20);
    PrimaryActorTick.TickInterval=.035f;
}
void ACRYardBays::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ACRYardBays,Travel);
    DOREPLIFETIME(ACRYardBays,RepairLift);
}
void ACRYardBays::BeginPlay()
{
    Super::BeginPlay();
    using namespace YardSteel;
    const bool Workshop=CRWorkshopStart::Active(GetWorld());
    if(!Workshop)
    {
        #include "CRYardForkRoad.inl"
    }

    // No collision threshold across either lane.
    for(double Y:{-661.,0.,661.})
    {
        Block({0,Y,194},{1090,48,388},Green,true);
        Block({0,Y,28},{1110,55,56},Ink);
        Block({0,Y,391},{1120,66,21},Chrome);
        for(double X:{-545.,545.})
        {
            Block({X,Y,204},{42,59,408},Red,true);
            Block({X,Y,74},{44,62,148},Gold);
            for(double Z:{28.,78.,128.})Block({X*1.043,Y,Z},{3,58,18},Ink,false,FRotator(0,0,-23));
        }
    }
    for(double X:{-535.,535.})
    {
        Block({X,0,421},{105,1400,65},Green,true);
        Block({X,0,455},{114,1420,12},Ink);
        Block({X,0,389},{111,1398,9},Gold);
    }
    Block({0,0,420},{126,1395,56},Red,true);
    Block({0,0,488},{99,1350,87},Green,true);
    Round({0,0,531},{43,43,1360},Chrome,false,FRotator(0,0,90));
    for(int I=0;I<2;++I)
    {
        const double Y=I?330.:-330.;
        auto* Door=Pivot({0,Y,0});Shutters.Add(Door);
        auto* Curtain=Block({0,0,188},{37,606,374},Ink,true,FRotator::ZeroRotator,Door);
        if(HasAuthority())Curtain->SetNotifyRigidBodyCollision(true);
        Curtains.Add(Curtain);
        for(int J=0;J<8;++J)
            Block({0,0,38.+J*44.},{44,598,39},J==0||J==7?Gold:Chrome,false,FRotator::ZeroRotator,Door);
        for(double Side:{-1.,1.})
        {
            // Angled braces, roof strip and separate green/red lenses above each portal.
            Block({Side*264.,Y,412},{515,610,15},Green);
            for(int J=-2;J<=2;++J)Block({Side*264.,Y+J*105.,422},{516,7,9},Chrome);
            Block({Side*591.,Y,420},{14,140,51},Ink);
            for(int L=0;L<2;++L)
                Lights.Add(Round({Side*601.,Y,419},{39,39,11},L?FColor(69,255,140):FColor(255,57,38),false,FRotator(90,0,0)));
            for(double V:{-1.,1.})Block({Side*821.,Y+V*249.,2},{514,13,3},White);
            for(double V:{-1.,1.})Block({Side*769.,Y+V*49.,2},{140,33,3},Gold,false,FRotator(0,Side*V*43,0));
            for(int J=-2;J<=2;++J)Block({Side*24.,J*116.,38},{5,40,36},Ink,false,FRotator(0,0,-32),Door);
        }
    }
    PoseDoors();

    if(Workshop)
    {
        #include "CRWorkshopGarage.inl"
    }

    // Moving bay hardware. Cosmetic parts never obstruct a lane.
    if(GetNetMode()!=NM_DedicatedServer)
    {
        const FColor Petrol(13,78,91),Teal(11,134,144),Coral(219,61,33);
        const FColor Brass(255,157,24),Coal(21,30,46),Porcelain(245,239,196);
        const FRotator AlongX(90,0,0),Still(0,0,0);
        if(!Workshop)
        {
        // Deep eaves, ribbed two-piece roof and a raised ventilated spine.
        for(double End:{-1.,1.})
        {
            Block({End*292.,0,464},{573,1430,46},Petrol);
            Block({End*294.,0,493},{555,1380,14},Teal);
            for(int R=-5;R<=5;++R)Block({End*304.,R*123.,504},{530,12,12},Chrome);
            Block({End*554.,0,521},{105,1450,114},Coal);
            Block({End*554.,0,584},{131,1470,19},Coral);
            Block({End*616.,0,566},{10,1436,9},Gold);
            Block({End*586.,0,463},{54,1420,12},Chrome);
            for(double Y:{-661.,0.,661.})
            {
                Block({End*573.,Y,227},{22,65,344},Petrol);
                Block({End*590.,Y,239},{14,38,235},Teal);
                Block({End*594.,Y,115},{18,68,22},Coral);
                for(double Z:{100.,352.,454.})Round({End*608.,Y,Z},{26,26,17},Chrome,false,AlongX);
                for(double Wing:{-1.,1.})if(FMath::Abs(Y+Wing*144.)<690.)
                {
                    Block({End*582.,Y+Wing*82.,364},{30,191,25},Coal,false,FRotator(0,0,-Wing*34.));
                    Block({End*600.,Y+Wing*82.,364},{8,181,9},Chrome,false,FRotator(0,0,-Wing*34.));
                }
            }
        }
        Block({0,0,561},{222,1302,71},Petrol);
        Block({0,0,603},{242,1344,15},Chrome);
        for(int Rib=-6;Rib<=6;++Rib)
            Block({0,Rib*92.,619},{194,44,26},Coal,false,FRotator(13,0,0));
        for(double Sign:{-1.,1.})
        {
            Block({0,Sign*699.,475},{1132,37,78},Teal);
            Block({0,Sign*720.,484},{1120,9,13},Gold);
            for(double X:{-333.,333.})
                Block({X,Sign*688.,242},{529,27,42},Chrome,false,FRotator(Sign*33,0,0));
        }

        }
        // Two independent sets of guides, drive pulleys and luminous lane signals.
        struct FBayDrive
        {
            TWeakObjectPtr<USceneComponent> Roller,Guide,Chevrons,Beacon;
            TWeakObjectPtr<UStaticMeshComponent> Rod;
            TWeakObjectPtr<UPointLightComponent> Light;
            double X=0,Y=0,Sign=0;
            int32 Lane=0;
        };
        TArray<FBayDrive> Drives;
        for(int32 I=0;I<2;++I)
        {
            const double Sign=I?1.:-1.,Y=330.*Sign;
            // Small end plates belong to the existing slats. Hiding the
            // original shattered curtain also hides these attached fittings.
            for(double Edge:{-1.,1.})
                for(int32 J=0;J<8;++J)
                    Block({0,Edge*277.,38.+44.*J},{49,30,32},Petrol,false,Still,Shutters[I]);
            for(double End:{-1.,1.})
            {
                FBayDrive D;
                D.Lane=I;D.Sign=Sign;D.X=End*614.;D.Y=Sign*614.;
                auto* Roller=Pivot({D.X,D.Y,513});
                D.Roller=Roller;
                Round({0,0,0},{95,95,34},Ink,false,AlongX,Roller);
                Round({End*19.,0,0},{76,76,15},Chrome,false,AlongX,Roller);
                Round({End*28.,0,0},{54,54,10},Coal,false,AlongX,Roller);
                for(double Angle:{0.,60.,120.})
                    Block({End*34.,0,0},{6,64,10},Gold,false,FRotator(0,0,Angle),Roller);
                Round({End*39.,0,0},{22,22,12},Coral,false,AlongX,Roller);
                // Main ram and sash run down the outer post, outside the lamps.
                Block({D.X,D.Y,231},{28,39,405},Ink);
                Round({D.X,D.Y,411},{29,29,100},Brass);
                D.Rod=Round({D.X,D.Y,224},{16,16,268},Chrome);
                D.Guide=Pivot({D.X,D.Y,86});
                Block({0,0,0},{53,57,51},Coral,false,Still,D.Guide.Get());
                Block({End*29.,0,0},{6,49,16},Porcelain,false,Still,D.Guide.Get());
                for(int32 J=0;J<4;++J)
                    Block({End*610.,Y+Sign*(148.+J*25.),520},{10,11,53},Teal,false,FRotator(0,0,18));
                Block({End*612.,Y,518},{14,256,84},Petrol);
                D.Chevrons=Pivot({End*626.,Y,511});
                for(double Arm:{-1.,1.})
                {
                    // A recessed chevron remains visible when its lamp is off.
                    Block({End*621.,Y+Arm*49.,517},{7,114,27},Ink,false,FRotator(0,0,-Arm*26.));
                    Block({0,Arm*49.,0},{12,112,23},Gold,false,FRotator(0,0,-Arm*26.),D.Chevrons.Get());
                }
                Round({End*561.,Sign*607.,604},{88,88,21},Ink);
                Round({End*561.,Sign*607.,637},{62,62,54},Coral);
                D.Beacon=Pivot({End*561.,Sign*607.,637});
                Round({0,0,0},{67,67,51},Brass,false,Still,D.Beacon.Get());
                Round({0,0,7},{69,69,14},Porcelain,false,Still,D.Beacon.Get());
                Round({End*561.,Sign*607.,666},{72,72,8},Ink);
                auto* Lamp=NewObject<UPointLightComponent>(this);
                Lamp->SetupAttachment(RootComponent);
                Lamp->SetMobility(EComponentMobility::Movable);
                Lamp->SetRelativeLocation({End*676.,Sign*607.,622});
                Lamp->SetCastShadows(false);
                Lamp->SetLightColor(FLinearColor(1.f,.245f,.025f));
                Lamp->SetAttenuationRadius(341.f);
                Lamp->SetIntensity(0.f);
                Lamp->RegisterComponent();
                D.Light=Lamp;
                Drives.Add(D);
            }
        }
        // Leave the pulleys and lamps idle between events.
        FTimerHandle BayVisualTimer;
        auto AnimateBay=[this,Drives,Last=Travel,LastLift=RepairLift,SteamAt=-1.,PulseUntil=-1.,Settled=false]() mutable
        {
            const double Now=GetWorld()->GetTimeSeconds();
            const bool Moving=FMath::Abs(Travel-Last)>.0001f||FMath::Abs(RepairLift-LastLift)>.0001f;
            if(Moving)PulseUntil=Now+.24;
            const bool Active=PulseUntil>Now;
            if(!Active&&!Moving&&Settled)return;
            Settled=!Active;
            if(Moving&&Last==0.f&&Travel>0.f)UCRPhysicsAudio::Cue(GetWorld(),GetActorLocation(),TEXT("Grind"),.47f,.48f);
            if(Moving&&Last==1.f&&Travel<1.f)UCRPhysicsAudio::Cue(GetWorld(),GetActorLocation(),TEXT("Grind"),.47f,.48f);
            const bool Purge=Moving&&Now>=SteamAt;
            if(Purge)SteamAt=Now+.135;
            for(const auto& D:Drives)
            {
                if(!D.Roller.IsValid()||!D.Guide.IsValid()||!D.Rod.IsValid()||
                   !D.Light.IsValid()||!D.Beacon.IsValid()||!D.Chevrons.IsValid())continue;
                const double Lift=FMath::Max(D.Lane?double(Travel):1.-double(Travel),FMath::Min(1.,double(RepairLift)));
                const double Z=64.+278.*Lift;
                const bool Flash=Active&&FMath::Sin(19.*Now+D.Lane*PI)>.0;
                D.Beacon->SetVisibility(Flash,true);
                D.Light->SetIntensity(Flash?9800.f:0.f);
                D.Roller->SetRelativeRotation(FRotator(0,0,612.*Lift*D.Sign));
                D.Guide->SetRelativeLocation({D.X,D.Y,Z});
                D.Rod->SetRelativeLocation({D.X,D.Y,(Z+395.)*.5});
                D.Rod->SetRelativeScale3D({.16,.16,(395.-Z)*.01});
                D.Chevrons->SetVisibility(Lift>.82||(Moving&&Lift>.16&&Flash),true);
                D.Chevrons->SetRelativeLocation({D.X+FMath::Sign(D.X)*16.,330.*D.Sign,518.+7.*FMath::Cos(12.*Now)});
                if(Purge)
                {
                    const FTransform T=GetActorTransform();
                    ACRPolishFX::Trail(GetWorld(),T.TransformPosition({D.X,D.Y,456}),
                        T.TransformVectorNoScale({FMath::Sign(D.X)*96.,D.Sign*118.,50.}),ACRPolishFX::Smoke,.41f);
                    if(Lift<.18)ACRPolishFX::Trail(GetWorld(),T.TransformPosition({-23.,D.Sign*555.,24.}),
                        T.TransformVectorNoScale({FMath::Sign(D.X)*126.,-D.Sign*55.,6.}),ACRPolishFX::Dust,.56f);
                }
            }
            Last=Travel;LastLift=RepairLift;
        };
        AnimateBay();
        GetWorldTimerManager().SetTimer(BayVisualTimer,FTimerDelegate::CreateWeakLambda(this,MoveTemp(AnimateBay)),1.f/30.f,true);
    }
}
void ACRYardBays::PoseDoors()
{
    if(Shutters.Num()!=2||Lights.Num()!=8)return;
    for(int I=0;I<2;++I)
    {
        const float NormalLift=I?Travel:1.f-Travel;
        const bool Gone=IsBroken()&&NormalLift<.5f;
        const float Height=399.f*FMath::Max(NormalLift,FMath::Min(1.f,RepairLift));
        if(Shutters[I]->GetVisibleFlag()==Gone)
        {
            Shutters[I]->SetVisibility(!Gone,true);
            Curtains[I]->SetCollisionEnabled(Gone?ECollisionEnabled::NoCollision:ECollisionEnabled::QueryAndPhysics);
        }
        // The curtain retracts into the overhead drum. The bottom rail and
        // the blocking slab share the same lower edge throughout the stroke.
        const double Visible=FMath::Max(.025,1.-Height/399.);
        Shutters[I]->SetRelativeScale3D(FVector(1,1,Visible));
        Shutters[I]->SetRelativeLocation(FVector(0,I?330.:-330.,Height));
        for(int J=0;J<4;++J)Lights[4*I+J]->SetVisibility((J%2==1)==(Height>330.f));
    }
}
void ACRYardBays::NotifyHit(UPrimitiveComponent* MyComp,AActor* Other,UPrimitiveComponent* OtherComp,bool bSelfMoved,
    FVector HitLocation,FVector HitNormal,FVector NormalImpulse,const FHitResult& Hit)
{
    Super::NotifyHit(MyComp,Other,OtherComp,bSelfMoved,HitLocation,HitNormal,NormalImpulse,Hit);
    if(!HasAuthority()||IsBroken()||HitLane!=INDEX_NONE||Hit.bStartPenetrating||!Hit.bBlockingHit)return;
    const auto* Car=Cast<ACRVehicle>(Other);
    if(!IsValid(Car)||!Car->UsesRigidBody()||Car->IsTeleporting()||Car->IsPhasing())return;
    const FVector Axis=GetActorForwardVector();
    const double Incoming=FVector::DotProduct(Car->PreContactVelocity(),Axis);
    const double Kick=FVector::DotProduct(NormalImpulse,Axis);
    // Only the normal impulse of a real collision with a curtain counts.
    // Previous dents and rubbing the roof or the jamb cannot tear it off.
    if(FMath::Abs(FVector::DotProduct(Axis,HitNormal))<.55)return;
    if(FMath::Abs(Incoming)<1040.&&FMath::Abs(Kick)<1040.*Car->Collision->GetMass())return;
    for(int I=0;I<Curtains.Num();++I)if(Curtains[I]==MyComp)
    {
        HitLane=I;
        HitDirection=GetActorTransform().InverseTransformPosition(Car->GetActorLocation()).X<0.?1.f:-1.f;
        break;
    }
}
void ACRYardBays::Scatter_Implementation(int32 Lane,float Direction)
{
    if(GetNetMode()==NM_DedicatedServer)return;
    const double Y=Lane?330.:-330.;
    // Clients simulate only the short-lived visual fragments. No projectile
    // collision against cars, drivers or tyres, and no new damage events.
    for(int J=0;J<8;++J)
    {
        const FColor Colour=(J==0||J==7)?YardSteel::Gold:YardSteel::Chrome;
        for(int D:{-1,1})
        {
            auto* Slat=Block({7.*Direction,Y+D*148.,27.+45.*J},{21,285,38},Colour,true);
            Slat->SetCollisionObjectType(ECC_PhysicsBody);
            Slat->SetCollisionResponseToAllChannels(ECR_Ignore);
            Slat->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
            Slat->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
            Slat->SetUseCCD(true);Slat->SetSimulatePhysics(true);
            Slat->SetMassOverrideInKg(NAME_None,16,true);
            const double Speed=FMath::Max(320.,1370.-FMath::Abs(J-2)*195.);
            Slat->SetPhysicsLinearVelocity(GetActorQuat().RotateVector(FVector(Direction*Speed,D*(40.+12.*J),30.+35.*(J%4))));
            Slat->SetPhysicsAngularVelocityInDegrees(GetActorQuat().RotateVector(FVector(D*91.,170.-27.*J,D*104.)));
            FTimerHandle Sweep;
            GetWorldTimerManager().SetTimer(Sweep,FTimerDelegate::CreateWeakLambda(Slat,[Slat](){Slat->DestroyComponent();}),5.f,false);
        }
    }
    const FVector Point=GetActorTransform().TransformPosition({-22.*Direction,Y,130});
    const FVector Normal=-GetActorForwardVector()*Direction;
    ACRPolishFX::Contact(GetWorld(),Point,Normal,Normal*565.,.97f,0,2);
    UCRPhysicsAudio::Cue(GetWorld(),Point,TEXT("MetalHeavy"),.92f,.72f);
}
bool ACRYardBays::LaneClear(double Y) const
{
    const FVector Under=GetActorTransform().TransformPosition({0,Y,196});
    FCollisionObjectQueryParams Objects(ECC_PhysicsBody);Objects.AddObjectTypesToQuery(ECC_Pawn);
    Objects.AddObjectTypesToQuery(ECC_GameTraceChannel1);
    return !GetWorld()->OverlapAnyTestByObjectType(Under,GetActorQuat(),Objects,FCollisionShape::MakeBox(FVector(61,308,194)),
        FCollisionQueryParams(SCENE_QUERY_STAT(YardUnderDoor),false,this));
}
void ACRYardBays::Tick(float Delta)
{
    Super::Tick(Delta);
    if(!HasAuthority()){SetActorTickEnabled(false);return;}
    if(HitLane!=INDEX_NONE)
    {
        const int32 Lane=HitLane;HitLane=INDEX_NONE;
        Travel=Lane==0?1.f:0.f;
        ToRight=Lane==1;Armed=false;
        RepairLift=2.f;RepairDelay=16.f;
        PoseDoors();ForceNetUpdate();
        Scatter(Lane,HitDirection);
        UE_LOG(LogTemp,Display,TEXT("CR_YARD_SHUTTER broken lane=%d"),Lane);
        return;
    }
    if(RepairLift>0.f)
    {
        RepairDelay-=Delta;
        if(RepairDelay>0.f||!LaneClear(Travel>.5f?-330.:330.))return;
        RepairLift=FMath::Max(0.f,FMath::Min(RepairLift,1.f)-Delta*.8f);
        PoseDoors();
        if(RepairLift==0.f)ForceNetUpdate();
        return;
    }
    // Open lane alternates only after a car has passed the beam. The
    // counterweight pauses whenever the closing leaf has someone below.
    bool Occupied=false;
    const double Lane=ToRight?-330.:330.;
    for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)
    {
        const FVector P=GetActorTransform().InverseTransformPosition(It->GetActorLocation());
        if(FMath::Abs(P.Y-Lane)>414.||FMath::Abs(P.Z-140.)>275.)continue;
        if(FMath::Abs(P.X)<426.)
        {
            Occupied=true;
            if(FMath::Abs(P.X)<138.&&It->Health>0&&!It->IsPhasing()&&It->GetVelocity().Size2D()>125.)Armed=true;
        }
    }
    if(!Armed||Occupied)return;
    if(!LaneClear(Lane))return;
    Travel=FMath::FInterpConstantTo(Travel,ToRight?1.f:0.f,Delta,1.3f);
    PoseDoors();
    if(Travel==(ToRight?1.f:0.f))
    {
        UE_LOG(LogTemp,Display,TEXT("CR_YARD_BAYS open=%s"),ToRight?TEXT("right"):TEXT("left"));
        Armed=false;ToRight=!ToRight;ForceNetUpdate();
    }
}

#include "CRYardSideTests.inl"
