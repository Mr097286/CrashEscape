#include "CRGame.h"
#include "CRBotLearning.h"
#include "CRBowl.h"
#include "CRWindingTrack.h"
#include "CRWorkshopStart.h"
#include "EngineUtils.h"

void ACRDriver::FinishBotTour(bool Success)
{
    if(!BotTourKey.IsEmpty())if(auto* Memory=GetWorld()->GetSubsystem<UCRBotLearning>())Memory->Observe(BotTourKey,Success?1.f:0.f);
    if(Success)++BotToursCompleted;
    BotTourPoints.Reset();BotTourIndex=0;BotTourKey.Empty();BotPathAt=0;
    BotTourChooseAt=Time()+(Success?7.f+GetUniqueID()%6:2.f);
}
bool ACRDriver::UpdateBotTour(bool UrgentRepair)
{
    if(!Vehicle||!HasAuthority())return false;
    const auto* S=GetWorld()->GetGameState<ACRGameState>();
    if(!S||S->bOvertime||UrgentRepair)
    {if(IsBotTouring()){BotTourKey.Empty();FinishBotTour(false);}return false;}
    const float Now=Time();const FVector P=Vehicle->GetActorLocation();
    auto* Memory=GetWorld()->GetSubsystem<UCRBotLearning>();
    const bool Workshop=CRWorkshopStart::Active(GetWorld());
    if(!IsBotTouring()&&Workshop)
    {
        if(BotTourChooseAt==0){BotTourChooseAt=Now+6+GetUniqueID()%10;return false;}
        if(Now<BotTourChooseAt)return false;
        if(CRWorkshopStart::Edge(P)<=0.)
        {
            int32 Ready=0,OnRoad=0;
            for(TActorIterator<ACRDriver> It(GetWorld());It;++It)
                if(It->bBot&&!It->bDead&&It->Vehicle&&!It->IsA<ACRMonkey>())
                {++Ready;OnRoad+=It->IsBotTouring();}
            if(OnRoad>=FMath::Max(1,Ready/3)){BotTourChooseAt=Now+4+GetUniqueID()%5;return false;}
        }
        const int32 Direction=(GetUniqueID()+BotToursCompleted)%2?1:-1;
        CRWorkshopStart::PlanTour(P,Direction,BotTourPoints,BotStyle!=ECRBotStyle::Survivor);
        BotTourKey=FString::Printf(TEXT("workshop/car%d/%d"),int(Vehicle->Kind),Direction);
        BotTourExpires=Now+45.f;BotTourIndex=0;BotPathAt=0;BotStuntRoute.Reset();
    }
    if(!IsBotTouring())
    {
        if(BotTourChooseAt==0){BotTourChooseAt=Now+4+GetUniqueID()%9;return false;}
        if(Now<BotTourChooseAt||!TActorIterator<ACRBowl>(GetWorld())||!TActorIterator<ACRWindingTrack>(GetWorld()))return false;
        // Keep a fight in the bowl while the other drivers make round trips.
        // Drivers already outside may always start a route back through a gate.
        if(ACRBowl::BoundaryDistance(P)<1000)
        {
            int Available=0,Travelling=0;
            for(TActorIterator<ACRDriver> It(GetWorld());It;++It)if(It->bBot&&!It->bDead&&It->Vehicle&&!It->IsA<ACRMonkey>())
            {++Available;if(It->IsBotTouring())++Travelling;}
            if(Travelling>=FMath::Max(1,(Available+1)/2)){BotTourChooseAt=Now+2+GetUniqueID()%3;return false;}
        }
        float Best=FLT_MAX;int Gate=0;const bool Explore=FMath::FRand()<.15f;
        for(int G=0;G<4;++G)
        {
            const FVector Entry=ACRBowl::PointOnPerimeter(G*PI*.5f,2100);
            float Cost=FVector::Dist2D(P,Entry)+1800;
            const FString Key=FString::Printf(TEXT("car%d/gate%d"),int(Vehicle->Kind),G);
            if(Memory&&!Explore)Cost*=Memory->Cost(Key);
            for(TActorIterator<ACRDriver> It(GetWorld());It;++It)if(*It!=this&&It->IsBotTouring()&&FVector::Dist2D(It->BotTourPoints[0],Entry)<700)Cost+=4000;
            Cost*=FMath::FRandRange(.85f,1.15f);if(Cost<Best){Best=Cost;Gate=G;}
        }
        BotTourKey=FString::Printf(TEXT("car%d/gate%d"),int(Vehicle->Kind),Gate);
        int Direction=GetUniqueID()%2?1:-1;const float Start=Gate*.25f;
        const float Lane=(GetUniqueID()%2?1.f:-1.f)*180;
        const bool StartInside=ACRBowl::BoundaryDistance(P)<1000;
        if(StartInside)
        {
            const FVector Across(-FMath::Sin(Gate*PI*.5f),FMath::Cos(Gate*PI*.5f),0);
            for(float Inset:{2100.f,650.f,-850.f})BotTourPoints.Add(ACRBowl::PointOnPerimeter(Gate*PI*.5f,Inset)+Across*Lane);
            BotTourPoints.Add(ACRWindingTrack::CircuitPoint(Start));
        }
        else
        {
            // Join the closest actual road point; angle alone is wrong on this non-circular track.
            float Near=FLT_MAX;int Sample=0;
            for(int I=0;I<128;++I){const float D=FVector::DistSquared2D(P,ACRWindingTrack::CircuitPoint(I/128.f));if(D<Near){Near=D;Sample=I;}}
            Gate=FMath::RoundToInt(Sample/32.f)%4;
            if(Memory&&!Explore)
            {
                const float CW=Memory->Cost(FString::Printf(TEXT("car%d/outer%d/1"),int(Vehicle->Kind),Gate));
                const float CCW=Memory->Cost(FString::Printf(TEXT("car%d/outer%d/-1"),int(Vehicle->Kind),Gate));
                if(FMath::Abs(CW-CCW)>.05f)Direction=CW<CCW?1:-1;
            }
            BotTourKey=FString::Printf(TEXT("car%d/outer%d/%d"),int(Vehicle->Kind),Gate,Direction);
            // Follow the actual road to the next gate, then rejoin the arena.
            // A successful excursion must not strand its driver on an endless outer loop.
            const float From=Sample/128.f;
            const int ExitStep=Direction>0?FMath::FloorToInt(From*4)+1:FMath::CeilToInt(From*4)-1;
            const float To=ExitStep*.25f;
            const int Steps=FMath::Max(2,FMath::CeilToInt(FMath::Abs(To-From)*80));
            for(int I=0;I<=Steps;++I)
            {const float T=FMath::Lerp(From,To,float(I)/Steps);BotTourPoints.Add(ACRWindingTrack::CircuitPoint(T)+ACRWindingTrack::CircuitRight(T)*Lane);}
            const int Exit=(ExitStep+4)%4;
            for(float Inset:{-850.f,650.f,2100.f})BotTourPoints.Add(ACRBowl::PointOnPerimeter(Exit*PI*.5f,Inset));
        }
        // Both approaches start following their first useful waypoint
        // immediately, including when beginning outside the bowl.
        if(StartInside)
        {
            for(int I=1;I<=20;++I){const float T=Start+Direction*I/80.f;BotTourPoints.Add(ACRWindingTrack::CircuitPoint(T)+ACRWindingTrack::CircuitRight(T)*Lane);}
            const int Exit=(Gate+Direction+4)%4;
            for(float Inset:{-850.f,650.f,2100.f})BotTourPoints.Add(ACRBowl::PointOnPerimeter(Exit*PI*.5f,Inset));
        }
        BotTourExpires=Now+65;BotTourIndex=0;BotPathAt=0;BotStuntRoute.Reset();
    }
    if(Now>BotTourExpires){FinishBotTour(false);return false;}
    while(BotTourPoints.IsValidIndex(BotTourIndex)&&FVector::Dist2D(P,BotTourPoints[BotTourIndex])<480)++BotTourIndex;
    if(!BotTourPoints.IsValidIndex(BotTourIndex)){FinishBotTour(true);return false;}
    DriveBotTo(BotTourPoints[BotTourIndex],0,false);return true;
}
