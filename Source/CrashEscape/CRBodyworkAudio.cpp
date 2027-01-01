#include "CRGame.h"
#include "CRPanelResponse.h"
#include "CRMovingFleetData.h"
#include "Engine/StaticMesh.h"
#include "CRPhysicsAudio.h"
#include "CRGameplayExperiments.h"
#include "CRArenaFeatures.h"
#include "CRPolishFX.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"

CRPanelResponse::FRub CRPanelResponse::FrontTyreRub(const ACRVehicle& Car)
{
    FRub Result;
    if(Car.Dents.IsEmpty()||!Car.HasMechanicalModel()||Car.Health<=0.f||Car.IsPhasing()||
        Car.IsTeleporting()||Car.GroundedWheels<2||Car.Kind==ECRVehicleKind::Hover||
        !CRGameplay::Enabled(Car.GetWorld(),CRGameplay::PanelDamage))return Result;
    const auto* State=Car.GetWorld()->GetGameState<ACRGameState>();
    if(!State||State->GetServerWorldTimeSeconds()<Car.ShieldUntil)return Result;
    const auto* Model=CRMovingFleet::Find(Car.Kind);
    if(!Model)return Result;
    int32 Slot=-1;
    for(int32 I=0;I<Model->Count;++I)
    {
        const auto& Part=Model->Parts[I];
        if(Part.Type!=2)continue;
        ++Slot;
        if(Slot>=Car.WheelCount()||Part.Offset.X<=0.||Part.Radius<=0.f||
            !Car.MechanicalParts.IsValidIndex(I)||Car.IsMechanicalWheelMissing(Slot)||
            Car.IsPanelDetached(3+Slot)||Car.WheelTravel[Slot]<-6.f)continue;
        const auto* Wheel=Car.MechanicalParts[I].Get();
        if(!Wheel||!Wheel->IsVisible()||Wheel->bHiddenInGame||!Wheel->GetStaticMesh())continue;
        // Use the animated axle and spring displacement in body space. The
        // same worn fender can clear the tyre again once the car straightens.
        const FVector Hub=Wheel->GetRelativeLocation();
        const FVector Axis=Wheel->GetRelativeRotation().Quaternion().GetAxisY();
        if(Hub.Z-Part.Offset.Z<2.5&&FMath::Abs(Axis.X)<.14)continue;
        const double Width=Wheel->GetStaticMesh()->GetBoundingBox().GetExtent().Y;
        auto Gap=[&](const FVector& P)
        {
            const double Along=P|Axis;
            return FMath::Max(FMath::Abs(Along)-Width,(P-Axis*Along).Size()-Part.Radius);
        };
        for(const auto& D:Car.Dents)
        {
            const FVector Relative=D.Point-Hub;
            if(D.Push.SizeSquared()<36.||D.Point.Y*Hub.Y<=0.||Relative.Z<Part.Radius*.15||
                FMath::Abs(Relative.X)>Part.Radius+20.)continue;
            const FVector VisiblePush=D.Push*Car.DentTravel(int32(&D-Car.Dents.GetData()));
            const double Before=Gap(Relative),After=Gap(Relative+VisiblePush);
            if(Before< -4.||After>1.5||Before-After<2.)continue;
            const float Contact=FMath::Clamp(float(.26-After*.044),.2f,.85f);
            if(Contact<=Result.Strength)continue;
            Result.Strength=Contact;
            Result.Wheel=Slot;
            Result.Contact=Car.VisualRoot->GetComponentTransform().TransformPosition(D.Point+VisiblePush);
        }
    }
    return Result;
}

void ACRVehicle::UpdateBodyworkAudio()
{
    const float Now=GetWorld()->GetTimeSeconds();
    if(Now<NextBodyworkAudio||Health<=0||IsPhasing()||GetNetMode()==NM_DedicatedServer)return;
    const bool CheckTyres=HasMechanicalModel()&&!Dents.IsEmpty();
    if(!PanelDamageEnabled()&&!CheckTyres)return;
    NextBodyworkAudio=Now+(CheckTyres?.15f:.55f);
    const auto* State=GetWorld()->GetGameState<ACRGameState>();
    if(!State||State->bLobby||State->bOver||!GroundedWheels||GetVelocity().Size2D()<180||!ACRPolishFX::NearView(GetWorld(),GetActorLocation(),1800))return;
    if(!CRGameplay::Enabled(GetWorld(),CRGameplay::ImpactCues))return;
    if(CheckTyres)
    {
        const auto Rub=CRPanelResponse::FrontTyreRub(*this);
        if(Rub.Wheel!=INDEX_NONE)
        {
            UCRPhysicsAudio::Cue(GetWorld(),Rub.Contact,TEXT("Scrape"),Rub.Strength,.21f);
            ACRPolishFX::Trail(GetWorld(),Rub.Contact,-GetVelocity()*.07+GetActorUpVector()*26.,
                ACRPolishFX::Smoke,.22f+.22f*Rub.Strength);
            NextBodyworkAudio=Now+.36f;
            return;
        }
    }
    if(!PanelDamageEnabled())return;
    int Slot=INDEX_NONE;float Worst=.39f;
    // The suspension-driven knock handles folded mechanical bumpers.
    for(int I=HasMechanicalModel()?2:0;I<7;++I)if(PanelComponent(I)&&!IsPanelDetached(I)&&PanelWear.IsValidIndex(I)&&PanelWear[I]/100.f>Worst)
    {Slot=I;Worst=PanelWear[I]/100.f;}
    if(Slot==INDEX_NONE)return;
    const bool Rubber=Kind==ECRVehicleKind::Hover&&Slot!=2;
    const float Motion=FMath::Clamp(float(GetVelocity().Size2D()/1800),.15f,1.f);
    // Use a subdued recorded body-panel knock; thin plate pings sounded like coins.
    UCRPhysicsAudio::Cue(GetWorld(),PanelComponent(Slot)->GetComponentLocation(),Rubber?TEXT("Rubber"):TEXT("Rattle"),Worst,(.07f+.07f*Worst)*Motion);
    NextBodyworkAudio=Now+FMath::Lerp(1.2f,.55f,Motion);
}
void ACRVehicle::ScrapeFeedback_Implementation(FVector_NetQuantize Point,float Strength,uint8 Surface)
{
    ++ScrapeFeedbackCount;
    if(!CRGameplay::Enabled(GetWorld(),CRGameplay::ImpactCues)||!ACRPolishFX::NearView(GetWorld(),Point,3000))return;
    ACRPolishFX::Contact(GetWorld(),Point,(FVector(Point)-GetActorLocation()).GetSafeNormal2D(),GetVelocity(),Strength,Surface,1);
    if(Surface==0||Surface==2)
    {
        UCRPhysicsAudio::Cue(GetWorld(),Point,Surface==2?TEXT("Grind"):TEXT("Scrape"),Strength,.49f);
    }
    else UCRPhysicsAudio::Cue(GetWorld(),Point,Surface==1?TEXT("Rubber"):TEXT("Wood"),Strength,.35f);
}
