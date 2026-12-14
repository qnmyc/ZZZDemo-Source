#include "PartyCombat/ReelCombatEffectContext.h"

FReelCombatEffectContext* FReelCombatEffectContext::Duplicate() const
{
    auto* Result = new FReelCombatEffectContext();
    *Result = *this;
    if (GetHitResult()) Result->AddHitResult(*GetHitResult(), true);
    return Result;
}
bool FReelCombatEffectContext::NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
{
    bool bBaseSuccess = false;
    const bool bMapped = FGameplayEffectContext::NetSerialize(Ar, Map, bBaseSuccess);
    Ar << MemberId;
    Ar.SerializeIntPacked(ActionInstance);
    Ar << HitId;
    Ar.SerializeIntPacked(AvatarGeneration);
    Ar.SerializeBits(&bOpensQuickAssist, 1);
    Ar << KnockUpSpeed;
    Ar << HitGravityAcceleration;
    Ar << HitFlightDuration;
    Ar.SerializeBits(&bSmashTarget, 1);
    Ar.SerializeBits(&bRangedReaction, 1);
    Ar.SerializeBits(&bCounterReaction, 1);
    Ar.SerializeBits(&bHeavyImpact, 1);
    bOutSuccess = bBaseSuccess && !Ar.IsError();
    return bMapped;
}
FGameplayEffectContext* UReelAbilitySystemGlobals::AllocGameplayEffectContext() const
{
    return new FReelCombatEffectContext();
}
