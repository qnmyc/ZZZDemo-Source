#pragma once
#include "Components/ActorComponent.h"
#include "Combat/ReelTargetingProfile.h"
#include "ReelTargetingComponent.generated.h"
UCLASS(ClassGroup=(REEL), meta=(BlueprintSpawnableComponent))
class REEL_API UReelTargetingComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UReelTargetingComponent();
    void ToggleLock();
    void SwitchTarget(int32 Direction);
    UFUNCTION(BlueprintPure, Category="REEL|Targeting") AActor* GetTarget() const { return LockedTarget; }
    bool IsValidTarget(AActor* Candidate) const;
    bool IsValidCombatTarget(AActor* Candidate, float Radius) const;
    AActor* SelectCombatTarget(const UReelTargetingProfile* Profile, AActor* Previous, bool bForceReselect = false) const;
    void SetCombatTarget(AActor* Target, bool bMuteCamera);
    void NotifyManualLook(float Degrees);
    UFUNCTION(BlueprintPure, Category="REEL|Targeting") AActor* GetCombatTarget() const { return CombatTarget; }
    bool IsCameraMuted() const { return bMuteCombatCamera; }
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UReelTargetingProfile> DefaultProfile;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UReelTargetingProfile> ManualProfile;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UReelTargetingProfile> ManualDeadTargetProfile;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float ManualToggleCooldown = .15f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float MouseUnlockDegrees = 12.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float MouseUnlockWindow = .1f;
    UFUNCTION(Server, Reliable) void ServerSetTarget(AActor* Candidate);
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    virtual void TickComponent(float Delta, ELevelTick Type, FActorComponentTickFunction* Tick) override;
private:
    UPROPERTY(Replicated) TObjectPtr<AActor> LockedTarget;
    UPROPERTY(Replicated) TObjectPtr<AActor> CombatTarget;
    bool bMuteCombatCamera = false;
    double MouseWindowStarted = -1.;
    float MouseWindowDistance = 0.f;
    double LastManualToggleTime = -1.;
    AActor* FindCandidate(int32 Direction) const;
};
