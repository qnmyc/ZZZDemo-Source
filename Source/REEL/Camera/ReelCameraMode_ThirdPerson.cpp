// Copyright Epic Games, Inc. All Rights Reserved.

#include "ReelCameraMode_ThirdPerson.h"
#include "Camera/ReelCameraMode.h"
#include "Camera/ReelCameraComponent.h"
#include "Camera/ReelCameraCollision.h"
#include "Components/PrimitiveComponent.h"
#include "Camera/ReelPenetrationAvoidanceFeeler.h"
#include "Curves/CurveVector.h"
#include "Engine/Canvas.h"
#include "ReelCameraAssistInterface.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Character.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "Math/RotationMatrix.h"
#include "Engine/World.h"
#include "DrawDebugHelpers.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ReelCameraMode_ThirdPerson)

namespace ReelCameraMode_ThirdPerson_Statics
{
	static const FName NAME_IgnoreCameraCollision = TEXT("IgnoreCameraCollision");
}

UReelCameraMode_ThirdPerson::UReelCameraMode_ThirdPerson()
{
	TargetOffsetCurve = nullptr;
	// Usable combat framing even before the Blueprint supplies a pitch curve.
	bUseRuntimeFloatCurves = true;
	TargetOffsetX.GetRichCurve()->AddKey(0.f, -400.f);
	TargetOffsetY.GetRichCurve()->AddKey(0.f, 35.f);
	TargetOffsetZ.GetRichCurve()->AddKey(0.f, 35.f);
	AimLineToDesiredPosBlockedPct = 1.f;

	PenetrationAvoidanceFeelers.Add(FReelPenetrationAvoidanceFeeler(FRotator(+00.0f, +00.0f, 0.0f), 1.00f, 1.00f, 14.f, 0));
	PenetrationAvoidanceFeelers.Add(FReelPenetrationAvoidanceFeeler(FRotator(+00.0f, +16.0f, 0.0f), 0.75f, 0.75f, 00.f, 3));
	PenetrationAvoidanceFeelers.Add(FReelPenetrationAvoidanceFeeler(FRotator(+00.0f, -16.0f, 0.0f), 0.75f, 0.75f, 00.f, 3));
	PenetrationAvoidanceFeelers.Add(FReelPenetrationAvoidanceFeeler(FRotator(+00.0f, +32.0f, 0.0f), 0.50f, 0.50f, 00.f, 5));
	PenetrationAvoidanceFeelers.Add(FReelPenetrationAvoidanceFeeler(FRotator(+00.0f, -32.0f, 0.0f), 0.50f, 0.50f, 00.f, 5));
	PenetrationAvoidanceFeelers.Add(FReelPenetrationAvoidanceFeeler(FRotator(+20.0f, +00.0f, 0.0f), 1.00f, 1.00f, 00.f, 4));
	PenetrationAvoidanceFeelers.Add(FReelPenetrationAvoidanceFeeler(FRotator(-20.0f, +00.0f, 0.0f), 0.50f, 0.50f, 00.f, 4));
}

void UReelCameraMode_ThirdPerson::OnActivation()
{
	Super::OnActivation();
	GetReelCameraComponent()->ResetFollowInterpolation();
	ResetInterpolation();
}

void UReelCameraMode_ThirdPerson::ResetInterpolation()
{
	Super::ResetInterpolation();
	AimLineToDesiredPosBlockedPct = 1.f;
	// The old wall and its deferred side probes belong to the previous view.
	PenetrationRecoveryHoldRemaining = 0.f;
	// Re-evaluate every probe immediately after a REEL Pawn/view-target handoff.
	for (FReelPenetrationAvoidanceFeeler& Feeler : PenetrationAvoidanceFeelers)
	{
		Feeler.FramesUntilNextTrace = 0;
	}
	DebugActorsHitDuringCameraPenetration.Reset();
}

