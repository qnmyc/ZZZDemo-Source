#pragma once

#include "CoreMinimal.h"
#include <cmath>

/** Choose a physical camera position in the incoming fighter's rear hemisphere. */
struct FReelParryFraming
{
    static float OrbitYaw(float Facing, int Side, float Angle)
    {
        const float Safe = std::isfinite(Angle) ? std::fmin(65.f, std::fmax(35.f, Angle)) : 53.f;
        return Normalize(Facing + (Side < 0 ? -Safe : Safe));
    }

    static int ScreenSide(float Depth, float Lateral)
    {
        // The orbit sign is opposite to the target's screen side.
        if (Depth<=1.f || std::abs(Lateral)<Depth*.055f) return 0;
        return Lateral<0.f ? 1 : -1;
    }

    // Unproject the desired ground point through the tilted lens. Compensate
    // yaw so the physical side angle still matches the chosen approach.
    static FVector PlaceLens(float Orbit, int Side, FVector2D Anchor, float Pitch, float Roll,
        float HalfHeight, float Depth, float TanV, float Aspect, FRotator& OutRotation)
    {
        const float Sign = Side < 0 ? -1.f : 1.f;
        const double X = Sign*(.5-FMath::Clamp(Anchor.X,.35,.475));
        const double Y = FMath::Clamp(Anchor.Y,.65,.85);
        const FVector Ray(1.,2.*X*TanV*Aspect,2.*(.5-Y)*TanV);
        OutRotation = FRotator(Pitch,0.,-Sign*Roll);
        OutRotation.Yaw = FRotator::NormalizeAxis(Orbit-OutRotation.RotateVector(Ray).Rotation().Yaw);
        FVector Offset = -Depth*OutRotation.RotateVector(Ray);
        // Keep a low camera even when narrow views require a longer arm.
        Offset.Z = FMath::Clamp(Offset.Z,HalfHeight*.40,HalfHeight*1.18)-HalfHeight;
        return Offset;
    }

    static int ChooseSide(float FromYaw, float Facing, float PairYaw, float Angle, int Previous,
        int Preferred=0)
    {
        // Prefer a short orbit, unless it would hide one body behind the other.
        auto Cost = [&](int Side)
        {
            const float Candidate = OrbitYaw(Facing, Side, Angle);
            const float PairAngle = std::abs(Normalize(Candidate - PairYaw));
            const float Separation = std::fmin(PairAngle, 180.f - PairAngle);
            // Old screen position may break a near tie, never force a long orbit.
            const float CrossScreen = Preferred!=0 && Preferred!=Side ? 8.f : 0.f;
            return std::abs(Normalize(Candidate - FromYaw)) + CrossScreen +
                6.f * std::fmax(0.f, 35.f - Separation);
        };
        const float Difference = Cost(1) - Cost(-1);
        if (std::abs(Difference) < 3.f) return Previous < 0 ? -1 : 1;
        return Difference < 0.f ? 1 : -1;
    }

private:
    static float Normalize(float Degrees)
    {
        if (!std::isfinite(Degrees)) return 0.f;
        float Result = std::fmod(Degrees, 360.f);
        if (Result > 180.f) Result -= 360.f;
        if (Result <= -180.f) Result += 360.f;
        return Result;
    }
};
