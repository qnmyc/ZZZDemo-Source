#pragma once
#include "REELCharacter.h"
#include "AbilitySystemInterface.h"
#include "GameplayTagContainer.h"
#include "ReelGASCharacter.generated.h"
class UReelPawnData;
class UReelAbilitySystemComponent;
class UInputMappingContext;
class UReelCombatComponent;
class UReelEquipmentComponent;
class UReelTargetingComponent;
class UMotionWarpingComponent;

// 模板的移动与相机保留；GAS 生命周期集中在这一薄适配层。
UCLASS()
class REEL_API AReelGASCharacter : public AREELCharacter, public IAbilitySystemInterface
{
    GENERATED_BODY()
public:
    friend class UReelPawnExtensionComponent;
    const UReelPawnData* GetPawnData() const { return PawnData; }
    AReelGASCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
    virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
    virtual void PossessedBy(AController* NewController) override;
    virtual void OnRep_PlayerState() override;
    virtual void PawnClientRestart() override;
    virtual void UnPossessed() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    virtual void DoMove(float Right, float Forward) override;
    virtual bool CanJumpInternal_Implementation() const override;
protected:
    virtual void BindAbilitySystem();
    virtual void DetachAbilitySystem();
    virtual bool HasAbilitySystemContext() const;
    virtual bool RetainAbilitySystemOnUnpossess() const { return false; }
    virtual void InputPressed(FGameplayTag Tag);
    virtual void InputReleased(FGameplayTag Tag);
    void InitializeAbilitySystem();
    void RefreshAbilityInput();
    UPROPERTY(VisibleAnywhere) TObjectPtr<class UReelPawnExtensionComponent> PawnExtension;
    TWeakObjectPtr<UReelAbilitySystemComponent> BoundASC;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="REEL") TObjectPtr<UReelEquipmentComponent> Equipment;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="REEL") TObjectPtr<UReelTargetingComponent> Targeting;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="REEL") TObjectPtr<UMotionWarpingComponent> MotionWarping;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="REEL") TObjectPtr<UReelCombatComponent> Combat;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="REEL") TObjectPtr<UReelPawnData> PawnData;
private:
    void RemoveAbilityMapping();
    TWeakObjectPtr<class UEnhancedInputLocalPlayerSubsystem> MappingSubsystem;
    UPROPERTY(Transient) TObjectPtr<UInputMappingContext> AddedMapping;
    TWeakObjectPtr<UInputComponent> AbilityInputComponent;
    TWeakObjectPtr<UReelPawnData> AbilityInputData;
    TArray<uint32> AbilityInputHandles;
};
