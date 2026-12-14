#pragma once

#include "Engine/DataAsset.h"
#include "ReelEnemyAIData.generated.h"

class UBehaviorTree;

UCLASS(BlueprintType)
class REEL_API UReelEnemyAIData : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) int32 XPReward = 50;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin="0")) float HealthPerLevel = 20.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin="0")) float AttackPerLevel = 2.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TObjectPtr<UBehaviorTree> BehaviorTree;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) bool bRanged = false;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) bool bCanDefend = false;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin="100")) float SightRadius = 1600.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin="50")) float AttackRange = 165.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin="0")) float RetreatDistance = 350.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin="100")) float WalkSpeed = 280.f;
};
