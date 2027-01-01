#include "CRFoundryScenery.h"
#include "CRNorwaySpruce.h"
#include "CRGroundCover.h"
#include "Components/SkinnedMeshComponent.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"
#include "CRMountainUV.h"
#include "CRFoundryRoad.h"
#include "CRFoundryRoadside.h"
#include "CRFoundryCascade.h"
#include "CoreMinimal.h"
#include "Components/PointLightComponent.h"
#include "Engine/Texture2D.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/MemoryReader.h"

namespace CRFoundryScenery
{
namespace Detail
{
    // The roller gallery has 12 bays. Pool the roof light every other
    // truss to keep shaded vehicles legible without extra shadow passes.
    void LightGallery(AActor* Owner)
    {
        constexpr int32 Bays=12;
        const double Start=.639*CRFoundryRoad::Length();
        const double Pitch=(.708*CRFoundryRoad::Length()-Start)/Bays;
        for(int32 Bay=0;Bay<=Bays;Bay+=2)
        {
            const FName ID(*FString::Printf(TEXT("FP_Gallery_%02d"),Bay));
            auto* Lamp=NewObject<UPointLightComponent>(Owner,ID,RF_Transient);
            Lamp->SetMobility(EComponentMobility::Movable);
            Lamp->SetupAttachment(Owner->GetRootComponent());
            Lamp->SetRelativeLocation(CRFoundryRoad::Point(Start+Bay*Pitch,0.,840.));
            Lamp->SetUseInverseSquaredFalloff(false);
            Lamp->SetIntensity(1.7f);
            Lamp->SetLightFalloffExponent(2.f);
            Lamp->SetAttenuationRadius(2250.f);
            Lamp->SetLightColor(FLinearColor(1.f,.82f,.62f));
            Lamp->SetSpecularScale(.2f);
            Lamp->SetCastShadows(false);
            Lamp->RegisterComponent();
        }
    }

    // Baked chunks contain vertices in UE centimetres. The winding order is
    // preserved when mapping the source right-handed (-Z,X,Y) frame into UE.
    // 12-byte position, 8-byte UV, 6-byte packed normal, 4 RGBA bytes, pad.
    struct FPackedVertex
    {
        float X,Y,Z,U,V;
        int16 NX,NY,NZ;
        uint8 R,G,B,A;
        uint16 Reserved;
    };
    static_assert(sizeof(FPackedVertex)==32);

    bool ReadName(FMemoryReader& Reader, int32 Width, FString& Out)
    {
        ANSICHAR Word[25]={};
        if(Width>24||Reader.TotalSize()-Reader.Tell()<Width)return false;
        Reader.Serialize(Word,Width);
        for(int32 I=0;I<Width&&Word[I]!=0;++I)
            if(!FChar::IsAlnum(Word[I])&&Word[I]!='_')return false;
        Out=ANSI_TO_TCHAR(Word);
        return true;
    }

    struct FPalettes
    {
        TMap<FString,UMaterialInterface*> Instances;
        UMaterialInterface* Get(const FString& Kind,const FString& Name,AActor* Owner)
        {
            const FString ID=Kind+TEXT("_")+Name;
            if(UMaterialInterface** Found=Instances.Find(ID))return *Found;
            // FP01 packs terrain and props by atlas. Keep its original keys for
            // mesh construction, but shade each atlas according to its surface.
            const TCHAR* Asset=*Kind;
            if(Kind==TEXT("Leaves"))Asset=TEXT("CircuitLeaves");
            else if(Kind==TEXT("Surface"))
            {
                if(Name==TEXT("T_Plate_10"))Asset=TEXT("CircuitRock"); // cobbles and talus, soil gets Woodland below
                else if(Name==TEXT("T_Plate_25")||Name==TEXT("T_Plate_28")||Name==TEXT("T_Plate_37"))
                    Asset=TEXT("CourseConcrete"); // walls, masonry and pier skins
                else if(Name==TEXT("T_Plate_21")||Name==TEXT("T_Plate_22")||Name==TEXT("T_Plate_23")||Name==TEXT("T_Plate_38"))
                    Asset=TEXT("CourseSteel"); // pipes, rolled panels and tanks
                else Asset=TEXT("CourseSurface");
            }
            else if(Kind==TEXT("Decal"))
            {
                if(Name==TEXT("T_Plate_27")||Name==TEXT("T_Plate_24"))Asset=TEXT("CircuitGlass");
                else if(Name==TEXT("T_Plate_19")||Name==TEXT("T_Plate_26")||
                        Name==TEXT("T_Plate_33")||Name==TEXT("T_Plate_34")||
                        Name==TEXT("T_Plate_35")||Name==TEXT("T_Plate_36"))Asset=TEXT("CourseSteel");
            }
            const FString Path=FString::Printf(TEXT("/Game/Foundry/Scenery/M_%s.M_%s"),Asset,Asset);
            auto* Base=LoadObject<UMaterialInterface>(nullptr,*Path);
            if(!Base)return nullptr;
            UMaterialInterface* Output=Base;
            if(!Name.IsEmpty()&&Name!=TEXT("T_White"))
            {
                const FString TexPath=FString::Printf(TEXT("/Game/Foundry/Scenery/%s.%s"),*Name,*Name);
                auto* Tex=LoadObject<UTexture2D>(nullptr,*TexPath);
                if(Tex)
                {
                    auto* Instance=UMaterialInstanceDynamic::Create(Base,Owner);
                    Instance->SetTextureParameterValue(TEXT("BaseMap"),Tex);
                    Output=Instance;
                }
            }
            Instances.Add(ID,Output);
            return Output;
        }
    };

