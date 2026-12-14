#include "AbilitySystem/ReelGameplayAbility.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "PartyCombat/ReelPartyTags.h"

bool UReelGameplayAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    const FGameplayTagContainer* Source, const FGameplayTagContainer* Target, FGameplayTagContainer* Relevant) const
{
    const auto* ASC = Info ? Cast<UReelAbilitySystemComponent>(Info->AbilitySystemComponent.Get()) : nullptr;
    if (!ASC || ASC->IsActivationGroupBlocked(ActivationGroup)) return false;
    FGameplayTagContainer Tags = GetAssetTags();
    if (const auto* Spec = ASC->FindAbilitySpecFromHandle(Handle)) Tags.AppendTags(Spec->GetDynamicSpecSourceTags());
    if (ASC->AreAbilityTagsBlocked(Tags)) return false;
    FGameplayTagContainer Required, Blocked;
    ASC->GetAdditionalActivationRequirements(Tags, Required, Blocked);
    if (!ASC->HasAllMatchingGameplayTags(Required) || ASC->HasAnyMatchingGameplayTags(Blocked)) return false;
    return Super::CanActivateAbility(Handle, Info, Source, Target, Relevant);
}

FGameplayEffectContextHandle UReelGameplayAbility::MakeEffectContext(const FGameplayAbilitySpecHandle Handle,
    const FGameplayAbilityActorInfo* ActorInfo) const
{
    if (!ActorInfo || !ActorInfo->AbilitySystemComponent.IsValid()) return Super::MakeEffectContext(Handle, ActorInfo);
    auto* ASC = ActorInfo->AbilitySystemComponent.Get();
    FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
    Context.SetAbility(this);
    if (const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(Handle)) Context.AddSourceObject(Spec->SourceObject.Get());
    return Context;
}

UReelGameplayAbility::UReelGameplayAbility()
{
    InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
    NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
    ActivationBlockedTags.AddTag(ReelTags::State_Dead);
    ActivationBlockedTags.AddTag(ReelTags::State_Stunned);
    ActivationBlockedTags.AddTag(ReelTags::State_InputBlocked);
    ActivationBlockedTags.AddTag(ReelPartyTags::State_PassiveTarget);
}
