#pragma once
#include "GameplayEffectExecutionCalculation.h"
#include "GameplayEffect.h"
#include "ReelDamageExecution.generated.h"
UCLASS()
class REEL_API UReelDamageExecution : public UGameplayEffectExecutionCalculation
{
    GENERATED_BODY()
public:
    UReelDamageExecution();
    virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& Params,
        FGameplayEffectCustomExecutionOutput& Output) const override;
};
UCLASS()
class REEL_API UReelDamageEffect : public UGameplayEffect
{
    GENERATED_BODY()
public:
    UReelDamageEffect();
};
UCLASS()
class REEL_API UReelRespawnEffect : public UGameplayEffect
{
    GENERATED_BODY()
public:
    UReelRespawnEffect();
};
