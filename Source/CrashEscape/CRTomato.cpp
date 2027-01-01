#include "CRTomato.h"
#include "CRGame.h"
#include "CRTomatoScreen.h"
#include "CRTrio.h"
#include "CRCombatAbilities.h"
#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"

namespace
{
bool ValidOpponent(ACRDriver* A,ACRDriver* D,float Now)
{
    if(!IsValid(A)||!IsValid(D)||D==A||D->bDead||D->IsA<ACRMonkey>()||!IsValid(D->Vehicle)||
       D->Vehicle->Health<=0||D->Vehicle->Driver!=D||CRTrio::Allied(A,D))return false;
    return Now>=D->Vehicle->ShieldUntil&&!D->Vehicle->IsPhasing()&&!D->Vehicle->IsTeleporting();
}

bool Blocked(ACRDriver& A,ACRDriver& D,const FVector& From,const FVector& To)
{
    FCollisionQueryParams Q(SCENE_QUERY_STAT(TomatoFlight),false,&A);
    Q.AddIgnoredActor(&D);
    if(A.Vehicle)Q.AddIgnoredActor(A.Vehicle);
    Q.AddIgnoredActor(D.Vehicle);
    FHitResult H;
    return A.GetWorld()->LineTraceSingleByObjectType(H,From,To,FCollisionObjectQueryParams(ECC_WorldStatic),Q);
}
}

ACRTomato::ACRTomato()
{
    bReplicates=true;
    bAlwaysRelevant=true;
    PrimaryActorTick.bCanEverTick=true;
    Fruit=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Tomato"));
    SetRootComponent(Fruit);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Ball(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    Fruit->SetStaticMesh(Ball.Object);
    Fruit->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Fruit->SetGenerateOverlapEvents(false);Fruit->SetCanEverAffectNavigation(false);
    Fruit->SetRelativeScale3D(FVector(.60,.62,.52));
}
void ACRTomato::BeginPlay()
{
    Super::BeginPlay();
    if(GetNetMode()==NM_DedicatedServer)return;
    auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype"));
    if(!Base)return;
    if(auto* M=Fruit->CreateDynamicMaterialInstance(0,Base))M->SetVectorParameterValue(TEXT("Color"),FLinearColor(1.45f,.017f,.006f));
    auto* Leaves=UMaterialInstanceDynamic::Create(Base,this);
    Leaves->SetVectorParameterValue(TEXT("Color"),FLinearColor(.07f,.63f,.021f));
    for(int I=0;I<6;++I)
    {
        auto* Leaf=NewObject<UStaticMeshComponent>(this);
        Leaf->SetupAttachment(Fruit);
        Leaf->SetStaticMesh(Fruit->GetStaticMesh());Leaf->SetMaterial(0,Leaves);
        Leaf->SetCollisionEnabled(ECollisionEnabled::NoCollision);Leaf->SetGenerateOverlapEvents(false);Leaf->SetCanEverAffectNavigation(false);
        const FRotator R(-18,I*72.,0);
        Leaf->SetRelativeLocation(I==5?FVector(0,0,55):FVector(0,0,51)+R.Vector()*16);
        Leaf->SetRelativeRotation(I==5?FRotator(76,0,0):R);
        Leaf->SetRelativeScale3D(I==5?FVector(.24,.065,.065):FVector(.4,.13,.057));
        Leaf->RegisterComponent();
    }
}
void ACRTomato::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps)const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ACRTomato,Origin);DOREPLIFETIME(ACRTomato,Target);
    DOREPLIFETIME(ACRTomato,Launched);DOREPLIFETIME(ACRTomato,Duration);
}
bool ACRTomato::Throw(ACRDriver& From,const FVector& Aim)
{
    if(!From.HasAuthority()||!From.Vehicle||From.bDead||Aim.ContainsNaN())return false;
    UWorld* W=From.GetWorld();
    const float Now=From.Time();
    const FVector Start=From.Vehicle->GetActorLocation()+FVector(0,0,148);
    const FVector Dir=Aim.IsNearlyZero()?From.Vehicle->GetActorForwardVector().GetSafeNormal2D():(Aim-Start).GetSafeNormal2D();
    ACRDriver* Best=nullptr;
    double Score=DBL_MAX;
    for(TActorIterator<ACRDriver> It(W);It;++It)
    {
        if(!ValidOpponent(&From,*It,Now)||It->TomatoUntil>Now)continue;
        const FVector End=It->Vehicle->GetActorLocation()+FVector(0,0,60);
        const FVector Gap=End-Start;
        const double Distance=Gap.Size(),Dot=Dir.Dot(Gap.GetSafeNormal2D());
        if(Distance>4500.||Dot<.70||CRCombat::Obscured(W,Start,End)||Blocked(From,**It,Start,End))continue;
        const double Cost=Distance+(1.-Dot)*14500.;
        if(Cost<Score){Best=*It;Score=Cost;}
    }
    if(!Best)return false;
    const FTransform T(FRotator::ZeroRotator,Start,FVector(.60,.62,.52));
    auto* A=W->SpawnActorDeferred<ACRTomato>(StaticClass(),T,&From,&From,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if(!A)return false;
    A->Origin=Start;A->Launched=Now;A->Target=Best->Vehicle;A->Victim=Best;A->Thrower=&From;
    A->Duration=FMath::Clamp(float(FVector::Distance(Start,Best->Vehicle->GetActorLocation())/5650.),.29f,.80f);
    A->FinishSpawning(T);
    A->SetLifeSpan(1.5f);
    return true;
}
void ACRTomato::Tick(float Seconds)
{
    Super::Tick(Seconds);
    auto* S=GetWorld()->GetGameState<ACRGameState>();
    if(!S||!IsValid(Target)||Duration<=0.f){if(HasAuthority())Destroy();return;}
    const float Now=S->GetServerWorldTimeSeconds();
    const float U=FMath::Clamp((Now-Launched)/Duration,0.f,1.f);
    const FVector End=Target->GetActorLocation()+FVector(0,0,53);
    const FVector Next=FMath::Lerp(FVector(Origin),End,U)+FVector(0,0,4.*U*(1.-U)*(60.+220.*Duration));
    if(HasAuthority())
    {
        ACRDriver* D=Victim.Get();
        if(S->bOver||S->bWaitingForHost||!ValidOpponent(Thrower.Get(),D,Now)||D->Vehicle!=Target||
            Blocked(*Thrower.Get(),*D,GetActorLocation(),Next)){Destroy();return;}
        if(U>=1.f)
        {
            if(D->TomatoUntil<=Now)
            {
                D->TomatoUntil=Now+2.25f;
                if(auto* PC=Cast<ACRController>(D->GetController()))PC->ClientTomatoSplash();
            }
            Destroy();return;
        }
    }
    SetActorLocationAndRotation(Next,FRotator(U*50.f,U*420.f,25.f*FMath::Sin(U*6.f)));
}
void ACRController::ClientTomatoSplash_Implementation()
{
    if(!IsLocalController())return;
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("CRTrioTomatoNet")))
    {
        const auto* D=Cast<ACRDriver>(GetPawn());
        UE_LOG(LogTemp,Display,TEXT("CR_TOMATO_NET_RECIPIENT seat=%d"),D?int(D->MinimapId):0);
    }
#endif
    CRTomatoScreen::Splash(GetWorld());
}
