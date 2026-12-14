#pragma once
#include "GameplayEffect.h"
#include "ReelPartyEffects.generated.h"

/** Ability-owned state: removed by EndAbility, including cancel, death and avatar teardown. */
UCLASS()
class REEL_API UReelPartyActiveEffect : public UGameplayEffect
{
    GENERATED_BODY()
public:
    UReelPartyActiveEffect();
};

UCLASS()
class REEL_API UReelPartyResourceEffect : public UGameplayEffect
{
    GENERATED_BODY()
public:
    UReelPartyResourceEffect();
};

/** Tags and duration are supplied by the action spec, while the class is stable for replication. */
UCLASS()
class REEL_API UReelPartyTimedEffect : public UGameplayEffect
{
    GENERATED_BODY()
public:
    UReelPartyTimedEffect();
};
