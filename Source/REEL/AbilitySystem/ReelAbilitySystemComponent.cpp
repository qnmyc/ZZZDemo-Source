// Copyright Epic Games, Inc. All Rights Reserved.
// Activation groups and tag relationships adapted from LyraAbilitySystemComponent.
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelGameplayAbility.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Animation/AnimMontage.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyTags.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "PartyCombat/ReelPartyActionAbility.h"
#include "PartyCombat/ReelCombatEffectContext.h"
#include "AbilitySystem/ReelAbilityTagRelationshipMapping.h"

bool UReelAbilitySystemComponent::IsActivationGroupBlocked(EReelAbilityActivationGroup Group) const
{
    return Group != EReelAbilityActivationGroup::Independent &&
        ActivationGroupCounts[static_cast<uint8>(EReelAbilityActivationGroup::ExclusiveBlocking)] > 0;
}
void UReelAbilitySystemComponent::NotifyAbilityActivated(FGameplayAbilitySpecHandle Handle, UGameplayAbility* Ability)
{
    Super::NotifyAbilityActivated(Handle, Ability);
    auto* ReelAbility = Cast<UReelGameplayAbility>(Ability);
    if (!ReelAbility) return;
    ++ActivationGroupCounts[static_cast<uint8>(ReelAbility->ActivationGroup)];
    if (ReelAbility->ActivationGroup == EReelAbilityActivationGroup::Independent) return;
    auto* Incoming=Cast<UReelPartyActionAbility>(Ability);
    const auto* IncomingSpec=FindAbilitySpecFromHandle(Handle);
    const auto* IncomingData=IncomingSpec ? Cast<UReelCombatActionData>(IncomingSpec->SourceObject.Get()) : nullptr;
    if(Incoming)Incoming->CaptureSourceEntry(nullptr,IncomingData);
    // Iterate under the GAS list lock; callbacks may end abilities or revoke equipment specs.
    ABILITYLIST_SCOPE_LOCK();
    for (const FGameplayAbilitySpec& Spec : GetActivatableAbilities())
    {
        for (UGameplayAbility* Instance : Spec.GetAbilityInstances())
        {
            auto* Other = Cast<UReelGameplayAbility>(Instance);
            if (Other && Other != Ability && Other->IsActive() &&
                Other->ActivationGroup == EReelAbilityActivationGroup::ExclusiveReplaceable && Other->CanBeCanceled())
            {
                // Capture the source transition while its phase clock still exists, before group cancellation.
                if(Incoming)Incoming->CaptureSourceEntry(Cast<UReelPartyActionAbility>(Other),IncomingData);
                Other->CancelAbility(Spec.Handle, AbilityActorInfo.Get(), Other->GetCurrentActivationInfo(), false);
            }
        }
    }
}
void UReelAbilitySystemComponent::NotifyAbilityEnded(FGameplayAbilitySpecHandle Handle, UGameplayAbility* Ability, bool bWasCancelled)
{
    Super::NotifyAbilityEnded(Handle, Ability, bWasCancelled);
    if (const auto* ReelAbility = Cast<UReelGameplayAbility>(Ability))
    {
        int32& Count = ActivationGroupCounts[static_cast<uint8>(ReelAbility->ActivationGroup)];
        ensure(Count > 0);
        Count = FMath::Max(0, Count - 1);
    }
}
void UReelAbilitySystemComponent::SetTagRelationshipMapping(UReelAbilityTagRelationshipMapping* Mapping) { TagRelationshipMapping = Mapping; }
void UReelAbilitySystemComponent::GetAdditionalActivationRequirements(const FGameplayTagContainer& Tags, FGameplayTagContainer& Required, FGameplayTagContainer& Blocked) const
{
    if (TagRelationshipMapping) TagRelationshipMapping->GetRequirements(Tags, Required, Blocked);
}
void UReelAbilitySystemComponent::ApplyAbilityBlockAndCancelTags(const FGameplayTagContainer& Tags, UGameplayAbility* RequestingAbility,
    bool bEnableBlockTags, const FGameplayTagContainer& BlockTags, bool bExecuteCancelTags, const FGameplayTagContainer& CancelTags)
{
    FGameplayTagContainer Block = BlockTags;
    FGameplayTagContainer Cancel = CancelTags;
    FGameplayTagContainer EffectiveTags = Tags;
    if (RequestingAbility)
        if (const auto* Spec = FindAbilitySpecFromHandle(RequestingAbility->GetCurrentAbilitySpecHandle())) EffectiveTags.AppendTags(Spec->GetDynamicSpecSourceTags());
    if (TagRelationshipMapping) TagRelationshipMapping->GetBlockAndCancel(EffectiveTags, Block, Cancel);
    Super::ApplyAbilityBlockAndCancelTags(Tags, RequestingAbility, bEnableBlockTags, Block, bExecuteCancelTags, Cancel);
}

