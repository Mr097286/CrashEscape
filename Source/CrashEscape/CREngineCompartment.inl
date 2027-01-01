// Included beside FSurface in CRVehicleUnderbody.cpp. The tray follows the
// fixed shell. Its small parts never participate in physics or damage checks.
const FName EngineTag(TEXT("CR_EngineCompartment"));

struct FEngineKit
{
    enum EFinish { Pan, Rubber, Block, Alloy, Enamel, Caution, Count };
    FSurface Parts[Count];
    FVector Base,Unit;
    double NoseScale=1.;
    FVector P(double X,double Y,double Z) const
    {
        // The pan, radiator and accessories share the same tapered footprint.
        return Base+Unit*FVector(X,Y*FMath::Lerp(1.,NoseScale,X*.01),Z);
    }
    // Top and all outer sides. Decorative parts seat into the substrate.
    void BlockAt(EFinish Mat,double X,double Y,double Z,double L,double W,double H,double Cut=0.)
    {
        auto& S=Parts[Mat];
        const double A=X-L*.5,B=X+L*.5,C=Y-W*.5,D=Y+W*.5;
        if(Cut<=0.)
        {
            const FVector F=P(A,C,Z),G=P(B,C,Z),J=P(B,D,Z),K=P(A,D,Z);
            const FVector U(0,0,H*Unit.Z);
            S.Face({F+U,K+U,J+U,G+U});
            S.Face({F,F+U,G+U,G});S.Face({G,G+U,J+U,J});
            S.Face({J,J+U,K+U,K});S.Face({K,K+U,F+U,F});
            return;
        }
        const double E=FMath::Min(Cut,FMath::Min(L,W)*.42);
        const FVector Ring[]={P(A+E,C,Z),P(B-E,C,Z),P(B,C+E,Z),P(B,D-E,Z),
            P(B-E,D,Z),P(A+E,D,Z),P(A,D-E,Z),P(A,C+E,Z)};
        const FVector Up(0,0,H*Unit.Z),Top=P(X,Y,Z+H);
        for(int I=0;I<8;++I)
        {
            const FVector V=Ring[I],N=Ring[(I+1)%8];
            const FVector V1=FMath::Lerp(V+Up,Top,.042),N1=FMath::Lerp(N+Up,Top,.042);
            S.Face({V,V1,N1,N});S.Face({Top,N1,V1});
        }
    }
    void Cap(EFinish Mat,double X,double Y,double Z,double R,double Height)
    {
        const FVector C=P(X,Y,Z),U(0,0,Unit.Z*Height);
        const double Radius=R*FMath::Min(Unit.X,Unit.Y);
        auto& S=Parts[Mat];
        // Small service plugs have a hex head, the reservoir stays round.
        const int Sides=R<=6.?6:8;
        const double Step=2.*UE_DOUBLE_PI/Sides;
        for(int I=0;I<Sides;I++)
        {
            const FVector A=C+Radius*FVector(FMath::Cos(I*Step),FMath::Sin(I*Step),0.);
            const FVector B=C+Radius*FVector(FMath::Cos((I+1)*Step),FMath::Sin((I+1)*Step),0.);
            S.Face({A,A+U,B+U,B});S.Face({C+U,B+U,A+U});
        }
    }
    // Bent hoses use shared rings at each elbow, avoiding open mitres.
    void Hose(EFinish Mat,double Radius,std::initializer_list<FVector> Path)
    {
        const FVector* V=Path.begin();
        const int N=int(Path.size());
        // Use four sides for the narrow wires. Keep the extra facet on
        // coolant hoses and reserve the saved triangles for the bay liner.
        const int Facets=Radius<=2.12?4:5;
        FVector Rings[2][5];
        FVector Up(0,0,1);
        for(int I=0;I<N;++I)
        {
            const FVector Axis=(V[FMath::Min(I+1,N-1)]-V[FMath::Max(0,I-1)]).GetSafeNormal();
            FVector U=FVector::CrossProduct(Axis,Up).GetSafeNormal();
            if(U.IsNearlyZero())U=FVector::CrossProduct(Axis,FVector::ForwardVector).GetSafeNormal();
            Up=FVector::CrossProduct(U,Axis).GetSafeNormal();
            auto& Next=Rings[I&1];
            auto& Prev=Rings[(I+1)&1];
            for(int J=0;J<Facets;++J)Next[J]=V[I]+Radius*(U*FMath::Cos(J*2.*PI/Facets)+Up*FMath::Sin(J*2.*PI/Facets));
            if(I>0)for(int J=0;J<Facets;++J)
            {
                const int K=(J+1)%Facets;
                Parts[Mat].Face({Prev[J],Prev[K],Next[K],Next[J]});
            }
        }
    }
    // Short, painted stencil strokes are part of the mesh, so there is no
    // extra texture, font, decal component or transparent surface to stream.
    void Stripe(EFinish Mat,double X0,double Y0,double X1,double Y1,double Z,double W)
    {
        const FVector V=P(X0,Y0,Z),Q=P(X1,Y1,Z);
        const FVector Off=FVector::CrossProduct(FVector::UpVector,Q-V).GetSafeNormal()*W*.5;
        Parts[Mat].Face({V-Off,V+Off,Q+Off,Q-Off});
    }

