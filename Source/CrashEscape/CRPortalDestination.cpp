#include "CRChaosAbilities.h"
#include "CRBowl.h"
#include "CRWindingTrack.h"
#include "CRConceptRoute.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"

// Keep some incoming drift without launching a car across the road on release.
FVector CRChaos::PortalExitVelocity(const FVector& Incoming)
{
    const FVector V=Incoming.GetClampedToMaxSize2D(450);
    return FVector(V.X,V.Y,-120);
}

bool CRChaos::FindPortalDestination(ACRVehicle* C,const FVector& Source,FVector& Destination)
{
    if(!C)return false;
    UWorld* W=C->GetWorld();
    const auto* State=W->GetGameState<ACRGameState>();
    const float Now=State?State->GetServerWorldTimeSeconds():W->GetTimeSeconds();
    TArray<ACRConceptRoute*> Routes;
    for(TActorIterator<ACRConceptRoute> It(W);It;++It)
        if(It->Zone>0&&!It->bJump&&It->RouteLength()>2500)Routes.Add(*It);
    FCollisionQueryParams Q(SCENE_QUERY_STAT(PortalDestination),false,C);
    if(C->Driver)Q.AddIgnoredActor(C->Driver);
    const FQuat Yaw=FRotator(0,C->GetActorRotation().Yaw,0).Quaternion();
    const FVector Extent=C->Collision->GetScaledBoxExtent()+FVector(50,50,120);
    const FVector Drift=PortalExitVelocity(C->GetVelocity())*FVector(1,1,0);
    // Two seconds of drift is conservative for the game's stronger falling gravity.
    // Check the entire corridor, including the landing footprint and exit clearance.
    for(int32 Attempt=0;Attempt<96;++Attempt)
    {
        FVector P; const int32 Region=FMath::RandHelper(4);
        if(Region==0)P=FVector(FMath::FRandRange(-5800.f,5800.f),FMath::FRandRange(-3800.f,3800.f),0);
        else if(Region==1)P=ACRBowl::PointOnPerimeter(FMath::FRandRange(0,2*PI),-FMath::FRandRange(1400.f,5500.f));
        else if(Region==2||Routes.IsEmpty())P=ACRWindingTrack::CircuitPoint(FMath::FRand());
        else {auto* R=Routes[FMath::RandHelper(Routes.Num())];P=R->RoutePoint(R->RouteLength()*FMath::FRandRange(.12f,.88f));}
        if(FVector::DistSquared2D(P,Source)<FMath::Square(2200.f))continue;
        FHitResult Ground;
        if(!W->LineTraceSingleByObjectType(Ground,P+FVector(0,0,5000),P-FVector(0,0,2500),FCollisionObjectQueryParams(ECC_WorldStatic),Q))continue;
        if(Ground.ImpactNormal.Z<.88f||ACRBowl::IsWaterAt(Ground.ImpactPoint))continue;
        if(auto* R=Cast<ACRConceptRoute>(Ground.GetActor());R&&R->ContainsWater(Ground.ImpactPoint))continue;
        const FVector Base=Ground.ImpactPoint;
        // A roof, ledge, pool edge or collapsed road is not a safe landing area.
        bool Clear=true;
        for(float DX:{-1.f,0.f,1.f})for(float DY:{-1.f,0.f,1.f})
        {
            FVector Sample=Base+Yaw.RotateVector(FVector(DX*(Extent.X+220),DY*(Extent.Y+220),0));
            FHitResult H;
            if(!W->LineTraceSingleByObjectType(H,Sample+FVector(0,0,180),Sample-FVector(0,0,220),FCollisionObjectQueryParams(ECC_WorldStatic),Q)||
                H.GetActor()!=Ground.GetActor()||H.ImpactNormal.Z<.86f||FMath::Abs(H.ImpactPoint.Z-Base.Z)>95||ACRBowl::IsWaterAt(H.ImpactPoint))
            {Clear=false;break;}
            if(auto* R=Cast<ACRConceptRoute>(H.GetActor());R&&R->ContainsWater(H.ImpactPoint)){Clear=false;break;}
        }
        if(!Clear)continue;
        const FVector Exit=Base+FVector(0,0,2500);
        for(TActorIterator<ACRVehicle> It(W);It;++It)
        {
            if(*It==C)continue;
            // Reserve immediately, also across traps triggered in the same frame.
            if((It->IsTeleporting()||Now<It->TeleportImmuneUntil)&&
                FVector::DistSquared2D(It->PortalState.Destination,Exit)<FMath::Square(1800.f)){Clear=false;break;}
            if(FVector::DistSquared2D(It->GetActorLocation(),Base)<FMath::Square(650.f)){Clear=false;break;}
        }
        if(!Clear)continue;
        FHitResult H;
        const FVector Bottom=Base+FVector(0,0,Extent.Z+105);
        if(W->SweepSingleByChannel(H,Exit,Bottom,Yaw,ECC_Visibility,FCollisionShape::MakeBox(Extent),Q)||
           W->SweepSingleByChannel(H,Exit,Bottom+Drift*2.f,Yaw,ECC_Visibility,FCollisionShape::MakeBox(Extent),Q))continue;
        FHitResult DriftGround;
        const FVector End=Base+Drift*2.f;
        if(!W->LineTraceSingleByObjectType(DriftGround,End+FVector(0,0,180),End-FVector(0,0,220),FCollisionObjectQueryParams(ECC_WorldStatic),Q)||
            DriftGround.ImpactNormal.Z<.86f||FMath::Abs(DriftGround.ImpactPoint.Z-Base.Z)>95||ACRBowl::IsWaterAt(DriftGround.ImpactPoint))continue;
        if(auto* R=Cast<ACRConceptRoute>(DriftGround.GetActor());R&&R->ContainsWater(DriftGround.ImpactPoint))continue;
        Destination=Exit;return true;
    }
    return false; // An obstructed map must not strand a vehicle.
}

