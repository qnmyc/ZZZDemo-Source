#pragma once
#include "GameplayEffectTypes.h"
#include "AbilitySystemGlobals.h"
#include "ReelCombatEffectContext.generated.h"

/** The instigator actor is the persistent member provider, never an active-party lookup. */
USTRUCT()
struct REEL_API FReelCombatEffectContext : public FGameplayEffectContext
{
    GENERATED_BODY()
    UPROPERTY() FName MemberId;
    UPROPERTY() uint32 ActionInstance = 0;
    UPROPERTY() int32 HitId = INDEX_NONE;
    UPROPERTY() uint32 AvatarGeneration = 0;
    UPROPERTY() bool bOpensQuickAssist = false;
    UPROPERTY() float KnockUpSpeed = 0.f;
    UPROPERTY() float HitGravityAcceleration = 0.f;
    UPROPERTY() float HitFlightDuration = 0.f;
    UPROPERTY() bool bSmashTarget = false;
    UPROPERTY() bool bRangedReaction = false;
    UPROPERTY() bool bCounterReaction = false;
    UPROPERTY() bool bHeavyImpact = false;
    virtual UScriptStruct* GetScriptStruct() const override { return StaticStruct(); }
    virtual FReelCombatEffectContext* Duplicate() const override;
    virtual bool NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess) override;
};
template<> struct TStructOpsTypeTraits<FReelCombatEffectContext> : TStructOpsTypeTraitsBase2<FReelCombatEffectContext>
{
    enum { WithNetSerializer = true, WithCopy = true };
};

UCLASS()
class REEL_API UReelAbilitySystemGlobals : public UAbilitySystemGlobals
{
    GENERATED_BODY()
public:
    virtual FGameplayEffectContext* AllocGameplayEffectContext() const override;
};
