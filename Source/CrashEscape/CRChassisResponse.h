#pragma once

#include "CoreMinimal.h"

namespace CRChassisResponse
{
    // Keep fine centre control and both stops. Only the middle of the rack
    // comes in earlier, inside the existing speed and tyre-limited lock.
    inline float RackDemand(float Input,float SoftCentre,float RoadSpeed,bool Circuit)
    {
        const float Travel=FMath::Abs(Input);
        const float HighSpeed=FMath::SmoothStep(1180.f,2630.f,RoadSpeed);
        const float Mid=FMath::SmoothStep(.035f,.28f,Travel);
        const float Gain=(Circuit?.39f:.26f)*HighSpeed*Mid;
        return Input*(1.f+(Gain-SoftCentre)*(1.f-Travel));
    }

    inline float EntryRate(float Speed,bool Circuit)
    {
        return 1.f+(Circuit?.20f:.13f)*FMath::SmoothStep(1050.f,2450.f,Speed);
    }

    // Separate brake line pressure from engine spool. Switching direction
    // must not feed the previous positive torque back in after a short tap.
    inline void Pedals(float& Throttle,float& Pressure,float Input,bool Braking,
        float Rate,float Speed,float Delta,bool Circuit)
    {
        if(Braking)
        {
            Throttle=0.f;
            const float Demand=FMath::Abs(Input);
            const float Bite=Demand*(Circuit?.68f:.52f);
            Pressure=FMath::FInterpConstantTo(FMath::Max(Bite,Pressure),Demand,Delta,5.f);
            Pressure=FMath::Min(Pressure,Demand);
            return;
        }
        Pressure=0.f;
        if(Input*Throttle<0.f)Throttle=0.f;
        // Shorten the first part of a decisive launch only. Keep the
        // analogue crawl range, the engine curve and the speed governor.
        const float Launch=Input>0.f?FMath::SmoothStep(.35f,.92f,Input)*
            (1.f-FMath::SmoothStep(260.f,1050.f,Speed)):0.f;
        const float TakeUp=Rate*(1.f+.25f*Launch);
        Throttle=FMath::FInterpConstantTo(Throttle,Input,Delta,
            FMath::Abs(Input)>FMath::Abs(Throttle)?TakeUp:10.f);
    }

    // Exact integration of a rack whose response eases in for large
    // requests. A brief key press at speed no longer throws the wheels
    // straight into a bend. Release and countersteer bypass this curve.
    inline float RackTravel(float Error,float Limit,float Speed,float Step,bool Recovering)
    {
        const float Blend=1.f-FMath::Exp(-Step);
        if(Recovering||Limit<=0.f)return Error*Blend;
        const float Ease=.32f*FMath::SmoothStep(1050.f,2450.f,Speed)*
            FMath::Min(1.f,FMath::Abs(Error)/Limit);
        return Error*Blend*(1.f-Ease)/(1.f-Ease*Blend);
    }

    // Average only tyre patches carrying weight. A drooping wheel over
    // dirt cannot flip a whole axle from asphalt to dirt by a vote.
    struct FRoadContact
    {
        float Load=0.f,GripLoad=0.f,SideLoad=0.f;
        void Add(float NormalForce,float Grip,float Side)
        {
            if(NormalForce<=0.f)return;
            Load+=NormalForce;
            GripLoad+=NormalForce*Grip;
            SideLoad+=NormalForce*Side;
        }
        float Grip(float Previous,float Delta) const
        {
            if(Load<=0.f)return 0.f;
            const float Target=GripLoad/Load;
            if(Previous<=0.f)return Target;
            const float Rate=Target<Previous?32.f:14.f;
            return FMath::Lerp(Previous,Target,1.f-FMath::Exp(-Rate*Delta));
        }
        float SteeringAuthority() const
        {
            return Load>0.f?FMath::Clamp(SideLoad/(22.f*Load),.28f,1.f):0.f;
        }
    };

    // Roll-centre correction for lateral contact forces only. Zero on a
    // ramp lip, with unloaded tyres, or once an external hit starts a roll.
    inline float RollShare(float Left,float Right,float Speed,float RollError,
        float Spin,float Slip,float Recovery,bool Circuit)
    {
        const float Support=FMath::SmoothStep(.015f,.13f,FMath::Min(Left,Right));
        const float Corner=FMath::SmoothStep(300.f,1280.f,Speed);
        const float Tipping=FMath::SmoothStep(.16f,.34f,FMath::Abs(RollError));
        const float Tumbling=FMath::SmoothStep(.62f,1.35f,FMath::Abs(Spin));
        const float Sliding=FMath::SmoothStep(.32f,.85f,Slip);
        return (Circuit?.28f:.19f)*Support*Corner*Recovery*
            (1.f-Tipping)*(1.f-Tumbling)*(1.f-Sliding);
    }

    // A firm bump can mark sheet metal below the gameplay damage
    // threshold. Use stopped normal motion, never tangential speed.
    inline float LightCrease(float Closing,float NormalDeltaV)
    {
        if(Closing<420.f||NormalDeltaV<160.f)return 0.f;
        const float Compression=FMath::SmoothStep(420.f,980.f,Closing);
        const float Transfer=FMath::SmoothStep(160.f,520.f,NormalDeltaV);
        return 2.5f+2.25f*Compression*Transfer;
    }

    // Body contact energy in joules, based on the effective mass at the
    // actual point. Sliding along a roof cannot deepen the same dent.
    inline float LandingWork(float Closing,float EffectiveKg)
    {
        const float Excess=FMath::Max(0.f,FMath::Square(Closing)-FMath::Square(900.f));
        return .00005f*EffectiveKg*Excess;
    }
}
