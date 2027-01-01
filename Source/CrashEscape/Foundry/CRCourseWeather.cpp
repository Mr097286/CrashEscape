#include "CRCourseWeather.h"
#include "CRFoundryRoad.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "ProceduralMeshComponent.h"
#include "TimerManager.h"

namespace CRCourseWeather
{
namespace
{
    // One world-anchored, periodically wrapped volume per course. Moving the
    // camera only changes which copy of a flake is visible. It does not drag
    // the weather along with the car or take part in the simulation.
    struct FDrop
    {
        FVector Origin;
        double Size,Phase,Rate;
    };

    double Wrap(double X,double Half)
    {
        return X-2.*Half*FMath::FloorToDouble((X+Half)/(2.*Half));
    }

    struct FLocalWeather
    {
        TArray<FDrop> Drops;
        TArray<FVector> P;
        TArray<FColor> Ink;
        bool Snow=false,Rain=false;
        double LastCover=-1.,Cover=1.;
        FVector LastSample=FVector::ZeroVector;

        void Create(UProceduralMeshComponent& M,bool Polar,bool River)
        {
            Snow=Polar;
            Rain=River&&!Polar;
            FRandomStream Stream(20463);
            const int32 Count=Snow?520:Rain?635:90;
            Drops.Reserve(Count);
            P.Init(FVector::ZeroVector,5*Count);
            Ink.Init(Snow?FColor(208,233,255,0):Rain?FColor(146,191,238,0):FColor(252,143,57,0),P.Num());
            TArray<int32> Index;
            Index.Reserve(12*Count);
            for(int32 I=0;I<Count;++I)
            {
                const int32 K=5*I;
                // Zero alpha around the perimeter and an opaque centre.
                // No atlas, square sprite corners or depth-test overrides.
                Index.Append({K,K+1,K+2,K,K+2,K+3,K,K+3,K+4,K,K+4,K+1});
                Drops.Add(FDrop{FVector(Stream.FRandRange(-1650.f,1650.f),
                    Stream.FRandRange(-1650.f,1650.f),Stream.FRandRange(-860.f,860.f)),
                    .56+.72*Stream.FRand(),6.283185*Stream.FRand(),.81+.38*Stream.FRand()});
            }
            M.CreateMeshSection(0,P,Index,TArray<FVector>(),TArray<FVector2D>(),Ink,TArray<FProcMeshTangent>(),false);
        }

