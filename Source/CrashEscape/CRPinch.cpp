#include "CRPinch.h"
#include "CRGame.h"
#include "CRDestructibleProp.h"
#include "CRImpactLoad.h"
#include "CRMovingFleetData.h"
#include "CRTrio.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"

namespace CRPinch
{
TOptional<FVector> Apply(ACRVehicle& Car,const FVector& WorldPoint,float Sheet,const FVector* RecentWallLocal)
{
    const auto* Load=CRImpactLoad::For(Car);
    if(!Load||!IsValid(Load->Across)||Load->Across==&Car||Sheet<=6.f||
        Load->ClosingSpeed<=900.f||FMath::Abs(Load->Inward.Z)>.4||
        Car.GetActorUpVector().Z<.72||!Car.Collision||!Car.HasAuthority())return {};
    const auto& Other=*Load->Across;
    UWorld* W=Car.GetWorld();
    if(!W||Other.GetWorld()!=W||Other.IsPhasing()||Other.IsTeleporting()||
        W->GetTimeSeconds()<FMath::Max(Car.ShieldUntil,Other.ShieldUntil)||
        CRTrio::Allied(Car.Driver,Other.Driver))return {};

    const auto Pose=Car.GetActorTransform();
    const FVector Strike=Pose.InverseTransformPosition(WorldPoint);
    const FVector Force=Load->Inward.GetSafeNormal2D();
    // Reject a strike on a top surface and one already on the backing side.
    if((Strike|Force)>-20.)return {};
    const FVector Travel=Pose.TransformVectorNoScale(Force);
    if(FMath::Abs(Travel.Z)>.42)return {};
    const auto BodyType=Car.Collision->GetCollisionObjectType();
    FCollisionResponseParams StaticOnly(ECR_Ignore),BodyOnly(ECR_Ignore);
    StaticOnly.CollisionResponse.SetResponse(ECC_WorldStatic,ECR_Block);
    BodyOnly.CollisionResponse.SetResponse(BodyType,ECR_Block);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(CRPinchWall),false,&Car);
    Query.AddIgnoredActor(&Other);
    if(!Car.GroundedWheels)
    {
        // Parked cars have no wheel samples. A car clearing a jump, even
        // close to a tall wall, is not trapped on a supporting surface.
        FHitResult Ground;
        const FVector Centre=Pose.GetLocation();
        const double Reach=Car.WheelBottom()*FMath::Abs(Pose.GetScale3D().Z)+21.;
        if(!W->LineTraceSingleByChannel(Ground,Centre,Centre-FVector::UpVector*Reach,BodyType,Query,StaticOnly)||
            Ground.bStartPenetrating||Ground.ImpactNormal.Z<.62||!Ground.GetComponent()||
            !Ground.GetComponent()->IsPhysicsCollisionEnabled())return {};
    }
    const auto* Fleet=CRMovingFleet::Find(Car.Kind);
    const FVector E=Fleet?Fleet->Extent:Car.Collision->GetUnscaledBoxExtent();
    const bool Side=FMath::Abs(Force.Y)>FMath::Abs(Force.X);
    const int Along=Side?1:0,Across=1-Along;
    const double Sign=FMath::Sign(Force[Along]);
    const double Span=E[Across];
    const double Shift=Force[Across]*(Sign*E[Along]-Strike[Along])/Force[Along];
    const double Aim=FMath::Clamp(Strike[Across]+Shift,-Span*.8,Span*.8);
    FCollisionQueryParams BodyQuery(SCENE_QUERY_STAT(CRPinchSkin),false,&Other);
    FVector Contact=FVector::ZeroVector,Reaction=FVector::ZeroVector;
    double Best=0.;
    const auto Probe=[&](double Offset,double Z)
    {
        FVector A(0.,0.,Z);
        A[Across]=Offset;
        FVector B=A;
        B[Along]=Sign*(E[Along]+40.);
        const auto Start=Pose.TransformPosition(A),End=Pose.TransformPosition(B);
        FHitResult Wall;
        if(!W->LineTraceSingleByChannel(Wall,Start,End,BodyType,Query,StaticOnly)||
            Wall.bStartPenetrating||!Wall.GetComponent()||!Wall.GetComponent()->IsPhysicsCollisionEnabled()||
            Wall.GetComponent()->IsSimulatingPhysics()||FMath::Abs(Wall.ImpactNormal.Z)>.34)return;
        const double Facing=-(Travel|Wall.ImpactNormal);
        if(Facing<.65)return;
        if(const auto* Prop=Cast<ACRDestructibleProp>(Wall.GetActor()))
            if(Prop->Kind!=ECRPropKind::Concrete&&Prop->Kind!=ECRPropKind::Rock)return;

        // Trace back as a static obstacle. This tests the real welded hull.
        // The narrow suspension box misses the doors, while the car-pair
        // collision belt can protrude past them and ignores terrain.
        FHitResult Skin;
        if(!W->LineTraceSingleByChannel(Skin,End,Start,ECC_WorldStatic,BodyQuery,BodyOnly)||
            Skin.GetActor()!=&Car||Skin.bStartPenetrating)return;
        const double Gap=((Skin.ImpactPoint-Wall.ImpactPoint)|Wall.ImpactNormal);
        if(Gap< -9.||Gap>5.)return;
        const double Score=Facing*(1.-FMath::SmoothStep(1.,5.,Gap))
            *(1.-.35*FMath::Abs(Aim-Offset)/Span);
        if(Score<=Best)return;
        Best=Score;
        Contact=Skin.ImpactPoint;
        Reaction=Pose.InverseTransformVectorNoScale(Wall.ImpactNormal);
    };
    Probe(Aim,FMath::Clamp(Strike.Z,-16.,18.));
    // An angled barrier can support only the far end of the sill.
    if(Best<.98)
        for(double K:{0.,-.73,.73})Probe(Span*K,0.);
    if(Best<=0.)return {};
    const FVector Local=Pose.InverseTransformPosition(Contact);
    if(RecentWallLocal&&FVector::DistSquared(*RecentWallLocal,Local)<FMath::Square(90.))return {};
    const float LoadFactor=FMath::SmoothStep(900.f,1710.f,Load->ClosingSpeed)*float(Best);
    const float Dose=FMath::Min(15.f,.43f*Sheet)*LoadFactor;
    if(Dose<2.5f)return {};
    // The pair already paid for this deformation. No second damage pass,
    // latch release, panel wear, impulse, score, sound or hit counter.
    CRImpactLoad::FSample Back{&Car,Reaction,FVector::ZeroVector,Load->ClosingSpeed*LoadFactor};
    Back.LatchTransfer=0.f;
    TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&Back);
    Car.AddDent(Contact,Dose);
    return Local;
}
}

