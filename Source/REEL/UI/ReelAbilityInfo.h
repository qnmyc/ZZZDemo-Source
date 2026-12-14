#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "ReelAbilityInfo.generated.h"

/** Aura AbilityInfo pattern: display configuration is independent from ability execution. */
USTRUCT(BlueprintType)
struct FReelAbilityInfoEntry
{
    GENERATED_BODY()
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FGameplayTag AbilityTag;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FText DisplayName;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FText InputHint;
};
UCLASS(BlueprintType, Const)
class REEL_API UReelAbilityInfo : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TArray<FReelAbilityInfoEntry> Entries;
};
