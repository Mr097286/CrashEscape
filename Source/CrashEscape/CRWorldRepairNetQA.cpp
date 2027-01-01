#include "CRGame.h"
#include "CRGroundDamage.h"
#include "CRRunoverFX.h"
#include "CRConceptRoute.h"
#include "CRBombShard.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
void CRWorldRepairNetQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRWorldRepairNetQA")))return;
    auto* W=PC->GetWorld();const float Now=W->GetTimeSeconds();static int Stage=0;static float At=0;static TWeakObjectPtr<ACRBombShard> Piece;static TWeakObjectPtr<ACRVehicle> Wreck;
    if(PC->HasAuthority())
    {
        if(Stage==0&&Now>7)
        {
            if(auto* S=W->GetGameState<ACRGameState>())S->EndTime=Now+200;
            FHitResult H;
            const FVector Target(16198,-5394,416);
            W->LineTraceSingleByObjectType(H,Target+FVector(0,0,200),Target-FVector(0,0,200),FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams(SCENE_QUERY_STAT(NetDent),true));
            if(!ACRGroundDamage::Impact(W,H,110))
            {UE_LOG(LogTemp,Error,TEXT("CR_WORLD_NET_FAILED dent receiver=%s component=%s hit=%d"),*GetNameSafe(H.GetActor()),*GetNameSafe(H.GetComponent()),H.bBlockingHit);FPlatformMisc::RequestExitWithStatus(false,1);Stage=2;return;}
            FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            Wreck=W->SpawnActor<ACRVehicle>(FVector(-1800,-3500,130),FRotator::ZeroRotator,P);Wreck->Configure(ECRVehicleKind::Trap);Wreck->ParkOnGround();Wreck->bAlwaysRelevant=true;Wreck->Damage(100000);
            Piece=W->SpawnActor<ACRBombShard>(FVector(-1550,-3300,130),FRotator::ZeroRotator,P);Piece->Asset=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));Piece->SetActorScale3D(FVector(.5));Piece->bAlwaysRelevant=true;Piece->Launch(FVector(60,0,0),FVector(0,45,0));
            ACRRunoverFX::Spawn(W,FVector(-1800,-3100,0),FVector(1,0,0),nullptr,nullptr,11,true);
            Stage=1;At=Now;UE_LOG(LogTemp,Display,TEXT("CR_WORLD_NET_READY crater=1 wreck=1 shard=1 radial=1"));
        }
        if(Stage==1&&Now-At>30)
        {
            int Players=0;for(TActorIterator<ACRDriver> It(W);It;++It)Players+=It->IsPlayerControlled();
            const bool Good=Players>=2&&Piece.IsValid()&&Wreck.IsValid()&&Piece->Body->GetCollisionResponseToChannel(ECC_PhysicsBody)==ECR_Block;
            if(Good){UE_LOG(LogTemp,Display,TEXT("CR_WORLD_NET_SERVER_OK players=%d persistent_seconds=%.1f"),Players,Now-At);}
            else {UE_LOG(LogTemp,Error,TEXT("CR_WORLD_NET_FAILED persistence players=%d"),Players);}
            FPlatformMisc::RequestExitWithStatus(false,Good?0:1);Stage=2;
        }
    }
    else if(Stage==0)
    {
        ACRGroundDamage* Damage=nullptr;for(TActorIterator<ACRGroundDamage> It(W);It;++It)Damage=*It;
        ACRBombShard* Shard=nullptr;for(TActorIterator<ACRBombShard> It(W);It;++It)if(It->Asset&&It->Asset->GetName()==TEXT("Cube"))Shard=*It;
        bool HasWreck=false;for(TActorIterator<ACRVehicle> It(W);It;++It)HasWreck|=It->Health<=0&&!It->bBombShattered;
        bool HasRadial=false;for(TActorIterator<ACRRunoverFX> It(W);It;++It)HasRadial|=It->bRadial&&It->Stamps.Num()>6&&!It->EchoVisible();
        if(Damage&&!Damage->Dents.IsEmpty()&&Shard&&HasWreck&&HasRadial&&Shard->Body->GetCollisionResponseToChannel(ECC_PhysicsBody)==ECR_Block)
        {
            const auto& Dent=Damage->Dents[0];FHitResult H;
            W->LineTraceSingleByObjectType(H,Dent.Point+Dent.Normal*80,Dent.Point-Dent.Normal*80,FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams(SCENE_QUERY_STAT(ClientDent),true));
            const float Depth=FVector::DotProduct(Dent.Point-H.ImpactPoint,Dent.Normal);
            if(H.bBlockingHit&&Depth>17&&Depth<28)
            {UE_LOG(LogTemp,Display,TEXT("CR_WORLD_NET_CLIENT_OK depth_cm=%.2f wreck=1 physical_shard=1 radial=1 lifetime=%.1f"),Depth,Shard->GetLifeSpan());Stage=1;}
        }
        if(Now>60){UE_LOG(LogTemp,Error,TEXT("CR_WORLD_NET_FAILED client timeout damage=%d shard=%d wreck=%d"),Damage!=nullptr,Shard!=nullptr,HasWreck);FPlatformMisc::RequestExitWithStatus(false,1);Stage=2;}
    }
#endif
}
