#include "PartyCombat/ReelPartyAnimInstance.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Character/ReelCharacterMovementComponent.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimMontage.h"
#include "PartyCombat/ReelPartyMemberState.h"

void UReelPartyAnimInstance::InitializeWithAbilitySystem(UAbilitySystemComponent* ASC)
{
    if (BoundASC.Get() == ASC) return;
    GameplayTagPropertyMap.ClearBindings();
    BoundASC = ASC;
    if (ASC) GameplayTagPropertyMap.Initialize(this, ASC);
}
void UReelPartyAnimInstance::NativeInitializeAnimation()
{
    Super::NativeInitializeAnimation();
    bHadMovementSample = false;
    LandingRemaining = 0.f;
    bLanding = false;
    InitializeWithAbilitySystem(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwningActor()));
}
void UReelPartyAnimInstance::NativeUninitializeAnimation()
{
    GameplayTagPropertyMap.ClearBindings();
    BoundASC.Reset();
    Super::NativeUninitializeAnimation();
}
void UReelPartyAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
    Super::NativeUpdateAnimation(DeltaSeconds);
    const auto* Pawn = TryGetPawnOwner();
    GroundSpeed = Pawn ? Pawn->GetVelocity().Size2D() : 0.f;
    const auto* Character = Cast<ACharacter>(Pawn);
    const auto* Move = Character ? Character->GetCharacterMovement() : nullptr;
    LocalVelocity = Pawn ? Pawn->GetActorRotation().UnrotateVector(Pawn->GetVelocity()) : FVector::ZeroVector;
    LocalAcceleration = Move ? Pawn->GetActorRotation().UnrotateVector(Move->GetCurrentAcceleration()) : FVector::ZeroVector;
    bHasAcceleration = LocalAcceleration.SizeSquared2D() > 1.f;
    // Acceleration starts the pose before velocity crosses the old threshold; braking keeps it until stopped.
    bMoving = GroundSpeed > 10.f || (bHasAcceleration && GroundSpeed > 1.f);
    LocomotionPlayRate = FMath::Clamp(GroundSpeed / FMath::Max(1.f, AuthoredRunSpeed), .55f, 1.5f);
    const auto* Fighter = Cast<AReelPartyCharacter>(Pawn);
    if (Fighter) Fighter->GetCharacterControl()->GetGroundPresentation(GroundPoseIndex,GroundPoseStartOffset,GroundPoseBlendSeconds,GroundPoseRate);
    const FReelLocomotionSnapshot State = Fighter ? Fighter->GetCharacterControl()->SampleLocomotion() : FReelLocomotionSnapshot();
    // Path-following can request velocity directly, without player-style acceleration.
    // Preserve acceleration-led player stopping, but let enemy navigation drive its pose.
    bWantsMove = Fighter ? State.bWantsMove : (bHasAcceleration || bMoving);
    bWantsStop = !bWantsMove;
    bCityWalking=Fighter && State.bWalking;
    bWantsWalk = bWantsMove && bCityWalking;
    bWantsRun = bWantsMove && !bCityWalking;
    WalkPlayRate = FMath::Clamp(GroundSpeed/FMath::Max(1.f,AuthoredWalkSpeed),.55f,1.75f);
    RunPlayRate = LocomotionPlayRate;
    if (bCityWalking) LocomotionPlayRate=FMath::Clamp(GroundSpeed/FMath::Max(1.f,AuthoredWalkSpeed),.55f,1.5f);
    const bool bWasSprinting = bSprinting;
    bSprinting = Fighter && State.bSprinting;
    bInCity = Fighter && State.bCity;
    bWantsCityRun = bWantsMove && bInCity && !bCityWalking;
    bWantsSprint = bWantsMove && !bInCity && bSprinting;
    bWantsCombatMove = bWantsMove && !bInCity && !bSprinting;
    CityRunPlayRate = FMath::Clamp(GroundSpeed/FMath::Max(1.f,AuthoredCityRunSpeed),.55f,1.75f);
    SprintPlayRate = FMath::Clamp(GroundSpeed/FMath::Max(1.f,AuthoredSprintSpeed),.55f,1.75f);
    const bool bCanBrake = Fighter && State.bCanBrake;
    // Presentation only: braking never extends input lock or modifies movement.
    if (SprintBrakeMontage && Montage_IsPlaying(SprintBrakeMontage) && !bCanBrake)
        Montage_Stop(.1f, SprintBrakeMontage);
    if (bWasSprinting && !bSprinting && bCanBrake && SprintBrakeMontage && !IsAnyMontagePlaying())
        Montage_Play(SprintBrakeMontage);
    // All movement observations also work on Lyra-style simulated acceleration.
    if (Fighter && (bSprinting || Fighter->IsAssistApproaching() || Fighter->IsCameraEntering()))
    {
        LocomotionPlayRate *= Fighter->GetCharacterControl()->GetSprintAnimationRate();
        // GroundV3 rates already account for each clip's authored travel speed.
    }
    if (auto* ReelMove = Character ? Cast<UReelCharacterMovementComponent>(Character->GetCharacterMovement()) : nullptr)
        GroundDistance = ReelMove->GetGroundInfo().GroundDistance;
    else GroundDistance = 0.f;
    const bool bWasInAir = bInAir;
    bInAir = Character && Character->GetCharacterMovement()->IsFalling();
    LandingRemaining = FMath::Max(0.f, LandingRemaining - DeltaSeconds);
    if (bHadMovementSample && bWasInAir && !bInAir && Move && Move->IsMovingOnGround())
        LandingRemaining = LandingAnimation ? LandingAnimation->GetPlayLength() : 0.f;
    if (bInAir || !Pawn) LandingRemaining = 0.f;
    bLanding = LandingRemaining > 0.f;
    bHadMovementSample = Pawn != nullptr;
    bRising = Pawn && Pawn->GetVelocity().Z > 0.f;
}
