#pragma once
#include "CoreMinimal.h"

/** Deterministic, bounded search. Collision/floor queries are supplied by the server. */
struct REEL_API FReelPartyPlacement
{
    // Tests a bounded set behind controller yaw, ignoring camera pitch/roll.
    // The caller checks capsule clearance, support and the entire path.
    static bool FindBehind(const FVector& Anchor, float ViewYaw, float Distance, float Radius,
        TFunctionRef<bool(FVector&)> Validate, FVector& OutLocation, bool bAvoidCameraRay = false);
    static bool Find(const FTransform& Origin, float PreviousHalfHeight, float IncomingHalfHeight,
        float CapsuleRadius, TFunctionRef<bool(FVector&)> Validate, FTransform& OutTransform);
};
