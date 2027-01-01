#include "CRYardBase.h"
#include "CRYardBridge.h"
#include "CRYardCarrier.h"
#include "CRYardCrane.h"
#include "CRYardSide.h"
#include "CRBowl.h"
#include "CRConceptRoute.h"
#include "CRWindingTrack.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace CRYard
{
namespace
{
struct FSite
{
    UClass* Type;
    const TCHAR* Label;
    float Progress;
    double Length,Width,Offset;
};

// Keep both edges of the asphalt free. Test against the sampled winding
// centreline, not just the tangent at the mount, especially near corners.
bool ClearOfCircuit(const FTransform& Pad,double Back,double Front,double Left,double Right)
{
    static const TArray<FVector> Path=[]()
    {
        TArray<FVector> P;
        for(int I=0;I<256;++I)P.Add(ACRWindingTrack::CircuitPoint(float(I)/256.f));
        return P;
    }();
    for(const FVector& V:Path)
    {
        const FVector L=Pad.InverseTransformPosition(V);
        const double DX=L.X-FMath::Clamp(L.X,Back,Front);
        const double DY=L.Y-FMath::Clamp(L.Y,Left,Right);
        if(DX*DX+DY*DY<FMath::Square(ACRWindingTrack::HalfRoadWidth+45.))return false;
    }
    return true;
}

bool Ground(UWorld* W,FVector Point)
{
    FHitResult H;
    Point.Z=0.;
    return W->LineTraceSingleByObjectType(H,Point+FVector(0,0,85),Point-FVector(0,0,36),
        FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams(SCENE_QUERY_STAT(YardGround),false))
        &&(Cast<ACRBowl>(H.GetActor())||Cast<ACRConceptRoute>(H.GetActor()))&&H.ImpactNormal.Z>.99&&FMath::Abs(H.ImpactPoint.Z)<4.;
}

bool FreeSpace(UWorld* W,const FTransform& Pad,double Back,double Front,double Left,double Right,double Height)
{
    for(double X:{Back,Front})for(double Y:{Left,Right})
    {
        const double D=ACRBowl::BoundaryDistance(Pad.TransformPosition(FVector(X,Y,0)));
        if(D<1850.||D>ACRBowl::OuterApron-235.)return false;
    }
    const FVector P=Pad.TransformPosition(FVector((Back+Front)*.5,(Left+Right)*.5,0));
    return !W->OverlapBlockingTestByChannel(FVector(P.X,P.Y,Height*.5+12.),Pad.GetRotation(),ECC_PhysicsBody,
        FCollisionShape::MakeBox(FVector((Front-Back)*.5,(Right-Left)*.5,Height*.5)),
        FCollisionQueryParams(SCENE_QUERY_STAT(YardFootprint),false));
}

bool ForkMount(UWorld* W,FTransform& Out)
{
    // Sweep each straight with the actual asymmetric footprints. The right
    // branch levels out earlier, the last 18m belong to the left lane only.
    for(double Yaw:{0.,180.,90.,-90.})
    for(double Side:{-1.,1.})
    {
        const FQuat Q=FRotator(0,Yaw,0).Quaternion();
        const double Radius=(FMath::Abs(Yaw)==90.?ACRBowl::HalfLength:ACRBowl::HalfWidth);
        for(double Gap:{8620.,8510.,8780.,7950.,8050.,8160.,9000.,7150.,7550.,6800.,7800.,6400.})
        for(int I=0;I<21;++I)
        {
            const double X=-1500.+(I%2?1.:-1.)*((I+1)/2)*440.;
            const FVector PivotPoint=Q.RotateVector(FVector(X,Side*(Radius+Gap),730.));
            for(double Twist:{-3.,-2.,-4.,0.,3.,5.,-6.,-10.,10.,-15.,15.})
            {
                const FTransform Pad(FRotator(0,Yaw+Twist,0),PivotPoint);
                if(!FreeSpace(W,Pad,-4640.,1050.,-743.,743.,1460.))continue;
                if(!FreeSpace(W,Pad,1050.,3870.,-737.,1400.,1420.))continue;
                if(!FreeSpace(W,Pad,3870.,5840.,-737.,1840.,1310.))continue;
                if(!FreeSpace(W,Pad,5840.,8010.,-737.,78.,1260.))continue;
                if(!ClearOfCircuit(Pad,-4200.,1050.,-735.,735.)||
                   !ClearOfCircuit(Pad,1050.,5780.,-735.,1816.)||
                   !ClearOfCircuit(Pad,5780.,7600.,-725.,65.))continue;
                if(!Ground(W,Pad.TransformPosition({-4220,0,0}))||
                   !Ground(W,Pad.TransformPosition({7610,-330,0}))||
                   !Ground(W,Pad.TransformPosition({5800,1450,0})))continue;
                Out=Pad;
                return true;
            }
        }
    }
    return false;
}

// Launch away from the playfield, beside a gate. The movable part is lifted
// above the wall. Reject blocked approaches and the entire landing strip.
bool RimMount(UWorld* W,FTransform& Out)
{
    FCollisionQueryParams Q(SCENE_QUERY_STAT(YardBridgeSite),false);
    for(TActorIterator<ACRBowl> Bowl(W);Bowl;++Bowl)Q.AddIgnoredActor(*Bowl);
    // Prefer a long runout for a fast approach, with room to steer on landing.
    for(double Runout:{6600.,5940.,5250.,4930.,4460.})
    for(double Yaw:{90.,0.,180.,-90.})
    {
        const FQuat Facing=FRotator(0,Yaw,0).Quaternion();
        const double Rim=FMath::Abs(Yaw)==90.?ACRBowl::HalfWidth:ACRBowl::HalfLength;
        for(int I=0;I<70;++I)
        {
            const double Across=1699.+I*52.;
            if(Across+490.>(FMath::Abs(Yaw)==90.?5200.:3200.))break;
            for(double Sign:{1.,-1.})
            for(double Twist:{0.,-1.5,1.5,-3.,3.,-5.,5.,-7.,7.,-9.,9.,-11.,11.,-13.,13.,-15.,15.})
            {
                const FQuat Direction=FRotator(0,Yaw+Twist,0).Quaternion();
                const FTransform Pad(Direction,Facing.RotateVector(FVector(Rim,Sign*Across,0.))+Direction.RotateVector(FVector(1700.,0.,690.)));
                auto Free=[&](double A,double B,double Floor,double Top,double Width)
                {
                    const FVector P=Pad.TransformPosition(FVector((A+B)*.5,0,(Floor+Top)*.5-690.));
                    return !W->OverlapBlockingTestByChannel(P,Direction,ECC_PhysicsBody,
                      FCollisionShape::MakeBox(FVector((B-A)*.5,Width,(Top-Floor)*.5)),Q);
                };
                if(!Free(-4960,-4100,40.,460.,258.)||!Free(-4100,-1880,68.,1160.,465.)||!Free(-1880,2410,671.,1420.,532.)||
                   !Free(2350,Runout,29.,1160.,345.))continue;
                bool Clash=false;
                for(TActorIterator<ACRConceptRoute> Rt(W);Rt;++Rt)
                {
                    if(Rt->Zone!=3&&Rt->Zone!=5)continue;
                    const double Length=Rt->RouteLength();
                    for(double R=0;R<Length+65.;R+=65.)
                    {
                        const FVector L=Pad.InverseTransformPosition(Rt->RoutePoint(R));
                        if(L.X> -2450.&&L.X<2950.&&FMath::Abs(L.Y)<665.+Rt->Width*.5){Clash=true;break;}
                    }
                    if(Clash)break;
                }
                if(Clash)continue;
                // The two actual baseplates must also fit. Do not mask an
                // obstacle underneath just because the traffic deck clears it.
                for(double Y:{-540.,540.})
                {
                    const FVector P=Pad.TransformPosition({0,Y,-357.});
                    if(W->OverlapBlockingTestByChannel(P,Direction,ECC_PhysicsBody,
                       FCollisionShape::MakeBox(FVector(126.,80.,332.)),Q)){Clash=true;break;}
                }
                if(Clash)continue;
                if(!Ground(W,Pad.TransformPosition(FVector(4620,0,0))))continue;
                Out=Pad;
                return true;
            }
        }
    }
    return false;
}

bool Fit(UWorld* W,const FSite& Site,float T,double Offset,FTransform& Out)
{
    const FVector Outward=ACRWindingTrack::CircuitRight(T);
    const FVector Along=FVector(-Outward.Y,Outward.X,0.)*(Offset>=0.?1.:-1.);
    const FVector Pos=ACRWindingTrack::CircuitPoint(T)+Outward*Offset;
    const FTransform Pad(Along.Rotation(),Pos);
    const double Run=Site.Length+630.;
    if(FMath::Min(FMath::Abs(Pos.X),FMath::Abs(Pos.Y))<1250.+Site.Length)return false;
    const bool IsCrane=Site.Type==ACRYardCrane::StaticClass();
    const double SolidWidth=Site.Type==ACRYardTyres::StaticClass()?410.:IsCrane?330.:Site.Width;
    if(!ClearOfCircuit(Pad,-Site.Length,Site.Length,-Site.Width,SolidWidth))return false;
    const double Height=Site.Type==ACRYardCrane::StaticClass()?1240.:575.;
    if(IsCrane)
    {
        if(!FreeSpace(W,Pad,-1430.,1110.,-354.,350.,1060.)||
           !FreeSpace(W,Pad,-216.,867.,-775.,0.,1260.))return false;
    }
    else if(!FreeSpace(W,Pad,-Site.Length,Site.Length,-Site.Width,Site.Width,Height))return false;
    if(!FreeSpace(W,Pad,-Run,Run,-Site.Width*(IsCrane?.43:.76),Site.Width*(IsCrane?.43:.76),448.))return false;
    for(double X:{-Site.Length,0.,Site.Length})if(!Ground(W,Pos+Along*X))return false;
    Out=Pad;
    return true;
}

void Place(UWorld* W)
{
    if(TActorIterator<ACRYardBase> Existing(W);Existing)return;
    const FSite Sites[]={
        {ACRYardBays::StaticClass(),TEXT("Bays"),0.f,0.,0.,0.},
        {ACRYardBridge::StaticClass(),TEXT("Bridge"),.572f,1880.,620.,1630.},
        {ACRYardCarrier::StaticClass(),TEXT("Carrier"),.088f,1490.,780.,1750.},
        {ACRYardCrane::StaticClass(),TEXT("Crane"),.322f,1420.,760.,1730.},
        {ACRYardTyres::StaticClass(),TEXT("Tyres"),.704f,344.,675.,1290.}
    };
    TArray<ACRYardBase*> Stops;
    for(const auto& Site:Sites)
    {
        if(FParse::Param(FCommandLine::Get(),*FString::Printf(TEXT("CRNoYard%s"),Site.Label)))continue;
        FTransform Mount;
        bool Found=false;
        if(Site.Type==ACRYardBays::StaticClass())Found=ForkMount(W,Mount);
        else if(Site.Type==ACRYardBridge::StaticClass())Found=RimMount(W,Mount);
        else for(int I=0;I<200&&!Found;++I)
        {
            const float T=Site.Progress+((I%2)?1.f:-1.f)*((I+1)/2)*.005f;
            for(double Offset:{Site.Offset,-Site.Offset,Site.Offset+280.,Site.Offset+660.,Site.Offset+1030.,Site.Offset+1540.,Site.Offset+2030.,Site.Offset+2570.,Site.Offset+3010.,Site.Width+920.,Site.Width+720.,Site.Width+550.,-Site.Width-770.,-Site.Width-550.})
            {
                if(!Fit(W,Site,T,Offset,Mount))continue;
                if(Stops.ContainsByPredicate([&](const ACRYardBase* A){if(!A)return false;
                    if(A->IsA<ACRYardBridge>())
                    {
                        const FVector P=A->GetActorTransform().InverseTransformPosition(Mount.GetLocation());
                        return P.X> -3500.&&P.X<6700.+Site.Length&&FMath::Abs(P.Y)<800.+Site.Length;
                    }
                    return FVector::DistSquared2D(A->GetActorLocation(),Mount.GetLocation())<FMath::Square(4050.);}))continue;
                Found=true;break;
            }
        }
        FActorSpawnParameters Params;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* A=Found?W->SpawnActor<ACRYardBase>(Site.Type,Mount,Params):nullptr;
        if(A)
        {
            Stops.Add(A);
            UE_LOG(LogTemp,Display,TEXT("CR_YARD %s pos=%s yaw=%.1f"),Site.Label,*A->GetActorLocation().ToString(),A->GetActorRotation().Yaw);
        }
        else {UE_LOG(LogTemp,Warning,TEXT("CR_YARD no clear roadside site for %s"),Site.Label);}
    }
}
}
void Install(UWorld* W)
{
    if(!W||W->GetNetMode()==NM_Client||!W->GetMapName().EndsWith(TEXT("CrashBowl")))return;
    Place(W);
}
}

