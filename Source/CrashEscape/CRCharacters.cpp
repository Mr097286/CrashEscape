#include "CRCharacters.h"
#include "CRGame.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace1D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace CRCharacters
{
    const FStyle& Get(int32 Index)
    {
        static const FStyle Styles[]={
            {TEXT("Оригинал"),FLinearColor(.08f,.8f,.72f)},
            {TEXT("Коралл"),FLinearColor(.95f,.16f,.09f)},
            {TEXT("Лимон"),FLinearColor(1.f,.58f,.035f)},
            {TEXT("Кобальт"),FLinearColor(.16f,.32f,1.f)},
            {TEXT("Сирень"),FLinearColor(.6f,.15f,1.f)},
            {TEXT("Лайм"),FLinearColor(.22f,.8f,.1f)},
            {TEXT("Повар"),FLinearColor(.9f,.8f,.6f)},
            {TEXT("Водитель"),FLinearColor(.7f,.3f,.1f)},
            {TEXT("Механик"),FLinearColor(.2f,.6f,.9f)},
            {TEXT("Лётчик"),FLinearColor(.1f,.7f,.5f)},
            {TEXT("Панк"),FLinearColor(.8f,.1f,.6f)},
            {TEXT("Гонщик"),FLinearColor(.9f,.15f,.1f)},
            {TEXT("Турист"),FLinearColor(.7f,.8f,.2f)},
            {TEXT("Сварщик"),FLinearColor(.9f,.5f,.1f)},
            {TEXT("Шторм"),FLinearColor(.38f,.32f,.72f)},
            {TEXT("Спектр"),FLinearColor(.10f,.78f,.79f),true},
            {TEXT("Искра"),FLinearColor(.94f,.12f,.06f),true},
            {TEXT("Нокс"),FLinearColor(.46f,.29f,.74f),true},
            {TEXT("Мираж"),FLinearColor(.22f,.65f,.72f),true},
            {TEXT("Рысь"),FLinearColor(.46f,.13f,.26f)},
            {TEXT("Фара"),FLinearColor(.40f,.47f,.12f)},
            {TEXT("Вега"),FLinearColor(.13f,.28f,.72f)}
        };
        static_assert(UE_ARRAY_COUNT(Styles)==Count);
        return Styles[FMath::Clamp(Index,0,Count-1)];
    }
    FString AssetFolder(int32 Index)
    {
        static const TCHAR* Ids[]={TEXT("Chef"),TEXT("Driver"),TEXT("Mechanic"),TEXT("Pilot"),TEXT("Punk"),TEXT("Racer"),TEXT("Tourist"),TEXT("Welder"),TEXT("Shtorm"),TEXT("Spektr"),TEXT("Iskra"),TEXT("Noks"),TEXT("Mirazh")};
        static_assert(UE_ARRAY_COUNT(Ids)==ModelCount-1);
        return UsesClayRunner(Index)?TEXT("/Game/Characters/ClayRunner"):FString(TEXT("/Game/Characters/Humans/"))+Ids[FMath::Clamp(Index-6,0,int32(UE_ARRAY_COUNT(Ids))-1)];
    }
    FString GameplayAssetFolder(int32 Index)
    {
        return Index==MirageSelection?AssetFolder(Index)+TEXT("/Gait"):AssetFolder(Index);
    }
    FSoftObjectPath SkeletalMeshPath(int32 Index,bool Preview)
    {
        const FString Folder=Preview?AssetFolder(Index):GameplayAssetFolder(Index);
        return FSoftObjectPath(Folder+(UsesClayRunner(Index)?TEXT("/SK_ClayRunner.SK_ClayRunner"):TEXT("/SK_Human.SK_Human")));
    }
    FSoftObjectPath DetailedPreviewPath(int32 Index)
    {
        if(Index==MirageSelection||!Get(Index).bHasDetailedPreview)return {};
        return FSoftObjectPath(AssetFolder(Index)+TEXT("/HighPoly/SM_Menu.SM_Menu"));
    }
    const TCHAR* ModelName(int32 Index) { return Index<6?TEXT("Пилот"):Get(Index).Name; }
    void ApplyModel(USkeletalMeshComponent* Mesh,int32 Index,bool Preview)
    {
        if(!Mesh)return;
        const FString Folder=Preview?AssetFolder(Index):GameplayAssetFolder(Index);
        auto* Asset=Cast<USkeletalMesh>(SkeletalMeshPath(Index,Preview).TryLoad());
        if(!Asset)return;
        if(Mesh->GetSkeletalMeshAsset()!=Asset)
        {
            Mesh->EmptyOverrideMaterials();Mesh->SetSkeletalMesh(Asset);
            if(Preview){if(auto* Anim=LoadObject<UAnimSequence>(nullptr,*(Folder+TEXT("/A_Idle.A_Idle"))))Mesh->PlayAnimation(Anim,true);}
            else if(auto* Anim=LoadObject<UBlendSpace1D>(nullptr,*(Folder+TEXT("/BS_Locomotion.BS_Locomotion"))))Mesh->PlayAnimation(Anim,true);
        }
        if(UsesClayRunner(Index))ApplyStyle(Mesh,Index);
    }
    int32 LoadSelection()
    {
        int32 Index=0;
        GConfig->GetInt(TEXT("CrashEscape.Profile"),TEXT("CharacterStyle"),Index,GGameUserSettingsIni);
#if !UE_BUILD_SHIPPING
        FParse::Value(FCommandLine::Get(),TEXT("CRStyle="),Index);
#endif
        return FMath::Clamp(Index,0,Count-1);
    }
    void SaveSelection(int32 Index,bool Flush)
    {
        GConfig->SetInt(TEXT("CrashEscape.Profile"),TEXT("CharacterStyle"),FMath::Clamp(Index,0,Count-1),GGameUserSettingsIni);
        if(Flush)GConfig->Flush(false,GGameUserSettingsIni);
    }
    void ApplyStyle(USkeletalMeshComponent* Mesh,int32 Index)
    {
        if(!UsesClayRunner(Index)||!Mesh||!Mesh->GetSkeletalMeshAsset())return;
        auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Characters/ClayRunner/M_SelectableRunner.M_SelectableRunner"));
        if(!Material)return;
        auto* Dynamic=Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
        if(!Dynamic||Dynamic->Parent!=Material)Dynamic=UMaterialInstanceDynamic::Create(Material,Mesh);
        Dynamic->SetVectorParameterValue(TEXT("OutfitColor"),Get(Index).Color);
        Dynamic->SetScalarParameterValue(TEXT("StyleAmount"),Index==0?0.f:1.f);
        Mesh->SetMaterial(0,Dynamic);
    }
}

void ACRController::ChooseCharacter(int32 Index)
{
    if(!bMenuMap||Index<0||Index>=CRCharacters::Count)return;
    SelectedCharacter=Index;CRCharacters::SaveSelection(Index,false);
    if(CharacterPreview)CharacterPreview->Select(Index);
}
void ACRController::ServerSelectCharacter_Implementation(uint8 Index)
{
    if(Index>=CRCharacters::Count)return;
    SelectedCharacter=Index;
    if(auto* Driver=Cast<ACRDriver>(GetPawn())){Driver->ColorIndex=Index;Driver->Refresh();Driver->ForceNetUpdate();}
}
void ACRController::OnPossess(APawn* NewPawn)
{
    Super::OnPossess(NewPawn);
    if(IsLocalController())SelectedCharacter=CRCharacters::LoadSelection();
    ServerSelectCharacter(uint8(SelectedCharacter));
}
void ACRController::AcknowledgePossession(APawn* NewPawn)
{
    Super::AcknowledgePossession(NewPawn);
    PublishPlatformName();
    if(IsLocalController())ServerSelectCharacter(uint8(CRCharacters::LoadSelection()));
}

