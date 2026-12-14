#include "AbilitySystem/ReelLightAttackAbility.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitInputPress.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "AbilitySystem/ReelDamageExecution.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "Combat/ReelCombatComponent.h"
#include "Equipment/ReelEquipmentComponent.h"
#include "Data/ReelMeleeData.h"
#include "Data/ReelWeaponDefinition.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "GameFramework/RootMotionSource.h"
UReelAttackAbility::UReelAttackAbility()
{
    ActivationOwnedTags.AddTag(ReelTags::State_Attacking);
    ActivationBlockedTags.AddTag(ReelTags::State_Attacking);
    ActivationBlockedTags.AddTag(ReelTags::State_Blocking);
    ActivationBlockedTags.AddTag(ReelTags::State_Dodging);
}
UReelLightAttackAbility::UReelLightAttackAbility() { SetAssetTags(FGameplayTagContainer(ReelTags::Ability_Attack_Light)); }
bool UReelAttackAbility::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    const FGameplayTagContainer* Source, const FGameplayTagContainer* Target, FGameplayTagContainer* Relevant) const
{
    const auto* Avatar = Info ? Info->AvatarActor.Get() : nullptr;
    const auto* Combat = Avatar ? Avatar->FindComponentByClass<UReelCombatComponent>() : nullptr;
    if (!Combat || !Combat->GetCombatData() || Combat->IsDead()) return false;
    if (const auto* Equipment = Avatar->FindComponentByClass<UReelEquipmentComponent>())
        if (const auto* Weapon = Equipment->GetDefinition(); Weapon && Weapon->bRanged) return false;
    if (Kind == EReelAttackKind::WeaponSpecial)
    {
        const auto* Equipment = Avatar->FindComponentByClass<UReelEquipmentComponent>();
        if (!Equipment || !Equipment->GetDefinition()) return false;
    }
    return Super::CanActivateAbility(Handle, Info, Source, Target, Relevant);
}
void UReelAttackAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    const FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event)
{
    if (!CommitAbility(Handle, Info, Activation)) { EndAbility(Handle, Info, Activation, true, true); return; }
    ComboIndex = 0; bBuffered = bWindowOpen = false;
    if (HasAuthority(&Activation))
    {
        auto* Hits = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, ReelTags::Event_MeleeHit);
        Hits->EventReceived.AddDynamic(this, &ThisClass::MeleeHit);
        Hits->ReadyForActivation();
    }
    PlayStep();
    if (Kind == EReelAttackKind::Light && IsActive()) ListenForInput();
}
void UReelAttackAbility::ListenForInput()
{
    auto* Task = UAbilityTask_WaitInputPress::WaitInputPress(this, false);
    Task->OnPress.AddDynamic(this, &ThisClass::ComboPressed); Task->ReadyForActivation();
}
void UReelAttackAbility::ComboPressed(float Waited)
{
    bBuffered = true; InputTime = GetWorld()->GetTimeSeconds();
    TryAdvanceCombo(); if (IsActive()) ListenForInput();
}
void UReelAttackAbility::ComboWindowChanged(bool bOpen) { bWindowOpen = bOpen; if (bOpen) TryAdvanceCombo(); }
bool UReelAttackAbility::TryAdvanceCombo()
{
    if (!IsActive() || Kind != EReelAttackKind::Light || !bWindowOpen || !bBuffered || GetWorld()->GetTimeSeconds() - InputTime > .25f) return false;
    const auto* Combat = GetAvatarActorFromActorInfo()->FindComponentByClass<UReelCombatComponent>();
    if (!Combat || ComboIndex + 1 >= Combat->GetCombatData()->LightCombo.Num()) return false;
    ++ComboIndex; bBuffered = bWindowOpen = false; PlayStep(); return true;
}
void UReelAttackAbility::PlayStep()
{
    auto* Avatar = GetAvatarActorFromActorInfo();
    auto* Combat = Avatar->FindComponentByClass<UReelCombatComponent>();
    auto* Data = Combat->GetCombatData();
    FReelAttackStep Step;
    if (Kind == EReelAttackKind::Light)
    {
        if (Data->LightCombo.IsValidIndex(ComboIndex)) Step = Data->LightCombo[ComboIndex];
        else { Step.Animation = Data->AttackAnimation; Step.DamageScale = 1.f; }
    }
    else Step = Kind == EReelAttackKind::Heavy ? Data->HeavyAttack : Data->WeaponSpecial;
    if (!Step.Animation) { MontageInterrupted(); return; }
    if (MontageTask) { MontageTask->EndTask(); MontageTask = nullptr; }
    Combat->EndAttack();
    auto* Equipment = Avatar->FindComponentByClass<UReelEquipmentComponent>();
    auto* Weapon = Equipment ? Equipment->GetDefinition() : nullptr;
    const bool bSpecial = Kind == EReelAttackKind::WeaponSpecial;
    const bool bCleave = GetAssetTags().HasTagExact(ReelTags::Ability_Attack_Cleave);
    DamageSpec = FGameplayEffectSpecHandle();
    if (HasAuthority(&CurrentActivationInfo))
    {
        DamageSpec = MakeOutgoingGameplayEffectSpec(UReelDamageEffect::StaticClass(), GetAbilityLevel());
        if (!DamageSpec.IsValid()) { MontageInterrupted(); return; }
        DamageSpec.Data->SetSetByCallerMagnitude(ReelTags::Data_Damage_Base, Weapon ? Weapon->BaseDamage : Data->BaseDamage);
        DamageSpec.Data->SetSetByCallerMagnitude(ReelTags::Data_Damage_Scale, Step.DamageScale * (bSpecial && Weapon ? Weapon->SpecialDamageScale : bCleave ? 1.5f : 1.f));
    }
    if (!Combat->BeginAttack(bCleave || (bSpecial && Weapon && Weapon->bRadialSpecial)))
    { MontageInterrupted(); return; }
    Combat->SetActiveAttack(this); Combat->PrepareAttackWarp();
    ActiveMontage = UAnimMontage::CreateSlotAnimationAsDynamicMontage(Step.Animation, Data->MontageSlot, .08f, .12f);
    MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this, NAME_None, ActiveMontage, 1.f, NAME_None, true, 1.f, 0.f, true);
    MontageTask->OnCompleted.AddDynamic(this, &ThisClass::MontageCompleted);
    MontageTask->OnInterrupted.AddDynamic(this, &ThisClass::MontageInterrupted);
    MontageTask->OnCancelled.AddDynamic(this, &ThisClass::MontageInterrupted);
    MontageTask->ReadyForActivation();
    if (bSpecial && Weapon && !Weapon->bRadialSpecial && IsActive())
    {
        auto* Force = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(this, TEXT("SpearThrust"), Avatar->GetActorForwardVector(), 600.f, .35f, false, nullptr,
            ERootMotionFinishVelocityMode::ClampVelocity, FVector::ZeroVector, 100.f, true);
        Force->ReadyForActivation();
    }
}
void UReelAttackAbility::MontageCompleted() { if (IsActive()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false); }
void UReelAttackAbility::MeleeHit(FGameplayEventData Event)
{
    if (!HasAuthority(&CurrentActivationInfo) || !IsActive() || !DamageSpec.IsValid() || Event.Instigator != GetAvatarActorFromActorInfo()) return;
    auto* Combat = GetAvatarActorFromActorInfo()->FindComponentByClass<UReelCombatComponent>();
    if (!Combat || !Combat->IsHitWindowOpen()) return;
    auto* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(const_cast<AActor*>(Event.Target.Get()));
    if (!TargetASC) return;
    FGameplayEffectSpec Spec(*DamageSpec.Data.Get());
    auto Context = Spec.GetContext().Duplicate();
    if (const FHitResult* Hit = Event.ContextHandle.GetHitResult()) Context.AddHitResult(*Hit, true);
    Spec.SetContext(Context);
    GetAbilitySystemComponentFromActorInfo()->ApplyGameplayEffectSpecToTarget(Spec, TargetASC);
}
void UReelAttackAbility::MontageInterrupted() { if (IsActive()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true); }
void UReelAttackAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    const FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled)
{
    if (Info && Info->AvatarActor.IsValid())
        if (auto* Combat = Info->AvatarActor->FindComponentByClass<UReelCombatComponent>()) Combat->EndAttack();
    bBuffered = bWindowOpen = false;
    DamageSpec = FGameplayEffectSpecHandle();
    Super::EndAbility(Handle, Info, Activation, bReplicate, bCancelled);
    ActiveMontage = nullptr; MontageTask = nullptr;
}
