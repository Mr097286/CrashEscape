#include "CREngineWave.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CRGame.h"
#include "CRMovingFleetData.h"
#include "Misc/AutomationTest.h"
#include "Misc/Crc.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRMotorVoiceProfiles,"CrashEscape.Audio.EngineVoices",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRMotorVoiceProfiles::RunTest(const FString&)
{
    constexpr int Frames=1024,Blocks=20;
    TSet<uint32> Waveforms;
    TSet<int32> Kinds;
    TestEqual(TEXT("One profile per playable car"),int32(UE_ARRAY_COUNT(CREngineDSP::Profiles)),
        int32(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)));
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        const auto* P=CREngineDSP::Find(int(Model.Kind));
        if(!TestNotNull(TEXT("Playable car has an engine profile"),P))continue;
        Kinds.Add(P->Kind);
        auto* W=NewObject<UCREngineWave>();
        W->Setup(*P,0);
        TestTrue(TEXT("Mono stream with a vehicle-specific motor"),W->NumChannels==1&&W->Kind()==int(Model.Kind));
        TArray<int16> PCM;PCM.SetNumUninitialized(Frames);
        uint32 Hash=0;
        int32 Peak=0;
        auto Segment=[&](float RPM,float Load,bool Shift=false,bool Fault=false)
        {
            W->SetDrive(RPM,Load,Shift,Fault);
            double Sum=0.;
            for(int Block=0;Block<Blocks;++Block)
            {
                const int32 Bytes=W->GeneratePCMData(reinterpret_cast<uint8*>(PCM.GetData()),Frames);
                if(Bytes!=Frames*int32(sizeof(int16))){AddError(TEXT("Procedural stream starved"));return 0.;}
                Hash=FCrc::MemCrc32(PCM.GetData(),Bytes,Hash);
                for(const int16 S:PCM)
                {
                    Peak=FMath::Max(Peak,FMath::Abs(int32(S)));
                    if(Block>=Blocks/2)Sum+=double(S)*S;
                }
            }
            return FMath::Sqrt(Sum/(Frames*(Blocks/2)))/32768.;
        };
        const double Idle=Segment(850,0);
        const double Full=Segment(5100,1);
        const double Lift=Segment(5100,0);
        const double Change=Segment(3200,1,true);
        const double Fault=Segment(3200,.7f,false,true);
        Waveforms.Add(Hash);
        AddInfo(FString::Printf(TEXT("CR_MOTOR %s idle=%.3f load=%.3f coast=%.3f gear=%.3f damage=%.3f peak=%d pcm=%08x"),
            UTF8_TO_TCHAR(P->Name),Idle,Full,Lift,Change,Fault,Peak,Hash));
        TestTrue(TEXT("Idle, traction, release, shift and damaged motor stay audible"),
            Idle>.012&&Full>.025&&Lift>.01&&Change>.005&&Fault>.01);
        TestTrue(TEXT("Throttle changes energy at the same RPM; no clipping"),Full>Lift*1.12&&Peak<32500);
    }
    TestEqual(TEXT("All 19 IDs and recordings differ"),Waveforms.Num(),19);
    TestEqual(TEXT("No duplicate model mappings"),Kinds.Num(),19);
    return true;
}
#endif