FGameplayEffectContextHandle UReelAbilitySystemComponent::MakeEffectContext() const
{
    FGameplayEffectContextHandle Context = Super::MakeEffectContext();
    if (const auto* Member = Cast<AReelPartyMemberState>(GetOwner()))
    {
        // The PlayerState interface routes current input. It is not a stable damage source.
        Context.AddInstigator(const_cast<AReelPartyMemberState*>(Member), GetAvatarActor());
        if (Context.Get() && Context.Get()->GetScriptStruct()->IsChildOf(FReelCombatEffectContext::StaticStruct()))
        {
            auto* CombatContext = static_cast<FReelCombatEffectContext*>(Context.Get());
            CombatContext->MemberId = Member->Definition ? Member->Definition->MemberId : NAME_None;
            CombatContext->AvatarGeneration = Member->AvatarGeneration;
        }
    }
    return Context;
}

void UReelAbilitySystemComponent::OnGiveAbility(FGameplayAbilitySpec& Spec)
{
    Super::OnGiveAbility(Spec);
    OnAbilityListChanged.Broadcast();
}
void UReelAbilitySystemComponent::OnRemoveAbility(FGameplayAbilitySpec& Spec)
{
    Super::OnRemoveAbility(Spec);
    OnAbilityListChanged.Broadcast();
}
void UReelAbilitySystemComponent::OnRep_ActivateAbilities()
{
    Super::OnRep_ActivateAbilities();
    OnAbilityListChanged.Broadcast();
}

float UReelAbilitySystemComponent::PlayMontage(UGameplayAbility* Ability, FGameplayAbilityActivationInfo Activation,
    UAnimMontage* Montage, float Rate, FName Section, float StartTime)
{
    // UE 5.8's generic montage path leaves dynamic montage PlayCount unset.
    // GAS tasks use this path, so supply the segment's loop count for simulated proxies.
    const float Duration = Super::PlayMontage(Ability, Activation, Montage, Rate, Section, StartTime);
    if (Duration > 0.f && Montage && Montage->IsDynamicMontage() && ShouldRecordMontageReplication())
    {
        auto& Rep = GetRepAnimMontageInfo_Mutable();
        const auto& Segments = Montage->SlotAnimTracks[0].AnimTrack.AnimSegments;
        Rep.PlayCount = Segments.Num() ? FMath::Max(1.f, float(Segments[0].LoopingCount)) : 1.f;
        Rep.BlendOutTime = Montage->GetDefaultBlendOutTime();
    }
    return Duration;
}