#if WITH_DEV_AUTOMATION_TESTS
#include "CRGameplayExperiments.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPinchTest,"CrashEscape.Damage.WallPinch",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPinchTest::RunTest(const FString&)
{
    const FString Map=TEXT("Pinch_")+FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT("_MountainWorkshop");
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(*Map),CreatePackage(*(TEXT("/Temp/")+Map)));
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);
    S->StartTime=-3;S->EndTime=1000;S->GameplayFeatures=CRGameplay::All|CRTrio::ModeBit;
    W->BeginPlay();S->HandleBeginPlay();
    FActorSpawnParameters Opt;Opt.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const auto Box=[&](FVector Point,FRotator Yaw,FVector Size)
    {
        auto* Owner=W->SpawnActor<AActor>();
        auto* B=NewObject<UBoxComponent>(Owner);Owner->SetRootComponent(B);
        B->SetBoxExtent(Size);B->SetWorldLocationAndRotation(Point,Yaw);
        B->SetCollisionProfileName(TEXT("BlockAll"));B->RegisterComponent();
        return B;
    };
    auto* Other=W->SpawnActor<ACRVehicle>(FVector(-1300,0,500),FRotator::ZeroRotator,Opt);
    Other->Configure(ECRVehicleKind::Muscle);
    int Tested=0;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        const FRotator Yaw(0,27,0);
        const FVector Centre(0,Tested*1500.,500);
        auto* C=W->SpawnActor<ACRVehicle>(Centre,Yaw,Opt);
        C->Configure(Model.Kind);
        const auto T=C->GetActorTransform();
        const FString Id=FString::Printf(TEXT("kind=%d "),int32(C->Kind));
        auto* Floor=Box(Centre-FVector::UpVector*(C->WheelBottom()*T.GetScale3D().Z+21.),Yaw,FVector(500,500,20));
        for(double Side:{-1.,1.})
        {
            FHitResult Skin;
            const FVector Normal=T.TransformVectorNoScale(FVector(0,Side,0));
            if(!TestTrue(Id+TEXT("actual static-contact hull"),W->LineTraceSingleByChannel(Skin,
                // Physics contacts use the convex collision shape. DefaultQueryParam
                // tests the render triangles, inset up to 21 cm on the two muscle cars.
                Centre+Normal*500.,Centre,ECC_WorldStatic,FCollisionQueryParams(SCENE_QUERY_STAT(PinchTestBody),false))&&Skin.GetActor()==C))continue;
            const FVector Strike=T.TransformPosition(FVector(0.,-Side*Model.Extent.Y,0.));
            const auto StrikeCar=[&](float Speed=1910.f,bool Pair=true,bool Reset=true)
            {
                if(Reset)C->RepairAtGarage();
                CRImpactLoad::FSample Load{C,FVector(0.,Side,0.),FVector::ZeroVector,Speed};
                if(Pair)Load.Across=Other;
                TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&Load);
                C->Damage(11.f,Strike,false,0,false,24.f);
                TestTrue(Id+TEXT("pair scope restored"),CRImpactLoad::For(*C)==&Load);
            };
            const auto Back=[&]()
            {
                return C->Dents.FindByPredicate([&](const FCRDent& D){return D.Point.Y*Side>20.;});
            };
            StrikeCar();
            TestTrue(Id+TEXT("ground alone does not squeeze"),!Back());
            const float ExpectedHP=C->Health;
            const auto Wear=C->PanelWear;
            const auto Hits=C->ImpactCount;
            const auto Point=FVector(Skin.ImpactPoint);
            auto* Wall=Box(Point+Normal*22.,Yaw,FVector(46,20,115));
            const auto Before=C->GetVelocity();
            StrikeCar();
            TestTrue(Id+TEXT("real second inward crease"),Back()&&Back()->Push.Y*Side<-.5);
            TestTrue(Id+TEXT("one HP loss, no extra impact, wear or impulse"),
                C->Health==ExpectedHP&&C->ImpactCount==Hits&&C->PanelWear==Wear&&Before.Equals(C->GetVelocity(),.01));
            C->Damage(11.f,Point,true,2);
            TestTrue(Id+TEXT("one charge if a physics wall callback follows the pair"),C->Health==ExpectedHP&&C->ImpactCount==Hits);
            if(Model.Kind==ECRVehicleKind::Hornet)
            {
                C->RepairAtGarage();
                C->Damage(11.f,Point,true,2);
                if(TestTrue(TEXT("real wall callback leaves a crease"),Back()!=nullptr))
                {
                    const auto AlreadyHit=Back()->Push;
                    StrikeCar(1910.f,true,false);
                    TestTrue(TEXT("no duplicate fold on a recent wall strike"),Back()&&Back()->Push.Equals(AlreadyHit,.001));
                }
                StrikeCar(800.f);TestTrue(TEXT("soft tap stays local"),!Back());
                StrikeCar(1910.f,false);TestTrue(TEXT("no synthetic pinch"),!Back());
                C->ShieldUntil=100.f;StrikeCar();
                TestTrue(TEXT("receiver shield"),C->Dents.IsEmpty()&&C->Health==C->MaxHealth());C->ShieldUntil=0.f;
                Other->ShieldUntil=100.f;StrikeCar();TestTrue(TEXT("striker shield"),!Back());Other->ShieldUntil=0.f;
                Floor->SetCollisionEnabled(ECollisionEnabled::NoCollision);C->GroundedWheels=0;
                StrikeCar();TestTrue(TEXT("airborne pass"),!Back());
                Floor->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
                Wall->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
                StrikeCar();TestTrue(TEXT("nonphysical trigger"),!Back());
                Wall->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
                auto* A=W->SpawnActor<ACRDriver>(Centre+FVector(-600,0,0),Yaw,Opt);
                auto* B=W->SpawnActor<ACRDriver>(Centre+FVector(600,0,0),Yaw,Opt);
                C->Driver=A;Other->Driver=B;A->MinimapId=1;B->MinimapId=2;
                StrikeCar();TestTrue(TEXT("no friendly dent or damage"),C->Dents.IsEmpty()&&C->Health==C->MaxHealth());
                B->MinimapId=4;StrikeCar();TestTrue(TEXT("rival can compress body"),Back()!=nullptr);
                C->Driver=nullptr;Other->Driver=nullptr;A->Destroy();B->Destroy();
            }
            Wall->SetWorldLocation(Point+Normal*44.);
            StrikeCar();TestTrue(Id+TEXT("gap to barrier"),!Back());
            Wall->GetOwner()->Destroy();
            ++Tested;
        }
        C->RepairAtGarage();TestTrue(Id+TEXT("repair clears both sides"),C->Dents.IsEmpty());
        C->Destroy();Floor->GetOwner()->Destroy();
    }
    TestEqual(TEXT("both flanks on all cars"),Tested,38);
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    return true;
}
#endif
