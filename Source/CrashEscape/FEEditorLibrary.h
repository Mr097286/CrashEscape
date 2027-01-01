#pragma once
#include "Kismet/BlueprintFunctionLibrary.h"
#include "FEEditorLibrary.generated.h"

UCLASS()
class CRASHESCAPE_API UFEEditorLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable, Category="Prototype")
    static bool PrepareNavigation(UObject* WorldContext);
    UFUNCTION(BlueprintCallable, Category="Prototype")
    static bool TransferLocomotion(class UAnimSequence* Source, class USkeletalMesh* SourceMesh, class UAnimSequence* Target, class USkeletalMesh* TargetMesh);
    UFUNCTION(BlueprintCallable,Category="Prototype")
    static bool BuildCharacterLocomotion(class UAnimSequence* Walk,class UAnimSequence* Run,class UAnimSequence* Sprint);
    UFUNCTION(BlueprintCallable,Category="Prototype")
    static bool BuildLocomotionForCharacter(class UAnimSequence* Walk,class UAnimSequence* Run,class UAnimSequence* Sprint,class USkeletalMesh* Mesh,const FString& Folder);
    UFUNCTION(BlueprintCallable,Category="Prototype")
    static bool BuildMirageLocomotion(class UAnimSequence* Idle,class UAnimSequence* Walk,class UAnimSequence* Run,class USkeletalMesh* Mesh);
};

