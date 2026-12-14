#include "PartyCombat/ReelPartyEffects.h"
#include "PartyCombat/ReelFighterAttributeSet.h"
#include "PartyCombat/ReelPartyTags.h"

UReelPartyActiveEffect::UReelPartyActiveEffect()
{
    DurationPolicy=EGameplayEffectDurationType::Infinite;
}

UReelPartyResourceEffect::UReelPartyResourceEffect()
{
    DurationPolicy = EGameplayEffectDurationType::Instant;
    auto Add = [this](FGameplayAttribute Attribute, FGameplayTag Tag)
    {
        auto& Modifier = Modifiers.AddDefaulted_GetRef();
        Modifier.Attribute = Attribute;
        Modifier.ModifierOp = EGameplayModOp::Additive;
        FSetByCallerFloat Amount;
        Amount.DataTag = Tag;
        Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(Amount);
    };
    Add(UReelFighterAttributeSet::GetEnergyAttribute(), ReelPartyTags::Data_Energy);
    Add(UReelFighterAttributeSet::GetDecibelsAttribute(), ReelPartyTags::Data_Decibels);
}
UReelPartyTimedEffect::UReelPartyTimedEffect()
{
    DurationPolicy = EGameplayEffectDurationType::HasDuration;
    FSetByCallerFloat Seconds;
    Seconds.DataTag = ReelPartyTags::Data_Duration;
    DurationMagnitude = FGameplayEffectModifierMagnitude(Seconds);
}
