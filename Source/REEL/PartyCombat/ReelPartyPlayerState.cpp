#include "PartyCombat/ReelPartyPlayerState.h"
#include "PartyCombat/ReelPartyComponent.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "Progression/ReelProgressionComponent.h"
#include "Data/ReelPawnData.h"

AReelPartyPlayerState::AReelPartyPlayerState(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer.DoNotCreateDefaultSubobject(TEXT("AbilitySystem")).DoNotCreateDefaultSubobject(TEXT("Attributes")))
{
    Party = CreateDefaultSubobject<UReelPartyComponent>(TEXT("Party"));
}
UAbilitySystemComponent* AReelPartyPlayerState::GetAbilitySystemComponent() const { return GetReelASC(); }
UReelAbilitySystemComponent* AReelPartyPlayerState::GetReelASC() const
{
    const auto* Member = Party ? Party->GetCurrentMember() : nullptr;
    return Member ? Member->GetASC() : nullptr;
}
const UReelAttributeSet* AReelPartyPlayerState::GetAttributes() const
{
    const auto* Member = Party ? Party->GetCurrentMember() : nullptr;
    return Member ? Member->GetAttributes() : nullptr;
}
void AReelPartyPlayerState::InitializeForPawn(APawn* Pawn, const UReelPawnData* Data)
{
    // Member initialization is owned by the party; possession must not reapply initial values.
    if (auto* Character = Cast<AReelPartyCharacter>(Pawn)) Character->RefreshMemberBinding();
}
void AReelPartyPlayerState::RestoreHealthForRespawn()
{
    // Legacy single-ASC respawn cannot reset an arbitrary active party member.
    // Party defeat/restore is handled by party setup, not Pawn rebinding.
}
