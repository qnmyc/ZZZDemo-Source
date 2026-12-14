#pragma once
#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "ReelVitalsViewModel.generated.h"
class UAbilitySystemComponent;
struct FOnAttributeChangeData;

// 属性通过委托推送。HUD/Widget 读取缓存，不向 Character 轮询属性。
UCLASS(BlueprintType)
class REEL_API UReelVitalsViewModel : public UObject
{
    GENERATED_BODY()
public:
    void Initialize(UAbilitySystemComponent* ASC);
    virtual void BeginDestroy() override;
    UPROPERTY(BlueprintReadOnly) float Health = 0.f;
    UPROPERTY(BlueprintReadOnly) float MaxHealth = 0.f;
    UPROPERTY(BlueprintReadOnly) float Rage = 0.f;
    UPROPERTY(BlueprintReadOnly) float MaxRage = 0.f;
    UPROPERTY(BlueprintReadOnly) float LastDamage = 0.f;
    double LastDamageTime = -100.0;
private:
    void Unbind();
    void HealthChanged(const FOnAttributeChangeData& Change);
    void MaxHealthChanged(const FOnAttributeChangeData& Change);
    void RageChanged(const FOnAttributeChangeData& Change);
    void MaxRageChanged(const FOnAttributeChangeData& Change);
    TWeakObjectPtr<UAbilitySystemComponent> BoundASC;
    FDelegateHandle HealthHandle, MaxHealthHandle, RageHandle, MaxRageHandle;
};
