#pragma once
#include "CoreMinimal.h"

class UGameplayAbility;
class UAbilityTask_ApplyRootMotionConstantForce;
class AReelPartyCharacter;
class UReelCombatActionData;
class UAnimMontage;
struct FReelPartyActionStep;

/** Snapshot carried with the GAS activation prediction key. Negative values
 * encode the stationary backstep together with the facing at the press. */
struct FReelDodgeIntent
{
    static float Encode(float Yaw, bool bMoving)
    {
        const float Heading=FRotator::ClampAxis(Yaw);
        return bMoving ? Heading : -1.f-Heading;
    }
    static bool Decode(float Value, float& Yaw, bool& bMoving)
    {
        if (!FMath::IsFinite(Value) || Value < -361.f || Value >= 360.f || (Value<0.f && Value>-1.f)) return false;
        bMoving=Value>=0.f;
        Yaw=bMoving ? Value : -1.f-Value;
        return true;
    }
};

/** Per-ability motion state. Tasks remain GAS-owned; every phase/end path releases them. */
struct REEL_API FReelPartyActionMotion
{
    void BeginPhase(AReelPartyCharacter* Pawn, const UReelCombatActionData* Action, const FReelPartyActionStep& Step);
    void StartTravel(UGameplayAbility* Ability, AReelPartyCharacter* Pawn,
        const UReelCombatActionData* Action, const FReelPartyActionStep& Step, UAnimMontage* ActiveMontage);
    void StopTravel();
    void StartParryRecoil(UGameplayAbility* Ability, AReelPartyCharacter* Pawn, const UReelCombatActionData* Action);
    void StopVerticalTravel(AReelPartyCharacter* Pawn);
    void Finish(AReelPartyCharacter* Pawn);
    void SetDodgeIntent(float Yaw,bool bMoving) { DodgeYaw=Yaw; bMovingDodge=bMoving; }
    bool ShouldSprintAfterDodge() const { return bSprintAfterDodge; }
private:
    TWeakObjectPtr<UAbilityTask_ApplyRootMotionConstantForce> TravelTask;
    float DodgeYaw = 0.f;
    bool bMovingDodge = false;
    bool bSprintAfterDodge = false;
    bool bUsesVerticalTravel = false;
};
