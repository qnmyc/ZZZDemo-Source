#include "Inventory/ReelPickup.h"
#include "Inventory/ReelInventoryComponent.h"
#include "Inventory/ReelInventoryItem.h"
#include "Player/ReelPlayerState.h"
#include "Player/ReelGASPlayerController.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Data/ReelWeaponDefinition.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

AReelPickup::AReelPickup()
{
    bReplicates = true;
    bAlwaysRelevant = true;
#if WITH_EDITOR
    SetIsSpatiallyLoaded(false);
#endif
    Sphere = CreateDefaultSubobject<USphereComponent>(TEXT("Pickup"));
    SetRootComponent(Sphere);
    Sphere->InitSphereRadius(70.f);
    Sphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Sphere->SetCollisionResponseToAllChannels(ECR_Ignore);
    Sphere->SetCollisionResponseToChannel(ECC_Pawn,ECR_Overlap);
    Sphere->OnComponentBeginOverlap.AddDynamic(this,&ThisClass::Overlap);
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Visual"));
    Mesh->SetupAttachment(Sphere);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    Mesh->SetStaticMesh(Cube.Object);
    Mesh->SetRelativeScale3D(FVector(.4f,.3f,.25f));
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    auto* Label = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Label"));
    Label->SetupAttachment(Sphere);
    Label->SetText(FText::FromString(TEXT("AMMO")));
    Label->SetWorldSize(22.f);
    Label->SetRelativeLocation(FVector(0,0,35));
}
void AReelPickup::Overlap(UPrimitiveComponent* Component,AActor* Other,UPrimitiveComponent* OtherComponent,int32 Index,bool bSweep,const FHitResult& Hit)
{
    auto* Pawn = Cast<APawn>(Other);
    auto* PS = Pawn ? Pawn->GetPlayerState<AReelPlayerState>() : nullptr;
    if (!HasAuthority() || bConsumed || !Definition || !PS || PS->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Dead)) return;
    auto* Item = PS->GetInventory()->FindItem(Definition);
    if (!Item) return;
    const int32 Capacity = FMath::Max(0, 9999 - Item->GetStatTagStackCount(ReelTags::Weapon_Ammo_Reserve));
    const int32 Count = FMath::Min(FMath::Max(Ammo, 0), Capacity);
    if (Count <= 0) return;
    Item->AddStatTagStack(ReelTags::Weapon_Ammo_Reserve,Count);
    RestoreSavedFlag(true);
    if (auto* PC = Cast<AReelGASPlayerController>(Pawn->GetController())) PC->ClientNotify(TEXT("Ammunition picked up."));
}
void AReelPickup::RestoreSavedFlag(bool bFlag)
{
    if (!HasAuthority()) return;
    bConsumed = bFlag;
    OnRep_Consumed();
    ForceNetUpdate();
}
void AReelPickup::OnRep_Consumed()
{
    SetActorHiddenInGame(bConsumed);
    Sphere->SetCollisionEnabled(bConsumed ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly);
}
void AReelPickup::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ThisClass,bConsumed);
}
