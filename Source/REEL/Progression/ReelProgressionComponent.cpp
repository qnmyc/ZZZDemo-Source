#include "Progression/ReelProgressionComponent.h"
#include "Progression/ReelProgressionEffects.h"
#include "Player/ReelPlayerState.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelGameplayAbility.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Net/UnrealNetwork.h"

UReelProgressionComponent::UReelProgressionComponent() { SetIsReplicatedByDefault(true); }
const UReelProgressionData* UReelProgressionComponent::GetData() const
{
    return Config ? Config.Get() : GetDefault<UReelProgressionData>();
}
void UReelProgressionComponent::Initialize(UReelProgressionData* InData)
{
    Config = InData;
    if (GetOwner()->HasAuthority())
    {
        RebuildAttributes();
        SyncAbilityRanks();
    }
}
bool UReelProgressionComponent::CanModify() const
{
    const auto* PS = Cast<AReelPlayerState>(GetOwner());
    return PS && PS->HasAuthority() && PS->GetReelASC()->GetAvatarActor() &&
        !PS->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Dead);
}
bool UReelProgressionComponent::AddXP(int32 Amount)
{
    if (!GetOwner()->HasAuthority() || Amount <= 0 || Amount > 1000000) return false;
    const auto* Rules = GetData();
    State.XP = int32(FMath::Min<int64>(1000000000, int64(State.XP) + Amount));
    const int32 NewLevel = Rules->FindLevel(State.XP);
    for (int32 Level = State.Level + 1; Level <= NewLevel; ++Level)
        if (Rules->Levels.IsValidIndex(Level - 1))
        {
            State.AttributePoints += Rules->Levels[Level - 1].AttributePoints;
            State.SkillPoints += Rules->Levels[Level - 1].SkillPoints;
        }
    const bool bLevelUp = NewLevel > State.Level;
    State.Level = NewLevel;
    if (bLevelUp)
    {
        RebuildAttributes();
        if (auto* PS = Cast<AReelPlayerState>(GetOwner()); PS && PS->GetAttributes()->GetCurrentHealth() > 0.f)
            PS->RestoreHealthForRespawn();
    }
    OnRep_State();
    return true;
}
bool UReelProgressionComponent::SpendAttribute(EReelAttributeUpgrade Attribute)
{
    if (!CanModify() || State.AttributePoints <= 0) return false;
    switch (Attribute)
    {
    case EReelAttributeUpgrade::Health: ++State.HealthPoints; break;
    case EReelAttributeUpgrade::Attack: ++State.AttackPoints; break;
    case EReelAttributeUpgrade::Defense: ++State.DefensePoints; break;
    default: return false;
    }
    --State.AttributePoints;
    RebuildAttributes();
    OnRep_State();
    return true;
}
int32 UReelProgressionComponent::GetSkillRank(FGameplayTag Tag) const
{
    if (const auto* Rank = State.SkillRanks.FindByPredicate([Tag](const auto& R) { return R.Tag == Tag; })) return Rank->Rank;
    const auto* Rule = GetData()->FindSkill(Tag);
    return Rule && !Rule->bStartsUnlocked ? 0 : 1;
}
bool UReelProgressionComponent::SpendSkill(FGameplayTag Tag)
{
    const auto* Rule = GetData()->FindSkill(Tag);
    const int32 Rank = GetSkillRank(Tag);
    if (!CanModify() || !Rule || State.SkillPoints <= 0 || State.Level < Rule->RequiredLevel || Rank >= Rule->MaxRank) return false;
    auto* ASC = CastChecked<AReelPlayerState>(GetOwner())->GetReelASC();
    for (const auto& Spec : ASC->GetActivatableAbilities())
        if (Spec.Ability && Spec.Ability->GetAssetTags().HasTagExact(Tag) && Spec.IsActive()) return false;
    auto* SavedRank = State.SkillRanks.FindByPredicate([Tag](const auto& R) { return R.Tag == Tag; });
    if (!SavedRank)
    {
        SavedRank = &State.SkillRanks.AddDefaulted_GetRef();
        SavedRank->Tag = Tag;
    }
    SavedRank->Rank = Rank + 1;
    --State.SkillPoints;
    SyncAbilityRanks();
    OnRep_State();
    return true;
}
void UReelProgressionComponent::SyncAbilityRanks()
{
    if (!GetOwner()->HasAuthority()) return;
    auto* ASC = CastChecked<AReelPlayerState>(GetOwner())->GetReelASC();
    for (const auto& Rule : GetData()->Skills)
    {
        const int32 Rank = GetSkillRank(Rule.Tag);
        bool bFound = false;
        for (auto& Spec : ASC->GetActivatableAbilities())
            if (Spec.Ability && Spec.Ability->GetAssetTags().HasTagExact(Rule.Tag))
            {
                bFound = true;
                Spec.Level = FMath::Max(1,Rank);
                ASC->MarkAbilitySpecDirty(Spec);
            }
        if (!bFound && !Rule.bStartsUnlocked && Rank > 0 && Rule.Ability)
        {
            FGameplayAbilitySpec Spec(Rule.Ability,Rank,INDEX_NONE,GetOwner());
            Spec.GetDynamicSpecSourceTags().AddTag(Rule.InputTag);
            LearnedAbilityHandles.Add(Rule.Tag, ASC->GiveAbility(Spec));
        }
    }
    ASC->OnAbilityListChanged.Broadcast();
}
void UReelProgressionComponent::RebuildAttributes()
{
    if (!GetOwner()->HasAuthority()) return;
    auto* PS = CastChecked<AReelPlayerState>(GetOwner());
    auto* ASC = PS->GetReelASC();
    const float Health = PS->GetAttributes()->GetCurrentHealth();
    const float Rage = PS->GetAttributes()->GetCurrentRage();
    if (GrowthEffect.IsValid()) ASC->RemoveActiveGameplayEffect(GrowthEffect);
    const auto* Rules = GetData();
    auto Spec = ASC->MakeOutgoingSpec(UReelGrowthEffect::StaticClass(),State.Level,ASC->MakeEffectContext());
    Spec.Data->SetSetByCallerMagnitude(ReelTags::Data_Progress_Health,State.HealthPoints*Rules->HealthPerPoint+(State.Level-1)*Rules->HealthPerLevel);
    Spec.Data->SetSetByCallerMagnitude(ReelTags::Data_Progress_Attack,State.AttackPoints*Rules->AttackPerPoint+(State.Level-1)*Rules->AttackPerLevel);
    Spec.Data->SetSetByCallerMagnitude(ReelTags::Data_Progress_Defense,State.DefensePoints*Rules->DefensePerPoint);
    GrowthEffect = ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
    auto Vitals = ASC->MakeOutgoingSpec(UReelRestoreVitalsEffect::StaticClass(),1.f,ASC->MakeEffectContext());
    Vitals.Data->SetSetByCallerMagnitude(ReelTags::Data_Health_Restore,FMath::Min(Health,PS->GetAttributes()->GetMaxHealth()));
    Vitals.Data->SetSetByCallerMagnitude(ReelTags::Data_Rage_Restore,Rage);
    ASC->ApplyGameplayEffectSpecToSelf(*Vitals.Data.Get());
}
void UReelProgressionComponent::AddMasteryHit(FName WeaponId)
{
    if (!GetOwner()->HasAuthority() || WeaponId.IsNone()) return;
    auto* Mastery = State.Masteries.FindByPredicate([WeaponId](const auto& M) { return M.WeaponId == WeaponId; });
    if (!Mastery)
    {
        Mastery = &State.Masteries.AddDefaulted_GetRef();
        Mastery->WeaponId = WeaponId;
    }
    Mastery->Hits = FMath::Min(Mastery->Hits+1,1000);
    OnRep_State();
}
float UReelProgressionComponent::GetMasteryScale(FName WeaponId) const
{
    const auto* Mastery = State.Masteries.FindByPredicate([WeaponId](const auto& M) { return M.WeaponId == WeaponId; });
    return 1.f + (Mastery ? FMath::Min(5, Mastery->Hits / 100) * .02f : 0.f);
}
bool UReelProgressionComponent::ValidateState(const FReelProgressState& Saved) const
{
    const auto* Rules = GetData();
    if (Saved.XP < 0 || Saved.XP > 1000000000 || Saved.Level != Rules->FindLevel(Saved.XP) ||
        Saved.AttributePoints < 0 || Saved.SkillPoints < 0 || Saved.HealthPoints < 0 || Saved.AttackPoints < 0 || Saved.DefensePoints < 0) return false;
    int64 AttributeBudget = 0, SkillBudget = 0;
    for (int32 Index = 1; Index < Saved.Level; ++Index)
    {
        AttributeBudget += Rules->Levels[Index].AttributePoints;
        SkillBudget += Rules->Levels[Index].SkillPoints;
    }
    if (int64(Saved.AttributePoints)+Saved.HealthPoints+Saved.AttackPoints+Saved.DefensePoints != AttributeBudget) return false;
    int64 Spent = Saved.SkillPoints;
    TSet<FGameplayTag> Seen;
    for (const auto& Rank : Saved.SkillRanks)
    {
        const auto* Rule = Rules->FindSkill(Rank.Tag);
        if (!Rule || Seen.Contains(Rank.Tag) || Rank.Rank < 1 || Rank.Rank > Rule->MaxRank || Saved.Level < Rule->RequiredLevel) return false;
        Seen.Add(Rank.Tag);
        Spent += Rank.Rank - (Rule->bStartsUnlocked ? 1 : 0);
    }
    if (Spent != SkillBudget) return false;
    TSet<FName> Weapons;
    for (const auto& Mastery : Saved.Masteries)
    {
        if (Mastery.WeaponId.IsNone() || Weapons.Contains(Mastery.WeaponId) || Mastery.Hits < 0 || Mastery.Hits > 1000) return false;
        Weapons.Add(Mastery.WeaponId);
    }
    return true;
}
bool UReelProgressionComponent::Restore(const FReelProgressState& Saved)
{
    if (!GetOwner()->HasAuthority() || !ValidateState(Saved)) return false;
    State = Saved;
    // Optional learned abilities belong to progression, not equipment.
    auto* ASC = CastChecked<AReelPlayerState>(GetOwner())->GetReelASC();
    TArray<FGameplayAbilitySpecHandle> Remove;
    for (const auto& Rule : GetData()->Skills)
        if (!Rule.bStartsUnlocked && GetSkillRank(Rule.Tag) == 0)
            for (const auto& Spec : ASC->GetActivatableAbilities())
                if (Spec.SourceObject.Get() == GetOwner() && Spec.Ability && Spec.Ability->GetAssetTags().HasTagExact(Rule.Tag))
                    Remove.Add(Spec.Handle);
    for (auto Handle : Remove)
    {
        ASC->ClearAbility(Handle);
        for (auto It = LearnedAbilityHandles.CreateIterator(); It; ++It)
            if (It.Value() == Handle) It.RemoveCurrent();
    }
    RebuildAttributes();
    SyncAbilityRanks();
    OnRep_State();
    return true;
}
void UReelProgressionComponent::OnRep_State()
{
    OnProgressChanged.Broadcast();
    if (GetOwner()->HasAuthority()) GetOwner()->ForceNetUpdate();
}
void UReelProgressionComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ThisClass,State);
    DOREPLIFETIME(ThisClass,Config);
}
