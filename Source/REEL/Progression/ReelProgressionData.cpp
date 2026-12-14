#include "Progression/ReelProgressionData.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "AbilitySystem/ReelAdvancedAbilities.h"
#include "Equipment/ReelGunAbilities.h"

UReelProgressionData::UReelProgressionData()
{
    const int32 Thresholds[] = {0,100,250,450,700,1000,1400,1850,2350,3000};
    for (int32 XP : Thresholds)
    {
        auto& Row = Levels.AddDefaulted_GetRef();
        Row.XP = XP;
    }
    auto Add = [this](FGameplayTag Tag, const TCHAR* Name, TSubclassOf<UReelGameplayAbility> Ability,
        FGameplayTag Input, int32 Level, bool bUnlocked)
    {
        auto& Rule = Skills.AddDefaulted_GetRef();
        Rule.Tag = Tag;
        Rule.Name = FText::FromString(Name);
        Rule.Ability = Ability;
        Rule.InputTag = Input;
        Rule.RequiredLevel = Level;
        Rule.bStartsUnlocked = bUnlocked;
    };
    Add(ReelTags::Ability_Attack_Light,TEXT("Light combo"),UReelLightAttackAbility::StaticClass(),ReelTags::Input_Attack_Light,1,true);
    Add(ReelTags::Ability_Attack_Heavy,TEXT("Heavy attack"),UReelHeavyAttackAbility::StaticClass(),ReelTags::Input_Attack_Heavy,1,true);
    Add(ReelTags::Ability_Weapon_Special,TEXT("Weapon skill"),UReelWeaponSpecialAbility::StaticClass(),ReelTags::Input_Weapon_Special,2,true);
    Add(ReelTags::Ability_Weapon_Fire,TEXT("Rifle damage"),UReelGunFireAbility::StaticClass(),ReelTags::Input_Weapon_Fire,2,true);
    Add(ReelTags::Ability_Attack_Cleave,TEXT("Cleave"),UReelCleaveAbility::StaticClass(),ReelTags::Input_Cleave,3,false);
}
int32 UReelProgressionData::FindLevel(int32 XP) const
{
    int32 Level = 1;
    for (int32 Index = 1; Index < Levels.Num(); ++Index)
        if (XP >= Levels[Index].XP) Level = Index + 1; else break;
    return Level;
}
const FReelSkillRule* UReelProgressionData::FindSkill(FGameplayTag Tag) const
{
    return Skills.FindByPredicate([Tag](const auto& Rule) { return Rule.Tag == Tag; });
}