    #include "CRPassDetail.inl"

    // The FP01 export contains a second, taller rail and its reflectors.
    // These are the exact linear vertex paints of its two rolled strips,
    // clamps and marker inserts. Leave the concrete pad and markings alone.
    static bool IsBakedRail(uint32 Ink,bool Marker)
    {
        if(Marker)return Ink==0xff6904||Ink==0xc48230;
        switch(Ink)
        {
            case 0x090f19:case 0x182233:case 0x476377:case 0x1d2a3f:
            case 0x556479:case 0x070a16:case 0x10172d:case 0x516973:
            case 0x7d9aa8:case 0x344250:case 0x040911:case 0x060913:
            case 0x0d1a31:case 0x3e526d:case 0x869297:case 0x405869:
            case 0x0e1624:case 0x080e19:case 0x0d172b:case 0x080a12:
            case 0x05060d:case 0x0c101c:case 0x958872:case 0x6f5a55:return true;
            default:return false;
        }
    }

    // The start line shares one FP01 buffer with the spectators' stand.
    // Replace both knees, the centre truss, five lamp housings, the lenses
    // and their baked glow together. The original concrete feet stay put.
    void ClearStartFrame(FProcMeshSection& Section,bool Stripe)
    {
        const auto& Box=Section.SectionLocalBox;
        if(Box.Min.X> -12850.||Box.Max.X< -15250.||Box.Min.Y>675.||Box.Max.Y<285.)return;
        const auto& V=Section.ProcVertexBuffer;
        auto& Id=Section.ProcIndexBuffer;
        int32 Out=0;
        for(int I=0;I+2<Id.Num();I+=3)
        {
            auto Inside=[&](uint32 J){
                const auto& P=V[J].Position;
                return FMath::Abs(P.X+14050.)<1190.&&P.Y>285.&&P.Y<675.&&P.Z>(Stripe?749.:716.)&&P.Z<1535.;
            };
            const auto C=V[Id[I]].Color;
            if((Stripe||C.R!=0x86||C.G!=0x6b||C.B!=0x56)&&Inside(Id[I])&&Inside(Id[I+1])&&Inside(Id[I+2]))continue;
            for(int J=0;J<3;++J)Id[Out++]=Id[I+J];
        }
        Id.SetNum(Out,EAllowShrinking::No);
    }

    void RetireOldSteel(FProcMeshSection& Section,bool Marker)
    {
        // The fork clearance cut removed portions of gate 02, including
        // the header. Replace only this gate's surviving steel and lights.
        const FVector Gate=CRFoundryRoad::Point(CRFoundryRoad::Length()*.48);
        const FVector Scale(CRFoundryRoadside::PlanScale,CRFoundryRoadside::PlanScale,1.);
        auto& V=Section.ProcVertexBuffer;
        auto& Ids=Section.ProcIndexBuffer;
        TArray<int32> Map;
        Map.Init(INDEX_NONE,V.Num());
        for(int I=0;I<V.Num();++I)
        {
            const FColor Col=V[I].Color;
            const uint32 C=(uint32(Col.R)<<16)|(uint32(Col.G)<<8)|Col.B;
            const bool Frame=Marker?(C==0xff9a20||C==0xffd876):(C==0x080810||C==0x02354d);
            // Old inspection platforms, diagonal stays and studs were welded
            // to the narrow steel towers now covered by the concrete piers.
            if(!Marker&&(C==0x050915||C==0x0f172d||C==0x253e5a||C==0x392024||C==0xa85d33))
            {
                const FVector At=V[I].Position*Scale;
                if(At.X< -4500.&&At.X> -17800.&&At.Y>18700.&&At.Y<31700.&&At.Z<160.)
                    Map[I]=-2;
            }
            if(IsBakedRail(C,Marker)||(Frame&&FVector::DistSquared2D(V[I].Position*Scale,Gate)<1550.*1550.))
                Map[I]=-2;
        }
        int Out=0;
        for(int I=0;I<Ids.Num();I+=3)
        {
            if(Map[Ids[I]]==-2&&Map[Ids[I+1]]==-2&&Map[Ids[I+2]]==-2)continue;
            for(int J=0;J<3;++J)
            {
                const uint32 K=Ids[I+J];
                Ids[Out++]=K;Map[K]=0;
            }
        }
        Ids.SetNum(Out,EAllowShrinking::No);
        int Used=0;
        Section.SectionLocalBox.Init();
        for(int I=0;I<V.Num();++I)if(Map[I]==0)
        {
            Map[I]=Used;
            if(Used!=I)V[Used]=V[I];
            Section.SectionLocalBox+=V[Used++].Position;
        }
        V.SetNum(Used,EAllowShrinking::No);
        for(auto& K:Ids)K=Map[K];
    }

