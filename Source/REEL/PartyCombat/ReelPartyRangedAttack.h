#pragma once
#include "GameplayEffectTypes.h"
class AReelPartyCharacter;
class AReelPartyMemberState;
class UReelCombatActionData;

/** Authority aim selection and projectile launch, independent of combo/montage lifecycle. */
struct REEL_API FReelPartyRangedAttack
{
    static void Fire(AReelPartyCharacter* Pawn, AReelPartyMemberState* Member,
        const UReelCombatActionData* Action, int32 Phase, uint32 Instance, const FGameplayEffectSpecHandle& Damage, int32 ShotIndex = 0,
        const TMap<FName,FTransform>* Anchors = nullptr, AActor* Target = nullptr);
};
