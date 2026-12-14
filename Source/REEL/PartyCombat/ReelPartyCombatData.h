#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "PartyCombat/ReelEnemyHitAudio.h"
#include "Combat/ReelAttackRange.h"
#include "Combat/ReelTargetingProfile.h"
#include "ReelPartyCombatData.generated.h"

class AReelPartyCharacter;
class UAnimMontage;
class UAnimSequence;
class UReelPawnData;
class UTexture2D;
class UReelAbilityTagRelationshipMapping;
class UReelPartyActionAbility;
class UReelSourceCueTimeline;
class UMaterialInterface;

UENUM(BlueprintType)
enum class EReelPartyAction : uint8
{
    Basic, Dodge, DashAttack, DodgeCounter, Special, SpecialEX, Ultimate,
    QuickAssist, DefensiveAssist, EvasiveAssist, AssistFollowUp, Chain, Ranged
};

UENUM(BlueprintType)
enum class EReelMemberPresence : uint8 { OffField, Entering, Controlled, Outgoing, Retiring, Dead };

UENUM(BlueprintType)
enum class EReelSwitchActionPolicy : uint8 { Cancel, FinishCurrentStep, FinishAbility };

UENUM(BlueprintType)
enum class EReelAssistType : uint8 { Defensive, Evasive };

UENUM(BlueprintType)
enum class EReelEnemyRank : uint8 { Normal, Elite, Boss };

/** Hit delivery is independent of the input action: Billy Basic can fire shots. */
UENUM(BlueprintType)
enum class EReelHitDelivery : uint8 { MeleeSweep, Hitscan, Projectile, Area };

/** One source-authored hit, with its own geometry, damage and reaction. */
USTRUCT(BlueprintType)
struct FReelPartyHitEvent
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName SourceEvent;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Time = 0.f;
    /** Positive end time creates a persistent source collider, owned by this ability phase. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float ActiveUntil = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float HitInterval = 0.f;
    /** Zero is unlimited. One prevents re-hitting a target after it re-enters. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 MaxHitsPerTarget = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) EReelHitDelivery Delivery = EReelHitDelivery::MeleeSweep;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName MuzzleSocket;
    /** Zero inherits the phase's projectile configuration. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float ProjectileSpeed = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float ProjectileRadius = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float ProjectileRange = 0.f;
    /** Source frames converted to seconds. Negative retains the shared presentation default. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float AttackerHitStop = -1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float VictimHitStop = -1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FReelAttackRange> Ranges;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float DamageScale = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Daze = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float KnockUpSpeed = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float HitGravityAcceleration = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float HitFlightDuration = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bSmashTarget = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bHeavyImpact = false;
};

USTRUCT(BlueprintType)
struct FReelPartyCancelWindow
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) EReelPartyAction Action = EReelPartyAction::Dodge;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float FromTime = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float UntilTime = 0.f;
};

USTRUCT(BlueprintType)
struct FReelPartyStateWindow
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FGameplayTag State;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float FromTime = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float UntilTime = 0.f;
};

UENUM(BlueprintType)
enum class EReelPhaseInputSignal : uint8 { Pressed, Held, Released, Always };
UENUM(BlueprintType)
enum class EReelPhaseInputGate : uint8 { Any, Required, Forbidden };

USTRUCT(BlueprintType)
struct FReelPhaseWorldAnchor
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Name;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Time = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FVector FeetOffset = FVector::ZeroVector;
};

/** Ordered source transitions. First eligible edge wins, as in the source controller. */
USTRUCT(BlueprintType)
struct FReelPhaseInputBranch
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName NextPhase;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) EReelPhaseInputSignal Signal = EReelPhaseInputSignal::Pressed;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) EReelPhaseInputGate HeldGate = EReelPhaseInputGate::Any;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) EReelPhaseInputGate RecentClickGate = EReelPhaseInputGate::Any;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float FromTime = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float UntilTime = 0.f;
    /** Action-local animation progress, not an attribute, charge or damage buff. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName ProgressCounter;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float ProgressThreshold = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) EReelPhaseInputGate ProgressGate = EReelPhaseInputGate::Any;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bUseMoveDirection = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float MoveDirectionFrom = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float MoveDirectionUntil = 360.f;
    bool MatchesProgress(float Value) const
    { return ProgressGate==EReelPhaseInputGate::Any || (ProgressGate==EReelPhaseInputGate::Required)==(Value>=ProgressThreshold); }
    bool Matches(float Time,bool bPressed,bool bHeld,bool bRecentClick=false) const
    {
        const auto Gate=[](EReelPhaseInputGate Requirement,bool Value){return Requirement==EReelPhaseInputGate::Any || (Requirement==EReelPhaseInputGate::Required)==Value;};
        return Time>=FromTime && Time<UntilTime &&
            Gate(HeldGate,bHeld) && Gate(RecentClickGate,bRecentClick) &&
            (Signal==EReelPhaseInputSignal::Always || (Signal==EReelPhaseInputSignal::Pressed ? bPressed : Signal==EReelPhaseInputSignal::Held ? bHeld : !bHeld));
    }
};

/** Original animator property events used solely to advance a basic action. */
USTRUCT(BlueprintType)
struct FReelPhaseProgressEvent
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Counter;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Time = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Amount = 1.f;
};

