#include "CRRaceTyres.h"
#include "CRFoundryRoad.h"
#include "../CRPhysicsAudio.h"
#include "../CRPhysicsMeshReady.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../CRGame.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#include "PhysicsEngine/BodySetup.h"
#endif

namespace CRRaceTyres
{
namespace
{
    // Signed lap fractions. Protect the outside of bends, leaving the
    // machinery, splits, pickups, avalanche and track furniture accessible.
    constexpr double Pass[] ={.045,-.182,-.397,-.578,-.724,.806,-.888};
    constexpr double Rift[] ={.045,-.119,-.323,-.369,.494,-.661,-.861};
    constexpr double Port[] ={.045,-.203,-.382,-.425,.538,-.665,-.809};
    constexpr int Rows=UE_ARRAY_COUNT(Pass),Columns=5,Layers=2;
    static_assert(Rows==UE_ARRAY_COUNT(Rift)&&Rows==UE_ARRAY_COUNT(Port));
    constexpr double Size=1.065,Pitch=132.,HalfHeight=26.2*Size;
    constexpr float Weight=36.f;
    constexpr auto Asset=TEXT("/Game/Environment/ArenaRubber04/SM_ArenaRubberTyre.SM_ArenaRubberTyre");
    const FName Installed(TEXT("CR_RaceTyresInstalled"));

