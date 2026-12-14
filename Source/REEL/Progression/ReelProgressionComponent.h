#pragma once
#include "Components/ActorComponent.h"
#include "GameplayEffectTypes.h"
#include "GameplayAbilitySpecHandle.h"
#include "Progression/ReelProgressionData.h"
#include "ReelProgressionComponent.generated.h"

UENUM(BlueprintType) enum class EReelAttributeUpgrade : uint8 { Health, Attack, Defense };
USTRUCT(BlueprintType)
struct FReelSkillRank
{
    GENERATED_BODY()
    UPROPERTY() FGameplayTag Tag;
    UPROPERTY() int32 Rank = 1;
};
USTRUCT(BlueprintType)
struct FReelMastery
{
    GENERATED_BODY()
    UPROPERTY() FName WeaponId;
    UPROPERTY() int32 Hits = 0;
};
USTRUCT(BlueprintType)
struct FReelProgressState
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) int32 XP = 0;
    UPROPERTY(BlueprintReadOnly) int32 Level = 1;
    UPROPERTY(BlueprintReadOnly) int32 AttributePoints = 0;
    UPROPERTY(BlueprintReadOnly) int32 SkillPoints = 0;
    UPROPERTY() int32 HealthPoints = 0;
    UPROPERTY() int32 AttackPoints = 0;
    UPROPERTY() int32 DefensePoints = 0;
    UPROPERTY() TArray<FReelSkillRank> SkillRanks;
    UPROPERTY() TArray<FReelMastery> Masteries;
};

UCLASS(ClassGroup=(REEL), meta=(BlueprintSpawnableComponent))
class REEL_API UReelProgressionComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UReelProgressionComponent();
    FSimpleMulticastDelegate OnProgressChanged;
    void Initialize(UReelProgressionData* InData);
    const UReelProgressionData* GetData() const;
    const FReelProgressState& GetState() const { return State; }
    bool AddXP(int32 Amount);
    bool SpendAttribute(EReelAttributeUpgrade Attribute);
    bool SpendSkill(FGameplayTag Tag);
    int32 GetSkillRank(FGameplayTag Tag) const;
    void SyncAbilityRanks();
    void AddMasteryHit(FName WeaponId);
    float GetMasteryScale(FName WeaponId) const;
    bool ValidateState(const FReelProgressState& Saved) const;
    bool Restore(const FReelProgressState& Saved);
    void RebuildAttributes();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
private:
    UFUNCTION() void OnRep_State();
    bool CanModify() const;
    UPROPERTY(ReplicatedUsing=OnRep_State) FReelProgressState State;
    UPROPERTY(ReplicatedUsing=OnRep_State) TObjectPtr<UReelProgressionData> Config;
    FActiveGameplayEffectHandle GrowthEffect;
    TMap<FGameplayTag, FGameplayAbilitySpecHandle> LearnedAbilityHandles;
};
