#include "CRRaceTyreRail.h"
#include "CRTrackFork.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"

namespace CRRaceTyreRail
{
struct FSkin
{
    FProcMeshSection Mesh;
    uint32 Add(FVector P,FVector N,uint32 RGB)
    {
        const uint32 K=Mesh.ProcVertexBuffer.Num();
        auto& V=Mesh.ProcVertexBuffer.AddDefaulted_GetRef();
        V.Position=P;V.Normal=N;
        V.Color=FLinearColor::FromSRGBColor(FColor(uint8(RGB>>16),uint8(RGB>>8),uint8(RGB))).ToFColor(false);
        V.Tangent=FProcMeshTangent(((FMath::Abs(N.Z)<.9?FVector::UpVector:FVector::RightVector)^N).GetSafeNormal(),false);
        Mesh.SectionLocalBox+=P;
        return K;
    }
    void Face(FVector A,FVector B,FVector C,FVector D,uint32 Paint)
    {
        const auto N=((D-A)^(B-A)).GetSafeNormal();
        const uint32 I=Add(A,N,Paint);
        Add(B,N,Paint);Add(C,N,Paint);Add(D,N,Paint);
        Mesh.ProcIndexBuffer.Append({I,I+1,I+2,I,I+2,I+3});
    }
    // Capped rectangular frustum. X,Y,Z are half axes, with X cross Y along Z.
    void Block(FVector P,FVector X,FVector Y,FVector Z,uint32 Paint,double Taper=1.)
    {
        const FVector A=P-Z,B=P+Z,U=X*Taper,V=Y*Taper;
        Face(A-X-Y,A+X-Y,A+X+Y,A-X+Y,Paint);
        Face(B-U-V,B-U+V,B+U+V,B+U-V,Paint);
        Face(A-X-Y,B-U-V,B+U-V,A+X-Y,Paint);
        Face(A+X-Y,B+U-V,B+U+V,A+X+Y,Paint);
        Face(A+X+Y,B+U+V,B-U+V,A-X+Y,Paint);
        Face(A-X+Y,B-U+V,B-U-V,A-X-Y,Paint);
    }
    void Bolt(FVector P,FVector X,FVector Y,double Size)
    {
        const FVector N=X^Y;
        auto Rim=[&](int K){return (X*FMath::Cos(K*UE_DOUBLE_PI/3.)+Y*FMath::Sin(K*UE_DOUBLE_PI/3.))*Size;};
        const auto End=P+N*(Size*.61);
        for(int K=0;K<6;++K)
        {
            const auto A=Rim(K),B=Rim(K+1);
            Face(P+A,End+A*.85,End+B*.85,P+B,0x69717a);
            if(K>0&&K<5)
            {
                const uint32 I=Add(End+Rim(0)*.85,N,0xbac2c7);
                Add(End+B*.85,N,0xbac2c7);Add(End+A*.85,N,0xbac2c7);
                Mesh.ProcIndexBuffer.Append({I,I+1,I+2});
            }
        }
    }
};

// Quixel modular kit. The beam runs from local X=7 to the post at X=344,
// not from the asset pivot to the bounding-box end. The traffic side is
// local +Y. Use measured post pitch to keep the mechanical joints closed.
struct FScanRail
{
    UStaticMesh* Mesh[2]={nullptr,nullptr};
    TArray<FTransform> Pose[2];

    FScanRail()
    {
        if(!FApp::CanEverRender())return;
        for(int I=0;I<2;++I)
        {
            const FString Asset=FString::Printf(TEXT("xb1icckdw_LOD0_TIER1_%03d"),I*2);
            const FString Path=TEXT("/Game/Fab/Megascans/3D/Modular_Metal_Guardrail_Kit_xb1icckdw/High/xb1icckdw_tier_1/StaticMeshes/")+Asset;
            if(!FPackageName::DoesPackageExist(Path))continue;
            UStaticMesh* Part=LoadObject<UStaticMesh>(nullptr,*(Path+TEXT(".")+Asset));
            if(Part&&Part->GetMaterial(0)&&Part->GetBounds().BoxExtent.X>150.)Mesh[I]=Part;
        }
    }

