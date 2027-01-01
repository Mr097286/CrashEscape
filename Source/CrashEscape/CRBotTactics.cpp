#include "CRGame.h"
#include "CRDriveProfiles.h"
#include "CRBotLearning.h"
#include "CRPickups.h"
#include "CRGameplayExperiments.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"

void ACRDriver::InitBotStyle()
{
    if(bBotStyleAssigned)return;
    // Balanced assignment per world, retained through car changes and respawns.
    int Counts[3]={};
    for(TActorIterator<ACRDriver> I(GetWorld());I;++I)
        if(*I!=this&&I->bBotStyleAssigned&&!I->IsA<ACRMonkey>())++Counts[int(I->BotStyle)];
    int Choice=0;for(int I=1;I<3;++I)if(Counts[I]<Counts[Choice])Choice=I;
    BotStyle=ECRBotStyle(Choice);bBotStyleAssigned=true;
}
float ACRDriver::BotRepairThreshold() const
{return BotStyle==ECRBotStyle::Rammer?.40f:BotStyle==ECRBotStyle::Flanker?.48f:.60f;}

bool ACRDriver::SeekBotRepairOrb()
{
    if(!Vehicle)return false;const auto* S=GetWorld()->GetGameState<ACRGameState>();
    if(S&&S->bOvertime)return false;
    const float Now=Time();const FVector P=Vehicle->GetActorLocation();
    if(!BotRepairOrb.IsValid()||!BotRepairOrb->Available()||FVector::Dist2D(P,BotRepairOrb->GetActorLocation())>4800)BotRepairOrb.Reset();
    if(Now>=BotRepairOrbSearchAt)
    {
        BotRepairOrbSearchAt=Now+.75f;float Best=FMath::Square(4500.f);
        auto* Memory=GetWorld()->GetSubsystem<UCRBotLearning>();
        for(TActorIterator<ACRPowerup> I(GetWorld());I;++I)if(I->Kind==ECRPickupKind::Repair&&I->Available())
        {
            const FVector Goal=I->GetActorLocation();if(FMath::Abs(P.Z-Goal.Z)>350)continue;
            float Cost=FVector::DistSquared2D(P,Goal);
            if(Memory)Cost*=Memory->Cost(UCRBotLearning::Cell(Goal));
            for(TActorIterator<ACRDriver> Other(GetWorld());Other;++Other)
                if(*Other!=this&&Other->BotRepairOrb.Get()==*I&&Other->Vehicle&&!Other->bDead)Cost*=1.8f;
            if(Cost<Best){Best=Cost;BotRepairOrb=*I;}
        }
    }
    if(!BotRepairOrb.IsValid())return false;
    BotIntent=ECRBotIntent::Repair;BotGoal=BotRepairOrb->GetActorLocation();BotTacticGoal=BotGoal;
    if(IsBotTouring()){BotTourKey.Empty();FinishBotTour(false);}
    DriveBotTo(BotGoal,0,false);return true;
}

FVector ACRDriver::BotCombatGoal(ACRDriver* Enemy,bool Final)
{
    if(!Vehicle||!Enemy)return GetActorLocation();
    const FVector P=Vehicle->GetActorLocation(),E=Enemy->Vehicle?Enemy->Vehicle->GetActorLocation():Enemy->GetActorLocation();
    const FVector To=(E-P).GetSafeNormal2D();const float Distance=FVector::Dist2D(P,E),Now=Time();
    const float Lead=FMath::Clamp(Distance/FMath::Max(900.,GetVelocity().Size2D()+400),.08f,.65f);
    const FVector Aim=E+Enemy->GetVelocity()*Lead;
    const FVector Heading=Enemy->Vehicle?Enemy->Vehicle->GetActorForwardVector().GetSafeNormal2D():To;
    const FVector Side(-Heading.Y,Heading.X,0);
    auto SafeZone=[&](FVector G)
    {
        const auto* S=GetWorld()->GetGameState<ACRGameState>();
        if(Final&&S&&CRGameplay::Enabled(GetWorld(),CRGameplay::FinalZone))
        {const float R=FMath::Max(100.f,S->FinalZoneRadius()*.72f);if(G.Size2D()>R){const FVector XY=G.GetSafeNormal2D()*R;G.X=XY.X;G.Y=XY.Y;}}
        return G;
    };
    auto ObstructionCost=[&](const FVector& Goal)
    {
        FCollisionQueryParams Q(SCENE_QUERY_STAT(BotTacticClearance),false,Vehicle);Q.AddIgnoredActor(this);Q.AddIgnoredActor(Enemy);if(Enemy->Vehicle)Q.AddIgnoredActor(Enemy->Vehicle);
        FHitResult H;const FVector Start=P+FVector(0,0,65),End=Goal+FVector(0,0,65);
        float Cost=FVector::Dist2D(P,Goal);
        if(GetWorld()->SweepSingleByObjectType(H,Start,End,FQuat::Identity,FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionShape::MakeSphere(95),Q)&&H.ImpactNormal.Z<.6f)Cost+=7000;
        if(auto* M=GetWorld()->GetSubsystem<UCRBotLearning>())Cost*=M->Cost(UCRBotLearning::Cell(Goal));
        return Cost;
    };
    const bool Retreat=bBotPreserving&&Distance<1800;
    const auto VehicleMass=[](const ACRVehicle* Car)
    {
        return Car->Collision->IsSimulatingPhysics()?Car->Collision->GetMass():CRDriveProfiles::Get(Car->Kind).Mass;
    };
    const bool BadHeadOn=Enemy->Vehicle&&Distance>650&&Distance<2100&&
        VehicleMass(Enemy->Vehicle)>VehicleMass(Vehicle)*1.35f&&
        FVector::DotProduct(Heading,-To)>.7f&&FVector::DotProduct(Enemy->GetVelocity(),-To)>650;
    // Walkers are an intercept target, not something to circle indefinitely.
    const bool Flank=Enemy->Vehicle&&(BotStyle!=ECRBotStyle::Rammer||BadHeadOn)&&Distance>500&&Distance<3400;
    if((Flank||Retreat)&&(BotFlankTarget.Get()!=Enemy||Now>=BotFlankChooseAt))
    {
        BotFlankTarget=Enemy;BotFlankChooseAt=Now+2.2f;
        const FVector Base=Retreat?P-To*1200:Aim;
        const FVector Left=SafeZone(Base-Side*850),Right=SafeZone(Base+Side*850);
        const float L=ObstructionCost(Left),R=ObstructionCost(Right);
        BotFlankSide=FMath::Abs(L-R)>150?(L<R?-1.f:1.f):(GetUniqueID()%2?1.f:-1.f);
    }
    FVector Goal=Aim;BotIntent=ECRBotIntent::Pursue;
    if(Retreat)
    {BotIntent=ECRBotIntent::Withdraw;Goal=SafeZone(P-To*1200+Side*BotFlankSide*850);}
    else if(Flank)
    {
        const float SideExposure=FMath::Abs(FVector::DotProduct((P-E).GetSafeNormal2D(),Side));
        // Once beside the opponent commit through its flank, rather than orbiting it.
        if(SideExposure<.62f||Distance>1750)
        {BotIntent=ECRBotIntent::Flank;Goal=SafeZone(Aim+Side*BotFlankSide*FMath::Clamp(Distance*.48f,550.f,1000.f));}
    }
    BotTacticGoal=Goal;return Goal;
}
