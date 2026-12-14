// Copyright Epic Games, Inc. All Rights Reserved.
// Adapted from LyraEquipmentManagerComponent (equipment list and grant lifetime).
#pragma once

#include "Components/ActorComponent.h"
#include "AbilitySystem/ReelAbilitySet.h"
#include "Net/Serialization/FastArraySerializer.h"
#include "ReelEquipmentComponent.generated.h"

class UReelAbilitySystemComponent;
class UReelWeaponDefinition;
class UReelEquipmentInstance;
class AReelWeaponActor;
class UReelEquipmentComponent;

USTRUCT()
struct FReelAppliedEquipmentEntry : public FFastArraySerializerItem
{
    GENERATED_BODY()

    UPROPERTY() TObjectPtr<UReelEquipmentInstance> Instance;
    UPROPERTY(NotReplicated) FReelAbilitySetGrantedHandles GrantedHandles;
};

USTRUCT()
struct FReelEquipmentList : public FFastArraySerializer
{
    GENERATED_BODY()

    UPROPERTY() TArray<FReelAppliedEquipmentEntry> Entries;
    UPROPERTY(NotReplicated) TObjectPtr<UReelEquipmentComponent> OwnerComponent;
    void PreReplicatedRemove(const TArrayView<int32> Indices, int32 FinalSize);
    void PostReplicatedAdd(const TArrayView<int32> Indices, int32 FinalSize);
    void PostReplicatedChange(const TArrayView<int32> Indices, int32 FinalSize);
    void PostReplicatedReceive(const FFastArraySerializer::FPostReplicatedReceiveParameters& Params);
    bool NetDeltaSerialize(FNetDeltaSerializeInfo& Params)
    {
        return FastArrayDeltaSerialize<FReelAppliedEquipmentEntry, FReelEquipmentList>(Entries, Params, *this);
    }
};

template<> struct TStructOpsTypeTraits<FReelEquipmentList> : TStructOpsTypeTraitsBase2<FReelEquipmentList>
{
    enum { WithNetDeltaSerializer = true };
};

UCLASS(ClassGroup=(REEL), meta=(BlueprintSpawnableComponent))
class REEL_API UReelEquipmentComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    FSimpleMulticastDelegate OnEquipmentChanged;
    UReelEquipmentComponent();
    void Initialize(UReelAbilitySystemComponent* ASC, const TArray<TObjectPtr<UReelWeaponDefinition>>& InWeapons);
    void Uninitialize();
    bool Equip(int32 Index);
    UReelWeaponDefinition* GetDefinition() const;
    AReelWeaponActor* GetWeapon() const;
    UReelEquipmentInstance* GetCurrentInstance() const;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void ReadyForReplication() override;

protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    UPROPERTY(Replicated) FReelEquipmentList EquipmentList;
    UPROPERTY(Transient) TArray<TObjectPtr<UReelWeaponDefinition>> Weapons;
    TWeakObjectPtr<UReelAbilitySystemComponent> AbilitySystem;
    bool bInitialized = false;
    void RemoveEquipment();
};
