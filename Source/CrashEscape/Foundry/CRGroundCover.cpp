#include "CRGroundCover.h"
#include "CRTrackFork.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"
#include "ProceduralMeshComponent.h"
#include "Components/InstancedSkinnedMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#if WITH_EDITOR
#include "SkinnedAssetCompiler.h"
#endif
#include "CRDaisies.inl"

FCRGroundCover::FCRGroundCover(ECourse Course)
    : Track(Course==ECourse::River),Stream(754031+int32(Course)*131)
{
    Track.Polar=Course==ECourse::Port;
}

void FCRGroundCover::Scatter(const FProcMeshSection& Terrain,double XYScale)
{
    if(!FApp::CanEverRender())return;
    const auto& Id=Terrain.ProcIndexBuffer;
    const auto& Vert=Terrain.ProcVertexBuffer;
    const FVector Scale(XYScale,XYScale,1.);
    const double Length=Track.Length();
    const auto Next=[this](){return double(Stream.GetFraction());};
    for(int32 I=0;I+2<Id.Num();I+=3)
    {
        const FVector A=Vert[Id[I]].Position*Scale;
        const FVector AB=Vert[Id[I+1]].Position*Scale-A;
        const FVector AC=Vert[Id[I+2]].Position*Scale-A;
        FVector N=AC^AB;
        // The coastal slope grids have opposite winding. Only use the
        // upward-facing part of a terrain patch, never a wall or skirt.
        if(Track.Polar&&N.Z<0.)N=-N;
        if(N.Z<950.||N.Z*N.Z<.53*N.SizeSquared())continue;
        const double Area=.00005*N.Z;
        N.Normalize();
        const FVector Mid=A+(AB+AC)/3.;
        double Side=0.;
        const double Station=Track.Project(Mid,Side);
        const double Distance=FMath::Abs(Side);
        const double T=Station/Length;
        if(!Track.Polar&&!Track.River&&N.Z>.755&&Area>1.3)
        {
            // The old cut mask spans both tarmac and the entire bank beyond
            // the bypass. The outer road edge never extends beyond 25 m.
            const bool Outer=(T>.365&&T<.509&&Side>3710.&&Side<6950.);
            const bool Glen=(T>.075&&T<.181&&Distance>2810.&&Distance<7630.);
            const bool North=T>.548&&T<.604&&Side<-1880.&&Side>-6000.;
            const double Rise=Mid.Z-Track.Point(Station).Z;
            if((Outer||Glen||North)&&Rise>-390.&&Rise<2290.)
            {
                const double Drift=.48+.31*FMath::Cos(.0047*Mid.Y-.0012*Mid.X)+.21*FMath::Sin(.0024*Mid.X+.0025*Mid.Y);
                FRandomStream Bank(int32(GetTypeHash(Mid)^0x394ad45cu));
                const int32 Count=FMath::Min(15,FMath::FloorToInt(Area*(.019+.175*Drift*Drift)+Bank.GetFraction()));
                for(int32 J=0;J<Count;++J)
                {
                    const double U=FMath::Sqrt((J+double(Bank.GetFraction()))/Count);
                    const double V=Bank.GetFraction();
                    const FVector Pt=A+(AB*(1.-V)+AC*V)*U;
                    const double Span=275.+171.*Bank.GetFraction();
                    const double Phase=Bank.GetFraction()*UE_DOUBLE_TWO_PI;
                    if(J==0&&Drift>.35&&Bank.GetFraction()<.61)
                        MeadowBed(Pt,128.+117.*Bank.GetFraction(),Phase,false);
                    MeadowBed(Pt,Span,Phase,true);
                }
            }
        }
        if(Track.Polar)
        {
            // Bare stones only in narrow wind-scoured patches. Leave the
            // avalanche chute, the ice lane and upper snowfield undisturbed.
            if(Distance>2260.||Mid.Z<55.||FMath::Abs(T-.496)<.035)continue;
        }
        else if(Track.River)
        {
            if(Distance>3450.||Mid.Z<80.||Mid.Z>Track.Point(Station).Z+1410.)continue;
            if(T>.656&&T<.849&&Side<0.)continue;
        }
        else
        {
            // Match the meadow exclusions used by the existing wildflowers.
            if(Distance>4700.||T<.074||T>.916||(T>.193&&T<.326)||(T>.393&&T<.548)||
                (T>.614&&T<.709)||(T>.787&&T<.876)||(T>.54&&T<.61&&Side>0.))continue;
            const double Height=Mid.Z-Track.Point(Station).Z;
            if(Height< -445.||Height>1280.)continue;
        }

        // Grow in drifts, with sparse toes and thick islands of longer blades.
        // Generate exactly on the final triangles, after the meadow has been
        // subdivided, rather than interpolating a coarser height field.
        const double Patch=.5+.3*FMath::Sin(.0024*Mid.X+.0068*Mid.Y)+.2*FMath::Cos(.011*Mid.X-.0037*Mid.Y);
        const bool Orchard=!Track.Polar&&!Track.River&&FVector::DistSquared2D(Mid,FVector(-22650.,-15910.,470.))<FMath::Square(2960.);
        const double Rate=Track.Polar?.29:(Orchard?4.7:Distance<2320.?.93:Distance<3100.?.39:.10);
        const int32 Count=FMath::Min(Orchard?170:26,FMath::FloorToInt32(Area*Rate*(Orchard?.68+.84*Patch:.1+1.25*Patch)+Next()));
        // A second, low layer fills the coarse triangle gaps along the
        // verge. Keep all existing flower, willow and gravel seeds intact.
        // Taper towards the forest, leaving the central meadow as authored.
        const bool Skirt=!Track.Polar&&!Orchard&&Distance<2760.&&Distance>1150.&&N.Z>.77;
        if(!Count&&!Skirt)continue;
        const FQuat Tilt=FQuat::FindBetweenNormals(FVector::UpVector,N);
        if(Skirt)
        {
            FRandomStream Margin(int32(GetTypeHash(Mid)&0x7fffffffu));
            const double Target=(1.03+.34*Patch)*(1.-.84*FMath::SmoothStep(1890.,2760.,Distance));
            const int32 Infill=FMath::Clamp(FMath::FloorToInt32(Area*Target+Margin.GetFraction())-Count,0,36);
            for(int32 J=0;J<Infill;++J)
            {
                // Stratify the longer barycentric dimension to avoid
                // repeatedly landing in the same corner on the broad slopes.
                const double U=FMath::Sqrt((J+double(Margin.GetFraction()))/Infill);
                const double V=Margin.GetFraction();
                const FVector P=A+(AB*(1.-V)+AC*V)*U;
                double Lane=0.;
                const double Along=Track.Project(P,Lane);
                const double D=FMath::Abs(Lane);
                const double Fraction=Along/Length;
                if(D<1470.||D>2760.||CRTrackFork::Opening(false,Track.River,Fraction,Length)*Lane>0.)continue;
                if(Track.River)
                {
                    if(P.Z<80.||P.Z>Track.Point(Along).Z+1410.||(Fraction>.656&&Fraction<.849&&Lane<0.))continue;
                }
                else
                {
                    const double Delta=P.Z-Track.Point(Along).Z;
                    if(Delta< -445.||Delta>1280.||Fraction<.074||Fraction>.916||
                        (Fraction>.193&&Fraction<.326)||(Fraction>.393&&Fraction<.548)||
                        (Fraction>.614&&Fraction<.709)||(Fraction>.787&&Fraction<.876)||
                        (Fraction>.54&&Fraction<.61&&Lane>0.))continue;
                }
                const double Edge=FMath::SmoothStep(1470.,1810.,D);
                const double Width=1.13+.48*Margin.GetFraction();
                const double H=Width*(.47+.28*Edge+.23*Margin.GetFraction());
                const FQuat Rotation=Tilt*FQuat(FVector::UpVector,Margin.GetFraction()*UE_DOUBLE_TWO_PI);
                Grass[Margin.RandRange(0,2)].Emplace(Rotation,P-N*1.3,FVector(Width,Width,H));
            }
        }
        for(int32 J=0;J<Count;++J)
        {
            double U=Next(),V=Next();
            if(U+V>1.){U=1.-U;V=1.-V;}
            const FVector P=A+AB*U+AC*V;
            double Lane=0.;
            const double At=Track.Project(P,Lane)/Length;
            const double D=FMath::Abs(Lane);
            if(D<1340.||CRTrackFork::Opening(Track.Polar,Track.River,At,Length)*Lane>0.)continue;
            if((Track.Polar||Track.River)&&P.Z<60.)continue;
            // The stream for the understory is independent of the grass and
            // shingle seed, so density changes cannot move any existing clump.
            if(!Track.Polar && D>1530. && N.Z>.82)
            {
                const double Glen=FVector::DistSquared2D(P,FVector(-22120.,-15500.,0.));
                const bool Lawn=!Track.River && Glen<FMath::Square(1710.);
                const bool Close=Lawn && FVector::DistSquared2D(P,FVector(-21020.,-15010.,0.))<FMath::Square(1060.);
                const double Drift=.51+.29*FMath::Sin(.0093*P.X-.0057*P.Y)+.20*FMath::Cos(.0114*P.Y+.0019*P.X);
                const double Pick=Botany.GetFraction();
                const double Yaw=Botany.GetFraction()*UE_DOUBLE_TWO_PI;
                const double R=Botany.GetFraction();
                if(!Close && D>1920. && Drift>.48 && Pick<(Lawn?.021:Track.River?.099:.049))
                {
                    const FIntPoint Grid(FMath::FloorToInt32(P.X/301.),FMath::FloorToInt32(P.Y/301.));
                    if(!Groves.Contains(Grid))
                    {
                        Groves.Add(Grid);
                        const double H=Lawn?108.+114.*R:(D>2580.?163.+229.*R:106.+95.*R);
                        const int32 Variety=H>242.?Botany.RandRange(0,1):Botany.RandRange(2,3);
                        Shrub[Variety].Emplace(FQuat(FVector::UpVector,Yaw),P-FVector::UpVector*(H*.046),FVector(H));
                    }
                }
                else if(Drift>.58 && Pick<(Lawn?.155:.107))
                {
                    const double H=(Close?32.:44.)+(Lawn?40.:33.)*R;
                    Bloom[Botany.RandRange(0,7)].Emplace(FQuat::Slerp(FQuat::Identity,Tilt,.42)*FQuat(FVector::UpVector,Yaw),P-N*3.,FVector(H));
                }
                else if(Pick>(Lawn?.921:Track.River?.946:.978) && Drift<.66)
                {
                    Daisies.Add(P-N*2.);
                    if(Lawn || R>.59)
                    {
                        // Cluster companions stay inside this triangle.
                        for(int32 L=0; L<(Lawn?3:1); ++L)
                        {
                            const FVector Target=L==0?A:L==1?A+AB:A+AC;
                            const double Separation=FVector::Distance(Target,P);
                            if(Separation>22.)Daisies.Add(P+(Target-P)*FMath::Min(.8,(16.+24.*R)/Separation)-N*2.);
                        }
                    }
                }
                else if(Pick<.41 && Patch>.32)
                {
                    const int32 K=Botany.RandRange(0,7);
                    const double S=(K==0||K==5||K==6?1.5:2.)*(.76+.55*R);
                    Herbs[K].Emplace(Tilt*FQuat(FVector::UpVector,Yaw),P-N*.68,FVector(S));
                }
            }
            const bool Stone=Track.Polar||D<1450.||Next()<(D<1700.?.44:.055);
            if(Stone)
            {
                // All four scans share a ground-level origin; the bounds
                // extend 2 cm below it. Bury loose stones a little in snow.
                if(Track.Polar&&Patch<.53)continue;
                const int32 K=Stream.RandRange(0,3);
                const double Width=.81+.71*Next();
                const FQuat Rotation=Tilt*FQuat(FVector::UpVector,Next()*UE_DOUBLE_TWO_PI);
                Shingle[K].Emplace(Rotation,P-N*(Track.Polar?1.4:.35),FVector(Width,Width,Width*(1.12+.37*Next())));
            }
            else
            {
                const double Width=(Orchard?1.12:1.04)+.61*Next();
                // Shorter edge of the clearing gives way to full-size tussocks uphill.
                const double Thinning=Orchard?FMath::SmoothStep(96.,365.,FVector::Dist2D(P,FVector(-21020.,-15010.,0.))):1.;
                const double H=Width*(.99+.43*Patch+.23*Next())*(.33+.67*Thinning);
                const FQuat Rotation=Tilt*FQuat(FVector::UpVector,Next()*UE_DOUBLE_TWO_PI);
                const int32 Species=Stream.RandRange(0,2);
                // Beyond the first bank retain larger, widely spaced tussocks.
                // Discard only grass, after consuming the original random draws.
                const double Far=Orchard?0.:FMath::SmoothStep(2350.,3300.,D);
                if(Far>0. && double(GetTypeHash(P)&65535u)<Far*29491.)continue;
                const double Spread=Width*(1.+.18*Far);
                Grass[Species].Emplace(Rotation,P-N*1.6,FVector(Spread,Spread,H));
            }
        }
    }
}

