// Copyright Epic Games, Inc. All Rights Reserved.
// Adapted from LyraEquipmentInstance for REEL's data-asset weapon definitions.
#pragma once

#include "UObject/Object.h"
#include "ReelEquipmentInstance.generated.h"

class AReelWeaponActor;
class UReelWeaponDefinition;
class UReelInventoryItem;
class UAnimInstance;
class UEnhancedInputLocalPlayerSubsystem;
class UInputMappingContext;

UCLASS(BlueprintType, Blueprintable)
class REEL_API UReelEquipmentInstance : public UObject
{
    GENERATED_BODY()

public:
    virtual bool IsSupportedForNetworking() const override { return true; }
    virtual UWorld* GetWorld() const override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
#if UE_WITH_IRIS
    virtual void RegisterReplicationFragments(UE::Net::FFragmentRegistrationContext& Context,
        UE::Net::EFragmentRegistrationFlags Flags) override;
#endif
    bool SpawnEquipmentActors(UReelWeaponDefinition* InDefinition);
    void DestroyEquipmentActors();
    void OnEquipped();
    void OnUnequipped();
    UReelWeaponDefinition* GetDefinition() const { return Definition; }
    AReelWeaponActor* GetWeapon() const { return Weapon; }
    void SetInstigator(UReelInventoryItem* Item) { Instigator = Item; }
    UReelInventoryItem* GetInstigator() const { return Instigator; }
    void RefreshPresentation() { if (bEquipped) ApplyPresentation(); }

protected:
    UFUNCTION(BlueprintImplementableEvent, Category="Equipment") void K2_OnEquipped();
    UFUNCTION(BlueprintImplementableEvent, Category="Equipment") void K2_OnUnequipped();

private:
    UFUNCTION() void OnRep_Definition();
    void ApplyPresentation();
    UPROPERTY(Transient) TSubclassOf<UAnimInstance> PreviousAnimClass;
    UPROPERTY(Transient) TObjectPtr<UInputMappingContext> AddedMapping;
    TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> InputSubsystem;
    UPROPERTY(ReplicatedUsing=OnRep_Definition) TObjectPtr<UReelInventoryItem> Instigator;
    UPROPERTY(ReplicatedUsing=OnRep_Definition) TObjectPtr<UReelWeaponDefinition> Definition;
    UPROPERTY(Replicated) TObjectPtr<AReelWeaponActor> Weapon;
    bool bEquipped = false;
};
