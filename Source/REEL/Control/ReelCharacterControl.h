#pragma once

#include "Components/ActorComponent.h"
#include "Engine/DataAsset.h"
#include "GameFramework/Info.h"
#include "PartyCombat/ReelSprintState.h"
#include "PartyCombat/ReelPartyCombatData.h"
#include "Control/ReelGroundLocomotion.h"
#include "ReelCharacterControl.generated.h"

UENUM(BlueprintType)
enum class EReelControlScene : uint8 { Combat, City };

/** Explicit per-map context. Author exactly one in each playable persistent level. */
UCLASS(Blueprintable)
class REEL_API AReel3CWorldContext : public AInfo
{
    GENERATED_BODY()
public:
    AReel3CWorldContext();
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Replicated, Category="3C") EReelControlScene Scene = EReelControlScene::Combat;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
};

/** UE locomotion adaptation. Source action windows stay in CombatActionData. */
UCLASS(BlueprintType)
class REEL_API UReelCharacterControlProfile : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="移动参数", meta=(DisplayName="行走速度", ClampMin="1")) float WalkSpeed = 180.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="移动参数", meta=(DisplayName="跑步速度", ClampMin="1")) float RunSpeed = 500.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="冲刺参数", meta=(DisplayName="持续跑步转冲刺时间", ClampMin="0")) float SprintDelay = 2.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="冲刺参数", meta=(DisplayName="冲刺速度倍率", ClampMin="1")) float SprintMultiplier = 1.2f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="动画参数", meta=(DisplayName="冲刺动画速率", ClampMin="0.01")) float SprintAnimationRate = 1.25f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="镜头适配", meta=(DisplayName="城市镜头最小距离", ClampMin="0")) float CityCameraMinimum = 220.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="镜头适配", meta=(DisplayName="战斗镜头最小距离", ClampMin="0")) float CombatCameraMinimum = 300.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="镜头适配", meta=(DisplayName="缩放平滑速度", ClampMin="0")) float ZoomInterpolationSpeed = 12.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="数据来源", meta=(DisplayName="原始数据依据")) FString SourceEvidence;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="数据来源", meta=(DisplayName="UE 适配说明")) FString AdaptationNotes;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="关联资产", meta=(DisplayName="关联镜头构图资产")) TObjectPtr<class UReelCameraFramingProfile> CameraFraming;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="关联资产", meta=(DisplayName="关联索敌配置资产")) TObjectPtr<class UReelTargetingProfile> Targeting;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="关联资产", meta=(DisplayName="原作地面移动状态")) TObjectPtr<UReelGroundLocomotionData> GroundLocomotion;
};

/** Game-thread observations. AnimBP consumes this without deciding movement permissions. */
USTRUCT(BlueprintType)
struct REEL_API FReelLocomotionSnapshot
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) FVector LocalVelocity = FVector::ZeroVector;
    UPROPERTY(BlueprintReadOnly) FVector LocalAcceleration = FVector::ZeroVector;
    UPROPERTY(BlueprintReadOnly) float GroundSpeed = 0.f;
    UPROPERTY(BlueprintReadOnly) bool bCity = false;
    UPROPERTY(BlueprintReadOnly) bool bWalking = false;
    UPROPERTY(BlueprintReadOnly) bool bSprinting = false;
    UPROPERTY(BlueprintReadOnly) bool bWantsMove = false;
    UPROPERTY(BlueprintReadOnly) bool bCanBrake = false;
    UPROPERTY(BlueprintReadOnly) FName StopReason = NAME_None;
};

/** A generation-scoped facing lease. Old callbacks cannot release a newer phase. */
struct REEL_API FReelFacingLease
{
    TWeakObjectPtr<UObject> Owner;
    uint32 Generation = 0;
    FName Source;
    bool Acquire(UObject* InOwner, uint32 InGeneration, FName InSource);
    bool Release(const UObject* InOwner, uint32 InGeneration);
    void Reset() { *this = FReelFacingLease(); }
};

/** Pawn-local input lifetime. Buffers are never transferred to another avatar. */
struct FReelControlInputBuffer
{
    TMap<FGameplayTag,FGameplayTag> HeldRoutes;
    FGameplayTag Pending;
    EReelPartyAction PendingKind = EReelPartyAction::Basic;
    float Until = 0.f;
    void Reset() { HeldRoutes.Reset(); Pending=FGameplayTag(); Until=0.f; }
};

/** Resolves gait/facing policy; CMC and GAS tasks remain movement executors. */
UCLASS(ClassGroup=(REEL), meta=(BlueprintSpawnableComponent))
class REEL_API UReelCharacterControlComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UReelCharacterControlComponent();
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="3C") TObjectPtr<UReelCharacterControlProfile> Profile;
    UFUNCTION(BlueprintPure, Category="3C") bool IsCity() const;
    UFUNCTION(BlueprintPure, Category="3C") bool IsSprinting() const;
    UFUNCTION(BlueprintPure, Category="3C") bool IsCityRunning() const { return bCityRunning; }
    void SetCityRunning(bool bRunning);
    void ResetSprint();
    FReelSprintState GetSprintPredictionState() const { return Sprint; }
    void RestoreSprintPredictionState(const FReelSprintState& State)
    {
        Sprint=State;
        bSprinting=State.bSprinting;
    }
    void ArmFromDodge(bool bForward);
    void UpdateLocomotion(float DeltaSeconds, bool bRecoveryBlocksSprint);
    FReelLocomotionSnapshot SampleLocomotion() const;
    FReelControlInputBuffer& GetInputBuffer() { return InputBuffer; }
    bool IsMovementBlocked() const;
    bool AllowsMovementFacing() const;
    float GetWalkSpeed() const;
    float GetRunSpeed(float Fallback) const;
    float GetSprintMultiplier() const;
    float GetSprintAnimationRate() const;
    void BeginFacing(UObject* Owner, uint32 Generation, FName Source);
    bool ApplyFacing(UObject* Owner, uint32 Generation, float Yaw, float DegreesPerSecond, float DeltaSeconds);
    void ReleaseFacing(const UObject* Owner, uint32 Generation);
    void ResetControl();
    float ResolveMovementYaw(FVector2D Input, float ViewYaw);
    void NotifyManualYaw(float Degrees);
    void AdvanceGroundMovement(float DeltaSeconds);
    FReelGroundState& GetGroundPredictionState() { return GroundState; }
    const UReelGroundLocomotionData* GetGroundData() const { return Profile ? Profile->GroundLocomotion.Get() : nullptr; }
    bool GetGroundRotation(float DeltaSeconds, float DesiredYaw, float& OutYawStep, float& OutFacingYaw) const;
    void GetGroundPresentation(int32& OutPose, float& OutOffset, float& OutBlend, float& OutRate) const;
    UFUNCTION(BlueprintPure, Category="3C|Debug") FString Describe() const;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    mutable TWeakObjectPtr<AReel3CWorldContext> Context;
    UPROPERTY(Replicated) bool bSprinting = false;
    UPROPERTY(Replicated) bool bCityRunning = false;
    FReelSprintState Sprint;
    FReelFacingLease Facing;
    FReelControlInputBuffer InputBuffer;
    FVector2D MovementAxis = FVector2D::ZeroVector;
    float MovementYaw = 0.f;
    FReelGroundState GroundState;
    UPROPERTY(Replicated) FReelGroundPresentation GroundPresentation;
};