    // This is a render-only child of the compressible skin. The collision
    // asset, replicated body, pose, contact cues and solver remain unchanged.
    constexpr double Tau=UE_DOUBLE_PI*2.;
    constexpr int32 Bare=0,Ochre=1,Chalk=2;
    struct FCasing : FProcMeshSection
    {
        static FLinearColor Ink(uint32 RGB)
        {
            return FLinearColor::FromSRGBColor(FColor(uint8(RGB>>16),uint8(RGB>>8),uint8(RGB)));
        }
        // Coordinates in cm. All three profiles share the original tyre's
        // physical envelope. U follows the rolling direction around the shell.
        uint32 Point(double Angle,double R,double Z,double Out,double Rise,FLinearColor Paint,double Skew=0.)
        {
            const FVector Normal(FMath::Cos(Angle),FMath::Sin(Angle),0.);
            const FVector Tangent(-Normal.Y,Normal.X,0.);
            FProcMeshVertex& V=ProcVertexBuffer.AddDefaulted_GetRef();
            V.Position=Normal*R+FVector::UpVector*Z;
            V.Normal=(Normal*Out+FVector::UpVector*Rise+Tangent*Skew).GetSafeNormal();
            V.Tangent=FProcMeshTangent((Tangent-V.Normal*(V.Normal|Tangent)).GetSafeNormal(),false);
            V.UV0=FVector2D(Angle*8./Tau,(Z+27.5)/55.);
            V.Color=Paint.ToFColor(false);V.Color.A=255;
            SectionLocalBox+=V.Position;
            return uint32(ProcVertexBuffer.Num()-1);
        }
        void Join(uint32 K,uint32 Width,bool Flip=false)
        {
            const uint32 A=K-Width-1,B=K-Width,D=K-1;
            if(Flip)ProcIndexBuffer.Append({A,B,K,A,K,D});
            else ProcIndexBuffer.Append({A,K,B,A,D,K});
        }
        void Carcass(int32 Style)
        {
            // From the dark hollow through the rolled inner bead, two
            // moulded lines, sidewall, round shoulder and recessed tread bed.
            struct FProfile{double R,H;uint32 Paint;};
            constexpr FProfile Shape[]={
                {37.4,0.,0x161922},{37.4,20.,0x1e2025},{37.76,23.41,0x303036},
                {38.77,25.39,0x46454a},{40.23,26.01,0x58575a},{41.45,25.46,0x37373b},
                {42.73,25.92,0x434146},{43.41,26.87,0x606064},{44.17,26.15,0x413e42},
                {46.72,26.58,0x37383c},{47.56,27.48,0x5b595a},{48.29,26.72,0x3c3b40},
                {52.51,26.53,0x404044},{54.95,25.99,0x525156},{57.47,24.49,0x4e4c4e},
                {59.43,21.88,0x39383a},{60.61,18.75,0x312f33},{60.98,16.51,0x1b1b20},
                {60.98,0.,0x16171b}};
            constexpr int32 Steps=40;
            for(double Side:{-1.,1.})for(int32 J=0;J<int32(UE_ARRAY_COUNT(Shape));++J)
            {
                const auto& P=Shape[J];
                const auto& A=Shape[FMath::Max(J-1,0)];
                const auto& B=Shape[FMath::Min(J+1,int32(UE_ARRAY_COUNT(Shape))-1)];
                for(int32 I=0;I<=Steps;++I)
                {
                    const double Angle=Tau*I/Steps;
                    const float Wear=.92f+.136f*float(FMath::Cos(Angle*5.+Style+.23*J))
                        +.084f*float(FMath::Sin(Angle*13.+J));
                    const uint32 K=Point(Angle,P.R,Side*P.H,A.H-B.H,Side*(B.R-A.R),Ink(P.Paint)*Wear);
                    if(I&&J)Join(K,Steps+1,Side>0.);
                }
            }
        }
        void Pattern(int32 Style)
        {
            // Independently bevel each lug. The middle chevrons oppose
            // the shoulders. The gaps open directly onto the dark carcass.
            constexpr int32 Pieces=27;
            constexpr double PitchAngle=Tau/Pieces;
            const FLinearColor Black=Ink(0x191b21),Dust=Ink(0x817e79),Gold=Ink(0xf4a822);
            for(int32 Row=-1;Row<=1;++Row)for(int32 Block=0;Block<Pieces;++Block)
            {
                const double Start=Block*PitchAngle+Row*.024;
                const double Tone=1.+.118*FMath::Sin(13.*Block+Row+Style)+.052*FMath::Cos(5.*Block);
                const FLinearColor Rubber=Ink(Style==Chalk?0x47474a:Style==Bare?0x434449:0x484749)*float(Tone);
                const bool Stripe=Style==Ochre&&(Block<3||Block>Pieces-4);
                // Only paint-bearing blocks need additional samples.
                const int32 Across=Stripe?8:4;
                const int32 Deep=Stripe?7:4;
                auto Crown=[](double Z){
                    return 63.34-.00157*Z*Z-.042*FMath::Square(FMath::Max(0.,FMath::Abs(Z)-14.));
                };
                auto Location=[Row,Start](double U,double V){
                    const double Centre=Row*13.85,Half=Row?6.72:5.52;
                    const double Z=Centre+V*Half;
                    const double Angle=Start+.204*U+V*(Row?.049:-.042);
                    return FVector2D(Angle,Z);
                };
                for(int32 J=0;J<=Deep;++J)for(int32 I=0;I<=Across;++I)
                {
                    const bool End=I==0||I==Across,Rim=J==0||J==Deep;
                    const double U=I==0?-.029:I==Across?1.029:(I-1.)/(Across-2);
                    const double V=J==0?-1.078:J==Deep?1.078:2.*(J-1.)/(Deep-2)-1.;
                    const FVector2D P=Location(U,V);
                    const double Z=P.Y;
                    const double Radius=Crown(Z);
                    const double R=End||Rim?FMath::Min(Radius-.544,60.29):Radius;
                    const double Nz=(Crown(Z-.125)-Crown(Z+.125))*4.+(Rim?V*3.:.0);
                    const double Twist=End?3.4*(U<.5?-1.:1.):0.;
                    const double Grain=.5+.5*FMath::Sin((I*3.1+Block)*17.6+J*2.7+Row*5.);
                    const float Scuff=float(.014+.117*Grain*(FMath::Abs(Z)>.42*27.5?1.:.24));
                    FLinearColor Paint=Rim||End?Black:Rubber+(Dust-Rubber)*Scuff;
                    if(Stripe&&!End&&!Rim)
                    {
                        const double Arc=FMath::UnwindRadians(P.X)*63.;
                        const double Gap=FMath::Abs(Arc-Z*1.04+4.4*FMath::Cos(.126*Z)+2.32*(Grain-.5));
                        const float Alpha=float(FMath::Clamp((9.6-Gap)*.36,.0,1.));
                        Paint=Paint+(Gold-Paint)*(Alpha*float(.56+.44*Grain));
                    }
                    const uint32 K=Point(P.X,R,Z,1.,Nz,Paint,Twist);
                    if(J&&I)Join(K,Across+1);
                }
                // Shallow mould sipes and two chalk ticks follow the crown.
                auto Stroke=[&](double A,double B,double C,double D,FLinearColor Paint)
                {
                    for(double V:{C,D})for(double U:{A,B})
                    {
                        const FVector2D P=Location(U,V);
                        Point(P.X,Crown(P.Y)+.077,P.Y,1.,P.Y*.009,Paint);
                    }
                    Join(uint32(ProcVertexBuffer.Num()-1),2);
                };
                if((Block+Row)%3)Stroke(.459,.491,-.82,.33,Black);
                if(Style==Chalk&&Row==0&&(Block==0||Block==Pieces/2))
                {
                    Stroke(.17,.56,-.11,.032,Ink(0xe9dfcf));
                    Stroke(.62,.918,.045,.243,Ink(0xb9b4a4));
                }
            }
        }
        explicit FCasing(int32 Style)
        {
            ProcVertexBuffer.Reserve(4350);
            ProcIndexBuffer.Reserve(21300);
            Carcass(Style);
            Pattern(Style);
            bEnableCollision=false;
        }
    };

