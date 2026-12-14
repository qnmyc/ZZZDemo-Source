#pragma once
#include "Components/ActorComponent.h"
#include "ReelHitFlightComponent.generated.h"

USTRUCT()
struct FReelHitFlightState
{
    GENERATED_BODY()
    UPROPERTY() uint32 Serial = 0;
    UPROPERTY() float GravityAcceleration = 0.f;
    UPROPERTY() float Duration = 0.f;
    UPROPERTY() bool bActive = false;
};

/** Server-owned vertical hit motion. Anim montages retain their horizontal root motion. */
UCLASS()
class REEL_API UReelHitFlightComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UFUNCTION(Client, Reliable) void ClientLaunch(float Speed);
    UReelHitFlightComponent();
    void Launch(float Speed, float GravityAcceleration, float Duration);
    virtual void TickComponent(float Delta, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
private:
    UPROPERTY(ReplicatedUsing=OnRep_Flight) FReelHitFlightState Flight;
    UFUNCTION() void OnRep_Flight();
    void RestoreGravity();
    float OriginalGravityScale = 1.f;
    float Elapsed = 0.f;
    bool bApplied = false;
    bool bWasFalling = false;
};
