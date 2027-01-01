#include "CRFoundryRace.h"
#include "Components/BoxComponent.h"
#include "CRFoundryRoad.h"
#include "CRFoundryRules.h"
#include "CRFoundryContact.h"
#include "CRFoundryRoadside.h"
#include "../CRAbilityIconGeometry.h"
#include "../CRMenuPreferences.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "ImageUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/MemoryReader.h"
#if !UE_BUILD_SHIPPING
#include "CRCourseClearance.inl"
#endif

namespace CRFoundryDevices
{
    // Geometry is exported in road-local centimetres from the same five
    // assemblies that are used for the browser circuit. Keep the two moving
    // heads separate from their gantries so animation only changes transforms.
    static bool LoadKit(UProceduralMeshComponent* Mesh,int32 Index,int32 Mobile,double Mirror)
    {
        const FString File=FPaths::ProjectContentDir()/TEXT("Foundry")/FString::Printf(TEXT("Machine%d-%d.bin"),Index,Mobile);
        TArray<uint8> Bytes;
        if(!FFileHelper::LoadFileToArray(Bytes,*File)||Bytes.Num()<12)return false;
        FMemoryReader Ar(Bytes,true);
        uint32 Tag=0;int32 V=0,I=0;Ar<<Tag<<V<<I;
        if(Tag!=0x31465243||V<=0||V>60000||I<=0||I>180000||I%3||Bytes.Num()!=12+44*V+I*4)return false;
        TArray<FVector> P,N;TArray<FVector2D> UV;TArray<FColor> Colors;TArray<int32> Triangles;
        P.Reserve(V);N.Reserve(V);UV.Reserve(V);Colors.Reserve(V);
        for(int32 J=0;J<V;J++)
        {
            float A[11];Ar.Serialize(A,sizeof(A));
            P.Emplace(A[0],A[1]*Mirror,A[2]);N.Emplace(A[3],A[4]*Mirror,A[5]);UV.Emplace(A[6],A[7]);
            Colors.Add(FLinearColor(A[8],A[9],A[10],1).ToFColor(false));
        }
        Triangles.SetNumUninitialized(I);Ar.Serialize(Triangles.GetData(),I*sizeof(int32));
        for(int32 K:Triangles)if(K<0||K>=V)return false;
        if(Mirror<0.)for(int32 J=0;J<I;J+=3)Swap(Triangles[J+1],Triangles[J+2]);
        Mesh->CreateMeshSection(0,P,Triangles,N,UV,Colors,TArray<FProcMeshTangent>(),false);
        return true;
    }
    template<typename T>
    static T* Add(ACRFoundryRace* Race,USceneComponent* Parent)
    {
        T* Piece=NewObject<T>(Race);
        Piece->SetMobility(EComponentMobility::Movable);
        Piece->SetupAttachment(Parent);
        Piece->SetCanEverAffectNavigation(false);
        if(auto* Primitive=Cast<UPrimitiveComponent>(Piece))
        {
            Primitive->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Primitive->SetGenerateOverlapEvents(false);
            Primitive->SetCastShadow(false);
            Primitive->SetReceivesDecals(false);
        }
        Piece->RegisterComponent();
        return Piece;
    }

