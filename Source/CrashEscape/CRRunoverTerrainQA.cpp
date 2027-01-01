#include "CRRunoverFX.h"
#include "CRGame.h"
#include "CRBowl.h"
#include "CRConceptRoute.h"
#include "CRDrivingSurface.h"
#include "CRPickups.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DecalComponent.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "UnrealClient.h"

// Opt-in, unsaved QA of the real map. No fixture ground or replacement materials.
void CRRunoverTerrainQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRRunoverTerrain")))return;
    static int Stage=0,Index=0;
    static float At=0;
    static FVector Places[3],Directions[3];
    static TWeakObjectPtr<ACameraActor> Camera;
    static TWeakObjectPtr<ACRRunoverFX> Event;
    static TArray<FString> Rows;
    static ACRVehicle* ProbeCar=nullptr;
    auto* W=PC->GetWorld();const float Now=W->GetTimeSeconds();
    const TCHAR* Names[]={TEXT("grass"),TEXT("mud-shore"),TEXT("uneven-dirt")};
    const FString Folder=FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/Runover-Terrain-2026-10-09/renders"));
    auto Ground=[&](FVector P,FHitResult& H)
    {
        FCollisionQueryParams Q;Q.bReturnPhysicalMaterial=true;
        if(ProbeCar)Q.AddIgnoredActor(ProbeCar);
        return W->LineTraceSingleByObjectType(H,P+FVector(0,0,300),P-FVector(0,0,500),FCollisionObjectQueryParams(ECC_WorldStatic),Q)&&H.ImpactNormal.Z>.55f;
    };
    if(Stage==0&&Now>6)
    {
        IFileManager::Get().MakeDirectory(*Folder,true);
        if(auto* GM=W->GetAuthGameMode())GM->SetActorTickEnabled(false);
        if(auto* S=W->GetGameState<ACRGameState>()){S->bOver=S->bLobby=S->bWaitingForHost=false;S->EndTime=Now+1000;}
        for(TActorIterator<ACRDriver> It(W);It;++It){It->SetActorTickEnabled(false);It->SetActorHiddenInGame(true);}
        for(TActorIterator<ACRVehicle> It(W);It;++It){It->SetActorTickEnabled(false);It->SetActorHiddenInGame(true);}
        for(TActorIterator<ACRPowerup> It(W);It;++It)It->SetActorHiddenInGame(true);
        Camera=W->SpawnActor<ACameraActor>();Camera->GetCameraComponent()->SetFieldOfView(49);
        float BestGrass=FLT_MAX,BestMud=FLT_MAX,BestRough=-1;
        for(float X=9000;X<=14500;X+=250)for(float Y=-2000;Y<=6000;Y+=250)
        {
            FVector P(X,Y,ACRBowl::HeightAt(FVector(X,Y,0)));FHitResult H;
            if(!Ground(P,H)||CRSurface::At(H)!=CRSurface::Grass)continue;
            // Reserve the entire footprint and the wheel path, not just nine
            // isolated points which can miss a narrow fence post between them.
            if(W->SweepTestByObjectType(H.ImpactPoint+FVector(200,0,2200),H.ImpactPoint+FVector(200,0,151),FQuat::Identity,FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionShape::MakeBox(FVector(500,350,150))))continue;
            if(W->LineTraceTestByObjectType(H.ImpactPoint+FVector(0,0,2200),H.ImpactPoint+FVector(0,0,5),FCollisionObjectQueryParams(ECC_WorldStatic)))continue;
            bool Clear=true;
            for(int A=-1;A<=1;++A)for(int B=-1;B<=1;++B)
            {FHitResult S;if(!Ground(P+FVector(A*300,B*300,0),S)||CRSurface::At(S)!=CRSurface::Grass||FMath::Abs(S.ImpactPoint.Z-H.ImpactPoint.Z)>25)Clear=false;}
            const FVector Focus=H.ImpactPoint+FVector(120,0,0);
            if(W->LineTraceTestByObjectType(Focus+FVector(170,-380,720),Focus+FVector(0,0,10),FCollisionObjectQueryParams(ECC_WorldStatic)))Clear=false;
            const float Score=FVector::DistSquared2D(P,FVector(14500,0,0));
            if(Clear&&Score<BestGrass){BestGrass=Score;Places[0]=H.ImpactPoint;Directions[0]=FVector::ForwardVector;}
        }
        // The authored shallow basin has a physical bed and a separate water surface.
        for(int Pool=0;Pool<ACRBowl::PuddleCount();++Pool)for(int A=0;A<24;++A)for(int R=300;R<=1300;R+=40)
        {
            const FVector Centre=ACRBowl::PuddleCentre(Pool),Dir(FMath::Cos(A*PI/12),FMath::Sin(A*PI/12),0);
            FVector P=Centre+Dir*R;P.Z=ACRBowl::HeightAt(P);FHitResult H;
            if(!Ground(P,H)||!Cast<ACRBowl>(H.GetActor())||CRSurface::At(H)!=CRSurface::Mud)continue;
            const float Depth=Centre.Z-H.ImpactPoint.Z;
            FHitResult Out;if(Depth<1||Depth>12||!Ground(P+Dir*180,Out)||CRSurface::At(Out)!=CRSurface::Dirt)continue;
            const float Score=FMath::Abs(Depth-4)+Pool*10;
            if(Score<BestMud){BestMud=Score;Places[1]=H.ImpactPoint;Directions[1]=Dir;}
        }
        // Find a genuine crest on section 06, including a change of slope within one stain.
        for(TActorIterator<ACRConceptRoute> It(W);It;++It)if(It->Zone==6&&It->bDirt)
        {
            const float L=It->RouteLength();
            for(float D=1200;D<L-1200;D+=110)for(float Across=-650;Across<=650;Across+=130)
            {
                const FVector F=It->RouteDirection(D).GetSafeNormal2D(),Side(-F.Y,F.X,0);
                FVector P=It->RoutePoint(D)+Side*Across;P.Z=ACRBowl::HeightAt(P)+250;FHitResult H;
                if(!Ground(P,H)||H.GetActor()!=*It||CRSurface::At(H)!=CRSurface::Dirt||H.ImpactNormal.Z<.72f)continue;
                float Residual=0;bool Clear=true;
                for(int A=-1;A<=1;++A)for(int B=-1;B<=1;++B)
                {
                    FHitResult S;if(!Ground(H.ImpactPoint+F*A*145+Side*B*90,S)||S.GetActor()!=*It||CRSurface::At(S)!=CRSurface::Dirt){Clear=false;continue;}
                    Residual=FMath::Max(Residual,float(FMath::Abs(FVector::DotProduct(S.ImpactPoint-H.ImpactPoint,H.ImpactNormal))));
                }
                if(Clear&&Residual>BestRough){BestRough=Residual;Places[2]=H.ImpactPoint;Directions[2]=F;}
            }
        }
        check(BestGrass<FLT_MAX&&BestMud<FLT_MAX&&BestRough>=0);
        for(int I=0;I<3;++I)UE_LOG(LogTemp,Display,TEXT("CR_TERRAIN_PLACE %s %s dir=%s"),Names[I],*Places[I].ToString(),*Directions[I].ToString());
        UE_LOG(LogTemp,Display,TEXT("CR_TERRAIN_CREASE deviation_cm=%.2f"),BestRough);
        Rows.Add(TEXT("surface,variant,stamps,type,normal_z,depth_cm,ground_samples,clipped_samples,max_deviation_cm"));Stage=1;
    }
    if(Camera.IsValid())PC->SetViewTarget(Camera.Get());
    if(Stage==1)
    {
        if(Event.IsValid())Event->Destroy();
        const int Site=Index/3,Variant=Index%3;const FVector P=Places[Site]+FVector(0,0,2),Dir=Directions[Site];
        FActorSpawnParameters Params;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Car=W->SpawnActor<ACRVehicle>(P+FVector(0,0,90),Dir.Rotation(),Params);ProbeCar=Car;Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();Car->SetActorTickEnabled(false);Car->SetActorHiddenInGame(true);
        FMath::RandInit(7191+Variant);
        Event=ACRRunoverFX::Spawn(W,P,Dir*900,Car,nullptr,Variant);
        check(Event.IsValid()&&Event->Stamps.Num()==1);
        for(int Step=0;Step<17;++Step){Car->SetActorLocation(Car->GetActorLocation()+Dir*28,false,nullptr,ETeleportType::TeleportPhysics);Car->ParkOnGround();Event->SampleTyres();}
        Car->Destroy();
        const FVector Side(-Dir.Y,Dir.X,0),Focus=P+Dir*120,Offset=Dir*170-Side*380+FVector(0,0,720);
        Camera->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());
        const auto& S=Event->Stamps[0];const FVector N(S.Normal),T(S.Direction),B=FVector::CrossProduct(N,T);
        int Samples=0,Clipped=0;float Deviation=0;
        for(int X=-4;X<=4;++X)for(int Y=-4;Y<=4;++Y)
        {
            const FVector Q=FVector(S.Position)+T*(Y/4.f*S.Size.Y*.49)+B*(X/4.f*S.Size.X*.49);FHitResult H;
            if(!Ground(Q,H))continue;const float Depth=FMath::Abs(FVector::DotProduct(H.ImpactPoint-FVector(S.Position),N));
            ++Samples;Deviation=FMath::Max(Deviation,Depth);if(Depth>Event->Decals[0]->DecalSize.X)++Clipped;
        }
        FHitResult H;check(Ground(P,H));check(Samples==81&&Clipped==0);
        ProbeCar=nullptr;
        Rows.Add(FString::Printf(TEXT("%s,%02d,%d,%d,%.3f,%.2f,%d,%d,%.2f"),Names[Site],Variant+1,Event->Stamps.Num(),int(CRSurface::At(H)),H.ImpactNormal.Z,Event->Decals[0]->DecalSize.X,Samples,Clipped,Deviation));
        UE_LOG(LogTemp,Display,TEXT("CR_TERRAIN_SAMPLE %s"),*Rows.Last());At=Now;Stage=2;
    }
    if(Stage==2&&Now-At>.8f)
    {
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder,FString::Printf(TEXT("%s-%02d.png"),Names[Index/3],Index%3+1)),false,false);At=Now;Stage=3;
    }
    if(Stage==3&&Now-At>.25f)
    {
        if(++Index==9){FFileHelper::SaveStringArrayToFile(Rows,*FPaths::Combine(Folder,TEXT("render-data.csv")));UE_LOG(LogTemp,Display,TEXT("CR_RUNOVER_TERRAIN_OK frames=9 surfaces=3"));FPlatformMisc::RequestExitWithStatus(false,0);Stage=4;}else Stage=1;
    }
    if(Now>150){UE_LOG(LogTemp,Error,TEXT("CR_RUNOVER_TERRAIN_FAILED stage=%d index=%d"),Stage,Index);FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