/** Immutable phase configuration. Runtime hit sets and timers belong to the ability. */
USTRUCT(BlueprintType)
struct FReelPhaseActionExit
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere,BlueprintReadOnly) EReelPartyAction Action=EReelPartyAction::Basic;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) FName NextPhase;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float FromTime=0.f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float UntilTime=0.f;
};

USTRUCT(BlueprintType)
struct FReelPartyActionStep
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FReelPhaseProgressEvent> ProgressEvents;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FReelAttackRange> AttackRanges;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName SourceRangeConfig;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) EReelHitDelivery HitDelivery = EReelHitDelivery::MeleeSweep;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FReelPartyHitEvent> HitEvents;
    /** Ordered release times in source seconds. Empty uses ShotTime once. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<float> ShotTimes;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName MuzzleSocket;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float TargetAcquisitionRange = 1200.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FReelTargetingWindow> TargetingWindows;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bProjectileBlocksWorld = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FReelEnemyHitSoundLayer> ImpactSoundLayers;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName PhaseId;
    /** Named completion branches support sustained fire and recovery without assuming a melee combo. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName HeldNextPhase;
    /** Basic sustained gunfire accepts rapid clicks as well as holding the button. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bContinueWhileClicking = false;
    bool WantsHeldContinuation(bool bHeld, double SecondsSincePress, float ClickGrace) const
    { return bHeld || (bContinueWhileClicking && SecondsSincePress>=0. && SecondsSincePress<=ClickGrace); }
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName ReleasedNextPhase;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName ComboNextPhase;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName CompletionNextPhase;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FReelPhaseInputBranch> InputBranches;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FReelPhaseActionExit> ActionExits;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FReelPhaseWorldAnchor> WorldAnchors;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bUseExplicitCancelWindows = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FReelPartyCancelWindow> CancelWindows;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FReelPartyStateWindow> StateWindows;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float SwitchOpenTime = -1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float PerfectDodgeSeconds = .18f;
    /** Source Bool_IsMoving exit in animation seconds; negative keeps the full clip. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float LocomotionExitTime = -1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float LocomotionExitBlend = .12f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UAnimMontage> Montage;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UAnimSequence> SourceAnimation;
    /** Separate visual executor for Blake's original clone animation phases. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UAnimSequence> EchoAnimation;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UReelSourceCueTimeline> EchoPresentation;
    /** Detached source clones finish their own animation after the casting phase ends. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bIndependentEcho = false;
    /** Optional server-owned clone damage schedule, in seconds after spawning the clone. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<float> EchoHitTimes;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float EchoDamageRadius = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FVector EchoDamageOffset = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.1")) float PlayRate = 1.f;
    /** Source routines can begin an existing clip partway through (Blake uncharged Heavy). */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float MontageStartTime = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float DamageScale = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float Daze = 12.f;
    /** Source hit reaction vertical speed in UE centimetres/sec. Zero leaves the target unchanged. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float KnockUpSpeed = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bSmashTarget = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="1")) float HitStart = .2f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="1")) float HitEnd = .65f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="1")) float ComboStart = .65f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="1")) float ComboEnd = 1.f;
    /** RWBY UseAbility_Coroutine: routine -> cooldown -> input window -> complete/cancel. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bUseSourceTiming = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float SourceComboOpenTime = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float SourceComboCloseTime = 0.f;
    /** Zero retains montage completion instead of the source recovery clock. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float SourceRecoveryEndTime = 0.f;
    /** Authored internal animation handoff, in source seconds. Zero plays the whole montage. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float AutoAdvanceTime = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="1")) float CancelStart = .65f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bHeavyImpact = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bRadial = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bDealsDamage = true;
    /** E.g. Yang A4 has a second animation without requiring a fifth press. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bContinueWithoutInput = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float TravelDistance = 0.f;
    /** Facing-relative speed (metres/sec), X normalized to this animation's duration. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<class UCurveFloat> AttackTravelSpeed;
    /** Source time (seconds) -> vertical metres/sec; used only while airborne or entering an air attack. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<class UCurveFloat> VerticalTravelSpeed;
    /** Allow this phase's velocity curve to lift a grounded character at its authored positive key. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bLaunchFromGround = false;
    /** A source-authored aerial finisher can yield its recovery pose to landing. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bCompleteOnLanding = false;
    /** Quake: descending pose begins now; hit/recovery clock begins only after actual landing. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bRecoveryStartsOnLanding = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float ShotTime = .05f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1")) int32 ProjectileCount = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1")) float ProjectileSpeed = 6000.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1")) float ShotRange = 2500.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1")) float ProjectileRadius = 8.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.01")) float TravelDuration = .2f;

    /** Input windows never reopen at completion. Authored continuation uses bContinueWithoutInput. */
    bool CanAcceptComboInput(float SourceTime, float PhaseFraction) const;
    /** Wall-clock lifetime of a confirmed parry input. Never grants a cancel by itself. */
    float ParryBufferSeconds(EReelPartyAction Next, float PhaseElapsed, float DefaultSeconds, float SlowDelay) const;
    bool UsesShotSchedule() const { return !HitEvents.IsEmpty() || HitDelivery != EReelHitDelivery::MeleeSweep; }
    int32 GetShotCount() const { return !HitEvents.IsEmpty() ? HitEvents.Num() : ShotTimes.IsEmpty() ? 1 : ShotTimes.Num(); }
    float GetShotTime(int32 Index) const { return !HitEvents.IsEmpty() ? HitEvents[Index].Time : ShotTimes.IsEmpty() ? ShotTime : ShotTimes[Index]; }
};

