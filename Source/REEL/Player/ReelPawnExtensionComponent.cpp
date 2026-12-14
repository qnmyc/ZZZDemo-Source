// Copyright Epic Games, Inc. All Rights Reserved.
#include "Player/ReelPawnExtensionComponent.h"
#include "Player/ReelGASCharacter.h"
#include "Player/ReelPlayerState.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Components/GameFrameworkComponentManager.h"

void UReelPawnExtensionComponent::OnRegister()
{
    Super::OnRegister();
    RegisterInitStateFeature();
}
void UReelPawnExtensionComponent::BeginPlay()
{
    Super::BeginPlay();
    BindOnActorInitStateChanged(NAME_None, FGameplayTag(), false);
    TryToChangeInitState(ReelTags::InitState_Spawned);
    CheckDefaultInitialization();
}
void UReelPawnExtensionComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    UninitializeAbilitySystem();
    UnregisterInitStateFeature();
    Super::EndPlay(Reason);
}
void UReelPawnExtensionComponent::CheckDefaultInitialization()
{
    if (!GetComponentManager()) return;
    CheckDefaultInitializationForImplementers();
    static const TArray<FGameplayTag> Chain = { ReelTags::InitState_Spawned, ReelTags::InitState_DataAvailable,
        ReelTags::InitState_DataInitialized, ReelTags::InitState_GameplayReady };
    ContinueInitStateChain(Chain);
    // Re-possession can reuse a Pawn whose feature state already reached GameplayReady.
    if (HasReachedInitState(ReelTags::InitState_DataInitialized))
        if (auto* Character = GetPawn<AReelGASCharacter>()) Character->BindAbilitySystem();
}
bool UReelPawnExtensionComponent::CanChangeInitState(UGameFrameworkComponentManager* Manager, FGameplayTag Current, FGameplayTag Desired) const
{
    const auto* Character = GetPawn<AReelGASCharacter>();
    if (!Current.IsValid() && Desired == ReelTags::InitState_Spawned) return Character != nullptr;
    if (Current == ReelTags::InitState_Spawned && Desired == ReelTags::InitState_DataAvailable)
    {
        return Character && Character->HasAbilitySystemContext();
    }
    if (Current == ReelTags::InitState_DataAvailable && Desired == ReelTags::InitState_DataInitialized)
        return Manager->HaveAllFeaturesReachedInitState(GetOwner(), ReelTags::InitState_DataAvailable);
    return Current == ReelTags::InitState_DataInitialized && Desired == ReelTags::InitState_GameplayReady;
}
void UReelPawnExtensionComponent::HandleChangeInitState(UGameFrameworkComponentManager* Manager, FGameplayTag Current, FGameplayTag Desired)
{
    if (Desired == ReelTags::InitState_DataInitialized)
        if (auto* Character = GetPawn<AReelGASCharacter>()) Character->BindAbilitySystem();
}
void UReelPawnExtensionComponent::OnActorInitStateChanged(const FActorInitStateChangedParams& Params)
{
    if (Params.FeatureName != GetFeatureName() && Params.FeatureState == ReelTags::InitState_DataAvailable)
        CheckDefaultInitialization();
}
void UReelPawnExtensionComponent::InitializeAbilitySystem(UReelAbilitySystemComponent* ASC)
{
    if (AbilitySystem.Get() == ASC && ASC->GetAvatarActor() == GetOwner()) return;
    UninitializeAbilitySystem();
    if (auto* Existing = ASC->GetAvatarActor(); Existing && Existing != GetOwner())
        if (auto* Other = Cast<AReelGASCharacter>(Existing)) Other->DetachAbilitySystem();
    AbilitySystem = ASC;
}
void UReelPawnExtensionComponent::UninitializeAbilitySystem()
{
    if (auto* ASC = AbilitySystem.Get(); ASC && ASC->GetAvatarActor() == GetOwner())
    {
        ASC->ClearInput();
        ASC->CancelAllAbilities();
        ASC->RemoveAllGameplayCues();
        if (ASC->GetOwnerActor()) ASC->SetAvatarActor(nullptr);
        else ASC->ClearActorInfo();
    }
    AbilitySystem.Reset();
}
