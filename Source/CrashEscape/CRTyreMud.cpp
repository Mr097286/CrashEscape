#include "CRGame.h"
#include "CRMovingFleetData.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

void ACRVehicle::UpdateTyreMud()
{
    if(GetNetMode()==NM_DedicatedServer||(!TyreMudMaterial&&TyreMud<.01f))return;
    if(!TyreMudMaterial)
    {
        // An optional missing overlay must not flush the streaming loader on
        // every dirty wheel of every car on every frame.
        static bool Checked=false;static TWeakObjectPtr<UMaterialInterface> Cached;
        if(!Checked){Checked=true;Cached=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Abilities/M_TyreMud.M_TyreMud"));}
        auto* Base=Cached.Get();
        if(!Base)return;TyreMudMaterial=UMaterialInstanceDynamic::Create(Base,this);
    }
    TyreMudMaterial->SetScalarParameterValue(TEXT("Mud"),TyreMud);
    UMaterialInterface* Visible=TyreMud>.01f&&!IsPhasing()?TyreMudMaterial.Get():nullptr;
    if(HasMechanicalModel())
    {
        const auto* Model=CRMovingFleet::Find(Kind);
        for(int I=0;I<Model->Count;++I)if(Model->Parts[I].Type==2&&MechanicalParts.IsValidIndex(I))MechanicalParts[I]->SetOverlayMaterial(Visible);
    }
    else if(HasJumpKartModel()){for(int I=2;I<6&&I<JumpKartParts.Num();++I)JumpKartParts[I]->SetOverlayMaterial(Visible);}
    else for(int I=8;I<12&&I<Parts.Num();++I)Parts[I]->SetOverlayMaterial(Visible);
}