    // One shared midpoint on long edges. Split only edges that have two
    // triangles in this chunk; boundaries of clipped banks stay welded.
    void RoundLedges(FProcMeshSection& S)
    {
        auto& V=S.ProcVertexBuffer;
        auto& Id=S.ProcIndexBuffer;
        const int32 Count=Id.Num();
        TMap<uint64,int32> Edges;
        auto Key=[](uint32 A,uint32 B){return uint64(FMath::Min(A,B))<<32|uint64(FMath::Max(A,B));};
        for(int I=0;I<Count;I+=3)for(int J=0;J<3;++J)
        {
            const uint32 A=Id[I+J],B=Id[I+(J+1)%3];
            if(FVector::DistSquared(V[A].Position,V[B].Position)<490.*490.)continue;
            const uint64 K=Key(A,B);
            if(int32* Found=Edges.Find(K))*Found=-2;
            else Edges.Add(K,INDEX_NONE);
        }
        if(Edges.IsEmpty())return;
        auto Split=[&](uint32 A,uint32 B)->int32
        {
            int32* Found=Edges.Find(Key(A,B));
            if(!Found||*Found==INDEX_NONE)return INDEX_NONE;
            if(*Found>=0)return *Found;
            const auto& P=V[A];const auto& Q=V[B];
            const FVector E=Q.Position-P.Position;
            FProcMeshVertex M=P;
            M.Position=(P.Position+Q.Position)*.5;
            M.Normal=(P.Normal+Q.Normal).GetSafeNormal(1.e-9,P.Normal);
            const double Width=FMath::Min(62.,.084*E.Size());
            const double Arc=.125*((Q.Normal-P.Normal)|E);
            // Continuous bedding planes, broken by erosion along the exposed
            // sandstone face. Leave the low splash band and waterline welded.
            const double Shelf=FMath::Sin(.012*M.Position.Z+.0011*M.Position.X+.0016*M.Position.Y);
            const double Weather=FMath::SmoothStep(150.,870.,M.Position.Z)*(1.-FMath::Abs(M.Normal.Z));
            const double Grit=(3.1+Weather*7.8)*FMath::Sin(.007*M.Position.X+.011*M.Position.Z)
                *FMath::Cos(.008*M.Position.Y)+Shelf*Weather*14.;
            const double Offset=FMath::Clamp(Arc+Grit,-Width,Width);
            M.Position+=M.Normal*Offset;
            const FVector Basis=FMath::Abs(M.Normal.Z)<.8?FVector::UpVector:FVector::RightVector;
            M.Tangent=FProcMeshTangent((Basis^M.Normal).GetSafeNormal(),false);
            auto Mix=[Offset,Weather,Shelf](uint8 U,uint8 W){
                return uint8(FMath::Clamp(.5*(U+W)*(1.+Offset*.0017+Weather*.082*Shelf),0.,255.));};
            M.Color=FColor(Mix(P.Color.R,Q.Color.R),Mix(P.Color.G,Q.Color.G),Mix(P.Color.B,Q.Color.B),255);
            S.SectionLocalBox+=M.Position;
            *Found=V.Add(M);
            return *Found;
        };
        for(int I=0;I<Count;I+=3)
        {
            const uint32 P[]={Id[I],Id[I+1],Id[I+2]};
            const int M[]={Split(P[0],P[1]),Split(P[1],P[2]),Split(P[2],P[0])};
            const int N=(M[0]>=0)+(M[1]>=0)+(M[2]>=0);
            if(!N)continue;
            int K=0;
            if(N==1)while(M[K]<0)++K;
            if(N==2)while(M[(K+2)%3]>=0)++K;
            const uint32 A=P[K],B=P[(K+1)%3],C=P[(K+2)%3],U=M[K],W=M[(K+1)%3];
            Id[I]=A;Id[I+1]=U;Id[I+2]=N==3?uint32(M[2]):C;
            if(N==1)Id.Append({U,B,C});
            else
            {
                Id.Append({U,B,W});
                if(N==2)Id.Append({U,W,C});
                else
                {
                    const uint32 R=M[2];
                    Id.Append({R,W,C,U,W,R});
                }
            }
        }
    }


