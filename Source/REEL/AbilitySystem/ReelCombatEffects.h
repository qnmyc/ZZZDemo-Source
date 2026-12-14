#pragma once
#include "GameplayEffect.h"
#include "ReelCombatEffects.generated.h"
UCLASS(Abstract) class REEL_API UReelConfiguredEffect : public UGameplayEffect
{
    GENERATED_BODY()
public:
    void ConfigureState(float Seconds, const FGameplayTagContainer& Tags);
};
UCLASS() class REEL_API UReelBlockEffect : public UReelConfiguredEffect { GENERATED_BODY() public: UReelBlockEffect(); };
UCLASS() class REEL_API UReelParryEffect : public UReelConfiguredEffect { GENERATED_BODY() public: UReelParryEffect(); };
UCLASS() class REEL_API UReelInvulnerableEffect : public UReelConfiguredEffect { GENERATED_BODY() public: UReelInvulnerableEffect(); };
UCLASS() class REEL_API UReelStunEffect : public UReelConfiguredEffect { GENERATED_BODY() public: UReelStunEffect(); };
UCLASS() class REEL_API UReelDodgeCooldown : public UReelConfiguredEffect { GENERATED_BODY() public: UReelDodgeCooldown(); };
UCLASS() class REEL_API UReelWeaponCooldown : public UReelConfiguredEffect { GENERATED_BODY() public: UReelWeaponCooldown(); };
UCLASS() class REEL_API UReelRageCooldown : public UReelConfiguredEffect { GENERATED_BODY() public: UReelRageCooldown(); };
UCLASS() class REEL_API UReelParryCooldown : public UReelConfiguredEffect { GENERATED_BODY() public: UReelParryCooldown(); };
UCLASS() class REEL_API UReelRageCost : public UReelConfiguredEffect { GENERATED_BODY() public: UReelRageCost(); };
UCLASS() class REEL_API UReelSpecialCost : public UReelConfiguredEffect { GENERATED_BODY() public: UReelSpecialCost(); };
UCLASS() class REEL_API UReelRageGain : public UReelConfiguredEffect { GENERATED_BODY() public: UReelRageGain(); };
UCLASS() class REEL_API UReelRageBuff : public UReelConfiguredEffect { GENERATED_BODY() public: UReelRageBuff(); };