void UReelCameraMode_ThirdPerson::UpdateView(float DeltaTime)
{
	UpdateForTarget(DeltaTime);
	UpdateCrouchOffset(DeltaTime);

	FVector PivotLocation = GetPivotLocation() + CurrentCrouchOffset;
    if (const auto* Fighter = Cast<AReelPartyCharacter>(GetTargetActor()))
        PivotLocation += Fighter->GetEntryCameraOffset();
	FRotator PivotRotation = GetPivotRotation();

	PivotRotation.Pitch = FMath::ClampAngle(PivotRotation.Pitch, ViewPitchMin, ViewPitchMax);

	View.Location = PivotLocation;
	View.Rotation = PivotRotation;
	View.ControlRotation = View.Rotation;
	View.FieldOfView = FieldOfView;
    GetReelCameraComponent()->ApplyCombatComposition(PivotLocation, PivotRotation, View.FieldOfView, DeltaTime);
    View.Rotation = View.ControlRotation = PivotRotation;

	FVector TargetOffset = FVector::ZeroVector;
	// Apply third person offset using pitch.
	if (!bUseRuntimeFloatCurves)
	{
		if (TargetOffsetCurve)
		{
			TargetOffset = TargetOffsetCurve->GetVectorValue(PivotRotation.Pitch);
		}
	}
	else
	{
		TargetOffset.X = TargetOffsetX.GetRichCurveConst()->Eval(PivotRotation.Pitch);
		TargetOffset.Y = TargetOffsetY.GetRichCurveConst()->Eval(PivotRotation.Pitch);
		TargetOffset.Z = TargetOffsetZ.GetRichCurveConst()->Eval(PivotRotation.Pitch);

	}
	GetReelCameraComponent()->ApplySourceFollow(PivotLocation, PivotRotation, TargetOffset, DeltaTime);
	View.Location = PivotLocation + PivotRotation.RotateVector(TargetOffset);

	// Apply scoped combat framing before Lyra's collision pass, so even authored
	// camera offsets are tested against the world instead of bypassing avoidance.
	GetReelCameraComponent()->ApplyActionFraming(View);
    GetReelCameraComponent()->ApplyCombatFeedback(View);
	// Adjust final desired camera location to prevent any penetration
	UpdatePreventPenetration(DeltaTime);
}

void UReelCameraMode_ThirdPerson::UpdateForTarget(float DeltaTime)
{

	if (const ACharacter* TargetCharacter = Cast<ACharacter>(GetTargetActor()))
	{
		if (TargetCharacter->IsCrouched())
		{
			const ACharacter* TargetCharacterCDO = TargetCharacter->GetClass()->GetDefaultObject<ACharacter>();
			const float CrouchedHeightAdjustment = TargetCharacterCDO->CrouchedEyeHeight - TargetCharacterCDO->BaseEyeHeight;

			SetTargetCrouchOffset(FVector(0.f, 0.f, CrouchedHeightAdjustment));

			return;
		}
	}

	SetTargetCrouchOffset(FVector::ZeroVector);
}

void UReelCameraMode_ThirdPerson::DrawDebug(UCanvas* Canvas) const
{
	Super::DrawDebug(Canvas);

#if ENABLE_DRAW_DEBUG
	FDisplayDebugManager& DisplayDebugManager = Canvas->DisplayDebugManager;
	for (int i = 0; i < DebugActorsHitDuringCameraPenetration.Num(); i++)
	{
		DisplayDebugManager.DrawString(
			FString::Printf(TEXT("HitActorDuringPenetration[%d]: %s")
				, i
				, *DebugActorsHitDuringCameraPenetration[i]->GetName()));
	}

	LastDrawDebugTime = GetWorld()->GetTimeSeconds();
#endif
}