/** UE-authored shot over the source animation, timed in montage seconds. */
USTRUCT(BlueprintType)
struct FReelActionCameraShot
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(DisplayName="动作阶段标识")) FName Phase;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(DisplayName="开始时间（秒）")) float StartSeconds = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(DisplayName="结束时间（秒）")) float EndSeconds = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(DisplayName="跟随骨骼")) FName AnchorBone;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(DisplayName="注视点偏移")) FVector LookOffset = FVector(0,0,45);
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(DisplayName="起点位置偏移")) FVector CameraOffset = FVector(180,70,45);
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(DisplayName="终点位置偏移")) FVector EndCameraOffset = FVector(150,45,48);
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(DisplayName="垂直视野角度")) float VerticalFOV = 38.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(DisplayName="混入时间")) float BlendIn = .08f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(DisplayName="混出时间")) float BlendOut = .22f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(DisplayName="隔离人物演出")) bool bIsolateSubject = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(DisplayName="背景材质")) TObjectPtr<UMaterialInterface> BackgroundMaterial;
};

UCLASS(BlueprintType)
class REEL_API UReelCombatActionData : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName ActionId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TSubclassOf<UReelPartyActionAbility> AbilityClass;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FText DisplayName;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString SourceDescription;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) EReelPartyAction Kind = EReelPartyAction::Basic;
    /** Source state graphs end unless a named edge is authored; array order is only storage. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bUseNamedPhaseGraph = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName StationaryEntryPhase;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FReelPartyActionStep> Steps;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Presentation|Camera") TArray<FReelActionCameraShot> CameraShots;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) EReelSwitchActionPolicy SwitchPolicy = EReelSwitchActionPolicy::FinishCurrentStep;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float EnergyCost = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float DecibelCost = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float Cooldown = .1f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float EnergyPerHit = 3.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float DecibelsPerHit = 60.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float InputBufferSeconds = .25f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float RecentClickSeconds = .25f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bInvulnerable = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bSuperArmor = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bAllowSwitchDuringActive = true;
    /** REEL impact presentation: hold Counter while a short collision-resolved recoil decays. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Presentation|Parry", meta=(ClampMin="0")) float ParryRecoilDistance = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Presentation|Parry", meta=(ClampMin="0.01")) float ParryRecoilSeconds = .14f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Presentation|Parry", meta=(ClampMin="0")) float ParryRecoilPoseTime = .06f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Presentation|Parry") TObjectPtr<class UCurveFloat> ParryRecoilFalloff;
    bool Validate(FString& Error) const;
    int32 FindPhaseIndex(FName Id) const;
    UFUNCTION(BlueprintPure, Category="REEL|Validation") FString GetConfigurationError() const;
};

USTRUCT(BlueprintType)
struct FReelPartyGroundHitReaction
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UAnimMontage> Montage;
    /** Source input/moving exit, in seconds from the beginning of the reaction. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float RecoverySeconds = .25f;
};

UCLASS(BlueprintType)
class REEL_API UReelPartyMemberDefinition : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName MemberId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FText DisplayName;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TSubclassOf<AReelPartyCharacter> PawnClass;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UReelPawnData> PawnData;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UTexture2D> Portrait;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UTexture2D> ChainPortrait;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Reactions") TMap<FName,FReelPartyGroundHitReaction> GroundHitReactions;
    // Video 2's controller-yaw rear entry. These are REEL tuning values,
    // separate from the source attack's damage, invulnerability and recovery.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="3C|Handoff", meta=(ClampMin="0", ClampMax="600")) float EntryDistance = 600.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="3C|Handoff", meta=(ClampMin="0.05", ClampMax="1")) float EntrySeconds = .35f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="3C|Handoff", meta=(ClampMin="0", ClampMax="600")) float RetreatDistance = 240.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Audio") FReelEnemyHitSoundLayer FootstepAudio;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Audio") FReelEnemyHitSoundLayer AnbiSprintFootsteps;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Audio") FReelEnemyHitSoundLayer AnbiSprintArmor;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Audio") TObjectPtr<USoundBase> DeflectSuccessSound;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Presentation") TObjectPtr<class UReelSourceEffectData> DeflectSuccessEffect;
    /** RWBY WarpToTarget entry pose; travel itself remains owned by the GAS task. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Presentation") TObjectPtr<UAnimMontage> AssistApproachMontage;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<TObjectPtr<UReelCombatActionData>> Actions;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UReelAbilityTagRelationshipMapping> TagRelationships;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) EReelAssistType AssistType = EReelAssistType::Defensive;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.1")) float AssistCostMultiplier = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float DefensiveAssistDaze = 35.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1")) float MaxHealth = 1000.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float Attack = 20.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float Defense = 0.f;
    const UReelCombatActionData* FindAction(EReelPartyAction Kind) const;
};

UCLASS(BlueprintType)
class REEL_API UReelPartyDefinition : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<TObjectPtr<UReelPartyMemberDefinition>> Members;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 MaxAssistPoints = 6;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float ChainSelectionSeconds = 3.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float AssistFollowUpSeconds = 1.5f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float MaxOutgoingSeconds = 12.f;
};
