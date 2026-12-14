#pragma once
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "AbilitySystem/ReelAbilitySet.h"
#include "ReelPawnData.generated.h"
class UGameplayEffect;
class UReelGameplayAbility;
class UInputAction;
class UInputMappingContext;
class UReelMeleeData;
class UReelWeaponDefinition;
class UReelEnemyAIData;
class UReelProgressionData;

USTRUCT(BlueprintType)
struct FReelInputEntry
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UInputAction> Action;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(Categories="Input")) FGameplayTag InputTag;
};

// Lyra 风格的单一 Pawn 配置入口；大型外观资源以后采用软引用异步加载。
UCLASS(BlueprintType)
class REEL_API UReelPawnData : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly, Category="Growth") TObjectPtr<UReelProgressionData> ProgressionData;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="AI") TObjectPtr<UReelEnemyAIData> AIData;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equipment") TArray<TObjectPtr<UReelWeaponDefinition>> Weapons;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Combat") TObjectPtr<UReelMeleeData> CombatData;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GAS") TSubclassOf<UGameplayEffect> InitialAttributes;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="GAS") TArray<TObjectPtr<UReelAbilitySet>> AbilitySets;
    // Serialized migration field only; current assets grant via AbilitySets.
    UPROPERTY(meta=(DeprecatedProperty, DeprecationMessage="Use AbilitySets")) TArray<FReelAbilityEntry> Abilities;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input") TObjectPtr<UInputMappingContext> AbilityMapping;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input") TArray<FReelInputEntry> Inputs;
};