    // The FPM includes both the coarse 5 m terrain grid and small props in
    // plate 10. Only the terrain must continue underneath the new rapids.
    // Preserve the original bank vertices at the edge of the clearance cut.
    void FitRapidsBed(FProcMeshSection& Section,const FString& Kind)
    {
        const double Scale=CRFoundryRoadside::PlanScale;
        const double L=CRFoundryRoad::Length();
        const auto& V=Section.ProcVertexBuffer;
        TArray<uint8> Group;
        Group.Init(0,V.Num());
        TArray<uint32> Bed;
        for(int I=0;I<V.Num();++I)
        {
            const FVector P=V[I].Position;
            if(P.X<3500.||P.X>21000.||P.Y< -8000.||P.Y>6800.)continue;
            if((int32(V[I].UV3.X)&1)==0&&(FMath::Abs(P.X-500.*FMath::RoundToDouble(P.X*.002))>.02||
               FMath::Abs(P.Y-500.*FMath::RoundToDouble(P.Y*.002))>.02))continue;
            Group[I]=1;
            double Side=0.;
            const FVector At(P.X*Scale,P.Y*Scale,P.Z);
            const double D=CRFoundryRoad::Project(At,Side);
            if(D<=.423*L||D>=.501*L||Side>=-1325.||Side<=-5550.)continue;
            const double Deck=CRFoundryRoad::Point(D).Z;
            if(P.Z>Deck-525.)Group[I]=2;
        }
        auto& Id=Section.ProcIndexBuffer;
        for(int I=0;I<Id.Num();I+=3)
        {
            const auto A=Group[Id[I]],B=Group[Id[I+1]],C=Group[Id[I+2]];
            if(A&&B&&C&&A+B+C>3)Bed.Append({Id[I],Id[I+1],Id[I+2]});
        }
        CRFoundryRoad::OpenBypass(Section,Kind);
        if(Bed.IsEmpty())return;
        for(int I=0;I<Group.Num();++I)if(Group[I]==2)
        {
            auto& Vertex=Section.ProcVertexBuffer[I];
            FVector& P=Vertex.Position;
            double Side=0.;
            const double D=CRFoundryRoad::Project(FVector(P.X*Scale,P.Y*Scale,P.Z),Side);
            const double Height=CRFoundryRoad::Point(D).Z;
            const double Rise=FMath::SmoothStep(3650.,6040.,-Side);
            // Return to the uncut meadow over two grid intervals. A hard
            // transition used to leave one bare triangular spur below the fir.
            const double Shoulder=FMath::SmoothStep(4370.,5550.,-Side);
            const double BedHeight=Height-397.+Rise*(1220.+96.*FMath::Cos(.003*P.Y));
            P.Z=FMath::Lerp(FMath::Min(P.Z,BedHeight),P.Z,Shoulder);
            // Feather both edges into the original meadow. Wet, cold grit
            // close to water, warmer earth on the higher bank.
            const double Blend=FMath::SmoothStep(1325.,2250.,-Side)*(1.-FMath::SmoothStep(4400.,5550.,-Side))
                *FMath::SmoothStep(.423,.434,D/L)*(1.-FMath::SmoothStep(.488,.501,D/L));
            const double Soil=FMath::Clamp(Rise+.12*FMath::Sin(P.Y*.0053+P.X*.0027),0.,1.);
            auto Grit=[Blend,Soil](uint8 C,double A,double B){
                return uint8(FMath::Lerp(double(C),FMath::Lerp(A,B,Soil),Blend));};
            Vertex.Color=FColor(Grit(Vertex.Color.R,38.,89.),Grit(Vertex.Color.G,38.,62.),
                Grit(Vertex.Color.B,35.,31.),Vertex.Color.A);
            Section.SectionLocalBox+=P;
        }
        Id.Append(Bed);
    }

