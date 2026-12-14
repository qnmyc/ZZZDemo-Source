#pragma once

#include "Components/ActorComponent.h"
#include "ReelSourceRenderComponent.generated.h"

class USkeletalMeshComponent;
class USkeletalMesh;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class ADirectionalLight;

/** Cosmetic presentation owned by the configured Pawn, independent of its ASC. */
UCLASS(ClassGroup=(Rendering), meta=(BlueprintSpawnableComponent))
class REEL_API UReelSourceRenderComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UReelSourceRenderComponent();
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Source Rendering") FName HeadBone = TEXT("Bip001-Head");
    /** Bone-space axes are configured against each imported skeleton's reference pose. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Source Rendering") FVector HeadForwardAxis = FVector::ForwardVector;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Source Rendering") FVector HeadRightAxis = FVector::RightVector;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Source Rendering") FVector FallbackLightDirection = FVector(.4f,.2f,.89f);
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Source Rendering") TObjectPtr<ADirectionalLight> KeyLightOverride;
    virtual void OnRegister() override;
    virtual void OnUnregister() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
private:
    void ReleaseMaterials();
    bool RefreshMaterials();
    TWeakObjectPtr<USkeletalMeshComponent> Mesh;
    TWeakObjectPtr<USkeletalMesh> BoundAsset;
    TWeakObjectPtr<ADirectionalLight> SceneKeyLight;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> OriginalMaterials;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> DynamicMaterials;
    float LightSearchRemaining = 0.f;
};
