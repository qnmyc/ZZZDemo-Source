#pragma once
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "ReelProgressionData.generated.h"
class UReelGameplayAbility;

USTRUCT(BlueprintType)
struct FReelLevelInfo
{
    GENERATED_BODY()
    UPROPERTY(EditDefaultsOnly) int32 XP = 0;
    UPROPERTY(EditDefaultsOnly) int32 AttributePoints = 1;
    UPROPERTY(EditDefaultsOnly) int32 SkillPoints = 1;
};
USTRUCT(BlueprintType)
struct FReelSkillRule
{
    GENERATED_BODY()
    UPROPERTY(EditDefaultsOnly) FGameplayTag Tag;
    UPROPERTY(EditDefaultsOnly) FText Name;
    UPROPERTY(EditDefaultsOnly) TSubclassOf<UReelGameplayAbility> Ability;
    UPROPERTY(EditDefaultsOnly) FGameplayTag InputTag;
    UPROPERTY(EditDefaultsOnly) int32 RequiredLevel = 1;
    UPROPERTY(EditDefaultsOnly) int32 MaxRank = 5;
    UPROPERTY(EditDefaultsOnly) bool bStartsUnlocked = true;
};
/** Aura LevelUpInfo/AbilityInfo pattern, with REEL's smaller attribute set. */
UCLASS(BlueprintType, Const)
class REEL_API UReelProgressionData : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    UReelProgressionData();
    int32 FindLevel(int32 XP) const;
    const FReelSkillRule* FindSkill(FGameplayTag Tag) const;
    UPROPERTY(EditDefaultsOnly) TArray<FReelLevelInfo> Levels;
    UPROPERTY(EditDefaultsOnly) TArray<FReelSkillRule> Skills;
    UPROPERTY(EditDefaultsOnly) float HealthPerPoint = 10.f;
    UPROPERTY(EditDefaultsOnly) float AttackPerPoint = 2.f;
    UPROPERTY(EditDefaultsOnly) float DefensePerPoint = 2.f;
    UPROPERTY(EditDefaultsOnly) float HealthPerLevel = 5.f;
    UPROPERTY(EditDefaultsOnly) float AttackPerLevel = 1.f;
    UPROPERTY(EditDefaultsOnly, meta=(ClampMin="0")) float DamagePerSkillRank = .15f;
};
