#pragma once

#include "GameplayEffectTypes.h"

class AReelPartyMemberState;
class UReelCombatActionData;

/** One authority settlement path for melee, echoes and projectiles. Transport owns hit deduplication. */
struct REEL_API FReelPartyHitResolver
{
    static bool Apply(AReelPartyMemberState* Source, const UReelCombatActionData* Action, int32 Phase,
        uint32 ActionInstance, AActor* Target, const FGameplayEffectSpecHandle& Damage, const FHitResult* Hit, int32 HitOrdinal = 0, int32 RepeatOrdinal = 0);
};
