// Copyright Epic Games, Inc. All Rights Reserved.
#include "AbilitySystem/ReelAbilityTagRelationshipMapping.h"

void UReelAbilityTagRelationshipMapping::GetBlockAndCancel(const FGameplayTagContainer& Tags, FGameplayTagContainer& Block, FGameplayTagContainer& Cancel) const
{
    for (const auto& Relationship : Relationships)
    {
        if (Tags.HasTag(Relationship.AbilityTag))
        {
            Block.AppendTags(Relationship.AbilityTagsToBlock);
            Cancel.AppendTags(Relationship.AbilityTagsToCancel);
        }
    }
}
void UReelAbilityTagRelationshipMapping::GetRequirements(const FGameplayTagContainer& Tags, FGameplayTagContainer& Required, FGameplayTagContainer& Blocked) const
{
    for (const auto& Relationship : Relationships)
    {
        if (Tags.HasTag(Relationship.AbilityTag))
        {
            Required.AppendTags(Relationship.ActivationRequiredTags);
            Blocked.AppendTags(Relationship.ActivationBlockedTags);
        }
    }
}
