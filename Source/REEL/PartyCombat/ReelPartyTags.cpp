#include "PartyCombat/ReelPartyTags.h"

namespace ReelPartyTags
{
    UE_DEFINE_GAMEPLAY_TAG(Input_Attack, "Input.Party.Attack");
    UE_DEFINE_GAMEPLAY_TAG(Input_Dodge, "Input.Party.Dodge");
    UE_DEFINE_GAMEPLAY_TAG(Input_Special, "Input.Party.Special");
    UE_DEFINE_GAMEPLAY_TAG(Input_Ultimate, "Input.Party.Ultimate");
    UE_DEFINE_GAMEPLAY_TAG(Input_Next, "Input.Party.Next");
    UE_DEFINE_GAMEPLAY_TAG(Input_Previous, "Input.Party.Previous");
    UE_DEFINE_GAMEPLAY_TAG(Input_CancelChain, "Input.Party.CancelChain");
    UE_DEFINE_GAMEPLAY_TAG(State_Outgoing, "State.Party.Outgoing");
    UE_DEFINE_GAMEPLAY_TAG(State_PassiveTarget, "State.Party.PassiveTarget");
    UE_DEFINE_GAMEPLAY_TAG(State_Dazed, "State.Party.Dazed");
    UE_DEFINE_GAMEPLAY_TAG(State_PerfectDodge, "State.Party.PerfectDodge");
    UE_DEFINE_GAMEPLAY_TAG(State_AttackDirectionOnly, "State.Party.AttackDirectionOnly");
    UE_DEFINE_GAMEPLAY_TAG(State_EnemyHitReaction, "State.Enemy.HitReaction");
    UE_DEFINE_GAMEPLAY_TAG(State_EnemyParryWindow, "State.Enemy.ParryWindow");
    UE_DEFINE_GAMEPLAY_TAG(Event_HandoffEntry, "Event.Party.Handoff.Entry");
    UE_DEFINE_GAMEPLAY_TAG(Event_HandoffExit, "Event.Party.Handoff.Exit");
    // Generic Event.Combat.Parried is received by the successful defender and
    // stuns its Instigator. This notification has the opposite recipient.
    UE_DEFINE_GAMEPLAY_TAG(Event_AttackParried, "Event.Party.AttackParried");
    UE_DEFINE_GAMEPLAY_TAG(Data_Energy, "Data.Party.Energy");
    UE_DEFINE_GAMEPLAY_TAG(Data_Decibels, "Data.Party.Decibels");
    UE_DEFINE_GAMEPLAY_TAG(Data_Duration, "Data.Party.Duration");

    // Separate tags make generic action specs independently addressable/cooldownable.
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Action_Basic, "Ability.Party.Basic");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Cooldown_Basic, "Cooldown.Party.Basic");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Action_Dodge, "Ability.Party.Dodge");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Cooldown_Dodge, "Cooldown.Party.Dodge");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Action_DashAttack, "Ability.Party.DashAttack");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Cooldown_DashAttack, "Cooldown.Party.DashAttack");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Action_DodgeCounter, "Ability.Party.DodgeCounter");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Cooldown_DodgeCounter, "Cooldown.Party.DodgeCounter");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Action_Special, "Ability.Party.Special");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Cooldown_Special, "Cooldown.Party.Special");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Action_SpecialEX, "Ability.Party.SpecialEX");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Cooldown_SpecialEX, "Cooldown.Party.SpecialEX");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Action_Ultimate, "Ability.Party.Ultimate");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Cooldown_Ultimate, "Cooldown.Party.Ultimate");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Action_QuickAssist, "Ability.Party.QuickAssist");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Cooldown_QuickAssist, "Cooldown.Party.QuickAssist");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Action_DefensiveAssist, "Ability.Party.DefensiveAssist");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Cooldown_DefensiveAssist, "Cooldown.Party.DefensiveAssist");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Action_EvasiveAssist, "Ability.Party.EvasiveAssist");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Cooldown_EvasiveAssist, "Cooldown.Party.EvasiveAssist");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Action_AssistFollowUp, "Ability.Party.AssistFollowUp");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Cooldown_AssistFollowUp, "Cooldown.Party.AssistFollowUp");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Action_Chain, "Ability.Party.Chain");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Cooldown_Chain, "Cooldown.Party.Chain");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Action_Ranged, "Ability.Party.Ranged");
    UE_DEFINE_GAMEPLAY_TAG_STATIC(Cooldown_Ranged, "Cooldown.Party.Ranged");

    FGameplayTag ActionTag(uint8 Kind)
    {
        switch (Kind)
        {
        case 0: return Action_Basic;
        case 1: return Action_Dodge;
        case 2: return Action_DashAttack;
        case 3: return Action_DodgeCounter;
        case 4: return Action_Special;
        case 5: return Action_SpecialEX;
        case 6: return Action_Ultimate;
        case 7: return Action_QuickAssist;
        case 8: return Action_DefensiveAssist;
        case 9: return Action_EvasiveAssist;
        case 10: return Action_AssistFollowUp;
        case 11: return Action_Chain;
        case 12: return Action_Ranged;
        default: return FGameplayTag();
        }
    }

    FGameplayTag CooldownTag(uint8 Kind)
    {
        switch (Kind)
        {
        case 0: return Cooldown_Basic;
        case 1: return Cooldown_Dodge;
        case 2: return Cooldown_DashAttack;
        case 3: return Cooldown_DodgeCounter;
        case 4: return Cooldown_Special;
        case 5: return Cooldown_SpecialEX;
        case 6: return Cooldown_Ultimate;
        case 7: return Cooldown_QuickAssist;
        case 8: return Cooldown_DefensiveAssist;
        case 9: return Cooldown_EvasiveAssist;
        case 10: return Cooldown_AssistFollowUp;
        case 11: return Cooldown_Chain;
        case 12: return Cooldown_Ranged;
        default: return FGameplayTag();
        }
    }
}
