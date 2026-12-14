#pragma once
#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "ReelAttributeSet.generated.h"

#define REEL_ATTRIBUTE_ACCESSORS(Name) \
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UReelAttributeSet, Name) \
    GAMEPLAYATTRIBUTE_VALUE_GETTER(Name) \
    GAMEPLAYATTRIBUTE_VALUE_SETTER(Name) \
    GAMEPLAYATTRIBUTE_VALUE_INITTER(Name)

// 属性层只负责数值；UI 订阅 ASC 委托，战斗层订阅 Gameplay Event。
UCLASS()
class REEL_API UReelAttributeSet : public UAttributeSet
{
    GENERATED_BODY()
public:
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
    virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_CurrentHealth, Category="Attributes")
    FGameplayAttributeData CurrentHealth;
    REEL_ATTRIBUTE_ACCESSORS(CurrentHealth)
    UFUNCTION() void OnRep_CurrentHealth(const FGameplayAttributeData& OldValue);
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_MaxHealth, Category="Attributes")
    FGameplayAttributeData MaxHealth;
    REEL_ATTRIBUTE_ACCESSORS(MaxHealth)
    UFUNCTION() void OnRep_MaxHealth(const FGameplayAttributeData& OldValue);
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_CurrentRage, Category="Attributes")
    FGameplayAttributeData CurrentRage;
    REEL_ATTRIBUTE_ACCESSORS(CurrentRage)
    UFUNCTION() void OnRep_CurrentRage(const FGameplayAttributeData& OldValue);
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_MaxRage, Category="Attributes")
    FGameplayAttributeData MaxRage;
    REEL_ATTRIBUTE_ACCESSORS(MaxRage)
    UFUNCTION() void OnRep_MaxRage(const FGameplayAttributeData& OldValue);
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_AttackPower, Category="Attributes")
    FGameplayAttributeData AttackPower;
    REEL_ATTRIBUTE_ACCESSORS(AttackPower)
    UFUNCTION() void OnRep_AttackPower(const FGameplayAttributeData& OldValue);
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_DefensePower, Category="Attributes")
    FGameplayAttributeData DefensePower;
    REEL_ATTRIBUTE_ACCESSORS(DefensePower)
    UFUNCTION() void OnRep_DefensePower(const FGameplayAttributeData& OldValue);
    UPROPERTY(BlueprintReadOnly, Category="Attributes|Meta")
    FGameplayAttributeData DamageTaken;
    REEL_ATTRIBUTE_ACCESSORS(DamageTaken)
    UPROPERTY(BlueprintReadOnly, Category="Attributes|Meta")
    FGameplayAttributeData RageGain;
    REEL_ATTRIBUTE_ACCESSORS(RageGain)
    UPROPERTY(BlueprintReadOnly, Category="Attributes|Meta")
    FGameplayAttributeData HealingReceived;
    REEL_ATTRIBUTE_ACCESSORS(HealingReceived)
};
