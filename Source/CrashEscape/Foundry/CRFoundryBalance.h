#pragma once
#include "CoreMinimal.h"
namespace CRFoundryBalance
{
    // Torque and brake adjustments sit on top of each car's own gears,
    // drivetrain, tyres and load transfer. No ranking or lap-time inputs.
    constexpr float DraftSpeed=.102f;
    constexpr float DraftPull=.14f;
    struct FCharacter { float Top, Pull, Rack, Brake, Tyre; };
    inline FCharacter Tune(int32 Kind)
    {
        switch(Kind){
          case 1: return {141,1.117f,0.880f,1.130f,1.072f};
          case 11: return {148,1.006f,1.020f,0.990f,1.008f};
          case 12: return {140,1.109f,0.900f,1.160f,1.103f};
          case 13: return {146,1.030f,1.000f,1.080f,1.028f};
          case 14: return {151,1.108f,1.040f,0.975f,0.976f};
          case 15: return {148,0.986f,1.020f,1.010f,1.006f};
          case 16: return {146,1.012f,0.985f,1.020f,1.022f};
          case 17: return {147,1.010f,1.000f,1.014f,1.014f};
          case 18: return {145,1.040f,0.964f,1.052f,1.031f};
          case 19: return {142,1.108f,0.910f,1.140f,1.086f};
          case 20: return {150,0.992f,1.036f,0.990f,0.984f};
          case 21: return {149,0.955f,1.040f,0.976f,0.991f};
          case 22: return {147,0.981f,1.012f,1.028f,1.023f};
          case 23: return {145,1.060f,0.963f,1.048f,1.032f};
          case 24: return {144,1.084f,0.937f,1.080f,1.046f};
          case 25: return {143,0.974f,0.935f,1.092f,1.061f};
          case 26: return {147,1.018f,0.975f,1.019f,1.022f};
          case 27: return {149,0.991f,0.934f,1.058f,0.994f};
          case 28: return {150,0.979f,0.955f,1.001f,1.002f};
          default: return {145,1,1,1,1};
        }
    }
    inline float Kmh(int32 Kind){return Tune(Kind).Top;}
}
