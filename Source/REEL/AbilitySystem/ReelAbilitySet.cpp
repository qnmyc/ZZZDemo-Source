#include "AbilitySystem/ReelAbilitySet.h"

#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelGameplayAbility.h"
#include "AttributeSet.h"
#include "GameplayEffect.h"
#include "Player/ReelPlayerState.h"
#include "Progression/ReelProgressionComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogReelAbilitySet, Log, All);

void FReelAbilitySetGrantedHandles::TakeFromAbilitySystem(UReelAbilitySystemComponent* ASC)
{
    check(ASC);
    if (!ASC->IsOwnerActorAuthoritative())
    {
        return;
    }

    // Cancel before revocation so running montage/tasks close their combat windows.
    for (const FGameplayAbilitySpecHandle Handle : AbilityHandles)
    {
        ASC->CancelAbilityHandle(Handle);
        ASC->ClearAbility(Handle);
    }
    for (const FActiveGameplayEffectHandle Handle : EffectHandles)
    {
        ASC->RemoveActiveGameplayEffect(Handle);
    }
    for (UAttributeSet* Set : AttributeSets)
    {
        ASC->RemoveSpawnedAttribute(Set);
    }
    AbilityHandles.Reset();
    EffectHandles.Reset();
    AttributeSets.Reset();
}

void UReelAbilitySet::GiveToAbilitySystem(UReelAbilitySystemComponent* ASC,
    FReelAbilitySetGrantedHandles* OutHandles, UObject* SourceObject) const
{
    check(ASC);
    if (!ASC->IsOwnerActorAuthoritative())
    {
        return;
    }

    for (const TSubclassOf<UAttributeSet> SetClass : Attributes)
    {
        if (!SetClass)
        {
            UE_LOG(LogReelAbilitySet, Error, TEXT("Invalid attribute class in %s"), *GetNameSafe(this));
            continue;
        }
        UAttributeSet* Set = NewObject<UAttributeSet>(ASC->GetOwner(), SetClass);
        ASC->AddAttributeSetSubobject(Set);
        if (OutHandles) OutHandles->AttributeSets.Add(Set);
    }

    for (const FReelAbilityEntry& Entry : Abilities)
    {
        if (!Entry.Ability)
        {
            UE_LOG(LogReelAbilitySet, Error, TEXT("Invalid ability class in %s"), *GetNameSafe(this));
            continue;
        }
        FGameplayAbilitySpec Spec(Entry.Ability, FMath::Max(1, Entry.Level), INDEX_NONE, SourceObject);
        if (const auto* PS = Cast<AReelPlayerState>(ASC->GetOwnerActor()))
            for (FGameplayTag Tag : Entry.Ability->GetDefaultObject<UReelGameplayAbility>()->GetAssetTags())
                Spec.Level = FMath::Max(Spec.Level,PS->GetProgression()->GetSkillRank(Tag));
        if (Entry.InputTag.IsValid()) Spec.GetDynamicSpecSourceTags().AddTag(Entry.InputTag);
        const FGameplayAbilitySpecHandle Handle = ASC->GiveAbility(Spec);
        if (OutHandles && Handle.IsValid()) OutHandles->AbilityHandles.Add(Handle);
    }

    for (const FReelAbilitySetEffect& Entry : Effects)
    {
        if (!Entry.Effect)
        {
            UE_LOG(LogReelAbilitySet, Error, TEXT("Invalid effect class in %s"), *GetNameSafe(this));
            continue;
        }
        FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
        Context.AddSourceObject(SourceObject);
        const FActiveGameplayEffectHandle Handle = ASC->ApplyGameplayEffectToSelf(
            Entry.Effect->GetDefaultObject<UGameplayEffect>(), Entry.Level, Context);
        if (OutHandles && Handle.IsValid()) OutHandles->EffectHandles.Add(Handle);
    }
}
