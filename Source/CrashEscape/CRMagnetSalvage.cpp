#include "CRMagnetSalvage.h"
#include "CRGame.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "CRBombShard.h"
#include "CRBonnetResponse.h"
#include "CRFleetPanelData.h"
#include "CRGameplayExperiments.h"
#include "CRMovingFleetData.h"
#include "CRPanelDebris.h"
#include "CRSalvageLook.h"
#include "CRPhaseEcho.h"
#include "EngineUtils.h"
#include "Misc/Paths.h"
#include "TimerManager.h"

namespace CRMagnetSalvage
{
namespace
{
constexpr int WheelBase=7,SlotCount=11,Capacity=3;
constexpr float ScanTime=2.4f,Interval=.10f,Flight=.35f;
constexpr double Reach=1100.;
const FName ActiveTag(TEXT("CR_MagnetSalvage"));

struct FPart
{
    ECRVehicleKind Kind;
    int32 Slot;
};

// The native wheel order does not match the mechanical mesh indices on
// every chassis. Carry the attached spring with its nearest wheel.
uint32 WheelMask(const CRMovingFleet::FModel& Model,int32 Wheel)
{
    int N=0,Index=INDEX_NONE;
    for(int I=0;I<Model.Count;++I)if(Model.Parts[I].Type==2&&N++==Wheel){Index=I;break;}
    if(Index<0||Index>=32)return 0;
    uint32 Mask=1u<<Index;
    for(int I=0;I<Model.Count&&I<32;++I)if(Model.Parts[I].Type==6)
    {
        int Nearest=INDEX_NONE;
        double Distance=DBL_MAX;
        for(int J=0;J<Model.Count;++J)if(Model.Parts[J].Type==2)
        {
            const double D=FVector::DistSquared2D(Model.Parts[I].Offset,Model.Parts[J].Offset);
            if(D<Distance){Distance=D;Nearest=J;}
        }
        if(Nearest==Index)Mask|=1u<<I;
    }
    return Mask;
}

bool HasPanel(ECRVehicleKind Kind,int Slot)
{
    // Slot 2 on some cars is an intact rear wing. Only an independently
    // detachable front lid (or the separate cut bit) can occupy the hood slot.
    if(Slot==2)return CRBonnetCuts::Find(int32(Kind))||CRBonnetCuts::FindTrim(int32(Kind));
    const auto* Layout=CRFleetPanels::Find(Kind);
    return Layout&&Slot>=0&&Slot<WheelBase&&Layout->Parts[Slot].Path;
}

bool Missing(const ACRVehicle& Car,int Slot)
{
    if(Slot>=WheelBase)return Slot-WheelBase<Car.WheelCount()&&Car.IsMechanicalWheelMissing(Slot-WheelBase);
    if(!HasPanel(Car.Kind,Slot))return false;
    if(Slot==2&&CRBonnetCuts::Find(int32(Car.Kind)))return CRBonnetResponse::Lost(Car);
    return Car.IsPanelDetached(Slot);
}

uint32 Needs(const ACRVehicle& Car)
{
    uint32 Mask=0;
    for(int I=0;I<SlotCount;++I)if(Missing(Car,I))Mask|=1u<<I;
    return Mask;
}

bool CanRepair(const ACRVehicle& Car)
{
    const auto* State=Car.GetWorld()->GetGameState<ACRGameState>();
    return State&&!State->bOver&&!State->bOvertime&&!State->bLobby&&!State->bWaitingForHost&&!State->IsStarting()&&
        Car.HasAuthority()&&Car.Health>0&&!Car.bBombShattered&&Car.HasMechanicalModel()&&
        !Car.IsPhasing()&&!Car.IsTeleporting()&&IsValid(Car.Driver.Get())&&!Car.Driver->bDead&&Car.Driver->Vehicle.Get()==&Car;
}

bool IsDonor(const ACRVehicle& Car)
{
    return !Car.Driver&&!Car.bBombShattered&&Car.Health<=Car.MaxHealth()*.5f&&Car.HasMechanicalModel()&&
        !Car.IsPhasing()&&!Car.IsTeleporting()&&!Car.IsActorBeingDestroyed();
}

// Resolve the authored mesh, never merely a debris tag. A model can be
// destroyed or removed long before the severed pieces are collected.
const FPart* Identify(const UStaticMesh* Mesh)
{
    if(!Mesh)return nullptr;
    static const TMap<FName,FPart> Parts=[]()
    {
        TMap<FName,FPart> Result;
        for(const auto& Model:CRMovingFleet::ActiveModels)
        {
            int32 Slot=WheelBase;
            for(int32 I=0;I<Model.Count;++I)if(Model.Parts[I].Type==2)
                Result.Add(FName(Model.Parts[I].Path),FPart{Model.Kind,Slot++});
            const auto* Panels=CRFleetPanels::Find(Model.Kind);
            if(Panels)for(int32 I=0;I<WheelBase;++I)
                if(HasPanel(Model.Kind,I)&&Panels->Parts[I].Path&&(I!=2||CRBonnetCuts::FindTrim(int32(Model.Kind))))
                    Result.Add(FName(Panels->Parts[I].Path),FPart{Model.Kind,I});
            if(const auto* Cut=CRBonnetCuts::Find(int32(Model.Kind)))
            {
                const FString Path=Cut->Asset(true);
                Result.Add(FName(*(Path+TEXT(".")+FPaths::GetCleanFilename(Path))),FPart{Model.Kind,2});
            }
        }
        return Result;
    }();
    return Parts.Find(FName(*Mesh->GetPathName()));
}

FVector Mount(const ACRVehicle& Car,int32 Slot)
{
    FVector Local;
    if(Slot>=WheelBase)
    {
        Local=Car.PhysicsContact(Slot-WheelBase);
        Local.Z+=40.;
    }
    else if(Slot==2)
    {
        const auto* Cut=CRBonnetCuts::Find(int32(Car.Kind));
        if(!Cut)Cut=CRBonnetCuts::FindTrim(int32(Car.Kind));
        if(!Cut)return Car.GetActorLocation();
        Local=FVector(.5*(Cut->Front+Cut->Rear),0.,.5*(Cut->FrontZ+Cut->RearZ));
    }
    else Local=CRFleetPanels::Find(Car.Kind)->Parts[Slot].Offset;
    return Car.GetActorTransform().TransformPosition(Local);
}

bool TransferSlot(ACRVehicle& Car,int32 Slot,bool Attach)
{
    if(Slot>=WheelBase)
    {
        const auto* Model=CRMovingFleet::Find(Car.Kind);
        const uint32 Mask=Model?WheelMask(*Model,Slot-WheelBase):0;
        if(!Mask)return false;
        if(Attach)
        {
            Car.DetachedMechanical&=~Mask;
            if(Car.PanelWear.IsValidIndex(Slot))Car.PanelWear[Slot]=0;
            Car.WheelTravel[Slot-WheelBase]=0.f;
        }
        else Car.DetachedMechanical|=Mask;
    }
    else if(Slot==2&&CRBonnetCuts::Find(int32(Car.Kind)))
    {
        if(Attach)CRBonnetResponse::Refit(Car);
        else Car.DetachedModules|=CRBonnetResponse::CutDetached;
    }
    else
    {
        if(!HasPanel(Car.Kind,Slot))return false;
        if(Car.PanelWear.Num()<SlotCount)Car.PanelWear.SetNumZeroed(SlotCount);
        Car.PanelWear[Slot]=Attach?0:100;
        if(Attach&&Slot==2)CRBonnetResponse::Refit(Car);
    }
    Car.Refresh();
    Car.ForceNetUpdate();
    return Missing(Car,Slot)!=Attach;
}

struct FCandidate
{
    AActor* Source=nullptr;
    FPart Part{};
    int32 Destination=INDEX_NONE;
    FVector Point=FVector::ZeroVector;
    double Cost=DBL_MAX;
};

FCandidate Find(ACRVehicle& Car,uint32 Wanted)
{
    FCandidate Best;
    UWorld* W=Car.GetWorld();
    const FVector Origin=Car.GetActorLocation();
    const auto Nearby=[&](const FVector& P)
    {
        return FMath::Abs(P.Z-Origin.Z)<375.&&FVector::DistSquared(P,Origin)<=Reach*Reach;
    };
    auto Consider=[&](AActor* Source,FPart Part,const FVector& P,bool FromCar)
    {
        if(!Nearby(P))return;
        int32 Destination=INDEX_NONE;
        if(Part.Slot>=WheelBase)
        {
            double D=DBL_MAX;
            for(int I=WheelBase;I<SlotCount;++I)if(Wanted&(1u<<I))
            {
                const double Score=FVector::DistSquared(P,Mount(Car,I));
                if(Score<D){D=Score;Destination=I;}
            }
        }
        else if(Wanted&(1u<<Part.Slot))Destination=Part.Slot;
        if(Destination==INDEX_NONE)return;
        // A rolling chassis comes first. Prefer a loose piece to dismantling
        // a parked wreck, then the closest source within that category.
        const double Cost=FVector::DistSquared(P,Origin)+Reach*Reach*((FromCar?1.:0.)+(Destination<WheelBase?2.:0.));
        if(Cost>=Best.Cost)return;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(MagnetPartSight),false,&Car);
        Q.AddIgnoredActor(Source);
        FHitResult H;
        if(W->LineTraceSingleByObjectType(H,Origin,P+FVector(0,0,15),FCollisionObjectQueryParams(ECC_WorldStatic),Q))return;
        Best={Source,Part,Destination,P,Cost};
    };
    for(TActorIterator<ACRPanelDebris> It(W);It;++It)
    {
        if(It->bStructural||It->IsActorBeingDestroyed()||!Nearby(It->GetActorLocation()))continue;
        if(const auto* Part=Identify(It->PanelMesh.Get()))Consider(*It,*Part,It->GetActorLocation(),false);
    }
    for(TActorIterator<ACRBombShard> It(W);It;++It)
    {
        if(It->bCharredHull||It->IsActorBeingDestroyed()||!Nearby(It->GetActorLocation()))continue;
        if(const auto* Part=Identify(It->Asset.Get()))Consider(*It,*Part,It->GetActorLocation(),false);
    }
    for(TActorIterator<ACRVehicle> It(W);It;++It)
    {
        if(*It==&Car||!IsDonor(**It)||FVector::DistSquared(Origin,It->GetActorLocation())>FMath::Square(Reach+500.))continue;
        for(int I=0;I<SlotCount;++I)
        {
            if(I<WheelBase)
            {
                if(!(Wanted&(1u<<I))||!HasPanel(It->Kind,I)||!CRGameplay::Enabled(W,CRGameplay::PanelDamage))continue;
            }
            else if(!(Wanted>>WheelBase)||I-WheelBase>=It->WheelCount())continue;
            if(!Missing(**It,I))Consider(*It,{It->Kind,I},Mount(**It,I),true);
        }
    }
    return Best;
}

// Timers are owned by this single activation. No world tick, persistent
// registry or controller pointers survive a level change.
struct FPulse : TSharedFromThis<FPulse>
{
    TWeakObjectPtr<ACRVehicle> Target;
    TWeakObjectPtr<ACRDriver> Driver;
    ECRVehicleKind Kind=ECRVehicleKind::Count;
    float Until=0.f;
    int32 Sent=0;
    uint32 InFlight=0;

