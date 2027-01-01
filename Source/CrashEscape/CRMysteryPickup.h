#pragma once
#include "CRGame.h"
namespace CRMysteryPickup
{
// One authoritative draw on activation, never on pickup. Production uses all 17
// ordinary rewards: 70% bomb, 30% shared by the ordinary kinds. Optional filters serve QA/legacy callers.
inline constexpr int32 Tickets=1500;
inline constexpr int32 BombTickets=1050;
inline ECRPickupKind Result(int32 Ticket,bool HasMonkeys=true,bool CanRepair=true)
{
    Ticket=FMath::Clamp(Ticket,0,Tickets-1);
    if(Ticket<BombTickets)return ECRPickupKind::PassBomb;
    ECRPickupKind Rewards[17];int32 Count=0;
    for(int32 I=1;I<=int32(ECRPickupKind::PhaseEcho);++I)
    {
        const auto K=ECRPickupKind(I);
        if(K==ECRPickupKind::Banana&&!HasMonkeys)continue;
        if(K==ECRPickupKind::Repair&&!CanRepair)continue;
        Rewards[Count++]=K;
    }
    Rewards[Count++]=ECRPickupKind::EMP;
    Rewards[Count++]=ECRPickupKind::Ram;
    return Rewards[(Ticket-BombTickets)*Count/(Tickets-BombTickets)];
}
}
