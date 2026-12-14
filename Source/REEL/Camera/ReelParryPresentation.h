#pragma once
#include "Camera/ReelCombatCameraSettings.h"

struct FReelParryPresentationSample
{
    float Shot = 0.f;
    float Slow = 0.f;
    float Blur = 0.f;
    float Pitch = 0.f;
    float Yaw = 0.f;
    float Roll = 0.f;
    float Lateral = 0.f;
    bool bSuppressHandoff = false;
};

/** One confirmed parry owns its presentation independently of subsequent damage events. */
struct FReelParryPresentationRuntime
{
    void Start(double Now) { StartedAt = Now; LookExitAt = -1.; LookMagnitude = 0.f; }
    void Reset() { StartedAt = -100.; LookExitAt = -1.; LookMagnitude = 0.f; }
    double GetStartedAt() const { return StartedAt; }

    void NotifyLook(float Amount, double Now, const UReelCombatCameraSettings& S)
    {
        // The impact pose must be readable even while the player is moving the
        // mouse. After that protected beat, deliberate look input can exit early.
        if (Now-StartedAt <= S.ParryBlendIn+S.ParryHold || LookExitAt >= 0.) return;
        LookMagnitude += FMath::Abs(Amount);
        if (LookMagnitude >= 6.f) LookExitAt = Now;
    }

    static float Envelope(float Age, float In, float Hold, float Out)
    {
        if (Age < 0.f || Age >= In+Hold+Out) return 0.f;
        if (Age < In) return FMath::SmoothStep(0.f,1.f,Age/FMath::Max(In,.001f));
        return 1.f-FMath::SmoothStep(0.f,1.f,(Age-In-Hold)/FMath::Max(Out,.001f));
    }

    FReelParryPresentationSample Sample(double Now, const UReelCombatCameraSettings& S) const
    {
        FReelParryPresentationSample R;
        const float Age = Now-StartedAt;
        if (Age < 0.f || Age >= S.ParryBlendIn+S.ParryHold+S.ParryBlendOut) return R;
        const float LookExit = LookExitAt < 0. ? 1.f :
            1.f-FMath::SmoothStep(0.f,1.f,float((Now-LookExitAt)/.12));
        R.Shot = Envelope(Age,S.ParryBlendIn,S.ParryHold,S.ParryBlendOut)*LookExit;
        // The impact streaks clear before the held pose. Only the colour grade
        // follows the longer slow-motion clock.
        constexpr float Attack = .015f;
        const float Plateau = FMath::Max(0.f,S.ParryHitStop+S.ParrySlowHold-Attack);
        R.Slow = Envelope(Age,Attack,Plateau,S.DefenseSlowRelease)*LookExit;
        R.Blur = Envelope(Age,Attack,S.ParryBlurHold,S.ParryBlurFade)*LookExit;
        R.Roll = (S.ParryShotRoll + S.ParryRollKick*R.Blur)*R.Shot;
        R.bSuppressHandoff = R.Shot > KINDA_SMALL_NUMBER;
        if (Age < S.ParryShakeSeconds)
        {
            const float T = Age/FMath::Max(S.ParryShakeSeconds,.001f);
            // One readable kick and two diminishing rebounds; no 20 Hz / 30 fps aliasing.
            const float Kick = FMath::Cos(T*5.f*PI)*FMath::Square(1.f-T);
            R.Pitch = -S.ParryShakeDegrees*Kick*.65f;
            R.Yaw = S.ParryShakeDegrees*Kick*.35f;
            R.Lateral = S.ParryTranslationKick*Kick;
        }
        return R;
    }
private:
    double StartedAt = -100.;
    double LookExitAt = -1.;
    float LookMagnitude = 0.f;
};
