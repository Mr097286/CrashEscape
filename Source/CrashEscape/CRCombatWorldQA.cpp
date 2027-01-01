#include "CRGame.h"
#include "CRBowl.h"
#include "CRPickups.h"
#include "CRWindingTrack.h"
#include "CRDestructibleProp.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
static void TrackExpansionVisuals(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRTrackExpansionVisuals")))return;
    auto* W=PC->GetWorld();const float Now=W->GetTimeSeconds();static int Stage=0;static float At=0;
    static TWeakObjectPtr<ACameraActor> View;static TWeakObjectPtr<ACRDestructibleProp> Prop;
    auto Camera=[&](FVector Focus,FVector Offset){View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());PC->SetViewTarget(View.Get());};
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),Name),false,false);UE_LOG(LogTemp,Display,TEXT("CR_TRACK_SHOT %s"),Name);};
    if(Stage==0&&Now>7)
    {
        check(TActorIterator<ACRWindingTrack>(W));int32 Props=0,OuterOrbs=0;
        float Best=FLT_MAX;for(TActorIterator<ACRDestructibleProp> It(W);It;++It){++Props;const float D=FVector::DistSquared(It->GetActorLocation(),ACRWindingTrack::CircuitPoint(.16f));if(It->Kind==ECRPropKind::Concrete&&ACRBowl::BoundaryDistance(It->GetActorLocation())>2800&&D<Best){Best=D;Prop=*It;}}
        for(TActorIterator<ACRPowerup> It(W);It;++It)OuterOrbs+=ACRBowl::BoundaryDistance(It->GetActorLocation())>2800;
        check(Props>=130&&OuterOrbs>=5&&Prop.IsValid());
        int32 GroundChecks=0;for(int32 i=0;i<96;++i){const FVector P=ACRWindingTrack::CircuitPoint(i/96.f);FHitResult H;check(W->LineTraceSingleByChannel(H,P+FVector(0,0,500),P-FVector(0,0,100),ECC_Visibility));check(H.ImpactNormal.Z>.98f&&FMath::Abs(H.ImpactPoint.Z)<5);++GroundChecks;}
        UE_LOG(LogTemp,Display,TEXT("CR_TRACK_MAP_AUDIT destructibles=%d outer_pickups=%d clear_road_samples=%d"),Props,OuterOrbs,GroundChecks);
        View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(60);PC->ConsoleCommand(TEXT("r.SetRes 1600x1000w"));
        Camera(FVector(0,0,100),FVector(-19500,-21000,26500));At=Now;Stage=1;
    }
    if(Stage==1&&Now-At>1){Shot(TEXT("track-expanded-overview.png"));At=Now;Stage=2;}
    if(Stage==2&&Now-At>.3f){const FVector P=ACRWindingTrack::CircuitPoint(.17f);Camera(P,FVector(2000,-3600,2600));At=Now;Stage=3;}
    if(Stage==3&&Now-At>.8f){Shot(TEXT("track-winding-road.png"));At=Now;Stage=4;}
    if(Stage==4&&Now-At>.3f){Camera(Prop->Mesh->Bounds.Origin,-Prop->GetActorRightVector()*1000+Prop->GetActorForwardVector()*650+FVector(0,0,550));At=Now;Stage=5;}
    if(Stage==5&&Now-At>.8f){Shot(TEXT("track-barrier-before.png"));At=Now;Stage=55;}
    if(Stage==55&&Now-At>.25f){Prop->ReceiveImpact(1200,Prop->Mesh->Bounds.Origin,PC);At=Now;Stage=6;}
    if(Stage==6&&Now-At>.9f){check(Prop->DamageStage==1);Shot(TEXT("track-barrier-chipped.png"));At=Now;Stage=66;}
    if(Stage==66&&Now-At>.25f){Prop->ReceiveImpact(2450,Prop->Mesh->Bounds.Origin,PC);At=Now;Stage=7;}
    if(Stage==7&&Now-At>.2f){check(Prop->DamageStage==3&&Prop->Mesh->GetCollisionEnabled()==ECollisionEnabled::NoCollision);Shot(TEXT("track-barrier-broken.png"));At=Now;Stage=8;}
    if(Stage==8&&Now-At>.6f){UE_LOG(LogTemp,Display,TEXT("CR_TRACK_EXPANSION_VISUALS_OK"));FPlatformMisc::RequestExitWithStatus(false,0);}
    if(Now>35){UE_LOG(LogTemp,Error,TEXT("CR_TRACK_EXPANSION_VISUALS_FAILED stage=%d"),Stage);FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
void CRCombatWorldVisuals(ACRController* PC)
{
    extern void CRRunoverVisuals(ACRController*);CRRunoverVisuals(PC);
    extern void CRTrackPropVisuals(ACRController*);
    CRTrackPropVisuals(PC);
    extern void CRConceptArenaVisuals(ACRController*);
    CRConceptArenaVisuals(PC);
    extern void CRRollingTerrainVisuals(ACRController*);
    CRRollingTerrainVisuals(PC);
    TrackExpansionVisuals(PC);
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRCombatWorldVisuals")))return;
    auto* W=PC->GetWorld();const float Now=W->GetTimeSeconds();static int Stage=0;static float At=0;
    static TWeakObjectPtr<ACameraActor> View;static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACRBowl> Bowl;
    auto Camera=[&](FVector Focus,FVector Offset){View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());PC->SetViewTarget(View.Get());};
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),Name),false,false);UE_LOG(LogTemp,Display,TEXT("CR_COMBAT_WORLD_SHOT %s"),Name);};
    if(Stage==0&&Now>7)
    {
        for(TActorIterator<ACRBowl> It(W);It;++It)Bowl=*It;check(Bowl.IsValid());
        TArray<ACRPowerup*> Orbs;int Zones[3]={};for(TActorIterator<ACRPowerup> It(W);It;++It){Orbs.Add(*It);++Zones[It->SpawnZone];}
        check(Orbs.Num()==79);for(int i=0;i<3;++i)check(Zones[i]>=8);
        for(int i=0;i<Orbs.Num();++i)for(int j=i+1;j<Orbs.Num();++j)check(FVector::Dist2D(Orbs[i]->GetActorLocation(),Orbs[j]->GetActorLocation())>=(Orbs[i]->Kind==Orbs[j]->Kind?2399:1249));
        UE_LOG(LogTemp,Display,TEXT("CR_ACTUAL_MAP_PICKUPS count=%d centre=%d bank=%d outside=%d"),Orbs.Num(),Zones[0],Zones[1],Zones[2]);
        for(auto* O:Orbs)O->SetActorHiddenInGame(true);
        View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(55);
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;Car=W->SpawnActor<ACRVehicle>(FVector(-2250,-1000,100),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();
        PC->ConsoleCommand(TEXT("r.SetRes 1600x1000w"));Camera(Car->GetActorLocation()+FVector(25,0,60),FVector(520,-640,230));Stage=1;At=Now;
    }
    if(Stage==1&&Now-At>1){Shot(TEXT("combat-car-before.png"));Stage=2;At=Now;}
    if(Stage==2&&Now-At>.25f){Car->Damage(34,Car->GetActorTransform().TransformPosition(FVector(65,-111,65)));Car->Damage(24,Car->GetActorTransform().TransformPosition(FVector(215,-65,35)));Car->bCoasting=false;check(Car->Dents.Num()==2);Stage=3;At=Now;}
    if(Stage==3&&Now-At>.6f){Shot(TEXT("combat-car-dents.png"));Stage=4;At=Now;}
    if(Stage==4&&Now-At>.3f){Car->RepairAtGarage();check(Car->Dents.IsEmpty());Camera(FVector(-3400,-2000,-2),FVector(950,-1350,1150));Stage=5;At=Now;}
    if(Stage==5&&Now-At>.8f){Shot(TEXT("combat-water.png"));Stage=15;At=Now;}
    if(Stage==15&&Now-At>.3f){const FVector P=ACRBowl::PointOnPerimeter(.66f)+FVector(0,0,65);const FVector N=FVector(P.X,P.Y,0).GetSafeNormal2D();FHitResult H;check(W->LineTraceSingleByChannel(H,P-N*250,P+N*250,ECC_Visibility));Bowl->HitBarrier(P,1500,Car.Get());Camera(P,FVector(-1150,-650,700));Stage=6;At=Now;}
    if(Stage==6&&Now-At>.8f){Shot(TEXT("combat-wall-cracked.png"));Stage=7;At=Now;}
    if(Stage==7&&Now-At>.6f){Bowl->HitBarrier(ACRBowl::PointOnPerimeter(.66f)+FVector(0,0,65),1500,Car.Get());Stage=16;At=Now;}
    if(Stage==16&&Now-At>.4f){check(Bowl->BarrierDamage.Contains(2));Shot(TEXT("combat-wall-second-hit.png"));Stage=17;At=Now;}
    if(Stage==17&&Now-At>.9f){Bowl->HitBarrier(ACRBowl::PointOnPerimeter(.66f)+FVector(0,0,65),1500,Car.Get());Stage=8;At=Now;}
    if(Stage==8&&Now-At>.35f){check(Bowl->BarrierDamage.Contains(3));Shot(TEXT("combat-wall-open.png"));Stage=9;At=Now;}
    if(Stage==9&&Now-At>.5f){for(TActorIterator<ACRPowerup> It(W);It;++It)It->SetActorHiddenInGame(false);Camera(FVector(0,0,150),FVector(-13000,-15000,15500));Stage=10;At=Now;}
    if(Stage==10&&Now-At>.8f){Shot(TEXT("combat-pickup-distribution.png"));Stage=11;At=Now;}
    if(Stage==11&&Now-At>.5f){UE_LOG(LogTemp,Display,TEXT("CR_COMBAT_WORLD_VISUALS_OK pickup distances, dents/repair, water, cracked/open barriers"));FPlatformMisc::RequestExitWithStatus(false,0);}
    if(Now>35){UE_LOG(LogTemp,Error,TEXT("CR_COMBAT_WORLD_VISUALS_FAILED stage=%d"),Stage);FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