    void Tray(double RearZ,double FrontZ)
    {
        // The entire floor, side walls, lip and rear bulkhead overlap the
        // inside edges of the shell. Both faces are opaque even from below.
        auto& S=Parts[Pan];
        const FVector A=P(0,-50,0),B=P(0,50,0),C=P(100,50,0),D=P(100,-50,0);
        const FVector E=P(0,-50,RearZ),F=P(0,50,RearZ),G=P(100,50,FrontZ),H=P(100,-50,FrontZ);
        S.Both({A,B,C,D});S.Both({A,E,F,B});S.Both({B,F,G,C});
        S.Both({C,G,H,D});S.Both({D,H,E,A});
        for(int Side:{-1,1})
        {
            const double Outer=Side*50.,Inner=Side*44.;
            S.Both({P(0,Outer,RearZ),P(0,Inner,RearZ-3.),P(100,Inner,FrontZ-2.),P(100,Outer,FrontZ)});
            S.Both({P(0,Inner,RearZ-3.),P(0,Inner,1.),P(100,Inner,1.),P(100,Inner,FrontZ-2.)});
        }
        BlockAt(Rubber,5,0,0,9,92,RearZ-2.);
        BlockAt(Block,8,0,12,5,76,RearZ-17.);
        // The tray owns X=100. Recess the radiator so the faces never coincide.
        BlockAt(Block,95,0,0,6,92,FrontZ-2.);
        BlockAt(Pan,88,0,1,13,81,FrontZ-8.,1.5);
        // Finned radiator just inside the front grille.
        for(int I=-4;I<=4;++I)Stripe(Block,83.,I*8.3,93.,I*8.3,FrontZ-5.,2.1*Unit.Y);
        BlockAt(Alloy,94.5,0,FrontZ-3.,2,80,2.);
        for(int Side:{-1,1})BlockAt(Block,85,Side*39.,1,16,6,FrontZ-4.);
    }
    void Components(ECRVehicleKind Kind)
    {
        const bool Heavy=Kind==ECRVehicleKind::Armored||Kind==ECRVehicleKind::Bizon||Kind==ECRVehicleKind::Rocket;
        const bool Small=Kind==ECRVehicleKind::Klin||Kind==ECRVehicleKind::Hornet||Kind==ECRVehicleKind::Vector;
        const int Ribs=Small?3:Heavy?5:4;
        const double R=FMath::Clamp(FMath::Min(Unit.X,Unit.Y)*2.1,1.0,2.4);
        // Longitudinal engine with cast heads, rubber seals and ribbed covers.
        BlockAt(Rubber,45,0,0,61,58,27,6);
        BlockAt(Block,45,0,24,55,50,24,5);
        for(int Sign:{-1,1})
        {
            const double Bank=Sign*(Small?14.:17.);
            BlockAt(Rubber,44,Bank,36,51,14,18,3);
            BlockAt(Heavy?Alloy:Enamel,44,Bank,51,48,13,9,2);
            for(int I=0;I<Ribs;++I)
            {
                const double X=27.+34.*I/(Ribs-1.);
                BlockAt(Heavy?Block:Alloy,X,Bank,59.,2.8,11.,3.);
                Hose(Alloy,R*.85,{P(X,Bank+Sign*5.,39),P(X+1.,Sign*26.,35.),P(X+6.,Sign*27.,10.)});
            }
            // Small clamps on the fuel rails.
            Hose(Rubber,R*.64,{P(19,Bank-Sign*6.,48.),P(28,Bank-Sign*6.,56.),
                P(59,Bank-Sign*6.,56.),P(69,Bank-Sign*6.,42.)});
        }
        // Raised central intake. A bright chevron and two bars are stencilled on top.
        BlockAt(Rubber,43,0,39,56,19,21,3);
        BlockAt(Heavy?Enamel:Block,42,0,58,52,17,12,3);
        BlockAt(Pan,41,0,69,39,12,2);
        for(int X:{32,39})
        {
            Stripe(Alloy,X-3,-4,X+1,0,71.45,1.4);
            Stripe(Alloy,X+1,0,X-3,4,71.45,1.4);
        }
        Stripe(Caution,47,-2,56,-2,71.45,1.2);
        Stripe(Caution,47,2,53,2,71.45,1.2);
        // Air box, battery with polarity glyphs, oil filler and coolant reservoir.
        BlockAt(Block,28,-34,1,29,15,41);
        BlockAt(Rubber,28,-34,41,31,16,6);
        for(int I=-2;I<=2;++I)BlockAt(Block,28+I*5,-34,46,2,13,3);
        BlockAt(Rubber,27,34,2,28,15,38);
        BlockAt(Block,27,34,39,29,16,6);
        BlockAt(Enamel,18,34,44,7,9,4);
        BlockAt(Pan,35,34,44,7,9,4);
        Stripe(Alloy,15.8,34,20.2,34,48.5,1.3);
        Stripe(Alloy,18,31.9,18,36.1,48.5,1.3);
        Stripe(Alloy,35,31.9,35,36.1,48.5,1.3);
        Cap(Rubber,56,35,0,7,40);Cap(Caution,56,35,39.,5.8,6.);
        Stripe(Pan,56,32,56,38,45.4,1.6);
        BlockAt(Alloy,68,-35,1,19,14,33);
        Cap(Pan,69,-35,33,4.,6.);
        Cap(Caution,69,-35,38.,3.4,4.);
        // Bent intake and return lines, with the ends buried in the housings.
        Hose(Rubber,R*1.55,{P(64,0,54),P(72,0,54),P(77,-5,52),P(77,-20,42),P(71,-27,34),P(68,-31,30)});
        Hose(Enamel,R*1.05,{P(56,35,33),P(66,35,33),P(74,31,27),P(78,22,25),P(84,20,20)});
        Hose(Rubber,R*1.19,{P(22,-30,37),P(18,-22,46),P(13,-15,49),P(13,-6,50),P(22,0,49)});
        Hose(Rubber,R*.84,{P(34,35,39),P(43,38,43),P(51,37,29),P(57,35,22)});
        // Release catch recessed into the upper radiator rail.
        BlockAt(Rubber,92,0,32,9,16,16);
        BlockAt(Alloy,91,0,47,6,11,3);
        BlockAt(Pan,91,0,49.,3,7,2.);
    }

