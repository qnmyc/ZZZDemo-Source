#pragma once
#include "REELPlayerController.h"
#include "Progression/ReelProgressionComponent.h"
#include "Engine/NetSerialization.h"
#include "Camera/ReelCameraFramingProfile.h"
#include "ReelGASPlayerController.generated.h"
class UReelDamageNumberComponent;
UCLASS()
class REEL_API AReelGASPlayerController : public AREELPlayerController
{
    GENERATED_BODY()
public:
    AReelGASPlayerController();
    UPROPERTY(VisibleAnywhere) TObjectPtr<class UReelCombatFeedbackComponent> CombatFeedback;
    FReelCameraSelectionLensRuntime& GetSelectionLensRuntime() { return SelectionLensRuntime; }
    const FReelCameraSelectionLensRuntime& GetSelectionLensRuntime() const { return SelectionLensRuntime; }
    virtual void PreClientTravel(const FString& PendingURL, ETravelType TravelType, bool bIsSeamlessTravel) override;
    UFUNCTION(Client, Unreliable) void ClientShowDamageNumber(float Damage, FVector_NetQuantize Location, bool bIncoming);
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="REEL|UI") TObjectPtr<UReelDamageNumberComponent> DamageNumbers;
    FSimpleMulticastDelegate OnNotice;
    FString LastNotice;
    FString SaveSlots;
    void SpendAttribute(EReelAttributeUpgrade Attribute);
    void SpendSkill(FGameplayTag Tag);
    void ManageSaveSlot(int32 Slot, bool bLoad);
    void QuerySaveSlots();
    void TravelToNextMap();
    void ChangeLocalSetting(int32 Index);
    virtual void AddYawInput(float Value) override;
    virtual void AddPitchInput(float Value) override;
    UFUNCTION(BlueprintPure, Category="REEL|Camera") float GetCameraZoomOffset() const { return CameraZoomOffset; }
    void SetPortraitSubject(AActor* Subject) { PortraitSubject = Subject; }
    UFUNCTION(BlueprintPure, Category="REEL|Camera") bool IsPortraitActive() const { return PortraitSubject.IsValid(); }
    virtual void UpdateHiddenComponents(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& HiddenComponents) override;
    UFUNCTION(Client, Reliable) void ClientNotify(const FString& Text);
    void SetCombatMenuOpen(bool bOpen);
    bool IsCombatMenuOpen() const { return bCombatMenuOpen; }
    UFUNCTION(BlueprintCallable, Category="REEL|Character")
    void SelectCharacter(int32 CharacterIndex);
    UFUNCTION(BlueprintCallable, Category="REEL|Equipment") void SelectWeapon(int32 Index);
    UFUNCTION(BlueprintCallable, Category="REEL|Training") void RequestTrainingAttack();
    UFUNCTION(BlueprintCallable, Category="REEL|Encounter") void StartEncounter();
protected:
    void ToggleLock();
    void TargetLeft();
    void TargetRight();
    virtual void ShowRooms();
    virtual bool UsesLegacyCombatBindings() const { return true; }
    virtual void Destroyed() override;
    virtual void SetupInputComponent() override;
    virtual void PostProcessInput(const float DeltaTime, const bool bGamePaused) override;
    virtual void SetPawn(APawn* InPawn) override;
private:
    void ZoomIn() { AdjustCameraZoom(-35.f); }
    void ZoomOut() { AdjustCameraZoom(35.f); }
    void AdjustCameraZoom(float Delta);
    float CameraZoomOffset = 0.f;
    TWeakObjectPtr<AActor> PortraitSubject;
    // Local view presentation only; never replicated or shared through an asset.
    FReelCameraSelectionLensRuntime SelectionLensRuntime;
    void ShowSaves();
    void ShowSettings();
    void QuickSave() { ManageSaveSlot(0,false); }
    void QuickLoad() { ManageSaveSlot(0,true); }
    UFUNCTION(Server, Reliable) void ServerSpendAttribute(EReelAttributeUpgrade Attribute);
    UFUNCTION(Server, Reliable) void ServerSpendSkill(FGameplayTag Tag);
    UFUNCTION(Server, Reliable) void ServerManageSaveSlot(int32 Slot, bool bLoad);
    UFUNCTION(Server, Reliable) void ServerQuerySaveSlots();
    UFUNCTION(Client, Reliable) void ClientSaveSlots(const FString& Summary);
    UFUNCTION(Server, Reliable) void ServerTravelMap();
    void ShowAttributes();
    void ShowSkills();
    void ShowControls();
    bool bCombatMenuOpen = false;
    UFUNCTION(Server, Reliable) void ServerSelectCharacter(int32 CharacterIndex);
    UFUNCTION(Server, Reliable) void ServerSelectWeapon(int32 Index);
    UFUNCTION(Server, Reliable) void ServerTrainingAttack();
    UFUNCTION(Server, Reliable) void ServerStartEncounter();
    void EquipAxe() { SelectWeapon(0); }
    void EquipSpear() { SelectWeapon(1); }
    void EquipRifle() { SelectWeapon(2); }
    void Unequip() { SelectWeapon(-1); }
    void SelectQuinn1() { SelectCharacter(0); }
    void SelectQuinn2() { SelectCharacter(1); }
    void SelectQuinn3() { SelectCharacter(2); }
    void SelectQuinn4() { SelectCharacter(3); }
};