    bool Valid() const
    {
        return Target.IsValid()&&Driver.IsValid()&&Target->Driver.Get()==Driver.Get()&&
            Target->Kind==Kind&&CanRepair(*Target.Get());
    }
    void Notice(const FString& Text,float Seconds)
    {
        Driver->PickupNotice=Text;
        Driver->PickupNoticeUntil=Driver->GetWorld()->GetTimeSeconds()+Seconds;
        Driver->ForceNetUpdate();
    }
    void Land(int32 Slot)
    {
        InFlight&=~(1u<<Slot);
        if(!Valid()||!Missing(*Target.Get(),Slot))return;
        auto& Car=*Target.Get();
        if(!TransferSlot(Car,Slot,true))return;
        const float Old=Car.Health;
        const float Fraction=Slot>=WheelBase?.04f:Slot==2?.025f:.02f;
        Car.Health=FMath::Min(Car.MaxHealth(),Old+Fraction*Car.MaxHealth());
        Car.ForceNetUpdate();
        const TCHAR* Label=Slot>=WheelBase?TEXT("Колесо"):Slot==2?TEXT("Капот"):Slot<2?TEXT("Бампер"):TEXT("Боковая панель");
        const int Delta=FMath::RoundToInt(Car.Health)-FMath::RoundToInt(Old);
        Notice(Delta?FString::Printf(TEXT("Магнит · %s · +%d прочности"),Label,Delta):
            FString::Printf(TEXT("Магнит · %s на месте"),Label),1.8f);
    }
    bool StartPart(const FCandidate& Piece)
    {
        if(auto* Donor=Cast<ACRVehicle>(Piece.Source))
        {
            if(!IsDonor(*Donor)||Missing(*Donor,Piece.Part.Slot)||!TransferSlot(*Donor,Piece.Part.Slot,false))return false;
            Target->MagnetFeedback(Donor);
        }
        else
        {
            // Reserve synchronously on the server. Another pulse in this
            // same frame cannot see an item that is already flying.
            if(!IsValid(Piece.Source)||Piece.Source->IsActorBeingDestroyed()||!Piece.Source->Destroy())return false;
        }
        ++Sent;
        const int32 Slot=Piece.Destination;
        InFlight|=1u<<Slot;
        CRSalvageLook::Install(*Target.Get(),Slot,Piece.Part.Kind,Piece.Part.Slot,Piece.Point);
        FTimerHandle Handle;
        Target->GetWorldTimerManager().SetTimer(Handle,FTimerDelegate::CreateLambda(
            [Self=AsShared(),Slot](){Self->Land(Slot);}),Flight,false);
        return true;
    }
    void Search()
    {
        if(!Valid())
        {
            if(Target.IsValid())Target->Tags.Remove(ActiveTag);
            return;
        }
        const float Now=Target->GetWorld()->GetTimeSeconds();
        const uint32 Wanted=Needs(*Target.Get())&~InFlight;
        const bool Searching=Sent<Capacity&&Wanted&&Now<Until;
        if(!Searching&&!InFlight)
        {
            Target->Tags.Remove(ActiveTag);
            if(!Sent)Notice(TEXT("Магнит · Подходящих деталей рядом нет"),1.5f);
            return;
        }
        if(Searching)
        {
            const FCandidate Next=Find(*Target.Get(),Wanted);
            if(Next.Source)StartPart(Next);
        }
        FTimerHandle Handle;
        Target->GetWorldTimerManager().SetTimer(Handle,FTimerDelegate::CreateLambda(
            [Self=AsShared()](){Self->Search();}),Interval,false);
    }
};
}

