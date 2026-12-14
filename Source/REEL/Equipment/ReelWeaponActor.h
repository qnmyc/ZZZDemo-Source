#pragma once
#include "GameFramework/Actor.h"
#include "ReelWeaponActor.generated.h"
class UReelWeaponDefinition;
class UStaticMeshComponent;
UCLASS()
class REEL_API AReelWeaponActor : public AActor
{
    GENERATED_BODY()
public:
    AReelWeaponActor();
    void Initialize(UReelWeaponDefinition* InDefinition);
    UReelWeaponDefinition* GetDefinition() const { return Definition; }
    FVector GetTraceStart() const;
    FVector GetTraceEnd() const;
    FVector GetMuzzleLocation() const;
    void ShowShot(const FVector& EndPoint);
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
private:
    UFUNCTION(NetMulticast, Unreliable) void MulticastShot(FVector_NetQuantize EndPoint);
    UFUNCTION() void OnRep_Definition();
    UPROPERTY(ReplicatedUsing=OnRep_Definition) TObjectPtr<UReelWeaponDefinition> Definition;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Shaft;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Head;
};
