#include "AbilitySystem/ReelInitialAttributes.h"
#include "AbilitySystem/ReelAttributeSet.h"

UReelInitialAttributes::UReelInitialAttributes()
{
    DurationPolicy = EGameplayEffectDurationType::Instant;
    const auto Add = [this](FGameplayAttribute Attribute, float Value)
    {
        FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
        Modifier.Attribute = Attribute;
        Modifier.ModifierOp = EGameplayModOp::Override;
        Modifier.ModifierMagnitude = FScalableFloat(Value);
    };
    Add(UReelAttributeSet::GetMaxHealthAttribute(), 100.f);
    Add(UReelAttributeSet::GetCurrentHealthAttribute(), 100.f);
    Add(UReelAttributeSet::GetMaxRageAttribute(), 100.f);
    Add(UReelAttributeSet::GetCurrentRageAttribute(), 0.f);
    Add(UReelAttributeSet::GetAttackPowerAttribute(), 20.f);
    Add(UReelAttributeSet::GetDefensePowerAttribute(), 0.f);
}
