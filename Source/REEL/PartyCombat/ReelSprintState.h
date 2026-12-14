#pragma once
#include "CoreMinimal.h"

/** Locomotion intent only; never owns dodge input locks or invulnerability. */
struct FReelSprintState
{
    float RunSeconds = 0.f;
    bool bPendingFromDodge = false;
    bool bSprinting = false;

    bool HasRunningIntent(bool bHasMovementInput, float SpeedSquared) const
    {
        // Removing dodge root motion can momentarily zero velocity. Held input
        // must retain an already qualified sprint request through that frame.
        return bHasMovementInput && (bSprinting || bPendingFromDodge || SpeedSquared > FMath::Square(100.f));
    }

    void Reset() { *this = FReelSprintState(); }
    void ArmFromDodge(bool bForward)
    {
        Reset();
        bPendingFromDodge = bForward;
    }
    void Advance(float DeltaSeconds, bool bRunning, bool bDodgeTail, float RunThreshold)
    {
        if (bDodgeTail)
        {
            RunSeconds = 0.f;
            bSprinting = false;
            return;
        }
        if (!bRunning)
        {
            Reset();
            return;
        }
        RunSeconds = bPendingFromDodge ? FMath::Max(0.f, RunThreshold) :
            RunSeconds + FMath::Max(0.f, DeltaSeconds);
        bPendingFromDodge = false;
        bSprinting = RunSeconds >= FMath::Max(0.f, RunThreshold);
    }
};
