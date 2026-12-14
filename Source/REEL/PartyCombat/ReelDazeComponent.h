#pragma once
#include "Components/ActorComponent.h"
#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "PartyCombat/ReelPartyCombatData.h"
#include "ReelDazeComponent.generated.h"

class UReelPartyComponent;
class AReelPartyMemberState;

UCLASS()
class REEL_API UReelDazeAttributeSet : public UAttributeSet
{
    GENERATED_BODY()
public:
    UPROPERTY(ReplicatedUsing=OnRep_Daze, BlueprintReadOnly) FGameplayAttributeData Daze = 0.f;
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UReelDazeAttributeSet, Daze)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(Daze)
    GAMEPLAYATTRIBUTE_VALUE_SETTER(Daze)
    UPROPERTY(ReplicatedUsing=OnRep_MaxDaze, BlueprintReadOnly) FGameplayAttributeData MaxDaze = 100.f;
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UReelDazeAttributeSet, MaxDaze)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(MaxDaze)
    GAMEPLAYATTRIBUTE_VALUE_SETTER(MaxDaze)
    virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
    virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
private:
    UFUNCTION() void OnRep_Daze(const FGameplayAttributeData& Old);
    UFUNCTION() void OnRep_MaxDaze(const FGameplayAttributeData& Old);
};

UCLASS(ClassGroup=(REEL), meta=(BlueprintSpawnableComponent))
class REEL_API UReelDazeComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UReelDazeComponent();
    void Initialize(UAbilitySystemComponent* ASC, EReelEnemyRank InRank, float Maximum = 100.f);
    void AddDaze(UAbilitySystemComponent* Source, float Amount);
    bool TryReserve(UReelPartyComponent* Party, AReelPartyMemberState* TriggerMember, uint32 ActionId);
    bool CanUseMember(const AReelPartyMemberState* Member, int32 AliveCount) const;
    bool ConsumeStep(AReelPartyMemberState* Member, int32 AliveCount);
    void Release(UReelPartyComponent* Party);
    void HandleDeath();
    void ApplyExtremeVision(float Rate, float Seconds);
    int32 GetLimit(int32 AliveCount) const;
    bool IsStunned() const { return bStunned; }
    uint32 GetStunCycle() const { return StunCycle; }
    float GetVulnerability() const { return bStunned ? Vulnerability : 1.f; }
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float StunSeconds = 15.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Vulnerability = 1.5f;
    UPROPERTY(Replicated, BlueprintReadOnly) EReelEnemyRank Rank = EReelEnemyRank::Normal;
    UPROPERTY(Replicated, BlueprintReadOnly) int32 UsedSteps = 0;
    UPROPERTY(Replicated, BlueprintReadOnly) TArray<FName> UsedMembers;
    UPROPERTY(Replicated, BlueprintReadOnly) bool bStunned = false;
    UPROPERTY(Replicated) uint32 StunCycle = 0;
    UPROPERTY(Replicated) float StunEndsAt = 0.f;
    FSimpleMulticastDelegate OnDazeChanged;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* Tick) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    UFUNCTION() void OnRep_Vision();
    UPROPERTY(ReplicatedUsing=OnRep_Vision) float VisionRate = 1.f;
    UPROPERTY(Replicated) float VisionEndsAt = 0.f;
    float PreviousTimeDilation = 1.f;
    bool bVisionApplied = false;
    void ValueChanged(const FOnAttributeChangeData& Data);
    void FinishStun();
    TWeakObjectPtr<UAbilitySystemComponent> AbilitySystem;
    TWeakObjectPtr<UReelPartyComponent> ReservedParty;
    FDelegateHandle DazeHandle;
    TSet<FString> TriggeredActions;
    float ReservedAt = 0.f;
    bool bDead = false;
};
