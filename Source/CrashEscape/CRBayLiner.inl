// The engine itself is deliberately recessed under the crush zone. After
// the lid has left, seal the annulus between the painted cut and that tray.
// The same procedural component owns the liner, including phase visibility.
void SealEngineCut(UProceduralMeshComponent& Out,const UStaticMeshComponent& Shell,
    const CRBonnetCuts::FCut* Cut,const FBox& Bounds)
{
    constexpr int32 Index=FEngineKit::Count;
    auto* Old=Out.GetProcMeshSection(Index);
    if(!Cut||Cut->Trace.Num()<3)
    {
        if(Old&&Old->bSectionVisible)Out.SetMeshSectionVisible(Index,false);
        return;
    }
    const auto* Floor=Out.GetProcMeshSection(FEngineKit::Pan);
    if(!Floor||!Floor->SectionLocalBox.IsValid)return;
    const auto& Data=Shell.GetCustomPrimitiveData().Data;
    // Keep the liner seated while the nose folds and springs back. The
    // shell's four material displacements are already in this same frame.
    // Avoid rebuilding an unchanged section on panel/phase refreshes.
    if(Old&&!Old->ProcIndexBuffer.IsEmpty()&&Out.GetCustomPrimitiveData().Data==Data)
    {
        if(!Old->bSectionVisible)Out.SetMeshSectionVisible(Index,true);
        return;
    }
    if(!Data.IsEmpty())Out.SetCustomPrimitiveDataFloatArray(0,Data);
    const auto Skin=[&](FVector P)
    {
        FVector Offset=FVector::ZeroVector;
        double Weight=0.;
        for(int32 I=0;I+7<FMath::Min(32,Data.Num());I+=8)
        {
            if(Data[I+3]<=.01f)continue;
            const FVector Q=(P-FVector(Data[I],Data[I+1],Data[I+2]))/Data[I+3];
            const double W=FMath::Square(FMath::Max(0.,1.-Q.SizeSquared()));
            // The outer overlap absorbs the fine crease bevel. Synthetic
            // counter-folds have no paint gain and use the full radial pull.
            const double K=Data[I+7]>0.f?1.-.18*FMath::SmoothStep(.04,.77,Q.SizeSquared()):1.;
            Offset+=FVector(Data[I+4],Data[I+5],Data[I+6])*(W*K);
            Weight+=W;
        }
        return P+Offset/FMath::Max(1.,Weight);
    };
    const bool Cage=Cut->Kind==int32(ECRVehicleKind::Klin);
    const double Bottom=FMath::Max(Bounds.Min.Z+1.5,Floor->SectionLocalBox.Min.Z-2.);
    const FVector Centre((Cut->Rear+Cut->Front)*.5,0.,Bottom);
    const int32 Last=Cut->Trace.Num()-1;
    struct FEdge {FVector Foot,Rim,Return;};
    auto Edge=[&](int32 I)
    {
        const auto Point=Cut->Trace[I>Last?2*Last-I:I];
        const double X=Point.X,Y=I>Last?-Point.Y:Point.Y;
        const double Z=FMath::Max(Cut->Floor(X),Cut->Skin(X));
        const FVector Along=(FVector(X,Y,Z)-Centre).GetSafeNormal2D();
        const double Nose=FMath::SmoothStep(.74,.97,Cut->Along(X));
        const double Width=Cage?3.5:9.+3.*FMath::Abs(Along.Y);
        const double Inset=1.6+Nose*3.;
        // The three detachable panels have their own pivots. Their fixed
        // core and all nineteen gap traces are already in shell coordinates.
        const FVector Rim=Skin(FVector(X,Y,Z-(Cage?2.:3.5))-Along*Inset);
        FVector Fold=Rim+Along*Width;
        Fold.X=FMath::Min(Fold.X,Rim.X+FMath::Lerp(Width,2.,Nose));
        Fold.Z-=Width*.59+Nose*2.;
        const FVector Base=Rim-Along*(Cage?1.:2.5);
        // Share every edge of the inner basin, especially the two centre
        // points. A separate underside closes oblique views from below.
        return FEdge{FVector(Base.X,Base.Y,FMath::Min(Bottom,Rim.Z-4.)),Rim,Fold};
    };
    FSurface S;
    const FEdge First=Edge(0);
    FEdge A=First;
    for(int32 I=1;I<=2*Last;++I)
    {
        const FEdge B=I==2*Last?First:Edge(I);
        S.Both({Centre,A.Foot,B.Foot});
        S.Both({A.Foot,A.Rim,B.Rim});S.Both({A.Foot,B.Rim,B.Foot});
        S.Both({A.Rim,A.Return,B.Return});S.Both({A.Rim,B.Return,B.Rim});
        A=B;
    }
    if(Old&&Old->ProcVertexBuffer.Num()==S.Vertices.Num())
    {
        Out.UpdateMeshSection(Index,S.Vertices,S.Normals,TArray<FVector2D>(),TArray<FColor>(),TArray<FProcMeshTangent>());
        if(!Old->bSectionVisible)Out.SetMeshSectionVisible(Index,true);
    }
    else S.Apply(Out,Index);
    if(Out.GetMaterial(Index)!=Out.GetMaterial(FEngineKit::Pan))
        Out.SetMaterial(Index,Out.GetMaterial(FEngineKit::Pan));
}