    const FCasing& PatternFor(int32 Style)
    {
        static const FCasing Cached[]={FCasing(Bare),FCasing(Ochre),FCasing(Chalk)};
        return Cached[Style];
    }

    void Dress(ACRRaceTyre& Tyre)
    {
        if(Tyre.GetNetMode()==NM_DedicatedServer||!Tyre.PropMesh||!Tyre.Skin)return;
        static TWeakObjectPtr<UMaterialInterface> Material;
        if(!Material.IsValid())
        {
            Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CircuitRubber.M_CircuitRubber"),
                {},LOAD_NoWarn|LOAD_Quiet);
            if(!Material.IsValid())Material=LoadObject<UMaterialInterface>(nullptr,
                TEXT("/Game/Foundry/Scenery/M_CourseSurface.M_CourseSurface"));
        }
        if(!Material.IsValid())return;
        const FCRTrack Road(Tyre.GetWorld());
        double Side=0.;
        const double Station=Road.Project(Tyre.GetActorLocation(),Side);
        const double* Sites=Road.Polar?Port:Road.River?Rift:Pass;
        int32 Row=0;
        for(int32 I=1;I<Rows;++I)
            if(FMath::Abs(FMath::Abs(Sites[I])*Road.Length()-Station)<
               FMath::Abs(FMath::Abs(Sites[Row])*Road.Length()-Station))Row=I;
        const double Centre=FMath::Abs(Sites[Row])*Road.Length();
        const FVector Axis=(Road.Point(Centre+120.,Side)-Road.Point(Centre-120.,Side)).GetSafeNormal();
        const int32 Col=FMath::Clamp(FMath::RoundToInt(((Tyre.GetActorLocation()-Road.Point(Centre,Side))|Axis)/Pitch)+2,0,4);
        const bool Top=Tyre.GetActorLocation().Z-Road.Point(Station,Side).Z>2.*HalfHeight;
        const int32 Signature=17*Row+Col*41+(Top?5:1);
        const int32 Mark=(Row*3+4)%Columns;
        const int32 Style=Top?((Col==Mark||Col==(Mark+2)%Columns)?Ochre:Bare):
            ((Col==Mark||Signature%3==0)?Chalk:Bare);
        const FQuat Frame=FRotationMatrix::MakeFromXY(Road.Rotation(Station).Vector(),Road.Point(Station,100.)-Road.Point(Station)).ToQuat();
        // Keep the paint on the traffic side; slight changes of visual
        // clocking and seating are independent from the rigid body's pose.
        const double Angle=(Side<0.?1.:-1.)*(UE_DOUBLE_PI*.5+(Style==Bare?.913:.629))+
            (Style==Bare?.633:.137)*FMath::Sin(Signature*2.71);
        const FQuat Spin=Tyre.GetActorQuat().Inverse()*Frame*FQuat(FVector::UpVector,Angle);
        const FVector Shift=Top?FVector(1.17*FMath::Cos(double(Signature)),.93*FMath::Sin(double(Signature)),0.):FVector::ZeroVector;
        auto* Model=NewObject<UProceduralMeshComponent>(&Tyre,TEXT("CircuitCasing"),RF_Transient);
        Model->SetMobility(EComponentMobility::Movable);
        Model->SetupAttachment(Tyre.Skin);
        Model->SetRelativeTransform(FTransform(Spin,Shift));
        Model->SetCollisionProfileName(TEXT("NoCollision"));
        Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Model->SetGenerateOverlapEvents(false);
        Model->SetCanEverAffectNavigation(false);
        Model->SetReceivesDecals(false);
        Model->SetCullDistance(17500.f);
        Model->SetMaterial(0,Material.Get());
        Model->SetProcMeshSection(0,PatternFor(Style));
        Model->RegisterComponent();
        // Do not propagate the skin visibility flag to the new child.
        // ACRTrackProp still applies all squash motion to that parent.
        Tyre.Skin->SetHiddenInGame(true,false);
        Tyre.Skin->SetVisibility(false,false);
        Tyre.Skin->SetCastShadow(false);
    }