        void Update(UProceduralMeshComponent& M)
        {
            UWorld* W=M.GetWorld();
            APlayerController* PC=W?W->GetFirstPlayerController():nullptr;
            if(!PC||!PC->PlayerCameraManager||!PC->IsLocalController())return;
            const FVector Eye=PC->PlayerCameraManager->GetCameraLocation();
            const FRotationMatrix View(PC->PlayerCameraManager->GetCameraRotation());
            const FVector Forward=View.GetUnitAxis(EAxis::X);
            const FVector Right=View.GetUnitAxis(EAxis::Y);
            const FVector Up=View.GetUnitAxis(EAxis::Z);
            const double T=W->GetTimeSeconds();
            const FVector Centre=Eye+Forward*740.;
            const bool Dust=!Rain&&!Snow;
            if(T-LastCover>.095||FVector::DistSquared(Eye,LastSample)>490000.)
            {
                LastCover=T;
                LastSample=Eye;
                Cover=1.;
                // The gallery is authored as a render-only mesh. Leave the
                // entire particle volume clear on approach and when looking back.
                if(Dust)
                {
                    double Lane=0.;
                    const double U=CRFoundryRoad::Project(Eye,Lane)/CRFoundryRoad::Length();
                    const double Open=FMath::SmoothStep(.036,.073,U)*(1.-FMath::SmoothStep(.92,.97,U));
                    const double Gallery=FMath::SmoothStep(.576,.610,U)*(1.-FMath::SmoothStep(.720,.749,U));
                    const double Mill=FMath::SmoothStep(.46,.49,U)*(1.-FMath::SmoothStep(.55,.581,U))+FMath::SmoothStep(.198,.23,U)*(1.-FMath::SmoothStep(.305,.332,U));
                    Cover=Open*(1.-Gallery)*(1.-Mill);
                }
                // Opaque collision geometry above the camera or the forward
                // volume represents overhead cover, including a lower deck.
                for(const FVector& Sample:{Eye,Centre})
                {
                    if(Cover<.01)break;
                    const FVector Start=Sample+FVector(0,0,45.);
                    if(W->LineTraceTestByObjectType(Start,Start+FVector(0,0,1750.),
                       FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams::DefaultQueryParam))
                        Cover=0.;
                }
            }
            if(Cover<.01)
            {
                if(M.IsVisible())M.SetVisibility(false);
                return;
            }
            const double Gust=.52+.31*FMath::Sin(T*.83)+.17*FMath::Sin(T*2.15);
            const double Crosswind=Snow?156.*T-116.*FMath::Cos(T*.83)-24.*FMath::Cos(T*2.15):Rain?204.*T:137.*T;
            const FVector Drift(Crosswind,-.42*Crosswind,0.);
            const double Span=Dust?410.:860.;
            const FVector Axis=Rain?FVector(204.,-86.,-1690.).GetSafeNormal():Up;
            const FVector Across=Rain?(Forward^Axis).GetSafeNormal(1.e-10,Right):Right;
            for(int32 I=0;I<Drops.Num();++I)
            {
                const FDrop& D=Drops[I];
                const int32 K=I*5;
                const double Swirl=Rain?0.:FMath::Sin(T*D.Rate*1.9+D.Phase);
                FVector A=D.Origin+Drift*D.Rate-Centre;
                A.X=Wrap(A.X+Swirl*42.,1650.);
                A.Y=Wrap(A.Y+(Rain?0.:59.*FMath::Cos(T*D.Rate+D.Phase)),1650.);
                A.Z=Wrap(A.Z+(Rain?-1690.:Snow?-139.:32.)*D.Rate*T+Swirl*19.,Span);
                const FVector Relative=A+Forward*740.;
                const double Distance=Relative|Forward;
                // Require a near fade and feather all wrap boundaries.
                const double Edge=FMath::Max(FMath::Max(FMath::Abs(A.X),FMath::Abs(A.Y))/1650.,FMath::Abs(A.Z)/Span);
                const double Fade=Cover*FMath::SmoothStep(210.,580.,Distance)*(1.-FMath::SmoothStep(.72,1.,Edge));
                if(Fade<.005)
                {
                    Ink[K].A=0;
                    continue;
                }
                const double HalfWidth=(Rain?1.51:Snow?4.1:8.1)*D.Size;
                const double HalfLength=(Rain?21.:Snow?4.5:5.7)*D.Size;
                const FVector Width=Across*HalfWidth;
                const FVector Height=Axis*HalfLength+Right*(Snow?Swirl*1.3:0.);
                P[K]=Relative;
                P[K+1]=Relative+Width;
                P[K+2]=Relative+Height;
                P[K+3]=Relative-Width;
                P[K+4]=Relative-Height;
                Ink[K].A=uint8(Fade*(Rain?151.:Snow?172.+56.*Gust:34.+32.*Gust));
            }
            M.SetWorldLocation(Eye);
            M.UpdateMeshSection(0,P,TArray<FVector>(),TArray<FVector2D>(),Ink,TArray<FProcMeshTangent>());
            if(!M.IsVisible())M.SetVisibility(true);
        }
    };
}

void Install(AActor* Owner,bool Polar,bool River)
{
    if(!IsValid(Owner)||!Owner->GetRootComponent()||!Owner->GetWorld()||IsRunningCommandlet()||
       Owner->GetNetMode()==NM_DedicatedServer||!FApp::CanEverRender()||
       FParse::Param(FCommandLine::Get(),TEXT("CRDryView"))||
       FParse::Param(FCommandLine::Get(),TEXT("nullrhi")))return;

    auto* Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_Fade.M_Fade"));
    if(!Mat)return;
    auto* Mesh=NewObject<UProceduralMeshComponent>(Owner,TEXT("CourseWeather"),RF_Transient);
    Mesh->SetupAttachment(Owner->GetRootComponent());
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetAbsolute(true,true,true);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->SetCastShadow(false);
    Mesh->bAffectDistanceFieldLighting=false;
    Mesh->bAffectDynamicIndirectLighting=false;
    Mesh->SetReceivesDecals(false);
    Mesh->SetMaterial(0,Mat);
    Mesh->SetVisibility(false);
    Mesh->RegisterComponent();
    const auto Field=MakeShared<FLocalWeather>();
    Field->Create(*Mesh,Polar,River);
    FTimerHandle Timer;
    FTimerManagerTimerParameters Options;
    Options.bLoop=true;
    Options.bMaxOncePerFrame=true;
    Owner->GetWorld()->GetTimerManager().SetTimer(Timer,FTimerDelegate::CreateWeakLambda(Mesh,[Mesh,Field]()
    {
        Field->Update(*Mesh);
    }),1.f/60.f,Options);
}
}
