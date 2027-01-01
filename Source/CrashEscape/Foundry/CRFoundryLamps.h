#pragma once

class ACRVehicle;
class UStaticMeshComponent;
class USceneCaptureComponent2D;

namespace CRFoundryLamps
{
    // One instance per car or turntable, never shared across editor worlds.
    void ResetPreview(UStaticMeshComponent& Stand);
    bool Preview(UStaticMeshComponent& Stand,UStaticMeshComponent& Body,USceneCaptureComponent2D& Capture,float Delta);
    void Race(ACRVehicle& Vehicle);
}
