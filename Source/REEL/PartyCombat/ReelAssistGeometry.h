#pragma once
#include <algorithm>
#include <cmath>

/** REEL range policy: acquisition uses the enemy AI radius; arrival uses the fighter's trace. */
struct FReelAssistGeometry
{
    // Allocate a bounded share of the missing distance to the part of this
    // specific movement sample inside the final 160 ms before first contact.
    static float ChainCorrection(float Previous, float Current, float Hit, float Gap)
    {
        constexpr float Window = .16f;
        constexpr float Limit = 90.f;
        if (!std::isfinite(Gap) || Gap<=0.f || Gap>Limit || Hit<=0.f || Current<=Previous) return 0.f;
        const float Start = std::max(Previous,Hit-Window);
        const float Slice = std::min(Current,Hit)-Start;
        if (Slice<=0.f) return 0.f;
        return std::min(Limit*Slice/Window, Gap*Slice/(Hit-Start));
    }
    static bool IsWithinPursuit(float DistanceSquared2D, float PursuitRadius)
    {
        return std::isfinite(DistanceSquared2D) && std::isfinite(PursuitRadius) &&
            DistanceSquared2D >= 0.f && PursuitRadius > 0.f && DistanceSquared2D <= PursuitRadius * PursuitRadius;
    }
    static float StopDistance(float FighterRadius, float EnemyRadius, float TraceReach)
    {
        return std::max(FighterRadius + EnemyRadius + 5.f, EnemyRadius + TraceReach * .65f);
    }
    static float TravelSeconds(float Distance, float StopDistance, float Speed)
    {
        return std::max(.05f, (Distance - StopDistance) / std::max(1.f, Speed));
    }
    static float CorrectionSeconds(float Elapsed, float Limit, float Distance, float StopDistance, float Speed)
    {
        if (!std::isfinite(Elapsed) || !std::isfinite(Limit) || Elapsed < 0.f || Elapsed >= Limit)
            return 0.f;
        // A moving target can leave the original endpoint. Correct only inside
        // the existing approach budget; each new task must not restart that budget.
        return std::min(Limit - Elapsed, TravelSeconds(Distance, StopDistance, Speed));
    }
};
