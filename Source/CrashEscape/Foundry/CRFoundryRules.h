#pragma once
#include "CoreMinimal.h"

namespace CRFoundryRules
{
    constexpr int32 Human=7;
    constexpr int32 Count=15;
    constexpr double Gates[]={.18,.48,.70,.94};
    constexpr int32 Laps(bool River,bool Port){return Port?Count-1:(River?8:6);}
    constexpr double Supplies[]={.10,.245,.39,.535,.65,.849};
    constexpr int32 Rows=6;
    inline double SupplyAt(int32 Row,bool River,bool Port)
    {
        constexpr double RR[]={.074,.167,.34,.448,.625,.847};
        constexpr double PP[]={.071,.232,.321,.45,.674,.818};
        return Port?PP[Row]:River?RR[Row]:Supplies[Row];
    }
    // The second Rift portal belongs on the straight after the bend. Its
    // old landing pointed directly into the outside guardrail at speed.
    inline double BlinkAt(int32 Row,bool River,bool Port){return Row?(Port?.545:River?.465:.626):(Port?.125:River?.108:.134);}
    constexpr int32 ShieldID=0,BoostID=1,RocketID=2,OilID=3,RepairID=4,HookID=5,BlinkID=6;
    constexpr int32 Skills=5;
    // Two guaranteed service globes per lap. Other globes keep their random rewards.
    constexpr bool Service(int Row,int Lane){return (Row==2&&Lane==0)||(Row==5&&Lane==2);}
    constexpr bool CableStation(int Row,int Lane){return (Row==1&&Lane==2)||(Row==4&&Lane==0);}
    constexpr int Globe(int Row,int Lane){return Service(Row,Lane)?4:CableStation(Row,Lane)?5:Lane;}
    struct FInventory
    {
        int32 Items[2]={ShieldID,BoostID};
        int32 Previous=INDEX_NONE;
        bool HookCharge=false;
        bool Has(int32 Skill)const{return Skill==HookID?HookCharge:Skill>=0&&(Items[0]==Skill||Items[1]==Skill);}
        bool CanCollect(int Row,int Lane)const
        {
            if(CableStation(Row,Lane))return !HookCharge;
            return (Items[0]<0||Items[1]<0)&&(!Service(Row,Lane)||!Has(RepairID));
        }
        bool Take(int32 Skill)
        {
            if(Skill==HookID){const bool HeldHook=HookCharge;HookCharge=false;return HeldHook;}
            for(int32& Held:Items)if(Held==Skill&&Skill>=0){Held=INDEX_NONE;return true;}
            return false;
        }
        int32 Collect(FRandomStream& Random,bool ServiceStop=false)
        {
            int32* Empty=Items[0]<0?Items:Items[1]<0?Items+1:nullptr;
            if(!Empty)return INDEX_NONE;
            if(ServiceStop){
                if(Has(RepairID))return INDEX_NONE;
                *Empty=Previous=RepairID;return RepairID;
            }
            int32 Options[Skills],Num=0;
            for(int32 K=0;K<RepairID;++K)if(!Has(K)&&K!=Previous)Options[Num++]=K;
            *Empty=Previous=Options[Random.RandRange(0,Num-1)];
            return Previous;
        }
    };
    // Each physical globe has its own cooldown across the whole field.
    struct FPickupGrid
    {
        float ReadyAt[Rows][3]={};
        static constexpr float Respawn=1.35f;
        bool Open(int Row,int Lane,float Clock)const
        {
            return Row>=0&&Row<Rows&&Lane>=0&&Lane<3&&Clock>=ReadyAt[Row][Lane];
        }
        int ClaimOnce(int Lap,int Row,int Lane,float Clock,FInventory& Bag,FRandomStream& Random,int32& LastOrb)
        {
            const int32 Serial=Lap*Rows+Row;
            if(Serial<=LastOrb)return INDEX_NONE;
            const int K=Claim(Row,Lane,Clock,Bag,Random);
            if(K!=INDEX_NONE)LastOrb=Serial;
            return K;
        }
        int Claim(int Row,int Lane,float Clock,FInventory& Bag,FRandomStream& Random)
        {
            if(!Open(Row,Lane,Clock))return INDEX_NONE;
            if(CableStation(Row,Lane)){
                if(Bag.HookCharge)return INDEX_NONE;
                Bag.HookCharge=true;ReadyAt[Row][Lane]=Clock+Respawn;return HookID;
            }
            const int Skill=Bag.Collect(Random,Service(Row,Lane));
            if(Skill!=INDEX_NONE)ReadyAt[Row][Lane]=Clock+Respawn;
            return Skill;
        }
    };
    struct FTrap
    {
        double Position;
        const TCHAR* Name;
        int32 Direction;
        float Period,Damage,Retention;
        int32 Mechanism;
    };
    constexpr FTrap Traps[]={
        {.28,TEXT("Шахтный пресс"),1,5.7f,37.f,.36f,0},
        {.56,TEXT("Паровые клапаны"),-1,4.7f,14.f,.74f,1},
        {.76,TEXT("Подвижный отбойник"),1,5.3f,24.f,.54f,2},
        {.36,TEXT("Боковой толкатель"),-1,6.1f,21.f,.55f,2},
        {.928,TEXT("Сброс давления"),1,4.1f,12.f,.77f,1}
    };
    constexpr FTrap RiverTraps[]={
        {.14,TEXT("Затвор плотины"),1,6.2f,32.f,.38f,0},
        {.395,TEXT("Сброс давления"),-1,4.35f,14.f,.72f,1},
        {.58,TEXT("Поршень шлюза"),1,5.4f,23.f,.50f,2},
        {.754,TEXT("Боковой толкатель"),-1,5.1f,23.f,.55f,2},
        {.91,TEXT("Гейзеры"),1,4.2f,12.f,.78f,1}
    };
    // The full-width machinery must sit beyond the ice lane and its runout.
    constexpr FTrap PortPress={.339,TEXT("Портовый пресс"),1,5.7f,37.f,.36f,0};
    constexpr FTrap PortArm={.392,TEXT("Боковой толкатель"),-1,6.1f,21.f,.55f,2};
    constexpr FTrap PortSteam={.87,TEXT("Сброс давления"),1,4.1f,12.f,.77f,1};
    constexpr int32 TrapCount=UE_ARRAY_COUNT(Traps);
    static_assert(UE_ARRAY_COUNT(RiverTraps)==TrapCount);
    inline const FTrap& Hazard(int32 I,bool River,bool Port=false){return Port&&I==0?PortPress:Port&&I==3?PortArm:Port&&I==4?PortSteam:River?RiverTraps[I]:Traps[I];}
    constexpr const TCHAR* Abilities[]={TEXT("Щит"),TEXT("Ускорение"),TEXT("Ракета"),TEXT("Масло"),TEXT("Ремонт"),TEXT("Крюк"),TEXT("Встречный курс")};

