#include "CRFoundryRace.h"
#if !UE_BUILD_SHIPPING
#include "../CRGame.h"
#include "../CRMovingFleetData.h"
#include "CRFoundryRules.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

// -CRFoundryQA -CRFoundryPilot -CRFoundryBench runs on the real start straight.
// Three parallel lanes, no slipstream, powerups, damage, prizes or human saves.
void ACRFoundryRace::DriveBench()
{
    // Matched trial. The left lane has a Barracuda 15 m ahead, the right
    // lane is a control with the same driver, surface, entry speed and gear.
    if(FParse::Param(FCommandLine::Get(),TEXT("CRFoundryDraftBench")))
    {
        constexpr int32 Followers[]={12,1,25,11,23};
        if(BenchGroup<0 || Elapsed-BenchStart>6.48f)
        {
            if(BenchGroup>=0)
            {
                auto* Ahead=Field[0].Car.Get();auto* Behind=Field[1].Car.Get();auto* Solo=Field[2].Car.Get();
                const double Gap=(Behind->GetActorLocation().Y-Ahead->GetActorLocation().Y)*.01;
                const double Gained=(Solo->GetActorLocation().Y-Behind->GetActorLocation().Y)*.01;
                UE_LOG(LogTemp,Display,TEXT("FOUNDRY_SLIPSTREAM model=%d lead=%.2f tow=%.2f control=%.2f gap=%.2f gain=%.2f strength=%.2f control_strength=%.2f"),
                    Field[1].Kind,Ahead->GetVelocity().Size2D()*.036,Behind->GetVelocity().Size2D()*.036,Solo->GetVelocity().Size2D()*.036,Gap,Gained,Behind->DraftStrength,Solo->DraftStrength);
                if(Gained<.8||Solo->DraftStrength>.001f)UE_LOG(LogTemp,Error,TEXT("Unexpected slipstream result for %d"),Field[1].Kind);
            }
            if(++BenchGroup>=int32(UE_ARRAY_COUNT(Followers))){FPlatformMisc::RequestExit(false);return;}
            BenchStart=Elapsed;
            for(int32 I=0;I<Field.Num();++I)
            {
                FEntry& E=Field[I];auto* V=E.Car.Get();
                if(I>=3)
                {
                    V->Collision->SetSimulatePhysics(false);
                    V->SetActorEnableCollision(false);
                    V->SetActorHiddenInGame(true);
                    V->SetActorTickEnabled(false);
                    continue;
                }
                E.Kind=I==0?14:Followers[BenchGroup];E.GridLane=I<2?-375.:375.;
                E.ReturnD=I==0?-8050.:-9550.;
                Reposition(E,true,true);Measures[I]=FMeasure{};
            }
        }
        for(int32 I=0;I<3;++I)
        {
            auto* V=Field[I].Car.Get();
            const bool Run=Elapsed-BenchStart>=1.f;
            if(Run&&!Measures[I].Done)
            {
                V->CurrentGear=5;V->EngineRPM=4900;
                V->Collision->SetPhysicsLinearVelocity(FVector(0,-123./.036,0));Measures[I].Done=true;
            }
            V->SetDriveInput(Run?1.f:0.f,0.f);
        }
        return;
    }
    const int32 Count=UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);
    bool Next=true;
    for(const auto& M:Measures) Next&=M.Done;
    if(BenchGroup<0 || Next)
    {
        if(++BenchGroup*3>=Count){
            UE_LOG(LogTemp,Display,TEXT("FOUNDRY_BENCH_COMPLETE cars=%d"),Count);
            FPlatformMisc::RequestExit(false);
            return;
        }
        BenchStart=Elapsed;
        for(int32 I=0;I<Field.Num();++I)
        {
            FEntry& E=Field[I];
            auto* V=E.Car.Get();
            if(!V)continue;
            const int32 Index=BenchGroup*3+I;
            if(I>2 || Index>=Count)
            {
                V->Collision->SetSimulatePhysics(false);
                V->SetActorEnableCollision(false);
                V->SetActorHiddenInGame(true);
                V->SetActorTickEnabled(false);
                if(I<3)Measures[I].Done=true;
                continue;
            }
            Measures[I]=FMeasure{};
            E.Kind=int32(CRMovingFleet::ActiveModels[Index].Kind);
            E.GridLane=(I-1)*590.;
            E.ReturnD=-8950.;
            if(!Reposition(E,true,true))UE_LOG(LogTemp,Error,TEXT("Bench reset failed for %d"),E.Kind);
        }
    }
    const float Clock=Elapsed-BenchStart-1.f;
    for(int32 I=0;I<3;++I)
    {
        FMeasure& M=Measures[I];if(M.Done)continue;
        FEntry& E=Field[I];auto* V=E.Car.Get();
        if(!V)continue;
        const double Speed=V->GetVelocity().Size2D()*.036;
        const double D=-V->GetActorLocation().Y;
        if(FParse::Param(FCommandLine::Get(),TEXT("CRRollingBench")))
        {
            if(Clock>=0.f&&M.StartBrake<0)
            {
                M.StartBrake=Clock;
                V->CurrentGear=4;V->EngineRPM=4900;
                V->Collision->SetPhysicsLinearVelocity(V->GetActorForwardVector()*(90./.036));
            }
            if(Clock>=.5f&&M.AtTwo<0)
            {
                M.AtTwo=float(Speed);
                if(V->Driver&&FParse::Param(FCommandLine::Get(),TEXT("CRBoostBench")))V->Driver->BoostUntil=V->Driver->Time()+3.8f;
            }
            if(Clock>=1.5f&&M.BrakeD==0.)M.BrakeD=Speed;
            if(Clock>=2.5f)
            {
                double Y=0.;Track.Project(V->GetActorLocation(),Y);
                UE_LOG(LogTemp,Display,TEXT("CR_ROLL_PULL id=%d start=%.2f v1=%.2f v2=%.2f lateral=%.2f wheels=%d"),
                    E.Kind,M.AtTwo,M.BrakeD,Speed,(Y-E.GridLane)*.01,int32(V->GroundedWheels));
                M.Done=true;
            }
            V->bHandbrake=M.Done;
            V->SetDriveInput(Clock<0||M.Done?0.f:1.f,0.f);
            continue;
        }
        if(Clock>=0.f&&Clock<.11f&&FParse::Param(FCommandLine::Get(),TEXT("CRBoostBench"))&&V->Driver&&V->Driver->BoostUntil<=0.f)
            V->Driver->BoostUntil=V->Driver->Time()+3.8f;
        if(Clock>=2.f&&M.AtTwo<0)M.AtTwo=float(Speed);
        if(Speed>=100.&&M.StartBrake<0){M.StartBrake=Clock;M.BrakeD=D;}
        if((M.StartBrake>0&&Speed<2.5)||Clock>12.5 || D>15100.)
        {
            double Lateral=0.;Track.Project(V->GetActorLocation(),Lateral);
            UE_LOG(LogTemp,Display,TEXT("FOUNDRY_MEASURE id=%d v2=%.2f t100=%.3f brake=%.2f stop=%.2f lateral=%.2f hp=%.0f"),
                E.Kind,M.AtTwo,M.StartBrake,(D-M.BrakeD)*.01,Speed,(Lateral-E.GridLane)*.01,V->Health);
            M.Done=true;
        }
        V->bHandbrake=M.Done;
        V->SetDriveInput(Clock<0||M.Done?0.f:M.StartBrake<0?1.f:-1.f,0.f);
    }
}

