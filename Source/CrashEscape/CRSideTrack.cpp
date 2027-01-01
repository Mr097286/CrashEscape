#include "CRSideTrack.h"
#include "CRGame.h"
#include "CRDoorSkin.h"
#include "CRDentZones.h"
#include "CRMovingFleetData.h"
#include "CRGameplayExperiments.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"

namespace
{
bool CanTrackSide(const ACRVehicle& Car,const ACRVehicle& Other)
{
    if(&Car==&Other||!Car.HasAuthority()||Car.Health<=0.f||Other.Health<=0.f||
        Car.IsPhasing()||Other.IsPhasing()||Car.IsTeleporting()||Other.IsTeleporting()||
        !Car.HasMechanicalModel()||!Other.HasMechanicalModel()||Car.bBombShattered||Other.bBombShattered||
        !CRGameplay::Enabled(Car.GetWorld(),CRGameplay::PanelDamage))return false;
    const auto* S=Car.GetWorld()->GetGameState<ACRGameState>();
    const float Now=S?S->GetServerWorldTimeSeconds():Car.GetWorld()->GetTimeSeconds();
    return Now>=Car.ShieldUntil&&Now>=Other.ShieldUntil;
}

float PackedSidePoint(const FVector& P)
{
    const int32 X=FMath::Clamp(FMath::RoundToInt(P.X*4.)+512,0,1023);
    // The tall van's belt is higher than 64 cm. The material decodes
    // the entire quotient, so use ten bits for each axis.
    const int32 Z=FMath::Clamp(FMath::RoundToInt(P.Z*4.)+256,0,1023);
    return float(1+X+Z*1024);
}
}

UCRSideTrack::UCRSideTrack()
{
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.bStartWithTickEnabled=false;
    PrimaryComponentTick.TickGroup=TG_PostPhysics;
    SetIsReplicatedByDefault(true);
}

void UCRSideTrack::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UCRSideTrack,Positive);
    DOREPLIFETIME(UCRSideTrack,Negative);
    DOREPLIFETIME(UCRSideTrack,HookAt);
    DOREPLIFETIME(UCRSideTrack,HookSide);
}

void UCRSideTrack::Touch(ACRVehicle& Car,ACRVehicle& Other,const FVector& Point,const FVector& Out,const FVector& Relative)
{
    if(!CanTrackSide(Car,Other)||Point.ContainsNaN()||Out.ContainsNaN()||Relative.ContainsNaN())return;
    const FTransform& Frame=Car.GetActorTransform();
    const FVector Normal=Out.GetSafeNormal();
    const FVector N=Frame.InverseTransformVectorNoScale(Normal);
    if(FMath::Abs(N.Y)<.68||FMath::Abs(N.Z)>.4)return;
    const FVector Slide=Frame.InverseTransformVectorNoScale(FVector::VectorPlaneProject(Relative,Normal));
    if(FMath::Abs(Slide.X)<90.)return;
    const int32 Index=N.Y>0.?0:1;
    const double Sign=Index==0?1.:-1.;
    const auto Skin=CRDoor::DoorSkin(Car.Kind);
    const FVector P=Frame.InverseTransformPosition(Point);
    if(Skin.Width<=0.||P.Y*Sign<Skin.Width*.43||P.X<Skin.Rear-44.||P.X>Skin.Front+44.)return;
    auto* Track=Car.FindComponentByClass<UCRSideTrack>();
    if(Track&&Track->Active[Index].Other.Get()==&Other)
    {
        // A manifold may report several corners and both chassis callbacks.
        // Keep the original material point fixed on the opposing bumper.
        Track->Follow(Car,Index);
        return;
    }
    if(!Other.MechanicalParts.IsValidIndex(0)||!Other.MechanicalParts[0]||
        !Other.MechanicalParts[0]->GetStaticMesh())return;
    const auto Zones=CRDentZones::ForVehicle(Other,*Other.MechanicalParts[0]);
    const FVector OnOther=Other.GetActorTransform().InverseTransformPosition(Point);
    const double Across=Frame.InverseTransformVectorNoScale(Other.GetActorForwardVector()).Y;
    const bool Front=FMath::Abs(Across)>.4?Sign*Across<0.:OnOther.X>=0.;
    const FBox& Face=Front?Zones.FrontBumper:Zones.RearBumper;
    if(!Face.IsValid||Other.IsPanelDetached(Front?0:1))return;
    FVector Pin=Face.GetClosestPointTo(OnOther);
    if(FVector::DistSquared2D(Pin,OnOther)>FMath::Square(66.))return;
    // The top corner of a collision box can be above the window. Use the
    // actual bumper strip and keep the streak on the painted sheet.
    Pin.Z=Face.GetCenter().Z+FMath::Min(10.,Face.GetExtent().Z*.55);
    const FVector B=Frame.InverseTransformPosition(Other.GetActorTransform().TransformPosition(Pin));
    if(B.Z<Skin.SillZ-45.||B.Z>Skin.BeltZ+25.)return;
    if(!Track)
    {
        Track=NewObject<UCRSideTrack>(&Car);
        Track->RegisterComponent();
    }
    auto& T=Track->Active[Index];
    T=FContact{};
    T.Other=&Other;T.Bumper=Front?0:1;
    T.Anchor=Pin;T.Origin=T.Last=B;
    T.First=T.Low=T.High=FVector(FMath::Clamp(B.X,Skin.Rear,Skin.Front),Sign*Skin.Width,
        FMath::Clamp(B.Z+5.,Skin.SillZ+6.,Skin.BeltZ-6.));
    T.LastMotion=Car.GetWorld()->GetTimeSeconds();
    Track->SetComponentTickEnabled(true);
}

