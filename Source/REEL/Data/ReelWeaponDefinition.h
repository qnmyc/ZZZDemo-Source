#pragma once
#include "Engine/DataAsset.h"
#include "ReelWeaponDefinition.generated.h"
class UReelAbilitySet;
class AReelWeaponActor;
class UStaticMesh;
class UAnimSequence;
class USoundBase;
class UAnimInstance;
class UInputMappingContext;
UENUM(BlueprintType) enum class EReelWeaponShape : uint8 { Axe, Spear };
UCLASS(BlueprintType)
class REEL_API UReelWeaponDefinition : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ranged") bool bRanged = false;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Animation") TSubclassOf<UAnimInstance> AnimInstanceClass;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Input") TObjectPtr<UInputMappingContext> InputMapping;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ranged") TObjectPtr<UStaticMesh> Mesh;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ranged", meta=(ClampMin="1")) int32 MagazineSize = 30;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ranged", meta=(ClampMin="0")) int32 InitialReserveAmmo = 90;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ranged", meta=(ClampMin="0.05")) float FireInterval = .16f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ranged", meta=(ClampMin="0.1")) float ReloadDuration = 1.6f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ranged", meta=(ClampMin="100")) float MaxDamageRange = 15000.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ranged") float SpreadAngle = .3f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ranged") FVector MuzzleOffset = FVector(70,0,8);
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ranged") TObjectPtr<UAnimSequence> FireAnimation;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ranged") TObjectPtr<UAnimSequence> ReloadAnimation;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ranged") TObjectPtr<USoundBase> FireSound;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Abilities") TArray<TObjectPtr<UReelAbilitySet>> AbilitySetsToGrant;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment") TSubclassOf<AReelWeaponActor> ActorClass;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment") FName AttachSocket = TEXT("hand_r");
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName WeaponId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FText DisplayName;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) EReelWeaponShape Shape = EReelWeaponShape::Axe;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float BaseDamage = 10.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float TraceReach = 65.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float SpecialDamageScale = 2.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bRadialSpecial = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FTransform GripTransform;
};
