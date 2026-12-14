// Copyright Epic Games, Inc. All Rights Reserved.
// Adapted from LyraEquipmentManagerComponent; REEL currently exposes one active hand slot.
#include "Equipment/ReelEquipmentComponent.h"
#include "Equipment/ReelEquipmentInstance.h"
#include "Equipment/ReelWeaponActor.h"
#include "Data/ReelWeaponDefinition.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Player/ReelPlayerState.h"
#include "GameFramework/Character.h"
#include "Net/UnrealNetwork.h"
#include "Inventory/ReelInventoryComponent.h"

void FReelEquipmentList::PreReplicatedRemove(const TArrayView<int32> Indices, int32 FinalSize)
{
    for (int32 Index : Indices)
        if (Entries[Index].Instance) Entries[Index].Instance->OnUnequipped();
}
void FReelEquipmentList::PostReplicatedAdd(const TArrayView<int32> Indices, int32 FinalSize)
{
    for (int32 Index : Indices)
        if (Entries[Index].Instance) Entries[Index].Instance->OnEquipped();
    if (OwnerComponent) OwnerComponent->OnEquipmentChanged.Broadcast();
}
void FReelEquipmentList::PostReplicatedChange(const TArrayView<int32> Indices, int32 FinalSize)
{
    PostReplicatedAdd(Indices, FinalSize);
}

UReelEquipmentComponent::UReelEquipmentComponent()
{
    SetIsReplicatedByDefault(true);
    bReplicateUsingRegisteredSubObjectList = true;
    EquipmentList.OwnerComponent = this;
}
void FReelEquipmentList::PostReplicatedReceive(const FFastArraySerializer::FPostReplicatedReceiveParameters& Params)
{
    if (OwnerComponent) OwnerComponent->OnEquipmentChanged.Broadcast();
}
void UReelEquipmentComponent::Initialize(UReelAbilitySystemComponent* ASC,
    const TArray<TObjectPtr<UReelWeaponDefinition>>& InWeapons)
{
    if (AbilitySystem.Get() == ASC && bInitialized)
    {
        if (auto* Instance = GetCurrentInstance()) Instance->RefreshPresentation();
        return;
    }
    Uninitialize();
    AbilitySystem = ASC;
    Weapons = InWeapons;
    bInitialized = true;
    if (GetOwner()->HasAuthority())
    {
        const auto* Pawn = Cast<APawn>(GetOwner());
        const auto* PS = Pawn ? Pawn->GetPlayerState<AReelPlayerState>() : nullptr;
        Equip(PS ? PS->GetEquippedWeaponIndex() : -1);
    }
}
UReelEquipmentInstance* UReelEquipmentComponent::GetCurrentInstance() const
{
    return EquipmentList.Entries.IsEmpty() ? nullptr : EquipmentList.Entries[0].Instance.Get();
}
UReelWeaponDefinition* UReelEquipmentComponent::GetDefinition() const
{
    const auto* Instance = GetCurrentInstance();
    return Instance ? Instance->GetDefinition() : nullptr;
}
AReelWeaponActor* UReelEquipmentComponent::GetWeapon() const
{
    const auto* Instance = GetCurrentInstance();
    return Instance ? Instance->GetWeapon() : nullptr;
}
void UReelEquipmentComponent::RemoveEquipment()
{
    for (auto& Entry : EquipmentList.Entries)
    {
        if (auto* ASC = AbilitySystem.Get()) Entry.GrantedHandles.TakeFromAbilitySystem(ASC);
        if (auto* Instance = Entry.Instance.Get())
        {
            Instance->OnUnequipped();
            RemoveReplicatedSubObject(Instance);
            Instance->DestroyEquipmentActors();
        }
    }
    EquipmentList.Entries.Reset();
    EquipmentList.MarkArrayDirty();
    OnEquipmentChanged.Broadcast();
}
bool UReelEquipmentComponent::Equip(int32 Index)
{
    auto* ASC = AbilitySystem.Get();
    auto* Character = Cast<ACharacter>(GetOwner());
    if (!GetOwner()->HasAuthority() || !ASC || !Character ||
        Index < -1 || (Index >= 0 && !Weapons.IsValidIndex(Index))) return false;
    if (ASC->HasMatchingGameplayTag(ReelTags::State_Dead) ||
        ASC->HasMatchingGameplayTag(ReelTags::State_Stunned)) return false;

    UReelWeaponDefinition* Definition = Index < 0 ? nullptr : Weapons[Index].Get();
    if (Index >= 0 && !Definition) return false;
    if (GetDefinition() == Definition) return true;

    UReelEquipmentInstance* Replacement = nullptr;
    if (Definition)
    {
        Replacement = NewObject<UReelEquipmentInstance>(Character);
        if (!Replacement->SpawnEquipmentActors(Definition)) return false;
    }

    FGameplayTagContainer Cancel;
    Cancel.AddTag(ReelTags::Ability_Attack);
    Cancel.AddTag(ReelTags::Ability_Weapon_Special);
    Cancel.AddTag(ReelTags::Ability_Weapon_Fire);
    Cancel.AddTag(ReelTags::Ability_Weapon_Reload);
    Cancel.AddTag(ReelTags::Ability_Weapon_Aim);
    ASC->CancelAbilities(&Cancel);
    RemoveEquipment();
    if (Replacement)
    {
        auto& Entry = EquipmentList.Entries.AddDefaulted_GetRef();
        Entry.Instance = Replacement;
        if (auto* PS = Cast<AReelPlayerState>(ASC->GetOwnerActor()))
            Replacement->SetInstigator(PS->GetInventory()->FindItem(Definition));
        for (const UReelAbilitySet* Set : Definition->AbilitySetsToGrant)
            if (Set) Set->GiveToAbilitySystem(ASC, &Entry.GrantedHandles, Replacement);
        EquipmentList.MarkItemDirty(Entry);
        Replacement->OnEquipped();
        if (IsReadyForReplication()) AddReplicatedSubObject(Replacement);
    }
    if (auto* PS = Character->GetPlayerState<AReelPlayerState>()) PS->SetEquippedWeaponIndex(Index);
    GetOwner()->ForceNetUpdate();
    OnEquipmentChanged.Broadcast();
    return true;
}
void UReelEquipmentComponent::ReadyForReplication()
{
    Super::ReadyForReplication();
    for (const auto& Entry : EquipmentList.Entries)
        if (Entry.Instance) AddReplicatedSubObject(Entry.Instance);
}
void UReelEquipmentComponent::Uninitialize()
{
    if (GetOwner()->HasAuthority()) RemoveEquipment();
    AbilitySystem.Reset();
    Weapons.Reset();
    bInitialized = false;
}
void UReelEquipmentComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    Uninitialize();
    Super::EndPlay(Reason);
}
void UReelEquipmentComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ThisClass, EquipmentList);
}
