#include "CRGame.h"
#include "CRGroundDamage.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
void CRFootMobilityNetQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRFootMobilityNetQA")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    const float Now=W->GetTimeSeconds();static int Stage=0;static float At=0,Ready=0;static FVector Start;
    auto Fail=[](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_FOOT_NET_FAILED %s"),Why);FPlatformMisc::RequestExitWithStatus(false,1);};
    if(PC->HasAuthority())
    {
        if(Stage==0&&Now>6)
        {
            if(auto* S=W->GetGameState<ACRGameState>()){S->EndTime=Now+100;S->StartTime=Now;}
            if(D->Vehicle)D->ExitVehicle(false);D->SetActorLocation(FVector(-2500,2000,92));D->GetCharacterMovement()->StopMovementImmediately();D->FootDashReadyAt=0;
            D->PickupNotice=TEXT("FootNetReady");D->ForceNetUpdate();Start=D->GetActorLocation();Stage=1;At=Now;
            auto* Car=W->SpawnActor<ACRVehicle>(FVector(-1000,2000,130),FRotator::ZeroRotator);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();Car->Damage(10000);
            auto* Mine=W->SpawnActor<ACRMine>(FVector(2000,-2000,8),FRotator::ZeroRotator);Mine->Detonate();
            UE_LOG(LogTemp,Display,TEXT("CR_FOOT_NET_READY"));
        }
        if(Stage==1&&D->FootDashReadyAt>Now){Stage=2;At=Now;Ready=D->FootDashReadyAt;}
        if(Stage==2&&Now-At>1.f)
        {
            const float Dist=FVector::Dist2D(Start,D->GetActorLocation());
            UE_LOG(LogTemp,Display,TEXT("CR_FOOT_NET_MEASURE distance=%.1f ready=%.3f actual=%.3f z=%.1f"),Dist,Ready,D->FootDashReadyAt,D->GetActorLocation().Z);
            if(Dist<400||Dist>700||!FMath::IsNearlyEqual(Ready,D->FootDashReadyAt,.01f)){Fail(TEXT("authoritative dash distance/cooldown"));return;}
            D->PickupNotice=FString::Printf(TEXT("FootNetDone:%.1f"),Dist);D->ForceNetUpdate();Stage=3;At=Now;
            UE_LOG(LogTemp,Display,TEXT("CR_FOOT_NET_SERVER_OK distance=%.1f"),Dist);
        }
        if(Stage==3&&D->FootWaveReadyAt>D->Time()){Stage=4;At=Now;Ready=D->FootWaveReadyAt;}
        if(Stage==4&&Now-At>.7f)
        {
            if(!FMath::IsNearlyEqual(Ready,D->FootWaveReadyAt,.01f)){Fail(TEXT("server wave spam cooldown"));return;}
            D->PickupNotice=TEXT("FootNetWaveDone");D->ForceNetUpdate();Stage=5;At=Now;
            UE_LOG(LogTemp,Display,TEXT("CR_FOOT_NET_WAVE_SERVER_OK"));
        }
        if(Stage==5&&Now-At>4){FPlatformMisc::RequestExitWithStatus(false,0);Stage=99;}
    }
    else
    {
        if(Stage==0&&D->PickupNotice==TEXT("FootNetReady"))
        {
            // Place both peers on the test pad before measuring the ability.
            // Autonomous proxies can still be at the original spawn until their
            // first movement correction; that setup teleport is not hop distance.
            D->SetActorLocation(FVector(-2500,2000,92),false,nullptr,ETeleportType::TeleportPhysics);
            D->GetCharacterMovement()->StopMovementImmediately();Stage=1;At=Now;
        }
        if(Stage==1&&Now-At>.8f&&D->CanFootDash())
        {Start=D->GetActorLocation();D->StartFootDash(FVector(1,0,0));Ready=D->FootDashReadyAt;Stage=2;At=Now;}
        if(Stage==2&&Now-At>.06f)
        {
            D->StartFootDash(FVector(0,1,0));
            if(!FMath::IsNearlyEqual(Ready,D->FootDashReadyAt,.01f)){Fail(TEXT("client repeated dash"));return;}
            Stage=3;
        }
        if(Stage==3&&D->PickupNotice.StartsWith(TEXT("FootNetDone:")))
        {
            const float Dist=FVector::Dist2D(Start,D->GetActorLocation());bool Hole=false;
            for(TActorIterator<ACRGroundDamage> It(W);It;++It)for(const auto& Dent:It->Dents)
            {
                FHitResult H;W->LineTraceSingleByObjectType(H,Dent.Point+FVector(0,0,70),Dent.Point-FVector(0,0,70),FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams());
                Hole|=H.bBlockingHit&&Dent.Point.Z-H.ImpactPoint.Z>17;
            }
            const float ServerDistance=FCString::Atof(*D->PickupNotice.RightChop(12));
            UE_LOG(LogTemp,Display,TEXT("CR_FOOT_NET_CLIENT_MEASURE distance=%.1f server=%.1f crater=%d speed=%.1f"),Dist,ServerDistance,Hole?1:0,D->GetVelocity().Size());
            if(Dist<400||Dist>700||FMath::Abs(Dist-ServerDistance)>35||!Hole){Fail(TEXT("client prediction or replicated car crater"));return;}
            UE_LOG(LogTemp,Display,TEXT("CR_FOOT_NET_CLIENT_OK distance=%.1f crater=1"),Dist);
            D->UseFootWave();D->UseFootWave();Stage=4;At=Now;
        }
        if(Stage==4&&D->PickupNotice==TEXT("FootNetWaveDone"))
        {
            if(D->FootWaveReadyAt-D->Time()<5){Fail(TEXT("replicated wave cooldown"));return;}
            int Holes=0;for(TActorIterator<ACRGroundDamage> It(W);It;++It)Holes+=It->Dents.Num();
            if(Holes<2){Fail(TEXT("replicated mine crater"));return;}
            UE_LOG(LogTemp,Display,TEXT("CR_FOOT_NET_WAVE_CLIENT_OK craters=%d"),Holes);Stage=99;
        }
    }
    if(Stage!=99&&Now>60){Fail(TEXT("timeout"));Stage=99;}
#endif
}