float UCRSideTrack::ReleasePull(double Side) const
{
    if(HookSide*Side<=0.)return 0.f;
    const auto* State=GetWorld()->GetGameState<ACRGameState>();
    const float Age=(State?State->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds())-HookAt;
    if(Age<0.f||Age>=.42f)return 0.f;
    return FMath::SmoothStep(0.f,.09f,Age)*(1.f-FMath::SmoothStep(.09f,.42f,Age));
}

void UCRSideTrack::Follow(ACRVehicle& Car,int32 SideIndex)
{
    auto& T=Active[SideIndex];
    const auto* Other=T.Other.Get();
    const float Now=Car.GetWorld()->GetTimeSeconds();
    if(!Other||!CanTrackSide(Car,*Other)||Other->IsPanelDetached(T.Bumper)||Now-T.LastMotion>.18f)
    {T.Other.Reset();return;}
    const auto Skin=CRDoor::DoorSkin(Car.Kind);
    const FVector Pin=Car.GetActorTransform().InverseTransformPosition(
        Other->GetActorTransform().TransformPosition(T.Anchor));
    const FVector Move=Pin-T.Origin;
    const double Sign=SideIndex==0?1.:-1.;
    // A sliding bumper can catch a crumpled rear seam as the cars separate.
    // Trigger once on an actual outward crossing, never from time alone.
    // The open buggy has no latch. Its sill still carries a paint stroke.
    const bool HasLatch=Skin.Width>0.&&Car.Kind!=ECRVehicleKind::Klin;
    const bool PassedSeam=Pin.X<Skin.Rear-1.&&T.Last.X>=Skin.Rear-1.;
    if(HasLatch&&T.Started&&(Sign*Move.Y>2.5||PassedSeam)&&Sign*Move.Y<45.&&Sign*Move.Y>=-48.
        &&FMath::Abs(Move.Z)<20.&&FMath::Abs(Pin.X-T.Last.X)<75.
        &&T.Low.X<=Skin.Rear+23.&&T.High.X-T.Low.X>10.&&Car.Dents.ContainsByPredicate([&](const FCRDent& D){
            return D.Point.Y*Sign>0.&&D.Push.Y*Sign< -8.&&D.Point.X>=Skin.Rear-5.&&
                D.Point.X<=Skin.Rear+(Skin.Front-Skin.Rear)*.75&&D.Point.Z>=Skin.SillZ-2.&&D.Point.Z<Skin.BeltZ;}))
    {
        const auto* State=Car.GetWorld()->GetGameState<ACRGameState>();
        HookAt=State?State->GetServerWorldTimeSeconds():Now;
        HookSide=Sign>0?1:-1;
        Car.ForceNetUpdate();
        if(PassedSeam)T.Other.Reset();
        if(FParse::Param(FCommandLine::Get(),TEXT("CRDoorVariants")))
            UE_LOG(LogTemp,Display,TEXT("CR_DOOR_HOOK kind=%d side=%d"),int32(Car.Kind),int32(HookSide));
    }
    if(Pin.ContainsNaN()||Skin.Width<=0.||Sign*Move.Y>2.5||Sign*Move.Y< -48.||
        FMath::Abs(Move.Z)>32.||FMath::Abs(Pin.X-T.Last.X)>120.)
    {T.Other.Reset();return;}
    if(FMath::Abs(Pin.X-T.Last.X)<.125)return;
    T.Last=Pin;T.LastMotion=Now;
    if(Sign*Move.Y>1.)return;
    const FVector Sample(FMath::Clamp(Pin.X,Skin.Rear,Skin.Front),T.First.Y,
        FMath::Clamp(T.First.Z+FMath::Clamp(Move.Z,-.42*FMath::Abs(Move.X),.42*FMath::Abs(Move.X)),Skin.SillZ+6.,Skin.BeltZ-6.));
    // When slip reverses, extend the opposite end. Previously exposed
    // paint does not disappear as the bumper passes over it a second time.
    if(Sample.X<T.Low.X)T.Low=Sample;
    else if(Sample.X>T.High.X)T.High=Sample;
    else return;
    if(T.High.X-T.Low.X<5.)return;
    const bool First=!T.Started;
    if(First){T.Reverse=Sample.X<T.First.X;T.Started=true;}
    auto& Stroke=SideIndex==0?Positive:Negative;
    Stroke.Start=T.Reverse?T.High:T.Low;
    Stroke.End=T.Reverse?T.Low:T.High;
    Upload(Car);
    if(First)Car.ForceNetUpdate();
    static const bool LogTracks=FParse::Param(FCommandLine::Get(),TEXT("CRDoorVariants"))||
        FParse::Param(FCommandLine::Get(),TEXT("CRDoorTracks"));
    if(LogTracks)UE_LOG(LogTemp,Display,TEXT("SIDE_TRACK kind=%d side=%d length=%.2f start=%.2f,%.2f end=%.2f,%.2f"),
        int32(Car.Kind),SideIndex==0?1:-1,FVector::Dist(Stroke.Start,Stroke.End),
        Stroke.Start.X,Stroke.Start.Z,Stroke.End.X,Stroke.End.Z);
}

