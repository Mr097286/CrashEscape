#include "CRChaosAbilities.h"
#include "CRBowl.h"
#include "Components/BoxComponent.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
FCROilSample SpreadSample(const FCROilSample& S,float Now)
{
    FCROilSample R=S;const float Spread=.62f+.38f*FMath::SmoothStep(0.f,.85f,Now-S.LaidAt);
    R.Left=FMath::Lerp(FVector(S.Center),FVector(S.Left),Spread);R.Right=FMath::Lerp(FVector(S.Center),FVector(S.Right),Spread);return R;
}
FVector SidePool(const FCROilSample& S,int I,int Sign,float& Radius)
{
    const FVector Side=FVector(S.Right-S.Left).GetSafeNormal();
    Radius=17+25*(.5f+.5f*FMath::Sin(I*1.73f+Sign));
    return FVector(Sign<0?S.Left:S.Right)+Side*Sign*(18+26*(.5f+.5f*FMath::Sin(I*2.7f)));
}
}

bool ACRRoadTrap::AppendOilSample(ACRVehicle* Car)
{
    if(!HasAuthority()||!IsValid(Car)||Car->Health<=0||!Car->GroundedWheels||Car->IsPhasing()||Car->IsTeleporting()||Car->GetActorUpVector().Z<.55f)return false;
    const FVector Rear=Car->GetActorLocation()-Car->GetActorForwardVector()*(Car->Collision->GetScaledBoxExtent().X+55);
    FCollisionQueryParams Q(SCENE_QUERY_STAT(OilTrailGround),false,Car);Q.AddIgnoredActor(this);Q.AddIgnoredActor(GetOwner());
    auto Ground=[&](FVector P,FVector& Out)
    {
        FHitResult H;
        if(!GetWorld()->LineTraceSingleByObjectType(H,P+FVector(0,0,150),P-FVector(0,0,260),FCollisionObjectQueryParams(ECC_WorldStatic),Q)||H.ImpactNormal.Z<.55f||
            (!Car->bOnFoundryGrid&&ACRBowl::IsWaterAt(H.ImpactPoint)))return false;
        // The circuit asphalt and lane paint are non-colliding overlays, up to
        // 2 cm above the traced surface. 1.1 cm buried the entire slick under them.
        Out=H.ImpactPoint+FVector(0,0,4.f);return true;
    };
    FVector End;if(!Ground(Rear,End))return false;
    const FVector Start=OilSamples.IsEmpty()?End:FVector(OilSamples.Last().Center);
    const float Distance=FVector::Dist2D(Start,End);
    if(!OilSamples.IsEmpty()&&Distance<55)return true;
    // No invisible oil line across a teleport, jump, missing road or a long frame hitch.
    if(Distance>900||OilDistance+Distance>2400||OilSamples.Num()>=64)return false;
    const int Steps=FMath::Max(1,FMath::CeilToInt(Distance/75));
    for(int I=1;I<=Steps;++I)
    {
        if(OilSamples.Num()>=64)return false;
        FCROilSample Sample;FVector Center,Left,Right;
        if(!Ground(FMath::Lerp(Start,End,float(I)/Steps),Center))return false;
        const float Index=OilSamples.Num();
        const FVector Side=Car->GetActorRightVector().GetSafeNormal2D();
        // Slow lobes and sideways splash produce connected pools, not a repeated
        // saw-tooth ribbon. A faster stream fans out farther behind the car.
        const float Speed=FMath::Clamp(Car->GetVelocity().Size2D()/2200.f,0.f,1.f);
        Center+=Side*(32*FMath::Sin(Index*.38f)+18*FMath::Sin(Index*.71f));
        if(!Ground(Center,Center))return false;
        const float HalfWidth=95+Speed*22+45*FMath::Sin(Index*.30f+.7f)+25*FMath::Sin(Index*.67f);
        if(!Ground(Center-Side*HalfWidth,Left)||!Ground(Center+Side*(HalfWidth+28*FMath::Sin(Index*.43f+1)),Right))return false;
        if(FMath::Abs(Left.Z-Center.Z)>100||FMath::Abs(Right.Z-Center.Z)>100)return false;
        if(!OilSamples.IsEmpty())
        {
            const float Step=FVector::Dist2D(OilSamples.Last().Center,Center);
            if(FMath::Abs(Center.Z-OilSamples.Last().Center.Z)>FMath::Max(35.f,Step*.9f))return false;
            OilDistance+=Step;
        }
        Sample.Center=Center;Sample.Left=Left;Sample.Right=Right;Sample.LaidAt=GetWorld()->GetGameState()?GetWorld()->GetGameState()->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();OilSamples.Add(Sample);
    }
    ForceNetUpdate();BuildOilVisual();return true;
}