    // A compact, non-colliding skin of castings, fittings and pipework. All
    // coordinates use the unscaled local frame of the matching exported kit.
    // The local mirror is applied once at upload, including the winding.
    struct FFabrication
    {
        TArray<FVector> P,N;
        TArray<FVector2D> UV;
        TArray<int32> Indices;
        TArray<FColor> Colors;
        const FVector X{1.,0.,0.},Y{0.,1.,0.},Z{0.,0.,1.};
        const FColor Iron=Paint(0x334052),Steel=Paint(0x8795a0),Rim=Paint(0xbcc6c6);
        const FColor Rubber=Paint(0x1d2634),Gold=Paint(0xffbb39),Ivory=Paint(0xffefd1);
        static FColor Paint(uint32 Hex)
        {
            return FLinearColor::FromSRGBColor(FColor(uint8(Hex>>16),uint8(Hex>>8),uint8(Hex))).ToFColor(false);
        }
        void Face(FVector A,FVector B,FVector C,FVector D,FColor Tint)
        {
            const FVector Normal=((B-A)^(D-A)).GetSafeNormal();
            const int32 V=P.Num();
            P.Append({A,B,C,D});N.Append({Normal,Normal,Normal,Normal});
            UV.Append({FVector2D(0,0),FVector2D(1,0),FVector2D(1,1),FVector2D(0,1)});
            Colors.Append({Tint,Tint,Tint,Tint});
            Indices.Append({V,V+2,V+1,V,V+3,V+2});
        }
        // Closed casting with a cut edge. Long edges catch a narrow highlight.
        void CastPart(FVector Centre,FVector A,FVector B,FVector H,FColor Tint,double Bevel)
        {
            if(((A^B)|H)<0.)A=-A;
            const FVector U=A.GetSafeNormal()*FMath::Min(Bevel,A.Size()*.74);
            const FVector V=B.GetSafeNormal()*FMath::Min(Bevel,B.Size()*.74);
            const FVector Outline[]={-A-B+U,A-B-U,A-B+V,A+B-V,A+B-U,-A+B+U,-A+B-V,-A-B+V};
            for(int32 I=0;I<8;++I)
            {
                const FVector L=Centre+Outline[I],R=Centre+Outline[(I+1)%8];
                Face(L-H,R-H,R+H,L+H,I%2?Steel:Tint);
            }
            for(int32 Side:{-1,1})
            {
                const FVector Axis=H.GetSafeNormal()*double(Side);
                const int32 Base=P.Num();
                for(int32 I=0;I<8;++I)
                {
                    P.Add(Centre+H*double(Side)+Outline[Side>0?I:7-I]);N.Add(Axis);
                    Colors.Add(Tint);UV.Add(FVector2D::ZeroVector);
                }
                for(int32 I=1;I<7;++I)Indices.Append({Base,Base+I+1,Base+I});
            }
        }
        void Tube(FVector A,FVector B,double Radius,FColor Tint,int32 Segments=8)
        {
            const FVector D=(B-A).GetSafeNormal();
            const FVector U=((FMath::Abs(D.Z)>.91?X:Z)^D).GetSafeNormal();
            const FVector V=D^U;
            const int32 Base=P.Num();
            for(int32 I=0;I<Segments;++I)
            {
                const double Angle=I*(2.*UE_DOUBLE_PI)/Segments;
                const FVector R=U*FMath::Cos(Angle)+V*FMath::Sin(Angle);
                P.Append({A+Radius*R,B+Radius*R});
                N.Append({R,R});Colors.Append({Tint,Tint});
                UV.Append({FVector2D(0,0),FVector2D(0,1)});
            }
            for(int32 I=0;I<Segments;++I)
            {
                const int32 L=Base+2*I,R=Base+2*((I+1)%Segments);
                Indices.Append({L,R+1,R,L,L+1,R+1});
                if(I>0&&I<Segments-1)
                    Indices.Append({Base,L,R,Base+1,R+1,L+1});
            }
        }
        void Band(FVector C,FVector A,FVector B,FColor Tint)
        {
            Face(C-A-B,C+A-B,C+A+B,C-A+B,Tint);
        }
        // Amber and graphite markings on a backed plate, only on the approach.
        void Caution(FVector C,double Width,double Height)
        {
            Band(C,Z*Height,Y*Width,Rubber);
            const double Gap=Width*.46;
            for(int J=-1;J<=1;++J)
                Band(C-X*.63+Y*(J*Gap),Z*(Height*.90)+Y*(Gap*.24),Y*(Gap*.24),Gold);
        }
        void Upload(ACRFoundryRace* Race,USceneComponent* Parent,UMaterialInterface* Material,double Mirror)
        {
            if(!Material||Indices.IsEmpty())return;
            if(Mirror<0.)
            {
                for(FVector& V:P)V.Y=-V.Y;
                for(FVector& V:N)V.Y=-V.Y;
                for(int32 I=0;I<Indices.Num();I+=3)Swap(Indices[I+1],Indices[I+2]);
            }
            auto* Mesh=Add<UProceduralMeshComponent>(Race,Parent);
            Mesh->CreateMeshSection(0,P,Indices,N,UV,Colors,TArray<FProcMeshTangent>(),false);
            Mesh->SetMaterial(0,Material);
            Mesh->SetCullDistance(33100.f);
        }
    };
    // The moving parts share the local frame of the gameplay box. Build
    // both sides so that looking back does not expose a paper-thin fascia.
    static void RamCasting(ACRFoundryRace* Race,USceneComponent* Parent,UMaterialInterface* Material,int32 Type,double Mirror)
    {
        FFabrication M;
        const FVector X=M.X,Y=M.Y,Z=M.Z;
        const FColor Amber=M.Paint(0xf39822),Sun=M.Paint(0xffbf35),Seal=M.Paint(0x121b25);
        const FColor Highlight=M.Paint(0x536170),Claret=M.Paint(0xad3830);
        const bool Press=Type==0;
        const double Depth=Press?144.:118.,Half=Press?536.:535.,MaxZ=Press?146.:136.;
        const FVector Centre=Press?FVector(0.,-424.,147.):FVector(0.,-414.,143.);
        // Superelliptic shoulder joining a smoothly radiused plate to its
        // inset face. The corners follow the casting, including the bevel.
        auto Frame=[&](FVector Origin,double H,double W,double D,double Radius,FColor Colour,FColor Lip){
            auto V=[&](int32 J,double Inset,double Along){
                const int32 Q=(J%20)/5;
                const double Phi=UE_DOUBLE_PI*.5*(Q+(J%5)/4.);
                return Origin+Y*((Q==0||Q==3?1.:-1.)*(W-Radius)+(Radius-Inset)*FMath::Cos(Phi))
                    +Z*((Q<2?1.:-1.)*(H-Radius)+(Radius-Inset)*FMath::Sin(Phi))+X*Along;
            };
            const double Shoulder=FMath::Min(11.,D*.52);
            for(int32 I=0;I<20;I++)
            {
                M.Face(V(I,0.,-D+Shoulder),V(I+1,0.,-D+Shoulder),V(I+1,0.,D-Shoulder),V(I,0.,D-Shoulder),Colour);
                for(double Side:{-1.,1.}){
                    const FVector P=V(I,Shoulder,Side*D),Q=V(I+1,Shoulder,Side*D);
                    M.Face(P,Q,V(I+1,0.,Side*(D-Shoulder)),V(I,0.,Side*(D-Shoulder)),Lip);
                    const int32 K=M.P.Num();const FVector C=Origin+X*(Side*D),N=X*Side;
                    M.P.Append({C,P,Q});M.N.Append({N,N,N});M.Colors.Append({Colour,Colour,Colour});
                    M.UV.Append({FVector2D::ZeroVector,FVector2D::ZeroVector,FVector2D::ZeroVector});
                    if(Side>0.)M.Indices.Append({K,K+2,K+1});else M.Indices.Append({K,K+1,K+2});
                }
            }
        };
        Frame(Centre,MaxZ,Half,Press?Depth-24.:66.,42.,M.Iron,Highlight);
        if(Press){
            for(double Along:{-700.,-140.}){
                const FVector Pivot=Y*Along+Z*266.;
                M.Tube(Pivot,Pivot+Z*26.,68.,M.Steel,16);
                M.Tube(Pivot+Z*9.,Pivot+Z*24.,73.,Amber,16);
                for(double Sign:{-1.,1.}){
                    const FVector Seat=Pivot+Y*(Sign*54.)-X*32.;
                    M.Tube(Seat+Z*21.,Seat+Z*27.,7.,M.Steel,6);
                }
            }
        }
        for(double Side:{-1.,1.}){
            const FVector Front=Side*X;
            if(Press){
                const FVector O=Centre+Front*(Depth-16.);
                Frame(O,113.,502.,11.,32.,Seal,Highlight);
                for(double HeightSign:{-1.,1.})
                {
                    M.Band(O+Front*11.74+Z*(HeightSign*103.),Z*5.,Y*461.,Highlight);
                    for(int32 Bolt=-3;Bolt<=3;++Bolt)
                    {
                        const FVector Start=O+Y*(Bolt*138.)+Z*(HeightSign*104.)+Front*11.;
                        M.Tube(Start,Start+Front*3.,6.,M.Rim,6);
                    }
                }
                // Diagonal bands on a replaceable safety strip. Leave the two
                // ends clear for the exposed, sliding guide shafts.
                for(int32 J=-2;J<=2;++J)
                    M.Band(O+Y*(J*133.)+Front*11.7,Z*96.+Y*45.,Y*(-Side*34.),Sun);
                for(double Dir:{-1.,1.}){
                    const FVector Guide=O+Y*(Dir*420.)-Front*6.;
                    M.Tube(Guide-Z*82.,Guide+Z*82.,20.,M.Rim,14);
                    for(double Lift:{-94.,64.}){
                        M.Tube(Guide+Z*Lift,Guide+Z*(Lift+30.),21.,M.Iron,14);
                        M.Tube(Guide+Z*(Lift+9.),Guide+Z*(Lift+19.),22.,M.Gold,14);
                    }
                }
                for(double Dir:{-1.,1.})for(double H:{-110.,110.}){
                    const FVector B=Centre+Front*(Depth-25.)+Y*(Dir*492.)+Z*H;
                    M.Tube(B,B+Front*21.,16.,Claret,12);M.Tube(B+Front*20.,B+Front*24.,8.,M.Rim,6);
                }
            }else{
                // The wide body remains continuous behind the two bellows.
                // Compress each rib into the same local box as the moving ram.
                const FVector Fascia=Centre+Front*66.;
                Frame(Fascia,116.,514.,6.,29.,Highlight,M.Steel);
                for(double HeightSign:{-1.,1.})
                    M.Band(Fascia+Front*6.8+Z*(HeightSign*89.),Z*5.,Y*341.,M.Steel);
                // Rounded rubber contact shoe recessed between the bellows.
                const FVector Shoe=Fascia+Front*19.;
                Frame(Shoe,84.,174.,16.,30.,Seal,M.Paint(0x303443));
                for(int32 J=-3;J<=3;++J){
                    const FVector Rib=Shoe+Front*15.+Y*(43.*J);
                    M.CastPart(Rib,Y*15.,Z*62.,Front*8.,M.Paint(0x22252c),10.);
                }
                for(double Across:{-745.,-83.}){
                    const FVector Mount=Y*Across+Z*140.+Front*73.;
                    Frame(Mount,119.,143.,12.,44.,Amber,Sun);
                    Frame(Mount+Front*12.,98.,110.,4.,39.,M.Iron,M.Steel);
                    for(double U:{-116.,116.})for(double H:{-89.,89.}){
                        const FVector Pin=Mount+Front*12.3+Y*U+Z*H;
                        M.Tube(Pin,Pin+Front*3.,9.,Seal,8);
                        M.Tube(Pin+Front*3.,Pin+Front*6.,5.,M.Rim,6);
                    }
                    // Bellows have a rounded return profile. In side view
                    // each fold is a visible ridge instead of a painted ring.
                    constexpr double Axial[]={15.,17.,19.,21.,23.,25.,27.,29.,31.,33.,35.,37.,39.,42.,44.,44.8};
                    constexpr double Radius[]={89.,91.,90.,80.,86.,88.,87.,79.,84.,85.,83.,75.,79.,78.,69.,54.};
                    constexpr int32 Steps=24;
                    const int32 First=M.P.Num();
                    for(int32 J=0;J<UE_ARRAY_COUNT(Axial);++J){
                        const int32 Prev=FMath::Max(J-1,0),Next=FMath::Min(J+1,15);
                        const double Grade=(Radius[Next]-Radius[Prev])/(Axial[Next]-Axial[Prev]);
                        for(int32 K=0;K<Steps;++K){
                            const double Q=K*(2.*UE_DOUBLE_PI/Steps);
                            const auto Radial=Y*FMath::Cos(Q)+Z*FMath::Sin(Q);
                            M.P.Add(Mount+Front*Axial[J]+Radial*Radius[J]);
                            M.N.Add((Radial-Front*Grade).GetSafeNormal());
                            M.Colors.Add(J==3||J==7||J==11?Seal:J%4==1?M.Paint(0x50505a):M.Paint(0x282c39));
                            M.UV.Add(FVector2D(K/double(Steps),J/15.));
                            if(!J)continue;
                            const int32 A=First+J*Steps+K,B=First+J*Steps+(K+1)%Steps;
                            if(Side>0.)M.Indices.Append({A-Steps,A,B,A-Steps,B,B-Steps});
                            else M.Indices.Append({A-Steps,B,A,A-Steps,B-Steps,B});
                        }
                    }
                    M.Tube(Mount+Front*43.,Mount+Front*44.9,54.,M.Paint(0x363745),24);
                    const FVector Beacon=Y*Across+Z*250.+Front*84.;
                    M.Tube(Beacon,Beacon+Front*10.,24.,M.Iron,14);
                    M.Tube(Beacon+Front*10.,Beacon+Front*13.,21.,Seal,14);
                }
            }
        }
#if !UE_BUILD_SHIPPING
        for(const FVector& V:M.P){
            const FVector Q=(V-Centre).GetAbs();
            if(!ensureMsgf(Q.X<=Depth+.05&&Q.Y<=Half+.05&&Q.Z<=MaxZ+.05,TEXT("Casting outside head bounds")))return;
        }
#endif
        M.Upload(Race,Parent,Material,Mirror);
    }
    static void VentRings(FFabrication& M){
        // Steam exits at each local nozzle centre, common with MoveDevices.
        for(int I=0;I<3;++I){
            const FVector O=M.Y*(102.+335.*I)+M.Z*13.;
            M.Tube(O-M.Z*3.,O+M.Z*2.,118.,M.Steel,24);
            M.Tube(O+M.Z*2.,O+M.Z*4.,109.,M.Iron,24);
            for(double Angle:{.25,.75,1.25,1.75}){
                const FVector Axis=M.X*FMath::Cos(UE_DOUBLE_PI*Angle)+M.Y*FMath::Sin(UE_DOUBLE_PI*Angle);
                const FVector Across=M.Z^Axis;
                const FVector Edge=O+Axis*131.;
                M.Band(Edge+M.Z*6.,Across*37.,Axis*9.,M.Gold);
            }
            for(int J=0;J<24;J++){
                const FVector A=M.X*FMath::Cos(J*UE_DOUBLE_PI/12.)+M.Y*FMath::Sin(J*UE_DOUBLE_PI/12.);
                const FVector B=M.X*FMath::Cos((J+1)*UE_DOUBLE_PI/12.)+M.Y*FMath::Sin((J+1)*UE_DOUBLE_PI/12.);
                const FVector P=O+M.Z*5.;
                M.Face(P+A*116.,P+B*116.,P+B*101.,P+A*101.,M.Gold);
            }
            M.Tube(O+M.Z*4.,O+M.Z*5.,97.,M.Rubber,24);
            for(int J=-3;J<=3;J++){
                const double Len=FMath::Sqrt(94.*94.-J*J*24.*24.);
                M.Band(O+M.Y*(24.*J)+M.Z*5.7,M.X*Len,M.Y*4.,M.Steel);
            }
            for(int J=0;J<8;++J){
                const FVector P=O+M.X*(113.*FMath::Cos(J*UE_DOUBLE_PI*.25))+M.Y*(113.*FMath::Sin(J*UE_DOUBLE_PI*.25));
                M.Tube(P+M.Z*2.,P+M.Z*4.,5.,M.Rim,6);
            }
        }
    }
    static void DressDevice(ACRFoundryRace* Race,USceneComponent* Fixed,UMaterialInterface* Material,
                            int32 Type,double Mirror,bool Polar,bool River)
    {
        if(!Material)return;
        FFabrication M;
        const FVector X=M.X,Y=M.Y,Z=M.Z;
        const FColor Panel=FFabrication::Paint(Polar?0xce5429:River?0x42778a:0xbf5b2b);
        const FColor Cover=Polar?M.Ivory:M.Steel;
        if(Type==0)
        {
            // Fixed pedestals are outside the head's 962 cm lateral limit.
            // Brace the crosshead from the outer edges of the two guide towers.
            for(double Side:{-1.,1.})
            {
                const FVector Base=Y*(1092.*Side);
                M.CastPart(Base+Z*34.,X*148.,Y*102.,Z*48.,M.Iron,24.);
                M.CastPart(Base+Z*84.,X*140.,Y*99.,Z*10.,M.Steel,17.);
                M.CastPart(Base+Z*324.,X*79.,Y*82.,Z*242.,M.Iron,20.);
                const FVector Fascia=Base-X*113.+Z*336.;
                M.CastPart(Fascia,Y*77.,Z*248.,X*9.,M.Steel,13.);
                for(int32 K=-1;K<2;++K)
                    M.Band(Fascia-X*9.5+Z*(K*143.),Z*38.,Y*72.+Z*(Side*29.),FFabrication::Paint(0xbc392a));
                for(double J:{-1.,1.})
                {
                    M.Tube(Fascia+Y*(J*67.)-Z*233.,Fascia+Y*(J*67.)+Z*226.,6.,M.Iron);
                    const FVector Foot=Base-X*113.+Y*(J*74.);
                    M.Tube(Foot+Z*95.,Foot+Z*111.,12.,M.Rim,6);
                }
                M.CastPart(Base+Z*564.,X*93.,Y*88.,Z*12.,M.Iron,18.);
                M.Caution(Base-X*149.+Z*42.,72.,23.);
                for(double Edge:{-1.,1.})
                {
                    const FVector Bearing=Base+Y*(Edge*63.);
                    M.Tube(Bearing+Z*94.,Bearing+Z*735.,11.,M.Steel);
                    for(double Lift:{105.,531.,705.})
                        M.Tube(Bearing+Z*Lift,Bearing+Z*(Lift+21.),16.,M.Iron);
                    const FVector Bolt=Base+Y*(Edge*59.)-X*105.;
                    M.Tube(Bolt+Z*93.,Bolt+Z*103.,10.,M.Rim,6);
                }
                // Visible hydraulic line and a pair of flanged inspection caps.
                const FVector Pipe=Base-X*91.+Y*(Side*22.);
                M.Tube(Pipe+Z*94.,Pipe+Z*648.,10.,M.Gold);
                M.Tube(Pipe+Z*648.,Base+Z*692.,10.,M.Gold);
                for(double Level:{155.,300.,511.})
                    M.Tube(Pipe+Z*Level,Pipe+Z*(Level+14.),13.,M.Iron);
                const FVector Pivot=Base+Z*644.-X*108.;
                M.Tube(Pivot+X*28.,Pivot-X*12.,47.,M.Iron,12);
                M.Tube(Pivot-X*12.,Pivot-X*19.,36.,M.Steel,12);
                M.Tube(Pivot-X*19.,Pivot-X*23.,21.,Panel,10);
                M.Tube(Base+Z*657.,Base-Y*(Side*89.)+Z*802.,18.,M.Iron);
                // Sweep the top outer corners of the portal. The flanges
                // follow the transition from the side columns to the header.
                for(int32 K=0;K<9;K++){
                    auto Corner=[&](int32 J){
                        const double R=J*UE_DOUBLE_PI/18.;
                        return Base-X*116.-Y*(Side*103.*(1.-FMath::Cos(R)))+Z*(674.+254.*FMath::Sin(R));
                    };
                    M.Tube(Corner(K),Corner(K+1),31.,K==4?Panel:M.Iron,10);
                }
            }
            // Drive train cover and service railing above the maximum stroke.
            M.CastPart(Z*1093.,X*109.,Y*981.,Z*11.,Cover,19.);
            for(double Side:{-1.,1.})
            {
                const FVector A=X*(Side*92.)+Z*1102.;
                M.Tube(A-Y*951.+Z*79.,A+Y*951.+Z*79.,4.5,M.Gold,6);
                M.Tube(A-Y*951.+Z*36.,A+Y*951.+Z*36.,3.2,M.Iron,5);
                for(int32 J=-5;J<=5;++J)
                    M.Tube(A+Y*(190.*J),A+Y*(190.*J)+Z*81.,4.4,M.Steel,6);
            }
            for(double Lateral:{-700.,-140.})
            {
                const FVector C=Y*Lateral+Z*1103.;
                const FVector Sleeve=Y*Lateral;
                M.Tube(Sleeve+Z*797.,Sleeve+Z*1016.,67.,M.Gold,20);
                for(double H:{797.,825.,965.,994.})
                    M.Tube(Sleeve+Z*H,Sleeve+Z*(H+17.),76.,M.Iron,18);
                // Visible cylinder barrels on the front of the fixed header.
                // The actual telescoping rods run behind the header.
                const FVector Barrel=Sleeve-X*155.;
                M.Tube(Barrel+Z*797.,Barrel+Z*1061.,43.,M.Rim,20);
                M.Tube(Barrel+Z*926.,Barrel+Z*1056.,53.,M.Gold,18);
                for(double Lift:{794.,921.,1047.}){
                    M.Tube(Barrel+Z*Lift,Barrel+Z*(Lift+21.),61.,M.Iron,16);
                    M.Tube(Barrel+Z*(Lift+6.),Barrel+Z*(Lift+13.),63.,M.Steel,16);
                    M.Tube(Barrel+Z*(Lift+11.),Sleeve+Z*(Lift+11.),11.,M.Iron);
                }
                M.Tube(Barrel+Z*1065.,Barrel+Z*1080.,36.,M.Rim,12);
                M.Tube(C,C+Z*63.,61.,M.Iron,12);
                M.Tube(C+Z*61.,C+Z*75.,68.,M.Steel,12);
                M.Tube(C+Z*75.,C+Z*84.,49.,Panel,12);
            }
        }
        else if(Type==1)
        {
            // The boiler skid backs onto the vent bank. Keep the ports and the
            // signal lens on the short end unobstructed.
            M.CastPart({-7.,1157.,18.},X*355.,Y*158.,Z*37.,M.Iron,28.);
            M.CastPart({-7.,1157.,52.},X*355.,Y*158.,Z*9.,Cover,16.);
            for(double Side:{-1.,1.})
            {
                const FVector Corner=X*(Side*304.)+Y*1320.;
                M.CastPart(Corner+Z*279.,X*24.,Y*24.,Z*224.,M.Steel,9.);
                M.Tube(Corner+Z*493.,Corner+Z*516.,34.,M.Iron);
                M.Tube(Corner+Z*372.,Corner-X*(Side*126.)+Z*498.,10.,M.Steel);
                M.Tube(Corner+Z*63.,Corner-Y*297.+Z*65.,11.,Panel);
                M.Caution({-363.,1157.+Side*69.,22.},53.,21.);
            }
            // Recessed front casing on the hot side of the vent bank.
            for(double Side:{-1.,1.}){
                const FVector LampFoot=X*(Side*289.)+Y*1031.+Z*455.;
                M.Tube(LampFoot,LampFoot+Z*11.,34.,M.Iron,12);
                M.Tube(LampFoot+Z*11.,LampFoot+Z*49.,24.,M.Gold,12);
                M.Tube(LampFoot+Z*49.,LampFoot+Z*56.,24.,M.Iron,12);
                M.Tube(LampFoot-Z*158.,LampFoot,9.,M.Iron);
            }
            const FVector Header=Y*1323.+Z*510.;
            M.Tube(Header-X*323.,Header+X*323.,24.,Panel,12);
            for(double Lateral:{-289.,-104.,104.,289.})
                M.Tube(Header+X*(Lateral-7.),Header+X*(Lateral+7.),31.,M.Iron,10);
            // Twin relief stacks with collars, rain caps and diagonal braces.
            for(double Station:{-181.,181.})
            {
                const FVector Stack=Header+X*Station;
                M.Tube(Stack,Stack+Z*121.,19.,M.Steel,10);
                M.Tube(Stack+Z*43.,Stack+Z*61.,23.,M.Iron);
                M.Tube(Stack+Z*108.,Stack+Z*127.,26.,M.Gold);
                M.Tube(Stack+Z*127.,Stack+Z*136.,32.,Cover,10);
                M.Tube(Stack+Z*33.,Stack-Y*132.-Z*47.,11.,Panel);
            }
            // Stop valves on the two outer elbows. Cylinder caps use radial
            // normals, so build the instrument face separately for legibility.
            const FColor Red=M.Paint(0xef3023);
            for(double Station:{-162.,162.}){
                const FVector Hub=X*Station+Y*990.+Z*349.;
                M.Tube(Hub,Hub+Y*85.,12.,M.Rim,10);
                M.Tube(Hub+Y*39.,Hub+Y*68.,33.,M.Iron,12);
                M.Tube(Hub+Y*36.,Hub+Y*42.,35.,M.Gold,12);
                for(int32 K=0;K<20;++K){
                    const double A=K*UE_DOUBLE_PI*.1,B=(K+1)*UE_DOUBLE_PI*.1;
                    const FVector R=X*FMath::Cos(A)+Z*FMath::Sin(A);
                    const FVector T=X*FMath::Cos(B)+Z*FMath::Sin(B);
                    M.Tube(Hub+R*56.,Hub+T*56.,8.,Red,6);
                    if(K%4==0)M.Tube(Hub+Y*4.,Hub+R*56.,6.,Red,6);
                }
                M.Tube(Hub-Y*9.,Hub+Y*12.,17.,Red,12);
                M.Tube(Hub-Y*14.,Hub-Y*9.,10.,M.Rim,6);
            }
            const FVector Dial=Y*991.+Z*406.;
            M.Tube(Dial+Y*32.,Dial+Y*132.,26.,M.Steel,12);
            M.Tube(Dial,Dial+Y*42.,69.,M.Iron,24);
            M.Tube(Dial-Y*4.,Dial+Y*8.,72.,M.Rim,24);
            for(int32 K=0;K<24;++K){
                const double A=K*UE_DOUBLE_PI/12.,B=(K+1)*UE_DOUBLE_PI/12.;
                const FVector R=X*FMath::Cos(A)+Z*FMath::Sin(A);
                const FVector T=X*FMath::Cos(B)+Z*FMath::Sin(B);
                const FVector P=Dial-Y*5.;
                M.Face(P+R*62.,P+T*62.,P+T*.5,P+R*.5,M.Ivory);
                if(K<=15||K>=21)M.Band(P-Y*1.6+R*50.,R*(K%3?6.:10.),(-X*FMath::Sin(A)+Z*FMath::Cos(A))*2.8,K>=21||K==0?Red:M.Rubber);
            }
            M.Band(Dial-Y*9.+X*10.+Z*14.,X*17.+Z*23.,Z*2.7-X*3.6,Red);
            M.Tube(Dial-Y*12.,Dial-Y*6.,8.,M.Iron,10);
            // Side inspection box and recessed horizontal vent slats.
            const FVector Box=X*329.+Y*1131.+Z*234.;
            M.CastPart(Box,Y*118.,Z*111.,X*32.,Panel,17.);
            M.CastPart(Box+X*33.,Y*96.,Z*83.,X*4.,M.Iron,13.);
            for(int32 J=-3;J<=3;++J)
                M.CastPart(Box+X*40.+Z*(J*19.),X*6.,Z*5.,Y*87.,M.Steel,2.);
        }
        else
        {
            // Side ram retracts through the entire housing. Only add the
            // shallow sill below Z=7, the roll cage beyond |X|=121,
            // and service gear on its roof above Z=280.
            const FVector C=Y*(-1159.);
            M.CastPart(C-Z*8.,X*164.,Y*179.,Z*13.,M.Iron,26.);
            for(double Side:{-1.,1.})
            {
                const FVector Wall=C+X*(Side*154.);
                M.CastPart(Wall+Z*38.,X*22.,Y*163.,Z*39.,M.Steel,13.);
                M.CastPart(Wall+Z*308.,X*22.,Y*165.,Z*16.,M.Iron,12.);
                for(double Edge:{-1.,1.})
                {
                    const FVector Leg=Wall+Y*(Edge*125.);
                    M.Tube(Leg+Z*62.,Leg+Z*308.,13.,M.Steel);
                    M.Tube(Leg+Z*72.,Leg+Z*97.,18.,M.Gold);
                    M.Tube(Leg+Z*281.,Leg+Z*297.,18.,M.Iron);
                }
                M.Tube(Wall+Y*116.+Z*98.,Wall-Y*115.+Z*282.,7.,Panel);
                if(Side>0.)M.Tube(Wall-Y*116.+Z*98.,Wall+Y*115.+Z*282.,7.,Panel);
                else M.Tube(Wall-Y*116.+Z*98.,Wall+Y*115.+Z*151.,7.,Panel);
            }
            M.Caution(C-X*177.+Z*39.,116.,23.);
            M.CastPart(C+Z*331.,X*163.,Y*173.,Z*12.,Cover,28.);
            for(double Edge:{-1.,1.})
            {
                const FVector Line=C+X*(Edge*134.)+Z*363.;
                M.Tube(Line-Y*103.,Line+Y*103.,9.,M.Iron);
                for(double Side:{-1.,1.})
                    M.Tube(Line+Y*(Side*103.)-Z*21.,Line+Y*(Side*103.)+Z*6.,10.,M.Iron);
                // Amber marker pair sits on the fixed cage, above the ram
                // even at full extension. The central status light stays clear.
                const FVector Beacon=C+X*(Edge*95.)+Y*106.+Z*343.;
                M.Tube(Beacon,Beacon+Z*15.,37.,M.Iron,14);
                M.Tube(Beacon+Z*15.,Beacon+Z*72.,28.,M.Paint(0xffcd28),16);
                for(double Lift:{17.,62.})
                    M.Tube(Beacon+Z*Lift,Beacon+Z*(Lift+4.),29.,M.Gold,16);
                M.Tube(Beacon+Z*72.,Beacon+Z*80.,32.,M.Iron,14);
                for(double A:{.25,.75,1.25,1.75}){
                    const FVector Guard=Beacon+X*(30.*FMath::Cos(UE_DOUBLE_PI*A))+Y*(30.*FMath::Sin(UE_DOUBLE_PI*A));
                    M.Tube(Guard+Z*12.,Guard+Z*76.,2.8,M.Steel,5);
                }
            }
        }
#if !UE_BUILD_SHIPPING
        // Every added face must lie entirely outside the carriageway and
        // swept range of the mechanism. Check before reflecting the kit.
        for(int32 I=0;I<M.Indices.Num();I+=3)
        {
            FBox Bounds(ForceInit);
            for(int32 J=0;J<3;++J)Bounds+=M.P[M.Indices[I+J]];
            const bool ClearRoad=Bounds.Min.Y>975.||Bounds.Max.Y< -975.||Bounds.Min.Z>790.;
            const bool ClearArm=Type!=2||Bounds.Min.X>121.||Bounds.Max.X< -121.
                               ||Bounds.Min.Z>280.||Bounds.Max.Z<7.;
            if(!ensureMsgf(ClearRoad&&ClearArm,TEXT("Machinery trim enters a live travel zone, type %d"),Type))return;
        }
#endif
        if(Type==1)VentRings(M);
        M.Upload(Race,Fixed,Material,Mirror);
    }
}

