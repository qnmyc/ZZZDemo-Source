// Copyright Epic Games, Inc. All Rights Reserved.
// Adapted from LyraInventoryItemInstance; REEL weapon definitions are data assets.
#pragma once

#include "UObject/Object.h"
#include "Inventory/ReelGameplayTagStack.h"
#include "ReelInventoryItem.generated.h"

class UReelWeaponDefinition;

UCLASS(BlueprintType)
class REEL_API UReelInventoryItem : public UObject
{
    GENERATED_BODY()
public:
    virtual bool IsSupportedForNetworking() const override { return true; }
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
#if UE_WITH_IRIS
    virtual void RegisterReplicationFragments(UE::Net::FFragmentRegistrationContext& Context,
        UE::Net::EFragmentRegistrationFlags Flags) override;
#endif
    void Initialize(UReelWeaponDefinition* InDefinition);
    FSimpleMulticastDelegate& GetStatsChanged() { return StatTags.OnChanged; }
    UReelWeaponDefinition* GetDefinition() const { return Definition; }
    UFUNCTION(BlueprintPure, Category="Inventory") int32 GetStatTagStackCount(FGameplayTag Tag) const;
    void AddStatTagStack(FGameplayTag Tag, int32 Count);
    void RemoveStatTagStack(FGameplayTag Tag, int32 Count);
    bool TrySpendRound();
    int32 ReloadMagazine();
    bool RestoreAmmo(int32 Magazine, int32 Reserve);
private:
    UPROPERTY(Replicated) TObjectPtr<UReelWeaponDefinition> Definition;
    UPROPERTY(Replicated) FReelGameplayTagStackContainer StatTags;
    double LastFireTime = -100.;
};
