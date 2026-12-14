#pragma once
#include "CoreMinimal.h"
#include "ReelEnemyDetectionVolume.generated.h"

/** Source DetectionConfigs dimensions. UE evaluates these around the enemy's feet.
 * This is an initial candidate filter, not the original alert accumulation solver. */
USTRUCT(BlueprintType)
struct FReelEnemyDetectionVolume
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Radius = 1500.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Angle = 150.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float AngleOffset = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Height = 400.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float HeightOffset = -100.f;
    /** Preserved for a future source alert-state implementation, not applied as instant aggro. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float SourceAlertGrowSpeed = 0.f;

    bool Contains(const FTransform& ObserverFeet, const FVector& CandidateFeet) const
    {
        // Feet-relative vertical bounds and full horizontal angle are explicit UE
        // mappings of source dimensions; native collision/alert consumption is unavailable.
        const FVector Offset = ObserverFeet.InverseTransformPositionNoScale(CandidateFeet);
        if (Offset.Z < HeightOffset || Offset.Z > HeightOffset + Height ||
            Radius <= 0.f || Offset.SizeSquared2D() > FMath::Square(Radius)) return false;
        if (Angle >= 360.f || Offset.SizeSquared2D() <= UE_KINDA_SMALL_NUMBER) return true;
        const float RelativeYaw = FMath::Abs(FMath::FindDeltaAngleDegrees(AngleOffset, Offset.Rotation().Yaw));
        return RelativeYaw <= FMath::Clamp(Angle, 0.f, 360.f) * .5f;
    }
};
