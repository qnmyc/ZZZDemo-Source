#pragma once
#include "Player/ReelGASCharacter.h"
#include "PartyCombat/ReelPartyCombatData.h"
#include "PartyCombat/ReelActionRecovery.h"
#include "Control/ReelCharacterControl.h"
#include "Camera/ReelCameraAssistInterface.h"
#include "ReelPartyCharacter.generated.h"

class AReelPartyMemberState;
class UReelPartyActionAbility;
class UReelCameraComponent;
class UReelCameraMode;

/** Lyra's three-byte acceleration payload, used only by simulated proxies. */
USTRUCT()
struct FReelReplicatedAcceleration
{
    GENERATED_BODY()
    UPROPERTY() uint8 XYDirection = 0;
    UPROPERTY() uint8 XYMagnitude = 0;
    UPROPERTY() int8 Z = 0;
};

UCLASS()
class REEL_API AReelPartyCharacter : public AReelGASCharacter, public IReelCameraAssistInterface
{
    GENERATED_BODY()
public:
    AReelPartyCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
    virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
    virtual void DoMove(float Right, float Forward) override;
    void UpdatePresenceCollision();
    virtual void EndViewTarget(APlayerController* PC) override;
    virtual void BecomeViewTarget(APlayerController* PC) override;
    virtual bool ShouldSuppressCameraLock() const override;
    virtual bool IsChainSelectionCameraActive() const override;
    virtual void GetIgnoredActorsForCameraPentration(TArray<const AActor*>& OutActors) const override;
    virtual void PreReplication(IRepChangedPropertyTracker& ChangedPropertyTracker) override;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Camera") TSubclassOf<UReelCameraMode> DefaultCameraMode;
    virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
    void SetMember(AReelPartyMemberState* Member);
    UFUNCTION(NetMulticast, Unreliable) void PlayDeflectSuccess(FVector_NetQuantize ImpactLocation);
    void RefreshMemberBinding();
    void BeginOutgoing(float ViewYaw, bool bPlayRetreat);
    bool FindHandoffPoint(const FVector& Anchor, float ViewYaw, float Distance, FVector& OutPoint,
        const AReelPartyCharacter* ShapeCharacter = nullptr) const;
    void SetCameraEntry(bool bActive, const FVector& Anchor);
    bool IsCameraEntering() const { return bCameraEntering; }
    FVector GetEntryCameraOffset() const { return bCameraEntering ? EntryCameraAnchor-GetActorLocation() : FVector::ZeroVector; }
    void FinishCameraEntry(bool bCancelled);
    void StartRetreatPresentation();
    void StartNormalEntryPresentation();
    void CompleteOutgoingAction();
    void FinishRetiring();
    bool CanSwitchOut(bool bConfirmedOpportunity = false) const;
    bool CanReturnToControl() const;
    void SetAction(UReelPartyActionAbility* Action);
    void ClearAction(UReelPartyActionAbility* Action);
    void BeginActionRecovery(UAnimMontage* Montage, bool bFinishBeforeLocomotion = false,
        float MoveExitTime = -1.f, float MoveExitBlend = .12f);
    void StopActionRecovery(float BlendSeconds = .1f);
    void FlushBufferedInput();
    void ArmDashAttack(bool bEnterSprint = false);
    bool IsSprintRecoveryActive() const { return ActionRecovery.BlocksSprint(*this); }
    bool IsInMainWorld() const;
    bool IsCityRunning() const { return CharacterControl->IsCityRunning(); }
    UReelCharacterControlComponent* GetCharacterControl() const { return CharacterControl; }
    void SetCityRunning(bool bValue);
    virtual void Tick(float DeltaSeconds) override;
    UFUNCTION(BlueprintPure) bool IsSprinting() const { return CharacterControl->IsSprinting(); }
    UFUNCTION(BlueprintPure) bool IsAssistApproaching() const { return bAssistApproaching; }
    void SetAssistApproaching(bool bValue);
    void StopAssistApproachPresentation();
    UPROPERTY(EditDefaultsOnly, Category="Combat|Assist", meta=(ClampMin="1")) float AssistApproachSpeed = 6000.f;
    // ZZZ Player_Default.WalkToRunModifier.DelayHandlers[0].DelayTime.
    UPROPERTY(EditDefaultsOnly, Category="Combat|Sprint") float SprintRunSeconds = 2.f;
    UPROPERTY(EditDefaultsOnly, Category="Combat|Sprint") float SprintAnimationRate = 1.25f;
    UPROPERTY(EditDefaultsOnly, Category="Combat|Sprint", meta=(ClampMin="1")) float SprintSpeedMultiplier = 1.2f;
    UPROPERTY(EditDefaultsOnly, Category="Combat|Presentation") TObjectPtr<UAnimMontage> SwitchOutMontage;
    UPROPERTY(EditDefaultsOnly, Category="Combat|Presentation") TObjectPtr<UAnimMontage> NormalEntryMontage;
    UPROPERTY(EditDefaultsOnly, Category="Combat|Presentation") float NormalEntryMoveExitTime = .1f;
    UPROPERTY(EditDefaultsOnly, Category="Combat|Presentation") TObjectPtr<UAnimMontage> HitFlyFrontMontage;
    UPROPERTY(EditDefaultsOnly, Category="Combat|Presentation") TObjectPtr<UAnimMontage> HitFlyBackMontage;
    void PlayHitFlyPresentation(bool bFromFront);
    UFUNCTION(Client, Reliable) void ClientPlayHitFlyPresentation(bool bFromFront, float ServerStartedAt);
    UFUNCTION(Client, Reliable) void ClientPlayGroundHit(UAnimMontage* Montage, float ServerStartedAt);
    UPROPERTY(EditDefaultsOnly, Category="Combat|Presentation") TArray<FName> UnarmedPresentationBones;
    UReelPartyActionAbility* GetAction() const { return CurrentAction.Get(); }
    bool ConsumeFootstepCue(uint8 SoundKind, bool bGateGait=true);
    UFUNCTION(BlueprintPure) AReelPartyMemberState* GetMember() const { return MemberState; }
    virtual bool CanJumpInternal_Implementation() const override;
    virtual void Landed(const FHitResult& Hit) override;
    void ClearBufferedCombatInput();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
protected:
    virtual void BindAbilitySystem() override;
    virtual void DetachAbilitySystem() override;
    virtual bool HasAbilitySystemContext() const override;
    virtual bool RetainAbilitySystemOnUnpossess() const override;
    virtual void InputPressed(FGameplayTag Tag) override;
    virtual void InputReleased(FGameplayTag Tag) override;
private:
    void UpdateCameraBodyVisibility(const FVector& CameraLocation, bool bRestore = false);
    TMap<TWeakObjectPtr<class UMeshComponent>, bool> CameraHiddenMeshes;
    bool bCameraBodyHidden = false;
    TSubclassOf<UReelCameraMode> DetermineCameraMode() const;
    UFUNCTION() void OnRep_Acceleration();
    UPROPERTY(VisibleAnywhere, Category="Camera") TObjectPtr<UReelCameraComponent> CombatCamera;
    UPROPERTY(ReplicatedUsing=OnRep_Acceleration) FReelReplicatedAcceleration ReplicatedAcceleration;
    UFUNCTION() void OnRep_Member();
    UPROPERTY(ReplicatedUsing=OnRep_Member) TObjectPtr<AReelPartyMemberState> MemberState;
    TWeakObjectPtr<UReelPartyActionAbility> CurrentAction;
    FReelActionRecovery ActionRecovery;
    FTimerHandle RetirementTimer;
    FReelControlInputBuffer& GetInputBuffer() { return CharacterControl->GetInputBuffer(); }
    float DashAttackUntil = 0.f;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="3C", meta=(AllowPrivateAccess="true")) TObjectPtr<UReelCharacterControlComponent> CharacterControl;
    UPROPERTY(ReplicatedUsing=OnRep_AssistApproach) bool bAssistApproaching = false;
    UPROPERTY(ReplicatedUsing=OnRep_AssistApproach) float AssistApproachStartedAt = -1.f;
    UPROPERTY(Transient) TObjectPtr<UAnimMontage> ActiveAssistApproachMontage;
    UFUNCTION() void OnRep_AssistApproach();
    UPROPERTY(Replicated) bool bCameraEntering = false;
    UPROPERTY(Replicated) FVector EntryCameraAnchor = FVector::ZeroVector;
    float RetirementViewYaw = 0.f;
    UPROPERTY(ReplicatedUsing=OnRep_SwitchOut) float SwitchOutStartedAt = -1.f;
    UPROPERTY(ReplicatedUsing=OnRep_NormalEntry) float NormalEntryStartedAt = -1.f;
    UFUNCTION() void OnRep_NormalEntry();
    UFUNCTION() void OnRep_SwitchOut();
    bool bPlayingSwitchOut = false;
    bool bRequestedSwitchOut = false;
    TSet<FName> PresentationHiddenBones;
    void UpdateUnarmedPresentation();
    double LastFootstepAt[3] = {-100., -100., -100.};
};