bool Reusable(const AActor& Piece)
{
    if(const auto* Panel=Cast<ACRPanelDebris>(&Piece))
        return !Panel->bStructural&&Identify(Panel->PanelMesh.Get())!=nullptr;
    if(const auto* Shard=Cast<ACRBombShard>(&Piece))
        return !Shard->bCharredHull&&Identify(Shard->Asset.Get())!=nullptr;
    return false;
}

bool Activate(ACRVehicle& Target,bool AllowSearch)
{
    if(!CanRepair(Target)||Target.ActorHasTag(ActiveTag))return false;
    const uint32 Wanted=Needs(Target);
    if(!Wanted)return false;
    auto Pulse=MakeShared<FPulse>();
    Pulse->Target=&Target;
    Pulse->Driver=Target.Driver.Get();
    Pulse->Kind=Target.Kind;
    Pulse->Until=Target.GetWorld()->GetTimeSeconds()+ScanTime;
    if(!AllowSearch)
    {
        const FCandidate First=Find(Target,Wanted);
        if(!First.Source||!Pulse->StartPart(First))return false;
    }
    Target.Tags.AddUnique(ActiveTag);
    Pulse->Notice(TEXT("Магнит · Поиск запчастей"),ScanTime);
    Pulse->Search();
    return true;
}
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRMagnetSalvageTest,"CrashEscape.Gameplay.MagnetSalvage",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRMagnetSalvageTest::RunTest(const FString&)
{
    using namespace CRMagnetSalvage;
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
    State->StartTime=-10.f;State->EndTime=1000.f;
    W->BeginPlay();State->HandleBeginPlay();
    FActorSpawnParameters S;S.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Ground=W->SpawnActor<AActor>();
    auto* Floor=NewObject<UBoxComponent>(Ground);
    Ground->SetRootComponent(Floor);
    Floor->SetBoxExtent(FVector(8000,8000,20));Floor->SetWorldLocation({0,0,-20});
    Floor->SetCollisionProfileName(TEXT("BlockAll"));Floor->SetMobility(EComponentMobility::Static);Floor->RegisterComponent();
    auto Make=[&](ECRVehicleKind Kind,double Y)
    {
        auto* Car=W->SpawnActor<ACRVehicle>(FVector(0,Y,115),FRotator::ZeroRotator,S);
        Car->Configure(Kind);Car->ParkOnGround();
        return Car;
    };
    auto Tick=[&](int Count)
    {
        for(int I=0;I<Count;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60.f);}
    };
    auto* Car=Make(ECRVehicleKind::Muscle,0);
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        Car->Configure(Model.Kind);
        const uint32 Wheels=WheelMask(Model,0);
        TestTrue(TEXT("First native slot has a mechanical assembly"),Wheels!=0);
        Car->DetachedMechanical|=Wheels;
        TestTrue(TEXT("Missing wheel is detected on every playable car"),Missing(*Car,7));
        TestTrue(TEXT("Refit replaces the wheel and its own spring"),TransferSlot(*Car,7,true)&&!Car->DetachedMechanical);
        if(CRBonnetCuts::Find(int32(Model.Kind)))
        {
            Car->DetachedModules|=CRBonnetResponse::CutDetached;
            Car->PanelWear[2]=91;
            TestTrue(TEXT("Original rear wing is independent of the replacement hood"),
                Missing(*Car,2)&&TransferSlot(*Car,2,true)&&Car->PanelWear[2]==91);
        }
    }
    Car->Configure(ECRVehicleKind::Ricochet);
    Car->ParkOnGround();
    auto* Driver=W->SpawnActor<ACRDriver>(Car->GetActorLocation()+FVector(0,-270,55),FRotator::ZeroRotator,S);
    TestTrue(TEXT("Receiver is occupied"),Driver->Enter(Car));
    auto* Spare=Make(ECRVehicleKind::Hornet,730.);
    auto* Rival=Make(ECRVehicleKind::Muscle,-740.);
    auto* Other=W->SpawnActor<ACRDriver>(Rival->GetActorLocation()+FVector(0,-270,55),FRotator::ZeroRotator,S);
    TestTrue(TEXT("Rival is occupied"),Other->Enter(Rival));
    Rival->Health=Rival->MaxHealth()*.3f;
    Car->Health=Car->MaxHealth()*.4f;
    Car->PanelWear[7]=85;
    Car->PanelWear[8]=37;
    const auto* Model=CRMovingFleet::Find(Car->Kind);
    Car->DetachedMechanical=WheelMask(*Model,0);
    Car->Refresh();
    const float Initial=Car->Health,Maximum=Car->MaxHealth(),Speed=Car->MechanicalSpeedMultiplier();
    TestFalse(TEXT("No parts are taken from a roadworthy spare or a live opponent"),Activate(*Car,false));
    auto* Piece=W->SpawnActor<ACRPanelDebris>(FVector(-405,260,100),FRotator::ZeroRotator,S);
    Piece->LaunchPanel(Spare->MechanicalParts[1]->GetStaticMesh(),FVector::ZeroVector);
    Driver->HeldAbility=ECRPickupKind::Magnet;
    Driver->ActivateAbilitySlot(0,FVector(-2000,0,100));
    TestTrue(TEXT("Real orb consumes exactly one loose wheel"),Driver->HeldAbility==ECRPickupKind::None&&!IsValid(Piece));
    TestTrue(TEXT("Health and steering wait for arrival"),Car->Health==Initial&&Missing(*Car,7));
    Tick(30);
    TestTrue(TEXT("Wheel restores driving and only the affected suspension"),Car->MechanicalSpeedMultiplier()>Speed&&
        !Car->IsMechanicalWheelMissing(0)&&Car->PanelWear[7]==0&&Car->PanelWear[8]==37);
    TestTrue(TEXT("Limited repair does not raise maximum health"),Car->Health>Initial&&Car->Health<Initial+Maximum*.05f&&
        Car->MaxHealth()==Maximum&&Spare->DetachedMechanical==0&&Rival->DetachedMechanical==0);
    TestFalse(TEXT("Existing parts are not replaced twice"),Activate(*Car));
    Car->DetachedModules|=CRBonnetResponse::CutDetached;
    Car->Health=Maximum-1.f;
    Car->Refresh();
    Spare->Health=Spare->MaxHealth()*.4f;
    State->bOvertime=true;
    TestFalse(TEXT("Final-zone repair rule is retained"),Activate(*Car));
    State->bOvertime=false;
    TestTrue(TEXT("An unoccupied half-wreck can supply its hood"),Activate(*Car,false));
    TestTrue(TEXT("Hood leaves the donor before arrival"),Missing(*Spare,2)&&Missing(*Car,2));
    Tick(30);
    TestTrue(TEXT("Hood is mounted once and health is capped"),Missing(*Spare,2)&&!Missing(*Car,2)&&Car->Health==Maximum);
    auto Visible=[&]()
    {
        int32 Count=0;
        TInlineComponentArray<UStaticMeshComponent*> Meshes(Car);
        for(auto* M:Meshes)
            if(M->ComponentHasTag(TEXT("CR_MagneticPart"))&&M->IsVisible()&&!M->bHiddenInGame)++Count;
        return Count;
    };
    TestEqual(TEXT("Two visible donor finishes after a clean last part"),Visible(),2);
    TestTrue(TEXT("Repaired car can enter phase"),Car->PhaseEcho->Activate());
    Tick(4);
    TestEqual(TEXT("Nothing of the donors remains in phase"),Visible(),0);
    Tick(157);
    TestEqual(TEXT("Both donor parts return after phase"),Visible(),2);
    Car->RepairAtGarage();Tick(3);
    TestEqual(TEXT("Garage restores the native vehicle"),Visible(),0);
    TestFalse(TEXT("Garage releases the split bonnet skin"),Car->ActorHasTag(TEXT("CR_MagnetBonnet")));
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    return true;
}
#endif

