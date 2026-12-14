#pragma once
#include "Engine/DataAsset.h"
#include "ReelTargetingProfile.generated.h"

/** Decoded source weights, with explicit UE distance units. Selection stays server-authoritative. */
UCLASS(BlueprintType)
class REEL_API UReelTargetingProfile : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName SourceId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Radius = 2000.f;
    /** Retained source field; not treated as a minimum attack distance. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float SourceNearRadius = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FVector2D> DistanceWeight;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FVector2D> FacingWeight;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FVector2D> CameraWeight;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float OffscreenWeight = .5f;
    /** Source StunEntityApplyBeyondCamViewWeight; stunned targets can be exempt. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bApplyOffscreenWeightToStunned = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float StunBonus = .5f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bPreferManual = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bPreferPrevious = false;
    /** UE interpolation policy; source solver/enum implementation is not available. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float TurnSpeed = 1080.f;
    /** The input normalization and score composition remain an explicit UE adaptation. */
    float EvaluateScore(float NormalizedDistance, float NormalizedFacingAngle, float NormalizedCameraAngle,
        bool bOffscreen, bool bStunned) const
    {
        float Score = Sample(DistanceWeight, NormalizedDistance) + Sample(FacingWeight, NormalizedFacingAngle) +
            Sample(CameraWeight, NormalizedCameraAngle) + (bStunned ? StunBonus : 0.f);
        if (bOffscreen && (!bStunned || bApplyOffscreenWeightToStunned)) Score *= OffscreenWeight;
        return Score;
    }
    static float Sample(const TArray<FVector2D>& Keys, float Input)
    {
        if(Keys.IsEmpty())return 0.f;
        if(Input<=Keys[0].X)return Keys[0].Y;
        for(int32 I=1;I<Keys.Num();++I)if(Input<=Keys[I].X)
            return FMath::Lerp(Keys[I-1].Y,Keys[I].Y,FMath::Clamp((Input-Keys[I-1].X)/FMath::Max(.0001,Keys[I].X-Keys[I-1].X),0.,1.));
        return Keys.Last().Y;
    }
};

USTRUCT(BlueprintType)
struct FReelTargetingWindow
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float FromTime = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float UntilTime = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UReelTargetingProfile> Profile;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UReelTargetingProfile> BackupProfile;
    /** Raw source values, not a guessed mapping from steerType to UE interpolation modes. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 SourceSteerType = -1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 SourceSteerDirectionType = -1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float SourceRotateSpeedRatio = -1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bSelectOnEnter = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bForceReselect = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bMuteCamera = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bForbidRotation = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName SourceCameraLockId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float CameraBackRotateAngle = -1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float CameraExternalFanAngle = -1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bMouseModeLockCameraRotation = false;
};
