#include "CRGame.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

FLinearColor ACRVehicle::ShieldTint() const
{
    if (Kind == ECRVehicleKind::MirageCar)
        return FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("B73458")));
    if(Kind==ECRVehicleKind::BlackOrangeMuscle||Kind==ECRVehicleKind::BlackOrangeMuscle43)
        return FLinearColor::FromSRGBColor(FColor::FromHex(Kind==ECRVehicleKind::BlackOrangeMuscle43?TEXT("A760F3"):TEXT("F48740")));
    static const TCHAR* Colors[]={TEXT("FF9A45"),TEXT("FF4558"),TEXT("AAEB56"),TEXT("537EFF"),TEXT("6FE2B2"),TEXT("35C9CF"),TEXT("95CFFF"),TEXT("FFD05A"),TEXT("DFA06A"),TEXT("CAB8FF"),TEXT("FF806E"),TEXT("9669F4"),TEXT("CA456B"),TEXT("E27CDF"),TEXT("EF633E"),TEXT("77DDDF"),TEXT("F4BD43"),TEXT("54B76F"),TEXT("81D8B7"),TEXT("439A65"),TEXT("A778DA"),TEXT("AE87DF"),TEXT("DDAB49"),TEXT("A252CD"),TEXT("D5484F"),TEXT("3358D6")};
    static_assert(UE_ARRAY_COUNT(Colors)==int(ECRVehicleKind::Baklan)+1);
    return FLinearColor::FromSRGBColor(FColor::FromHex(Colors[FMath::Clamp(int(Kind),0,int(UE_ARRAY_COUNT(Colors))-1)]));
}
FBox ACRVehicle::VisibleVehicleBounds() const
{
    FBox Bounds(ForceInit);TInlineComponentArray<UStaticMeshComponent*> Meshes(this);
    for(auto* M:Meshes)
        if(M!=ShieldBubble&&M->IsVisible()&&!M->bHiddenInGame&&M->GetStaticMesh()&&M->IsAttachedTo(VisualRoot))
            Bounds+=M->CalcBounds(M->GetComponentTransform().GetRelativeTransform(VisualRoot->GetComponentTransform())).GetBox();
    if(!Bounds.IsValid)Bounds=FBox(FVector(-210,-110,-75),FVector(210,110,170));
    return Bounds;
}
void ACRVehicle::UpdateShieldVisual(float Now,float Left)
{
    if(!ShieldBubble)return;
    if(!ShieldBubble->GetStaticMesh()||ShieldBubble->GetStaticMesh()->GetFName()!=TEXT("SM_ShieldHex"))
    {
        if(auto* M=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Prototype/Abilities/SM_ShieldHex.SM_ShieldHex")))ShieldBubble->SetStaticMesh(M);
        bShieldMaterialsReady=false;
    }
    if(!bShieldMaterialsReady)
    {
        for(int I=0;I<2;++I)
        {
            auto* Base=LoadObject<UMaterialInterface>(nullptr,I?TEXT("/Game/Prototype/Abilities/M_FleetShieldFace.M_FleetShieldFace"):TEXT("/Game/Prototype/Abilities/M_FleetShieldLine.M_FleetShieldLine"));
            if(!Base)return;
            ShieldBubble->SetMaterial(I,UMaterialInstanceDynamic::Create(Base,this));
        }
        bShieldMaterialsReady=true;ShieldFitKind=255;
    }
    if(ShieldFitKind!=uint8(Kind)||Now>=NextShieldFit)
    {
        const FBox Bounds=VisibleVehicleBounds();const FVector E=Bounds.GetExtent()+FVector(24,24,26);
        ShieldBubble->SetRelativeLocation(Bounds.GetCenter());
        // Independent axes keep narrow bikes and broad hovercraft from sharing a truck-sized bubble.
        const FVector MeshExtent=ShieldBubble->GetStaticMesh()->GetBounds().BoxExtent.ComponentMax(FVector(.01));
        ShieldBubble->SetRelativeScale3D(E*FVector(1.32,1.44,1.38)/MeshExtent);
        ShieldFitKind=uint8(Kind);NextShieldFit=Now+.5f;
    }
    const float Fade=FMath::Clamp(Left/.55f,0.f,1.f)*FMath::Clamp((GetWorld()->GetTimeSeconds()-ShieldVisualStarted)/.18f,0.f,1.f);
    for(int I=0;I<2;++I)if(auto* M=Cast<UMaterialInstanceDynamic>(ShieldBubble->GetMaterial(I)))
    {
        M->SetVectorParameterValue(TEXT("Color"),ShieldTint());
        M->SetScalarParameterValue(TEXT("Fade"),Fade);
        M->SetScalarParameterValue(TEXT("HitStrength"),FMath::Clamp((ShieldFlashUntil-GetWorld()->GetTimeSeconds())/.55f,0.f,1.f));
        M->SetScalarParameterValue(TEXT("HitAge"),FMath::Max(0.f,GetWorld()->GetTimeSeconds()-(ShieldFlashUntil-.55f)));
        M->SetVectorParameterValue(TEXT("HitPoint"),FLinearColor(ShieldBubble->GetComponentTransform().TransformPosition(ShieldFlashPoint)));
    }
}
