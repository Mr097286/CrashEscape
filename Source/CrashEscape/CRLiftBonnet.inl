// The intact body remains the collision, paint and dent authority. Only the
// visible skin changes. A phase, repair or model change restores its owner.
const FName LiftLidTag(TEXT("CR_LiftBonnet"));
const FName LiftBodyTag(TEXT("CR_LiftBody"));

static UStaticMeshComponent* LiftPiece(ACRVehicle& Car,UStaticMeshComponent& Source,
    FName PieceTag,UStaticMesh* Geometry)
{
    auto* Part=Car.FindComponentByTag<UStaticMeshComponent>(PieceTag);
    if(!Part)
    {
        Part=NewObject<UStaticMeshComponent>(&Car);
        Car.AddInstanceComponent(Part);
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetupAttachment(&Source);
        Part->ComponentTags.Add(PieceTag);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false);
        Part->SetReceivesDecals(false);
        Part->SetBoundsScale(1.25f);
        Part->RegisterComponent();
    }
    else if(Part->GetAttachParent()!=&Source)
        Part->AttachToComponent(&Source,FAttachmentTransformRules::SnapToTargetIncludingScale);
    if(Part->GetStaticMesh()!=Geometry)
    {
        Part->EmptyOverrideMaterials();
        Part->SetStaticMesh(Geometry);
    }
    for(int32 I=0;I<Source.GetNumMaterials();++I)
        if(Part->GetMaterial(I)!=Source.GetMaterial(I))Part->SetMaterial(I,Source.GetMaterial(I));
    Part->SetCustomPrimitiveDataFloatArray(0,Source.GetCustomPrimitiveData().Data);
    Part->SetVisibility(true);
    return Part;
}

static const CRBonnetCuts::FCut* UpdateLift(ACRVehicle& Car)
{
    auto* Body=Car.FindComponentByTag<UStaticMeshComponent>(LiftBodyTag);
    auto* Old=Body?Cast<UStaticMeshComponent>(Body->GetAttachParent()):nullptr;
    auto Close=[&]() -> const CRBonnetCuts::FCut*
    {
        if(Body&&Body->IsVisible())
        {
            if(Old)Old->SetHiddenInGame(false,false);
            Body->SetVisibility(false);
            if(auto* Lid=Car.FindComponentByTag<UStaticMeshComponent>(LiftLidTag))Lid->SetVisibility(false);
        }
        return nullptr;
    };
    const auto* Cut=CRBonnetCuts::Find(int32(Car.Kind));
    const bool Missing=CRBonnetResponse::Lost(Car);
    const bool Replaced=Car.ActorHasTag(TEXT("CR_MagnetBonnet"));
    if(!Cut||(Car.Dents.IsEmpty()&&!Missing&&!Replaced)||Car.bBombShattered||Car.IsPhasing()||
        !Car.HasMechanicalModel()||!Car.MechanicalParts[0]||!Car.MechanicalParts[0]->GetStaticMesh())return Close();
    auto* Core=Car.FleetPanels.IsValidIndex(7)?Car.FleetPanels[7].Get():nullptr;
    auto* Original=Car.MechanicalParts[0].Get();
    // HiddenInGame masks the unsplit donor, but the panel system still owns
    // its visible flag. Never alternate between the two skins on refresh.
    auto* Shell=Core&&Core->GetVisibleFlag()&&Core->GetStaticMesh()?Core:Original;
    if(!Shell->GetVisibleFlag()||!Shell->GetStaticMesh()||Shell->GetStaticMesh()->GetPathName()!=Cut->Source)return Close();
    if(Shell->bHiddenInGame&&!(Old==Shell&&Body&&Body->GetVisibleFlag()))return Close();

    const auto Zones=CRDentZones::ForVehicle(Car,*Original);
    const auto LoadState=CRBonnetResponse::Opening(Car,Zones.Hood);
    const double Torque=LoadState.Torque;
    if(Torque<=0.&&!Missing&&!Replaced)return Close();
    const double Travel=LoadState.Index==INDEX_NONE?0.:Car.DentTravel(LoadState.Index);
    auto Load=[&](bool Lid)
    {
        const FString Path=Cut->Asset(Lid);
        return LoadObject<UStaticMesh>(nullptr,*(Path+TEXT(".")+FPackageName::GetShortName(Path)));
    };
    auto* SavedLid=Car.FindComponentByTag<UStaticMeshComponent>(LiftLidTag);
    const bool Reuse=Body&&SavedLid&&Body->GetStaticMesh()&&SavedLid->GetStaticMesh()&&
        Body->GetStaticMesh()->GetOutermost()->GetName()==Cut->Asset(false);
    UStaticMesh* BodyMesh=Reuse?Body->GetStaticMesh().Get():Load(false);
    UStaticMesh* LidMesh=Reuse?SavedLid->GetStaticMesh().Get():Load(true);
    if(!BodyMesh||!LidMesh)return Close();
    if(Old&&Old!=Shell)Close();
    LiftPiece(Car,*Shell,LiftBodyTag,BodyMesh)->SetRelativeTransform(FTransform::Identity);
    auto* Lid=LiftPiece(Car,*Shell,LiftLidTag,LidMesh);
    const FVector Pivot(Cut->Rear,0.,Cut->RearZ);
    // The corner nearest the ram lifts further. A small plan-view
    // deflection carries the sliding component around the same fixed hinge.
    const double Arm=FMath::Clamp((Cut->Front-Cut->Rear)/125.,.68,1.26);
    const double Pitch=FMath::Min(20.,(3.+Torque*20./FMath::Sqrt(Arm))*Travel);
    const double Roll=LoadState.Twist*FMath::Min(6.3*Torque*Travel,Pitch*.34);
    const FQuat Rotation=FRotator(Pitch,LoadState.Slip*Torque*3.1*Travel,Roll).Quaternion();
    Lid->SetVisibility(!Missing);
    Lid->SetRelativeTransform(FTransform(Rotation,Pivot-Rotation.RotateVector(Pivot)));
    Shell->SetHiddenInGame(true,false);
    return Cut;
}
