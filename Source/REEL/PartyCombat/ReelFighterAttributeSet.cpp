#include "PartyCombat/ReelFighterAttributeSet.h"
#include "GameplayEffectExtension.h"
#include "Net/UnrealNetwork.h"

void UReelFighterAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
    Super::PreAttributeChange(Attribute, NewValue);
    if (Attribute == GetMaxEnergyAttribute() || Attribute == GetMaxDecibelsAttribute()) NewValue = FMath::Max(0.f, NewValue);
    if (Attribute == GetEnergyAttribute()) NewValue = FMath::Clamp(NewValue, 0.f, GetMaxEnergy());
    if (Attribute == GetDecibelsAttribute()) NewValue = FMath::Clamp(NewValue, 0.f, GetMaxDecibels());
}
void UReelFighterAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
    Super::PostGameplayEffectExecute(Data);
    SetEnergy(FMath::Clamp(GetEnergy(), 0.f, GetMaxEnergy()));
    SetDecibels(FMath::Clamp(GetDecibels(), 0.f, GetMaxDecibels()));
}
void UReelFighterAttributeSet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION_NOTIFY(ThisClass, Energy, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(ThisClass, MaxEnergy, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(ThisClass, Decibels, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(ThisClass, MaxDecibels, COND_None, REPNOTIFY_Always);
}
void UReelFighterAttributeSet::OnRep_Energy(const FGameplayAttributeData& Old) { GAMEPLAYATTRIBUTE_REPNOTIFY(ThisClass, Energy, Old); }
void UReelFighterAttributeSet::OnRep_MaxEnergy(const FGameplayAttributeData& Old) { GAMEPLAYATTRIBUTE_REPNOTIFY(ThisClass, MaxEnergy, Old); }
void UReelFighterAttributeSet::OnRep_Decibels(const FGameplayAttributeData& Old) { GAMEPLAYATTRIBUTE_REPNOTIFY(ThisClass, Decibels, Old); }
void UReelFighterAttributeSet::OnRep_MaxDecibels(const FGameplayAttributeData& Old) { GAMEPLAYATTRIBUTE_REPNOTIFY(ThisClass, MaxDecibels, Old); }
