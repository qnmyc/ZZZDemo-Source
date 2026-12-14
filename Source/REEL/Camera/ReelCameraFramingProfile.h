#pragma once

#include "Engine/DataAsset.h"
#include "Curves/RichCurve.h"
#include "ReelCameraFramingProfile.generated.h"

UENUM(BlueprintType)
enum class EReelSourceCameraBlend : uint8
{
    Cut, EaseInOut, EaseIn, EaseOut, HardIn, HardOut, Linear, Custom
};

USTRUCT(BlueprintType)
struct FReelCameraBlendRule
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName From;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName To;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) EReelSourceCameraBlend Style = EReelSourceCameraBlend::Cut;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float Seconds = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FRuntimeFloatCurve CustomCurve;

    float Evaluate(float Alpha) const;
};

USTRUCT(BlueprintType)
struct FReelCameraFramingState
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName SourceName;
    // These are UE view-space corrections, not absolute world positions.
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FVector LocalOffset = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float HorizontalFOVOffset = 0.f;
};

USTRUCT(BlueprintType)
struct FReelCameraSelectionLens
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bEnabled = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName SourceKey;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="5", ClampMax="170")) float VerticalFieldOfView = 60.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FReelCameraBlendRule BlendIn;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FReelCameraBlendRule BlendOut;
};

/** Confirmed source scalars mapped onto Lyra's view-space third-person arm. */
USTRUCT(BlueprintType)
struct FReelCameraFollowSettings
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bEnabled = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName SourcePreset;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float DistanceCentimeters = 0.f;
    // UE forward/right/up axes; seconds to leave 1% of a stationary displacement.
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FVector PositionDamping = FVector::ZeroVector;
    // REEL discontinuity guard, not a recovered ZZZ parameter.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float TeleportResetDistance = 1000.f;
};

/** Per-view follow history, independent of action/lock state and immutable assets. */
struct REEL_API FReelCameraFollowRuntime
{
    FVector Update(const FVector& Pivot, const FRotator& Rotation, float DeltaSeconds,
        const FReelCameraFollowSettings& Settings);
    void Reset() { bInitialized = false; }
    static float Damp(float Displacement, float DampingSeconds, float DeltaSeconds);
private:
    FVector SmoothedPivot = FVector::ZeroVector;
    FVector PreviousPivot = FVector::ZeroVector;
    bool bInitialized = false;
};

/** Immutable recovered blends plus explicitly named REEL video-fit corrections. */
UCLASS(BlueprintType)
class REEL_API UReelCameraFramingProfile : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString SourceDescription;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FReelCameraFollowSettings Follow;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FReelCameraSelectionLens SelectionLens;
    // Player_QTE open/close mute camera locks. Combat targeting stays independent.
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bMuteLockDuringChainSelection = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName DefaultState;
    // REEL action routing; this mapping is an adaptation, not a recovered ZZZ state graph.
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName BasicActionState;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName OtherActionState;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName DodgeState;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName RangedState;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName ChainState;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FReelCameraFramingState> States;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FReelCameraBlendRule> Blends;

    const FReelCameraFramingState* FindState(FName Name) const;
    const FReelCameraBlendRule* FindBlend(FName From, FName To) const;
    UFUNCTION(BlueprintCallable, Category="Reel|Camera|Authoring")
    bool SetBlendCurve(int32 Index, const TArray<FVector4>& Keys);
    UFUNCTION(BlueprintPure, Category="Reel|Camera|Authoring")
    TArray<FVector4> GetBlendCurveKeys(int32 Index) const;
    UFUNCTION(BlueprintCallable, Category="Reel|Camera|Authoring")
    bool SetSelectionLensCurve(bool bEntering, const TArray<FVector4>& Keys);
    UFUNCTION(BlueprintPure, Category="Reel|Camera|Authoring")
    TArray<FVector4> GetSelectionLensCurveKeys(bool bEntering) const;
};

/** Controller-owned presentation state survives the Pawn handoff on QTE selection. */
struct REEL_API FReelCameraSelectionLensRuntime
{
    float Evaluate(const UReelCameraFramingProfile* Profile, bool bSelecting, double RealSeconds,
        float BaseHorizontalFOV, float ProjectionAspectRatio);
    void Reset() { *this = FReelCameraSelectionLensRuntime(); }
    float GetWeight() const { return Weight; }
    static float VerticalToHorizontal(float VerticalFOV, float AspectRatio);
    static float HorizontalToVertical(float HorizontalFOV, float AspectRatio);
private:
    void UpdateWeight(double RealSeconds);
    TWeakObjectPtr<const UReelCameraFramingProfile> ActiveProfile;
    FReelCameraBlendRule Blend;
    double StartSeconds = 0.;
    double LastSeconds = 0.;
    float FromWeight = 0.f;
    float TargetWeight = 0.f;
    float Weight = 0.f;
    bool bRequested = false;
};

/** One scoped action correction over continuously recomputed locomotion framing. */
struct REEL_API FReelCameraFramingRuntime
{
    void Request(const UReelCameraFramingProfile* Profile, FName State, const UObject* Owner, uint32 Generation);
    void Release(const UReelCameraFramingProfile* Profile, const UObject* Owner, uint32 Generation);
    void Update(const UReelCameraFramingProfile* Profile, float DeltaSeconds);
    void Reset();
    void ApplyTo(FVector& ViewLocation, const FRotator& ViewRotation, float& ViewFOV) const;
    const FVector& GetOffset() const { return Offset; }
    float GetFOVOffset() const { return FOVOffset; }
    FName GetState() const { return StateName; }
private:
    void Transition(const UReelCameraFramingProfile* Profile, FName State);
    TWeakObjectPtr<const UObject> RequestOwner;
    TWeakObjectPtr<const UReelCameraFramingProfile> ActiveProfile;
    FName StateName;
    FReelCameraBlendRule Blend;
    FVector FromOffset = FVector::ZeroVector;
    FVector TargetOffset = FVector::ZeroVector;
    FVector Offset = FVector::ZeroVector;
    float FromFOVOffset = 0.f;
    float TargetFOVOffset = 0.f;
    float FOVOffset = 0.f;
    float Elapsed = 0.f;
    bool bHasRequest = false;
    uint32 RequestGeneration = 0;
};