    struct FVoice
    {
        FName Bank;
        float Strength,Gain;
    };

    FVoice Sound(float Compression,bool Floor,float Last)
    {
        // ACRTrackProp qualifies hits by normal impulse / mass. Avoid
        // converting high tangential speed on the road into a loud impact.
        const float Strength=FMath::GetMappedRangeValueClamped(
            FVector2f(.025f,.19f),FVector2f(.09f,1.f),Compression);
        const bool Bounce=Floor&&Last<.84f;
        if(Floor&&!Bounce&&Strength>.46f)return {TEXT("SoftLand"),Strength,.53f};
        return {TEXT("Rubber"),Strength,Bounce?.34f:Floor?.5f:.87f};
    }

    void Layout(const FCRTrack& Road,TArray<FTransform>& Out)
    {
        const double* Sites=Road.Polar?Port:Road.River?Rift:Pass;
        const double Shoulder=Road.River?1094.:1119.;
        Out.Reserve(Rows*Columns*Layers);
        for(int Row=0;Row<Rows;++Row)
        {
            const double Centre=FMath::Abs(Sites[Row])*Road.Length();
            const double Side=FMath::Sign(Sites[Row])*Shoulder;
            auto Edge=[&](double D){return Road.Point(D,Side);};
            // Arc length on the outer rail differs by as much as 25%
            // from the centreline. Pack the tyres along the rail itself.
            const double Rate=FVector::Dist(Edge(Centre+220.),Edge(Centre-220.))/440.;
            for(int Col=0;Col<Columns;++Col)
            {
                const double S=Centre+(Col-2)*Pitch/FMath::Max(.65,Rate);
                const FVector Base=Edge(S);
                const FVector Forward=(Edge(S+64.)-Edge(S-64.)).GetSafeNormal();
                const FQuat Frame=FRotationMatrix::MakeFromXY(Forward,Road.Point(S,100)-Road.Point(S)).ToQuat();
                for(int Layer=0;Layer<Layers;++Layer)
                {
                    const double Angle=.61*Col+.34*Row+.87*Layer;
                    const FVector P=Base+Frame.GetAxisZ()*(HalfHeight*(1+2*Layer));
                    Out.Emplace(Frame*FQuat(FVector::UpVector,Angle),P,FVector(Size));
                }
            }
        }
    }
}

