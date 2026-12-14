#pragma once
#include "Engine/DataAsset.h"
#include "ReelCombatCameraSettings.generated.h"

/** Source scalars and explicitly named video-fit parameters; no per-player state. */
UCLASS(BlueprintType)
class REEL_API UReelCombatCameraSettings : public UDataAsset
{
    GENERATED_BODY()
public:
    // ZZZ FightLevel1/2 middle orbit radii, converted metres -> centimetres.
    UPROPERTY(EditAnywhere) float NearDistance = 375.f;
    UPROPERTY(EditAnywhere) float FarDistance = 500.f;
    UPROPERTY(EditAnywhere) float CityDistance = 275.f;
    // A consistent source combat vertical FOV; source global precedence is unresolved.
    UPROPERTY(EditAnywhere) float CombatVerticalFOV = 60.f;
    // Video-fit policy, not recovered original transition predicates.
    UPROPERTY(EditAnywhere) float PlayerWeight = .7f;
    UPROPERTY(EditAnywhere) FVector2D DeadZoneMin = FVector2D(.4f, .43f);
    UPROPERTY(EditAnywhere) FVector2D DeadZoneMax = FVector2D(.6f, .63f);
    UPROPERTY(EditAnywhere) float RotationHalfLife = .2f;
    UPROPERTY(EditAnywhere) float MaxDegreesPerSecond = 90.f;
    UPROPERTY(EditAnywhere) float ManualInputGrace = .8f;
    UPROPERTY(EditAnywhere) float WidenOccupancy = .7f;
    UPROPERTY(EditAnywhere) float NarrowOccupancy = .5f;
    UPROPERTY(EditAnywhere) float WidenDelay = .15f;
    UPROPERTY(EditAnywhere) float NarrowDelay = .8f;
    UPROPERTY(EditAnywhere) float DistanceHalfLife = .15f;
    // Video-fit parameters are deliberately separate from recovered orbit data.
    UPROPERTY(EditAnywhere) float BodyScreenY = .63f;
    UPROPERTY(EditAnywhere) float InitialCombatPitch = -6.f;
    // UE follow tuning. These angles ramp steering strength, without clamping the view.
    UPROPERTY(EditAnywhere) bool bLocomotionRearFollow = true;
    UPROPERTY(EditAnywhere) float RearFollowInnerAngle = 7.f;
    UPROPERTY(EditAnywhere) float RearFollowOuterAngle = 24.f;
    UPROPERTY(EditAnywhere, Category="Follow", meta=(ClampMin="0")) float RearDelay = .16f;
    UPROPERTY(EditAnywhere, Category="Follow", meta=(ClampMin="1")) float RearFastRate = 340.f;
    // UE response to confirmed reversals and counters. Normal strafes keep their delay.
    UPROPERTY(EditAnywhere, Category="Follow", meta=(ClampMin="1")) float ReversalRate = 660.f;
    UPROPERTY(EditAnywhere, Category="Follow", meta=(ClampMin="1")) float CounterRate = 540.f;
    UPROPERTY(EditAnywhere, Category="Follow", meta=(ClampMin="0.01")) float FastTurnHalfLife = .075f;
    UPROPERTY(EditAnywhere, Category="Follow", meta=(ClampMin="0", ClampMax="35")) float ClosePairAngle = 28.f;
    UPROPERTY(EditAnywhere, Category="Follow", meta=(ClampMin="1")) float RunDistance = 435.f;
    UPROPERTY(EditAnywhere, Category="Follow", meta=(ClampMin="0.01", ClampMax="0.45")) float TargetScreenMargin = .20f;
    UPROPERTY(EditAnywhere, Category="Follow", meta=(ClampMin="1")) float EdgeTurnRate = 320.f;
    UPROPERTY(EditAnywhere, Category="Follow", meta=(ClampMin="0")) float DodgeDirectionHold = .12f;
    UPROPERTY(EditAnywhere, Category="Follow", meta=(ClampMin="0")) float StrafeDelay = .34f;
    UPROPERTY(EditAnywhere, Category="Follow", meta=(ClampMin="0")) float CombatDirectionDelay = .24f;
    UPROPERTY(EditAnywhere, Category="Follow", meta=(ClampMin="0", ClampMax="1")) float AttackTurnWeight = .8f;
    UPROPERTY(EditAnywhere, Category="Follow", meta=(ClampMin="0")) float ActionLateralSlack = 55.f;
    UPROPERTY(EditAnywhere) float SprintDistance = 480.f;
    UPROPERTY(EditAnywhere) float MaximumFitDistance = 650.f;
    UPROPERTY(EditAnywhere) float DistanceReturnHalfLife = .32f;
    UPROPERTY(EditAnywhere) FVector FollowDamping = FVector(.65f,.45f,.85f);
    UPROPERTY(EditAnywhere) FVector AirFollowDamping = FVector(.65f,.45f,1.25f);
    UPROPERTY(EditAnywhere) float MovementLookAhead = .07f;
    UPROPERTY(EditAnywhere) float MaximumLookAhead = 55.f;
    UPROPERTY(EditAnywhere) float MaximumTargetPan = 110.f;
    UPROPERTY(EditAnywhere) float FocusAcquireDistance = 1200.f;
    UPROPERTY(EditAnywhere) float FocusReleaseDistance = 1800.f;
    UPROPERTY(EditAnywhere) float FocusHoldSeconds = .75f;
    // Anbi common hit: .6s/12; heavy and common parry: .6s/20.
    UPROPERTY(EditAnywhere) float ShakeSeconds = .6f;
    UPROPERTY(EditAnywhere) float HitFrequency = 12.f;
    UPROPERTY(EditAnywhere) float HeavyFrequency = 20.f;
    // UE amplitude adaptation. Source RadiusLength .035/.3 has no recovered unit solver.
    UPROPERTY(EditAnywhere) float HitShakeDegrees = .18f;
    UPROPERTY(EditAnywhere) float HeavyShakeDegrees = .6f;
    UPROPERTY(EditAnywhere) float ParryShakeDegrees = 1.8f;
    // REEL 60-Hz presentation interpretation of Anbi 3/5 FrameHalt fields.
    UPROPERTY(EditAnywhere) float AttackerHitStop = .05f;
    UPROPERTY(EditAnywhere) float VictimHitStop = .0833333f;
    UPROPERTY(EditAnywhere) float HeavyHitStop = .09f;
    // UE tuning for confirmed defensive events. Times use unscaled combat-world seconds.
    UPROPERTY(EditAnywhere, Category="Defense", meta=(ClampMin="0")) float ParryHitStop = .08f;
    UPROPERTY(EditAnywhere, Category="Defense", meta=(ClampMin=".01",ClampMax="1")) float ParrySlowRate = .24f;
    UPROPERTY(EditAnywhere, Category="Defense", meta=(ClampMin="0")) float ParrySlowHold = .90f;
    UPROPERTY(EditAnywhere, Category="Defense", meta=(ClampMin=".01",ClampMax="1")) float PerfectDodgeSlowRate = .2f;
    UPROPERTY(EditAnywhere, Category="Defense", meta=(ClampMin="0")) float PerfectDodgeSlowHold = .45f;
    UPROPERTY(EditAnywhere, Category="Defense", meta=(ClampMin="0")) float DefenseSlowRelease = .25f;
    // Common ParryAid L zoom/stretch: 70 vertical, .25/.5/1.5, radius -.35.
    // The current side shot is fitted to the supplied defensive-assist frames.
    // Preserve the recovered radius field for old assets; this shot uses an
    // explicit two-body distance rather than a player-centred inward dolly.
    UPROPERTY(EditAnywhere) float ParryVerticalFOV = 46.f;
    UPROPERTY(EditAnywhere) float ParryRadiusRatio = -.15f;
    UPROPERTY(EditAnywhere) float ParryBlendIn = .035f;
    // Keep the impact shot through the stop and slow plateau, then release with the action.
    UPROPERTY(EditAnywhere) float ParryHold = .95f;
    UPROPERTY(EditAnywhere) float ParryBlendOut = .45f;
    UPROPERTY(EditAnywhere) float ParryBlur = .20f;
    UPROPERTY(EditAnywhere, Category="Parry", meta=(ClampMin="0")) float ParryBlurHold = .055f;
    UPROPERTY(EditAnywhere, Category="Parry", meta=(ClampMin="0")) float ParryBlurFade = .11f;
    // Fitted to the supplied defensive-assist frames; a separate presentation
    // layer so returning from the shot never changes the player's look input.
    UPROPERTY(EditAnywhere) float ParryShotDistance = 405.f;
    UPROPERTY(EditAnywhere, Category="Parry", meta=(ClampMin="35", ClampMax="65")) float ParryRearAngle = 53.f;
    UPROPERTY(EditAnywhere, Category="Parry", meta=(ClampMin="0.2", ClampMax="0.8")) float ParryScreenHeight = .48f;
    UPROPERTY(EditAnywhere, Category="Parry", meta=(ClampMin="0")) float ParryPossessionGrace = .35f;
    // Common perfect-evade timing. Displacement and blur are UE presentation values.
    UPROPERTY(EditAnywhere, Category="Perfect Dodge", meta=(ClampMin="0.01")) float EvadeStretchSeconds = .5f;
    UPROPERTY(EditAnywhere, Category="Perfect Dodge", meta=(ClampMin="0.01")) float EvadeRecoverSeconds = .7f;
    UPROPERTY(EditAnywhere, Category="Perfect Dodge") float EvadeDropCm = 12.f;
    UPROPERTY(EditAnywhere, Category="Perfect Dodge") float EvadeBlur = .055f;
    // Lens elevation is independent of the angle of the orbit arm. Anchors
    // are the projected capsule base with the player on the left, mirrored on demand.
    UPROPERTY(EditAnywhere, Category="Parry", meta=(ClampMin="0",ClampMax="12")) float ParryShotPitch = 1.5f;
    UPROPERTY(EditAnywhere, Category="Parry", meta=(ClampMin="0",ClampMax="15")) float ParryShotRoll = 7.f;
    UPROPERTY(EditAnywhere, Category="Parry") TMap<FName,FVector2D> ParryGroundAnchors;
    UPROPERTY(EditAnywhere) float ParryShakeSeconds = .40f;
    UPROPERTY(EditAnywhere) float ParryTranslationKick = 7.f;
    UPROPERTY(EditAnywhere) float ParryRollKick = 3.f;
    UPROPERTY(EditAnywhere) float HeavyBlur = .006f;
    UPROPERTY(EditAnywhere) float SelectionBlur = .16f;
    // Video-fit tightening; source QTE orbit + base FOV combination is incomplete.
    UPROPERTY(EditAnywhere) float SelectionDistanceRatio = 1.06f;
    UPROPERTY(EditAnywhere) float ChainDistanceRatio = 1.18f;
    // Anbi QTE_Trigger_TimeSlow_375, independent of selection deadline.
    UPROPERTY(EditAnywhere) float SelectionRate = .015f;
    // View-only grading for isolated ultimate portraits, before the background composite.
    UPROPERTY(EditAnywhere, Category="Ultimate", meta=(ClampMin="1",ClampMax="3")) float PortraitGain = 1.45f;
    UPROPERTY(EditAnywhere, Category="Ultimate", meta=(ClampMin="1",ClampMax="1.4")) float PortraitGamma = 1.10f;
    UPROPERTY(EditAnywhere) float SelectionBlend = .375f;
    UPROPERTY(EditAnywhere) TObjectPtr<UMaterialInterface> RadialBlurMaterial;
};
