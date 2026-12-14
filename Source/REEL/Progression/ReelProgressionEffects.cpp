#include "Progression/ReelProgressionEffects.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelGameplayTags.h"

namespace
{
void Add(UGameplayEffect* Effect, FGameplayAttribute Attribute, FGameplayTag Tag, EGameplayModOp::Type Op)
{
    auto& Modifier = Effect->Modifiers.AddDefaulted_GetRef();
    Modifier.Attribute = Attribute; Modifier.ModifierOp = Op;
    FSetByCallerFloat Caller; Caller.DataTag = Tag;
    Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(Caller);
}
}
UReelGrowthEffect::UReelGrowthEffect()
{
    DurationPolicy = EGameplayEffectDurationType::Infinite;
    Add(this,UReelAttributeSet::GetMaxHealthAttribute(),ReelTags::Data_Progress_Health,EGameplayModOp::Additive);
    Add(this,UReelAttributeSet::GetAttackPowerAttribute(),ReelTags::Data_Progress_Attack,EGameplayModOp::Additive);
    Add(this,UReelAttributeSet::GetDefensePowerAttribute(),ReelTags::Data_Progress_Defense,EGameplayModOp::Additive);
}
UReelRestoreVitalsEffect::UReelRestoreVitalsEffect()
{
    DurationPolicy = EGameplayEffectDurationType::Instant;
    Add(this,UReelAttributeSet::GetCurrentHealthAttribute(),ReelTags::Data_Health_Restore,EGameplayModOp::Override);
    Add(this,UReelAttributeSet::GetCurrentRageAttribute(),ReelTags::Data_Rage_Restore,EGameplayModOp::Override);
}
