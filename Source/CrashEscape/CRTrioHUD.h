#pragma once
#include "CRTrio.h"

class ACRController;
class SWidget;
namespace CRTrioHUD
{
    inline bool Friendly(int32 Viewer,int32 Other)
    {
        const int32 Team=CRTrio::TeamForId(Viewer);
        return Team&&Other!=Viewer&&Team==CRTrio::TeamForId(Other);
    }
    inline FLinearColor Aqua(){return FLinearColor(.025f,.97f,.78f);}
    TSharedRef<SWidget> Counter(TWeakObjectPtr<ACRController> Controller,int32 Team,TSharedRef<SWidget> Standard);
    TSharedRef<SWidget> Markers(TWeakObjectPtr<ACRController> Controller,TFunction<ACRDriver*()> Viewed);
}
