#include "CRDriveProfiles.h"
#include "CRGame.h"

namespace
{
constexpr float Torque[]={0,1.f,.80f,.63f,.52f,.44f};
}
void ACRVehicle::UpdateTransmission(float Delta,float ForwardSpeed,bool Running)
{
    const auto& Profile=CRDriveProfiles::Get(Kind);
    const auto& GearLimit=Profile.GearLimit;
    const float ShiftDuration=Profile.ShiftSeconds;
    const auto* S=GetWorld()->GetGameState<ACRGameState>();
    const float Now=S?S->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();
    // The intake changes torque, not the gear ratios. Switching nitro at
    // cruising speed must not instantly downshift or halve the displayed RPM.
    const float Max=Speed();
    if(HasAuthority())
    {
        int8 Next=CurrentGear;
        if(!Running)Next=0;
        else if(FMath::Abs(ForwardSpeed)<((ThrottleInput*CurrentGear<0)?32.f:65.f))
            Next=ThrottleInput>.05f?1:ThrottleInput<-.05f?-1:0;
        // Rolling downhill does not select reverse. Retain the selected drive
        // direction until braking has brought the vehicle close to a stop.
        // While rolling out of neutral, select the current travel direction.
        // Opposite input must use the brakes before reverse drive can engage.
        else if(CurrentGear==0&&FMath::Abs(ThrottleInput)>.05f)Next=ForwardSpeed>0?1:-1;
        if(Running&&Next>0&&ThrottleInput>.05f&&ForwardSpeed<220)Next=1;
        const bool Kickdown=Running&&Next>1&&ThrottleInput>.6f&&ForwardSpeed>65&&
            900+FMath::Abs(ForwardSpeed)/FMath::Max(1.f,Max*GearLimit[Next])*5700<2200;
        if(Next>0&&(Now>=NextGearChange||Kickdown)&&GroundedWheels>=2)
        {
            const float RPM=900+FMath::Abs(ForwardSpeed)/FMath::Max(1.f,Max*GearLimit[Next])*5700;
            const bool Climbing=ThrottleInput>.6f&&GetActorForwardVector().Z>.08f;
            // Hold the gear when accelerating hard; shift sooner at part throttle.
            const float Upshift=Climbing?6250.f:FMath::Lerp(4700.f,5700.f,FMath::Clamp(ThrottleInput,0.f,1.f));
            if(RPM>Upshift&&Next<5)++Next;
            else if(RPM<(Climbing?3900.f:ThrottleInput>.6f?3100.f:2100.f)&&Next>1)
            {
                // After braking or an impact, select the usable gear in one shift.
                // The next lower gear must still be safely below its upshift RPM.
                do {--Next;}
                while(ThrottleInput>.6f&&Next>1&&
                    900+FMath::Abs(ForwardSpeed)/FMath::Max(1.f,Max*GearLimit[Next])*5700<(Climbing?3900.f:3100.f)&&
                    900+FMath::Abs(ForwardSpeed)/FMath::Max(1.f,Max*GearLimit[Next-1])*5700<Upshift-350);
            }
        }
        if(Next!=CurrentGear)
        {
            GearShiftUntil=Now+(Next>0&&CurrentGear>0&&ForwardSpeed>=220?ShiftDuration:0.f);
            NextGearChange=Now+Profile.ShiftSeconds+.38f;CurrentGear=Next;ForceNetUpdate();
        }
    }
    const float Limit=CurrentGear>0?Max*GearLimit[FMath::Clamp<int32>(CurrentGear,1,5)]:Max*.45f;
    float Target=Running&&CurrentGear!=0?FMath::Clamp(900+FMath::Abs(ForwardSpeed)/FMath::Max(1.f,Limit)*5700,900.f,6500.f):850.f;
    if(Running&&CurrentGear==1&&ThrottleInput>.05f&&GetActorForwardVector().Z>.08f)
        Target=FMath::Max(Target,FMath::Lerp(900.f,2050.f,ThrottleInput));
    if(Running&&GroundedWheels==0&&FMath::Abs(ThrottleInput)>.1f)Target=FMath::Max(Target,5300.f);
    if(Running&&GroundedWheels>0&&FMath::Abs(ThrottleInput)>.35f)Target=FMath::Min(6400.f,Target+WheelSlip*2000.f);
    if(IsEngineDisabled())Target=0;
    EngineRPM=FMath::FInterpTo(EngineRPM,Target,Delta,Now<GearShiftUntil?18.f:CRDriveProfiles::Engine(Kind).FlywheelResponse);
}
float ACRVehicle::TransmissionTorque() const
{
    const auto& Profile=CRDriveProfiles::Get(Kind);
    const auto& GearLimit=Profile.GearLimit;
    const float ShiftDuration=Profile.ShiftSeconds;
    const auto* S=GetWorld()->GetGameState<ACRGameState>();
    const float Now=S?S->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();
    // Broad torque peak, then a perceptible drop towards the rev limiter.
    const float Revs=FMath::Clamp((EngineRPM-900.f)/5500.f,0.f,1.f);
    const auto& Engine=CRDriveProfiles::Engine(Kind);
    const float Curve=Revs<Engine.PeakRev?FMath::Lerp(Engine.LowTorque,1.f,Revs/Engine.PeakRev):FMath::Lerp(1.f,Engine.HighTorque,(Revs-Engine.PeakRev)/(1.f-Engine.PeakRev));
    // A short torque cut followed by smooth clutch engagement avoids a long dead pause.
    const float Elapsed=ShiftDuration-(GearShiftUntil-Now);
    const float Clutch=Now<GearShiftUntil?FMath::Lerp(.10f,1.f,FMath::SmoothStep(ShiftDuration*.3125f,ShiftDuration,Elapsed)):1.f;
    // Reverse is a short gear with launch torque comparable to first gear.
    // Its lower top speed belongs in the governor, not in a torque penalty.
    return (CurrentGear<0?1.05f:Torque[FMath::Clamp<int32>(CurrentGear,0,5)])*Curve*Clutch;
}