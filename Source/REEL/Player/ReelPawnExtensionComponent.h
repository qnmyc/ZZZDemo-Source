// Copyright Epic Games, Inc. All Rights Reserved.
// Adapted from LyraPawnExtensionComponent; REEL's PawnData stays on the configured Pawn class.
#pragma once
#include "Components/PawnComponent.h"
#include "Components/GameFrameworkInitStateInterface.h"
#include "ReelPawnExtensionComponent.generated.h"
class UReelAbilitySystemComponent;
UCLASS()
class REEL_API UReelPawnExtensionComponent : public UPawnComponent, public IGameFrameworkInitStateInterface
{
    GENERATED_BODY()
public:
    virtual FName GetFeatureName() const override { return TEXT("PawnExtension"); }
    virtual void CheckDefaultInitialization() override;
    virtual bool CanChangeInitState(UGameFrameworkComponentManager* Manager, FGameplayTag Current, FGameplayTag Desired) const override;
    virtual void HandleChangeInitState(UGameFrameworkComponentManager* Manager, FGameplayTag Current, FGameplayTag Desired) override;
    virtual void OnActorInitStateChanged(const FActorInitStateChangedParams& Params) override;
    void InitializeAbilitySystem(UReelAbilitySystemComponent* ASC);
    void UninitializeAbilitySystem();
protected:
    virtual void OnRegister() override;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    TWeakObjectPtr<UReelAbilitySystemComponent> AbilitySystem;
};