void Build(AActor* Owner)
{
    if(!IsValid(Owner)||!Owner->HasAuthority()||!Owner->GetWorld()||Owner->ActorHasTag(Installed))return;
    auto* Mesh=LoadObject<UStaticMesh>(nullptr,Asset);
    if(!ensure(Mesh))return;
    CRReadyPhysicsMesh(Mesh);
    auto* W=Owner->GetWorld();
    TArray<FTransform> Poses;
    Layout(FCRTrack(W),Poses);
    Owner->Tags.Add(Installed);
    // No collision proxy, hidden hard wall, scripted kick or per-frame
    // distance polling. Chaos transfers momentum to each sleeping body.
    for(const FTransform& Pose:Poses)
    {
        auto* Tyre=W->SpawnActorDeferred<ACRRaceTyre>(ACRRaceTyre::StaticClass(),Pose,
            Owner,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if(!Tyre)continue;
        Tyre->PropMesh=Mesh;
        Tyre->MassKg=Weight;
        Tyre->FinishSpawning(Pose);
    }
}
}

void ACRRaceTyre::BeginPlay()
{
    bStartAtRest=true;
    Super::BeginPlay();
    Body->SetCollisionResponseToChannel(ECC_Camera,ECR_Ignore);
    Body->SetCollisionResponseToChannel(ECC_Pawn,ECR_Ignore);
    Body->SetMaxDepenetrationVelocity(NAME_None,165.f);
    Body->SetPhysicsMaxAngularVelocityInDegrees(1590.f);
    Body->SetAngularDamping(.54f);
    Skin->SetCullDistance(17500.f);
    CRRaceTyres::Dress(*this);
    Body->PutAllRigidBodiesToSleep();
}

