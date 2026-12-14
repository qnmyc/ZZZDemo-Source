#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "ReelGroundLocomotion.generated.h"

class UAnimSequence;
class UCurveFloat;

/** Original animator condition numbers are retained rather than reinterpreted at import. */
USTRUCT(BlueprintType)
struct REEL_API FReelGroundCondition
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Parameter;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Mode = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Threshold = 0.f;
};

USTRUCT(BlueprintType)
struct REEL_API FReelGroundTransition
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Destination;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FReelGroundCondition> Conditions;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float ExitSeconds = -1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float BlendSeconds = .1f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float StartOffsetSeconds = 0.f;
};

USTRUCT(BlueprintType)
struct REEL_API FReelGroundPose
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName State;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UAnimSequence> Animation;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bLoop = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bKeepJoystickRotation = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bStopping = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Duration = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float SourceRate = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float AuthoredSpeed = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float RotationForbiddenUntil = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UCurveFloat> RotationGain;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FReelGroundTransition> Transitions;
};

/** Recovered movement-only edges; attacks/hits remain owned by GAS. */
UCLASS(BlueprintType)
class REEL_API UReelGroundLocomotionData : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FReelGroundPose> Poses;
    // The native generator of Trigger_TurnBack was not recovered. These are UE adaptations.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="90", ClampMax="180")) float TurnBackAngle = 135.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float MinimumTurnSpeed = 100.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float DefaultRotationGain = 12.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString SourceEvidence;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString AdaptationNotes;
    int32 Find(FName State) const;
};

struct REEL_API FReelGroundIntent
{
    bool bCity = false;
    bool bMoving = false;
    bool bWalking = false;
    bool bSprinting = false;
    bool bAllowed = true;
    float StickForce = 1.f;
    float Speed = 0.f;
    float FacingYaw = 0.f;
    float DesiredYaw = 0.f;
};

/** No input locks, movement-mode changes, ability tags or montage ownership. */
struct REEL_API FReelGroundState
{
    int32 Pose = INDEX_NONE;
    uint32 Generation = 0;
    float Time = 0.f;
    float StartOffset = 0.f;
    float Blend = .1f;
    float Rate = 1.f;
    float TurnYaw = 0.f;
    bool bCity = false;
    bool bInterrupted = false;

    void Reset() { *this = FReelGroundState(); }
    void Advance(const UReelGroundLocomotionData& Data, const FReelGroundIntent& Intent, float DeltaSeconds);
    float RotationGain(const UReelGroundLocomotionData& Data) const;
    const FReelGroundPose* GetPose(const UReelGroundLocomotionData& Data) const;
private:
    void Enter(const UReelGroundLocomotionData& Data, FName Name, float Offset, float BlendSeconds, float DesiredYaw);
};

/** Entry event for simulated avatars; owners use the CharacterMovement prediction clock. */
USTRUCT()
struct FReelGroundPresentation
{
    GENERATED_BODY()
    UPROPERTY() int32 Pose = INDEX_NONE;
    UPROPERTY() uint32 Generation = 0;
    UPROPERTY() float StartOffset = 0.f;
    UPROPERTY() float Blend = .1f;
    UPROPERTY() float ServerStartedAt = 0.f;
};
