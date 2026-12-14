#pragma once

#include "CoreMinimal.h"

/** Follow the signed yaw of a turning montage without steering its character. */
struct FReelActionTurn
{
    int32 MontageId = INDEX_NONE;
    float Position = 0.f;
    float RootYaw = 0.f;
    float Remaining = 0.f;

    void Reset() { *this = FReelActionTurn(); }

    float Advance(int32 Id, float Time, float Yaw, float Delta, float MaxRate)
    {
        // A late view-target change, a new phase or a montage rewind starts a
        // fresh baseline. Never replay the elapsed part of another shot.
        const bool bNewSample = MontageId != Id || Time < Position || Delta <= 0.f;
        if (!bNewSample && Position == Time) return 0.f;
        Remaining = bNewSample ? 0.f : Remaining + FMath::FindDeltaAngleDegrees(RootYaw, Yaw);
        MontageId = Id;
        Position = Time;
        RootYaw = Yaw;
        const float Limit = FMath::Max(0.f, MaxRate * Delta);
        const float Step = FMath::Clamp(Remaining, -Limit, Limit);
        Remaining -= Step;
        return Step;
    }

    // The arm has already travelled through its blend angle. Fade only the
    // original framing error, otherwise a half-turn loses the subject midway.
    static FRotator BlendLook(const FRotator& Original, const FVector& FromAim,
        const FVector& BlendedAim, float Weight)
    {
        const FQuat Offset = FromAim.Rotation().Quaternion().Inverse() * Original.Quaternion();
        return (BlendedAim.Rotation().Quaternion() * FQuat::Slerp(Offset, FQuat::Identity, Weight)).Rotator();
    }
};
