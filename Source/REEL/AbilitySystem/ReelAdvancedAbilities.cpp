#include "AbilitySystem/ReelAdvancedAbilities.h"
#include "AbilitySystem/ReelCombatEffects.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_WaitInputRelease.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "Combat/ReelCombatComponent.h"
#include "Data/ReelMeleeData.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimMontage.h"
#include "GameFramework/RootMotionSource.h"
UReelHeavyAttackAbility::UReelHeavyAttackAbility() { Kind = EReelAttackKind::Heavy; SetAssetTags(FGameplayTagContainer(ReelTags::Ability_Attack_Heavy)); }
UReelCleaveAbility::UReelCleaveAbility()
{
    Kind = EReelAttackKind::Heavy;
    SetAssetTags(FGameplayTagContainer(ReelTags::Ability_Attack_Cleave));
    CostGameplayEffectClass = UReelSpecialCost::StaticClass();
    CooldownGameplayEffectClass = UReelWeaponCooldown::StaticClass();
}
UReelWeaponSpecialAbility::UReelWeaponSpecialAbility()
{
    Kind = EReelAttackKind::WeaponSpecial; SetAssetTags(FGameplayTagContainer(ReelTags::Ability_Weapon_Special));
    CostGameplayEffectClass = UReelSpecialCost::StaticClass(); CooldownGameplayEffectClass = UReelWeaponCooldown::StaticClass();
}
UReelTrainingAttackAbility::UReelTrainingAttackAbility() { NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly; }
UReelDodgeAbility::UReelDodgeAbility()
{
    SetAssetTags(FGameplayTagContainer(ReelTags::Ability_Dodge));
    ActivationOwnedTags.AddTag(ReelTags::State_Dodging); ActivationBlockedTags.AddTag(ReelTags::State_Dodging);
    CooldownGameplayEffectClass = UReelDodgeCooldown::StaticClass();
}
bool UReelDodgeAbility::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    const FGameplayTagContainer* Source, const FGameplayTagContainer* Target, FGameplayTagContainer* Relevant) const
{
    const auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
    const auto* Avatar = Info ? Info->AvatarActor.Get() : nullptr;
    const auto* Combat = Avatar ? Avatar->FindComponentByClass<UReelCombatComponent>() : nullptr;
    if (ASC && ASC->HasMatchingGameplayTag(ReelTags::State_Attacking) && (!Combat || !Combat->CanCancelAttack())) return false;
    return Super::CanActivateAbility(Handle, Info, Source, Target, Relevant);
}
void UReelDodgeAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    const FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event)
{
    if (!CommitAbility(Handle, Info, Activation)) { EndAbility(Handle, Info, Activation, true, true); return; }
    auto* ASC = GetAbilitySystemComponentFromActorInfo();
    FGameplayTagContainer Cancel; Cancel.AddTag(ReelTags::Ability_Attack); Cancel.AddTag(ReelTags::Ability_Weapon_Special); Cancel.AddTag(ReelTags::Ability_Block);
    Cancel.AddTag(ReelTags::Ability_Weapon_Fire);
    Cancel.AddTag(ReelTags::Ability_Weapon_Reload);
    Cancel.AddTag(ReelTags::Ability_Weapon_Aim);
    ASC->CancelAbilities(&Cancel, nullptr, this);
    InvulnerableHandle = ApplyGameplayEffectToOwner(Handle, Info, Activation, GetDefault<UReelInvulnerableEffect>(), 1.f);
    auto* Avatar = GetAvatarActorFromActorInfo();
    if (const auto* Combat = Avatar->FindComponentByClass<UReelCombatComponent>())
        if (const auto* Data = Combat->GetCombatData())
            if (Data->DodgeAnimation) ASC->PlaySlotAnimationAsDynamicMontage(this, Activation, Data->DodgeAnimation, Data->MontageSlot, .05f, .1f, 1.f, 0.f);
    auto* Force = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(this, TEXT("Dodge"), Avatar->GetActorForwardVector(), 650.f, .5f, false, nullptr,
        ERootMotionFinishVelocityMode::ClampVelocity, FVector::ZeroVector, 100.f, true);
    Force->OnFinish.AddDynamic(this, &ThisClass::Finished); Force->ReadyForActivation();
}
void UReelDodgeAbility::Finished() { if (IsActive()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false); }
void UReelDodgeAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    const FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled)
{
    if (auto* ASC = GetAbilitySystemComponentFromActorInfo())
    {
        if (HasAuthority(&Activation) && InvulnerableHandle.IsValid()) ASC->RemoveActiveGameplayEffect(InvulnerableHandle);
        if (ASC->GetAnimatingAbility() == this) ASC->CurrentMontageStop(.1f);
    }
    InvulnerableHandle.Invalidate();
    Super::EndAbility(Handle, Info, Activation, bReplicate, bCancelled);
}
UReelBlockAbility::UReelBlockAbility()
{
    InputPolicy = EReelInputPolicy::WhileHeld;
    SetAssetTags(FGameplayTagContainer(ReelTags::Ability_Block));
    ActivationBlockedTags.AddTag(ReelTags::State_Attacking); ActivationBlockedTags.AddTag(ReelTags::State_Dodging);
}
void UReelBlockAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    const FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event)
{
    if (!CommitAbility(Handle, Info, Activation)) { EndAbility(Handle, Info, Activation, true, true); return; }
    BlockHandle = ApplyGameplayEffectToOwner(Handle, Info, Activation, GetDefault<UReelBlockEffect>(), 1.f);
    if (!GetAbilitySystemComponentFromActorInfo()->HasMatchingGameplayTag(ReelTags::Cooldown_Parry))
    {
        ParryHandle = ApplyGameplayEffectToOwner(Handle, Info, Activation, GetDefault<UReelParryEffect>(), 1.f);
        ApplyGameplayEffectToOwner(Handle, Info, Activation, GetDefault<UReelParryCooldown>(), 1.f);
    }
    auto* Task = UAbilityTask_WaitInputRelease::WaitInputRelease(this, true);
    Task->OnRelease.AddDynamic(this, &ThisClass::Released); Task->ReadyForActivation();
}
void UReelBlockAbility::Released(float HeldSeconds) { if (IsActive()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false); }
void UReelBlockAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    const FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled)
{
    if (auto* ASC = GetAbilitySystemComponentFromActorInfo())
    {
        if (HasAuthority(&Activation))
        {
            if (BlockHandle.IsValid()) ASC->RemoveActiveGameplayEffect(BlockHandle);
            if (ParryHandle.IsValid()) ASC->RemoveActiveGameplayEffect(ParryHandle);
        }
    }
    BlockHandle.Invalidate(); ParryHandle.Invalidate();
    Super::EndAbility(Handle, Info, Activation, bReplicate, bCancelled);
}
UReelRageAbility::UReelRageAbility()
{
    SetAssetTags(FGameplayTagContainer(ReelTags::Ability_Rage));
    CostGameplayEffectClass = UReelRageCost::StaticClass(); CooldownGameplayEffectClass = UReelRageCooldown::StaticClass();
    ActivationBlockedTags.AddTag(ReelTags::State_Raging);
}
void UReelRageAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    const FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event)
{
    if (CommitAbility(Handle, Info, Activation)) ApplyGameplayEffectToOwner(Handle, Info, Activation, GetDefault<UReelRageBuff>(), 1.f);
    EndAbility(Handle, Info, Activation, true, false);
}
