#include "CRBotLearning.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/FileManager.h"

void UCRBotLearning::EnsureLoaded()
{
    if(bLoaded)return;bLoaded=true;
    // Synthetic test worlds have no game instance and must never write player data.
    if(!GetWorld()||!GetWorld()->GetGameInstance()||GetWorld()->GetNetMode()==NM_Client)return;
    ProfilePath=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("AI/BotExperience-v1.tsv"));
    FParse::Value(FCommandLine::Get(),TEXT("CRBotLearningFile="),ProfilePath);
    LoadProfile(ProfilePath);
}
float UCRBotLearning::Cost(const FString& Key)
{
    EnsureLoaded();const auto* E=Experience.Find(Key);
    return E?1.f+(.5f-E->Quality)*(E->Quality>=.5f?.4f:1.3f):1.f;
}
int32 UCRBotLearning::Samples(const FString& Key)
{EnsureLoaded();const auto* E=Experience.Find(Key);return E?E->Samples:0;}
void UCRBotLearning::Observe(const FString& Key,float Reward)
{
    EnsureLoaded();if(!FMath::IsFinite(Reward)||Key.IsEmpty()||Key.Len()>160||Key.Contains(TEXT("\t"))||Key.Contains(TEXT("\n"))||Key.Contains(TEXT("\r")))return;
    // Leave room for route-level outcomes even after visiting many ground cells.
    if(!Experience.Contains(Key)&&(Experience.Num()>=384||(Key.StartsWith(TEXT("cell/"))&&Experience.Num()>=320)))return;
    auto& E=Experience.FindOrAdd(Key);E.Quality=FMath::Lerp(E.Quality,FMath::Clamp(Reward,0.f,1.f),.22f);E.Samples=FMath::Min(E.Samples+1,100000);bDirty=true;
}
bool UCRBotLearning::LoadProfile(const FString& File)
{
    if(IFileManager::Get().FileSize(*File)>131072)return false;
    TArray<FString> Lines;if(!FFileHelper::LoadFileToStringArray(Lines,*File)||Lines.IsEmpty()||Lines[0]!=TEXT("CR_BOT_EXPERIENCE_V1"))return false;
    TMap<FString,FCRRouteExperience> Parsed;
    for(int i=1;i<Lines.Num();++i)
    {
        TArray<FString> F;Lines[i].ParseIntoArray(F,TEXT("\t"),false);FCRRouteExperience E;
        if(F.Num()!=3||F[0].IsEmpty()||F[0].Len()>160||!LexTryParseString(E.Quality,*F[1])||!LexTryParseString(E.Samples,*F[2])||!FMath::IsFinite(E.Quality)||E.Quality<0||E.Quality>1||E.Samples<1||E.Samples>100000||Parsed.Contains(F[0])||Parsed.Num()>=384)return false;
        Parsed.Add(F[0],E);
    }
    Experience=MoveTemp(Parsed);bDirty=false;return true;
}
bool UCRBotLearning::SaveProfile(const FString& File) const
{
    FString Text=TEXT("CR_BOT_EXPERIENCE_V1\n");TArray<FString> Keys;Experience.GetKeys(Keys);Keys.Sort();
    for(const auto& K:Keys){const auto& E=Experience[K];Text+=FString::Printf(TEXT("%s\t%.6f\t%d\n"),*K,E.Quality,E.Samples);}
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(File),true);
    const FString Temp=File+TEXT(".tmp");
    return FFileHelper::SaveStringToFile(Text,*Temp,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)&&IFileManager::Get().Move(*File,*Temp,true,true);
}
void UCRBotLearning::Flush()
{EnsureLoaded();if(bDirty&&!ProfilePath.IsEmpty()&&GetWorld()->GetNetMode()!=NM_Client&&SaveProfile(ProfilePath))bDirty=false;}
void UCRBotLearning::Deinitialize(){Flush();Super::Deinitialize();}
FString UCRBotLearning::Cell(const FVector& P)
{return FString::Printf(TEXT("cell/%d/%d/%d"),FMath::FloorToInt(P.X/800),FMath::FloorToInt(P.Y/800),FMath::FloorToInt(P.Z/350));}