void UCRSideTrack::TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime,TickType,TickFunction);
    auto* Car=Cast<ACRVehicle>(GetOwner());
    if(Car&&Car->HasAuthority())
        for(int32 I=0;I<2;++I)if(Active[I].Other.IsValid())Follow(*Car,I);
    if(!Active[0].Other.IsValid()&&!Active[1].Other.IsValid())SetComponentTickEnabled(false);
}

void UCRSideTrack::OnRep_Tracks()
{
    if(auto* Car=Cast<ACRVehicle>(GetOwner()))Upload(*Car);
}

void UCRSideTrack::Clear(ACRVehicle& Car)
{
    if(auto* T=Car.FindComponentByClass<UCRSideTrack>())
    {
        T->SetComponentTickEnabled(false);
        for(auto& C:T->Active)C=FContact{};
        T->Positive=FCRSideStroke{};T->Negative=FCRSideStroke{};T->HookAt=-100.f;T->HookSide=0;
        T->Upload(Car);
        if(Car.HasAuthority())Car.ForceNetUpdate();
    }
}

void UCRSideTrack::Refresh(ACRVehicle& Car)
{
    if(auto* T=Car.FindComponentByClass<UCRSideTrack>())T->Upload(Car);
}

void UCRSideTrack::Upload(ACRVehicle& Car) const
{
    if(Car.GetNetMode()==NM_DedicatedServer)return;
    auto Write=[&](UStaticMeshComponent* Mesh)
    {
        if(!Mesh||!Mesh->GetStaticMesh())return;
        const FTransform ToMesh=Car.GetActorTransform().GetRelativeTransform(Mesh->GetComponentTransform());
        float Data[4]={};
        auto Put=[&](const FCRSideStroke& Mark,int32 Index)
        {
            if(Mark.Start==Mark.End)return;
            Data[Index]=PackedSidePoint(ToMesh.TransformPosition(Mark.Start));
            Data[Index+1]=PackedSidePoint(ToMesh.TransformPosition(Mark.End));
        };
        Put(Positive,0);Put(Negative,2);
        Mesh->SetCustomPrimitiveDataFloatArray(32,MakeConstArrayView(Data));
    };
    if(Car.HasMechanicalModel())
        if(const auto* M=CRMovingFleet::Find(Car.Kind))
            for(int32 I=0;I<M->Count;++I)
                if(M->Parts[I].Type==0&&Car.MechanicalParts.IsValidIndex(I))Write(Car.MechanicalParts[I]);
    if(Car.FleetPanels.IsValidIndex(7))Write(Car.FleetPanels[7]);
    static const FName BodyTag(TEXT("CR_LiftBody"));
    Write(Car.FindComponentByTag<UStaticMeshComponent>(BodyTag));
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRSideTrackTest,"CrashEscape.Damage.SideTrack",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FCRSideTrackTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
    State->StartTime=-10.f;State->EndTime=10000.f;State->GameplayFeatures=CRGameplay::All;
    W->BeginPlay();State->HandleBeginPlay();
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Other=W->SpawnActor<ACRVehicle>(FVector(0,800,400),FRotator::ZeroRotator,Spawn);
    Other->Configure(ECRVehicleKind::Hornet);
    const auto Face=CRDentZones::ForVehicle(*Other,*Other->MechanicalParts[0]).FrontBumper;
    int32 Models=0;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        const FString Id=FString::Printf(TEXT("TRACK kind=%d "),int32(Model.Kind));
        auto* Car=W->SpawnActor<ACRVehicle>(FVector(0,0,400),FRotator::ZeroRotator,Spawn);
        Car->Configure(Model.Kind);
        const auto Skin=CRDoor::DoorSkin(Model.Kind);
        if(!TestTrue(Id+TEXT("body and door"),Car->HasMechanicalModel()&&Skin.Width>0.))
        {Car->Destroy();continue;}
        ++Models;
        const float HP=Car->Health;
        auto Length=[](const UStaticMeshComponent* Body,int32 Index)
        {
            const auto& Data=Body->GetCustomPrimitiveData().Data;
            if(!Data.IsValidIndex(Index+1)||Data[Index]==0.f||Data[Index+1]==0.f)return 0.;
            const int32 X0=(int32(Data[Index])-1)&1023,X1=(int32(Data[Index+1])-1)&1023;
            return .25*FMath::Abs(X1-X0);
        };
        for(int Sign:{1,-1})
        {
            const int32 Base=Sign>0?32:34;
            const FVector Normal(0,Sign,0);
            const FRotator Facing(0,-90*Sign,0);
            const FVector Center((Skin.Rear+Skin.Front)*.5,Sign*Skin.Width,Skin.Height);
            const FVector Pin=Car->GetActorTransform().TransformPosition(Center);
            const FVector Relative(600*Sign,-300*Sign,0);
            auto Place=[&](double X,double Gap)
            {
                const FVector Target=Car->GetActorTransform().TransformPosition(Center+FVector(Sign*X,Sign*Gap,0));
                Other->SetActorLocationAndRotation(Target-Facing.RotateVector(Face.GetCenter()*Other->GetActorScale3D()),
                    Facing,false,nullptr,ETeleportType::TeleportPhysics);
            };
            auto Sample=[&](){return Length(Car->MechanicalParts[0],Base);};
            Place(0.,0.);
            UCRSideTrack::Touch(*Car,*Other,Pin,Normal,-Normal*1600.);
            Car->ShieldUntil=100.f;
            UCRSideTrack::Touch(*Car,*Other,Pin,Normal,Relative);
            Car->ShieldUntil=0.f;
            TestTrue(Id+TEXT("no straight or protected swipe"),Sample()==0.&&
                (Sign<0||!Car->FindComponentByClass<UCRSideTrack>()));
            UCRSideTrack::Touch(*Car,*Other,Pin,Normal,Relative);
            auto* Track=Car->FindComponentByClass<UCRSideTrack>();
            if(!TestNotNull(Id+TEXT("server tracks contact"),Track))break;
            auto Move=[&](double X,double Gap=0.)
            {
                Place(X,Gap);
                Track->TickComponent(.016f,LEVELTICK_All,nullptr);
            };
            Move(3.);
            TestTrue(Id+TEXT("no invented minimum streak"),Sample()==0.);
            Move(8.);
            const double First=Sample();
            UCRSideTrack::Touch(*Car,*Other,Pin,Normal,Relative);
            TestTrue(Id+TEXT("one advancing mark despite duplicate contact"),First>=7.&&First<=9.&&Sample()==First);
            Move(20.);
            const double Full=Sample();
            TestTrue(Id+TEXT("grows with actual relative motion"),Full>First+9.);
            Move(12.);
            TestTrue(Id+TEXT("retrace preserves paint loss"),Sample()==Full);
            Move(-6.);
            const double Reversed=Sample();
            TestTrue(Id+TEXT("reverse extends opposite end"),Reversed>Full+4.);
            Move(-15.,12.);Move(-25.);
            TestTrue(Id+TEXT("separation ends the stroke"),Sample()==Reversed&&!Track->IsComponentTickEnabled());
            TestTrue(Id+TEXT("clean door cannot hook"),Track->HookSide==0||Track->HookSide==-Sign);
            FCRDent Prior;
            Prior.Point=FVector(Skin.Rear+8.,Sign*Skin.Width,Skin.Height);
            Prior.Push=FVector(0.,-Sign*14.,0.);
            Car->Dents.Add(Prior);
            Car->RefreshDents();
            Car->AdvanceDentAnimation(.5f);
            Place(0.,0.);
            UCRSideTrack::Touch(*Car,*Other,Pin,Normal,Relative);
            const double Reach=Sign*(Skin.Rear+6.-Center.X);
            Move(Reach);
            Move(Reach,9.);
            const int32 Expected=Model.Kind==ECRVehicleKind::Klin?0:Sign;
            TestEqual(Id+TEXT("only a crumpled door can catch on separation"),int32(Track->HookSide),Expected);
            TestTrue(Id+TEXT("hook costs no HP and never adds dents"),Car->Health==HP&&Car->Dents.Num()==1);
            // Inspect the material, not just the replicated release event.
            auto LipOffset=[&]()
            {
                const auto* Body=Car->MechanicalParts[0].Get();
                const auto& Data=Body->GetCustomPrimitiveData().Data;
                const auto Local=Body->GetComponentTransform().GetRelativeTransform(Car->GetActorTransform());
                double Peak=0.;
                for(int32 I=1;I<Car->DentMotionCount;++I)
                {
                    const int32 J=I*8+4;
                    if(!Data.IsValidIndex(J+2))continue;
                    const FVector Shown=Local.TransformVector(FVector(Data[J],Data[J+1],Data[J+2]));
                    Peak=FMath::Max(Peak,Sign*(Shown.Y-Car->DentMotion[I].Target.Y));
                }
                return Peak;
            };
            Track->HookAt-=.09f;
            CRDoor::UpdateFlex(*Car,.05f,Car->GetVelocity());
            const double Pulled=LipOffset();
            TestTrue(Id+TEXT("only a real door flexes outward on release"),Expected?Pulled>1.:Pulled<.01);
            Track->HookAt-=.5f;
            CRDoor::UpdateFlex(*Car,.6f,Car->GetVelocity());
            TestTrue(Id+TEXT("edge returns to permanent dent"),LipOffset()<.05);
            const double Upper=Skin.BeltZ-6.;
            const int32 Encoded=int32(PackedSidePoint(FVector(0.,0.,Upper)))-1;
            TestTrue(Id+TEXT("paint height fits the door"),FMath::Abs(((Encoded>>10)-256)*.25-Upper)<.13);
            Car->Dents.Reset();
            Car->RefreshDents();
        }
        Car->RefreshFleetPanels(true);UCRSideTrack::Refresh(*Car);
        TestTrue(Id+TEXT("both sides persist, paint does not damage"),Length(Car->MechanicalParts[0],32)>0.&&
            Length(Car->MechanicalParts[0],34)>0.&&Car->Dents.IsEmpty()&&Car->Health==HP);
        if(Car->FleetPanels[7]->GetStaticMesh())
            TestTrue(Id+TEXT("detachable body also receives both strokes"),
                Length(Car->FleetPanels[7],32)>0.&&Length(Car->FleetPanels[7],34)>0.);
        Car->RepairAtGarage();
        TestTrue(Id+TEXT("repair resets the snag"),!Car->FindComponentByClass<UCRSideTrack>()||
            Car->FindComponentByClass<UCRSideTrack>()->HookSide==0);
        TestTrue(Id+TEXT("repair clears both sides"),Length(Car->MechanicalParts[0],32)==0.&&
            Length(Car->MechanicalParts[0],34)==0.);
        Car->Destroy();
    }
    TestEqual(TEXT("All playable models"),Models,19);
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    return true;
}
#endif
