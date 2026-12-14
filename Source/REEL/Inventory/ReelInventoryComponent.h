// Copyright Epic Games, Inc. All Rights Reserved.
// Adapted from LyraInventoryManagerComponent's list and replicated-subobject lifetime.
#pragma once

#include "Components/ActorComponent.h"
#include "Net/Serialization/FastArraySerializer.h"
#include "ReelInventoryComponent.generated.h"

class UReelInventoryItem;
class UReelWeaponDefinition;

USTRUCT()
struct FReelInventoryEntry : public FFastArraySerializerItem
{
    GENERATED_BODY()
    UPROPERTY() TObjectPtr<UReelInventoryItem> Item;
};
USTRUCT()
struct FReelInventoryList : public FFastArraySerializer
{
    GENERATED_BODY()
    UPROPERTY() TArray<FReelInventoryEntry> Entries;
    bool NetDeltaSerialize(FNetDeltaSerializeInfo& Params)
    {
        return FastArrayDeltaSerialize<FReelInventoryEntry, FReelInventoryList>(Entries, Params, *this);
    }
};
template<> struct TStructOpsTypeTraits<FReelInventoryList> : TStructOpsTypeTraitsBase2<FReelInventoryList>
{
    enum { WithNetDeltaSerializer = true };
};

/** Persistent inventory lives on PlayerState; equipped representations live on the Pawn. */
UCLASS()
class REEL_API UReelInventoryComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UReelInventoryComponent();
    void EnsureWeapons(const TArray<TObjectPtr<UReelWeaponDefinition>>& Definitions);
    UReelInventoryItem* FindItem(UReelWeaponDefinition* Definition) const;
    TArray<UReelInventoryItem*> GetItems() const;
    virtual void ReadyForReplication() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
private:
    UPROPERTY(Replicated) FReelInventoryList InventoryList;
};
