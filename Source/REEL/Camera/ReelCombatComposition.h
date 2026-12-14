#pragma once
#include "CoreMinimal.h"

/** Video-fit hypothesis, intentionally independent of combat facing and target authority. */
struct REEL_API FReelCombatComposition
{
    float WideTime = 0.f;
    float NarrowTime = 0.f;
    bool bFar = false;
    float Distance = 0.f;
    void Reset() { *this = FReelCombatComposition(); }
    void Advance(float Occupancy, bool bHasTarget, float Delta, float Wide, float Narrow, float In, float Out)
    {
        WideTime = bHasTarget && Occupancy > Wide ? WideTime+Delta : 0.f;
        NarrowTime = !bHasTarget || Occupancy < Narrow ? NarrowTime+Delta : 0.f;
        if (!bFar && WideTime >= In) bFar = true;
        if (bFar && NarrowTime >= Out) bFar = false;
    }
    static bool Project(const FVector& Point, const FVector& View, const FRotator& Rotation,
        float HorizontalFOV, float Aspect, FVector2D& Result)
    {
        const FVector Local = Rotation.UnrotateVector(Point-View);
        if (Local.X <= 1.f) return false;
        const float Tan = FMath::Tan(FMath::DegreesToRadians(HorizontalFOV)*.5f);
        Result = FVector2D(.5f+Local.Y/(2.f*Local.X*Tan), .5f-Local.Z*Aspect/(2.f*Local.X*Tan));
        return true;
    }
    static float Outside(float Value, float Min, float Max)
    {
        return Value < Min ? Value-Min : Value > Max ? Value-Max : 0.f;
    }
};
