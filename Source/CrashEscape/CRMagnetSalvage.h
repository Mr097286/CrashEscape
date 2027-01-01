#pragma once

class ACRVehicle;
class AActor;

namespace CRMagnetSalvage
{
    bool Reusable(const AActor& Piece);
    // When the reticle has a tow target, salvage takes priority only for an
    // actual compatible part already in range. Otherwise scan while driving.
    bool Activate(ACRVehicle& Target,bool AllowSearch=true);
}
