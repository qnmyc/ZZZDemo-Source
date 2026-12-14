#pragma once
#include "GameFramework/Info.h"
#include "AbilitySystemInterface.h"
#include "AbilitySystem/ReelAbilitySet.h"
#include "PartyCombat/ReelPartyCombatData.h"
#include "Camera/ReelCombatFeedbackComponent.h"
#include "Camera/ReelCombatTimeSubsystem.h"
#include "GameplayPrediction.h"
#include "ReelPartyMemberState.generated.h"

class AReelPartyPlayerState;
class AReelPartyCharacter;
class UReelAbilitySystemComponent;
class UReelAttributeSet;
class UReelFighterAttributeSet;
class UReelPartyComponent;
class UReelPartyActionAbility;
struct FGameplayEventData;

/** Retained server decision: survives client possession/ability binding order. */
USTRUCT()
struct FReelEntryConfirmation
{
    GENERATED_BODY()
    UPROPERTY() FGameplayAbilitySpecHandle Spec;
    UPROPERTY() FPredictionKey PredictionKey;
    UPROPERTY() TObjectPtr<AReelPartyCharacter> Avatar;
    UPROPERTY() float StartedAt = 0.f;
};

/** Stable ASC provider. The ASC's GAS OwnerActor remains the owning PlayerState. */
UCLASS()
class REEL_API AReelPartyMemberState : public AInfo, public IAbilitySystemInterface
{
    GENERATED_BODY()
public:
    AReelPartyMemberState();
    virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
    UReelAbilitySystemComponent* GetASC() const { return AbilitySystem; }
    const UReelAttributeSet* GetAttributes() const { return Attributes; }
    const UReelFighterAttributeSet* GetResources() const { return Resources; }
    AReelPartyPlayerState* GetPartyPlayerState() const;
    UReelPartyComponent* GetParty() const;
    void Initialize(AReelPartyPlayerState* Player, UReelPartyMemberDefinition* Data);
    void AttachAvatar(AReelPartyCharacter* Pawn);
    void DetachAvatar(AReelPartyCharacter* Pawn);
    void RefreshContext();
    void SetPresence(EReelMemberPresence NewPresence);
    bool IsAlive() const;
    bool IsControlled() const;
    bool ActivateAction(EReelPartyAction Kind, bool bCoordinator = false);
    void ConfirmEntry(FGameplayAbilitySpecHandle Spec, FPredictionKey PredictionKey);
    bool IsEntryConfirmed(FGameplayAbilitySpecHandle Spec, const FPredictionKey& PredictionKey, const AReelPartyCharacter* Pawn) const;
    bool StartHandoff(const FTransform& Destination, bool bRetreat);
    bool CanStartAction(EReelPartyAction Kind) const;
    FGameplayAbilitySpecHandle FindActionSpec(EReelPartyAction Kind) const;
    void AddResources(float Energy, float Decibels);
    UFUNCTION(NetMulticast, Unreliable) void PlayConfirmedImpact(UReelCombatActionData* Action, int32 Phase, FVector_NetQuantize Location, int32 Seed);
    UFUNCTION(NetMulticast, Unreliable) void ConfirmCombatFeedback(FReelCombatFeedbackMessage Message);
    UFUNCTION(NetMulticast, Reliable) void ConfirmAssistFeedback(FReelCombatFeedbackMessage Message);
    UFUNCTION(NetMulticast, Reliable) void ConfirmDefenseTime(FReelDefenseTime Event, AActor* Fighter, AActor* Opponent);
    float BeginDefenseTime(AActor* ParriedOpponent);
    float RemainingDefenseDelay() const;
    uint32 NextActionInstance() { return ++ActionSequence; }
    void OnActionFinished(EReelPartyAction Kind, bool bCancelled);
    void OpenFollowUp(float Seconds);
    void OpenDodgeCounter(float Seconds);
    bool HasFollowUp() const;
    bool HasDodgeCounter() const;
    bool IsPerfectDodgeNoticeActive() const;
    void ConsumeFollowUp();
    void ConsumeDodgeCounter();
    UPROPERTY(ReplicatedUsing=OnRep_Context, BlueprintReadOnly) TObjectPtr<UReelPartyMemberDefinition> Definition;
    UPROPERTY(ReplicatedUsing=OnRep_Context, BlueprintReadOnly) TObjectPtr<AReelPartyCharacter> Avatar;
    UPROPERTY(ReplicatedUsing=OnRep_Context, BlueprintReadOnly) EReelMemberPresence Presence = EReelMemberPresence::OffField;
    UPROPERTY(Replicated) uint32 AvatarGeneration = 0;
    FSimpleMulticastDelegate OnChanged;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    virtual void OnRep_Owner() override;
protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    UPROPERTY(Replicated) FReelEntryConfirmation EntryConfirmation;
    UFUNCTION() void OnRep_Context();
    void OnDeath(const FGameplayEventData* Event);
    void OnHit(const FGameplayEventData* Event);
    UPROPERTY(VisibleAnywhere) TObjectPtr<UReelAbilitySystemComponent> AbilitySystem;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UReelAttributeSet> Attributes;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UReelFighterAttributeSet> Resources;
    UPROPERTY() FReelAbilitySetGrantedHandles Grants;
    FReelDefenseTime LatestDefense;
    UPROPERTY(Replicated) float FollowUpUntil = 0.f;
    UPROPERTY(Replicated) float DodgeCounterUntil = 0.f;
    UPROPERTY(ReplicatedUsing=OnRep_PerfectDodgeNotice) float PerfectDodgeNoticeUntil = 0.f;
    UFUNCTION() void OnRep_PerfectDodgeNotice();
    FDelegateHandle DeathHandle;
    FDelegateHandle HitHandle;
    FActiveGameplayEffectHandle HitReactionEffect;
    bool bInitialized = false;
    bool bCoordinatorActivation = false;
    uint32 ActionSequence = 0;
};
