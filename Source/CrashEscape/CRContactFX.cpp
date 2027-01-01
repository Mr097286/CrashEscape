#include "CRGame.h"
#include "CRPolishFX.h"
#include "CRPhysicsAudio.h"
#include "CRGameplayExperiments.h"
#include "CRContactChips.inl"

void ACRPolishFX::Contact(UWorld* W,const FVector& P,const FVector& Out,const FVector& Motion,float Strength,uint8 PackedSurface,uint8 Type)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(CR_ContactFX);
    if(!FMath::IsFinite(Strength)||Strength<=0||P.ContainsNaN()||Out.ContainsNaN()||Motion.ContainsNaN()||!NearView(W,P,4200))return;
    auto* F=Get(W);if(!F)return;const float Now=W->GetTimeSeconds(),S=FMath::Clamp(Strength,.1f,1.5f);
    const uint8 Surface=PackedSurface&0x3f;
    const bool bMetal=Surface==0||Surface==2;
    const bool bPhysical=Type==0&&bMetal&&(PackedSurface&0x80);
    const bool bLens=bPhysical&&(PackedSurface&0x40);
    const bool bTrim=bPhysical&&(bLens||S>=.55f);
    constexpr uint8 LensPatch=3;
    const uint8 Patch=bLens?LensPatch:Type;
    F->RecentContacts.RemoveAll([Now](const FContact& C){return Now-C.Time>.09f;});
    // Both bodies may report this hit, including a panel tear at the same spot.
    bool bSharedPatch=false,bLensOnly=false;
    for(const auto& C:F->RecentContacts)
    {
        if(FVector::DistSquared(C.Point,P)>=FMath::Square(100.f))continue;
        if(C.Type==Patch||(Type==0&&C.Type==LensPatch))return;
        // Either vehicle can report the impact first. A later lens event
        // adds only its glints, without replaying the other car's sparks.
        if(bLens&&C.Type==0)bLensOnly=true;
        bSharedPatch=true;
    }
    if(F->RecentContacts.Num()>=12)return;F->RecentContacts.Add({P,Now,Patch});
    auto& R=F->Random;
    const FVector N=Out.GetSafeNormal(UE_SMALL_NUMBER,FVector::UpVector);
    const FVector Across=FVector::CrossProduct(FVector::UpVector,N).GetSafeNormal(UE_SMALL_NUMBER,FVector::RightVector);
    const FVector Slip=-FVector::VectorPlaneProject(Motion,N);
    const FVector Along=Slip.GetClampedToMaxSize(1600)*.24;
    const bool bScrape=Type==1,bTear=Type==2;
    const float Energy=FMath::SmoothStep(.12f,1.35f,S);
    if(bMetal)
    {
        // A slide draws one narrow trail behind the moving contact. A crush
        // ejects two fans in the panel plane, visible from a chase camera.
        const FVector TrailDir=Slip.GetSafeNormal(1.,Across);
        const int32 Count=bScrape?FMath::RoundToInt(5+S*8):bTear?12:FMath::RoundToInt(4+Energy*18);
        const int32 Sparks=bLensOnly?0:bSharedPatch?Count/2:Count;
        const int32 Glints=bLens?FMath::RoundToInt(4+Energy*4):0;
        const int32 FirstChip=F->ContactChips.Num();
        if(!bScrape&&!bSharedPatch&&S>.22f)F->EmitContactChips(P,N,Along,S);
        if(!bScrape&&((!bSharedPatch&&S>=.7f)||bLens))F->ReserveBurst(Sparks+Glints+(bSharedPatch?0:3));
        if(bTrim)
        {
            // Convert part of this spray into wafer-thin flakes and larger
            // trim slivers. They share the original bounce and trace budget.
            for(int32 I=FirstChip;I<F->ContactChips.Num();I+=3)
            {
                auto& Flake=F->ContactChips[I];
                const bool bStrip=Flake.Layer==1;
                const FVector Side=Across*(bStrip?1.:-1.);
                Flake.Size=bStrip?FVector(11+Energy*7,3.8,.85):FVector(6+Energy*4,5.5,.38);
                Flake.Spin*=1.7;
                Flake.Position=P+Side*10+N*4+R.VRand()*4;
                Flake.Velocity=Along*.42+N*R.FRandRange(25,85)+Side*R.FRandRange(165,360)+FVector(0,0,R.FRandRange(110,235));
            }
        }
        // Short, cool reflections distinguish shattered lenses from hot
        // metal. The bright flecks fade in flight, leaving the tumbling trim.
        for(int32 I=0;I<Glints;++I)
        {
            const FVector Side=Across*((I&1)?-1.:1.);
            const FVector V=N*R.FRandRange(125,310)+Side*R.FRandRange(160,375)+Along*.34+FVector(0,0,R.FRandRange(85,240));
            const FVector Size(R.FRandRange(6,13),R.FRandRange(2.5,5.5),R.FRandRange(.8,2.1));
            F->Add(Electric,P+N*5+Side*8+R.VRand()*5,V,Size,R.FRandRange(.25f,.40f),0,960,FQuat::Identity,R.FRandRange(.32f,.58f));
        }
        if(bLensOnly)return;
        for(int32 I=0;I<Sparks;++I)
        {
            if(bScrape)
            {
                const FVector V=TrailDir*R.FRandRange(280,510)*(1.f+S)+N*R.FRandRange(-55,35)+FVector(0,0,R.FRandRange(30,145));
                F->Add(Spark,P+TrailDir*R.FRandRange(0,18)+R.VRand()*4,V,FVector(R.FRandRange(11,26)*(1.f+S),1.2,1.2),R.FRandRange(.13f,.26f),0,680);
                continue;
            }
            const bool bAccent=I<4&&S>=.7f;
            const FVector Side=Across*((I&1)?-1.:1.);
            const float Speed=FMath::Lerp(.43f,1.16f,Energy);
            const float Spread=bAccent?R.FRandRange(530,720):R.FRandRange(100,480);
            const float Lift=bTear?R.FRandRange(240,470):R.FRandRange(90,365);
            const FVector V=(Side*Spread+N*R.FRandRange(-75,95)+FVector(0,0,Lift))*Speed+Along*.52;
            const float Length=(bAccent?R.FRandRange(37,61):R.FRandRange(9,27))*Speed;
            const float Width=bAccent?2.8f:1.15f+Energy*.6f;
            // Start the hot stroke just outside the seam. It burns out
            // quickly while shorter sparks arc down under gravity.
            const FVector Start=P+V.GetSafeNormal()*Length*.55+R.VRand()*4;
            F->Add(Spark,Start,V,FVector(Length,Width,Width),bAccent?.14f:R.FRandRange(.17f,.29f)+Energy*.16f,0,840);
        }
    }
    if(bSharedPatch)return;
    // Wood and rubber have their own physical debris. Keep their feedback
    // soft, without adding generic pieces of metal from the cosmetic pool.
    const int32 Puffs=bScrape||S<.2f?1:3;
    for(int32 I=0;I<Puffs;++I)
    {
        const FVector Side=Across*(I==0?0:I==1?1:-1);
        const FVector V=Side*(60+Energy*95)+Along*(bScrape?.56:.25)+FVector(0,0,I==0?50:23);
        const float Size=(17+S*22)*(I==0?1.f:.7f);
        F->Add(Dust,P+Side*9+R.VRand()*5,V,FVector(Size),bScrape?.25f:.44f+Energy*.16f,34,0,FQuat::Identity,Surface==1?.16f:Surface==3?.4f:.29f);
    }
}

void ACRVehicle::PanelTearFeedback_Implementation(FVector_NetQuantize Point)
{
    ++TearFeedbackCount;
    if(!CRGameplay::Enabled(GetWorld(),CRGameplay::ImpactCues))return;
    ImpactPanelJolt=FMath::Max(ImpactPanelJolt,1.f);
    ACRPolishFX::Contact(GetWorld(),Point,(FVector(Point)-GetActorLocation()).GetSafeNormal(),GetVelocity(),.8f,0,2);
    UCRPhysicsAudio::Cue(GetWorld(),Point,TEXT("Tear"),.85f,.70f);
    if(Driver)if(auto* PC=Cast<ACRController>(Driver->GetController());PC&&PC->IsLocalController())PC->AddContactKick(Point,.3f);
}
