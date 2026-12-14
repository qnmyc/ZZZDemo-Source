#pragma once

#include "UObject/Object.h"
#include "GameplayTagContainer.h"
#include "TimerManager.h"
#include "ReelOverlayController.generated.h"

class AReelPlayerState;
class APlayerController;
class APawn;
class AReelEncounterDirector;
class UAbilitySystemComponent;
class UReelEquipmentComponent;
class UReelInventoryItem;
class UReelCombatComponent;
class UReelAbilityInfo;
struct FOnAttributeChangeData;
class UReelProgressionComponent;
USTRUCT(BlueprintType)
struct FReelSkillView
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) FGameplayTag Tag;
    UPROPERTY(BlueprintReadOnly) FString Name;
    UPROPERTY(BlueprintReadOnly) int32 Rank = 0;
    UPROPERTY(BlueprintReadOnly) int32 MaxRank = 5;
    UPROPERTY(BlueprintReadOnly) int32 RequiredLevel = 1;
};

USTRUCT(BlueprintType)
struct FReelOverlayData
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) FString Character;
    UPROPERTY(BlueprintReadOnly) FString Weapon = TEXT("Unarmed");
    UPROPERTY(BlueprintReadOnly) FString State;
    UPROPERTY(BlueprintReadOnly) FString Feedback;
    UPROPERTY(BlueprintReadOnly) FString Abilities;
    UPROPERTY(BlueprintReadOnly) float Health = 0.f;
    UPROPERTY(BlueprintReadOnly) float MaxHealth = 1.f;
    UPROPERTY(BlueprintReadOnly) float Rage = 0.f;
    UPROPERTY(BlueprintReadOnly) float MaxRage = 100.f;
    UPROPERTY(BlueprintReadOnly) float Attack = 0.f;
    UPROPERTY(BlueprintReadOnly) float Defense = 0.f;
    UPROPERTY(BlueprintReadOnly) bool bRanged = false;
    UPROPERTY(BlueprintReadOnly) int32 Magazine = 0;
    UPROPERTY(BlueprintReadOnly) int32 Reserve = 0;
    UPROPERTY(BlueprintReadOnly) float DodgeCooldown = 0.f;
    UPROPERTY(BlueprintReadOnly) float WeaponCooldown = 0.f;
    UPROPERTY(BlueprintReadOnly) float RageCooldown = 0.f;
    UPROPERTY(BlueprintReadOnly) int32 Wave = 0;
    UPROPERTY(BlueprintReadOnly) int32 Enemies = 0;
    UPROPERTY(BlueprintReadOnly) int32 Level = 1;
    UPROPERTY(BlueprintReadOnly) int32 XP = 0;
    UPROPERTY(BlueprintReadOnly) int32 NextXP = 100;
    UPROPERTY(BlueprintReadOnly) int32 PreviousXP = 0;
    UPROPERTY(BlueprintReadOnly) int32 AttributePoints = 0;
    UPROPERTY(BlueprintReadOnly) int32 SkillPoints = 0;
    UPROPERTY(BlueprintReadOnly) FString Mastery;
    UPROPERTY(BlueprintReadOnly) FString Notice;
    UPROPERTY(BlueprintReadOnly) FString SaveSlots;
    UPROPERTY(BlueprintReadOnly) bool bHost = false;
    UPROPERTY(BlueprintReadOnly) TArray<FReelSkillView> Skills;
};
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FReelOverlayChanged, const FReelOverlayData&, Data);

/** Aura's HUD -> controller -> widget boundary. Widgets receive snapshots, never query GAS. */
UCLASS(BlueprintType)
class REEL_API UReelOverlayController : public UObject
{
    GENERATED_BODY()
public:
    bool Initialize(APlayerController* Player);
    void Shutdown();
    UFUNCTION(BlueprintCallable) void BroadcastInitialValues();
    UPROPERTY(BlueprintAssignable) FReelOverlayChanged OnDataChanged;
    UPROPERTY(BlueprintReadOnly) FReelOverlayData Data;
    UPROPERTY() TObjectPtr<UReelAbilityInfo> AbilityInfo;
    virtual void BeginDestroy() override;
private:
    UFUNCTION() void PawnChanged(APawn* OldPawn, APawn* NewPawn);
    void AttributeChanged(const FOnAttributeChangeData& Change);
    void TagChanged(FGameplayTag Tag, int32 Count);
    void RefreshIdentity();
    void RefreshEquipment();
    void RefreshAmmo();
    void RefreshEncounter();
    void RefreshCooldowns();
    void RefreshFeedback();
    void ClearFeedback();
    void RefreshAbilities();
    void RefreshProgress();
    void RefreshNotice();
    void ClearNotice();
    void ActorSpawned(AActor* Actor);
    void BindEncounter(AReelEncounterDirector* Director);
    TWeakObjectPtr<APlayerController> PlayerController;
    TWeakObjectPtr<AReelPlayerState> PlayerState;
    TWeakObjectPtr<UAbilitySystemComponent> ASC;
    TWeakObjectPtr<UReelEquipmentComponent> Equipment;
    TWeakObjectPtr<UReelInventoryItem> Item;
    TWeakObjectPtr<UReelCombatComponent> Combat;
    TWeakObjectPtr<AReelEncounterDirector> Encounter;
    TArray<FDelegateHandle> AttributeHandles;
    FDelegateHandle TagHandle, EquipmentHandle, AmmoHandle, IdentityHandle, EncounterHandle, SpawnHandle;
    FTimerHandle CooldownTimer;
    FTimerHandle FeedbackTimer;
    FDelegateHandle FeedbackHandle;
    FDelegateHandle AbilitiesHandle;
    FDelegateHandle ProgressHandle, NoticeHandle;
    FTimerHandle NoticeTimer;
};
