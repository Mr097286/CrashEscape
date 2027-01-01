static void CRSurfaceControlProof(UWorld* W)
{
#if !UE_BUILD_SHIPPING
 if(!FParse::Param(FCommandLine::Get(),TEXT("CRSurfaceControlProof")))return;
 static int Scene=-1;static float At=0;static bool Captured=false;static TWeakObjectPtr<ACameraActor> View;
 const float Now=W->GetTimeSeconds();auto* PC=W->GetFirstPlayerController();if(!PC||Now<4)return;
 FString Folder;FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder);
 if(Scene<0||Now-At>3.f)
 {
  if(++Scene==5){UE_LOG(LogTemp,Display,TEXT("CR_SURFACE_CONTROL_OK"));FPlatformMisc::RequestExitWithStatus(false,0);return;}
  if(!View.IsValid())
  {
   View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(55);View->GetCameraComponent()->SetConstraintAspectRatio(false);
   for(TActorIterator<ACRDriver> I(W);I;++I){I->SetActorTickEnabled(false);I->SetActorHiddenInGame(true);}
   if(PC->GetHUD())PC->GetHUD()->bShowHUD=false;
  }
  FVector Aim(-2500,-1800,0),Offset(-700,-1000,650);
  if(Scene==2)Aim.Z=ACRBowl::HeightAt(Aim);
  else
  {
   ACRConceptRoute* Route=nullptr;const int Zone=Scene==0?1:Scene==4?6:7;
   for(TActorIterator<ACRConceptRoute> I(W);I;++I)if(I->Zone==Zone){Route=*I;break;}
   if(!Route){UE_LOG(LogTemp,Error,TEXT("CR_SURFACE_CONTROL_FAILED missing route %d"),Zone);FPlatformMisc::RequestExitWithStatus(false,1);return;}
   const float Dist=Route->RouteLength()*(Scene==0?.55f:.52f);Aim=Route->RoutePoint(Dist);
   if(Scene==3)Aim-=FVector(-Route->RouteDirection(Dist).Y,Route->RouteDirection(Dist).X,0)*1850;
   FHitResult Hit;FCollisionQueryParams Q;Q.bTraceComplex=true;
   if(W->LineTraceSingleByChannel(Hit,Aim+FVector(0,0,5000),Aim-FVector(0,0,8000),ECC_Visibility,Q))Aim.Z=Hit.ImpactPoint.Z;
   if(Scene==1)Offset=FVector(220,-350,260);
   if(Scene==3)Offset=FVector(400,650,700);
   if(Scene==4){Offset=FVector(-1300,-1800,1250);}
  }
  View->SetActorLocationAndRotation(Aim+Offset,(-Offset).Rotation());PC->SetViewTarget(View.Get());
  if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();At=Now;Captured=false;
  UE_LOG(LogTemp,Display,TEXT("SURFACE_VIEW scene=%d aim=%s"),Scene,*Aim.ToString());
 }
 if(!Captured&&Now-At>2.5f){FScreenshotRequest::RequestScreenshot(Folder/FString::Printf(TEXT("surface-%d.png"),Scene),false,false);Captured=true;}
#endif
}
