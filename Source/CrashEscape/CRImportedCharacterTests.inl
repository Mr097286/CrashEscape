#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "CRMovement.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "AIController.h"
#include "Materials/MaterialInstanceDynamic.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRImportedCharactersTest,"CrashEscape.Characters.ImportedRoster",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRImportedCharactersTest::RunTest(const FString&)
{
 auto* W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
 auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);State->EndTime=100000;State->StartTime=-10;W->BeginPlay();State->HandleBeginPlay();
 auto* Ground=W->SpawnActor<AActor>();auto* Floor=NewObject<UBoxComponent>(Ground);Ground->SetRootComponent(Floor);Floor->SetBoxExtent(FVector(50000,50000,25));Floor->SetWorldLocation(FVector(0,0,-25));Floor->SetCollisionProfileName(TEXT("BlockAll"));Floor->RegisterComponent();
 FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 auto Tick=[&](int N){for(int I=0;I<N;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}};
 TSet<USkeletalMesh*> Distinct;
 for(int I=0;I<CRCharacters::ModelCount;++I)
 {
  const int Selection=CRCharacters::ModelSelection(I);const FString Folder=CRCharacters::GameplayAssetFolder(Selection);
  const bool bMirage=Selection==CRCharacters::MirageSelection;
  auto* D=W->SpawnActor<ACRDriver>(FVector(0,I*1500,90),FRotator::ZeroRotator,P);D->ColorIndex=Selection;D->Refresh();D->ProtectedUntil=10000;
  auto* Controller=W->SpawnActor<AAIController>();Controller->Possess(D);
  auto* Mesh=D->GetMesh();Mesh->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
  auto* Asset=Mesh->GetSkeletalMeshAsset();TestNotNull(TEXT("Imported mesh replaces primitive placeholder"),Asset);
  if(!Asset){D->Destroy();Controller->Destroy();continue;}
  Distinct.Add(Asset);TestTrue(TEXT("Model belongs to selected character"),Asset->GetPathName().StartsWith(Folder));
  TestTrue(TEXT("Human sized mesh in centimetres"),Asset->GetBounds().BoxExtent.Z>65&&Asset->GetBounds().BoxExtent.Z<125);
  TestTrue(TEXT("Rig has articulated limbs"),Asset->GetRefSkeleton().GetNum()>20);
  TArray<const TCHAR*> RequiredClips={TEXT("A_Idle"),TEXT("A_Walk"),TEXT("A_Run")};
  if(!bMirage)RequiredClips.Add(TEXT("A_Sprint"));
  for(const TCHAR* Name:RequiredClips)
  {
   auto* A=LoadObject<UAnimSequence>(nullptr,*(Folder+TEXT("/")+Name+TEXT(".")+Name));TestNotNull(TEXT("Playback sample exists"),A);
   if(A)TestTrue(TEXT("Animation uses this model's skeleton"),A->GetSkeleton()==Asset->GetSkeleton());
  }
  if(bMirage)
  {
   auto* Node=Mesh->GetSingleNodeInstance();
   const auto* Blend=Node?Cast<UBlendSpace1D>(Node->GetCurrentAsset()):nullptr;
   TestTrue(TEXT("Mirage uses the new gameplay locomotion blend space"),Blend&&Blend->GetPathName().StartsWith(Folder)&&Blend->GetSkeleton()==Asset->GetSkeleton());
   if(Blend)
   {
    const auto& Samples=Blend->GetBlendSamples();
    const auto UsesSample=[&Samples](const TCHAR* Name,float Speed)
    {
     return Samples.ContainsByPredicate([Name,Speed](const FBlendSample& Sample)
     {
      return Sample.Animation&&Sample.Animation->GetFName()==FName(Name)&&FMath::IsNearlyEqual(Sample.SampleValue.X,double(Speed));
     });
    };
    TestTrue(TEXT("Mirage blend aligns idle, walk and run with gameplay speed"),Samples.Num()==3&&UsesSample(TEXT("A_Idle"),0.f)&&
        UsesSample(TEXT("A_Walk"),CRCharacters::MirageWalkSpeed)&&UsesSample(TEXT("A_Run"),CRCharacters::MirageRunSpeed));
   }
  }
  for(auto Part:D->ClayParts)TestFalse(TEXT("Legacy mannequin is hidden"),Part->IsVisible());
  auto* Move=CastChecked<UCRMovement>(D->GetCharacterMovement());Move->bRunPhysicsWithNoController=true;
  Tick(20);const FVector Start=D->GetActorLocation();float Normal=0,Sprint=0,PoseMotion=0,RunPoseMotion=0;
  TArray<FTransform> Before;
  const auto PoseDelta=[&]()
  {
   float Motion=0.f;
   const auto& After=Mesh->GetComponentSpaceTransforms();
   for(int B=0;B<Before.Num()&&B<After.Num();++B)Motion+=FVector::Dist(Before[B].GetLocation(),After[B].GetLocation());
   return Motion;
  };
  for(int Step=0;Step<180;++Step)
  {
   D->AddMovementInput(FVector::ForwardVector,1);Tick(1);
   if(Step==90)Before=Mesh->GetComponentSpaceTransforms();
   if(Step==96)PoseMotion=PoseDelta();
   if(Step>90)Normal=FMath::Max(Normal,float(D->GetVelocity().Size2D()));
  }
  Move->bWantsSprint=true;
  for(int Step=0;Step<120;++Step)
  {
   D->AddMovementInput(FVector::ForwardVector,1);Tick(1);
   if(bMirage&&Step==70)Before=Mesh->GetComponentSpaceTransforms();
   if(bMirage&&Step==77)RunPoseMotion=PoseDelta();
   Sprint=FMath::Max(Sprint,float(D->GetVelocity().Size2D()));
  }
  const bool RevisedGait=CRCharacters::Get(Selection).bHasDetailedPreview;
  const float ExpectedNormal=bMirage?CRCharacters::MirageWalkSpeed:(RevisedGait?260.f:360.f);
  const float ExpectedSprint=bMirage?CRCharacters::MirageRunSpeed:(RevisedGait?490.f:650.f);
  const float MinimumTravel=bMirage?1080.f:(RevisedGait?1580.f:2000.f);
  TestTrue(TEXT("Normal movement uses configured speed"),FMath::IsNearlyEqual(Normal,ExpectedNormal,10.f));
  TestTrue(TEXT("Holding Shift increases movement speed"),FMath::IsNearlyEqual(Sprint,ExpectedSprint,15.f));
  TestTrue(TEXT("Moving deforms the skeleton over time"),PoseMotion>10);
  if(bMirage)TestTrue(TEXT("Mirage running deforms the skeleton over time"),RunPoseMotion>10);
  TestTrue(TEXT("Character advances without falling through ground"),D->GetActorLocation().X-Start.X>MinimumTravel&&FMath::Abs(D->GetActorLocation().Z-90)<10);
  Move->bWantsSprint=false;Tick(90);TestTrue(TEXT("Release returns character to idle"),D->GetVelocity().Size2D()<1);
  if(bMirage)
  {
   const FVector Ankle=Mesh->GetBoneLocation(TEXT("foot_l"));
   const FVector Toe=Mesh->GetBoneLocation(TEXT("ball_l"));
   TestTrue(TEXT("Mirage model faces the direction of travel"),FVector::DotProduct(Toe-Ankle,D->GetActorForwardVector())>4.f);
   TestTrue(TEXT("Mirage's idle feet are at floor level"),FMath::Abs(Toe.Z)<10.f);
  }
  const bool StandardRig=Asset->GetRefSkeleton().FindBoneIndex(TEXT("upperarm_l"))!=INDEX_NONE;
  for(int Side=0;Side<2;++Side)
  {
   const FName ArmName=StandardRig?(Side==0?TEXT("upperarm_l"):TEXT("upperarm_r")):(Side==0?TEXT("leftarm"):TEXT("rightarm"));
   const FName HandName=StandardRig?(Side==0?TEXT("hand_l"):TEXT("hand_r")):(Side==0?TEXT("lefthand"):TEXT("righthand"));
   TestTrue(TEXT("Idle pose bones exist"),Mesh->GetBoneIndex(ArmName)!=INDEX_NONE&&Mesh->GetBoneIndex(HandName)!=INDEX_NONE);
   const FVector Arm=Mesh->GetBoneLocation(ArmName,EBoneSpaces::ComponentSpace);
   const FVector Hand=Mesh->GetBoneLocation(HandName,EBoneSpaces::ComponentSpace);
   TestTrue(TEXT("Idle hands relax below shoulders instead of freezing a running frame"),Hand.Z<Arm.Z-15);
  }
  auto* Car=W->SpawnActor<ACRVehicle>(D->GetActorLocation()+FVector(0,250,60),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Muscle);Car->ParkOnGround();
  TestTrue(TEXT("New character enters existing car"),D->Enter(Car));TestFalse(TEXT("Driver mesh hides inside car"),Mesh->IsVisible());
  D->ExitVehicle(false);Tick(35);TestTrue(TEXT("New character exits and becomes visible"),D->Vehicle==nullptr&&Mesh->IsVisible()&&Mesh->GetSkeletalMeshAsset()==Asset);
  AddInfo(FString::Printf(TEXT("CHARACTER_CHECK selection=%d bones=%d height=%.1f run=%.1f sprint=%.1f pose_change=%.1f"),Selection,Asset->GetRefSkeleton().GetNum(),Asset->GetBounds().BoxExtent.Z*2,Normal,Sprint,PoseMotion));
  D->Destroy();Controller->Destroy();Car->Destroy();Tick(2);
 }
 TestEqual(TEXT("All distinct imported models are playable"),Distinct.Num(),CRCharacters::ModelCount);
 auto* ConceptDriver=W->SpawnActor<ACRDriver>(FVector(0,0,90),FRotator::ZeroRotator,P);
 if(TestNotNull(TEXT("Selected concept has a gameplay pawn"),ConceptDriver))
 {
  auto* Mesh=ConceptDriver->GetMesh();
  for(int32 Selection:{CRCharacters::LynxSelection,CRCharacters::FaraSelection,CRCharacters::VegaSelection})
  {
   ConceptDriver->ColorIndex=uint8(Selection);
   ConceptDriver->Refresh();
   const auto* Asset=Mesh->GetSkeletalMeshAsset();
   auto* Node=Mesh->GetSingleNodeInstance();
   const auto* Blend=Node?Cast<UBlendSpace1D>(Node->GetCurrentAsset()):nullptr;
   TestTrue(TEXT("New selection uses the existing Clay Runner rig and its locomotion"),
       Asset&&Asset->GetPathName()==CRCharacters::SkeletalMeshPath(0).ToString()&&Blend&&Blend->GetSkeleton()==Asset->GetSkeleton());
   const auto* Outfit=Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
   FLinearColor Color;
   TestTrue(TEXT("Changing concept on the shared rig applies the correct outfit color"),
       Outfit&&Outfit->GetVectorParameterValue(FMaterialParameterInfo(TEXT("OutfitColor")),Color)&&Color.Equals(CRCharacters::Get(Selection).Color));
  }
  ConceptDriver->Destroy();
 }
 W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
