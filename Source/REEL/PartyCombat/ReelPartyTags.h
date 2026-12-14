#pragma once
#include "NativeGameplayTags.h"

namespace ReelPartyTags
{
    REEL_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Input_Attack);
    REEL_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Input_Dodge);
    REEL_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Input_Special);
    REEL_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Input_Ultimate);
    REEL_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Input_Next);
    REEL_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Input_Previous);
    REEL_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Input_CancelChain);
    REEL_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Outgoing);
    REEL_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_PassiveTarget);
    REEL_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Dazed);
    REEL_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_PerfectDodge);
    REEL_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_AttackDirectionOnly);
    REEL_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_EnemyHitReaction);
    REEL_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_EnemyParryWindow);
    REEL_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_HandoffEntry);
    REEL_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_HandoffExit);
    /** Sent to the attacker after a party defensive assist reaches it. */
    REEL_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_AttackParried);
    REEL_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Energy);
    REEL_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Decibels);
    REEL_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Duration);
    REEL_API FGameplayTag ActionTag(uint8 Kind);
    REEL_API FGameplayTag CooldownTag(uint8 Kind);
}