// Only use surveyed shelf locations for the rock gardens. The river
// benches lie outside the regular roadside scatter mask.
bool FCRGroundCover::Ledge(const FVector& P,double Height,double Phase)
{
    if(!FApp::CanEverRender()||!USkinnedMeshComponent::ShouldRenderNaniteSkinnedMeshes())return false;
    const int32 K=Height>=187.?(Phase>0. && FMath::Cos(Phase)>.1?0:1):(FMath::Sin(Phase)>.0?2:3);
    const double H=FMath::Clamp(Height,65.,468.);
    double Side=0.;
    const double Station=Track.Project(P,Side);
    if(FVector::Dist2D(P,Track.Point(Station))<1230.+H*.56)return false;
    Shrub[K].Emplace(FQuat(FVector::UpVector,Phase),P-FVector::UpVector*(.104*H),FVector(H*.92,H*.92,H));
    return true;
}

// Resample the old meadow cards at their ground edge. These plants
// share the existing scan batches and never participate in physics.
void FCRGroundCover::MeadowBed(const FVector& P,double Span,double Phase,bool GrassBed)
{
    double Side=0.;
    const double At=Track.Project(P,Side);
    const double D=FMath::Abs(Side);
    if(D<1560.||D>12700.)return;
    if(CRTrackFork::Opening(false,false,At/Track.Length(),Track.Length())*Side>0. && D<3630.)return;
    if(P.Z<Track.Point(At).Z-920.||P.Z>Track.Point(At).Z+3190.)return;
    const bool Lawn=FVector::DistSquared2D(P,FVector(-22120.,-15500.,0.))<FMath::Square(1710.);
    if(Lawn)return;
    const double S=.5+.5*FMath::Sin(Phase*3.47);
    if(!GrassBed)
    {
        const FIntPoint Grid(FMath::FloorToInt32(P.X/301.),FMath::FloorToInt32(P.Y/301.));
        if(Groves.Contains(Grid))return;
        if(Ledge(P,FMath::Clamp(Span*(.74+.42*S),71.,D<2390.?159.:287.),Phase))Groves.Add(Grid);
        return;
    }
    const double W=FMath::Clamp(Span*.0045,1.15,2.1);
    for(int32 N=0;N<3;++N)
    {
        const double A=Phase+N*2.39996;
        const double R=N?22.*W:0.;
        const FVector Base=P+FVector(R*FMath::Cos(A),R*FMath::Sin(A),N?-13.:-7.);
        const int32 Pick=(FMath::FloorToInt(S*13.)+N)%3;
        Grass[Pick].Emplace(FQuat(FVector::UpVector,A),Base,FVector(W,W,W*(.68+.46*S)));
    }
}

