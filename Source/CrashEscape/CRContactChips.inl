// These shards are cosmetic and live in the local FX actor's renderer.
#include "ProfilingDebugging/CpuProfilerTrace.h"

void ACRPolishFX::EmitContactChips(const FVector& Point,const FVector& Normal,const FVector& Along,float Strength)
{
    auto& RandomStream=ContactRandom;
    const float Crush=FMath::SmoothStep(.2f,1.4f,Strength);
    const int32 Count=FMath::Min(ContactBudget-ContactChips.Num(),FMath::RoundToInt(3+Crush*10));
    const FVector Across=FVector::CrossProduct(FVector::UpVector,Normal).GetSafeNormal(UE_SMALL_NUMBER,FVector::RightVector);
    for(int32 Index=0;Index<Count;++Index)
    {
        FContactChip& Chip=ContactChips.AddDefaulted_GetRef();
        const FVector Side=Across*((Index&1)?-1.:1.);
        const float Speed=.65f+Crush*.65f;
        Chip.Position=Point+Side*8+RandomStream.VRand()*5;
        Chip.Velocity=Along*.36+(Side*RandomStream.FRandRange(100,320)+Normal*RandomStream.FRandRange(-80,110)
            +FVector(0,0,RandomStream.FRandRange(100,260)))*Speed;
        Chip.Size=FVector(RandomStream.FRandRange(4,10),RandomStream.FRandRange(1.5,5),RandomStream.FRandRange(.3,1.1))*(.75f+Crush*.55f);
        Chip.Spin=RandomStream.VRand()*RandomStream.FRandRange(5,13);
        Chip.Rotation=RandomStream.VRand().Rotation().Quaternion();
        Chip.Life=RandomStream.FRandRange(.9f,1.65f);
        Chip.Layer=Index%2;
    }
    if(Count>0)SetActorTickEnabled(true);
}

void ACRPolishFX::TickContactChips(float Delta)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(CR_ContactChips);
    if(ContactChips.IsEmpty()&&ContactRendered[0]==0&&ContactRendered[1]==0)return;
    for(int32 Layer=0;Layer<2;++Layer)
    {
        ContactTransforms[Layer].Reset();
        ContactFade[Layer].Reset();
    }
    const float Dt=FMath::Min(Delta,.05f);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ContactChipBounce),false,this);
    const FCollisionObjectQueryParams StaticObjects(ECC_WorldStatic);
    for(int32 Index=ContactChips.Num()-1;Index>=0;--Index)
    {
        auto& Chip=ContactChips[Index];
        const float Step=Chip.bFresh?0.f:Dt;
        if(!Chip.bFresh)Chip.Age+=Delta;
        Chip.bFresh=false;
        if(Chip.Age>=Chip.Life)
        {
            ContactChips.RemoveAtSwap(Index,EAllowShrinking::No);
            continue;
        }
        if(!Chip.bResting&&Step>0)
        {
            // Integrate the arc exactly for each step, including the first
            // bounce. The same impact should throw chips as far at 30 and 120 Hz.
            const FVector Next=Chip.Position+Chip.Velocity*Step-FVector(0,0,490*Step*Step);
            FHitResult Hit;
            if(GetWorld()->LineTraceSingleByObjectType(Hit,Chip.Position,Next,StaticObjects,Query))
            {
                Chip.Position=Hit.ImpactPoint+Hit.ImpactNormal*1.5;
                if(Chip.bBounced)
                {
                    Chip.bResting=true;
                    Chip.Velocity=FVector::ZeroVector;
                    Chip.Spin=FVector::ZeroVector;
                }
                else
                {
                    Chip.Velocity.Z-=980*Step*Hit.Time;
                    const FVector Tangent=FVector::VectorPlaneProject(Chip.Velocity,Hit.ImpactNormal);
                    Chip.Velocity=Tangent*.52+(Tangent-Chip.Velocity)*.26;
                    Chip.bBounced=true;
                    Chip.Spin*=.4;
                }
            }
            else {Chip.Position=Next;Chip.Velocity.Z-=980*Step;}
            const double Speed=Chip.Spin.Size();
            if(Speed>0)Chip.Rotation=(FQuat(Chip.Spin/Speed,Speed*Step)*Chip.Rotation).GetNormalized();
        }
        const float Fade=FMath::Clamp((Chip.Life-Chip.Age)/.35f,0.f,1.f);
        ContactTransforms[Chip.Layer].Emplace(Chip.Rotation,Chip.Position,Chip.Size*Fade/100);
        ContactFade[Chip.Layer].Add(Fade);
    }
    for(int32 Layer=0;Layer<2;++Layer)
        UpdateLayer(ContactLayers[Layer],ContactTransforms[Layer],ContactFade[Layer],ContactFade[Layer].Num(),ContactRendered[Layer]);
}
