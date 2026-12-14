#pragma once

#include "CoreMinimal.h"

// Collision changes arm length only. View/control rotation remains owned by the camera mode.
namespace ReelCameraCollision
{
    inline float WeightedBlockFraction(float HitTime, float RayLength, float PushOut, float Weight)
    {
        const float Blocked = FMath::Clamp(HitTime - FMath::Max(0.f, PushOut) / FMath::Max(1.f, RayLength), 0.f, 1.f);
        return FMath::Lerp(1.f, Blocked, FMath::Clamp(Weight, 0.f, 1.f));
    }

    inline float Blend(float From, float To, float DeltaTime, float TimeConstant)
    {
        if (DeltaTime <= 0.f) return From;
        return TimeConstant > UE_SMALL_NUMBER
            ? FMath::Lerp(From, To, 1.f - FMath::Exp(-DeltaTime / TimeConstant)) : To;
    }

    inline float ResolveArmFraction(float Current, float HardLimit, float SoftLimit, float DeltaTime,
        float BlendInTime, float BlendOutTime, float HoldTime, bool bReset, float& HoldRemaining)
    {
        HardLimit = FMath::Clamp(HardLimit, 0.f, 1.f);
        const float Desired = FMath::Min(HardLimit, FMath::Clamp(SoftLimit, 0.f, 1.f));
        const float Step = FMath::Max(0.f, DeltaTime);
        HoldTime = FMath::Max(0.f, HoldTime);
        if (bReset)
        {
            HoldRemaining = Desired < 1.f ? HoldTime : 0.f;
            return Desired;
        }

        // The central sphere is a safety limit, even during recovery or a long frame.
        if (Current > HardLimit)
        {
            Current = HardLimit;
            HoldRemaining = HoldTime;
        }
        if (Desired < Current)
        {
            Current = Blend(Current, Desired, Step, BlendInTime);
            HoldRemaining = HoldTime;
        }
        else if (Desired > Current)
        {
            // Consume only the hold portion of this frame before damping the remainder.
            // This makes recovery consistent at 30/60/120 fps and across a frame hitch.
            const float Held = FMath::Min(Step, HoldRemaining);
            HoldRemaining -= Held;
            Current = Blend(Current, Desired, Step - Held, BlendOutTime);
        }
        else if (Desired < 1.f)
        {
            HoldRemaining = HoldTime;
        }
        return FMath::Clamp(Current, 0.f, HardLimit);
    }
}