    // The exported river at the viaduct is a single translucent ribbon.
    // Close the void between that ribbon and the canyon, including the end
    // caps. Coordinates below are in the unscaled terrain frame.
    void CanyonBed(AActor* Owner,UMaterialInterface* Material)
    {
        if(!Material)return;
        constexpr int32 M=100,N=72;
        FProcMeshSection Bed;
        for(int32 J=0;J<=N;++J)for(int32 I=0;I<=M;++I)
        {
            const double X=I*140.-14500.,Y=J*140.+15600.;
            const double Edge=FMath::Min(FMath::Min(I,M-I),FMath::Min(J,N-J));
            const double Grain=FMath::Sin(.007*X+.006*Y)+.44*FMath::Cos(.016*Y-.002*X);
            const double Z=-2294.+Grain*43.-715.*(1.-FMath::SmoothStep(0.,6.,Edge));
            auto& V=Bed.ProcVertexBuffer.AddDefaulted_GetRef();
            V.Position={X,Y,Z};
            V.Normal=FVector::UpVector;
            V.Tangent=FProcMeshTangent(FVector::ForwardVector,false);
            V.Color=FLinearColor(.085f,.119f,.15f,1.f).ToFColor(false);
            Bed.SectionLocalBox+=V.Position;
            if(!I||!J)continue;
            const uint32 K=J*(M+1)+I;
            Bed.ProcIndexBuffer.Append({K-M-2,K-1,K,K-M-2,K,K-M-1});
        }
        CRMountainUV::Strata(Bed,9.,CRFoundryRoadside::PlanScale);
        auto* Base=NewObject<UProceduralMeshComponent>(Owner,TEXT("FP_CanyonBed"),RF_Transient);
        Base->SetMobility(Owner->GetRootComponent()->Mobility);
        Base->SetupAttachment(Owner->GetRootComponent());
        Base->SetRelativeScale3D(FVector(CRFoundryRoadside::PlanScale,CRFoundryRoadside::PlanScale,1.));
        Base->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Base->SetGenerateOverlapEvents(false);Base->SetCanEverAffectNavigation(false);
        Base->SetCastShadow(false);Base->SetReceivesDecals(false);
        Bed.bEnableCollision=false;
        Base->SetMaterial(0,Material);Base->SetProcMeshSection(0,Bed);Base->RegisterComponent();
    }

