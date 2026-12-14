#pragma once

#include "ActiveGameplayEffectHandle.h"
#include "Engine/DataAsset.h"
#include "GameplayAbilitySpecHandle.h"
#include "GameplayTagContainer.h"

#include "ReelAbilitySet.generated.h"

class UAttributeSet;
class UGameplayEffect;
class UReelAbilitySystemComponent;
class UReelGameplayAbility;

USTRUCT(BlueprintType)
struct FReelAbilityEntry
{
    GENERATED_BODY()

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
    TSubclassOf<UReelGameplayAbility> Ability;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(Categories="Input"))
    FGameplayTag InputTag;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin="1"))
    int32 Level = 1;
};

USTRUCT(BlueprintType)
struct FReelAbilitySetEffect
{
    GENERATED_BODY()

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
    TSubclassOf<UGameplayEffect> Effect;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
    float Level = 1.f;
};

/** Tracks only the resources granted by one set/equipment lifetime (Lyra AbilitySet pattern). */
USTRUCT()
struct REEL_API FReelAbilitySetGrantedHandles
{
    GENERATED_BODY()

    void TakeFromAbilitySystem(UReelAbilitySystemComponent* ASC);
    void AddAbilitySpecHandle(FGameplayAbilitySpecHandle Handle)
    {
        if (Handle.IsValid()) AbilityHandles.AddUnique(Handle);
    }

private:
    friend class UReelAbilitySet;

    UPROPERTY()
    TArray<FGameplayAbilitySpecHandle> AbilityHandles;

    UPROPERTY()
    TArray<FActiveGameplayEffectHandle> EffectHandles;

    UPROPERTY()
    TArray<TObjectPtr<UAttributeSet>> AttributeSets;
};

/** Immutable configuration; runtime grant/removal state belongs to the recipient. */
UCLASS(BlueprintType, Const)
class REEL_API UReelAbilitySet : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:
    void GiveToAbilitySystem(UReelAbilitySystemComponent* ASC,
        FReelAbilitySetGrantedHandles* OutHandles = nullptr, UObject* SourceObject = nullptr) const;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Abilities", meta=(TitleProperty="Ability"))
    TArray<FReelAbilityEntry> Abilities;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effects", meta=(TitleProperty="Effect"))
    TArray<FReelAbilitySetEffect> Effects;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Attributes")
    TArray<TSubclassOf<UAttributeSet>> Attributes;
};