void ACRRoadTrap::BuildOilVisual()
{
    if(GetNetMode()==NM_DedicatedServer||OilSamples.IsEmpty()||!Surface->IsRegistered())return;
    TArray<FVector> V,N;TArray<int32> Tri;TArray<FVector2D> UV;TArray<FLinearColor> Colors;
    const FTransform Frame=GetActorTransform();
    const float Now=GetWorld()->GetGameState()?GetWorld()->GetGameState()->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();
    FCollisionQueryParams Q(SCENE_QUERY_STAT(OilVisualGround),false,OilSource);Q.AddIgnoredActor(this);Q.AddIgnoredActor(GetOwner());
    auto Conform=[&](FVector P)
    {
        // Project interpolated lanes and rounded ends too: an end cap must not
        // continue through a bank or float beyond a crest. Keep the query local
        // so a bridge above the trail cannot capture these vertices.
        FHitResult H;
        if(GetWorld()->LineTraceSingleByObjectType(H,P+FVector(0,0,20),P-FVector(0,0,35),FCollisionObjectQueryParams(ECC_WorldStatic),Q)&&H.ImpactNormal.Z>.55f)P.Z=H.ImpactPoint.Z+4;
        return P;
    };
    auto AddRow=[&](FVector C,FVector L,FVector R,float Along,float Cap)
    {
        const FVector Side=(R-L).GetSafeNormal();const FVector Normal=FVector::CrossProduct(Along<0?GetActorForwardVector():(OilSamples.Num()>1?FVector(OilSamples.Last().Center-OilSamples[0].Center).GetSafeNormal():GetActorForwardVector()),Side).GetSafeNormal();
        const FVector Up=Normal.Z>.45f?Normal:FVector::UpVector;
        for(float Across:{-1.f,-.92f,-.62f,0.f,.62f,.92f,1.f})
        {
            const FVector P=Conform(Across<0?FMath::Lerp(C,L,-Across*Cap):FMath::Lerp(C,R,Across*Cap));
            V.Add(Frame.InverseTransformPosition(P));N.Add(Frame.InverseTransformVectorNoScale(Up));UV.Add(FVector2D(P.X/190,P.Y/190));
            Colors.Add(FLinearColor(1,1,1,FMath::Abs(Across)>.99f?0.f:FMath::Abs(Across)>.9f?.45f:1.f));
        }
    };
    const auto First=SpreadSample(OilSamples[0],Now),Last=SpreadSample(OilSamples.Last(),Now);
    const FVector FirstForward=OilSamples.Num()>1?FVector(OilSamples[1].Center-First.Center).GetSafeNormal():FVector::CrossProduct(FVector(First.Right-First.Left).GetSafeNormal(),FVector::UpVector);
    const FVector LastForward=OilSamples.Num()>1?FVector(Last.Center-OilSamples[OilSamples.Num()-2].Center).GetSafeNormal():FirstForward;
    const FVector Head=FirstForward*-95,Tail=LastForward*95;
    for(int J=0;J<5;++J)
    {
        const float T=J/5.f,Cap=FMath::Max(.02f,FMath::Sqrt(1-FMath::Square(1-T)));const FVector Offset=Head*(1-T);
        AddRow(FVector(First.Center)+Offset,FVector(First.Left)+Offset,FVector(First.Right)+Offset,-1,Cap);
    }
    // Interpolate the outline, not just the middle: coarse 75 cm sections
    // made a jagged strip with sharp triangular lobes on a turning vehicle.
    // Catmull-Rom gives a continuous puddle edge while all vertices are still
    // projected back onto the actual road collision.
    for(int I=0;I<OilSamples.Num();++I)
    {
        const auto A=SpreadSample(OilSamples[FMath::Max(0,I-1)],Now),B=SpreadSample(OilSamples[I],Now);
        const auto C=SpreadSample(OilSamples[FMath::Min(OilSamples.Num()-1,I+1)],Now),D=SpreadSample(OilSamples[FMath::Min(OilSamples.Num()-1,I+2)],Now);
        for(int J=0;J<(I+1<OilSamples.Num()?3:1);++J)
        {
            const float T=J/3.f;
            auto Curve=[&](FVector P0,FVector P1,FVector P2,FVector P3){return FMath::CubicInterp(P1,(P2-P0)*.5f,P2,(P3-P1)*.5f,T);};
            AddRow(Curve(A.Center,B.Center,C.Center,D.Center),Curve(A.Left,B.Left,C.Left,D.Left),Curve(A.Right,B.Right,C.Right,D.Right),I+T,1);
        }
    }
    for(int J=1;J<=5;++J)
    {
        const float T=J/5.f,Cap=FMath::Max(.02f,FMath::Sqrt(1-T*T));const FVector Offset=Tail*T;
        AddRow(FVector(Last.Center)+Offset,FVector(Last.Left)+Offset,FVector(Last.Right)+Offset,OilSamples.Num(),Cap);
    }
    for(int Row=1;Row<V.Num()/7;++Row)for(int Lane=0;Lane<6;++Lane){const int A=(Row-1)*7+Lane,B=Row*7+Lane;Tri.Append({A,B,A+1,A+1,B,B+1});}
    // Small flat droplets share the same draw call; no physics actors or projecting decals.
    for(int I=0;I<OilSamples.Num();I+=3)
    {
        const auto S=SpreadSample(OilSamples[I],Now);const FVector Side=FVector(S.Right-S.Left).GetSafeNormal();
        for(int Sign:{-1,1})
        {
            float Radius;const FVector C=Conform(SidePool(S,I,Sign,Radius));const int Base=V.Num();
            V.Add(Frame.InverseTransformPosition(C));N.Add(FVector::UpVector);UV.Add(FVector2D(C.X/190,C.Y/190));Colors.Add(FLinearColor::White);
            for(int Ring=0;Ring<2;++Ring)for(int J=0;J<=16;++J)
            {
                const float A=J*2*PI/16,R=Radius*(Ring?1.f:.72f)*(1+.12f*FMath::Sin(A*3+I));
                const FVector P=Conform(C+Side*FMath::Cos(A)*R+FirstForward*FMath::Sin(A)*R*.85f);
                V.Add(Frame.InverseTransformPosition(P));N.Add(FVector::UpVector);UV.Add(FVector2D(P.X/190,P.Y/190));Colors.Add(FLinearColor(1,1,1,Ring?0.f:1.f));
                if(J){if(!Ring)Tri.Append({Base,Base+J,Base+J+1});else{const int K=Base+1+J;Tri.Append({K-1,K+16,K+17,K-1,K+17,K});}}
            }
        }
    }
    // The stream and its droplets used opposite winding. With a normal
    // one-sided material the entire connected puddle was culled from above,
    // leaving only isolated spots visible. Orient every face to the road's
    // upper side, including trails laid while reversing.
    for(int I=0;I+2<Tri.Num();I+=3)
    {
        const FVector Face=FVector::CrossProduct(V[Tri[I+1]]-V[Tri[I]],V[Tri[I+2]]-V[Tri[I]]);
        if(Frame.TransformVectorNoScale(Face).Z>0)Swap(Tri[I+1],Tri[I+2]);
    }
    const auto* Existing=Surface->GetProcMeshSection(0);
    if(!Existing||Existing->ProcVertexBuffer.Num()!=V.Num())Surface->CreateMeshSection_LinearColor(0,V,Tri,N,UV,Colors,TArray<FProcMeshTangent>(),false);
    else Surface->UpdateMeshSection_LinearColor(0,V,N,UV,Colors,TArray<FProcMeshTangent>(),false);
    if(auto* M=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Abilities/M_OilTrail.M_OilTrail")))
    {
        auto* Current=Cast<UMaterialInstanceDynamic>(Surface->GetMaterial(0));
        if(!Current||Current->Parent!=M)Surface->SetMaterial(0,UMaterialInstanceDynamic::Create(M,this));
    }
}

bool ACRRoadTrap::TouchesOil(ACRVehicle* Car,const FVector& Previous) const
{
    const float Now=GetWorld()->GetGameState()?GetWorld()->GetGameState()->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();
    if(Car==OilSource&&Now<OilStopAt+.65f)return false;
    const FVector Position=Car->GetActorLocation();
    // A race blink or recovery can change station in one frame. Check
    // the tyres at the destination only, never the skipped road between.
    const FVector From=Car->bOnFoundryGrid&&FVector::DistSquared(Previous,Position)>1000.*1000.?Position:Previous;
    // Sweep both wheel tracks so a quick crossing at low frame rate still catches the slick.
    const float Track=Car->Collision->GetScaledBoxExtent().Y*.8f;
    for(float Side:{-Track,Track})
    {
        const FVector Offset=Car->GetActorRightVector()*Side;
        for(int I=0;I<OilSamples.Num();++I)
        {
            const auto S=SpreadSample(OilSamples[I],Now);const FVector C=S.Center,D=OilSamples[FMath::Max(0,I-1)].Center;
            FVector A=From+Offset,B=Position+Offset;A.Z=B.Z=0;FVector C2=C,D2=D;C2.Z=D2.Z=0;
            FVector OnCar,OnOil;FMath::SegmentDistToSegmentSafe(A,B,C2,D2,OnCar,OnOil);
            const float Width=FVector::Dist2D(S.Left,S.Right)*.46f;
            if(I%3==0&&FMath::Abs(Position.Z-C.Z)<210)for(int Sign:{-1,1})
            {
                float Radius;const FVector Pool=SidePool(S,I,Sign,Radius);FVector Pool2=Pool;Pool2.Z=0;
                if(FVector::DistSquared2D(FMath::ClosestPointOnSegment(Pool2,A,B),Pool2)<FMath::Square(Radius*.8f))
                {
                    FHitResult Hit;FCollisionQueryParams Q(SCENE_QUERY_STAT(OilPoolContact),false,Car);Q.AddIgnoredActor(this);Q.AddIgnoredActor(GetOwner());
                    if(!GetWorld()->LineTraceSingleByObjectType(Hit,Pool+FVector(0,0,10),Position+Offset,FCollisionObjectQueryParams(ECC_WorldStatic),Q))return true;
                }
            }
            const FVector Ground=FMath::ClosestPointOnSegment(FVector(OnOil.X,OnOil.Y,Position.Z),C,D);
            if(FVector::DistSquared2D(OnCar,OnOil)>Width*Width||FMath::Abs(Position.Z-Ground.Z)>210)continue;
            FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(OilWheelContact),false,Car);Q.AddIgnoredActor(this);Q.AddIgnoredActor(GetOwner());
            if(!GetWorld()->LineTraceSingleByObjectType(H,Ground+FVector(0,0,10),Position+Offset,FCollisionObjectQueryParams(ECC_WorldStatic),Q))return true;
        }
    }
    return false;
}