    void Install(UProceduralMeshComponent& Out,ECRVehicleKind Kind)
    {
        UMaterialInterface* BaseMat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype"));
        const FLinearColor Accents[]={{.64f,.072f,.025f},{.026f,.31f,.40f},{.49f,.095f,.023f},{.09f,.18f,.43f},{.46f,.028f,.086f}};
        const FLinearColor Color[]={{.022f,.028f,.042f},{.048f,.057f,.078f},{.16f,.19f,.24f},{.46f,.52f,.59f},
            Kind==ECRVehicleKind::Muscle?Accents[0]:Kind==ECRVehicleKind::Armored?Accents[4]:Accents[int32(Kind)%5],
            {.98f,.54f,.045f}};
        for(int I=0;I<Count;++I)
        {
            Parts[I].Apply(Out,I);
            if(BaseMat)
            {
                auto* MID=Cast<UMaterialInstanceDynamic>(Out.GetMaterial(I));
                if(!MID)MID=Out.CreateDynamicMaterialInstance(I,BaseMat);
                if(MID)MID->SetVectorParameterValue(TEXT("Color"),Color[I]);
            }
        }
        Out.SetCastShadow(false);
    }
};

void BuildEngine(UProceduralMeshComponent& Out,const FBox& Body,const FBox& Hood,
    ECRVehicleKind Kind,bool Separate,const CRBonnetCuts::FCut* Cut)
{
    const FVector Mid=Body.GetCenter(),Half=Body.GetExtent();
    double X0=Hood.Min.X-3.,X1=Hood.Max.X+2.;
    double HalfWidth=Hood.GetExtent().Y+2.;
    double Bottom=FMath::Max(Body.Min.Z+6.,Hood.Min.Z-22.);
    double Crown=Hood.Min.Z+(Kind==ECRVehicleKind::Muscle?14.:18.);
    if(!Separate)
    {
        const bool Kart=Kind==ECRVehicleKind::Klin;
        X0=Mid.X+.24*Half.X;
        X1=Mid.X+(Kart?.77:.82)*Half.X;
        HalfWidth=(Kart?.245:.53)*Half.Y;
        Bottom=Body.Min.Z+Half.Z*(Kart?.095:.18);
        Crown=Body.Min.Z+Half.Z*(Kart?.43:.69);
        if(Kind==ECRVehicleKind::BlackOrangeMuscle43)
        {
            // Clearance below the unusually low wedge at full compression.
            X1=Mid.X+.71*Half.X;
            Crown=Body.Min.Z+.43*Half.Z;
        }
    }
    FEngineKit Kit;
    if(Cut)
    {
        // The bumper can fold back by 18 cm. Keep the radiator behind
        // the recessed shoulders, even on a pointed nose or a swept cowl.
        const double Span=Cut->Front-Cut->Rear;
        X0=Cut->Rear+FMath::Min(6.,Span*.045);
        X1=Cut->Front-FMath::Min(24.,Span*.19);
        HalfWidth=Cut->RearWidth*.88;
        Kit.NoseScale=Cut->FrontWidth*.88/HalfWidth;
        Bottom=FMath::Max(Body.Min.Z+4.,Cut->FrontZ-31.);
        Crown=Bottom+(Cut->Skin((X0+X1)*.5)-Bottom-10.)/.72;
    }
    const bool ArmoredNose=Separate&&Kind==ECRVehicleKind::Armored;
    const bool Van=Separate&&Kind==ECRVehicleKind::Rocket;
    if(Van)
    {
        // On the snub van the upper intake stays on the cab. The opening
        // faces forward above the bumper, exposing the radiator end-on.
        X0=140.;X1=204.;HalfWidth=48.;Bottom=36.;Crown=104.;
        Kit.NoseScale=.94;
    }
    if(ArmoredNose)
    {
        X0=105.;X1=173.;HalfWidth=41.;Bottom=6.;Crown=62.;
        Kit.NoseScale=.92;
    }
    if(Separate&&Kind==ECRVehicleKind::Muscle)
    { X0=84.;X1=187.;HalfWidth=84.;Crown=49.; }
    const double Height=FMath::Max(8.,Crown-Bottom);
    Kit.Base=FVector(X0,Cut||Separate?0.:Hood.GetCenter().Y,Bottom);
    Kit.Unit=FVector((X1-X0)*.01,HalfWidth*.02,Height*.01);
    if(Cut)
        Kit.Tray((Cut->Skin(X0)-Bottom-12.)/Kit.Unit.Z,(Cut->Skin(X1)-Bottom-11.)/Kit.Unit.Z);
    else Kit.Tray(Separate?109.:92.,Van?88.:(ArmoredNose?54.:(Separate?64.:56.)));
    if(Cut&&Kind==ECRVehicleKind::BlackOrangeMuscle)
    {
        // Onyx has single-sided front wings. Close the wheel wells up to
        // their inner folds without widening the radiator or the moving lid.
        auto& Liner=Kit.Parts[FEngineKit::Pan];
        for(double Side:{-1.,1.})
        {
            const FVector A(59.,71.*Side,7.5),B(197.,72.*Side,-1.);
            const FVector C(B.X,B.Y,Bottom),D(A.X,A.Y,Bottom);
            const FVector Rear=Kit.P(0.,49.*Side,0.);
            const FVector Nose=Kit.P(100.,49.*Side,0.);
            Liner.Both({A,B,C,D});
            // Return the lip underneath the painted wing. Overlap the
            // sheet so a grazing view cannot see daylight through the seam.
            const FVector Fold(0.,15.*Side,-4.);
            Liner.Both({A,A+Fold,B+Fold,B});
            // End the return over the headlamp bucket, behind the grille.
            Liner.Both({FVector(189.,55.*Side,-3.),FVector(189.,79.*Side,-4.),
                FVector(204.,79.*Side,-4.),FVector(204.,55.*Side,-3.)});
            Liner.Both({B+Fold+FVector(-8.,0,0),C+Fold+FVector(-8.,0,0),C,B});
            Liner.Both({A,D,D+Fold,A+Fold});
            Liner.Both({D,C,Nose,Rear});
            Liner.Both({A,Rear+FVector(0,0,Cut->Skin(X0)-Bottom-13.),Rear,D});
            Liner.Both({B,C,Nose,Nose+FVector(0,0,Cut->Skin(X1)-Bottom-12.)});
        }
        Liner.Both({FVector(59.,-71.,7.5),FVector(59.,71.,7.5),FVector(59.,71.,Bottom),FVector(59.,-71.,Bottom)});
        Liner.Both({FVector(43.,-74.,6.),FVector(43.,74.,6.),FVector(70.,74.,8.5),FVector(70.,-74.,8.5)});
    }
    Kit.Components(Kind);
    if(Van)
    {
        for(int I=0;I<6;++I)
        {
            const double Z=62.+4.*I;
            Kit.Parts[I==5?FEngineKit::Alloy:FEngineKit::Block].Face({
                Kit.P(101.5,-36.,Z),Kit.P(101.5,-36.,Z+1.8),
                Kit.P(101.5,36.,Z+1.8),Kit.P(101.5,36.,Z)});
        }
        for(int Side:{-1,1})
            Kit.BlockAt(FEngineKit::Rubber,100.5,Side*32.,60.,3.,4.,26.);
    }
    Kit.Install(Out,Kind);
}