void FCRGroundCover::Install(AActor* Owner)
{
    int32 Groups=0;
    auto Submit=[&](const TCHAR* Folder,const FString& Name,const TArray<FTransform>& Instances,bool IsGrass)
    {
        if(Instances.IsEmpty())return 0;
        const FString Path=FString(Folder)+Name;
        if(!FPackageName::DoesPackageExist(Path))return 0;
        auto* Mesh=LoadObject<UStaticMesh>(nullptr,*(Path+TEXT(".")+Name));
        if(!Mesh)return 0;
        auto* Batch=NewObject<UInstancedStaticMeshComponent>(Owner,NAME_None,RF_Transient);
        Batch->SetMobility(Owner->GetRootComponent()->Mobility);
        Batch->SetupAttachment(Owner->GetRootComponent());
        Batch->SetStaticMesh(Mesh);
        Batch->SetCollisionProfileName(TEXT("NoCollision"));
        Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Batch->bDisableCollision=true;
        Batch->SetGenerateOverlapEvents(false);
        Batch->SetCanEverAffectNavigation(false);
        Batch->SetCastShadow(false);
        Batch->SetReceivesDecals(false);
        Batch->bAffectDistanceFieldLighting=false;
        Batch->bAffectDynamicIndirectLighting=false;
        Batch->InstancingRandomSeed=151456+Groups;
        Batch->SetCullDistances(IsGrass?3850:3300,IsGrass?5450:4850);
        if(IsGrass)Batch->SetWorldPositionOffsetDisableDistance(2450);
        Batch->AddInstances(Instances,false,false,false);
        Batch->RegisterComponent();
        ++Groups;
        return Batch->GetInstanceCount();
    };
    int32 Tufts=0,Stones=0;
    for(int32 I=0;I<3;++I)
        Tufts+=Submit(TEXT("/Game/Fab/Megascans/Plants/Grass_Clumps_qmBr2/High/qmBr2_tier_1/StaticMeshes/"),
            FString::Printf(TEXT("SM_qmBr2_Var%c"),TCHAR('A'+I)),Grass[I],true);
    constexpr int32 Picks[]={0,4,7,12};
    for(int32 I=0;I<4;++I)
        Stones+=Submit(TEXT("/Game/Fab/Megascans/3D/Icelandic_Rock_Scatter_skoaK/High/skoaK_tier_1/StaticMeshes/"),
            FString::Printf(TEXT("skoaK_LOD0_TIER1_%03d"),Picks[I]),Shingle[I],false);
    int32 Understory=0;
    for(int32 I=0;I<8;++I)
        Understory+=Submit(TEXT("/Game/Scene_RoadsideConstruction/Assets/MS/3D_Plants/Urb_Str_Shrub_Common_Set_01/"),
            FString::Printf(TEXT("SM_Urb_Str_Shrub_Common_Set_01_%c"),TCHAR('A'+I)),Herbs[I],true);
    CRInstallDaisies(Owner,Daisies);
    int32 WillowCount=0,LavenderCount=0;
    if(!Track.Polar && USkinnedMeshComponent::ShouldRenderNaniteSkinnedMeshes())
    {
        USkeletalMesh* Meshes[12]={};
#if WITH_EDITOR
        TArray<USkinnedAsset*> Pending;
#endif
        for(int32 I=0;I<12;++I)
        {
            const FString Kind=I<4?TEXT("Shrub_Arroyo_Willow"):TEXT("Plant_Lavender");
            const FString Stem=Kind+TEXT("_01");
            const FString Name=Stem+TEXT("_")+FString::Chr(TCHAR('A'+(I<4?I:I-4)));
            const FString Path=TEXT("/Game/Megaplant_Library/")+Kind+TEXT("/")+Stem+TEXT("/")+Name;
            if(!FPackageName::DoesPackageExist(Path))continue;
            Meshes[I]=LoadObject<USkeletalMesh>(nullptr,*(Path+TEXT(".")+Name));
#if WITH_EDITOR
            if(Meshes[I])Pending.Add(Meshes[I]);
#endif
        }
#if WITH_EDITOR
        if(!Pending.IsEmpty())FSkinnedAssetCompilingManager::Get().FinishCompilation(Pending);
#endif
        for(int32 I=0;I<12;++I)
        {
            auto* Mesh=Meshes[I];
            auto& Placements=I<4?Shrub[I]:Bloom[I-4];
            if(!Mesh||Placements.IsEmpty())continue;
            const double Height=Mesh->GetBounds().GetBox().Max.Z;
            if(Height<1.)continue;
            auto* Batch=NewObject<UInstancedSkinnedMeshComponent>(Owner,NAME_None,RF_Transient);
            Batch->SetupAttachment(Owner->GetRootComponent());
            Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Batch->SetGenerateOverlapEvents(false);
            Batch->SetCanEverAffectNavigation(false);
            Batch->SetSkinnedAssetAndUpdate(Mesh);
            if(!Batch->ShouldNaniteSkin())continue;
            // Placed in the reference pose. Deform in the material only
            // while the player is close enough to resolve individual leaves.
            Batch->SetMobility(Owner->GetRootComponent()->GetMobility());
            Batch->PrimaryComponentTick.bCanEverTick=false;
            Batch->bPerBoneMotionBlur=false;
            Batch->SetWorldPositionOffsetDisableDistance(I<4?5360:2290);
            Batch->SetCastShadow(I<4);
            Batch->SetReceivesDecals(false);
            Batch->SetCullDistances(I<4?16100:4100,I<4?20700:5850);
            for(auto& T:Placements)T.SetScale3D(T.GetScale3D()/Height);
            TArray<int32> RestPose;
            RestPose.AddZeroed(Placements.Num());
            Batch->AddInstances(Placements,RestPose,false);
            Batch->RegisterComponent();
            (I<4?WillowCount:LavenderCount)+=Placements.Num();
            ++Groups;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Course thickets: %d willow, %d lavender, %d herbs"),WillowCount,LavenderCount,Understory);
    UE_LOG(LogTemp,Display,TEXT("Course ground cover: %d grass clumps, %d gravel patches, %d groups"),Tufts,Stones,Groups);
}