void UReelCameraMode_ThirdPerson::UpdatePreventPenetration(float DeltaTime)
{
	if (!bPreventPenetration || PenetrationAvoidanceFeelers.IsEmpty())
	{
		return;
	}

	AActor* TargetActor = GetTargetActor();

	APawn* TargetPawn = Cast<APawn>(TargetActor);
	AController* TargetController = TargetPawn ? TargetPawn->GetController() : nullptr;
	IReelCameraAssistInterface* TargetControllerAssist = Cast<IReelCameraAssistInterface>(TargetController);

	IReelCameraAssistInterface* TargetActorAssist = Cast<IReelCameraAssistInterface>(TargetActor);

	TOptional<AActor*> OptionalPPTarget = TargetActorAssist ? TargetActorAssist->GetCameraPreventPenetrationTarget() : TOptional<AActor*>();
	AActor* PPActor = OptionalPPTarget.IsSet() ? OptionalPPTarget.GetValue() : TargetActor;
	IReelCameraAssistInterface* PPActorAssist = OptionalPPTarget.IsSet() ? Cast<IReelCameraAssistInterface>(PPActor) : nullptr;

	if (!PPActor) return;

	const UPrimitiveComponent* PPActorRootComponent = Cast<UPrimitiveComponent>(PPActor->GetRootComponent());
	if (PPActorRootComponent)
	{
		// Attempt at picking SafeLocation automatically, so we reduce camera translation when aiming.
		// Our camera is our reticle, so we want to preserve our aim and keep that as steady and smooth as possible.
		// Pick closest point on capsule to our aim line.
		FVector ClosestPointOnLineToCapsuleCenter;
		FVector SafeLocation = PPActor->GetActorLocation();
		const auto* Entering = Cast<AReelPartyCharacter>(PPActor);
		const bool bAnchoredEntry = Entering && Entering->IsCameraEntering();
		if (bAnchoredEntry) SafeLocation += Entering->GetEntryCameraOffset();
		FMath::PointDistToLine(SafeLocation, View.Rotation.Vector(), View.Location, ClosestPointOnLineToCapsuleCenter);

		// Adjust Safe distance height to be same as aim line, but within capsule.
		float const PushInDistance = PenetrationAvoidanceFeelers[0].Extent + CollisionPushOutDistance;
		float const MaxHalfHeight = FMath::Max(0.f, PPActor->GetSimpleCollisionHalfHeight() - PushInDistance);
		SafeLocation.Z = FMath::Clamp(ClosestPointOnLineToCapsuleCenter.Z, SafeLocation.Z - MaxHalfHeight, SafeLocation.Z + MaxHalfHeight);

		float DistanceSqr;
		// Rear entry keeps collision anchored to the validated destination capsule.
		if (!bAnchoredEntry)
			PPActorRootComponent->GetSquaredDistanceToCollision(ClosestPointOnLineToCapsuleCenter, DistanceSqr, SafeLocation);
		// Push back inside capsule to avoid initial penetration when doing line checks.
		if (PenetrationAvoidanceFeelers.Num() > 0)
		{
			SafeLocation += (SafeLocation - ClosestPointOnLineToCapsuleCenter).GetSafeNormal() * PushInDistance;
		}

		// Then aim line to desired camera position
		bool const bSingleRayPenetrationCheck = !bDoPredictiveAvoidance;
		PreventCameraPenetration(*PPActor, SafeLocation, View.Location, DeltaTime, AimLineToDesiredPosBlockedPct, bSingleRayPenetrationCheck);

		IReelCameraAssistInterface* AssistArray[] = { TargetControllerAssist, TargetActorAssist, PPActorAssist };

		if (AimLineToDesiredPosBlockedPct < ReportPenetrationPercent)
		{
			for (IReelCameraAssistInterface* Assist : AssistArray)
			{
				if (Assist)
				{
					// camera is too close, tell the assists
					Assist->OnCameraPenetratingTarget();
				}
			}
		}
	}
}

