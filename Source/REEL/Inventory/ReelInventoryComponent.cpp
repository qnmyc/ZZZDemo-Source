// Copyright Epic Games, Inc. All Rights Reserved.
#include "Inventory/ReelInventoryComponent.h"
#include "Inventory/ReelInventoryItem.h"
#include "Data/ReelWeaponDefinition.h"
#include "Net/UnrealNetwork.h"

UReelInventoryComponent::UReelInventoryComponent()
{
    SetIsReplicatedByDefault(true);
    bReplicateUsingRegisteredSubObjectList = true;
}
void UReelInventoryComponent::EnsureWeapons(const TArray<TObjectPtr<UReelWeaponDefinition>>& Definitions)
{
    if (!GetOwner()->HasAuthority()) return;
    for (UReelWeaponDefinition* Definition : Definitions)
    {
        if (!Definition || FindItem(Definition)) continue;
        auto* Item = NewObject<UReelInventoryItem>(GetOwner());
        Item->Initialize(Definition);
        auto& Entry = InventoryList.Entries.AddDefaulted_GetRef();
        Entry.Item = Item;
        InventoryList.MarkItemDirty(Entry);
        if (IsReadyForReplication()) AddReplicatedSubObject(Item);
    }
}
UReelInventoryItem* UReelInventoryComponent::FindItem(UReelWeaponDefinition* Definition) const
{
    for (const auto& Entry : InventoryList.Entries)
        if (Entry.Item && Entry.Item->GetDefinition() == Definition) return Entry.Item;
    return nullptr;
}
TArray<UReelInventoryItem*> UReelInventoryComponent::GetItems() const
{
    TArray<UReelInventoryItem*> Items;
    for (const auto& Entry : InventoryList.Entries) if (Entry.Item) Items.Add(Entry.Item);
    return Items;
}
void UReelInventoryComponent::ReadyForReplication()
{
    Super::ReadyForReplication();
    for (const auto& Entry : InventoryList.Entries)
        if (Entry.Item) AddReplicatedSubObject(Entry.Item);
}
void UReelInventoryComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (GetOwner()->HasAuthority())
        for (const auto& Entry : InventoryList.Entries)
            if (Entry.Item) RemoveReplicatedSubObject(Entry.Item);
    Super::EndPlay(Reason);
}
void UReelInventoryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ThisClass, InventoryList);
}