// Opt-in integration test. Exercise the player's normal Advance and recovery
// logic with live Chaos bodies; no awards, countdown edits or forced outcome.
void ACRFoundryRace::CheckRoof(float Dt)
{
    using namespace CRFoundryRules;
    const int32 Hitter=0;
    auto& User=Field[Human];
    auto& Other=Field[Hitter];
    ACRVehicle* Victim=User.Car.Get();
    ACRVehicle* Truck=Other.Car.Get();
    if(!Victim||!Truck){UE_LOG(LogTemp,Error,TEXT("CR_ROOF missing actor"));FPlatformMisc::RequestExit(false);return;}
    const double At=Track.Length()*.064;
    const FQuat Frame=Track.Rotation(At).Quaternion();
    const auto Move=[&](ACRVehicle* Car,double Side,double Up,const FQuat& Orientation)
    {
        Car->SetActorLocationAndRotation(Track.Point(At,Side,Up),Frame*Orientation,false,nullptr,ETeleportType::TeleportPhysics);
        Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
        Car->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        Car->Collision->WakeAllRigidBodies();
        Car->SetDriveInput(0.f,0.f);
    };
    if(BenchGroup<0)
    {
        for(auto& E:Field)if(E.Slot!=Human&&E.Slot!=Hitter)
        {
            auto* V=E.Car.Get();
            V->SetActorEnableCollision(false);V->SetActorHiddenInGame(true);
            V->Collision->SetSimulatePhysics(false);V->SetActorTickEnabled(false);
        }
        User.Distance=User.BestDistance=User.ReturnD=At;
        Other.Distance=Other.BestDistance=Other.ReturnD=At;
        Move(Victim,0.,182.,FQuat(FVector::ForwardVector,UE_PI));
        Move(Truck,-955.,165.,FQuat(FVector::UpVector,UE_HALF_PI));
        Truck->ParkOnGround();
        Truck->bHandbrake=true;
        BenchGroup=0;
    }
    Advance(User,Dt);
    if(Elapsed>4.5f&&BenchGroup==0)
    {
        const double Up=Victim->GetActorUpVector().Z;
        Measures[0].AtTwo=Victim->Health;
        UE_LOG(LogTemp,Display,TEXT("CR_ROOF settled t=%.2f upright=%.2f hp=%.1f dents=%d"),Elapsed,Up,Victim->Health,Victim->Dents.Num());
        if(Up>-.65)UE_LOG(LogTemp,Error,TEXT("CR_ROOF vehicle was reset without a request"));
        Truck->bHandbrake=false;
        Truck->Collision->SetPhysicsLinearVelocity(Frame.GetAxisY()*2240.);
        BenchGroup=1;
    }
    if(BenchGroup==1&&Elapsed>5.37f)
    {
        UE_LOG(LogTemp,Display,TEXT("CR_ROOF contact t=%.2f hp=%.1f dents=%d kmh=%.1f up=%.2f side=%.1f"),Elapsed,Victim->Health,
            Victim->Dents.Num(),.036*Victim->GetVelocity().Size2D(),Victim->GetActorUpVector().Z,User.Right);
        if(Victim->Health>=Measures[0].AtTwo||Victim->Dents.IsEmpty()||FMath::Abs(User.Right)<26.)
            UE_LOG(LogTemp,Error,TEXT("CR_ROOF missing secondary impact or damage"));
        BenchGroup=2;
    }
    if(Elapsed>7.5f&&BenchGroup==2)
    {
        Other.Distance=At+5000.;
        ResetPlayer();
        BenchGroup=3;
    }
    if(Elapsed>8.3f)
    {
        UE_LOG(LogTemp,Display,TEXT("CR_ROOF manual t=%.2f up=%.2f hp=%.1f"),Elapsed,Victim->GetActorUpVector().Z,Victim->Health);
        if(Victim->GetActorUpVector().Z<.78||Victim->Health>=Measures[0].AtTwo)
            UE_LOG(LogTemp,Error,TEXT("CR_ROOF manual recovery must preserve damage"));
        FPlatformMisc::RequestExit(false);
    }
}
// Test both lanes against the real moving heads and Advance() with Chaos.
// Each run starts 16 m ahead of the same sweep. Normal tyre forces, controls
// and collisions take over from the launch frame.
void ACRFoundryRace::CheckTraps(float Dt)
{
    using namespace CRFoundryRules;
    auto& E=Field[Human];
    auto* Car=E.Car.Get();
    if(!Car){UE_LOG(LogTemp,Error,TEXT("CR_TRIAL missing car"));FPlatformMisc::RequestExit(false);return;}
    if(BenchGroup<0)
    {
        for(auto& Person:Field)if(Person.Slot!=Human)
        {
            auto* V=Person.Car.Get();
            V->SetActorEnableCollision(false);
            V->SetActorHiddenInGame(true);
            V->Collision->SetSimulatePhysics(false);
            V->SetActorTickEnabled(false);
        }
        BenchGroup=0;BenchStart=Elapsed;
    }
    const float Clock=Elapsed;
    const int32 Site=BenchGroup/3,Test=BenchGroup%3;
    const auto& T=Hazard(Site,Track.River,Track.Polar);
    const double Mark=Track.Length()*T.Position;
    const float Age=Clock-BenchStart;
    Elapsed=T.Period*.48f+Age;
    MoveDevices();
    if(!Measures[0].Done)
    {
        E.ReturnD=E.BestDistance=Mark-1600.;
        E.GridLane=(Test==1?609.:-411.)*T.Direction;
        E.LastTrap[Site]=-1;
        Reposition(E,true,true);
        Car->ShieldUntil=Test==2?Car->Driver->Time()+2.f:0.f;
        Car->Collision->SetPhysicsLinearVelocity(Track.Rotation(E.Distance).Vector()*2700.);
        Measures[0].Done=true;Measures[0].AtTwo=Car->Health;
        Measures[0].BrakeD=0.;
    }
    Advance(E,Dt);
    Measures[0].BrakeD=FMath::Max(Measures[0].BrakeD,Car->GetVelocity().Z);
    Elapsed=Clock;
    if(Age<1.08f)return;
    const float Loss=Measures[0].AtTwo-Car->Health;
    const double Along=E.Distance-Mark;
    const bool Hit=E.LastTrap[Site]==E.Completed;
    const bool Trajectory=Test==1?Along>330.:
        T.Mechanism==1?(Test==2?Measures[0].BrakeD<390.:Measures[0].BrakeD>390.):Along<80.;
    const bool Pass=Hit==(Test!=1)&&Trajectory&&(Test==0?Loss>2.f:Loss<.2f);
    UE_LOG(LogTemp,Display,TEXT("CR_TRIAL site=%d case=%d hit=%d lost=%.2f x=%.1f vz=%.2f pass=%d"),
        Site,Test,int(Hit),Loss,Along,Measures[0].BrakeD,int(Pass));
    if(!Pass)UE_LOG(LogTemp,Error,TEXT("CR_TRIAL failed interaction %d case %d"),Site,Test);
    Measures[0].Done=false;
    BenchStart=Clock;
    if(++BenchGroup>=TrapCount*3){bTrapTest=false;FPlatformMisc::RequestExit(false);}
}

#endif