void ACRRaceTyre::ContactCue_Implementation(float Amount,FVector_NetQuantizeNormal Normal)
{
    if(GetNetMode()==NM_DedicatedServer)return;
    Compress(Amount,Normal);
    const bool Floor=Normal.Z>.55;
    const float Now=GetWorld()->GetTimeSeconds();
    const auto Voice=CRRaceTyres::Sound(Amount,Floor,Now-LastLanding);
    if(Floor)LastLanding=Now;
    UCRPhysicsAudio::Cue(GetWorld(),GetActorLocation(),Voice.Bank,Voice.Strength,Voice.Gain);
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRaceTyreContacts,"CrashEscape.Foundry.Tyres",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRaceTyreContacts::RunTest(const FString&)
{
    using namespace CRRaceTyres;
    const auto Strike=CRRaceTyres::Sound(.18f,false,1.f),Landing=CRRaceTyres::Sound(.16f,true,1.f),
               Bounce=CRRaceTyres::Sound(.08f,true,.38f);
    TestTrue(TEXT("Car strike, ground and rebound have separate responses"),
        Strike.Bank!=Landing.Bank&&Strike.Gain>Landing.Gain&&Landing.Gain>Bounce.Gain&&Bounce.Strength<Strike.Strength);
    auto* TyreMesh=LoadObject<UStaticMesh>(nullptr,CRRaceTyres::Asset);
    if(!TestNotNull(TEXT("Treaded casing"),TyreMesh))return false;
    CRReadyPhysicsMesh(TyreMesh);
    AddInfo(FString::Printf(TEXT("RACE_TYRE size_cm=%.1f width_cm=%.1f"),2.*TyreMesh->GetBounds().BoxExtent.X*Size,2.*TyreMesh->GetBounds().BoxExtent.Z*Size));
    TestTrue(TEXT("Compound hollow tyre"),TyreMesh->GetBodySetup()&&TyreMesh->GetBodySetup()->AggGeom.ConvexElems.Num()>=8);

    for(int TrackIndex=0;TrackIndex<3;++TrackIndex)
    {
        UWorld* W=UWorld::CreateWorld(EWorldType::Game,false);
        GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
        W->InitializeActorsForPlay(FURL());
        if(TrackIndex==1)W->URL.AddOption(TEXT("River=1"));
        if(TrackIndex==2)W->URL.AddOption(TEXT("Polar=1"));
        auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
        State->StartTime=-3;State->EndTime=1000;
        W->BeginPlay();State->HandleBeginPlay();
        const FCRTrack Road(W);
        auto* Ground=W->SpawnActor<AActor>();
        auto* Root=NewObject<USceneComponent>(Ground);Ground->SetRootComponent(Root);
        Root->SetMobility(EComponentMobility::Static);Root->RegisterComponent();
        Road.Build(Ground);
        CRRaceTyres::Build(Ground);CRRaceTyres::Build(Ground);
        TArray<ACRRaceTyre*> Tyres;
        TArray<FVector> Start;
        for(TActorIterator<ACRRaceTyre> It(W);It;++It)
        {
            Tyres.Add(*It);Start.Add(It->GetActorLocation());
            double Side=0,Alpha=0;
            const double T=Road.Project(Start.Last(),Side)/Road.Length();
            TestTrue(TEXT("Stack is inside the rail and out of the fork"),
                FMath::Abs(Side)>1050.&&FMath::Abs(Side)<1160.&&Side*Road.Branch(T,Alpha)<=0.);
            TestTrue(TEXT("Physical obstacle for every vehicle"),
                It->Body->IsSimulatingPhysics()&&It->Body->GetCollisionResponseToChannel(ECC_PhysicsBody)==ECR_Block);
        }
        TestEqual(TEXT("One fixed budget, even on repeated install"),Tyres.Num(),Rows*Columns*Layers);
        const double Site=Road.Length()*.045;
        auto Car=[&](double Side)
        {
            const FTransform T(Road.Rotation(Site-1030.),Road.Point(Site-1030.,Side,155.));
            auto* V=W->SpawnActorDeferred<ACRVehicle>(ACRVehicle::StaticClass(),T,nullptr,nullptr,
                ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            V->bOnFoundryGrid=true;V->Kind=ECRVehicleKind::Tesak;V->FinishSpawning(T);V->ParkOnGround();
            V->bCoasting=true;V->Collision->SetEnableGravity(true);
            V->Collision->SetPhysicsLinearVelocity(T.GetRotation().GetAxisX()*2160.);
            return V;
        };
        auto* Clear=Car(0.);
        // Put the outer corner across the stack centre, leaving at least
        // 70 cm to the rail. The measured loss must come from the rubber.
        auto* Glance=Car(Road.River?1018.:1044.);
        double Loss=0,Peak=0;
        for(int Frame=0;Frame<44;++Frame)
        {
            ++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60.f);
            Loss=FMath::Max(Loss,Clear->GetVelocity().Size2D()-Glance->GetVelocity().Size2D());
            Peak=FMath::Max(Peak,Glance->GetActorLocation().Z-Road.Point(Site).Z);
        }
        int Moved=0,Remote=0;
        for(int I=0;I<Tyres.Num();++I)
        {
            if(FVector::Dist2D(Tyres[I]->GetActorLocation(),Start[I])>24.)
            {
                ++Moved;
                if(FVector::Dist2D(Start[I],Road.Point(Site))>1600.)++Remote;
            }
        }
        const double Retained=Glance->GetVelocity().Size2D()/FMath::Max(1.,Clear->GetVelocity().Size2D());
        AddInfo(FString::Printf(TEXT("RACE_TYRES course=%d moved=%d remote=%d loss_cm_s=%.1f retained=%.3f peak_cm=%.1f"),
            TrackIndex,Moved,Remote,Loss,Retained,Peak));
        TestTrue(TEXT("Local pile scatters, untouched banks stay put"),Moved>=2&&Remote==0);
        TestTrue(TEXT("Momentum transfer without wall stop or launch"),Loss>15.&&Retained>.34&&Peak<300.);
        W->bIsTearingDown=true;W->EndPlay(EEndPlayReason::Quit);
        GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    }
    return true;
}
#endif
