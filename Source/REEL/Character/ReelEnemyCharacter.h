#pragma once
#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "GameplayEffectTypes.h"
#include "ReelEnemyCharacter.generated.h"
class UReelAbilitySystemComponent;
class UReelAttributeSet;
class UReelPawnData;
class UReelCombatComponent;
class UReelVitalsViewModel;
class UReelEnemyAIData;

// 敌人的 ASC 随敌人实例销毁，与玩家 PlayerState 生命周期分开。
UCLASS()
class REEL_API AReelEnemyCharacter : public ACharacter, public IAbilitySystemInterface
{
    GENERATED_BODY()
public:
    AReelEnemyCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
    virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
    UReelVitalsViewModel* GetVitals() const { return Vitals; }
    bool AllowsTrainingCommands() const { return bTrainingTarget && !bPassiveTraining; }
    bool IsPassiveTraining() const { return bPassiveTraining; }
    bool GrantsCombatRewards() const { return !bTrainingTarget && !bPassiveTraining; }
    UReelEnemyAIData* GetAIData() const;
    void SetEncounterLevel(int32 InLevel);
    int32 GetEnemyLevel() const { return EnemyLevel; }
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
protected:
    UPROPERTY(Replicated) int32 EnemyLevel = 1;
    FActiveGameplayEffectHandle EncounterGrowth;
    UPROPERTY(EditDefaultsOnly, Category="Training") bool bTrainingTarget = false;
    UPROPERTY(EditDefaultsOnly, Category="Training") bool bPassiveTraining = false;
    virtual void BeginPlay() override;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UReelCombatComponent> Combat;
    UPROPERTY(Transient) TObjectPtr<UReelVitalsViewModel> Vitals;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UReelAbilitySystemComponent> AbilitySystem;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UReelAttributeSet> Attributes;
    UPROPERTY(EditDefaultsOnly, Category="REEL") TObjectPtr<UReelPawnData> PawnData;
};
