#pragma once
#include "GameFramework/PlayerState.h"
#include "AbilitySystemInterface.h"
#include "ReelPlayerState.generated.h"
class UReelAbilitySystemComponent;
class UReelAttributeSet;
class UReelPawnData;
class UReelInventoryComponent;
class UReelProgressionComponent;

UCLASS()
class REEL_API AReelPlayerState : public APlayerState, public IAbilitySystemInterface
{
    GENERATED_BODY()
public:
    FSimpleMulticastDelegate OnCheckpointChanged;
    void SetCheckpoint(FName Id, const FTransform& Transform);
    bool HasCheckpoint() const { return bHasCheckpoint; }
    FName GetCheckpointId() const { return CheckpointId; }
    const FTransform& GetCheckpointTransform() const { return CheckpointTransform; }
    virtual void CopyProperties(APlayerState* NewPlayerState) override;
    FSimpleMulticastDelegate OnCharacterChanged;
    AReelPlayerState(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
    virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
    virtual UReelAbilitySystemComponent* GetReelASC() const { return AbilitySystem; }
    virtual const UReelAttributeSet* GetAttributes() const { return Attributes; }
    virtual void InitializeForPawn(APawn* Pawn, const UReelPawnData* Data);
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    UFUNCTION(BlueprintPure, Category="REEL|Character")
    int32 GetSelectedCharacterIndex() const { return SelectedCharacterIndex; }
    UFUNCTION(BlueprintPure, Category="REEL|Character")
    FName GetSelectedCharacterId() const { return SelectedCharacterId; }
    void SetSelectedCharacter(int32 Index, FName CharacterId);
    virtual void RestoreHealthForRespawn();
    UReelInventoryComponent* GetInventory() const { return Inventory; }
    UReelProgressionComponent* GetProgression() const { return Progression; }
    const UReelPawnData* GetPawnData() const { return InitializedPawnData; }
    int32 GetEquippedWeaponIndex() const { return EquippedWeaponIndex; }
    void SetEquippedWeaponIndex(int32 Index) { if (HasAuthority()) EquippedWeaponIndex = Index; }
protected:
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UReelProgressionComponent> Progression;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UReelInventoryComponent> Inventory;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UReelAbilitySystemComponent> AbilitySystem;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UReelAttributeSet> Attributes;
private:
    UPROPERTY(Replicated) FName CheckpointId;
    UPROPERTY(Replicated) FTransform CheckpointTransform;
    UPROPERTY(Replicated) bool bHasCheckpoint = false;
    UPROPERTY() TObjectPtr<const UReelPawnData> InitializedPawnData;
    UPROPERTY(Replicated) int32 EquippedWeaponIndex = 2;
    UPROPERTY(Replicated) int32 SelectedCharacterIndex = 0;
    UFUNCTION() void OnRep_CharacterId();
    UPROPERTY(ReplicatedUsing=OnRep_CharacterId) FName SelectedCharacterId = TEXT("Quinn1");
    // 持久能力只授予一次，换 Pawn 时只更新 ActorInfo。
    bool bInitialized = false;
};