    inline double Wrap(double D,double L){return D-L*FMath::FloorToDouble(D/L);}
    inline double Shortest(double D,double L){return Wrap(D+.5*L,L)-.5*L;}
    inline bool Crossed(double A,double B,double Mark){return A<Mark&&B>=Mark;}
    inline bool CrossOnce(double A,double B,double Mark,int32 Serial,int32& Last)
    {
        if(Last>=Serial||!Crossed(A,B,Mark))return false;
        Last=Serial;
        return true;
    }
    inline double GridDistance(int32 Slot){return -600.-700.*(Slot/3);}
    inline float Opening(int32 Index,float Clock,bool River=false)
    {
        if(Index<0||Index>=TrapCount)return 0;
        const float Phase=FMath::Frac(FMath::Max(0.f,Clock)/Hazard(Index,River).Period);
        if(Phase<.34f)return 0;
        if(Phase<.47f)return (Phase-.34f)/.13f;
        return Phase<.86f?1.f:(1.f-Phase)/.14f;
    }
    inline bool Blocks(int32 Index,float Amount,double Right,bool River=false)
    {
        if(Index<0||Index>=TrapCount)return false;
        const auto& T=Hazard(Index,River);
        const bool Side=T.Mechanism==2;
        const double Limit=Side?216.-1120.*(1.-Amount):216.;
        return Amount>(Side?.06f:.52f)&&Right*T.Direction<Limit;
    }
    inline double GridOffset(int32 Slot)
    {
        if(Slot==Human)return 0.;
        return Slot%3==1?((Slot/3)%2?349.:-349.):(Slot%3-1)*694.;
    }
    inline int32 Points(int32 Position)
    {
        constexpr int32 Bonus[]={200,150,100,75,50,25};
        return Position<1||Position>Count?0:100+(Position<=6?Bonus[Position-1]:0);
    }
}