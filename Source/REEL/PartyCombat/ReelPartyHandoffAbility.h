#pragma once
#include "AbilitySystem/ReelGameplayAbility.h"
#include "Abilities/Tasks/AbilityTask.h"
#include "ReelPartyHandoffAbility.generated.h"

class AReelPartyCharacter;
class UReelPartyMemberDefinition;
class UReelPartyHandoffAbility;

UCLASS()
class UReelPartyHandoffClock : public UAbilityTask
{
    GENERATED_BODY()
public:
    UReelPartyHandoffClock();
    static UReelPartyHandoffClock* Start(UReelPartyHandoffAbility* Owner);
    virtual void TickTask(float DeltaTime) override;
};

/** Server-authorized entry/retreat. GAS owns the clock; CharacterMovement owns
 * collision and replicated root motion. No damage or invulnerability is granted. */
UCLASS()
class REEL_API UReelPartyHandoffAbility : public UReelGameplayAbility
{
    GENERATED_BODY()
public:
    UReelPartyHandoffAbility();
    virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        const FGameplayTagContainer* Source = nullptr, const FGameplayTagContainer* Target = nullptr,
        FGameplayTagContainer* Relevant = nullptr) const override;
    virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event) override;
    virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled) override;
    void Advance(float DeltaSeconds);
private:
    bool StartMovement();
    TWeakObjectPtr<AReelPartyCharacter> Pawn;
    UPROPERTY() TObjectPtr<const UReelPartyMemberDefinition> Settings;
    FTransform Destination;
    uint16 RootMotionId = 0;
    float Remaining = 0.f;
    float ServerStartedAt = 0.f;
    float BindingDeadline = 0.f;
    bool bRetreat = false;
    bool bStarted = false;
    bool bEnding = false;
};
