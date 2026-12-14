#pragma once
#include "Subsystems/WorldSubsystem.h"
#include "ReelCombatTimeSubsystem.generated.h"

class UReelPartyComponent;
/** A confirmed contact in server time. Only the two participants receive the initial stop. */
USTRUCT()
struct FReelDefenseTime
{
    GENERATED_BODY()
    UPROPERTY() FVector_NetQuantize Center = FVector::ZeroVector;
    UPROPERTY() float Start = 0.f;
    UPROPERTY() float Stop = 0.f;
    UPROPERTY() float Rate = 1.f;
    UPROPERTY() float Hold = 0.f;
    UPROPERTY() float Release = 0.f;

    float Duration() const { return Stop + Hold + Release; }
    float Sample(float Age) const
    {
        if (Age < 0.f || Age >= Duration()) return 1.f;
        return FMath::Lerp(Rate, 1.f, FMath::SmoothStep(Stop+Hold, Duration(), Age));
    }
    // Integral of the lost action time, including the remaining smoothstep tail.
    float RemainingDelay(float Age) const
    {
        const float T = FMath::Clamp((Age-Stop-Hold)/FMath::Max(.001f,Release),0.f,1.f);
        const float Tail = .5f - T + T*T*T*(1.f-.5f*T);
        return FMath::Max(0.f,Stop-Age)*.999f +
            (1.f-Rate)*(FMath::Clamp(Stop+Hold-Age,0.f,Hold)+Release*Tail);
    }
};
struct FReelActorTimeLease
{
    TWeakObjectPtr<AActor> Actor;
    FName Key;
    float Rate = 1.f;
    double EndsAt = 0.;
};
struct FReelSelectionTimeLease
{
    TWeakObjectPtr<UReelPartyComponent> Party;
    FVector Center = FVector::ZeroVector;
    float From = 1.f;
    float Target = 1.f;
    float Rate = 1.f;
    double StartedAt = 0.;
};
struct FReelAppliedTime
{
    float Original = 1.f;
    float Applied = 1.f;
};

/** Local replica of server-confirmed leases; never changes global world/UI time. */
UCLASS()
class REEL_API UReelCombatTimeSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    void Pulse(AActor* Actor, FName Key, float Rate, float Seconds);
    void AddDefense(const FReelDefenseTime& Event, AActor* Fighter, AActor* Opponent);
    void SetSelection(UReelPartyComponent* Party, bool bActive, FVector Center);
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    void RestoreAll();
    virtual void Deinitialize() override;
    static float BlendRate(float From, float To, float Elapsed, float Seconds);
private:
    TArray<FReelActorTimeLease> Pulses;
    TArray<FReelDefenseTime> Defenses;
    TArray<FReelSelectionTimeLease> Selections;
    TMap<TWeakObjectPtr<AActor>, FReelAppliedTime> Applied;
};
