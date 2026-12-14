#pragma once
#include "CoreMinimal.h"
#include "ReelAttackRange.generated.h"

UENUM(BlueprintType)
enum class EReelAttackShape : uint8 { Sphere, Box, Sector };

/** Immutable source geometry. Units are centimetres; offsets are relative to the character's feet. */
USTRUCT(BlueprintType)
struct FReelAttackRange
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FVector Offset = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Radius = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) EReelAttackShape Shape = EReelAttackShape::Sphere;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FVector BoxExtent = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Height = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float FanAngle = 360.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float InnerRadius = 0.f;
    /** Optional source wave radii in centimetres, keyed by phase time. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FVector2D> RadiusKeys;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FVector2D> InnerRadiusKeys;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Yaw = 0.f;
    /** A phase-owned world anchor, e.g. Ellen's frame-20 attack centre. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Anchor;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Socket;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float FromTime = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float UntilTime = 100.f;
    /** Source target.Damage is distinct from OverlapSphere, even if its Attack has a collider. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bSingleTarget = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bExcludePrimary = false;
    bool HasValidGeometry() const;
    bool ContainsSectorVolume(const FVector& LocalCenter, float TargetRadius, float TargetHalfHeight) const;
    FReelAttackRange AtTime(float Time) const;
};

struct FReelAttackRangeQuery
{
    static FTransform FeetFrame(const class AActor* Actor);
    static bool IsEnemy(const class AActor* Actor);
    static void Gather(class UWorld* World, const FTransform& Frame, const TArray<FReelAttackRange>& Ranges,
        float SourceTime, class AActor* Primary, TArray<class AActor*>& Out, const TMap<FName,FTransform>* Anchors = nullptr,
        const class AActor* SourceActor = nullptr);
    static class AActor* FindPrimary(class UWorld* World, const FTransform& Frame, float Radius);
    /** Geometry is shared; the ability supplies its authority-owned target policy. */
    static void GatherTargets(class UWorld* World, const FTransform& Frame, const TArray<FReelAttackRange>& Ranges,
        float SourceTime, class AActor* Primary, TArray<class AActor*>& Out, TFunctionRef<bool(const class AActor*)> IsTarget,
        const TMap<FName,FTransform>* Anchors = nullptr, const class AActor* SourceActor = nullptr);
};
