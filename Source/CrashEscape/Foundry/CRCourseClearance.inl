// Included by CRFoundryDevices.cpp in development builds. This probe uses
// the registered game-world bodies, including components loaded by the map.
#include "CRTrackFork.h"
#include "CRRaceTyres.h"
#include "../CRGame.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace CRCourseClearance
{
    static void Check(ACRFoundryRace& Race)
    {
        if(!Race.bReady||Race.ActorHasTag(TEXT("CR_ClearanceDone"))||
           !FParse::Param(FCommandLine::Get(),TEXT("CRFoundryQA"))||
           !FParse::Param(FCommandLine::Get(),TEXT("CRClearanceQA")))return;
        Race.Tags.Add(TEXT("CR_ClearanceDone"));
        UWorld* W=Race.GetWorld();
        const auto& Road=Race.Track;
        const double L=Road.Length();
        const TCHAR* Map=Road.Polar?TEXT("port"):Road.River?TEXT("rift"):TEXT("pass");
        FCollisionQueryParams Query(SCENE_QUERY_STAT(CourseClearance),false);
        Query.bFindInitialOverlaps=true;
        Query.bReturnFaceIndex=true;
        // Grid participants, legitimate rolling tyres and the moving heads of
        // traps have their own tests. Never disable a real collision in play.
        int32 Heads=0,Tyres=0;
        for(TActorIterator<AActor> It(W);It;++It)
        {
            if(It->IsA<ACRRaceTyre>()){++Tyres;Query.AddIgnoredActor(*It);}
            else if(It->IsA<ACRVehicle>()||It->IsA<ACRDriver>())Query.AddIgnoredActor(*It);
        }
        TInlineComponentArray<UPrimitiveComponent*> Parts(&Race);
        for(auto* P:Parts)if(P->ComponentHasTag(TEXT("CR_MachineHead"))){Query.AddIgnoredComponent(P);++Heads;}
        int32 Samples=0,Sweeps=0,Missing=0,Steps=0,Blocked=0;
        int32 Reports=0;
        const FVector Z=FVector::UpVector;
        const FCollisionObjectQueryParams Ground(ECC_WorldStatic);
        // Each sweep spans the full interval and represents the cross-section
        // of a 2.2 m wide car from the undertray to the roof. Offset the test
        // on the ramp normal, not world Z, to avoid catching its own road.
        const auto Section=FCollisionShape::MakeBox(FVector(8.,110.,78.));
        auto Scan=[&](int32 Path,int32 Lane,double Start,double Span,auto Offset)
        {
            FVector Prev=FVector::ZeroVector,PrevNormal=Z;
            bool Prior=false;
            double LastBlock=-1000.,LastMiss=-1000.;
            const int32 Count=FMath::CeilToInt(Span/48.);
            for(int32 I=0;I<=Count;++I)
            {
                ++Samples;
                const double U=double(I)/Count,S=U*Span,D=Start+S,Side=Offset(S);
                const FVector Base=Road.Point(D,Side);
                FHitResult Floor;
                const bool OnDeck=W->LineTraceSingleByObjectType(Floor,Base+Z*(Path?990.:55.),
                    Base-Z*(Path?820.:70.),Ground,Query);
                const bool IsFloor=OnDeck&&Floor.ImpactNormal.Z>.28;
                if(!IsFloor)
                {
                    if(S-LastMiss>220.){
                        ++Missing;
                        if(++Reports<=90)UE_LOG(LogTemp,Display,TEXT("CR_CLEAR_GAP map=%s path=%d lane=%d d=%.2f side=%.1f hit=%s"),
                            Map,Path,Lane,D*.01,Side,*GetNameSafe(Floor.GetComponent()));
                    }
                    LastMiss=S;Prior=false;continue;
                }
                const FVector Now=Floor.ImpactPoint,N=Floor.ImpactNormal;
                if(Prior)
                {
                    const FVector Step=Now-Prev;
                    const double Jump=Step.Dot(PrevNormal);
                    if(FMath::Abs(Jump)>13.&&FMath::Abs(Step.Dot(N))>13.)
                    {
                        ++Steps;
                        if(++Reports<=90)UE_LOG(LogTemp,Display,TEXT("CR_CLEAR_STEP map=%s path=%d lane=%d d=%.2f side=%.1f step=%.1f hit=%s"),
                            Map,Path,Lane,D*.01,Side,Jump,*GetNameSafe(Floor.GetComponent()));
                    }
                    if(Step.SizeSquared()>1.)
                    {
                        const FQuat Frame=FRotationMatrix::MakeFromXZ(Step,Z).ToQuat();
                        const FVector Lift=Frame.GetAxisZ()*96.;
                        for(int32 Direction:{1,-1}){
                        ++Sweeps;
                        FHitResult Hit;
                        const FVector A=(Direction>0?Prev:Now)+Lift,B=(Direction>0?Now:Prev)+Lift;
                        if(W->SweepSingleByChannel(Hit,A,B,Frame,ECC_PhysicsBody,Section,Query)&&
                           Hit.GetComponent()&&Hit.GetComponent()->IsPhysicsCollisionEnabled())
                        {
                            if(S-LastBlock>220.){
                                ++Blocked;
                                const auto* P=Hit.GetComponent();
                                if(++Reports<=90)UE_LOG(LogTemp,Display,TEXT("CR_CLEAR_BLOCK map=%s path=%d lane=%d d=%.2f side=%.1f dir=%d actor=%s component=%s hidden=%d xyz=%s normal=%s face=%d"),
                                    Map,Path,Lane,D*.01,Side,Direction,*GetNameSafe(Hit.GetActor()),*GetNameSafe(P),
                                    int(!P->IsVisible()||P->bHiddenInGame||(Hit.GetActor()&&Hit.GetActor()->IsHidden())),
                                    *Hit.ImpactPoint.ToString(),*Hit.ImpactNormal.ToString(),Hit.FaceIndex);
                            }
                            LastBlock=S;
                        }
                        }
                    }
                }
                Prev=Now;PrevNormal=N;Prior=true;
            }
        };
        for(int32 I=-5;I<=5;++I)Scan(0,I,0.,L,[I](double){return I*209.;});
        if(Road.Polar)
        {
            for(int32 Lane=-2;Lane<=2;++Lane)
                Scan(1,Lane,CRTrackFork::PortIn*L,(CRTrackFork::PortOut-CRTrackFork::PortIn)*L,[&](double S){
                    const double T=CRTrackFork::PortIn+S/L;
                    const double K=CRTrackFork::IceWidth(T)/2454.;
                    return FMath::Lerp(785.,2453.+Lane*450.,K);
                });
        }
        else for(int32 Index=0;Index<(Road.River?2:1);++Index)
        {
            const auto Fork=CRTrackFork::Path(Road.River,Index,L);
            const double LeadIn=CRTrackFork::Lead(Road.River,Fork.Sign);
            const double RunOut=CRTrackFork::Tail(Road.River,Fork.Sign);
            for(int32 Lane=-1;Lane<=1;++Lane)
                Scan(Index+1,Lane,Fork.Start-LeadIn,Fork.Span+LeadIn+RunOut,[&](double Along){
                    const double S=Along-LeadIn;
                    const double K=FMath::SmoothStep(-LeadIn,4900.,S)*FMath::SmoothStep(-RunOut,6000.,Fork.Span-S);
                    const double Shift=Road.River?CRTrackFork::Separation(S,Fork.Span):0.;
                    return Fork.Sign*(Shift+FMath::Lerp(740.,1840.+Lane*340.,K));
                });
        }
        // Longitudinal sweeps cannot see excess wall height. Check both
        // sides at quarter-metre clearance from the top of each profile.
        int32 Crossings=0,WrongHeight=0;
        for(int32 I=0;I<128;++I)for(int32 Sign:{-1,1})
        {
            const double T=(I+.32)/128.;
            if(CRTrackFork::Opening(Road.Polar,Road.River,T,L)==Sign)continue;
            const double Edge=(Road.River?1200.:1226.)*Sign;
            for(double H:{78.,125.})
            {
                const FVector Start=Road.Point(T*L,Edge-135.*Sign,H);
                const FVector End=Road.Point(T*L,Edge+65.*Sign,H);
                FHitResult Hit;
                const bool Block=W->LineTraceSingleByObjectType(Hit,Start,End,Ground,Query);
                ++Crossings;
                if(Block!=(H<100.))
                {
                    if(++WrongHeight<=5)
                        UE_LOG(LogTemp,Error,TEXT("CR_CLEAR_WALL map=%s t=%.4f side=%d z=%.0f hit=%s"),Map,T,Sign,H,*GetNameSafe(Hit.GetComponent()));
                }
            }
        }
        UE_LOG(LogTemp,Display,TEXT("CR_RAIL_CHECK map=%s probes=%d failures=%d"),Map,Crossings,WrongHeight);
        UE_LOG(LogTemp,Display,TEXT("CR_CLEAR_DONE map=%s samples=%d sweeps=%d blockers=%d gaps=%d steps=%d trap_heads=%d tyres=%d"),
            Map,Samples,Sweeps,Blocked,Missing,Steps,Heads,Tyres);
    }
}
