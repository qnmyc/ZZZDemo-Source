#include "Save/ReelCheckpoint.h"
#include "Player/ReelPlayerState.h"
#include "Player/ReelGASPlayerController.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Character.h"
#include "UObject/ConstructorHelpers.h"
#include "Net/UnrealNetwork.h"
#include "Components/TextRenderComponent.h"

AReelCheckpoint::AReelCheckpoint()
{
    bReplicates = true;
    bAlwaysRelevant = true;
#if WITH_EDITOR
    SetIsSpatiallyLoaded(false);
#endif
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Checkpoint"));
    SetRootComponent(Mesh);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    Mesh->SetStaticMesh(Cube.Object);
    Mesh->SetWorldScale3D(FVector(1.1f,1.1f,.15f));
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Sphere = CreateDefaultSubobject<USphereComponent>(TEXT("Activation"));
    Sphere->SetupAttachment(Mesh);
    Sphere->SetAbsolute(false,false,true);
    Sphere->InitSphereRadius(140.f);
    Sphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Sphere->SetCollisionResponseToAllChannels(ECR_Ignore);
    Sphere->SetCollisionResponseToChannel(ECC_Pawn,ECR_Overlap);
    Sphere->OnComponentBeginOverlap.AddDynamic(this,&ThisClass::Overlap);
    auto* Label = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Label"));
    Label->SetupAttachment(Mesh);
    Label->SetAbsolute(false,false,true);
    Label->SetRelativeLocation(FVector(0,0,300));
    Label->SetWorldSize(30.f);
    Label->SetText(FText::FromString(TEXT("CHECKPOINT")));
}
void AReelCheckpoint::Overlap(UPrimitiveComponent* Component,AActor* Other,UPrimitiveComponent* OtherComponent,int32 Index,bool bSweep,const FHitResult& Hit)
{
    auto* Pawn = Cast<APawn>(Other);
    auto* PS = Pawn ? Pawn->GetPlayerState<AReelPlayerState>() : nullptr;
    if (!HasAuthority() || !PS || PS->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Dead)) return;
    FTransform Spawn(FRotator(0,GetActorRotation().Yaw,0),GetActorLocation()+FVector(0,0,110));
    PS->SetCheckpoint(SaveId,Spawn);
    RestoreSavedFlag(true);
    if (auto* PC = Cast<AReelGASPlayerController>(Pawn->GetController())) PC->ClientNotify(TEXT("Checkpoint reached."));
}
void AReelCheckpoint::RestoreSavedFlag(bool bFlag)
{
    if (!HasAuthority()) return;
    bReached = bFlag;
    OnRep_Reached();
    ForceNetUpdate();
}
void AReelCheckpoint::OnRep_Reached()
{
    Mesh->SetRenderCustomDepth(bReached);
}
void AReelCheckpoint::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ThisClass,bReached);
}
