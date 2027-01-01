#include "CRGame.h"
#include "CRPolishFX.h"
#include "CRArenaFeatures.h"
#include "CRBowl.h"
#include "CRDrivingSurface.h"
#include "CRContactFoley.h"
#include "CRPhysicsAudio.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Sound/SoundWave.h"
#include "Sound/SoundAttenuation.h"

void ACRVehicle::UpdateDrivingFX(float Delta)
{
    if(GetNetMode()==NM_DedicatedServer)return;
    const auto* S=GetWorld()->GetGameState<ACRGameState>();const float Now=GetWorld()->GetTimeSeconds();const FVector V=GetVelocity();
    if(!S||S->bLobby||S->bOver||!ACRPolishFX::NearView(GetWorld(),GetActorLocation(),4500)){if(TyreAudio->IsPlaying())TyreAudio->Stop();return;}
    UpdateTyreMud();
    if(IsPhasing()){if(TyreAudio->IsPlaying())TyreAudio->Stop();return;}
    // RPM, a gear change and lifting off the throttle must never imitate
    // the ability. Refresh only the local sockets, not a cloud of sprites.
    const bool Boosting=Driver&&Driver->Time()<Driver->BoostUntil&&Health>0&&!IsEngineDisabled()&&!IsTeleporting();
    if(Boosting&&(!bFXBoost||Now>=NextBoostFX))
    {
        const bool Twin=Kind==ECRVehicleKind::Tricycle||Kind==ECRVehicleKind::Muscle||Kind==ECRVehicleKind::Virazh||Kind==ECRVehicleKind::Klyk;
        const auto Extent=Collision->GetUnscaledBoxExtent();
        double Rear=-Extent.X+1.,Height=-Extent.Z*.45,Outlet=Extent.Y*.49;
        if(HasMechanicalModel()&&MechanicalParts[0]->GetStaticMesh())
        {
            const FBox Body=MechanicalParts[0]->GetStaticMesh()->GetBoundingBox().TransformBy(MechanicalParts[0]->GetRelativeTransform());
            Rear=Body.Min.X+1.;
            Height=FMath::Lerp(Body.Min.Z,Body.Max.Z,.11);
            Outlet=FMath::Max(16.,Body.GetExtent().Y*.55);
        }
        const FVector Nozzle=Kind==ECRVehicleKind::Tricycle?FVector(-75,45.5,-14):FVector(Rear,Outlet,Height);
        if(auto* FX=ACRPolishFX::Get(GetWorld()))
        {
            FX->Nitro(*this,Nozzle,Twin);
            if(!bFXBoost)ACRPolishFX::Burst(GetWorld(),VisualRoot->GetComponentTransform().TransformPosition(Nozzle),ACRPolishFX::Boost);
        }
        NextBoostFX=Now+.15f;
    }
    bFXBoost=Boosting;
    if(!GroundedWheels){FXAirTime+=Delta;FXFallSpeed=FMath::Max(FXFallSpeed,float(-V.Z));}
    else
    {
        if(FXAirTime>.18f&&FXFallSpeed>260)
        {
            const float Force=FMath::Clamp(FXFallSpeed/850.f,.35f,1.5f);const FVector P=GetActorLocation()-GetActorUpVector()*WheelBottom();
            // The touchdown belongs to this transition only. LandingImpact
            // also runs for rams and replicated suspension corrections.
            ACRPolishFX::Burst(GetWorld(),P,ACRPolishFX::LandingSilent,Force);
            if(auto* Audio=GetWorld()->GetSubsystem<UCRPhysicsAudio>())
            {
                const bool Local=Driver&&Driver->IsLocallyControlled()&&Driver->IsPlayerControlled();
                Audio->Play(P,CRContactFoley::LandingBank(DrivingSurface),Force,Local?1.14f:.90f,Local);
                if(const auto* FX=ACRPolishFX::Get(GetWorld());FX&&FX->Wet(P))
                    Audio->Play(P,TEXT("Splash"),Force,.53f,Local);
            }
            LandingImpact(FXFallSpeed);
            if(Driver)if(auto* PC=Cast<ACRController>(Driver->GetController());PC&&PC->IsLocalController())PC->AddImpactKick(Force*.45f);
        }
        FXAirTime=0;FXFallSpeed=0;
    }
    const float Forward=FVector::DotProduct(V,GetActorForwardVector()),Side=FMath::Abs(FVector::DotProduct(V,GetActorRightVector()));
    const bool Skidding=GroundedWheels&&Health>0&& (WheelSlip>.10f||(Side>220||(FMath::Abs(Forward)>650&&ThrottleInput*Forward<-100)));
    // SurfaceAudio owns rolling and skidding loops with smooth material transitions.
    if(Now<NextGroundFX)return;NextGroundFX=Now+.085f;
    if(!GroundedWheels||(V.SizeSquared2D()<FMath::Square(80.f)&&WheelSlip<.1f)||Health<=0){for(bool& B:bHaveTyreFX)B=false;return;}
    auto* FX=ACRPolishFX::Get(GetWorld());if(!FX)return;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(TyreFX),false,this);Q.bReturnPhysicalMaterial=true;if(Driver)Q.AddIgnoredActor(Driver);
    for(int32 i=0;i<WheelCount();++i)
    {
        if(Kind!=ECRVehicleKind::Hover&&IsMechanicalWheelMissing(i)){bHaveTyreFX[i]=false;continue;}
        const FVector Foot=GetActorTransform().TransformPosition(PhysicsContact(i));FHitResult H;
        if(!GetWorld()->LineTraceSingleByObjectType(H,Foot+FVector(0,0,60),Foot-FVector(0,0,85),FCollisionObjectQueryParams(ECC_WorldStatic),Q)||H.ImpactNormal.Z<.4){bHaveTyreFX[i]=false;continue;}
        const auto Surface=CRSurface::At(H);const bool Water=Surface==CRSurface::Mud||FX->Wet(H.ImpactPoint);
        const bool Dirt=Surface==CRSurface::Dirt||Surface==CRSurface::Grass||Water;
        if(Water)ACRPolishFX::Trail(GetWorld(),H.ImpactPoint+H.ImpactNormal*8,-V*.12,ACRPolishFX::Water,1);
        else if(bOnFoundryGrid&&!Dirt&&Skidding)
        {
            if(i>=2&&(Side>240||WheelSlip>.29f||ThrottleInput*Forward<-140))
                ACRPolishFX::Trail(GetWorld(),H.ImpactPoint+H.ImpactNormal*6,-V*.017,ACRPolishFX::Smoke,.14f);
        }
        else if(Dirt||Skidding)ACRPolishFX::Trail(GetWorld(),H.ImpactPoint+H.ImpactNormal*8,-V*.035,ACRPolishFX::Dust,Skidding?1.4f:.65f);
        const float Pressure=FMath::Clamp(.35f+Side/650.f+(ThrottleInput*Forward<-100?.35f:0.f),.35f,1.f)*(Dirt?.42f:1.f);
        if((Skidding||Dirt||TyreMud>.1f)&&Kind!=ECRVehicleKind::Hover&&bHaveTyreFX[i])FX->Mark(LastTyreFX[i],H.ImpactPoint,H.ImpactNormal,Kind==ECRVehicleKind::Bike?12:22,Pressure+(Dirt?.2f:0.f),Dirt||TyreMud>.1f);
        LastTyreFX[i]=H.ImpactPoint;bHaveTyreFX[i]=Skidding||Dirt||TyreMud>.1f;
    }
}