void UReelCameraMode_ThirdPerson::PreventCameraPenetration(class AActor const& ViewTarget, FVector const& SafeLoc, FVector& CameraLoc, float const& DeltaTime, float& DistBlockedPct, bool bSingleRayOnly)
{
#if ENABLE_DRAW_DEBUG
	DebugActorsHitDuringCameraPenetration.Reset();
#endif

	float HardBlockedPct = 1.f;
	float SoftBlockedPct = 1.f;

	FVector BaseRay = CameraLoc - SafeLoc;
	if (BaseRay.IsNearlyZero()) return;
	FRotationMatrix BaseRayMatrix(BaseRay.Rotation());
	FVector BaseRayLocalUp, BaseRayLocalFwd, BaseRayLocalRight;

	BaseRayMatrix.GetScaledAxes(BaseRayLocalFwd, BaseRayLocalRight, BaseRayLocalUp);

	int32 const NumRaysToShoot = bSingleRayOnly ? FMath::Min(1, PenetrationAvoidanceFeelers.Num()) : PenetrationAvoidanceFeelers.Num();
	FCollisionQueryParams SphereParams(SCENE_QUERY_STAT(CameraPen), false, nullptr/*PlayerCamera*/);

	SphereParams.AddIgnoredActor(&ViewTarget);
	if (const auto* Assist=Cast<IReelCameraAssistInterface>(&ViewTarget))
	{
		TArray<const AActor*> Ignored;
		Assist->GetIgnoredActorsForCameraPentration(Ignored);
		SphereParams.AddIgnoredActors(Ignored);
	}

	FCollisionShape SphereShape = FCollisionShape::MakeSphere(0.f);
	UWorld* World = GetWorld();

	for (int32 RayIdx = 0; RayIdx < NumRaysToShoot; ++RayIdx)
	{
		FReelPenetrationAvoidanceFeeler& Feeler = PenetrationAvoidanceFeelers[RayIdx];
		// The central safety sphere must run every frame regardless of Blueprint intervals.
		if (RayIdx == 0 || Feeler.FramesUntilNextTrace <= 0)
		{
			// calc ray target
			FVector RayTarget;
			{
				FVector RotatedRay = BaseRay.RotateAngleAxis(Feeler.AdjustmentRot.Yaw, BaseRayLocalUp);
				RotatedRay = RotatedRay.RotateAngleAxis(Feeler.AdjustmentRot.Pitch, BaseRayLocalRight);
				RayTarget = SafeLoc + RotatedRay;
			}

			SphereShape.Sphere.Radius = FMath::Max(0.f, Feeler.Extent);
			FHitResult Hit;
			bool bHit = false;
			FCollisionQueryParams ProbeParams = SphereParams;
			for (int32 IgnoredHits = 0; IgnoredHits < 8; ++IgnoredHits)
			{
				bHit = World->SweepSingleByChannel(Hit, SafeLoc, RayTarget, FQuat::Identity, ECC_Camera, SphereShape, ProbeParams);
				const AActor* HitActor = Hit.GetActor();
				if (!bHit || !HitActor) break;
				const bool bIgnoreTaggedActor = HitActor->ActorHasTag(ReelCameraMode_ThirdPerson_Statics::NAME_IgnoreCameraCollision);
				const bool bIgnorePredictivePawn = RayIdx > 0 && Feeler.PawnWeight <= 0.f && HitActor->IsA<APawn>();
				// A downward feeler striking walkable ground must not cap an otherwise
				// clear horizontal dolly. The central sphere still protects the real camera.
				const bool bIgnorePredictiveFloor = RayIdx > 0 && Hit.ImpactNormal.Z > .7f &&
					Hit.ImpactPoint.Z < SafeLoc.Z - 20.f;
				if (!bIgnoreTaggedActor && !bIgnorePredictivePawn && !bIgnorePredictiveFloor) break;
				// Repeat THIS sweep: ignoring a foreground actor must not hide a wall behind it.
				// At the retry limit, conservatively keep the last hit as an obstruction.
				ProbeParams.AddIgnoredActor(HitActor);
			}
#if ENABLE_DRAW_DEBUG
			if (World->TimeSince(LastDrawDebugTime) < 1.f)
			{
				DrawDebugSphere(World, SafeLoc, SphereShape.Sphere.Radius, 8, FColor::Red);
				DrawDebugSphere(World, bHit ? Hit.Location : RayTarget, SphereShape.Sphere.Radius, 8, FColor::Red);
				DrawDebugLine(World, SafeLoc, bHit ? Hit.Location : RayTarget, FColor::Red);
			}
#endif // ENABLE_DRAW_DEBUG

			Feeler.FramesUntilNextTrace = Feeler.TraceInterval;

			const AActor* HitActor = Hit.GetActor();

			if (bHit)
			{
				// All Camera-channel blockers, including camera volumes, are independent of
				// the character's facing. Rotating the character must not open a camera boundary.
				const float Weight = RayIdx == 0 ? 1.f : (Cast<APawn>(HitActor) ? Feeler.PawnWeight : Feeler.WorldWeight);
				const float NewBlockPct = ReelCameraCollision::WeightedBlockFraction(
					Hit.bStartPenetrating ? 0.f : Hit.Time, BaseRay.Size(), CollisionPushOutDistance, Weight);
				if (RayIdx == 0) HardBlockedPct = NewBlockPct;
				else SoftBlockedPct = FMath::Min(SoftBlockedPct, NewBlockPct);
				Feeler.FramesUntilNextTrace = 0;
#if ENABLE_DRAW_DEBUG
				if (HitActor) DebugActorsHitDuringCameraPenetration.AddUnique(TObjectPtr<const AActor>(HitActor));
#endif
			}
		}
		else
		{
			--Feeler.FramesUntilNextTrace;
		}
	}

	DistBlockedPct = ReelCameraCollision::ResolveArmFraction(DistBlockedPct, HardBlockedPct, SoftBlockedPct,
		DeltaTime, PenetrationBlendInTime, PenetrationBlendOutTime, PenetrationRecoveryHoldTime,
		bResetInterpolation, PenetrationRecoveryHoldRemaining);
	if (DistBlockedPct < (1.f - ZERO_ANIMWEIGHT_THRESH))
	{
		CameraLoc = SafeLoc + (CameraLoc - SafeLoc) * DistBlockedPct;
	}
}

void UReelCameraMode_ThirdPerson::SetTargetCrouchOffset(FVector NewTargetOffset)
{
	if (TargetCrouchOffset.Equals(NewTargetOffset)) return;
	CrouchOffsetBlendPct = 0.0f;
	InitialCrouchOffset = CurrentCrouchOffset;
	TargetCrouchOffset = NewTargetOffset;
}


void UReelCameraMode_ThirdPerson::UpdateCrouchOffset(float DeltaTime)
{
	if (CrouchOffsetBlendPct < 1.0f)
	{
		CrouchOffsetBlendPct = FMath::Min(CrouchOffsetBlendPct + DeltaTime * CrouchOffsetBlendMultiplier, 1.0f);
		CurrentCrouchOffset = FMath::InterpEaseInOut(InitialCrouchOffset, TargetCrouchOffset, CrouchOffsetBlendPct, 1.0f);
	}
	else
	{
		CurrentCrouchOffset = TargetCrouchOffset;
		CrouchOffsetBlendPct = 1.0f;
	}
}

