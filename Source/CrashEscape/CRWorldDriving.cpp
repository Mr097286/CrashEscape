#include "CRGame.h"
#include "CRTrio.h"
#include "CRPassBomb.h"
#include "CRBotLearning.h"
#include "CRGameplayExperiments.h"
#include "CRCombatAbilities.h"
#include "CRChaosAbilities.h"
#include "CRMirageDecoys.h"
#include "CRBowl.h"
#include "CRBombShard.h"
#include "CRWindingTrack.h"
#include "CRWorkshopStart.h"
#include "CRConceptRoute.h"
#include "CRPickups.h"
#include "CRRunoverFX.h"
#include "CRPhysicsAudio.h"
#include "CRArenaFeatures.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "EngineUtils.h"

void ACRDriver::ReceiveCarImpact(ACRVehicle* Car,const FVector& Point)
{
    if(!HasAuthority()||bDead||Vehicle||!IsValid(Car)||(Car->Health<=0&&!Car->IsCritical())||Car->IsPhasing()||SideGrip.Car==Car)return;
    const auto* State=GetWorld()->GetGameState<ACRGameState>();
    if(!State||State->bLobby||State->bOver||State->bWaitingForHost)return;
    FVector V=Car->GetVelocity();
    // Chaos can already have stopped the bumper when its contact callback arrives.
    if(Car->UsesRigidBody()&&(Car->Driver||Car->bCoasting)&&Car->PreContactVelocity().SizeSquared()>V.SizeSquared())V=Car->PreContactVelocity();
    const FVector Toward=(GetActorLocation()-Car->GetActorLocation()).GetSafeNormal2D();
    const float Speed=FVector::DotProduct(V,Toward);if(Speed<220)return;
    FHitResult Cover;FCollisionQueryParams Q(SCENE_QUERY_STAT(RunoverCover),false,this);Q.AddIgnoredActor(Car);
    if(GetWorld()->LineTraceSingleByObjectType(Cover,Car->GetActorLocation(),GetActorLocation(),FCollisionObjectQueryParams(ECC_WorldStatic),Q))return;
    if(CRTrio::Allied(this,Car->Driver))
    {
        // A running teammate can be nudged aside without losing grace
        // or turning a friendly contact into a pedestrian elimination.
        LaunchCharacter(Toward*FMath::Clamp(Speed*.3f,100.f,440.f)+FVector(0,0,85),true,true);
        return;
    }
    if(!IsA<ACRMonkey>())
    {
        const FVector Feet=GetActorLocation()-FVector(0,0,GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
        // An actual moving-car strike is terminal even during ordinary damage/ejection grace.
        // Stationary contact and walking into a parked car are filtered above.
        ProtectedUntil=0;Hurt(FMath::Max(1.f,HumanHealth),TEXT("Сбит машиной"));
        if(bDead)
        {
            // CharacterMovement can stop a light chassis against its kinematic
            // capsule before NotifyHit reaches us. A removed pedestrian cannot
            // keep acting as an immovable wall; retain the pre-contact momentum.
            if(Car->UsesRigidBody()&&Car->Collision->GetPhysicsLinearVelocity().SizeSquared()<V.SizeSquared()*.81f)
            {Car->Collision->SetPhysicsLinearVelocity(V*.985f);Car->Collision->WakeAllRigidBodies();Car->ForceNetUpdate();}
            ACRRunoverFX::Spawn(GetWorld(),Feet,V,Car,this);HitReaction();
        }
        return;
    }
    if(Time()<ProtectedUntil)return; // Bosses and monkeys keep their existing HP combat.
    const float Before=HumanHealth;Hurt(FMath::Clamp((Speed-150)*.038f,10.f,65.f),TEXT("Удар машиной"));
    if(HumanHealth>=Before)return;
    StaggerUntil=Time()+.65f;
    if(!bDead)LaunchCharacter(Toward*FMath::Clamp(Speed*.5f,320.f,950.f)+FVector(0,0,280),true,true);
    HitReaction();ForceNetUpdate();
}
void ACRDriver::HitReaction_Implementation()
{
    if(auto* PC=Cast<ACRController>(GetController());PC&&PC->IsLocalController())PC->AddImpactKick(1.1f);
    UCRPhysicsAudio::Cue(GetWorld(),GetActorLocation(),TEXT("BodyHit"),.75f,.55f);
}
void ACRDriver::DriveBotTo(const FVector& Goal,float StopRadius,bool BrakeAtGoal)
{
    if(!Vehicle)return;auto* AI=Cast<AAIController>(GetController());if(AI)AI->StopMovement();
    const float Now=Time();const FVector P=Vehicle->GetActorLocation();
    if(Vehicle->IsTeleporting())return;
    if(BrakeAtGoal&&FVector::Dist2D(P,Goal)<StopRadius)
    {
        Vehicle->SetDriveInput(0,0);BotProgress=P;BotCheckAt=Now+2;
        return;
    }
    const float Speed2D=float(Vehicle->GetVelocity().Size2D());
    auto BackOut=[&]()
    {
        // A low kerb or a second bumper is easily missed by a single
        // high centre trace. Probe both exits at bumper height and turn
        // toward the wider side. Only stalled vehicles do these sweeps.
        const FVector Axis=Vehicle->GetActorForwardVector().GetSafeNormal2D();
        const FVector Across=Vehicle->GetActorRightVector().GetSafeNormal2D();
        FCollisionQueryParams Query(SCENE_QUERY_STAT(BotEscape),false,Vehicle);
        Query.AddIgnoredActor(this);
        FCollisionObjectQueryParams Objects(ECC_WorldStatic);
        Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
        const FVector Start=P+FVector(0,0,9.);
        auto Room=[&](double End,double Side)
        {
            FHitResult Block;
            const FVector Travel=Axis*End*530.+Across*Side*200.;
            if(GetWorld()->SweepSingleByObjectType(Block,Start,Start+Travel,FQuat::Identity,Objects,
                FCollisionShape::MakeSphere(56),Query)&&FMath::Abs(Block.ImpactNormal.Z)<.65)return Block.Time;
            return 1.f;
        };
        const float BackLeft=Room(-1.,-1.),BackRight=Room(-1.,1.);
        const float FrontLeft=Room(1.,-1.),FrontRight=Room(1.,1.);
        const bool Reverse=FMath::Max(BackLeft,BackRight)+.08f>=FMath::Max(FrontLeft,FrontRight);
        const float Difference=Reverse?BackRight-BackLeft:FrontRight-FrontLeft;
        const float Side=FMath::Abs(Difference)>.12f?FMath::Sign(Difference):((GetUniqueID()+BotStuckEvents)%2?1.f:-1.f);
        Vehicle->SetDriveInput(Reverse?-.92f:.82f,Side*.84f);
    };
    if(Now<BotReverseUntil){BackOut();return;}
    // Restart the short observation window on a sudden stop, not on
    // every route change. Otherwise a lost opponent can strand the bot
    // at its old destination while the next stale navigation path expires.
    const bool RecentHit=Vehicle->LastHitTime>Now-.75f;
    const float Watch=Speed2D<190.f?(RecentHit?.57f:.82f):1.24f;
    if(BotCheckAt<=0.f||(Speed2D<150.f&&BotCheckAt>Now+Watch+.02f))
    {BotProgress=P;BotCheckAt=Now+Watch;}
    if(Now>=BotCheckAt)
    {
        if(FVector::Dist2D(P,BotProgress)<92.&&Speed2D<145.f&&FMath::Abs(Vehicle->GetVelocity().Z)<150.)
        {
            ++BotStuckCount;++BotStuckEvents;BotPathAt=0;BotRoute.Reset();
            BotRepositionUntil=0;BotCombatUntil=0;BotGoalUntil=0;
            if(BotStuckCount>=2&&IsBotTouring())FinishBotTour(false);
            if(auto* Memory=GetWorld()->GetSubsystem<UCRBotLearning>())Memory->Observe(UCRBotLearning::Cell(P),0);
            // Two contacts may belong to the same axle or side of a car
            // stranded on a bank or ledge.
            const bool Recover=Vehicle->GroundedWheels<=2||Vehicle->GetActorUpVector().Z<.65f||BotStuckCount>=2;
            if(Recover&&Vehicle->RecoverUpright())
            {
                BotStuckCount=0;BotProgress=Vehicle->GetActorLocation();BotCheckAt=Now+2;
                return;
            }
            BotReverseUntil=Now+.87f+.12f*(BotStuckCount%3);
        }
        else if(BotCheckAt>0)
        {
            BotStuckCount=0;
            if(auto* Memory=GetWorld()->GetSubsystem<UCRBotLearning>())Memory->Observe(UCRBotLearning::Cell(BotProgress),1);
        }
        BotProgress=P;BotCheckAt=FMath::Max(Now+Watch,BotReverseUntil+.42f);
    }
    if(Now<BotReverseUntil){BackOut();return;}
    const bool Workshop=CRWorkshopStart::Active(GetWorld());
    const bool FollowRoad=(IsBotTouring()&&(Workshop||BotTourIndex>0))||BotStuntRoute.IsValid();
    if(!FollowRoad&&Now>=BotPathAt)
    {
        // Moving targets can change by hundreds of centimetres every think.
        // Keep path queries staggered and steer locally between updates.
        BotPathAt=Now+.65f+.07f*(GetUniqueID()%9);BotPathGoal=Goal;BotRoute.Reset();BotRouteIndex=1;
        if(auto* Path=UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(),P,Goal,this);Path&&Path->IsValid()&&!Path->IsPartial())BotRoute=Path->PathPoints;
    }
    while(BotRoute.IsValidIndex(BotRouteIndex)&&FVector::Dist2D(P,BotRoute[BotRouteIndex])<350)++BotRouteIndex;
    FVector Target=!FollowRoad&&BotRoute.IsValidIndex(BotRouteIndex)?BotRoute[BotRouteIndex]:Goal;
    if(Workshop&&!FollowRoad)
    {
        FVector GateAim;
        if(CRWorkshopStart::Crossing(P,Goal,GateAim))Target=GateAim;
    }
    FVector Dir=(Target-P).GetSafeNormal2D();
    if(Dir.IsNearlyZero()&&!BrakeAtGoal)Dir=Vehicle->GetActorForwardVector().GetSafeNormal2D();
    FCollisionQueryParams Q(SCENE_QUERY_STAT(BotRoadAhead),false,Vehicle);Q.AddIgnoredActor(this);FHitResult H;
    const FVector Ahead=P+Vehicle->GetActorForwardVector()*FMath::Clamp(float(Vehicle->GetVelocity().Size2D())*.5f,300.f,900.f);
    const bool HitWall=GetWorld()->SweepSingleByObjectType(H,P+FVector(0,0,70),Ahead+FVector(0,0,70),
        FQuat::Identity,FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionShape::MakeSphere(75),Q)&&H.ImpactNormal.Z<.5f;
    if(!HitWall)
    {
        FHitResult Debris;
        if(GetWorld()->SweepSingleByObjectType(Debris,P+FVector(0,0,40),Ahead+FVector(0,0,40),FQuat::Identity,
            FCollisionObjectQueryParams(ECC_PhysicsBody),FCollisionShape::MakeSphere(75),Q))
            if(const auto* Wreck=Cast<ACRBombShard>(Debris.GetActor());Wreck&&Wreck->bCharredHull)H=Debris;
    }
    const auto* Wreck=Cast<ACRBombShard>(H.GetActor());
    if(HitWall||(Wreck&&Wreck->bCharredHull))
    {
        float Side=(GetUniqueID()+BotStuckCount)%2?1.f:-1.f;
        if(auto* M=GetWorld()->GetSubsystem<UCRBotLearning>())
        {
            const float Left=M->Cost(UCRBotLearning::Cell(P-Vehicle->GetActorRightVector()*850));
            const float Right=M->Cost(UCRBotLearning::Cell(P+Vehicle->GetActorRightVector()*850));
            if(FMath::Abs(Left-Right)>.1f)Side=Left<Right?-1.f:1.f;
        }
        Dir=(Dir+H.ImpactNormal.GetSafeNormal2D()*1.8f+Vehicle->GetActorRightVector()*Side).GetSafeNormal2D();
    }
    bool TrafficBrake=false;
    // Predict traffic on every approach, including combat. Only the chosen opponent
    // is a deliberate ram target; abandoned cars and unrelated rivals are obstacles.
    for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)
    {
        if(*It==Vehicle||It->bBombShattered||It->IsPhasing())continue;
        const bool Attack=BotIntent==ECRBotIntent::Pursue||BotIntent==ECRBotIntent::Flank;
        if(Attack&&AITarget.IsValid()&&!AITarget->bDead&&AITarget->Vehicle==*It)continue;
        const FVector Offset=It->GetActorLocation()-P;
        if(FMath::Abs(Offset.Z)>200||Offset.SizeSquared2D()>FMath::Square(1800.f))continue;
        FHitResult Cover;FCollisionQueryParams Sight(SCENE_QUERY_STAT(BotTrafficSight),false,Vehicle);
        Sight.AddIgnoredActor(this);Sight.AddIgnoredActor(*It);
        if(GetWorld()->LineTraceSingleByObjectType(Cover,P+FVector(0,0,70),It->GetActorLocation()+FVector(0,0,70),FCollisionObjectQueryParams(ECC_WorldStatic),Sight))continue;
        const FVector Relative=It->GetVelocity()-Vehicle->GetVelocity();
        const float TimeToContact=FMath::Clamp(float(-FVector::DotProduct(Offset,Relative)/FMath::Max(1.,Relative.SizeSquared2D())),0.f,.85f);
        const FVector Predicted=Offset+Relative*TimeToContact;
        const float AheadDistance=FVector::DotProduct(Offset,Vehicle->GetActorForwardVector());
        const float Side=FVector::DotProduct(Predicted,Vehicle->GetActorRightVector());
        const float Width=Vehicle->Collision->GetScaledBoxExtent().Y+It->Collision->GetScaledBoxExtent().Y+65;
        const float Look=FMath::Clamp(float(Vehicle->GetVelocity().Size2D())*.65f+350,500.f,1600.f);
        if(AheadDistance>40&&AheadDistance<Look&&FMath::Abs(Side)<Width)
        {
            Dir=(Dir-Vehicle->GetActorRightVector()*(Side>=0?.8f:-.8f)).GetSafeNormal2D();
            TrafficBrake|=AheadDistance<Width+160||(TimeToContact>.05f&&Predicted.Size2D()<Width);
        }
    }
    // React to visible road hazards within a human-sized look-ahead distance.
    // No knowledge of traps through walls, across bridges, or behind the car.
    bool HazardBrake=false;
    const FVector Heading=Vehicle->GetActorForwardVector().GetSafeNormal2D(),Right=Vehicle->GetActorRightVector().GetSafeNormal2D();
    const float Look=FMath::Clamp(float(Vehicle->GetVelocity().Size2D())*.65f+450,650.f,1650.f);
    auto Avoid=[&](FVector Point,float Radius,AActor* Trap)
    {
        const FVector Offset=Point-P;const float Along=FVector::DotProduct(Offset,Heading),Across=FVector::DotProduct(Offset,Right);
        if(Along<100||Along>Look||FMath::Abs(Across)>Radius+200||FMath::Abs(Offset.Z)>200)return;
        FHitResult Cover;FCollisionQueryParams Sight(SCENE_QUERY_STAT(BotTrapSight),false,Vehicle);Sight.AddIgnoredActor(this);Sight.AddIgnoredActor(Trap);
        if(GetWorld()->LineTraceSingleByObjectType(Cover,P+FVector(0,0,100),Point+FVector(0,0,35),FCollisionObjectQueryParams(ECC_WorldStatic),Sight))return;
        float Side=FMath::Abs(Across)>35?(Across>0?-1.f:1.f):(GetUniqueID()%2?1.f:-1.f);
        FVector Detour=Point+Right*Side*(Radius+320);Detour.Z=P.Z;
        FHitResult Block;
        if(GetWorld()->SweepSingleByObjectType(Block,P+FVector(0,0,70),Detour+FVector(0,0,70),FQuat::Identity,FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionShape::MakeSphere(90),Sight)&&Block.ImpactNormal.Z<.6f)Side=-Side;
        Dir=(Dir+Right*Side*FMath::Lerp(.4f,1.25f,1-Along/Look)).GetSafeNormal2D();HazardBrake=true;
    };
    if(Now>=Vehicle->ShieldUntil&&!Vehicle->IsPhasing())
    {
        for(TActorIterator<ACRRoadTrap> It(GetWorld());It;++It)if(!It->bTriggered)
        {
            if(It->Kind==ECRPickupKind::Oil&&!It->OilSamples.IsEmpty())
            {for(int I=0;I<It->OilSamples.Num();I+=6)Avoid(It->OilSamples[I].Center,150,*It);}
            else Avoid(It->GetActorLocation(),It->Kind==ECRPickupKind::Teleport?270:170,*It);
        }
        for(TActorIterator<ACRCombatEffect> It(GetWorld());It;++It)if(It->Kind==ECRPickupKind::SpringTrap&&It->TriggeredAt<0)Avoid(It->GetActorLocation(),170,*It);
        for(TActorIterator<ACRMine> It(GetWorld());It;++It)Avoid(It->GetActorLocation(),220,*It);
    }
    Vehicle->DriveToward(Dir);
    // Look-ahead corners have a speed budget, preventing repeated full-throttle overshoots.
    const float Turn=FMath::Abs(FMath::Atan2(FVector::DotProduct(Dir,Vehicle->GetActorRightVector()),FVector::DotProduct(Dir,Vehicle->GetActorForwardVector())));
    const float TurnSpeed=FMath::Lerp(2450.f,650.f,FMath::Clamp(Turn/1.2f,0.f,1.f));
    if(FVector::DotProduct(Vehicle->GetVelocity(),Vehicle->GetActorForwardVector())>TurnSpeed)Vehicle->SetDriveInput(-.35f,Vehicle->SteeringInput);
    const float Remaining=FVector::Dist2D(P,Goal);
    if(BrakeAtGoal&&Remaining<900){const float Speed=Vehicle->GetVelocity().Size2D();if(Speed>FMath::Max(180.f,Remaining*1.4f))Vehicle->SetDriveInput(-.5f,Vehicle->SteeringInput);else Vehicle->SetDriveInput(FMath::Min(Vehicle->ThrottleInput,FMath::Clamp(Remaining/1400.f,.15f,.65f)),Vehicle->SteeringInput);}
    if(TrafficBrake&&Vehicle->ThrottleInput>=0)
        Vehicle->SetDriveInput(Vehicle->GetVelocity().Size2D()>180?-.5f:.32f,Vehicle->SteeringInput);
    if(HazardBrake&&Vehicle->Collision->GetPhysicsLinearVelocity().Size2D()>650)Vehicle->SetDriveInput(-.32f,Vehicle->SteeringInput);
    if(Now<Vehicle->OilUntil&&Now>=Vehicle->ShieldUntil)
    {
        const FVector V=Vehicle->Collision->GetPhysicsLinearVelocity();const float Slip=FMath::Atan2(FVector::DotProduct(V,Right),FMath::Max(180.,FVector::DotProduct(V,Heading)));
        Vehicle->SetDriveInput(FMath::Clamp(Vehicle->ThrottleInput,-.25f,.4f),FMath::Clamp(Vehicle->SteeringInput-Slip*.75f,-.65f,.65f));
    }
}
void ACRDriver::ThinkVehicleAI()
{
    if(!Vehicle||Vehicle->IsTeleporting())return;
    const float Now=Time();InitBotStyle();BotIntent=ECRBotIntent::Travel;
    if(Vehicle->GetActorUpVector().Z<.45f)
    {
        Vehicle->SetDriveInput(0,0);
        if(Vehicle->GetVelocity().Size()<150&&Now>=BotCheckAt)
        {
            BotCheckAt=Now+.5f;
            if(Vehicle->RecoverUpright())
            {BotStuckCount=0;BotPathAt=0;BotProgress=Vehicle->GetActorLocation();BotCheckAt=Now+2;}
        }
        return;
    }
    const auto* State=GetWorld()->GetGameState<ACRGameState>();const bool Final=State&&State->bOvertime;
    const bool Enhanced=CRGameplay::Enabled(GetWorld(),CRGameplay::CombatAI);
    if(State&&!Final&&Now<State->StartTime+7.5f&&Vehicle->ActorHasTag(CRWorkshopStart::GridTag))
    {
        FVector Entry;
        if(CRWorkshopStart::StartDrive(*Vehicle,Entry))
        {
            // Complete the launch before considering the two rivals alongside.
            if(auto* AI=Cast<AAIController>(GetController()))AI->StopMovement();
            Vehicle->DriveToward((Entry-Vehicle->GetActorLocation()).GetSafeNormal2D());
            return;
        }
    }
    if(ACRPassBomb::DriveBot(this))return;
    const float Fraction=Vehicle->Health/Vehicle->MaxHealth();
    if(Fraction<=BotRepairThreshold()+KINDA_SMALL_NUMBER||Vehicle->DetachedMechanical||Vehicle->DetachedModules)bBotPreserving=true;
    else if(Fraction>BotRepairThreshold()+.18f&&!Vehicle->DetachedMechanical&&!Vehicle->DetachedModules)bBotPreserving=false;
    const bool NeedRepair=!Final&&(Enhanced?bBotPreserving:Fraction<.72f);
    if(State&&State->bOvertime&&CRGameplay::Enabled(GetWorld(),CRGameplay::FinalZone)&&Vehicle->GetActorLocation().Size2D()>State->FinalZoneRadius()*.84f)
    {
        AbandonBotRepair(false);BotStuntRoute.Reset();
        BotGoal=Vehicle->GetActorLocation().GetSafeNormal2D()*FMath::Max(350.f,State->FinalZoneRadius()*.60f);
        BotGoal.Z=ACRBowl::HeightAt(BotGoal)+90;DriveBotTo(BotGoal,120,false);return;
    }
    ACRDriver* Enemy=nullptr;float Best=Final?FLT_MAX:FMath::Square(4200.f);
    for(TActorIterator<ACRDriver> It(GetWorld());It;++It)if(*It!=this&&!It->bDead&&!CRTrio::Allied(this,*It)&&(!IsA<ACRMonkey>()||!It->IsA<ACRMonkey>())&&!CRCombat::Obscured(GetWorld(),GetActorLocation(),It->GetActorLocation()))
    {
        if(It->Vehicle&&It->Vehicle->IsPhasing())continue;
        FCollisionQueryParams Sight(SCENE_QUERY_STAT(BotTargetSight),false,this);Sight.AddIgnoredActor(Vehicle);Sight.AddIgnoredActor(*It);if(It->Vehicle)Sight.AddIgnoredActor(It->Vehicle);
        FHitResult Cover;
        if(GetWorld()->LineTraceSingleByObjectType(Cover,GetActorLocation()+FVector(0,0,85),It->GetActorLocation()+FVector(0,0,85),FCollisionObjectQueryParams(ECC_WorldStatic),Sight))continue;
        float D=FVector::DistSquared2D(GetActorLocation(),It->GetActorLocation());
        if(Enhanced){D*=AITarget.Get()==*It?.58f:1.f;D*=It->Vehicle?FMath::Lerp(.65f,1.f,It->Vehicle->Health/It->Vehicle->MaxHealth()):.65f;if(!IsA<ACRMonkey>()&&It->IsA<ACRMonkey>())D*=Final?8.f:1.6f;}
        if(Enhanced&&AITarget.Get()!=*It)
        {
            // Estimate visible pressure from cars already converging on this rival.
            // Spread attacks rather than making the entire field chase one car.
            int Approaching=0;
            for(TActorIterator<ACRVehicle> Car(GetWorld());Car;++Car)
                if(*Car!=Vehicle&&*Car!=It->Vehicle&&Car->Driver&&Car->Health>0&&!CRTrio::Allied(*It,Car->Driver))
                {
                    const FVector Gap=It->GetActorLocation()-Car->GetActorLocation();
                    if(Gap.SizeSquared2D()<FMath::Square(1000.f)&&FMath::Abs(Gap.Z)<200&&
                       FVector::DotProduct(Car->GetVelocity(),Gap.GetSafeNormal2D())>250)++Approaching;
                }
            D*=1.f+.45f*FMath::Min(Approaching,3);
        }
        if(D<Best){Best=D;Enemy=*It;}
    }
    if(Now<TomatoUntil)
    {
        // Keep rolling on the existing heading, without tracking cars through the pulp.
        AITarget.Reset();BotCombatUntil=0;BotRoute.Reset();BotPathAt=0;
        BotGoal=Vehicle->GetActorLocation()+Vehicle->GetActorForwardVector().GetSafeNormal2D()*1250.;
        DriveBotTo(BotGoal,80,false);
        return;
    }
    if(Enemy)Best=FVector::DistSquared2D(GetActorLocation(),Enemy->GetActorLocation());
    if(AITarget.IsStale()||AITarget.Get()!=Enemy)
    {
        BotThreatRecognizedAt=Now+.28f+.06f*(GetUniqueID()%5);
        // Keep the reaction delay for firing only. Start driving at the
        // new objective on this decision, including after a target is lost.
        BotRoute.Reset();BotPathAt=0;BotGoalUntil=-1.f;
        BotCombatUntil=0;BotRepositionUntil=0;
    }
    AITarget=Enemy;
    FVector Lure=FVector::ZeroVector;
    const bool bFollowingMirage=Enemy&&CRMirageDecoys::TryGetLurePosition(Enemy->Vehicle,GetUniqueID(),Lure);
    for(uint8 Slot=0;Slot<AbilitySlotCount;++Slot)
    {
        const auto Kind=AbilityInSlot(Slot);
        if(Kind==ECRPickupKind::None||Now<SlotReadyAt(Slot)||!CRCombat::ShouldBotUse(this,Enemy,Kind))continue;
        if(Kind!=ECRPickupKind::Repair&&(Now<BotThreatRecognizedAt||Now<BotNextAbilityAt))continue;
        FVector Aim=Enemy?Enemy->GetActorLocation():GetActorLocation();
        if(Enemy&&Kind==ECRPickupKind::Rocket)
        {
            Aim=bFollowingMirage?Lure:CRCombat::InterceptAim(GetActorLocation(),GetVelocity(),Aim,Enemy->GetVelocity());
        }
        FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(BotAbilitySight),false,this);Q.AddIgnoredActor(Vehicle);
        if(Enemy){Q.AddIgnoredActor(Enemy);if(Enemy->Vehicle)Q.AddIgnoredActor(Enemy->Vehicle);}
        // The selected enemy can be behind a teammate by the time the
        // shot is led. Keep the charge until that driving lane opens.
        if((Kind==ECRPickupKind::Rocket||Kind==ECRPickupKind::PassBomb||Kind==ECRPickupKind::MonkeyAttack)
            &&CRTrio::Active(GetWorld())&&GetWorld()->LineTraceSingleByChannel(H,
                GetActorLocation()+FVector(0,0,80),Aim,ECC_Visibility,Q))
        {
            const auto* Blocker=Cast<ACRVehicle>(H.GetActor());
            if(CRTrio::Allied(this,Blocker?Blocker->Driver.Get():Cast<ACRDriver>(H.GetActor())))continue;
        }
        if(Kind==ECRPickupKind::Repair||!GetWorld()->LineTraceSingleByObjectType(H,GetActorLocation()+FVector(0,0,80),Aim,FCollisionObjectQueryParams(ECC_WorldStatic),Q))
        {UseAbilitySlot(Slot,Aim);if(AbilityInSlot(Slot)!=Kind){++AIActions;BotNextAbilityAt=Now+.65f+.07f*(GetUniqueID()%5);break;}}
    }
    if(Final){AbandonBotRepair(false);BotStuntRoute.Reset();}
    else if(NeedRepair&&SeekBotRepairOrb()) {AbandonBotRepair(false);BotStuntRoute.Reset();return;}
    else if((!Enhanced||NeedRepair||BotRepair.IsValid())&&UpdateBotRepair()){BotIntent=ECRBotIntent::Repair;BotStuntRoute.Reset();return;}
    // A damaged car first opens distance, instead of repeatedly charging while seeking repair.
    if(Enhanced&&Enemy&&bBotPreserving&&Best<FMath::Square(1800.f))
    {
        BotGoal=BotCombatGoal(Enemy,Final);DriveBotTo(BotGoal,0,false);return;
    }
    // Commit to a road excursion. Nearby rivals no longer cancel every attempt to leave the bowl.
    if(UpdateBotTour(NeedRepair))return;
    if(Enhanced&&!Final&&Enemy&&Now<BotRepositionUntil)
    {BotIntent=ECRBotIntent::Regroup;DriveBotTo(BotReposition,0,false);return;}
    // A combat target is not a parking destination. Continue through contact
    // instead of braking just short of it; keep precise braking for repairs.
    const bool HasAbility=HeldAbility!=ECRPickupKind::None||SecondaryAbility!=ECRPickupKind::None||TertiaryAbility!=ECRPickupKind::None;
    if(Enemy&&(Final||Best<FMath::Square(Enhanced?2200.f:900.f)||(!NeedRepair&&(Enhanced||HasAbility)&&Best<FMath::Square(Enhanced?3600.f:2600.f))))
    {
        if(Enhanced&&!Final)
        {
            if(BotCombatUntil==0)BotCombatUntil=Now+(BotStyle==ECRBotStyle::Rammer?6:BotStyle==ECRBotStyle::Flanker?4:3);
            if(Now>BotCombatUntil)
            {
                const FVector Away=(Vehicle->GetActorLocation()-Enemy->GetActorLocation()).GetSafeNormal2D();
                BotReposition=Vehicle->GetActorLocation()+Away*900+FVector(-Away.Y,Away.X,0)*((GetUniqueID()%2?1:-1)*1200);
                BotRepositionUntil=Now+1.5f;BotCombatUntil=0;BotIntent=ECRBotIntent::Regroup;DriveBotTo(BotReposition,0,false);return;
            }
        }
        BotStuntRoute.Reset();const float Lead=Enhanced?FMath::Clamp(FMath::Sqrt(Best)/FMath::Max(900.,Vehicle->GetVelocity().Size2D()+400),.08f,.65f):.35f;
        if(bFollowingMirage)BotGoal=Lure;
        else BotGoal=Enhanced?BotCombatGoal(Enemy,Final):Enemy->GetActorLocation()+Enemy->GetVelocity()*Lead;
        BotGoalUntil=Now+.3f;AICombatTime+=.12f;
        DriveBotTo(BotGoal,0,false);return;
    }
    // Use authored peripheral routes deliberately; random ground goals cannot
    // guide a vehicle over a bridge or through a takeoff sequence.
    if(NeedRepair)BotStuntRoute.Reset();
    if(!NeedRepair&&Now>BotStuntChooseAt&&!BotStuntRoute.IsValid()&&(!Enemy||Best>FMath::Square(1600.f)))
    {
        BotStuntChooseAt=Now+9+(GetUniqueID()%7);float Score=FMath::Square(6000.f);
        for(TActorIterator<ACRConceptRoute> It(GetWorld());It;++It)
        {
            const FVector Entry=It->RoutePoint(100);if(It->RouteLength()<2200||Entry.Z>Vehicle->GetActorLocation().Z+220)continue;
            const float D=FVector::DistSquared2D(GetActorLocation(),Entry);
            if(D<Score){Score=D;BotStuntRoute=*It;BotStuntUntil=Now+It->RouteLength()/600+12;}
        }
    }
    if(BotStuntRoute.IsValid())
    {
        auto* R=BotStuntRoute.Get();const FVector P=Vehicle->GetActorLocation();const float D=R->NearestDistance(P);
        const float Lateral=FVector::Dist2D(P,R->RoutePoint(D));
        if(Now>BotStuntUntil||(D>R->RouteLength()-120&&Lateral<R->Width*.5f))
        {BotStuntRoute.Reset();BotStuntChooseAt=Now+7;}
        else if(Lateral>R->Width*.65f||FMath::Abs(P.Z-R->RoutePoint(D).Z)>250||(D<200&&FVector::Dist2D(P,R->RoutePoint(0))>600)){DriveBotTo(R->RoutePoint(0),200);return;}
        else
        {
            DriveBotTo(R->RoutePoint(D+650),0,false);
            if(Vehicle->ThrottleInput>=0&&Vehicle->GetVelocity().Size2D()>(R->bJump?2250.f:1300.f))
                Vehicle->SetDriveInput(-.2f,Vehicle->SteeringInput);
            return;
        }
    }
    if(FreeAbilitySlot()!=INDEX_NONE||NeedRepair)
    {
        ACRPowerup* Orb=nullptr;float Score=FLT_MAX;
        for(TActorIterator<ACRPowerup> It(GetWorld());It;++It)if(It->Available())
        {
            if(It->Kind==ECRPickupKind::Repair?!NeedRepair:FreeAbilitySlot()==INDEX_NONE)continue;
            float D=FVector::DistSquared2D(GetActorLocation(),It->GetActorLocation());
            if(auto* Memory=GetWorld()->GetSubsystem<UCRBotLearning>())D*=Memory->Cost(UCRBotLearning::Cell(It->GetActorLocation()));
            if(It->Kind==ECRPickupKind::Repair&&NeedRepair)D*=.2f;
            if(It->Kind==ECRPickupKind::PassBomb)D*=1.8f;
            for(TActorIterator<ACRDriver> Other(GetWorld());Other;++Other)if(*Other!=this&&Other->bBot&&Other->Vehicle&&FVector::Dist2D(Other->BotGoal,It->GetActorLocation())<200)D*=2.5f;
            if(D<Score){Score=D;Orb=*It;}
        }
        // Orbs are drive-through pickups. Parking on a suspended or
        // contested orb used to renew the arrival timer indefinitely.
        if(Orb){BotGoal=Orb->GetActorLocation();BotGoalUntil=Now+1;DriveBotTo(BotGoal,0,false);return;}
    }
    // Alternate pressure on a nearby rival with routes over the banks and through the exits.
    if(Enemy&&Now>BotGoalUntil&&Best<FMath::Square(2600.f)&&FMath::FRand()<.6f){BotGoal=Enemy->GetActorLocation()+Enemy->GetVelocity()*.4f;BotGoalUntil=Now+1.4f;}
    else if(Now>BotGoalUntil||FVector::Dist2D(GetActorLocation(),BotGoal)<450)
    {
        if(CRWorkshopStart::Active(GetWorld()))
        {
            BotGoal=CRWorkshopStart::Perimeter(FMath::FRandRange(0.f,2.f*PI))*.65;
        }
        else if(ACRBowl::BoundaryDistance(GetActorLocation())>2700)
        {
            const float T=FMath::Atan2(GetActorLocation().Y,GetActorLocation().X)/(2*PI);
            BotGoal=ACRWindingTrack::CircuitPoint(T+((GetUniqueID()%2)?1.f:-1.f)*.024f);
        }
        else if(!CRPickups::FindSpawn(GetWorld(),1+FMath::RandRange(0,1),BotGoal,this))BotGoal=ACRBowl::PointOnPerimeter(FMath::FRandRange(0,2*PI),900);
        BotGoalUntil=Now+9;
    }
    DriveBotTo(BotGoal,220);
}