    bool ReadSection(FMemoryReader& Reader,FProcMeshSection& Section)
    {
        uint32 V=0,I=0;
        Reader<<V<<I;
        if(Reader.IsError()||V<3||I<3||I%3||V>500000||I>1500000)return false;
        if(Reader.TotalSize()-Reader.Tell()<int64(V)*32+int64(I)*4)return false;
        TArray<FPackedVertex> Input;
        Input.SetNumUninitialized(V);
        Reader.Serialize(Input.GetData(),int64(V)*32);
        Section.ProcVertexBuffer.Reserve(V);
        for(const FPackedVertex& Src:Input)
        {
            FProcMeshVertex& Out=Section.ProcVertexBuffer.AddDefaulted_GetRef();
            Out.Position=FVector(Src.X,Src.Y,Src.Z);
            Out.UV0=FVector2D(Src.U,Src.V);
            // The re-fitted FP01 asset keeps the authored grid, projected
            // pipe supports and vertical offsets in the packed spare word.
            Out.UV3.X=Src.Reserved&3;
            Out.UV3.Y=Src.Reserved>=4?double(Src.Reserved>>2)-8192.:0.;
            Out.Normal=FVector(Src.NX/32767.,Src.NY/32767.,Src.NZ/32767.).GetSafeNormal();
            if(Out.Position.ContainsNaN()||Out.UV0.ContainsNaN()||Out.Normal.IsNearlyZero())return false;
            const FVector Basis=FMath::Abs(Out.Normal.Z)<.8?FVector::UpVector:FVector::RightVector;
            Out.Tangent=FProcMeshTangent((Basis^Out.Normal).GetSafeNormal(),false);
            Out.Color=FColor(Src.R,Src.G,Src.B,Src.A);
            Section.SectionLocalBox+=Out.Position;
        }
        Section.ProcIndexBuffer.SetNumUninitialized(I);
        Reader.Serialize(Section.ProcIndexBuffer.GetData(),int64(I)*4);
        for(uint32 Index:Section.ProcIndexBuffer)if(Index>=V)return false;
        Section.bEnableCollision=false;
        return !Reader.IsError();
    }
}

void Build(AActor* Owner)
{
    if(!IsValid(Owner)||!Owner->GetRootComponent()||Owner->GetNetMode()==NM_DedicatedServer||IsRunningCommandlet())return;
    TArray<uint8> Bytes;
    const FString File=FPaths::ProjectContentDir()/TEXT("Foundry/Scenery/FoundryPass.fpm");
    if(!FFileHelper::LoadFileToArray(Bytes,*File)||Bytes.Num()<8||FMemory::Memcmp(Bytes.GetData(),"FP01",4)!=0)
    {
        UE_LOG(LogTemp,Error,TEXT("Foundry scenery missing or corrupt at %s"),*File);
        return;
    }
    FMemoryReader Reader(Bytes,true);
    Reader.Seek(4);
    uint32 Count=0;
    Reader<<Count;
    if(Count==0||Count>1024)return;

    Detail::FPalettes Cache;
    Detail::FPassDetails Details(Owner);
    FCRGroundCover GroundCover(FCRGroundCover::ECourse::Pass);
    bool ScanBeds=FApp::CanEverRender()&&USkinnedMeshComponent::ShouldRenderNaniteSkinnedMeshes();
    for(int32 V=0;V<4&&ScanBeds;++V)
    {
        const FString Suffix=FString::Chr(TCHAR('A'+V));
        ScanBeds=FPackageName::DoesPackageExist(TEXT("/Game/Megaplant_Library/Shrub_Arroyo_Willow/Shrub_Arroyo_Willow_01/Shrub_Arroyo_Willow_01_")+Suffix);
        if(ScanBeds&&V<3)ScanBeds=FPackageName::DoesPackageExist(TEXT("/Game/Fab/Megascans/Plants/Grass_Clumps_qmBr2/High/qmBr2_tier_1/StaticMeshes/SM_qmBr2_Var")+Suffix);
    }
    Details.ScanUnderstory=ScanBeds;
    TSet<FIntVector> Beds;
    int32 Saplings=0;
    auto* Woodland=Cache.Get(TEXT("Woodland"),TEXT("T_White"),Owner);
    // The FPM lists the grassland before its trees. Hold those few sections
    // until the crown positions are available, then upload each mesh once.
    struct FGround
    {
        UProceduralMeshComponent* Part;
        FProcMeshSection Terrain;
        bool Shoulder;
    };
    TArray<FGround> Ground;
    UMaterialInterface* Sandstone=Cache.Get(TEXT("CircuitRock"),TEXT("T_Plate_9"),Owner);
    if(!Sandstone)Sandstone=Cache.Get(TEXT("Surface"),TEXT("T_Plate_9"),Owner);
    int32 Triangles=0;
    for(uint32 Index=0;Index<Count;++Index)
    {
        FString Kind,Name;
        FProcMeshSection Section;
        if(!Detail::ReadName(Reader,16,Kind)||!Detail::ReadName(Reader,24,Name)||!Detail::ReadSection(Reader,Section))
        {
            UE_LOG(LogTemp,Error,TEXT("Foundry scenery invalid chunk %u"),Index);
            return;
        }
        const bool bOpaque=Kind==TEXT("Surface");
        // The small bushes, prickly pear and grass in the original plate
        // were made from two or three flat quads through a common centre.
        if(ScanBeds&&Kind==TEXT("Leaves")&&(Name==TEXT("T_Plate_11")||Name==TEXT("T_Plate_12")||Name==TEXT("T_Plate_14")))
        {
            constexpr double XY=CRFoundryRoadside::PlanScale;
            const auto& Id=Section.ProcIndexBuffer;
            const auto& Vert=Section.ProcVertexBuffer;
            for(int32 I=0;I+2<Id.Num();I+=3)
            {
                const auto& A=Vert[Id[I]];
                const auto& B=Vert[Id[I+1]];
                const auto& C=Vert[Id[I+2]];
                if(A.UV0.Y<.99||B.UV0.Y<.99||C.UV0.Y>.01)continue;
                const FVector Root=(A.Position+B.Position)*FVector(XY*.5,XY*.5,.5);
                const FIntVector Cell(FMath::RoundToInt(Root.X/93.),FMath::RoundToInt(Root.Y/93.),FMath::RoundToInt(Root.Z/128.));
                if(Beds.Contains(Cell))continue;
                Beds.Add(Cell);
                const double Width=FVector::Dist2D(A.Position,B.Position)*XY;
                GroundCover.MeadowBed(Root,Width,.0191*Root.X-.0153*Root.Y,Name==TEXT("T_Plate_14"));
            }
            continue;
        }
        // FP01 also bakes 50 faceted saplings into the same opaque chunks
        // as the steelwork. Several crowns cross a section boundary. These
        // are vertex spans from the original mesh, before any reindexing.
        if(ScanBeds&&bOpaque&&Name==TEXT("T_White")&&Bytes.Num()==34107448)
        {
            struct FPack{uint32 Part,Num,Start,Stems,Count;};
            constexpr FPack Packs[]={
                {5,10550,2266,3166,4},{6,15379,2566,6187,17},{7,1630,345,585,1},
                {8,12642,792,1572,4},{9,11178,1750,2029,1},{12,11816,2609,3392,4},
                {13,10962,2169,3306,5},{14,4817,1109,1529,2},{15,24393,1958,2558,3},
                {20,30720,1009,1909,4},{21,72152,3257,3497,1},{22,11955,1689,1929,1},
                {24,10514,2294,3014,3}};
            for(const auto& Pack:Packs)
            {
                const auto& V=Section.ProcVertexBuffer;
                if(Pack.Part!=Index||uint32(V.Num())!=Pack.Num)continue;
                const uint32 End=Pack.Stems+12*Pack.Count;
                bool Match=true;
                for(uint32 J=Pack.Stems;J<End;++J)
                    if(V[J].Color.R!=42||V[J].Color.G!=16||V[J].Color.B!=9){Match=false;break;}
                if(!Match)break;
                for(uint32 J=Pack.Stems;J<End;J+=12)
                {
                    FVector Base=FVector::ZeroVector;
                    for(uint32 K=1;K<11;K+=2)Base+=V[J+K].Position;
                    constexpr double S=CRFoundryRoadside::PlanScale;
                    Base*=FVector(.2*S,.2*S,.2);
                    const double H=(V[J].Position.Z-Base.Z)*1.71;
                    const double A=.017*Base.X-.029*Base.Y;
                    if(GroundCover.Ledge(Base,H,A))++Saplings;
                }
                auto& Id=Section.ProcIndexBuffer;
                int32 Out=0;
                for(int32 I=0;I+2<Id.Num();I+=3)
                {
                    if(Id[I]>=Pack.Start&&Id[I]<End)continue;
                    for(int32 K=0;K<3;++K)Id[Out++]=Id[I+K];
                }
                Id.SetNum(Out,EAllowShrinking::No);
                break;
            }
        }
        const bool Stripe=Kind==TEXT("Decal")&&Name==TEXT("T_Plate_19");
        if(Stripe||((bOpaque||Kind==TEXT("Decal"))&&Name==TEXT("T_White"))||
           (Kind==TEXT("Glow")&&Name==TEXT("T_Plate_18")))
        {
            Detail::ClearStartFrame(Section,Stripe);
            if(Section.ProcIndexBuffer.IsEmpty())continue;
        }
        if(Name==TEXT("T_White")&&(bOpaque||Kind==TEXT("Decal")))
        {
            Detail::RetireOldSteel(Section,!bOpaque);
            if(Section.ProcIndexBuffer.IsEmpty())continue;
        }
        // The distant gorge is tagged Decal in FP01 but carries the same rock atlas.
        auto* Material=Name==TEXT("T_Plate_9")?Sandstone:Cache.Get(Kind,Name,Owner);
        if(!Material)
        {
            UE_LOG(LogTemp,Error,TEXT("Missing Foundry scenery material %s"),*Kind);
            continue;
        }
        const bool bSky=Kind==TEXT("Sky");
        const bool bFoliage=Kind==TEXT("Leaves");
        const FName ID(*FString::Printf(TEXT("FP_%s_%03u"),*Kind,Index));
        auto* SectionMesh=NewObject<UProceduralMeshComponent>(Owner,ID,RF_Transient);
        SectionMesh->SetMobility(Owner->GetRootComponent()->Mobility);
        SectionMesh->SetupAttachment(Owner->GetRootComponent());
        SectionMesh->SetCollisionProfileName(TEXT("NoCollision"));
        SectionMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        SectionMesh->SetGenerateOverlapEvents(false);
        SectionMesh->SetCanEverAffectNavigation(false);
        SectionMesh->SetCastShadow(bOpaque||bFoliage);
        SectionMesh->bAffectDistanceFieldLighting=false;
        SectionMesh->bAffectDynamicIndirectLighting=false;
        SectionMesh->SetReceivesDecals(bOpaque);
        if(bSky)SectionMesh->SetCastShadow(false);
        if(bFoliage)SectionMesh->SetCullDistance(44000.f);
        if(Kind==TEXT("Smoke")||Kind==TEXT("Flame"))SectionMesh->SetTranslucentSortPriority(2);
        SectionMesh->SetMaterial(0,Material);
        // Keep the entire baked horizon, banks, bridge deck and guardrails
        // in one XY frame. Section vertices are still in source units here.
        constexpr double XY=CRFoundryRoadside::PlanScale;
        SectionMesh->SetRelativeScale3D(FVector(XY,XY,1.));
        if(bOpaque&&Name==TEXT("T_Plate_10")&&Section.SectionLocalBox.Intersect(
            FBox(FVector(3500.,-8000.,-3000.),FVector(21000.,6800.,6000.))))
            Detail::FitRapidsBed(Section,Kind);
        else CRFoundryRoad::OpenBypass(Section,Kind);
        if(bFoliage)
        {
            const bool bPine=Name==TEXT("T_Plate_16")||Name==TEXT("T_Plate_17");
            if(bPine||Name==TEXT("T_Plate_13")||Name==TEXT("T_Plate_15"))
            {
                Details.Shade(Section,bPine);
                Details.Grove(Section,Name==TEXT("T_Plate_13"),bPine);
            }
        }
        const bool Verge=bOpaque&&(Name==TEXT("T_Plate_4")||Name==TEXT("T_Plate_10"));
        if(Verge)
            Details.SampleVerge(Section,Name==TEXT("T_Plate_4"));
        if(Name==TEXT("T_Plate_9"))
        {
            if(bOpaque)Detail::RoundLedges(Section);
            CRMountainUV::Strata(Section,bOpaque?13.:26.,XY);
        }
        if(bOpaque&&(Name==TEXT("T_Plate_10")||Name==TEXT("T_Plate_9")))
            Details.SurveyFoothills(Section,Name==TEXT("T_Plate_9"));
        if(Woodland&&Verge)
        {
            const bool Shoulder=Name==TEXT("T_Plate_4");
            if(!Shoulder)
            {
                // The exported terrain texture also covers props. Only grid
                // triangles and their shared diagonal midpoints are soil.
                auto& Id=Section.ProcIndexBuffer;
                const auto& V=Section.ProcVertexBuffer;
                auto Grid=[&](uint32 I)
                {
                    const auto P=V[I].Position;
                    if(int32(V[I].UV3.X)&1)return true;
                    return FMath::Abs(P.X-250.*FMath::RoundToDouble(P.X*.004))<.02&&
                           FMath::Abs(P.Y-250.*FMath::RoundToDouble(P.Y*.004))<.02;
                };
                FProcMeshSection Props;
                TMap<uint32,uint32> Remap;
                int32 Out=0;
                for(int I=0;I+2<Id.Num();I+=3)
                {
                    if(Grid(Id[I])&&Grid(Id[I+1])&&Grid(Id[I+2]))
                    {
                        for(int J=0;J<3;++J)Id[Out++]=Id[I+J];
                        continue;
                    }
                    for(int J=0;J<3;++J)
                    {
                        const uint32 K=Id[I+J];
                        if(const auto* Mapped=Remap.Find(K))Props.ProcIndexBuffer.Add(*Mapped);
                        else
                        {
                            const uint32 New=Props.ProcVertexBuffer.Add(V[K]);
                            Props.SectionLocalBox+=V[K].Position;
                            Props.ProcIndexBuffer.Add(New);
                            Remap.Add(K,New);
                        }
                    }
                }
                Id.SetNum(Out,EAllowShrinking::No);
                if(!Props.ProcIndexBuffer.IsEmpty())
                {
                    Props.bEnableCollision=false;
                    SectionMesh->SetMaterial(1,Material);
                    SectionMesh->SetProcMeshSection(1,Props);
                    Triangles+=Props.ProcIndexBuffer.Num()/3;
                }
            }
            Triangles+=Section.ProcIndexBuffer.Num()/3;
            Ground.Add(FGround{SectionMesh,MoveTemp(Section),Shoulder});
            continue;
        }
        SectionMesh->SetProcMeshSection(0,Section);
        SectionMesh->RegisterComponent();
        Triangles+=Section.ProcIndexBuffer.Num()/3;
    }
    UE_LOG(LogTemp,Display,TEXT("Course undergrowth: %d meadow beds, %d scanned saplings"),Beds.Num(),Saplings);
    for(const auto& Patch:Ground)
        if(!Patch.Shoulder)Details.WoodEdge(Patch.Terrain,GroundCover);
    Details.PlantFoothills();
    Details.Forest.Install();
    for(auto& Patch:Ground)
    {
        Details.PaintWoodland(Patch.Terrain,Patch.Shoulder);
        GroundCover.Scatter(Patch.Terrain,CRFoundryRoadside::PlanScale);
        Details.Wildflowers(Patch.Terrain,Patch.Shoulder);
        Patch.Part->SetMaterial(0,Woodland);
        Patch.Part->SetProcMeshSection(0,Patch.Terrain);
        Patch.Part->RegisterComponent();
    }
    Detail::CanyonBed(Owner,Sandstone);
    Details.Install(Owner,Cache.Get(TEXT("Surface"),TEXT("T_White"),Owner),Sandstone,Cache);
    Detail::LightGallery(Owner);
    CRFoundryRoadside::Build(Owner,Cache.Get(TEXT("Surface"),TEXT("T_White"),Owner));
    CRFoundryCascade::Build(Owner,GroundCover);
    GroundCover.Install(Owner);
    UE_LOG(LogTemp,Display,TEXT("Foundry loaded %u scenery chunks, %d triangles, %d materials"),Count,Triangles,Cache.Instances.Num());
}
}
