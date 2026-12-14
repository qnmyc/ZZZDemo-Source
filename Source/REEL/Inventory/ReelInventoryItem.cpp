// Copyright Epic Games, Inc. All Rights Reserved.
// Adapted from LyraInventoryItemInstance.
#include "Inventory/ReelInventoryItem.h"
#include "Data/ReelWeaponDefinition.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"
#include "Engine/World.h"
#if UE_WITH_IRIS
#include "Iris/ReplicationSystem/ReplicationFragmentUtil.h"
#endif

void UReelInventoryItem::Initialize(UReelWeaponDefinition* InDefinition)
{
    if (!GetTypedOuter<AActor>()->HasAuthority() || Definition || !InDefinition) return;
    Definition = InDefinition;
    if (Definition->bRanged)
    {
        StatTags.AddStack(ReelTags::Weapon_Ammo_Magazine, Definition->MagazineSize);
        StatTags.AddStack(ReelTags::Weapon_Ammo_Reserve, Definition->InitialReserveAmmo);
    }
}
int32 UReelInventoryItem::GetStatTagStackCount(FGameplayTag Tag) const { return StatTags.GetStackCount(Tag); }
bool UReelInventoryItem::TrySpendRound()
{
    const auto* Owner = GetTypedOuter<AActor>();
    if (!Owner || !Owner->HasAuthority() || !Definition || !Definition->bRanged ||
        StatTags.GetStackCount(ReelTags::Weapon_Ammo_Magazine) <= 0 ||
        Owner->GetWorld()->GetTimeSeconds() - LastFireTime < Definition->FireInterval - .005) return false;
    LastFireTime = Owner->GetWorld()->GetTimeSeconds();
    StatTags.RemoveStack(ReelTags::Weapon_Ammo_Magazine, 1);
    return true;
}
int32 UReelInventoryItem::ReloadMagazine()
{
    const auto* Owner = GetTypedOuter<AActor>();
    if (!Owner || !Owner->HasAuthority() || !Definition || !Definition->bRanged) return 0;
    const int32 Amount = FMath::Min(FMath::Max(0, Definition->MagazineSize - StatTags.GetStackCount(ReelTags::Weapon_Ammo_Magazine)),
        StatTags.GetStackCount(ReelTags::Weapon_Ammo_Reserve));
    StatTags.RemoveStack(ReelTags::Weapon_Ammo_Reserve, Amount);
    StatTags.AddStack(ReelTags::Weapon_Ammo_Magazine, Amount);
    return Amount;
}
bool UReelInventoryItem::RestoreAmmo(int32 Magazine, int32 Reserve)
{
    const auto* Owner = GetTypedOuter<AActor>();
    if (!Owner || !Owner->HasAuthority() || !Definition || Magazine < 0 || Magazine > Definition->MagazineSize || Reserve < 0 || Reserve > 9999) return false;
    StatTags.RemoveStack(ReelTags::Weapon_Ammo_Magazine,StatTags.GetStackCount(ReelTags::Weapon_Ammo_Magazine));
    StatTags.RemoveStack(ReelTags::Weapon_Ammo_Reserve,StatTags.GetStackCount(ReelTags::Weapon_Ammo_Reserve));
    StatTags.AddStack(ReelTags::Weapon_Ammo_Magazine,Magazine);
    StatTags.AddStack(ReelTags::Weapon_Ammo_Reserve,Reserve);
    return true;
}
void UReelInventoryItem::AddStatTagStack(FGameplayTag Tag, int32 Count)
{
    if (const auto* Owner = GetTypedOuter<AActor>(); Owner && Owner->HasAuthority()) StatTags.AddStack(Tag, Count);
}
void UReelInventoryItem::RemoveStatTagStack(FGameplayTag Tag, int32 Count)
{
    if (const auto* Owner = GetTypedOuter<AActor>(); Owner && Owner->HasAuthority()) StatTags.RemoveStack(Tag, Count);
}
void UReelInventoryItem::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ThisClass, Definition);
    DOREPLIFETIME(ThisClass, StatTags);
}
#if UE_WITH_IRIS
void UReelInventoryItem::RegisterReplicationFragments(UE::Net::FFragmentRegistrationContext& Context,
    UE::Net::EFragmentRegistrationFlags Flags)
{
    UE::Net::FReplicationFragmentUtil::CreateAndRegisterFragmentsForObject(this, Context, Flags);
}
#endif