    // Sample the OUTSIDE of each kerb. Equal station increments on the
    // centreline would stretch inner and outer modules differently.
    void Run(AActor* Owner,const FCRTrack& Road,int Sign,double Start,double Stop,
             double Radius,double Base,double Top,UMaterialInterface* Trim,
             UMaterialInterface* Reflect,UMaterialInterface* Frost)
    {
        const double L=Road.Length();
        const bool Ring=Stop-Start>=L-.01;
        const double Height=(Top-Base+1.6)/66.;
        const FVector Z=FVector::UpVector;
        const double Offset=Radius+15.;
        auto Anchor=[&](double D){return Road.Point(D,Sign*Offset,Base-1.6);};
        const int Samples=FMath::Max(2,FMath::CeilToInt((Stop-Start)/64.));
        TArray<double> Arc;
        Arc.Reserve(Samples+1);
        Arc.Add(0.);
        FVector Previous=Anchor(Start);
        for(int I=1;I<=Samples;++I)
        {
            const FVector P=Anchor(FMath::Lerp(Start,Stop,double(I)/Samples));
            const double Total=Arc.Last()+FVector::Dist(P,Previous);
            Arc.Add(Total);
            Previous=P;
        }
        const int Nominal=FMath::Max(1,FMath::RoundToInt(Arc.Last()/337.));
        const double Pitch=Arc.Last()/Nominal;
        int Sample=1;
        auto Station=[&](int Index){
            if(Index==Nominal)return Stop;
            const double Target=Pitch*Index;
            while(Sample<Samples&&Arc[Sample]<Target)++Sample;
            const double A=(Target-Arc[Sample-1])/FMath::Max(.001,Arc[Sample]-Arc[Sample-1]);
            return FMath::Lerp(Start,Stop,(Sample-1+A)/Samples);
        };
        // Station and arc length diverge at bends. Measure the perpendicular
        // gap to the steel, not the distance to the centre of the module.
        auto Deviation=[&](double D0,double D1){
            const FVector A0=Anchor(D0),A1=Anchor(D1);
            double Error=0.;
            for(int J=1;J<8;++J)
            {
                const FVector Test=Anchor(FMath::Lerp(D0,D1,J/8.));
                Error=FMath::Max(Error,double(FMath::PointDistToSegment(Test,A0,A1)));
            }
            return Error;
        };
        TArray<double> Joints;
        Joints.Reserve(Nominal+16);
        Joints.Add(Start);
        for(int I=1;I<=Nominal;++I)
        {
            const double D0=Joints.Last(),D1=Station(I);
            if(Deviation(D0,D1)>3.8)Joints.Add((D0+D1)*.5);
            Joints.Add(D1);
        }
        const int Count=Joints.Num()-1;
        // Mount the reflectors on the web of the actual scan. Group close
        // details by ~90 m and keep the expensive mesh in two instanced draws.
        FSkin Hardware,Lenses,Snow;
        auto Flush=[&](){
            auto* Detail=NewObject<UProceduralMeshComponent>(Owner,NAME_None,RF_Transient);
            Detail->SetupAttachment(Owner->GetRootComponent());
            Detail->SetMobility(Owner->GetRootComponent()->Mobility);
            Detail->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Detail->SetGenerateOverlapEvents(false);Detail->SetCanEverAffectNavigation(false);
            Detail->SetReceivesDecals(false);Detail->SetCastShadow(false);
            Detail->SetCullDistance(Road.Polar?36000.f:24000.f);
            int Slot=0;
            auto Bind=[&](FSkin& Skin,UMaterialInterface* Material){
                if(Skin.Mesh.ProcIndexBuffer.IsEmpty())return;
                Skin.Mesh.bEnableCollision=false;
                Detail->SetMaterial(Slot,Material?Material:Trim);
                Detail->SetProcMeshSection(Slot++,Skin.Mesh);
                Skin.Mesh.Reset();
            };
            Bind(Hardware,Trim);Bind(Lenses,Reflect);Bind(Snow,Frost);
            Detail->RegisterComponent();
        };
        const uint32 Amber=Road.Polar?0xff8222:Road.River?0xffba39:0xff9a22;
        auto Joint=[&](double D,int I,bool Terminal){
            const auto P=Anchor(D);
            const auto F=Road.Rotation(D).Vector().GetSafeNormal2D();
            const auto R=Z^F,Out=R*Sign;
            if(Terminal)
            {
                const auto Foot=P+F*(I?-13.:13.);
                Hardware.Block(Foot+Out*3.+Z*32.*Height,F*13.,R*13.,Z*33.*Height,0x59646c,.94);
                Hardware.Block(Foot+Z*48.*Height,F*13.8,R*12.,Z*19.*Height,0x94a2a7);
                Hardware.Block(Foot+Z*67.*Height,F*14.,R*12.3,Z*1.6,0xc0cacf,.91);
                Lenses.Block(Foot-Out*12.6+Z*47.*Height,F*11.,R*.9,Z*11.,Amber);
                Lenses.Block(Foot+F*(I?14.1:-14.1)+Z*47.*Height,F*.6,R*10.,Z*11.,Amber);
                return;
            }
            Hardware.Block(P+Out*5.+Z*3.4,F*12.,R*10.,Z*3.7,0x596167,.87);
            // Joint straps cover both overlapping beam ends, including the
            // longitudinal offset of an upright at a change in grade.
            Hardware.Block(P+Z*47.7*Height,F*7.7,R*9.6,Z*17.6*Height,0x879199,.98);
            if(I%2==0)
            {
                const FVector Seat=P+Z*48.*Height;
                Hardware.Block(Seat-Out*9.8,F*11.,R*1.8,Z*6.2,0x202c38);
                Lenses.Block(Seat-Out*11.7,F*9.6,R*.42,Z*4.6,Amber);
                Lenses.Block(Seat-Out*12.2+Z*3.,F*8.6,R*.17,Z*.63,0xffe6ac);
            }
            for(double Level:{36.,59.})
                Hardware.Block(P-Out*10.1+Z*(Height*Level),F*1.63,R*1.2,Z*1.63,0x46525b,.81);
        };
        double D=Start;
        FVector A=Anchor(D);
        double Worst=0.,Shortest=10000.,Longest=0.;
        for(int I=0;I<Count;++I)
        {
            const double Next=Joints[I+1];
            const FVector B=Anchor(Next);
            const FVector Along=(A-B)*double(Sign);
            const FQuat Q=Along.ToOrientationQuat();
            const int Variant=Mesh[0]&&Mesh[1]?((I*7+I/3+(Sign>0))&1):Mesh[0]?0:1;
            const double Chord=Along.Size();
            const FVector Scale((Chord+2.)/337.,1.62,Height);
            Pose[Variant].Emplace(Q,(A+B)*.5-Q.RotateVector(FVector(175.5,0.,0.)*Scale),Scale);
            Worst=FMath::Max(Worst,Deviation(D,Next));
            Shortest=FMath::Min(Shortest,Chord);Longest=FMath::Max(Longest,Chord);
            Joint(D,I,I==0&&!Ring);
            if(Road.Polar)
            {
                // Both adjacent spans share the same snow section at a post.
                auto P=[&](int J,double Side,double Up){
                    const double T=J/5.;
                    const FVector Out=(Z^Road.Rotation(FMath::Lerp(D,Next,T)).Vector().GetSafeNormal2D())*Sign;
                    const double H=5.1+2.6*FMath::Sin((I+T)*2.34)+1.2*FMath::Cos((I+T)*9.1);
                    return FMath::Lerp(A,B,T)-Out*Side+Z*(64.*Height+Up*H);
                };
                for(int J=0;J<5;++J)
                {
                    const int K=Sign>0?J+1:J,M=Sign>0?J:J+1;
                    Snow.Face(P(K,8.,-.6),P(M,8.,-.6),P(M,3.,1.),P(K,3.,1.),0xb7d2e3);
                    Snow.Face(P(K,3.,1.),P(M,3.,1.),P(M,-1.,-.6),P(K,-1.,-.6),0xe2eff9);
                }
            }
            if(I==Count-1&&!Ring)Joint(Stop,Count,true);
            if(I%28==27||I==Count-1)Flush();
            A=B;D=Next;
        }
        UE_LOG(LogTemp,Display,TEXT("Course scan rail: side=%d interval=%.5f..%.5f modules=%d chord_cm=%.2f..%.2f max_sag_cm=%.2f"),
            Sign,Start/L,Stop/L,Count,Shortest,Longest,Worst);
    }
    void Install(AActor* Owner)
    {
        for(int I=0;I<2;++I)
        {
            if(Pose[I].IsEmpty())continue;
            auto* Batch=NewObject<UInstancedStaticMeshComponent>(Owner,NAME_None,RF_Transient);
            Batch->SetupAttachment(Owner->GetRootComponent());
            Batch->SetMobility(Owner->GetRootComponent()->Mobility);
            Batch->SetStaticMesh(Mesh[I]);
            Batch->SetCollisionProfileName(TEXT("NoCollision"));
            Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Batch->SetGenerateOverlapEvents(false);
            Batch->SetCanEverAffectNavigation(false);
            Batch->SetReceivesDecals(false);
            Batch->SetCastShadow(true);
            Batch->SetCullDistances(39800,48000);
            Batch->AddInstances(Pose[I],false,false,false);
            Batch->RegisterComponent();
            UE_LOG(LogTemp,Display,TEXT("Course Quixel rail %s: %d modules"),*Mesh[I]->GetName(),Pose[I].Num());
        }
    }
};

#include "CRRaceForkSigns.inl"
static void Install(AActor* Owner,const FCRTrack& Road,UMaterialInterface* Steel)
{
    if(Owner->GetNetMode()==NM_DedicatedServer)return;
    ForkSigns(Owner,Road,Steel);
    FScanRail Scans;
    const auto Track=Road.Polar?ETrack::Port:Road.River?ETrack::Rift:ETrack::Pass;
    const int Count=Road.Polar?480:Road.River?800:2060;
    const double L=Road.Length(),Radius=Road.River?1200.:1226.;
    const double Base=Road.River?18.:Road.Polar?24.2:24.;
    const double Top=Road.River?110.6:Road.Polar?102.8:104.;
    const double Bottom=Road.River?51.:Road.Polar?42.:44.;
    if(Scans.Mesh[0]||Scans.Mesh[1])
    {
        auto* Reflect=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_Decal.M_Decal"));
        auto* Frost=Road.Polar?LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CircuitSnow.M_CircuitSnow")):nullptr;
        // Exact collision-wall sampling including the two merges on the river.
        // On the pass, pit walls and tunnel lining retain their dedicated kit.
        const int Rows=Road.River?3072:2060;
        for(int Sign:{-1,1})
        {
            auto Closed=[&](int Row){
                const double T=((Row%Rows)+.5)/Rows;
                return (Road.River||Road.Polar||!PitOrTunnel(T))&&
                       CRTrackFork::Opening(Road.Polar,Road.River,T,L)!=Sign;
            };
            // Start at an opening, so a continuous run can cross the lap seam.
            int Begin=0;
            while(Begin<Rows&&Closed(Begin))++Begin;
            if(Begin==Rows)Begin=0;
            for(int I=Begin;I<Begin+Rows;)
            {
                if(!Closed(I)){++I;continue;}
                const int First=I;
                while(I<Begin+Rows&&Closed(I))++I;
                Scans.Run(Owner,Road,Sign,L*First/Rows,L*I/Rows,Radius,Base,Top,Steel,Reflect,Frost);
            }
        }
        Scans.Install(Owner);
        Owner->Tags.AddUnique(ScanTag);
        return;
    }
    auto* Zinc=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CircuitZinc.M_CircuitZinc"));
    auto* Stone=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CourseConcrete.M_CourseConcrete"));
    const auto Z=FVector::UpVector;
    for(int Sign:{-1,1})for(int First=0;First<Count;++First)
    {
        if(!Bay(Track,First,Sign))continue;
        int End=First+1;
        while(End<Count&&Bay(Track,End,Sign))++End;
        const double Start=L*First/Count,Stop=L*End/Count;
        FSkin Beam,Boot,Lens,Drift;
        {
            auto At=[&](double D,double X,double H){return Road.Point(D,Sign*(Radius+X),H);};
            // The coating curls over the rolled lips and returns to a dark back.
            // Match the exact visual stations of the adjacent sections at both ends.
            constexpr double Depth[]={19.,12.,5.,1.,0.,1.,5.,10.,11.,10.,5.,1.,0.,1.,5.,12.,19.,23.,23.};
            constexpr double Level[]={.11,.018,0.,.042,.125,.203,.286,.406,.5,.594,.714,.797,.875,.958,1.,.982,.89,.81,.19};
            constexpr uint32 N=UE_ARRAY_COUNT(Level);
            const int Steps=FMath::Max(End-First,16);
            for(int I=0;I<=Steps;++I)
            {
                const double D=FMath::Lerp(Start,Stop,double(I)/Steps);
                const auto R=(At(D,100.,0.)-At(D,0.,0.)).GetSafeNormal2D();
                const uint32 Row=Beam.Mesh.ProcVertexBuffer.Num();
                for(uint32 J=0;J<N;++J)
                {
                    const uint32 A=(J+N-1)%N,B=(J+1)%N;
                    const auto Normal=(Z*(Depth[B]-Depth[A])-R*((Level[B]-Level[A])*(Top-Bottom))).GetSafeNormal();
                    const auto P=At(D,Depth[J],Bottom+Level[J]*(Top-Bottom));
                    const uint32 U=Beam.Add(P,Normal,J>=16||J==0?0x667079:J==8?0xabb2b7:0xc2c9cb);
                    if(!I)continue;
                    const uint32 V=Row+B;
                    if(Sign>0)Beam.Mesh.ProcIndexBuffer.Append({U-N,V-N,V,U-N,V,U});
                    else Beam.Mesh.ProcIndexBuffer.Append({U-N,V,V-N,U-N,U,V});
                }
            }
            // Windward roll of snow on the harbour rails. Keep the lip above
            // the reflective strip and behind the face of the steel.
            if(Road.Polar)
            {
                constexpr int Slices=48;
                for(int I=0;I<=Slices;++I)
                {
                    const double D=FMath::Lerp(Start,Stop,double(I)/Slices);
                    const double Crest=6.9+3.7*FMath::Sin(.028*D)+1.4*FMath::Cos(.047*D);
                    const double Ice=FMath::Pow(.5+.5*FMath::Sin(D*.089+4.1),9.);
                    const auto Out=(At(D,100.,0.)-At(D,0.,0.)).GetSafeNormal2D();
                    for(int J=0;J<6;++J)
                    {
                        constexpr double Offset[]={.8,1.3,5.,12.,20.,22.};
                        const double H[]={-4.1-9.*Ice,.29*Crest,.83*Crest,Crest,.66*Crest,-9.};
                        const uint32 V=Drift.Add(At(D,Offset[J],Top+H[J]),
                            (Out*(J-2.5)+Z*(J==0||J==5?.15:2.1)).GetSafeNormal(),J==0?0x8eabc4:0xd9e8f4);
                        if(I&&J)
                        {
                            if(Sign>0)Drift.Mesh.ProcIndexBuffer.Append({V-7,V-6,V,V-7,V,V-1});
                            else Drift.Mesh.ProcIndexBuffer.Append({V-7,V,V-6,V-7,V-1,V});
                        }
                    }
                }
            }
            // Every bay is a splice with an existing road rail, not a free end.
            // A narrow rounded steel wrap closes the dissimilar cross-sections.
            for(double D:{Start,Stop})
            {
                const auto F=Road.Rotation(D).Vector().GetSafeNormal2D(),R=Z^F;
                const auto P=At(D,15.,Base-1.);
                const double Height=Top-Base+1.;
                for(int J=0;J<12;++J)
                {
                    auto V=[&](int K){return F*(10.*FMath::Cos(K*UE_DOUBLE_PI/6.))+R*(15.*FMath::Sin(K*UE_DOUBLE_PI/6.));};
                    const auto A=P+V(J),B=P+V(J+1);
                    Beam.Face(A,A+Z*Height,B+Z*Height,B,0x8e979e);
                    if(J>0&&J<11)
                    {
                        const uint32 K=Beam.Add(P+V(0)+Z*Height,Z,0xacb5b9);
                        Beam.Add(B+Z*Height,Z,0xacb5b9);Beam.Add(A+Z*Height,Z,0xacb5b9);
                        Beam.Mesh.ProcIndexBuffer.Append({K,K+1,K+2});
                    }
                }
            }
            const int Posts=FMath::Clamp(FMath::RoundToInt((Stop-Start)/295.),5,9);
            for(int J=0;J<Posts;++J)
            {
                const double D=FMath::Lerp(Start+66.,Stop-66.,double(J)/(Posts-1));
                const auto F=Road.Rotation(D).Vector().GetSafeNormal2D(),R=Z^F;
                auto P=[&](double X,double H){return At(D,X,H);};
                Boot.Block(P(27.,Base+7.),F*24.,R*23.,Z*8.,0xb2a695,.71);
                Beam.Block(P(27.,Base+16.),F*17.,R*16.,Z*1.7,0x747e86);
                Beam.Block(P(28.,(Top+Base+13.)*.5),F*9.,R*8.,Z*((Top-Base-20.)*.5),0x808990);
                for(double K:{-1.,1.})Beam.Bolt(P(27.,Base+17.)+F*(K*13.),F,R,2.7);
                for(double U:{.248,.752})Beam.Bolt(P(2.48,Bottom+(Top-Bottom)*U),F*Sign,Z,3.);
                // Stamped splice plates with a contrasting flanged heel.
                Beam.Block(P(27.,Base+19.5),F*12.,R*10.,Z*1.8,0x535960);
                if(!Road.Polar&&!Road.River)
                {
                    const auto Hub=P(10.,(Top+Bottom)*.5);
                    const auto Inward=-R*Sign;
                    auto Button=[&](FSkin& Batch,double Back,double Front,double Width,uint32 Paint)
                    {
                        const auto A=Hub+Inward*Back,B=Hub+Inward*Front;
                        auto Rim=[&](int K){
                            const double T=K*UE_DOUBLE_PI/8.;
                            return (F*(Sign*FMath::Cos(T))+Z*FMath::Sin(T))*Width;
                        };
                        for(int I=0;I<16;++I)
                        {
                            const auto U=Rim(I),V=Rim(I+1);
                            Batch.Face(A+U,B+U*.94,B+V*.94,A+V,Paint);
                            if(I&&I<15)
                            {
                                const uint32 K=Batch.Add(B+Rim(0)*.94,Inward,Paint);
                                Batch.Add(B+V*.94,Inward,Paint);Batch.Add(B+U*.94,Inward,Paint);
                                Batch.Mesh.ProcIndexBuffer.Append({K,K+1,K+2});
                            }
                        }
                    };
                    Button(Beam,-2.,5.,12.,0x423e38);
                    Button(Lens,5.,7.,10.4,0xff8c0c);
                    Button(Lens,7.,8.,8.7,0xffbc2b);
                    continue;
                }
                if(J%2==0||FMath::Abs(D-(Start+Stop)*.5)>330.)
                {
                    const auto Mid=P(6.6,(Top+Bottom)*.5);
                    Lens.Block(Mid+R*Sign*1.9,F*18.,R*3.1,Z*7.7,0x59402a);
                    Lens.Block(Mid-R*Sign*.9,F*16.8,R*1.7,Z*6.4,0xff920e);
                    Lens.Block(Mid-R*Sign*2.61+Z*3.4,F*14.,R*.18,Z*1.,0xffcc48);
                    for(double K:{-1.,1.})Beam.Bolt(Mid+F*(K*13.)-R*Sign*2.6,F*Sign,Z,1.52);
                }
            }
        }
        auto* Part=NewObject<UProceduralMeshComponent>(Owner,NAME_None,RF_Transient);
        Part->SetupAttachment(Owner->GetRootComponent());
        Part->SetMobility(Owner->GetRootComponent()->Mobility);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);Part->SetCanEverAffectNavigation(false);
        Part->SetReceivesDecals(false);Part->SetCullDistance(26000.f);
        auto Submit=[&](int Slot,FSkin& Skin,UMaterialInterface* Material){
            Skin.Mesh.bEnableCollision=false;
            Part->SetMaterial(Slot,Material?Material:Steel);
            Part->SetProcMeshSection(Slot,Skin.Mesh);
        };
        Submit(0,Beam,Zinc);
        Submit(1,Boot,Stone);
        Submit(2,Lens,Steel);
        if(!Drift.Mesh.ProcIndexBuffer.IsEmpty())
            Submit(3,Drift,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CircuitSnow.M_CircuitSnow")));
        Part->RegisterComponent();
        First=End-1;
    }
}
}
