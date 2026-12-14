// Copyright Epic Games, Inc. All Rights Reserved.
// Adapted from LyraAbilityTagRelationshipMapping.
#pragma once
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "ReelAbilityTagRelationshipMapping.generated.h"

USTRUCT(BlueprintType)
struct FReelAbilityTagRelationship
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FGameplayTag AbilityTag;
    UPROPERTY(EditAnywhere) FGameplayTagContainer AbilityTagsToBlock;
    UPROPERTY(EditAnywhere) FGameplayTagContainer AbilityTagsToCancel;
    UPROPERTY(EditAnywhere) FGameplayTagContainer ActivationRequiredTags;
    UPROPERTY(EditAnywhere) FGameplayTagContainer ActivationBlockedTags;
};
UCLASS(BlueprintType)
class REEL_API UReelAbilityTagRelationshipMapping : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, meta=(TitleProperty="AbilityTag")) TArray<FReelAbilityTagRelationship> Relationships;
    void GetBlockAndCancel(const FGameplayTagContainer& Tags, FGameplayTagContainer& Block, FGameplayTagContainer& Cancel) const;
    void GetRequirements(const FGameplayTagContainer& Tags, FGameplayTagContainer& Required, FGameplayTagContainer& Blocked) const;
};
