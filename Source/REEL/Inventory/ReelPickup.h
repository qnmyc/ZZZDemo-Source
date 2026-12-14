#pragma once
#include "GameFramework/Actor.h"
#include "Save/ReelPersistentActor.h"
#include "ReelPickup.generated.h"
class UReelWeaponDefinition;
class USphereComponent;
class UStaticMeshComponent;

/** Lyra pickup payload -> inventory boundary; the pickup never owns player ammo. */
UCLASS()
class REEL_API AReelPickup : public AActor, public IReelPersistentActor
{
    GENERATED_BODY()
public:
    AReelPickup();
    virtual FName GetPersistentId() const override { return SaveId; }
    virtual bool GetSavedFlag() const override { return bConsumed; }
    virtual void RestoreSavedFlag(bool bFlag) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    UPROPERTY(EditAnywhere, Category="Pickup") TObjectPtr<UReelWeaponDefinition> Definition;
    UPROPERTY(EditAnywhere, Category="Pickup",meta=(ClampMin="1")) int32 Ammo = 30;
    UPROPERTY(EditInstanceOnly, Category="Save") FName SaveId = TEXT("Ammo_1");
private:
    UFUNCTION() void Overlap(UPrimitiveComponent* Component,AActor* Other,UPrimitiveComponent* OtherComponent,int32 Index,bool bSweep,const FHitResult& Hit);
    UFUNCTION() void OnRep_Consumed();
    UPROPERTY() TObjectPtr<USphereComponent> Sphere;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Mesh;
    UPROPERTY(ReplicatedUsing=OnRep_Consumed,SaveGame) bool bConsumed = false;
};