#include "CRBayLiner.inl"

void UpdateEngine(ACRVehicle& Car)
{
    const auto* Cut=UpdateLift(Car);
    UProceduralMeshComponent* Current=Car.FindComponentByTag<UProceduralMeshComponent>(EngineTag);
    auto Hide=[Current](){if(Current&&Current->IsVisible())Current->SetVisibility(false);};
    if(Car.bBombShattered||Car.IsPhasing()||!CRMovingFleet::IsSelectable(int32(Car.Kind))||
        !Car.HasMechanicalModel()||!Car.MechanicalParts[0]||!Car.MechanicalParts[0]->GetStaticMesh())
    {
        Hide();return;
    }
    // Compute the fit from the original mesh even when the detached-parts
    // core is currently visible. Suspension, pitch and wheel motion stay local.
    UStaticMeshComponent* Original=Car.MechanicalParts[0].Get();
    const auto* Layout=CRFleetPanels::Find(Car.Kind);
    const FBox Body=Original->GetStaticMesh()->GetBoundingBox().ShiftBy(Original->GetRelativeLocation());
    const FBox Opening=Layout&&Layout->Parts[2].Path?Layout->Parts[2].Box:FBox(ForceInit);
    const bool Separate=Opening.IsValid&&Opening.GetCenter().X>0.&&
        Opening.GetSize().X>35.&&Opening.GetSize().Y>35.;
    const FBox Hood=Separate?Opening:FBox(
        Body.GetCenter()+Body.GetExtent()*FVector(.38,-.68,-.06),
        Body.GetCenter()+Body.GetExtent()*FVector(.94,.68,.62));
    const bool Lifted=Separate&&Car.PanelWear.IsValidIndex(2)&&Car.PanelWear[2]>0;
    const bool Missing=Separate?Car.IsPanelDetached(2):CRBonnetResponse::Lost(Car);
    const bool NeedsBacking=Missing||Cut||Lifted||Car.IsPanelDetached(0)||Car.Dents.ContainsByPredicate([&](const FCRDent& D){
        return D.Point.X>=Hood.Min.X-12.&&D.Point.Z>Body.Min.Z+4.;
    });
    if(!NeedsBacking){Hide();return;}
    auto* Core=Car.FleetPanels.IsValidIndex(7)?Car.FleetPanels[7].Get():nullptr;
    auto* Shell=Core&&Core->GetVisibleFlag()&&Core->GetStaticMesh()?Core:Original;
    if(!Cut&&!Shell->IsVisible()){Hide();return;}
    auto* Bay=Current&&Current->GetAttachParent()==Shell?Current:GetOrCreateSurface(Car,*Shell,EngineTag);
    const FName Source(*(Cut?Cut->Asset(false):Shell->GetStaticMesh()->GetPathName()));
    if(Bay->ComponentTags.Num()<2||Bay->ComponentTags[1]!=Source)
    {
        Bay->ClearAllMeshSections();
        Bay->ComponentTags.SetNum(1);
        Bay->ComponentTags.Add(Source);
        Bay->SetRelativeTransform(FTransform::Identity);
        const FVector Origin=Shell->GetRelativeLocation();
        BuildEngine(*Bay,Body.ShiftBy(-Origin),Hood.ShiftBy(-Origin),Car.Kind,Separate,Cut);
    }
    const auto* Outline=Separate?CRBonnetCuts::FindTrim(int32(Car.Kind)):CRBonnetCuts::Find(int32(Car.Kind));
    SealEngineCut(*Bay,*Shell,Missing?Outline:nullptr,Body.ShiftBy(-Shell->GetRelativeLocation()));
    if(Bay->bHiddenInGame)Bay->SetHiddenInGame(false,false);
    if(!Bay->IsVisible())Bay->SetVisibility(true);
}
