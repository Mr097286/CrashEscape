#include "StaticMeshResources.h"
#include "Materials/MaterialInterface.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRWheelSurfaceTest,"CrashEscape.IntegratedFleet.WheelSurfaceOcclusion",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRWheelSurfaceTest::RunTest(const FString&)
{
 int Wheels=0,Rays=0,Leaks=0;
 for(const auto& M:CRMovingFleet::ActiveModels)for(int I=0;I<M.Count;++I)if(M.Parts[I].Type==2)
 {
  UStaticMesh* Mesh=LoadObject<UStaticMesh>(nullptr,M.Parts[I].Path);if(!TestNotNull(TEXT("wheel asset"),Mesh))continue;
  for(const auto& Mat:Mesh->GetStaticMaterials())TestTrue(TEXT("wheel material is opaque"),Mat.MaterialInterface&&Mat.MaterialInterface->GetBlendMode()==BLEND_Opaque);
  if(!TestTrue(TEXT("render geometry available"),Mesh->GetRenderData()&&Mesh->GetRenderData()->LODResources.Num()>0))continue;
  const auto& L=Mesh->GetRenderData()->LODResources[0];const auto& VB=L.VertexBuffers.PositionVertexBuffer;const auto Idx=L.IndexBuffer.GetArrayView();
  const FBox Box=Mesh->GetBoundingBox();const float Width=Box.Max.Y-Box.Min.Y;int Bad=0;
  // Original rims have different recess depths and scalloped tread shoulders.
  // Require opaque geometry through the actual tyre width, inside its shoulder;
  // a fixed half-width plane incorrectly rejects the supplied deep-dish rims.
  // Source silhouette projection verifies the nominal 90% ring lies outside
  // JumpKart/TrapPickup's scalloped shoulders at several angles. Sample their
  // solid sidewall instead; keep the source-fidelity audit and rendered orbit
  // for the irregular tread edge. Do not enlarge the authored tyre to fit a test.
  // Rim spokes intentionally leave windows near the hub; test the rubber band, not those vents.
  for(int Side:{-1,1})for(float R:{.80f,.85f})for(int A=0;A<48;++A)
  {
   const float Angle=A*2*PI/48;FVector3f O(M.Parts[I].Radius*R*FMath::Cos(Angle),Side<0?Box.Min.Y-1:Box.Max.Y+1,M.Parts[I].Radius*R*FMath::Sin(Angle));const FVector3f D(0,-Side,0);float Nearest=FLT_MAX;
   for(int32 T=0;T+2<Idx.Num();T+=3)
   {
    const FVector3f V0=VB.VertexPosition(Idx[T]),E1=VB.VertexPosition(Idx[T+1])-V0,E2=VB.VertexPosition(Idx[T+2])-V0;
    const FVector3f H=FVector3f::CrossProduct(D,E2);const float Det=FVector3f::DotProduct(E1,H);if(FMath::Abs(Det)<=1.e-7f)continue;
    const FVector3f S=O-V0;const float U=FVector3f::DotProduct(S,H)/Det;if(U<-1.e-5f||U>1+1.e-5f)continue;
    const FVector3f Q=FVector3f::CrossProduct(S,E1);const float V=FVector3f::DotProduct(D,Q)/Det;if(V<-1.e-5f||U+V>1+1.e-5f)continue;
    const float Dist=FVector3f::DotProduct(E2,Q)/Det;if(Dist>0)Nearest=FMath::Min(Nearest,Dist);
   }
      ++Rays;
   if(Nearest>1+Width+.01f)
   {
    // The contact radius now includes the actual outer tread peaks. A sample
    // outside a scalloped shoulder is background, not a through-hole. Classify
    // it as a leak only when the projected tyre continues farther along the
    // same radial line. This retains detection of missing sidewall sectors.
    bool GeometryBeyond=false;const float C=FMath::Cos(Angle),Sine=FMath::Sin(Angle),Sample=M.Parts[I].Radius*R;
    for(int T=0;T+2<Idx.Num()&&!GeometryBeyond;T+=3)for(int E=0;E<3;++E)
    {
     const auto A0=VB.VertexPosition(Idx[T+E]),B0=VB.VertexPosition(Idx[T+(E+1)%3]);
     const float AlongA=A0.X*C+A0.Z*Sine,AlongB=B0.X*C+B0.Z*Sine;
     const float AcrossA=-A0.X*Sine+A0.Z*C,AcrossB=-B0.X*Sine+B0.Z*C;
     if(FMath::Abs(AcrossA)<1.e-5f&&AlongA>Sample+.01f)GeometryBeyond=true;
     if((AcrossA<0)!=(AcrossB<0)&&FMath::Abs(AcrossA-AcrossB)>1.e-7f)
      GeometryBeyond|=FMath::Lerp(AlongA,AlongB,AcrossA/(AcrossA-AcrossB))>Sample+.01f;
    }
    if(GeometryBeyond)++Bad;
   }
  }
  TestEqual(FString::Printf(TEXT("kind=%d wheel=%d rubber annulus has no through holes"),int(M.Kind),I),Bad,0);Leaks+=Bad;++Wheels;
 }
 int Expected=0;for(const auto& Model:CRMovingFleet::ActiveModels)for(int Part=0;Part<Model.Count;++Part)Expected+=Model.Parts[Part].Type==2;
 TestEqual(TEXT("every active rotating wheel rubber surface tested"),Wheels,Expected);
 AddInfo(FString::Printf(TEXT("WHEEL_SURFACE_QA wheels=%d rays=%d leaks=%d"),Wheels,Rays,Leaks));return true;
}
#endif