void UReelAbilitySystemComponent::InputTagPressed(FGameplayTag Tag)
{
    if (!Tag.IsValid()) return;
    ABILITYLIST_SCOPE_LOCK();
    for (const FGameplayAbilitySpec& Spec : GetActivatableAbilities())
        if (Spec.Ability && Spec.GetDynamicSpecSourceTags().HasTagExact(Tag))
        {
            Pressed.AddUnique(Spec.Handle);
            Held.AddUnique(Spec.Handle);
        }
}
void UReelAbilitySystemComponent::InputTagReleased(FGameplayTag Tag)
{
    if (!Tag.IsValid()) return;
    ABILITYLIST_SCOPE_LOCK();
    for (const FGameplayAbilitySpec& Spec : GetActivatableAbilities())
        if (Spec.Ability && Spec.GetDynamicSpecSourceTags().HasTagExact(Tag))
        {
            Released.AddUnique(Spec.Handle);
            Held.Remove(Spec.Handle);
        }
}
void UReelAbilitySystemComponent::ProcessAbilityInput(bool bPaused)
{
    if (bPaused || HasMatchingGameplayTag(ReelTags::State_Dead) ||
        HasMatchingGameplayTag(ReelTags::State_Stunned) ||
        HasMatchingGameplayTag(ReelTags::State_InputBlocked))
    {
        ClearInput();
        return;
    }
    // 使用局部快照，Ability 回调可以安全地清空或修改下一帧队列。
    const auto PressedNow = MoveTemp(Pressed);
    const auto ReleasedNow = MoveTemp(Released);
    const auto HeldNow = Held;
    TArray<FGameplayAbilitySpecHandle> Activate;
    for (const auto Handle : HeldNow)
        if (FGameplayAbilitySpec* Spec = FindAbilitySpecFromHandle(Handle))
            if (const auto* Ability = Cast<UReelGameplayAbility>(Spec->Ability))
                if (!Spec->IsActive() && Ability->InputPolicy == EReelInputPolicy::WhileHeld)
                    Activate.AddUnique(Handle);
    for (const auto Handle : PressedNow)
        if (FGameplayAbilitySpec* Spec = FindAbilitySpecFromHandle(Handle))
        {
            Spec->InputPressed = true;
            if (Spec->IsActive()) AbilitySpecInputPressed(*Spec);
            else if (const auto* Ability = Cast<UReelGameplayAbility>(Spec->Ability))
                if (Ability->InputPolicy == EReelInputPolicy::OnPressed)
                    Activate.AddUnique(Handle);
        }
    for (const auto Handle : Activate)
    {
        const auto* Spec=FindAbilitySpecFromHandle(Handle);
        const auto* Pawn=Cast<AReelPartyCharacter>(GetAvatarActor());
        if (Pawn && Spec && Spec->GetDynamicSpecSourceTags().HasTagExact(
            ReelPartyTags::ActionTag(static_cast<uint8>(EReelPartyAction::Dodge))))
        {
            // Capture input before CharacterMovement consumes it. Send intent only:
            // the granted ability retains all cost, cooldown and displacement checks.
            FVector Input=Pawn->GetPendingMovementInputVector().GetSafeNormal2D();
            if (Input.IsNearlyZero()) Input=Pawn->GetCharacterMovement()->GetCurrentAcceleration().GetSafeNormal2D();
            const bool bMoving=!Input.IsNearlyZero() || Pawn->GetVelocity().SizeSquared2D()>=100.f;
            const float Yaw=Input.IsNearlyZero() ? Pawn->GetActorRotation().Yaw : Input.Rotation().Yaw;
            FGameplayEventData Event;
            Event.EventTag=ReelPartyTags::Input_Dodge;
            Event.EventMagnitude=FReelDodgeIntent::Encode(Yaw,bMoving);
            InternalTryActivateAbility(Handle,FPredictionKey(),nullptr,nullptr,&Event);
        }
        else TryActivateAbility(Handle);
    }
    for (const auto Handle : ReleasedNow)
        if (FGameplayAbilitySpec* Spec = FindAbilitySpecFromHandle(Handle))
        {
            Spec->InputPressed = false;
            if (Spec->IsActive()) AbilitySpecInputReleased(*Spec);
        }
}
void UReelAbilitySystemComponent::ClearInput()
{
    Pressed.Reset(); Released.Reset(); Held.Reset();
    // 不仅清空队列，还通知 WaitInputRelease，避免切换 Pawn/菜单后持续按住。
    ABILITYLIST_SCOPE_LOCK();
    for (FGameplayAbilitySpec& Spec : GetActivatableAbilities())
        if (Spec.InputPressed)
        {
            Spec.InputPressed = false;
            if (Spec.IsActive()) AbilitySpecInputReleased(Spec);
        }
}
void UReelAbilitySystemComponent::AbilitySpecInputPressed(FGameplayAbilitySpec& Spec)
{
    Super::AbilitySpecInputPressed(Spec);
    if (const UGameplayAbility* Instance = Spec.GetPrimaryInstance())
        if (Spec.IsActive())
            InvokeReplicatedEvent(EAbilityGenericReplicatedEvent::InputPressed, Spec.Handle,
                Instance->GetCurrentActivationInfo().GetActivationPredictionKey());
}
void UReelAbilitySystemComponent::AbilitySpecInputReleased(FGameplayAbilitySpec& Spec)
{
    Super::AbilitySpecInputReleased(Spec);
    if (const UGameplayAbility* Instance = Spec.GetPrimaryInstance())
        if (Spec.IsActive())
            InvokeReplicatedEvent(EAbilityGenericReplicatedEvent::InputReleased, Spec.Handle,
                Instance->GetCurrentActivationInfo().GetActivationPredictionKey());
}
