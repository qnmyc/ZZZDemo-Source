#include "AbilitySystem/ReelAttributeSet.h"
#include "UI/ReelDamageNumber.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "GameplayEffectExtension.h"
#include "Net/UnrealNetwork.h"

void UReelAttributeSet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION_NOTIFY(UReelAttributeSet, CurrentHealth, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UReelAttributeSet, MaxHealth, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UReelAttributeSet, CurrentRage, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UReelAttributeSet, MaxRage, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UReelAttributeSet, AttackPower, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UReelAttributeSet, DefensePower, COND_None, REPNOTIFY_Always);
}
void UReelAttributeSet::OnRep_CurrentHealth(const FGameplayAttributeData& OldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UReelAttributeSet, CurrentHealth, OldValue);
}
void UReelAttributeSet::OnRep_MaxHealth(const FGameplayAttributeData& OldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UReelAttributeSet, MaxHealth, OldValue);
}
void UReelAttributeSet::OnRep_CurrentRage(const FGameplayAttributeData& OldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UReelAttributeSet, CurrentRage, OldValue);
}
void UReelAttributeSet::OnRep_MaxRage(const FGameplayAttributeData& OldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UReelAttributeSet, MaxRage, OldValue);
}
void UReelAttributeSet::OnRep_AttackPower(const FGameplayAttributeData& OldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UReelAttributeSet, AttackPower, OldValue);
}
void UReelAttributeSet::OnRep_DefensePower(const FGameplayAttributeData& OldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UReelAttributeSet, DefensePower, OldValue);
}
void UReelAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
    Super::PreAttributeChange(Attribute, NewValue);
    if (Attribute == GetMaxHealthAttribute()) NewValue = FMath::Max(1.f, NewValue);
    if (Attribute == GetMaxRageAttribute() || Attribute == GetAttackPowerAttribute() ||
        Attribute == GetDefensePowerAttribute()) NewValue = FMath::Max(0.f, NewValue);
    if (Attribute == GetCurrentHealthAttribute()) NewValue = FMath::Clamp(NewValue, 0.f, GetMaxHealth());
    if (Attribute == GetCurrentRageAttribute()) NewValue = FMath::Clamp(NewValue, 0.f, GetMaxRage());
}
void UReelAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
    Super::PostGameplayEffectExecute(Data);
    UAbilitySystemComponent* ASC = GetOwningAbilitySystemComponent();
    if (!ASC || !ASC->IsOwnerActorAuthoritative()) return;
    const FGameplayAttribute Attribute = Data.EvaluatedData.Attribute;
    const bool bWasAlive = GetCurrentHealth() > 0.f && !ASC->HasMatchingGameplayTag(ReelTags::State_Dead);
    bool bHealthDepleted = false;
    if (Attribute == GetDamageTakenAttribute())
    {
        const float Damage = FMath::Max(0.f, GetDamageTaken());
        SetDamageTaken(0.f);
        if (bWasAlive && Damage > 0.f)
        {
            SetCurrentHealth(FMath::Clamp(GetCurrentHealth() - Damage, 0.f, GetMaxHealth()));
            bHealthDepleted = GetCurrentHealth() <= 0.f;
            UReelDamageNumberComponent::NotifyDamage(
                Data.EffectSpec.GetContext().GetOriginalInstigatorAbilitySystemComponent(), ASC, Damage);
            FGameplayEventData Event;
            Event.EventTag = ReelTags::Event_Hit;
            Event.EventMagnitude = Damage;
            Event.Instigator = Data.EffectSpec.GetContext().GetOriginalInstigator();
            Event.Target = ASC->GetAvatarActor();
            Event.ContextHandle = Data.EffectSpec.GetContext();
            ASC->HandleGameplayEvent(Event.EventTag, &Event);
        }
    }
    else if (Attribute == GetHealingReceivedAttribute())
    {
        const float Healing = FMath::Max(0.f, GetHealingReceived());
        SetHealingReceived(0.f);
        if (bWasAlive) SetCurrentHealth(FMath::Clamp(GetCurrentHealth() + Healing, 0.f, GetMaxHealth()));
    }
    else if (Attribute == GetRageGainAttribute())
    {
        const float Gain = FMath::Max(0.f, GetRageGain());
        SetRageGain(0.f);
        if (bWasAlive) SetCurrentRage(FMath::Clamp(GetCurrentRage() + Gain, 0.f, GetMaxRage()));
    }
    SetCurrentHealth(FMath::Clamp(GetCurrentHealth(), 0.f, GetMaxHealth()));
    SetCurrentRage(FMath::Clamp(GetCurrentRage(), 0.f, GetMaxRage()));
    // 死亡的可复制状态由角色层维护。本事件是服务器本地通知，不自动跨网络。
    if (bHealthDepleted && !ASC->HasMatchingGameplayTag(ReelTags::State_Dead))
    {
        FGameplayEventData Event;
        Event.EventTag = ReelTags::Event_Death;
        Event.Instigator = Data.EffectSpec.GetContext().GetOriginalInstigator();
        Event.Target = ASC->GetAvatarActor();
        Event.ContextHandle = Data.EffectSpec.GetContext();
        ASC->HandleGameplayEvent(Event.EventTag, &Event);
    }
}
