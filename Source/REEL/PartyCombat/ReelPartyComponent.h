#pragma once
#include "Components/ActorComponent.h"
#include "PartyCombat/ReelPartyCombatData.h"
#include "ReelPartyComponent.generated.h"

class AReelPartyMemberState;
class AReelPartyCharacter;
class UReelDazeComponent;

UENUM(BlueprintType)
enum class EReelPartySwitchReason : uint8 { Normal, QuickAssist, PerfectAssist, Chain };

inline bool ReelUsesHandoffPresentation(EReelPartySwitchReason Reason)
{
    return Reason==EReelPartySwitchReason::Chain || Reason==EReelPartySwitchReason::PerfectAssist;
}

USTRUCT(BlueprintType)
struct FReelAssistOpportunity
{
    GENERATED_BODY()
    UPROPERTY() uint32 Id = 0;
    UPROPERTY(BlueprintReadOnly) TObjectPtr<AActor> Source;
    UPROPERTY() uint32 AttackId = 0;
    UPROPERTY(BlueprintReadOnly) float ExpiresAt = 0.f;
    UPROPERTY(BlueprintReadOnly) int32 Cost = 1;
    UPROPERTY(BlueprintReadOnly) bool bPerfect = false;
    UPROPERTY(BlueprintReadOnly) bool bParryable = true;
    UPROPERTY() uint32 ControlRevision = 0;
};

USTRUCT(BlueprintType)
struct FReelChainSession
{
    GENERATED_BODY()
    UPROPERTY() uint32 Id = 0;
    UPROPERTY(BlueprintReadOnly) TObjectPtr<AActor> Target;
    UPROPERTY() uint32 StunCycle = 0;
    UPROPERTY(BlueprintReadOnly) float SelectionDeadline = 0.f;
    UPROPERTY(BlueprintReadOnly) float SelectionDuration = 3.f;
    UPROPERTY(BlueprintReadOnly) int32 LeftCandidate = INDEX_NONE;
    UPROPERTY(BlueprintReadOnly) int32 RightCandidate = INDEX_NONE;
    UPROPERTY(BlueprintReadOnly) bool bSelecting = false;
    UPROPERTY(BlueprintReadOnly) bool bExecuting = false;
};

/** Party mutations are server transactions; per-member GAS owns personal resources. */
UCLASS(ClassGroup=(REEL), meta=(BlueprintSpawnableComponent))
class REEL_API UReelPartyComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UReelPartyComponent();
    FSimpleMulticastDelegate OnPartyChanged;
    bool Initialize(UReelPartyDefinition* InDefinition);
    void ResetForWorldTravel();
    bool SpawnInitial(APlayerController* Controller, const FTransform& Transform);
    AReelPartyMemberState* GetCurrentMember() const;
    int32 GetAliveMemberCount() const;
    int32 FindRelativeMember(int32 Direction) const;
    bool SwitchTo(int32 Index, EReelPartySwitchReason Reason, uint32 OpportunityId = 0);
    UFUNCTION(BlueprintCallable) void RequestSwitch(int32 Direction);
    UFUNCTION(BlueprintCallable) void RequestCancelChain();
    UFUNCTION(BlueprintCallable) void RequestChainChoice(bool bRight);
    UFUNCTION(Server, Reliable) void ServerChainChoice(bool bRight, uint32 SessionId, uint32 ExpectedRevision);
    UFUNCTION(Server, Reliable) void ServerRequestSwitch(int32 Index, uint32 ExpectedRevision, uint32 RequestId, uint32 OpportunityId, uint32 SessionId);
    UFUNCTION(Server, Reliable) void ServerCancelChain(uint32 SessionId);
    void AddAssistPoints(int32 Amount);
    bool OpenAssistOpportunity(AActor* Source, uint32 AttackId, float Seconds, bool bPerfect, bool bParryable, int32 Cost);
    void CloseAssistOpportunity(const AActor* Source, uint32 AttackId);
    bool TryStartChain(UReelDazeComponent* Target, AReelPartyMemberState* TriggerMember, uint32 TriggerAction);
    void OnChainActionFinished(AReelPartyMemberState* Member);
    void ConfirmChainHit(UReelDazeComponent* Target, AReelPartyMemberState* Member, uint32 ActionId);
    bool HasConfirmedChainHit() const { return ChainSession.bExecuting && bChainHitConfirmed; }
    void EndChain();
    TArray<int32> GetChainCandidates() const;
    void MemberDied(AReelPartyMemberState* Member);
    bool IsAssistAvailableFor(int32 Index, uint32 Id) const;
    bool IsWithinAssistPursuit(const AActor* Source) const;
    int32 GetAssistCost(int32 Index) const;
    UPROPERTY(ReplicatedUsing=OnRep_Party, BlueprintReadOnly) TObjectPtr<UReelPartyDefinition> Definition;
    UPROPERTY(ReplicatedUsing=OnRep_Party, BlueprintReadOnly) TArray<TObjectPtr<AReelPartyMemberState>> Members;
    UPROPERTY(ReplicatedUsing=OnRep_Party, BlueprintReadOnly) int32 CurrentIndex = INDEX_NONE;
    UPROPERTY(ReplicatedUsing=OnRep_Party, BlueprintReadOnly) int32 AssistPoints = 6;
    UPROPERTY(Replicated, BlueprintReadOnly) int32 HitCount = 0;
    UPROPERTY(Replicated) double LastHitTime = -100.;
    void RegisterConfirmedHit();
    UPROPERTY(ReplicatedUsing=OnRep_Party) uint32 ControlRevision = 0;
    UPROPERTY(ReplicatedUsing=OnRep_Party, BlueprintReadOnly) FReelAssistOpportunity AssistOpportunity;
    UPROPERTY(ReplicatedUsing=OnRep_Party, BlueprintReadOnly) FReelChainSession ChainSession;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* Tick) override;
protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    UFUNCTION() void OnRep_Party();
    AReelPartyCharacter* PreparePawn(AReelPartyMemberState* Member, APlayerController* Controller, const FTransform& Transform, bool bPlacementValidated = false, bool bChainRecall = false);
    bool FindSwitchPlacement(const AReelPartyCharacter* Previous, const AReelPartyMemberState* Next, FTransform& Transform) const;
    void OpenChainSelection();
    uint32 NextRequestId = 0;
    uint32 LastServerRequestId = 0;
    uint32 NextOpportunityId = 0;
    uint32 NextSessionId = 0;
    bool bSwitchInProgress = false;
    bool bChainHitConfirmed = false;
};
