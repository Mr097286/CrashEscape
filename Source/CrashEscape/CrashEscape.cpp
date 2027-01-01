#include "Modules/ModuleManager.h"
#include "CRGame.h"
#include "Engine/World.h"
#include "EngineUtils.h"
class FCrashEscapeModule : public FDefaultGameModuleImpl
{
    FDelegateHandle WheelPoseTick;
    void AfterPhysics(UWorld* World,ELevelTick TickType,float Delta)
    {
        if(!World||!World->IsGameWorld()||World->GetNetMode()==NM_DedicatedServer||TickType!=LEVELTICK_All)return;
        for(TActorIterator<ACRVehicle> I(World);I;++I)
            if(I->IsActorTickEnabled()&&I->UsesRigidBody())I->UpdateWheelSuspension(Delta);
    }
public:
    virtual void StartupModule() override {WheelPoseTick=FWorldDelegates::OnWorldPostActorTick.AddRaw(this,&FCrashEscapeModule::AfterPhysics);}
    virtual void ShutdownModule() override {FWorldDelegates::OnWorldPostActorTick.Remove(WheelPoseTick);}
};
IMPLEMENT_PRIMARY_GAME_MODULE(FCrashEscapeModule, CrashEscape, "CrashEscape");
