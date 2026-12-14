#pragma once
#include "GameplayEffect.h"
#include "ReelProgressionEffects.generated.h"

UCLASS() class REEL_API UReelGrowthEffect : public UGameplayEffect
{
    GENERATED_BODY()
public: UReelGrowthEffect();
};
UCLASS() class REEL_API UReelRestoreVitalsEffect : public UGameplayEffect
{
    GENERATED_BODY()
public: UReelRestoreVitalsEffect();
};