void ACRFoundryRace::BuildDevices()
{
    using namespace CRFoundryRules;
    using namespace CRFoundryDevices;
    if(GetNetMode()==NM_DedicatedServer)return;
    const double L=Track.Length();
    auto* Sphere=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* Cylinder=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    auto* Paint=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype"));
    auto* Soft=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Abilities/M_SoftFX.M_SoftFX"));
    auto* Surface=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CourseSurface.M_CourseSurface"));
    if(!Sphere||!Cylinder||!Paint){UE_LOG(LogTemp,Error,TEXT("CR_FOUNDRY missing basic device asset"));return;}
    auto* DeviceSteel=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CourseSteel.M_CourseSteel"));
    auto* KitMaterial=UMaterialInstanceDynamic::Create(DeviceSteel?DeviceSteel:(Surface?Surface:Paint),this);
    TArray<uint8> Encoded;
    if(FFileHelper::LoadFileToArray(Encoded,*(FPaths::ProjectContentDir()/TEXT("Foundry/MechanismAtlas.png"))))
        if(auto* Map=FImageUtils::ImportBufferAsTexture2D(Encoded))KitMaterial->SetTextureParameterValue(TEXT("BaseMap"),Map);
    auto* Piston=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CircuitPiston.M_CircuitPiston"));
    auto Tint=[&](FLinearColor Color,UMaterialInterface* Finish=nullptr)
    {
        auto* MID=UMaterialInstanceDynamic::Create(Finish?Finish:Paint,this);
        MID->SetVectorParameterValue(TEXT("Color"),Color);
        return MID;
    };
    auto* Chrome=Tint(FLinearColor(.61f,.69f,.8f),Piston);
    auto Primitive=[&](USceneComponent* Group,UStaticMesh* Asset,UMaterialInterface* Material,FVector Origin,FVector Scale)
    {
        auto* M=Add<UStaticMeshComponent>(this,Group);
        M->SetStaticMesh(Asset);M->SetMaterial(0,Material);
        M->SetRelativeLocation(Origin);M->SetRelativeScale3D(Scale);
        M->SetCullDistance(23000.f);
        return M;
    };
    for(int32 I=0;I<TrapCount;I++)
    {
        auto& Device=Mechanisms[I];
        const auto& T=Hazard(I,Track.River,Track.Polar);
        const int32 Type=T.Mechanism;
        const double D=L*T.Position;
        auto* Fixed=Add<USceneComponent>(this,GetRootComponent());
        Fixed->SetWorldLocationAndRotation(Track.Point(D),Track.Rotation(D));
        const double Scale=CRFoundryContact::WidthScale(Track.River);
        // Keep the striped face and status lenses pointing toward traffic.
        // Mirroring only the lateral axis also keeps the steam vents aligned.
        const double Mirror=Type==1?-T.Direction:T.Direction;
        Device.Signal=CRFoundryRoadside::BuildSignal(this,Track,I);
        Fixed->SetRelativeScale3D(FVector(1.,Scale,1.));
        auto* Head=Add<USceneComponent>(this,Fixed);
        Device.Head=Head;
        if(Type!=1)
        {
            // A kinematic body follows the same transform as the visible machinery.
            // Damage comes from the swept contact below, even when Chaos stops a nose early.
            auto* Block=Add<UBoxComponent>(this,Head);
            Block->SetBoxExtent(Type==0?FVector(144,536,146):FVector(118,535,136));
            Block->SetRelativeLocation(Type==0?FVector(0,-424.*Mirror,147):FVector(0,-414.*Mirror,143));
            Block->SetCollisionObjectType(ECC_WorldDynamic);
            Block->SetCollisionResponseToAllChannels(ECR_Block);
            Block->SetCollisionResponseToChannel(ECC_Camera,ECR_Ignore);
            Block->SetCollisionResponseToChannel(ECC_Visibility,ECR_Ignore);
            Block->ComponentTags.Add(TEXT("CR_MachineHead"));
            Block->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            Device.Blocker=Block;
        }
        for(int32 K=0;K<(Type==1?1:2);K++)
        {
            if(K&&Surface){
                RamCasting(this,Head,Piston?Piston:Surface,Type,Mirror);
                continue;
            }
            auto* Section=Add<UProceduralMeshComponent>(this,K?Head:Fixed);
            if(!LoadKit(Section,Type,K,Mirror))UE_LOG(LogTemp,Error,TEXT("CR_FOUNDRY mechanism missing %d-%d"),I,K);
            Section->SetMaterial(0,KitMaterial);
            Section->SetCastShadow(true);
            Section->SetCullDistance(33100.f);
        }
        DressDevice(this,Fixed,DeviceSteel?DeviceSteel:Surface,Type,Mirror,Track.Polar,Track.River);
        auto* Lens=Tint(FLinearColor(1.f,.31f,.04f));
        Device.Warning=Lens;
        auto Lamp=[&](USceneComponent* Base,double X,double Y,double Z,double Radius)
        {
            Primitive(Base,Sphere,Lens,FVector(X,Y*Mirror,Z),FVector(Radius*.0098,Radius*.02,Radius*.02));
        };
        if(Type==0)
        {
            Lamp(Fixed,-174.,-420.,899.,51.);
            for(double Side:{-1.,1.})Lamp(Fixed,-150.,Side*1080.,729.,22.);
            for(int32 J=0;J<2;J++)
                Device.Rams[J]=Primitive(Fixed,Cylinder,Chrome,FVector(0,J?-140.:-700.,510),FVector(.72,.72,4.94));
        }
        else if(Type==1)
        {
            Lamp(Fixed,-365.,1178.,355.,38.6);
            auto* Mist=UMaterialInstanceDynamic::Create(Soft?Soft:Paint,this);
            Mist->SetVectorParameterValue(TEXT("Color"),FLinearColor(.95f,.89f,.78f));
            Mist->SetScalarParameterValue(TEXT("Opacity"),.39f);
            for(int32 J=0;J<15;J++)
                Device.Steam.Add(Primitive(Fixed,Sphere,Mist,FVector::ZeroVector,FVector(1)));
        }
        else
        {
            Lamp(Fixed,-164.,-1126.,228.,31.);
            for(double Y:{-745.,-83.})Lamp(Head,-98.,Y,250.,18.5);
            for(int32 J=0;J<2;J++)
            {
                auto* Rod=Primitive(Fixed,Cylinder,Chrome,FVector(0,-990.*Mirror,J?172.:70.),FVector(.52,.52,.7));
                Rod->SetRelativeRotation(FRotator(0,0,90));
                Device.Rams[J]=Rod;
            }
        }
    }

    CRFoundryOrbs::Build(*this,Orbs);
    MoveDevices();
}

