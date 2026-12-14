#pragma once

#include "Blueprint/UserWidget.h"
#include "Blueprint/UserWidgetPool.h"
#include "Components/ActorComponent.h"
#include "ReelDamageNumber.generated.h"

class UTextBlock;
class UAbilitySystemComponent;

/** Optional UMG subclass can supply a TextBlock named DamageText and override the style. */
UCLASS(Blueprintable)
class REEL_API UReelDamageNumberWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    void ActivateNumber(float Damage, bool bIncoming);
    void ResetNumber();
    UPROPERTY(EditDefaultsOnly, Category="Damage") FLinearColor OutgoingColor = FLinearColor(1.f, .85f, .25f);
    UPROPERTY(EditDefaultsOnly, Category="Damage") FLinearColor IncomingColor = FLinearColor(1.f, .2f, .15f);
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
private:
    UPROPERTY(Transient) TObjectPtr<UTextBlock> DamageText;
};

/** Local presentation only. The controller owns the bounded pool across Pawn switches. */
UCLASS(ClassGroup=(UI), meta=(BlueprintSpawnableComponent))
class REEL_API UReelDamageNumberComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UReelDamageNumberComponent();
    void ShowNumber(float Damage, const FVector& Location, bool bIncoming);
    void ClearNumbers();
    static void NotifyDamage(UAbilitySystemComponent* Source, UAbilitySystemComponent* Target, float Damage);
    UPROPERTY(EditDefaultsOnly, Category="Damage") TSubclassOf<UReelDamageNumberWidget> WidgetClass;
    UPROPERTY(EditDefaultsOnly, Category="Damage", meta=(ClampMin="1", ClampMax="256")) int32 MaxNumbers = 64;
    UPROPERTY(EditDefaultsOnly, Category="Damage", meta=(ClampMin="0.1")) float Lifetime = .85f;
    UPROPERTY(EditDefaultsOnly, Category="Damage") float RisePixels = 36.f;
protected:
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    struct FActiveNumber
    {
        UReelDamageNumberWidget* Widget = nullptr; // Pool's reflected arrays retain the UObject.
        FVector Location = FVector::ZeroVector;
        FVector2D Offset = FVector2D::ZeroVector;
        float Age = 0.f;
    };
    void ReleaseNumber(int32 Index);
    UPROPERTY(Transient) FUserWidgetPool Pool;
    TArray<FActiveNumber> Active;
    uint32 Sequence = 0;
};
