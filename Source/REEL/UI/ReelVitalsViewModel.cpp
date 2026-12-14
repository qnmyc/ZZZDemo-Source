#include "UI/ReelVitalsViewModel.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"

void UReelVitalsViewModel::Initialize(UAbilitySystemComponent* ASC)
{
    if (BoundASC.Get() == ASC) return;
    Unbind();
    BoundASC = ASC;
    if (!ASC) return;
    Health = ASC->GetNumericAttribute(UReelAttributeSet::GetCurrentHealthAttribute());
    MaxHealth = ASC->GetNumericAttribute(UReelAttributeSet::GetMaxHealthAttribute());
    Rage = ASC->GetNumericAttribute(UReelAttributeSet::GetCurrentRageAttribute());
    MaxRage = ASC->GetNumericAttribute(UReelAttributeSet::GetMaxRageAttribute());
    HealthHandle = ASC->GetGameplayAttributeValueChangeDelegate(UReelAttributeSet::GetCurrentHealthAttribute()).AddUObject(this, &ThisClass::HealthChanged);
    MaxHealthHandle = ASC->GetGameplayAttributeValueChangeDelegate(UReelAttributeSet::GetMaxHealthAttribute()).AddUObject(this, &ThisClass::MaxHealthChanged);
    RageHandle = ASC->GetGameplayAttributeValueChangeDelegate(UReelAttributeSet::GetCurrentRageAttribute()).AddUObject(this, &ThisClass::RageChanged);
    MaxRageHandle = ASC->GetGameplayAttributeValueChangeDelegate(UReelAttributeSet::GetMaxRageAttribute()).AddUObject(this, &ThisClass::MaxRageChanged);
}
void UReelVitalsViewModel::Unbind()
{
    if (auto* ASC = BoundASC.Get())
    {
        ASC->GetGameplayAttributeValueChangeDelegate(UReelAttributeSet::GetCurrentHealthAttribute()).Remove(HealthHandle);
        ASC->GetGameplayAttributeValueChangeDelegate(UReelAttributeSet::GetMaxHealthAttribute()).Remove(MaxHealthHandle);
        ASC->GetGameplayAttributeValueChangeDelegate(UReelAttributeSet::GetCurrentRageAttribute()).Remove(RageHandle);
        ASC->GetGameplayAttributeValueChangeDelegate(UReelAttributeSet::GetMaxRageAttribute()).Remove(MaxRageHandle);
    }
    BoundASC.Reset();
}
void UReelVitalsViewModel::HealthChanged(const FOnAttributeChangeData& Change)
{
    Health = Change.NewValue;
    if (Change.NewValue < Change.OldValue)
    {
        LastDamage = Change.OldValue - Change.NewValue;
        LastDamageTime = FPlatformTime::Seconds();
    }
}
void UReelVitalsViewModel::MaxHealthChanged(const FOnAttributeChangeData& Change) { MaxHealth = Change.NewValue; }
void UReelVitalsViewModel::RageChanged(const FOnAttributeChangeData& Change) { Rage = Change.NewValue; }
void UReelVitalsViewModel::MaxRageChanged(const FOnAttributeChangeData& Change) { MaxRage = Change.NewValue; }
void UReelVitalsViewModel::BeginDestroy() { Unbind(); Super::BeginDestroy(); }