#if WITH_DEV_AUTOMATION_TESTS
#include "CRGame.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRYardCircuitTest,"CrashEscape.Yard.RimExit",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRYardCircuitTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);
    S->StartTime=-3;S->EndTime=1000;
    W->BeginPlay();S->HandleBeginPlay();
    W->SpawnActor<ACRBowl>();
    CRYard::Place(W);
    CRYard::Place(W);
    int32 Count=0;
    ACRYardBridge* Bridge=nullptr;
    for(TActorIterator<ACRYardBase> It(W);It;++It)
    {
        ++Count;
        if(auto* B=Cast<ACRYardBridge>(*It))Bridge=B;
        else TestTrue(TEXT("Roadside activities stay out of bowl"),ACRBowl::BoundaryDistance(It->GetActorLocation())>1800.);
    }
    TestEqual(TEXT("One instance of each activity after re-entry"),Count,5);
    auto Step=[W](){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60.f);};
    if(TestNotNull(TEXT("Exit bridge found"),Bridge))
    {
        const FTransform T=Bridge->GetActorTransform();
        auto Pt=[&](double X,double Y,double Z){return T.TransformPosition({X,Y,Z-T.GetLocation().Z});};
        TestTrue(TEXT("A driver can enter from the bowl"),ACRBowl::BoundaryDistance(Pt(-4100,0,0))< -2350.);
        TestTrue(TEXT("The jump faces outward"),ACRBowl::BoundaryDistance(Pt(2440,0,0))>3500.);
        for(double Y:{-360.,0.,360.})
        {
            FHitResult H;
            bool Seam=true;
            double Prev=-1;
            for(int X=-4100;X<2440;X+=20)
            {
                if(!W->LineTraceSingleByObjectType(H,Pt(X,Y,1400),Pt(X,Y,-60),FCollisionObjectQueryParams(ECC_WorldStatic))||
                  H.ImpactNormal.Z<.78||(Prev>=0&&FMath::Abs(H.ImpactPoint.Z-Prev)>18.)){Seam=false;break;}
                Prev=H.ImpactPoint.Z;
            }
            TestTrue(TEXT("No step or unsupported wheel across the moving deck"),Seam);
        }
        FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        for(auto Kind:{ECRVehicleKind::Kometa,ECRVehicleKind::Ricochet,ECRVehicleKind::Muscle,ECRVehicleKind::Armored})
        {
            auto* V=W->SpawnActor<ACRVehicle>(Pt(-4620,0,180),T.Rotator(),Spawn);
            V->Configure(Kind);V->ParkOnGround();
            auto* D=W->SpawnActor<ACRDriver>(V->GetActorLocation()+FVector(0,0,150),T.Rotator(),Spawn);
            D->Vehicle=V;V->Driver=D;D->SetActorTickEnabled(false);D->SetActorEnableCollision(false);
            V->Collision->SetEnableGravity(true);V->Collision->WakeAllRigidBodies();
            V->Collision->SetPhysicsLinearVelocity(T.GetRotation().GetForwardVector()*1850.);
            bool Over=false,Air=false,Down=false;
            double Peak=0.,X=0.,Speed=0.;
            for(int F=0;F<350;++F)
            {
                V->SetDriveInput(.76f,0.f);Step();
                const FVector P=V->GetActorLocation();
                X=T.InverseTransformPosition(P).X;
                if(X> -1700.&&X< -1360.&&P.Z>700.)Over=true;
                if(X>2480.&&P.Z>650.&&!V->GroundedWheels)Air=true;
                Peak=FMath::Max(Peak,P.Z);
                if(Air&&X>2750.&&V->GroundedWheels>=2&&P.Z<230.)
                {Down=V->GetActorUpVector().Z>.65;Speed=V->GetVelocity().Size2D();break;}
            }
            AddInfo(FString::Printf(TEXT("Rim drive kind=%d X=%.0f peak=%.0f landing=%.0f afterHP=%.0f"),int(Kind),X,Peak,Speed,V->Health));
            TestTrue(TEXT("Suspension crosses standing wall"),Over);
            TestTrue(TEXT("Clears takeoff without an artificial launch impulse"),Air);
            TestTrue(TEXT("Lands upright beyond the arena"),Down&&Speed>300.);
            D->Vehicle=nullptr;V->Driver=nullptr;
            D->Destroy();V->Destroy();
            for(int I=0;I<90;++I)Step();
        }
    }
    // Exercise the real map's maximum skew, including both painted edges.
    // A flat or centre-only height check misses the outside edge of the bank.
    {
        const FTransform T(FRotator(0,-75,0),FVector(-1259.008,-7642.074,690.));
        FActorSpawnParameters SlopeSpawn;
        SlopeSpawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Sloped=W->SpawnActor<ACRYardBridge>(ACRYardBridge::StaticClass(),T,SlopeSpawn);
        int32 Occluded=0;
        for(int Y=-480;Y<=480;Y+=80)
        for(int X=-4490;X<=-1890;X+=20)
        {
            FHitResult H;
            const FVector P=T.TransformPosition(FVector(X,Y,0));
            if(!W->LineTraceSingleByObjectType(H,P+FVector(0,0,300),P-FVector(0,0,850),
                FCollisionObjectQueryParams(ECC_WorldStatic))||H.GetActor()!=Sloped)++Occluded;
        }
        TestEqual(TEXT("The complete skewed entry covers the bank"),Occluded,0);
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
