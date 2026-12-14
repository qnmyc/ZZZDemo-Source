#include "Combat/ReelHitFlightComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

UReelHitFlightComponent::UReelHitFlightComponent()
{
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick = true;
}
void UReelHitFlightComponent::Launch(float Speed, float GravityAcceleration, float Duration)
{
    auto* Character = Cast<ACharacter>(GetOwner());
    if (!Character || !Character->HasAuthority() || Speed <= 0.f) return;
    if (GravityAcceleration > 0.f && Duration > 0.f)
    {
        ++Flight.Serial;
        Flight.GravityAcceleration = GravityAcceleration;
        Flight.Duration = Duration;
        Flight.bActive = true;
        OnRep_Flight();
        Character->ForceNetUpdate();
    }
    Character->LaunchCharacter(FVector(0.f, 0.f, Speed), true, true);
    // Autonomous movement must receive the launch too; otherwise its next
    // saved walking move can immediately overwrite the server-only impulse.
    if (Character->IsPlayerControlled() && !Character->IsLocallyControlled()) ClientLaunch(Speed);
}
void UReelHitFlightComponent::ClientLaunch_Implementation(float Speed)
{
    auto* Character=Cast<ACharacter>(GetOwner());
    if (Character && !Character->HasAuthority() && Character->IsLocallyControlled())
        Character->LaunchCharacter(FVector(0.f,0.f,Speed),true,true);
}
void UReelHitFlightComponent::OnRep_Flight()
{
    if (!Flight.bActive) { RestoreGravity(); return; }
    auto* Character = Cast<ACharacter>(GetOwner());
    auto* Move = Character ? Character->GetCharacterMovement() : nullptr;
    if (!Move) return;
    if (!bApplied) OriginalGravityScale = Move->GravityScale;
    Move->GravityScale = Flight.GravityAcceleration / FMath::Max(1.f, FMath::Abs(GetWorld()->GetGravityZ()));
    bApplied = true;
    bWasFalling = false;
    Elapsed = 0.f;
}
void UReelHitFlightComponent::RestoreGravity()
{
    if (bApplied)
        if (auto* Character = Cast<ACharacter>(GetOwner()))
            Character->GetCharacterMovement()->GravityScale = OriginalGravityScale;
    bApplied = false;
}
void UReelHitFlightComponent::TickComponent(float Delta, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(Delta, TickType, TickFunction);
    if (!Flight.bActive || !GetOwner()->HasAuthority()) return;
    auto* Character = Cast<ACharacter>(GetOwner());
    if (!Character) return;
    Elapsed += Delta;
    bWasFalling |= Character->GetCharacterMovement()->IsFalling();
    if (Elapsed >= Flight.Duration || GetOwner()->IsHidden() ||
        (bWasFalling && Character->GetCharacterMovement()->IsMovingOnGround()))
    {
        Flight.bActive = false;
        RestoreGravity();
        GetOwner()->ForceNetUpdate();
    }
}
void UReelHitFlightComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    RestoreGravity();
    Super::EndPlay(Reason);
}
void UReelHitFlightComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ThisClass, Flight);
}
