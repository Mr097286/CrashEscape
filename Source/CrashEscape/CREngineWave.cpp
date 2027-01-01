#include "CREngineWave.h"

UCREngineWave::UCREngineWave(const FObjectInitializer& Init):Super(Init)
{
    NumChannels=1;
    SetSampleRate(CREngineDSP::Rate);
    Duration=INDEFINITELY_LOOPING_DURATION;
    bLooping=true;
}

void UCREngineWave::Setup(const CREngineDSP::FProfile& Profile,uint32 Instance)
{
    Voice.Init(Profile,Instance);
}

void UCREngineWave::SetDrive(float RPM,float Load,bool Shifting,bool Damaged)
{
    Packet.store(CREngineDSP::Demand(RPM,Load,Shifting,Damaged),std::memory_order_relaxed);
}

int32 UCREngineWave::OnGeneratePCMAudio(TArray<uint8>& Buffer,int32 Samples)
{
    if(!Voice.Spec||Samples<=0)return 0;
    Buffer.SetNumUninitialized(Samples*sizeof(int16),EAllowShrinking::No);
    Voice.Render(reinterpret_cast<int16*>(Buffer.GetData()),Samples,Packet.load(std::memory_order_relaxed));
    return Samples;
}
