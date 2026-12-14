#pragma once
#include "GameFramework/Actor.h"
#include "Save/ReelPersistentActor.h"
#include "ReelCheckpoint.generated.h"
class USphereComponent;
class UStaticMeshComponent;

UCLASS()
class REEL_API AReelCheckpoint : public AActor, public IReelPersistentActor
{
    GENERATED_BODY()
public:
    AReelCheckpoint();
    virtual FName GetPersistentId() const override { return SaveId; }
    virtual bool GetSavedFlag() const override { return bReached; }
    virtual void RestoreSavedFlag(bool bFlag) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UPROPERTY(EditInstanceOnly, Category="Save") FName SaveId = TEXT("Checkpoint_Start");
protected:
    UFUNCTION() void Overlap(UPrimitiveComponent* Component,AActor* Other,UPrimitiveComponent* OtherComponent,int32 Index,bool bSweep,const FHitResult& Hit);
    UFUNCTION() void OnRep_Reached();
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Mesh;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USphereComponent> Sphere;
    UPROPERTY(ReplicatedUsing=OnRep_Reached, SaveGame) bool bReached = false;
};