void ACRRoadTrap::BuildOilSpray(float Now)
{
    if(GetNetMode()==NM_DedicatedServer)return;
    if(!IsValid(OilSource)||Now>=OilStopAt||OilSamples.IsEmpty()){Surface->ClearMeshSection(1);return;}
    const FVector End=OilSamples.Last().Center,Start=OilSource->GetActorLocation()-OilSource->GetActorForwardVector()*(OilSource->Collision->GetScaledBoxExtent().X+18);
    if(FVector::Dist(Start,End)>450){Surface->ClearMeshSection(1);return;}
    const FTransform Frame=GetActorTransform();TArray<FVector> V,N;TArray<int32> Tri;TArray<FVector2D> UV;
    for(int I=0;I<30;++I)
    {
        const float Age=FMath::Frac(Now*2.8f+I*.618f);
        const FVector Side=OilSource->GetActorRightVector(),Target=End+Side*FMath::Sin(I*13.7f)*(90+45*FMath::Clamp(OilSource->GetVelocity().Size2D()/2200.f,0.f,1.f));
        const FVector P=FMath::Lerp(Start,Target,Age)+FVector(0,0,38*FMath::Sin(Age*PI));
        const float R=2.3f+2.2f*FMath::Frac(I*.37f);const int Base=V.Num();
        for(FVector Axis:{FVector(R,0,0),FVector(0,R,0),FVector(-R,0,0),FVector(0,-R,0),FVector(0,0,R*1.7f),FVector(0,0,-R*1.7f)}){V.Add(Frame.InverseTransformPosition(P+Axis));N.Add(Axis.GetSafeNormal());UV.Add(FVector2D(P.X/190,P.Y/190));}
        for(int J=0;J<4;++J)Tri.Append({Base+J,Base+(J+1)%4,Base+4,Base+(J+1)%4,Base+J,Base+5});
    }
    Surface->CreateMeshSection_LinearColor(1,V,Tri,N,UV,TArray<FLinearColor>(),TArray<FProcMeshTangent>(),false);
    Surface->SetMaterial(1,Surface->GetMaterial(0));
}

void ACRRoadTrap::TickOil(float Now)
{
    if(HasAuthority()&&OilSource&&Now<OilStopAt&&Now>=NextOilSample)
    {
        NextOilSample=Now+.08f;
        if(!AppendOilSample(OilSource)){OilStopAt=Now;ForceNetUpdate();}
    }
    BuildOilSpray(Now);
    if(!OilSamples.IsEmpty()&&Now<OilSamples.Last().LaidAt+1.f&&Now>=NextOilVisual){NextOilVisual=Now+.12f;BuildOilVisual();}
    if(Now>=OilStopAt)SetActorTickInterval(.1f);
    if(auto* M=Cast<UMaterialInstanceDynamic>(Surface->GetMaterial(0)))M->SetScalarParameterValue(TEXT("Fade"),FMath::Clamp((FMath::Max(BornAt,OilStopAt)+10-Now)/1.2f,0.f,1.f));
}
