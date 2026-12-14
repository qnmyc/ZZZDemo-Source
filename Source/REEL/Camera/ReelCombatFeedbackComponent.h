#pragma once
#include "Camera/ReelChainCameraClearance.h"
#include "Components/ActorComponent.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Camera/ReelCombatFollow.h"
#include "Camera/ReelParryPresentation.h"
#include "ReelCombatFeedbackComponent.generated.h"

class UReelCombatCameraSettings;
class UMaterialInstanceDynamic;
struct FReelCameraModeView;
UENUM()
enum class EReelCombatFeedback : uint8 { Hit, HeavyHit, Parry, EvasiveAssist };

USTRUCT()
struct FReelCombatFeedbackMessage
{
    GENERATED_BODY()
    UPROPERTY() TObjectPtr<APlayerController> Player;
    UPROPERTY() TObjectPtr<AActor> Source;
    UPROPERTY() TObjectPtr<AActor> Target;
    UPROPERTY() EReelCombatFeedback Kind = EReelCombatFeedback::Hit;
    UPROPERTY() uint32 Action = 0;
    UPROPERTY() int32 Phase = 0;
    UPROPERTY() uint32 HitSerial = 0;
    UPROPERTY() float ContactYaw = 0.f;
    UPROPERTY() float AttackerHitStop = -1.f;
    UPROPERTY() float VictimHitStop = -1.f;
};

/** Controller-owned view state and Lyra message listener survive normal party handoff. */
UCLASS(ClassGroup=(REEL))
class REEL_API UReelCombatFeedbackComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UReelCombatFeedbackComponent();
    UPROPERTY(EditAnywhere) TObjectPtr<UReelCombatCameraSettings> Settings;
    const UReelCombatCameraSettings* GetSettings() const;
    static UReelCombatFeedbackComponent* Find(const AActor* Actor);
    static void Publish(const FReelCombatFeedbackMessage& Message);
    void ApplyView(FReelCameraModeView& View, float Aspect, bool bSelecting);
    void ApplyPostProcess(struct FMinimalViewInfo& View, float SelectionWeight);
    void NotifyLookInput(float Value, bool bPitch = false);
    void NotifyExplicitLock() { LastLookAt = LastPitchAt = -100.; }
    bool IsManualLookRecent() const;
    bool IsManualPitchRecent() const;
    void NotifyPerfectDodge(const APawn* Pawn);
    void UpdatePresentation(const APawn* Pawn, bool bCounter, bool bExclusive);
    AActor* ResolveFollowTarget(const APawn* Pawn, AActor* Locked, AActor* ActionTarget, bool bDodge);
    FReelCombatFollow& GetFollowRuntime() { return FollowRuntime; }
    void UpdateChainFraming(bool bActive, float Delta);
    float GetChainFramingWeight() const { return ChainFramingWeight; }
    void ResetFeedback();
    void BeginHandoff();
    void ApplyHandoff(struct FMinimalViewInfo& View);
    float GetParryWeight() const;
    bool GetParryReturnYaw(float& OutYaw) const;
    void CollectHandoffOccluders(const FVector& ViewLocation, TArray<AActor*,TInlineAllocator<3>>& Out);
    UFUNCTION(BlueprintCallable, Category="REEL|Diagnostics") FString GetPresentationDebug() const;
    static float Envelope(float Age, float In, float Hold, float Out);
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    void Receive(FGameplayTag Channel, const FReelCombatFeedbackMessage& Message);
    FGameplayMessageListenerHandle Listener;
    void StartParry(APlayerController* PC);
    float PerfectDodgeWeight() const;
    TWeakObjectPtr<const APawn> EvadePawn;
    double EvadeAt = -100.;
    double CounterAt = -100.;
    TWeakObjectPtr<AActor> PendingSource;
    TWeakObjectPtr<AActor> PendingTarget;
    double PendingUntil = -100.;
    float PendingContactYaw = 0.f;
    FVector ShotFromLocation = FVector::ZeroVector;
    FRotator ShotFromRotation = FRotator::ZeroRotator;
    float ShotFromFOV = 0.f;
    TWeakObjectPtr<AActor> ParrySource;
    TWeakObjectPtr<AActor> ParryTarget;
    int32 ParrySide = 0;
    float ParryAxis = 0.f;
    FVector ParryShotOffset = FVector::ZeroVector;
    FRotator ParryShotRotation = FRotator::ZeroRotator;
    TWeakObjectPtr<AActor> PreviousParryEnemy;
    float ParryShotDistance = 0.f;
    FVector ParryImpactPoint = FVector::ZeroVector;
    FReelParryPresentationRuntime ParryPresentation;
    TWeakObjectPtr<AActor> FollowTarget;
    FReelCombatFollow FollowRuntime;
    double FocusUntil = 0.;
    bool bHadLock = false;
    double LastLookAt = -100.;
    double LastPitchAt = -100.;
    double ImpactAt = -100.;
    double ParryAt = -100.;
    double EvasiveUntil = -100.;
    TWeakObjectPtr<AActor> EvasiveSource;
    EReelCombatFeedback ImpactKind = EReelCombatFeedback::Hit;
    TArray<FString> RecentEvents;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BlurMID;
    TWeakObjectPtr<APawn> HandoffPawn;
    TWeakObjectPtr<APawn> ParryOutgoing;
    TArray<TWeakObjectPtr<APawn>,TInlineAllocator<3>> HiddenRetreats;
    FVector HandoffLocation = FVector::ZeroVector;
    FRotator HandoffRotation = FRotator::ZeroRotator;
    float HandoffFOV = 80.f;
    double HandoffAt = -100.;
    float ChainFramingWeight = 0.f;
    FReelChainCameraClearance ChainClearance;
    void ApplyChainClearance(struct FMinimalViewInfo& View);
};
