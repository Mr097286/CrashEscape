#include "CRGame.h"
#include "CRTomato.h"
#include "CRTrio.h"
#include "CRMagnetSalvage.h"
#include "CREMPWave.h"
#include "CRMirageDecoys.h"
#include "CRPickups.h"
#include "CRPassBomb.h"
#include "CRRamAbility.h"
#include "Misc/ScopeExit.h"
#include "CRMysteryPickup.h"
#include "CRPhaseEcho.h"
#include "CRChaosAbilities.h"
#include "CRCombatAbilities.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

const TCHAR* ACRDriver::AbilitySlotKey(uint8 Slot)
{
    static const TCHAR* const Keys[]={TEXT("ЛКМ"),TEXT("ПКМ"),TEXT("СКМ / Q")};
    static_assert(UE_ARRAY_COUNT(Keys)==AbilitySlotCount);
    return Slot<AbilitySlotCount?Keys[Slot]:TEXT("");
}

ECRPickupKind ACRDriver::AbilityInSlot(uint8 Slot) const
{return Slot==0?HeldAbility:Slot==1?SecondaryAbility:Slot==2?TertiaryAbility:ECRPickupKind::None;}
float ACRDriver::SlotReadyAt(uint8 Slot) const
{return FMath::Max(SharedAbilityReady,Slot==0?AbilityReady:Slot==1?SecondaryAbilityReady:Slot==2?TertiaryAbilityReady:FLT_MAX);}
int32 ACRDriver::FreeAbilitySlot() const
{
    for(uint8 Slot=0;Slot<AbilitySlotCount;++Slot)
        if(AbilityInSlot(Slot)==ECRPickupKind::None)return Slot;
    return INDEX_NONE;
}
bool ACRDriver::StoreAbility(ECRPickupKind Kind)
{
    if(!HasAuthority()||bDead||uint8(Kind)<1||uint8(Kind)>uint8(ECRPickupKind::Tomato))return false;
    const int32 Slot=FreeAbilitySlot();if(Slot==INDEX_NONE)return false;
    (Slot==0?HeldAbility:Slot==1?SecondaryAbility:TertiaryAbility)=Kind;ForceNetUpdate();return true;
}
void ACRDriver::UseAbility_Implementation(FVector Target){ActivateAbilitySlot(0,Target);}
void ACRDriver::UseAbilitySlot_Implementation(uint8 Slot,FVector Target){ActivateAbilitySlot(Slot,Target);}
void ACRDriver::ActivateAbilitySlot(uint8 Slot,const FVector& Target)
{
    const auto* State=GetWorld()->GetGameState<ACRGameState>();
    if(!HasAuthority()||Slot>=AbilitySlotCount||bDead||!Vehicle||Vehicle->Health<=0||!State||State->bLobby||State->bOver||State->bWaitingForHost||State->IsStarting()||Target.ContainsNaN())return;
    ECRPickupKind& Charge=Slot==0?HeldAbility:Slot==1?SecondaryAbility:TertiaryAbility;
    float& Ready=Slot==0?AbilityReady:Slot==1?SecondaryAbilityReady:TertiaryAbilityReady;
    if(Time()<FMath::Max(Ready,SharedAbilityReady)||Charge==ECRPickupKind::None||Vehicle->IsPhasing()||Vehicle->IsTeleporting())return;
    const auto BeforeCharge=Charge;const float BeforeReady=Ready;
    ON_SCOPE_EXIT {if(Charge!=BeforeCharge||Ready>BeforeReady){SharedAbilityReady=Time()+.25f;ForceNetUpdate();}};
    if(Charge==ECRPickupKind::Tomato)
    {
        const bool Thrown=ACRTomato::Throw(*this,Target);
        if(Thrown){Charge=ECRPickupKind::None;Ready=Time()+.45f;}
        PickupNotice=Thrown?TEXT("Помидор в полёте"):TEXT("Наведи на соперника в пределах 45 м");
        PickupNoticeUntil=Time()+1.3f;
        ForceNetUpdate();
        return;
    }
    if(Charge==ECRPickupKind::MirageDecoys)
    {
        if(CRMirageDecoys::Activate(Vehicle))
        {
            Charge=ECRPickupKind::None;
            Ready=Time()+.4f;
            PickupNotice=TEXT("Мираж · Три двойника");
        }
        else PickupNotice=TEXT("Мираж пока недоступен");
        PickupNoticeUntil=Time()+2;
        ForceNetUpdate();
        return;
    }
    if(Charge==ECRPickupKind::Ram)
    {
        if(ACRRamAbility::Activate(this)){Charge=ECRPickupKind::None;Ready=Time()+.25f;PickupNotice=TEXT("Багровый носорог · 3 секунды · Один удар спереди");PickupNoticeUntil=Time()+3;ForceNetUpdate();}
        else{PickupNotice=TEXT("Таран уже активен или машина недоступна");PickupNoticeUntil=Time()+2;ForceNetUpdate();}
        return;
    }
    if(Charge==ECRPickupKind::EMP)
    {
        if(ACREMPWave::Activate(this)){Charge=ECRPickupKind::None;Ready=Time()+.4f;ForceNetUpdate();}
        return;
    }
    if(Charge==ECRPickupKind::PassBomb)
    {
        // Validate before the random draw; blocked presses must never reroll a bomb.
        if(ACRPassBomb::ForCar(Vehicle)||Time()<Vehicle->ShieldUntil)
        {PickupNotice=TEXT("Дождись окончания щита или передай горящую бомбу");PickupNoticeUntil=Time()+2;ForceNetUpdate();return;}
        const ECRPickupKind Reward=CRMysteryPickup::Result(FMath::RandHelper(CRMysteryPickup::Tickets));
        if(Reward==ECRPickupKind::PassBomb)
        {
            auto* Bomb=GetWorld()->SpawnActor<ACRPassBomb>();if(!Bomb)return;
            if(!Bomb->AttachToCar(Vehicle)){Bomb->Destroy();return;}
            Charge=ECRPickupKind::None;
        }
        else if(Reward==ECRPickupKind::Repair)
        {
            Charge=ECRPickupKind::None;
            if(!State->bOvertime){Vehicle->RepairAtGarage();Vehicle->RepairPickupCue();PickupNotice=TEXT("Открыт ремонт · Машина отремонтирована");}
            else PickupNotice=TEXT("Открыт ремонт · В финальной зоне ремонт недоступен");
            PickupNoticeUntil=Time()+3;
        }
        else
        {
            Charge=Reward;
            PickupNotice=FString::Printf(TEXT("Открыто: %s · %s — применить"),*CRPickups::Name(Reward),AbilitySlotKey(Slot));
            PickupNoticeUntil=Time()+3;
        }
        Ready=Time()+.22f;ForceNetUpdate();return;
    }
    if(Charge==ECRPickupKind::Repair)
    {
        if(State->bOvertime){PickupNotice=TEXT("В финальной зоне ремонт недоступен");PickupNoticeUntil=Time()+2;ForceNetUpdate();return;}
        const bool Needed=Vehicle->Health<Vehicle->MaxHealth()||Vehicle->DetachedMechanical||Vehicle->DetachedModules||Vehicle->PanelWear.ContainsByPredicate([](uint8 Wear){return Wear>0;});
        if(!Needed){PickupNotice=TEXT("Машина цела · Ремонт сохранён");PickupNoticeUntil=Time()+2;ForceNetUpdate();return;}
        Vehicle->RepairAtGarage();Vehicle->RepairPickupCue();Charge=ECRPickupKind::None;Ready=Time()+.12f;
        PickupNotice=TEXT("Машина полностью отремонтирована");PickupNoticeUntil=Time()+2;ForceNetUpdate();return;
    }
    if(Charge==ECRPickupKind::PhaseEcho&&ACRPassBomb::ForCar(Vehicle))
    {PickupNotice=TEXT("Сначала передай бомбу столкновением");PickupNoticeUntil=Time()+2;ForceNetUpdate();return;}
    if(Charge==ECRPickupKind::PhaseEcho)
    {
        if(Vehicle->PhaseEcho->Activate()){Charge=ECRPickupKind::None;Ready=Time()+UCRPhaseEcho::Duration;PickupNotice=TEXT("Фазовое эхо · 2,5 секунды · Стены остаются преградой");PickupNoticeUntil=Time()+2;}
        else{PickupNotice=TEXT("Для фазы нужно свободное место вокруг машины");PickupNoticeUntil=Time()+2;}
        ForceNetUpdate();return;
    }
    if(CRChaos::IsAbility(Charge))
    {
        if(CRChaos::Activate(this,Target,Charge)){Charge=ECRPickupKind::None;Ready=Time()+.12f;}
        else{PickupNotice=Charge==ECRPickupKind::MonkeyAttack?TEXT("Наведи прицел на машину в пределах 30 м без стены между вами"):(!Vehicle->GroundedWheels?TEXT("Дождись приземления"):TEXT("Позади нет места: отъедь от препятствия или края"));PickupNoticeUntil=Time()+2;}
        ForceNetUpdate();return;
    }
    if(CRCombat::IsAbility(Charge))
    {
        if(CRCombat::Activate(this,Charge)){Charge=ECRPickupKind::None;Ready=Time()+.12f;ForceNetUpdate();}
        else{PickupNotice=TEXT("Ловушка: нужно свободное ровное место позади машины");PickupNoticeUntil=Time()+2;ForceNetUpdate();}
        return;
    }
    if(Charge==ECRPickupKind::Banana){if(ACRBananaLure::Throw(this,Target)){Charge=ECRPickupKind::None;Ready=Time()+.12f;ForceNetUpdate();}return;}
    const auto Kind=Charge==ECRPickupKind::Shield?ECRVehicleKind::Shield:Charge==ECRPickupKind::Rocket?ECRVehicleKind::Rocket:Charge==ECRPickupKind::Mine?ECRVehicleKind::Trap:Charge==ECRPickupKind::Jump?ECRVehicleKind::Jumper:Charge==ECRPickupKind::Magnet?ECRVehicleKind::Magnet:ECRVehicleKind::Nitro;
    if(Kind==ECRVehicleKind::Nitro || Kind==ECRVehicleKind::Bike || Kind==ECRVehicleKind::Hover) { BoostUntil=Time()+2; Ready=Time()+8; }
    else if(Kind==ECRVehicleKind::Shield) { Vehicle->ShieldUntil=Time()+5;Vehicle->OilUntil=0;CRChaos::ShakeMonkeys(Vehicle); Vehicle->ForceNetUpdate(); Ready=Time()+12; }
    else if(Kind==ECRVehicleKind::Magnet)
    {
        ACRVehicle* Closest=nullptr;float Best=1400;
        const FVector Origin=GetActorLocation();const FVector Aim=(Target-Origin).GetSafeNormal2D();
        for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)
        {
            auto* Car=*It;const FVector Offset=Car->GetActorLocation()-Origin;const float Distance=Offset.Size2D();
            if(Car==Vehicle||Car->Health<=0||CRTrio::Allied(this,Car->Driver)||Distance<520||Distance>=Best||FMath::Abs(Offset.Z)>400||FVector::DotProduct(Offset.GetSafeNormal2D(),Aim)<.6f)continue;
            FHitResult Hit;FCollisionQueryParams Params(SCENE_QUERY_STAT(MagnetSight),false,this);Params.AddIgnoredActor(Vehicle);Params.AddIgnoredActor(Car);if(Car->Driver)Params.AddIgnoredActor(Car->Driver);
            if(GetWorld()->LineTraceSingleByChannel(Hit,Origin,Car->GetActorLocation(),ECC_Visibility,Params))continue;
            Closest=Car;Best=Distance;
        }
        if(!CRMagnetSalvage::Activate(*Vehicle,Closest==nullptr))
        {
            if(!Closest)return;
            Closest->PullToward(Origin);
            Vehicle->MagnetFeedback(Closest);
        }
    }
    else if(Kind==ECRVehicleKind::Jumper) { if(Vehicle->UsesRigidBody()){if(!Vehicle->GroundedWheels)return;Vehicle->Collision->AddImpulse(FVector(0,0,850)*Vehicle->Collision->GetMass());}else{if(GetCharacterMovement()->IsFalling())return;LaunchCharacter(FVector(0,0,1000),false,true);} Ready=Time()+5; }
    else if(Kind==ECRVehicleKind::Trap)
    {
        if(!GetWorld()->SpawnActor<ACRMine>(GetActorLocation()-GetActorForwardVector()*280-FVector(0,0,75),FRotator::ZeroRotator))return; Ready=Time()+9;
    }
    else
    {
        const bool Roof=Vehicle->Kind==ECRVehicleKind::Rocket;const FVector E=Vehicle->Collision->GetScaledBoxExtent();TArray<ACRRocket*> Volley;
        for(int32 Shot=0;Shot<2;++Shot)
        {
            const float Side=Shot?1.f:-1.f;
            FVector Origin=GetActorLocation()+GetActorRightVector()*(Side*48)+FVector(0,0,85);
            if(Roof)
            {
                // The imported van's two launch rails are part of IF_Body.
                // Their nose tips are at X=108, Y=+/-40, Z=223 cm in mesh space.
                // Start just beyond those tips, using the rendered body transform
                // so pitch, roll and suspension motion move the launch with the roof.
                auto* Hull=Vehicle->HasMechanicalModel()?Vehicle->MechanicalParts[0].Get():nullptr;
                if(Hull&&Hull->GetStaticMesh()&&Hull->GetStaticMesh()->GetPathName().Contains(TEXT("/OriginalMotion/RocketVan/")))
                    Origin=Hull->GetComponentTransform().TransformPosition(FVector(130,Side*40,223));
                else
                    Origin=Vehicle->VisualRoot->GetComponentTransform().TransformPosition(FVector(-45,Side*48,183));
            }
            FVector Aim=Target-Origin;if(!Aim.Normalize())Aim=GetActorForwardVector();const FVector LocalAim=Vehicle->GetActorQuat().UnrotateVector(Aim);
            float Exit=FMath::Min(FMath::Abs(LocalAim.X)>.01f?E.X/FMath::Abs(LocalAim.X):10000.f,FMath::Abs(LocalAim.Y)>.01f?(E.Y+48)/FMath::Abs(LocalAim.Y):10000.f);
            // The suspension box is narrower than the imported shell. A rocket
            // spawned inside that shell can push the car through Chaos even
            // though ProjectileMovement ignores its owner while sweeping.
            if(!Roof&&Vehicle->HasMechanicalModel()&&Vehicle->MechanicalParts[0]->GetStaticMesh())
            {
                auto* HullMesh=Vehicle->MechanicalParts[0].Get();const FTransform T=HullMesh->GetComponentTransform();
                const FVector O=T.InverseTransformPosition(Origin),V=T.InverseTransformVector(Aim);
                const FBox B=HullMesh->GetStaticMesh()->GetBoundingBox().ExpandBy(35.f);
                double Near=-DBL_MAX,Far=DBL_MAX;bool Crosses=true;
                for(int Axis=0;Axis<3;++Axis)
                {
                    if(FMath::Abs(V[Axis])<1.e-6){if(O[Axis]<B.Min[Axis]||O[Axis]>B.Max[Axis])Crosses=false;continue;}
                    const double A=(B.Min[Axis]-O[Axis])/V[Axis],Z=(B.Max[Axis]-O[Axis])/V[Axis];
                    Near=FMath::Max(Near,FMath::Min(A,Z));Far=FMath::Min(Far,FMath::Max(A,Z));
                }
                if(Crosses&&Far>=FMath::Max(0.,Near))Exit=FMath::Max(Exit,float(Far));
            }
            FVector Muzzle=Roof?Origin:Origin+Aim*(Exit+65);
            FCollisionQueryParams Q(SCENE_QUERY_STAT(RocketMuzzle),false,this);Q.AddIgnoredActor(Vehicle);FHitResult H;
            if(GetWorld()->LineTraceSingleByChannel(H,Origin,Muzzle,ECC_Visibility,Q))Muzzle=H.ImpactPoint-Aim*25;
            FActorSpawnParameters Spawn;Spawn.Instigator=this;Spawn.Owner=this;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            if(auto* Rocket=GetWorld()->SpawnActor<ACRRocket>(Muzzle,Aim.Rotation(),Spawn)){Rocket->Movement->Velocity=Aim*4200+GetVelocity();Volley.Add(Rocket);}
        }
        for(auto* A:Volley)for(auto* B:Volley)if(A!=B)A->Collision->IgnoreActorWhenMoving(B,true);
        if(Volley.IsEmpty())return;
        Ready=Time()+6;
    }
    Charge=ECRPickupKind::None;Ready=Time()+.12f;ForceNetUpdate();
}
