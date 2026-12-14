#pragma once
#include "CoreMinimal.h"

class AReelPartyCharacter;
class UAnimMontage;

/** Cosmetic tail after the ability has released its input, hit windows and motion. */
struct FReelActionRecovery
{
    static constexpr float DodgeLocomotionBlendSeconds = .12f;
    static bool CanReleaseToMovement(bool bGrounded,bool bBlocked,bool bHasInput,bool bDodgeTailPending)
    { return bGrounded && !bBlocked && bHasInput && !bDodgeTailPending; }
    static bool IsDodgeTailPending(float Position, float Length, float MoveExitTime = -1.f)
    {
        const float End = MoveExitTime >= 0.f ? MoveExitTime : Length - DodgeLocomotionBlendSeconds;
        return Position < FMath::Max(0.f, End);
    }
    void Begin(AReelPartyCharacter& Pawn, UAnimMontage* Montage, bool bFinishBeforeLocomotion = false,
        float MoveExitTime = -1.f, float MoveExitBlend = DodgeLocomotionBlendSeconds);
    bool BlocksSprint(const AReelPartyCharacter& Pawn) const;
    void Update(AReelPartyCharacter& Pawn);
    void Stop(AReelPartyCharacter& Pawn, float BlendSeconds);
    void Reset();
private:
    TWeakObjectPtr<UAnimMontage> Tail;
    int32 InstanceId = INDEX_NONE;
    bool bReleasedInAir = false;
    bool bPreserveFullClip = false;
    float LocomotionExitTime = -1.f;
    float LocomotionExitBlend = DodgeLocomotionBlendSeconds;
};
