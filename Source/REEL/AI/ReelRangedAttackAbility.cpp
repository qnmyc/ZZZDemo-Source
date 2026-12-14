#include "AI/ReelRangedAttackAbility.h"
#include "AI/ReelAIController.h"
#include "AI/ReelEnemyProjectile.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "AbilitySystem/ReelDamageExecution.h"
#include "AbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Combat/ReelCombatComponent.h"
#include "Data/ReelMeleeData.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"

UReelRangedAttackAbility::UReelRangedAttackAbility()
{
    NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
    SetAssetTags(FGameplayTagContainer(ReelTags::Ability_Attack_Ranged));
    ActivationOwnedTags.AddTag(ReelTags::State_Attacking);
    ActivationBlockedTags.AddTag(ReelTags::State_Attacking);
    ActivationBlockedTags.AddTag(ReelTags::State_Blocking);
    ActivationBlockedTags.AddTag(ReelTags::State_Dodging);
}
void UReelRangedAttackAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event)
{
    if (!CommitAbility(Handle, Info, Activation)) { EndAbility(Handle, Info, Activation, true, true); return; }
    if (const auto* Combat = GetAvatarActorFromActorInfo()->FindComponentByClass<UReelCombatComponent>())
        if (const auto* Data = Combat->GetCombatData())
            if (Data->AttackAnimation) GetAbilitySystemComponentFromActorInfo()->PlaySlotAnimationAsDynamicMontage(
                this, Activation, Data->AttackAnimation, Data->MontageSlot, .08f, .1f, 1.f, 0.f);
    auto* Release = UAbilityTask_WaitDelay::WaitDelay(this, .35f);
    Release->OnFinish.AddDynamic(this, &ThisClass::Fire);
    Release->ReadyForActivation();
    auto* Recovery = UAbilityTask_WaitDelay::WaitDelay(this, 1.f);
    Recovery->OnFinish.AddDynamic(this, &ThisClass::Finished);
    Recovery->ReadyForActivation();
}
void UReelRangedAttackAbility::Fire()
{
    auto* Pawn = Cast<APawn>(GetAvatarActorFromActorInfo());
    auto* AI = Pawn ? Cast<AReelAIController>(Pawn->GetController()) : nullptr;
    AActor* Target = AI ? AI->GetCombatTarget() : nullptr;
    if (!Target || !AI->LineOfSightTo(Target)) return;
    const FVector Start = Pawn->GetActorLocation() + Pawn->GetActorForwardVector() * 70.f + FVector(0,0,25);
    const FTransform Transform((Target->GetActorLocation() - Start).Rotation(), Start);
    auto Spec = MakeOutgoingGameplayEffectSpec(UReelDamageEffect::StaticClass(), GetAbilityLevel());
    if (!Spec.IsValid()) return;
    Spec.Data->SetSetByCallerMagnitude(ReelTags::Data_Damage_Base, 6.f);
    auto* Projectile = GetWorld()->SpawnActorDeferred<AReelEnemyProjectile>(AReelEnemyProjectile::StaticClass(),
        Transform, Pawn, Pawn, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (Projectile)
    {
        Projectile->InitializeDamage(GetAbilitySystemComponentFromActorInfo(), Spec);
        Projectile->FinishSpawning(Transform);
    }
}
void UReelRangedAttackAbility::Finished()
{
    if (IsActive()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}
void UReelRangedAttackAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled)
{
    auto* ASC = GetAbilitySystemComponentFromActorInfo();
    if (ASC && ASC->GetAnimatingAbility() == this) ASC->CurrentMontageStop(.1f);
    Super::EndAbility(Handle, Info, Activation, bReplicate, bCancelled);
}
