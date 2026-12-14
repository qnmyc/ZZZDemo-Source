#pragma once
#include "Blueprint/UserWidget.h"
#include "GameFramework/HUD.h"
#include "AttributeSet.h"
#include "PartyCombat/ReelPartyHUDViews.h"
#include "ReelPartyHUD.generated.h"
class AReelPartyPlayerState;
class AReelPartyMemberState;
class AReelTrainingEnemy;
class UAbilitySystemComponent;
class UMaterialInterface;
class UTexture2D;
class UReelPartyRoomPanel;
class UReelCityWidget;
class UReelGameplayInputWidget;
class UReelBattleCompleteWidget;
struct FOnAttributeChangeData;

/** Aura-style initial broadcast + attribute delegates, with explicit teardown per source. */
UCLASS(BlueprintType)
class REEL_API UReelPartyOverlayController : public UObject
{
    GENERATED_BODY()
public:
    FSimpleMulticastDelegate OnChanged;
    void Initialize(AReelPartyPlayerState* Player);
    void Shutdown();
    void UpdateTargetAndTime(APawn* Pawn);
    AReelPartyPlayerState* GetPlayer() const { return PlayerState.Get(); }
    AReelTrainingEnemy* GetTarget() const { return Target.Get(); }
    FReelPartyHUDViewData BuildSnapshot() const;
private:
    struct FSubscription
    {
        TWeakObjectPtr<UAbilitySystemComponent> ASC;
        FGameplayAttribute Attribute;
        FDelegateHandle Handle;
    };
    void RefreshBindings();
    void Subscribe(UAbilitySystemComponent* ASC, const TArray<FGameplayAttribute>& Attributes);
    void Unsubscribe();
    void AttributeChanged(const FOnAttributeChangeData& Data);
    TWeakObjectPtr<AReelPartyPlayerState> PlayerState;
    TWeakObjectPtr<AReelTrainingEnemy> Target;
    TArray<TWeakObjectPtr<AReelTrainingEnemy>> Enemies;
    TArray<TWeakObjectPtr<AReelPartyMemberState>> BoundMembers;
    TArray<FSubscription> Subscriptions;
    FDelegateHandle PartyHandle;
};

/** Layout lives in WBP_PartyHUD. Named designer widgets receive read-only data here. */
UCLASS(Blueprintable)
class REEL_API UReelPartyHUDWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    void SetController(UReelPartyOverlayController* InController);
    UPROPERTY(EditDefaultsOnly, Category="REEL|Style") TObjectPtr<UMaterialInterface> PrimaryHealthFill;
    UPROPERTY(EditDefaultsOnly, Category="REEL|Style") TObjectPtr<UMaterialInterface> ReserveHealthFill;
    UPROPERTY(EditDefaultsOnly, Category="REEL|Style") TObjectPtr<UTexture2D> PrimaryHealthBackground;
    UPROPERTY(EditDefaultsOnly, Category="REEL|Style") TObjectPtr<UTexture2D> ReserveHealthBackground;
    UPROPERTY(EditDefaultsOnly, Category="REEL|Style") TMap<FName, TObjectPtr<UMaterialInterface>> PortraitFaceMaterials;
    UPROPERTY(EditDefaultsOnly, Category="REEL|Style") TMap<FName, TObjectPtr<UMaterialInterface>> ChainPortraitMaterials;
    UPROPERTY(EditDefaultsOnly, Category="REEL|Style") TObjectPtr<UTexture2D> SpecialInactiveIcon;
    UPROPERTY(EditDefaultsOnly, Category="REEL|Style") TObjectPtr<UTexture2D> SpecialReadyIcon;
    UPROPERTY(EditDefaultsOnly, Category="REEL|Style") TObjectPtr<UTexture2D> UltimateStateIcon;
    UPROPERTY(EditDefaultsOnly, Category="REEL|Style") TObjectPtr<UTexture2D> SwitchStateIcon;
    UFUNCTION(BlueprintCallable) void RefreshDisplay();
protected:
    virtual void NativeDestruct() override;
    virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) override;
private:
    void InitializeViews();
    UPROPERTY() TObjectPtr<UReelPartyOverlayController> Controller;
    FDelegateHandle ChangedHandle;
    UPROPERTY() TArray<TObjectPtr<UReelMemberHUDView>> MemberViews;
    UPROPERTY() TArray<TObjectPtr<UReelSkillHUDView>> SkillViews;
    UPROPERTY() TObjectPtr<UReelSkillHUDView> SwitchView;
    UPROPERTY() TObjectPtr<UReelChainHUDView> ChainView;
    UPROPERTY() TObjectPtr<UReelEnemyHUDView> EnemyView;
    UPROPERTY() TArray<TObjectPtr<UReelEnemyHUDView>> EnemyViews;
    UPROPERTY() TMap<FName, TObjectPtr<UTextBlock>> StatusTexts;
    TArray<FReelMemberViewLayout> MemberLayouts;
    int32 LayoutCurrentIndex = INDEX_NONE;
};

UCLASS()
class REEL_API AReelPartyHUD : public AHUD
{
    GENERATED_BODY()
public:
    AReelPartyHUD();
    UPROPERTY(EditDefaultsOnly) TSubclassOf<UReelPartyHUDWidget> WidgetClass;
    virtual void Tick(float DeltaSeconds) override;
    void ToggleRooms();
    void OpenOnlineFromButton();
protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    UPROPERTY() TObjectPtr<UReelPartyOverlayController> Overlay;
    UPROPERTY() TObjectPtr<UReelPartyHUDWidget> Widget;
    UPROPERTY() TObjectPtr<UReelPartyRoomPanel> RoomPanel;
    UPROPERTY() TObjectPtr<UReelCityWidget> CityWidget;
    UPROPERTY() TObjectPtr<UReelGameplayInputWidget> BattleInputWidget;
    UPROPERTY() TObjectPtr<UReelBattleCompleteWidget> CompleteWidget;
    bool bOpenedOnlineFromButton = false;
    float NextRefresh = 0.f;
};
