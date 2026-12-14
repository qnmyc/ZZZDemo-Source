#pragma once
#include "CoreMinimal.h"

/** Only the current character's body drives this guard, never weapons or nearby enemies. */
struct FReelChainCameraClearance
{
    bool bActive = false;
    FVector Correction = FVector::ZeroVector;
    void Reset() { bActive = false; Correction = FVector::ZeroVector; }
    FVector Update(const FVector& Camera, const FVector& Body, const FVector& ViewForward, float Delta)
    {
        const float Distance = FVector::Distance(Camera, Body);
        if (Distance < 350.f) bActive = true;
        else if (Distance > 400.f) bActive = false;
        FVector Wanted = FVector::ZeroVector;
        if (bActive && Distance < 400.f)
        {
            const FVector Back = -ViewForward.GetSafeNormal();
            const float Along = FVector::DotProduct(Camera-Body, Back);
            const float Travel = -Along + FMath::Sqrt(FMath::Max(0.f, Along*Along+400.f*400.f-Distance*Distance));
            Wanted = Back * Travel;
        }
        const float Alpha = 1.f-FMath::Exp(-FMath::Max(0.f,Delta)/(bActive ? .045f : .12f));
        Correction = FMath::Lerp(Correction, Wanted, Alpha);
        FVector Result = Camera+Correction;
        // Do not spend the smoothing frames inside the character. World sweeps
        // in the caller remain authoritative if a wall prevents this clearance.
        if (bActive && FVector::DistSquared(Result,Body)<FMath::Square(250.f))
            Result = Body-ViewForward.GetSafeNormal()*250.f;
        return Result;
    }
};
