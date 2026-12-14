#include "AbilitySystem/ReelCombatEffects.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"
namespace
{
void State(UReelConfiguredEffect* Effect, float Seconds, std::initializer_list<FGameplayTag> Tags)
{
    FGameplayTagContainer Container;
    for (const auto Tag : Tags) Container.AddTag(Tag);
    Effect->ConfigureState(Seconds, Container);
}
void Modifier(UGameplayEffect* Effect, FGameplayAttribute Attribute, float Amount)
{
    auto& Mod = Effect->Modifiers.AddDefaulted_GetRef();
    Mod.Attribute = Attribute;
    Mod.ModifierOp = EGameplayModOp::Additive;
    Mod.ModifierMagnitude = FScalableFloat(Amount);
}
}
void UReelConfiguredEffect::ConfigureState(float Seconds, const FGameplayTagContainer& Tags)
{
    DurationPolicy = Seconds < 0.f ? EGameplayEffectDurationType::Infinite : EGameplayEffectDurationType::HasDuration;
    DurationMagnitude = FScalableFloat(Seconds);
    auto* Component = CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("StateTags"));
    GEComponents.Add(Component);
    FInheritedTagContainer Changes; Changes.Added = Tags;
    Component->SetAndApplyTargetTagChanges(Changes);
}
UReelBlockEffect::UReelBlockEffect() { State(this, -1.f, {ReelTags::State_Blocking}); }
UReelParryEffect::UReelParryEffect() { State(this, .18f, {ReelTags::Window_Parry}); }
UReelInvulnerableEffect::UReelInvulnerableEffect() { State(this, .28f, {ReelTags::State_Invulnerable}); }
UReelStunEffect::UReelStunEffect() { State(this, .65f, {ReelTags::State_Stunned}); }
UReelDodgeCooldown::UReelDodgeCooldown() { State(this, .8f, {ReelTags::Cooldown_Dodge}); }
UReelWeaponCooldown::UReelWeaponCooldown() { State(this, 4.f, {ReelTags::Cooldown_Weapon_Special}); }
UReelRageCooldown::UReelRageCooldown() { State(this, 8.f, {ReelTags::Cooldown_Rage}); }
UReelParryCooldown::UReelParryCooldown() { State(this, .5f, {ReelTags::Cooldown_Parry}); }
UReelRageCost::UReelRageCost()
{
    DurationPolicy = EGameplayEffectDurationType::Instant;
    Modifier(this, UReelAttributeSet::GetCurrentRageAttribute(), -100.f);
}
UReelSpecialCost::UReelSpecialCost()
{
    DurationPolicy = EGameplayEffectDurationType::Instant;
    Modifier(this, UReelAttributeSet::GetCurrentRageAttribute(), -25.f);
}
UReelRageGain::UReelRageGain()
{
    DurationPolicy = EGameplayEffectDurationType::Instant;
    auto& Mod = Modifiers.AddDefaulted_GetRef();
    Mod.Attribute = UReelAttributeSet::GetRageGainAttribute();
    Mod.ModifierOp = EGameplayModOp::Additive;
    FSetByCallerFloat Amount; Amount.DataTag = ReelTags::Data_Rage_Gain;
    Mod.ModifierMagnitude = FGameplayEffectModifierMagnitude(Amount);
}
UReelRageBuff::UReelRageBuff()
{
    State(this, 5.f, {ReelTags::State_Raging, ReelTags::State_SuperArmor});
    Modifier(this, UReelAttributeSet::GetAttackPowerAttribute(), 20.f);
}
