#pragma once
#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "ReelFighterAttributeSet.generated.h"

#define REEL_FIGHTER_ACCESSORS(Property) \
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UReelFighterAttributeSet, Property) \
    GAMEPLAYATTRIBUTE_VALUE_GETTER(Property) \
    GAMEPLAYATTRIBUTE_VALUE_SETTER(Property) \
    GAMEPLAYATTRIBUTE_VALUE_INITTER(Property)

/** Member resources persist on the member state even with no Avatar. */
UCLASS()
class REEL_API UReelFighterAttributeSet : public UAttributeSet
{
    GENERATED_BODY()
public:
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_Energy) FGameplayAttributeData Energy = 0.f;
    REEL_FIGHTER_ACCESSORS(Energy)
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_MaxEnergy) FGameplayAttributeData MaxEnergy = 100.f;
    REEL_FIGHTER_ACCESSORS(MaxEnergy)
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_Decibels) FGameplayAttributeData Decibels = 0.f;
    REEL_FIGHTER_ACCESSORS(Decibels)
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_MaxDecibels) FGameplayAttributeData MaxDecibels = 3000.f;
    REEL_FIGHTER_ACCESSORS(MaxDecibels)
    virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
    virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
private:
    UFUNCTION() void OnRep_Energy(const FGameplayAttributeData& Old);
    UFUNCTION() void OnRep_MaxEnergy(const FGameplayAttributeData& Old);
    UFUNCTION() void OnRep_Decibels(const FGameplayAttributeData& Old);
    UFUNCTION() void OnRep_MaxDecibels(const FGameplayAttributeData& Old);
};
#undef REEL_FIGHTER_ACCESSORS
