#include "AbilitySystem/ReelDamageExecution.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Player/ReelPlayerState.h"
#include "Progression/ReelProgressionComponent.h"
#include "Equipment/ReelEquipmentComponent.h"
#include "Data/ReelWeaponDefinition.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyActionAbility.h"
#include "PartyCombat/ReelCombatEffectContext.h"
#include "PartyCombat/ReelDazeComponent.h"
namespace
{
struct FCaptures
{
    DECLARE_ATTRIBUTE_CAPTUREDEF(AttackPower);
    DECLARE_ATTRIBUTE_CAPTUREDEF(DefensePower);
    FCaptures()
    {
        DEFINE_ATTRIBUTE_CAPTUREDEF(UReelAttributeSet, AttackPower, Source, true);
        DEFINE_ATTRIBUTE_CAPTUREDEF(UReelAttributeSet, DefensePower, Target, false);
    }
};
const FCaptures& Captures() { static FCaptures Value; return Value; }
}
UReelDamageExecution::UReelDamageExecution()
{
    RelevantAttributesToCapture.Add(Captures().AttackPowerDef);
    RelevantAttributesToCapture.Add(Captures().DefensePowerDef);
}
void UReelDamageExecution::Execute_Implementation(const FGameplayEffectCustomExecutionParameters& Params,
    FGameplayEffectCustomExecutionOutput& Output) const
{
    auto* TargetASC = Params.GetTargetAbilitySystemComponent();
    if (!TargetASC || !TargetASC->IsOwnerActorAuthoritative() ||
        TargetASC->HasMatchingGameplayTag(ReelTags::State_Dead)) return;
    const auto& Spec = Params.GetOwningSpec();
    const auto* SourceASC = Params.GetSourceAbilitySystemComponent();
    const auto Resolve = [&](FGameplayTag Tag)
    {
        FGameplayEventData Event; Event.EventTag = Tag;
        Event.Instigator = SourceASC ? SourceASC->GetAvatarActor() : nullptr;
        Event.Target = TargetASC->GetAvatarActor(); Event.ContextHandle = Spec.GetContext();
        TargetASC->HandleGameplayEvent(Tag, &Event);
    };
    if (TargetASC->HasMatchingGameplayTag(ReelTags::State_Invulnerable))
    {
        if (auto* PartyPawn = Cast<AReelPartyCharacter>(TargetASC->GetAvatarActor()))
        {
            const auto* Context = Spec.GetContext().Get();
            if (auto* Action = PartyPawn->GetAction(); Action && Context && Context->GetScriptStruct()->IsChildOf(FReelCombatEffectContext::StaticStruct()))
                Action->ResolvePerfectDodge(Context->GetOriginalInstigator(), static_cast<const FReelCombatEffectContext*>(Context)->ActionInstance);
        }
        // Evaded remains generic damage feedback. Only the explicit defense window opens a counter.
        Resolve(ReelTags::Event_Evaded);
        return;
    }
    if (TargetASC->HasMatchingGameplayTag(ReelTags::State_Blocking) && SourceASC && SourceASC->GetAvatarActor() && TargetASC->GetAvatarActor() &&
        !Spec.CapturedSourceTags.GetSpecTags().HasTag(ReelTags::Attack_Unblockable))
    {
        const FVector Direction = (SourceASC->GetAvatarActor()->GetActorLocation() - TargetASC->GetAvatarActor()->GetActorLocation()).GetSafeNormal2D();
        if (FVector::DotProduct(Direction, TargetASC->GetAvatarActor()->GetActorForwardVector()) >= .342f)
        { Resolve(TargetASC->HasMatchingGameplayTag(ReelTags::Window_Parry) ? ReelTags::Event_Parried : ReelTags::Event_Blocked); return; }
    }
    FAggregatorEvaluateParameters Evaluation;
    Evaluation.SourceTags = Spec.CapturedSourceTags.GetAggregatedTags();
    Evaluation.TargetTags = Spec.CapturedTargetTags.GetAggregatedTags();
    float Attack = 0.f, Defense = 0.f;
    Params.AttemptCalculateCapturedAttributeMagnitude(Captures().AttackPowerDef, Evaluation, Attack);
    Params.AttemptCalculateCapturedAttributeMagnitude(Captures().DefensePowerDef, Evaluation, Defense);
    const float Base = FMath::Max(0.f, Spec.GetSetByCallerMagnitude(ReelTags::Data_Damage_Base, false, 0.f));
    // 防御为零时仍然有效，负防御不导致除零或放大伤害。
    const float Scale = FMath::Max(0.f, Spec.GetSetByCallerMagnitude(ReelTags::Data_Damage_Scale, false, 1.f));
    float MasteryScale = 1.f;
    float RankBonus = 0.f;
    if (SourceASC)
        if (const auto* PS = Cast<AReelPlayerState>(SourceASC->GetOwnerActor()))
            RankBonus = PS->GetProgression()->GetData()->DamagePerSkillRank;
    if (SourceASC)
        if (auto* PS = Cast<AReelPlayerState>(SourceASC->GetOwnerActor()))
            if (const auto* Avatar = SourceASC->GetAvatarActor())
                if (const auto* Equipment = Avatar->FindComponentByClass<UReelEquipmentComponent>())
                    if (const auto* Weapon = Equipment->GetDefinition())
                    {
                        MasteryScale = PS->GetProgression()->GetMasteryScale(Weapon->WeaponId);
                        PS->GetProgression()->AddMasteryHit(Weapon->WeaponId);
                    }
    const float RankScale = 1.f + FMath::Max(0.f,Spec.GetLevel()-1.f)*FMath::Max(0.f, RankBonus);
    const auto* Daze = TargetASC->GetAvatarActor() ? TargetASC->GetAvatarActor()->FindComponentByClass<UReelDazeComponent>() : nullptr;
    const float Vulnerability = Daze ? Daze->GetVulnerability() : 1.f;
    const float Damage = FMath::Max(0.f, Base + Attack) * Scale * RankScale * MasteryScale * Vulnerability * 100.f / (100.f + FMath::Max(0.f, Defense));
    if (Damage > 0.f)
        Output.AddOutputModifier(FGameplayModifierEvaluatedData(UReelAttributeSet::GetDamageTakenAttribute(), EGameplayModOp::Additive, Damage));
}
UReelDamageEffect::UReelDamageEffect()
{
    DurationPolicy = EGameplayEffectDurationType::Instant;
    Executions.AddDefaulted_GetRef().CalculationClass = UReelDamageExecution::StaticClass();
}
UReelRespawnEffect::UReelRespawnEffect()
{
    DurationPolicy = EGameplayEffectDurationType::Instant;
    auto& Modifier = Modifiers.AddDefaulted_GetRef();
    Modifier.Attribute = UReelAttributeSet::GetCurrentHealthAttribute();
    Modifier.ModifierOp = EGameplayModOp::Override;
    FSetByCallerFloat Magnitude;
    Magnitude.DataTag = ReelTags::Data_Health_Restore;
    Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(Magnitude);
}
