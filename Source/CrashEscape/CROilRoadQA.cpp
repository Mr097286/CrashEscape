#include "CRChaosAbilities.h"
#include "CRPickups.h"
#include "CRWindingTrack.h"
#include "CRConceptRoute.h"
#include "CRBowl.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "ProceduralMeshComponent.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

void CROilRoadQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CROilRoadQA")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    static int Stage=0;static float At=0;static bool ShotTaken=false,Buried=false;
    static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACameraActor> View;static TWeakObjectPtr<ACRRoadTrap> Oil;
    FString Place=TEXT("circuit"),Run=TEXT("before");FParse::Value(FCommandLine::Get(),TEXT("OilGround="),Place);FParse::Value(FCommandLine::Get(),TEXT("OilRun="),Run);
    const bool Right=FParse::Param(FCommandLine::Get(),TEXT("OilRight")),Still=FParse::Param(FCommandLine::Get(),TEXT("OilStill"));
    const float Now=W->GetTimeSeconds();
    auto Fail=[&](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_OIL_ROAD_FAILED %s place=%s"),Why,*Place);Stage=99;FPlatformMisc::RequestExitWithStatus(false,1);};
    auto Key=[&](FKey K,bool Down){PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));};
    auto Shot=[&](const TCHAR* Suffix){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/OilTrailFix-2026-10-14"),Run+TEXT("-")+Place+Suffix+TEXT(".png")),true,false);};
    auto Focus=[&](){const FVector P=Oil.IsValid()?FMath::Lerp(Oil->GetActorLocation(),Car->GetActorLocation(),.45f):Car->GetActorLocation();const FVector Offset=Car->GetActorForwardVector()*-950+Car->GetActorRightVector()*-900+FVector(0,0,1000);View->SetActorLocationAndRotation(P+Offset,(-Offset).Rotation());PC->SetViewTarget(View.Get());};
    if(Stage==0&&Now>5)
    {
        for(TActorIterator<ACRDriver> It(W);It;++It)if(It->bBot)It->SetActorTickEnabled(false);
        for(TActorIterator<ACRPowerup> It(W);It;++It)It->SetActorTickEnabled(false);
        if(auto* S=W->GetGameState<ACRGameState>()){S->StartTime=Now;S->EndTime=Now+300;}
        if(D->Vehicle)D->ExitVehicle(false);
        FVector Pos=ACRWindingTrack::CircuitPoint(.12f)+FVector(0,0,120);FRotator Rot=(ACRWindingTrack::CircuitPoint(.121f)-Pos+FVector(0,0,120)).Rotation();Rot.Pitch=Rot.Roll=0;
        if(Place==TEXT("dirt")){Pos=FVector(-2200,-1200,120);Rot=FRotator::ZeroRotator;}
        if(Place==TEXT("bank")){Pos=FVector(-3900,3800,400);Rot=FRotator::ZeroRotator;}
        if(Place==TEXT("bridge"))for(TActorIterator<ACRConceptRoute> It(W);It;++It)if(It->Zone==1&&!It->bDirt&&It->RouteLength()>3000){const float Len=It->RouteLength()*.45f;Pos=It->RoutePoint(Len)+FVector(0,0,140);Rot=It->RouteDirection(Len).Rotation();break;}
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        int32 Kind=int32(ECRVehicleKind::Trap);FParse::Value(FCommandLine::Get(),TEXT("OilCar="),Kind);
        Car=W->SpawnActor<ACRVehicle>(Pos,Rot,P);Car->Configure(ECRVehicleKind(FMath::Clamp(Kind,0,13)));Car->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,-260,80));if(!D->Enter(Car.Get())){Fail(TEXT("enter"));return;}
        D->HeldAbility=Right?ECRPickupKind::Rocket:ECRPickupKind::None;D->SecondaryAbility=ECRPickupKind::None;D->AbilityReady=D->SecondaryAbilityReady=0;
        auto* Orb=W->SpawnActor<ACRPowerup>(Car->GetActorLocation()+FVector(0,0,40),FRotator::ZeroRotator,P);Orb->Kind=ECRPickupKind::Oil;Orb->RefreshPickup();
        View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(65);Focus();At=Now;Stage=1;
    }
    if(Stage==1&&Now-At>1)
    {
        if((Right?D->SecondaryAbility:D->HeldAbility)!=ECRPickupKind::Oil){Fail(TEXT("automatic sphere pickup"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_OIL_ROAD_PICKUP_OK slot=%d pos=%s grounded=%d"),Right?1:0,*Car->GetActorLocation().ToString(),Car->GroundedWheels);
        if(!Still)Key(EKeys::W,true);At=Now;Stage=2;
    }
    if(Stage==2&&Now-At>.7f){Key(Right?EKeys::RightMouseButton:EKeys::LeftMouseButton,true);At=Now;Stage=3;}
    if(Stage==3&&Now-At>.12f)
    {
        Key(Right?EKeys::RightMouseButton:EKeys::LeftMouseButton,false);
        for(TActorIterator<ACRRoadTrap> It(W);It;++It)if(It->Kind==ECRPickupKind::Oil&&It->GetOwner()==D)Oil=*It;
        if(!Oil.IsValid()){Fail(TEXT("mouse activation"));return;}
        if((Right?D->SecondaryAbility:D->HeldAbility)!=ECRPickupKind::None){Fail(TEXT("slot not consumed"));return;}
        At=Now;Stage=4;
    }
    if(Stage==4)
    {
        Focus();if(!ShotTaken&&Now-At>1.2f){Shot(TEXT("-emitting"));ShotTaken=true;}
        if(Now-At>2.5f)
        {
            Key(EKeys::W,false);Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Shot(TEXT("-trail"));
            int Covered=0,Hidden=0;float Worst=FLT_MAX;
            struct FTriangle{FVector A,B,C;FBox2D Bounds;};TArray<FTriangle> Road;
            const FBox OilBounds=Oil->Surface->Bounds.GetBox().ExpandBy(50);
            auto Gather=[&](UProceduralMeshComponent* Mesh,TArray<int32> Sections)
            {
                for(int Sec:Sections)if(auto* M=Mesh->GetProcMeshSection(Sec);M&&M->bSectionVisible)for(int T=0;T+2<M->ProcIndexBuffer.Num();T+=3)
                {
                    const FTransform F=Mesh->GetComponentTransform();FTriangle Tr;
                    Tr.A=F.TransformPosition(M->ProcVertexBuffer[M->ProcIndexBuffer[T]].Position);Tr.B=F.TransformPosition(M->ProcVertexBuffer[M->ProcIndexBuffer[T+1]].Position);Tr.C=F.TransformPosition(M->ProcVertexBuffer[M->ProcIndexBuffer[T+2]].Position);
                    FBox Bounds(ForceInit);Bounds+=Tr.A;Bounds+=Tr.B;Bounds+=Tr.C;if(!Bounds.Intersect(OilBounds))continue;
                    Tr.Bounds=FBox2D(ForceInit);Tr.Bounds+=FVector2D(Tr.A);Tr.Bounds+=FVector2D(Tr.B);Tr.Bounds+=FVector2D(Tr.C);Road.Add(Tr);
                }
            };
            for(TActorIterator<ACRWindingTrack> It(W);It;++It)Gather(It->Road,{0,1});
            for(TActorIterator<ACRConceptRoute> It(W);It;++It)Gather(It->Road,{0,2,4,5});
            // At BeginPlay the bowl's floor/bank are moved into small visible
            // crater tiles. The original sections are deliberately hidden.
            for(TActorIterator<ACRBowl> It(W);It;++It)
            {
                TArray<UProceduralMeshComponent*> Parts;It->GetComponents(Parts);
                for(auto* Part:Parts)Gather(Part,Part==It->Surface?TArray<int32>{0,2,3,6}:TArray<int32>{0});
            }
            // Check rendered vertices, including end caps, against actual visible
            // triangles. Looking only at collision samples missed this regression.
            if(const auto* Mesh=Oil->Surface->GetProcMeshSection(0))for(const auto& Vertex:Mesh->ProcVertexBuffer)
            {
                if(Vertex.Color.A<128)continue;const FVector P=Oil->Surface->GetComponentTransform().TransformPosition(Vertex.Position);float Top=-FLT_MAX;
                for(const auto& Tr:Road)
                {
                    if(!Tr.Bounds.IsInsideOrOn(FVector2D(P)))continue;
                    const FVector A=Tr.A,B=Tr.B,C=Tr.C;auto Cross=[](FVector X,FVector Y){return X.X*Y.Y-X.Y*Y.X;};const double Den=Cross(B-A,C-A);if(FMath::Abs(Den)<.001)continue;
                    const double U=Cross(P-A,C-A)/Den,V=Cross(B-A,P-A)/Den;if(U<-.00001||V<-.00001||U+V>1.00001)continue;
                    const float Z=A.Z+U*(B.Z-A.Z)+V*(C.Z-A.Z);if(FMath::Abs(Z-P.Z)<35)Top=FMath::Max(Top,Z);
                }
                if(Top==-FLT_MAX)continue;const float Clearance=P.Z-Top;++Covered;Worst=FMath::Min(Worst,Clearance);if(Clearance<.1f)++Hidden;
            }
            UE_LOG(LogTemp,Display,TEXT("CR_OIL_ROAD_RESULT place=%s samples=%d covered=%d hidden=%d lowest_clearance=%.2f length=%.1f"),*Place,Oil->OilSamples.Num(),Covered,Hidden,Worst,FVector::Dist2D(Oil->OilSamples[0].Center,Oil->OilSamples.Last().Center));
            Buried=Hidden>0||Covered==0;At=Now;Stage=5;
        }
    }
    if(Stage==5&&Now-At>.5f){if(Buried){Fail(TEXT("slick buried under visible asphalt"));return;}if(!Still&&Oil->OilSamples.Num()<5){Fail(TEXT("trail too short"));return;}UE_LOG(LogTemp,Display,TEXT("CR_OIL_ROAD_OK pickup=automatic input=mouse place=%s"),*Place);Stage=99;FPlatformMisc::RequestExitWithStatus(false,0);}
    if(Now>35&&Stage!=99)Fail(TEXT("timeout"));
#endif
}