void ACRFoundryRace::MoveDevices()
{
    using namespace CRFoundryRules;
    if(GetNetMode()==NM_DedicatedServer)return;
#if !UE_BUILD_SHIPPING
    CRCourseClearance::Check(*this);
#endif
    for(int32 I=0;I<TrapCount;I++)
    {
        const auto& T=Hazard(I,Track.River,Track.Polar);
        const int32 Type=T.Mechanism;
        const float Q=Opening(I,Elapsed,Track.River);
        auto& Device=Mechanisms[I];
        if(!Device.Head.IsValid())continue;
        using CRFoundryContact::ESignal;
        const ESignal State=CRFoundryContact::State(T,Elapsed,Q);
        if(auto* Panel=Device.Signal.Get())
        {
            const int32 Visible=2+static_cast<int32>(State);
            if(!Panel->IsMeshSectionVisible(Visible))
                for(int32 J=2;J<5;++J)Panel->SetMeshSectionVisible(J,J==Visible);
        }
        if(auto* Lens=Device.Warning.Get())
        {
            FLinearColor Color=State==ESignal::Stop?FLinearColor(5.2f,.054f,.022f):FLinearColor(.06f,3.5f,1.25f);
            if(State==ESignal::Warning)
            {
                const float Pulse=.77f+.23f*FMath::Cos(Elapsed*11.f);
                Color=FLinearColor(4.5f*Pulse,1.25f*Pulse,.014f);
            }
            Lens->SetVectorParameterValue(TEXT("Color"),Color);
        }
        if(Type==0)
        {
            const double Stroke=(1.-Q)*CRFoundryContact::PressLift;
            Device.Head->SetRelativeLocation(FVector(0,0,Stroke));
            for(auto& Link:Device.Rams)if(auto* Rod=Link.Get())
            {
                auto Origin=Rod->GetRelativeLocation();Origin.Z=.5*(1066.+Stroke);
                Rod->SetRelativeLocation(Origin);Rod->SetRelativeScale3D(FVector(.72,.72,(494.-Stroke)*.01));
            }
        }
        else if(Type==1)
        {
            for(int32 J=0;J<Device.Steam.Num();J++)if(auto* Cloud=Device.Steam[J].Get())
            {
                const bool Active=Q>=.13f;
                if(Cloud->IsVisible()!=Active)Cloud->SetVisibility(Active);
                if(!Active)continue;
                const float Age=FMath::Frac((J%5)*.2f+Elapsed*1.35f+(J/5)*.35f);
                const double Width=FMath::Sqrt(Q)*(.63+2.*Age)*(1.-Age*Age*.65);
                Cloud->SetRelativeLocation(FVector(20.*FMath::Cos(4.*Age+J),-T.Direction*(102.+335.*(J/5)+62.*Age*Age+22.*Age*FMath::Sin(7.*Age-J)),14.+(42.+518.*Age)*Q));
                Cloud->SetRelativeScale3D(FVector(Width,Width,1.86*Q));
            }
        }
        else
        {
            const double Stroke=-CRFoundryContact::ArmRetraction*(1.-Q);
            Device.Head->SetRelativeLocation(FVector(0,T.Direction*Stroke,0));
            const bool Exposed=122.+Stroke>=-960.;
            if(Device.Head->IsVisible()!=Exposed)Device.Head->SetVisibility(Exposed,true);
            for(auto& Link:Device.Rams)if(auto* Rod=Link.Get())
            {
                const double End=-915.+Stroke;
                Rod->SetVisibility(End>-1008.);
                auto Origin=Rod->GetRelativeLocation();Origin.Y=T.Direction*.5*(End-1031.);
                Rod->SetRelativeLocation(Origin);Rod->SetRelativeScale3D(FVector(.52,.52,FMath::Max(.01,(End+1031.)*CRFoundryContact::WidthScale(Track.River)*.01)));
            }
        }
    }
    const auto& User=Field[CRFoundryRules::Human];
    CRFoundryOrbs::Update(*this,Orbs,Elapsed,Pickups,User.Completed,User.LastBlink);
}
