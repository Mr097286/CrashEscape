#pragma once
#include "CoreMinimal.h"
#include "../CRGame.h"
#include "GameFramework/HUD.h"
#include "CRFoundryGameMode.generated.h"

class ACRFoundryRace;
class ACameraActor;
class ACRFoundryCourse;

UCLASS()
class CRASHESCAPE_API ACRFoundryGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ACRFoundryGameMode();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    UPROPERTY() TObjectPtr<ACRFoundryRace> Race;
private:
    void Launch();
    void UpdateDraft(float DeltaSeconds);
    bool bPaid=false;
    float NextLog=0;
    int32 Model=23;
};

UCLASS()
class CRASHESCAPE_API ACRFoundryCourse : public AActor
{
    GENERATED_BODY()
public:
    ACRFoundryCourse();
    void Generate();
    virtual void BeginPlay() override;
private:
    bool bGenerated=false;
};

UCLASS()
class CRASHESCAPE_API ACRFoundryController : public ACRController
{
    GENERATED_BODY()
public:
    ACRFoundryController();
    virtual void BeginPlay() override;
    virtual void PlayerTick(float DeltaSeconds) override;
    virtual void SetupInputComponent() override;
    virtual void UpdateCameraManager(float DeltaSeconds) override;
    void Finish();
    ACRFoundryRace* GetRace() const;
    bool bRacePaused=false,bResults=false;
    void MenuAction(int32 Slot);
private:
    void TogglePause();
    void BackToMenu();
    void Again();
    void ReturnCar();
    void Accept();
    void Shield();
    void Turbo();
    void CableStart();
    void CableEnd();
    void Click();
    UPROPERTY() TObjectPtr<ACameraActor> Chase;
    TWeakObjectPtr<ACRVehicle> LastTarget;
    float ChaseSpeed=0,ChaseYaw=0,LookYaw=0,LookPitch=0,LookTime=0,LastCameraBlink=-10.f;
    float KeyTurn=0;
    bool bRearView=false;
#if !UE_BUILD_SHIPPING
    uint8 RearTestStep=0,RearTestLogged=0;
    bool bRearTestShot=false;
#endif
    void SwitchCursor(bool Enabled);
};

UCLASS()
class CRASHESCAPE_API ACRFoundryHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
    int32 ActionAt(float X,float Y) const;
private:
    TArray<FBox2D> Actions;
};