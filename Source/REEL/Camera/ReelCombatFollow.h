#pragma once

#include "CoreMinimal.h"
#include "Camera/ReelCombatCameraSettings.h"

/** Per-controller presentation history. Never stored on the shared settings asset. */
struct FReelCombatFollow
{
    FVector Pivot = FVector::ZeroVector;
    FVector PreviousAnchor = FVector::ZeroVector;
    FVector Lead = FVector::ZeroVector;
    FVector TargetPan = FVector::ZeroVector;
    float Distance = 0.f;
    bool bInitialized = false;
    enum class EView : uint8 { Free, Tracking };
    EView Mode = EView::Free;
    float TrackingWeight = 0.f;
    float RearTime = 0.f;
    float TravelDistance = 0.f;
    float ActionWeight = 1.f;
    float LastTurnSign = 1.f;
    float DodgeHold = 0.f;
    float Heading = 0.f;
    float OffAxisTime = 0.f;
    float OffAxisSign = 0.f;
    bool bAlignTarget = false;
    TWeakObjectPtr<AActor> ExplicitTarget;
    TWeakObjectPtr<const AActor> FollowPawn;
    bool bFollowBody = false;
    bool bReversing = false;
    float PairOffset = 0.f;
    float PairSide = 0.f;

    // A release, brake or montage ending is not a request to leave the camera
    // halfway through a turn. Only new view input can give up that heading.
    void UpdateIntent(const AActor* Pawn, bool bTravel, bool bAction, bool bManual, bool bAcquire)
    {
        if (FollowPawn.Get()!=Pawn || bAcquire)
        {
            FollowPawn=Pawn;
            RearTime=OffAxisTime=0.f;
            bFollowBody=bAlignTarget=bReversing=false;
            PairSide=0.f;
        }
        if (bManual || bAcquire) bFollowBody=false;
        else if (bTravel || bAction) bFollowBody=true;
    }

    // A transient attack target may fade behind the body. Explicit lock must not.
    float SubjectWeight(float BodyYaw, float TargetYaw, bool bLocked = false) const
    {
        if (bLocked) return 1.f;
        const float Difference = FMath::Abs(FMath::FindDeltaAngleDegrees(BodyYaw,TargetYaw));
        return bFollowBody ? 1.f-FMath::SmoothStep(55.f,100.f,Difference) : 1.f;
    }

    bool HoldDodge(bool bDodge, float Delta, const UReelCombatCameraSettings& S, bool bCounter = false)
    {
        if (bCounter) { DodgeHold=0.f; return false; }
        DodgeHold = bDodge ? S.DodgeDirectionHold : FMath::Max(0.f,DodgeHold-Delta);
        return bDodge || DodgeHold>0.f;
    }

    // Error from the visible target to the nearest safe screen edge, in degrees.
    static float ScreenError(const FVector& Local, float TanH, float Margin)
    {
        if (Local.X <= 1.) return 180.f;
        const float Limit = (1.f - 2.f * Margin) * TanH;
        const float Slope = FMath::Abs(float(Local.Y / Local.X));
        return FMath::RadiansToDegrees(FMath::Max(0.f, FMath::Atan(Slope) - FMath::Atan(Limit)));
    }

    // How far the view can turn away from the target while keeping it inside
    // the horizontal safe zone. The camera orbits the player, not the enemy.
    static float TargetAllowance(float Range, float Arm, float TanH, float Margin)
    {
        const float Cone = FMath::Atan(TanH * (1.f - 2.f * Margin));
        const float Offset = FMath::Asin(FMath::Clamp(Arm * FMath::Sin(Cone) / FMath::Max(1.f, Range), 0.f, 1.f));
        return FMath::RadiansToDegrees(Cone + Offset);
    }

    // A full retreat has no preferred flank. Keep the target in the centre
    // instead of switching between two edge shots as body yaw wraps at 180.
    static float LockOffset(float HeadingYaw, float TargetYaw, float Allowance)
    {
        const float Relative = FMath::FindDeltaAngleDegrees(TargetYaw,HeadingYaw);
        const float Limit = FMath::Clamp(Allowance*.80f,0.f,60.f);
        return FMath::Clamp(Relative,-Limit,Limit) *
            (1.f-FMath::SmoothStep(95.f,155.f,FMath::Abs(Relative)));
    }

    // This bias belongs to the rendered arm only, never to movement or aim.
    void UpdatePairOffset(float Yaw, float TargetYaw, float Range, float Angle,
        float Delta, bool bCompose, bool bKeepSide)
    {
        float Desired=0.f;
        const float Difference=FMath::FindDeltaAngleDegrees(TargetYaw,Yaw);
        const float Limit=FMath::Clamp(Angle,0.f,35.f)*(1.f-FMath::SmoothStep(155.f,360.f,Range));
        if (bCompose && Range>1.f && FMath::Abs(Difference)<Limit)
        {
            if (PairSide==0.f || (!bKeepSide && FMath::Abs(Difference)>8.f))
                PairSide=FMath::Abs(Difference)>2.f ? FMath::Sign(Difference) : LastTurnSign;
            Desired=FMath::Clamp(PairSide*Limit-Difference,-Limit,Limit);
        }
        else if (!bKeepSide) PairSide=0.f;
        PairOffset=FMath::Lerp(PairOffset,Desired,Alpha(Delta,bCompose ? .09f : .12f));
        if (FMath::Abs(PairOffset)<.01f) PairOffset=0.f;
    }

    float UpdateOrbit(float Yaw, float BodyYaw, TOptional<float> TargetYaw, float EdgeError,
        bool bMoving, bool bHold, float Delta, const UReelCombatCameraSettings& S,
        float Allowance = 0.f, bool bAcquire = false, bool bLocked = true, bool bCounter = false)
    {
        Mode = TargetYaw.IsSet() ? EView::Tracking : EView::Free;
        const bool bTracking = Mode == EView::Tracking;
        TrackingWeight = FMath::Lerp(TrackingWeight, bTracking ? 1.f : 0.f, Alpha(Delta, .09f));
        if (bHold)
        {
            OffAxisTime = RearTime = 0.f;
            bAlignTarget = bReversing = false;
            return Yaw;
        }
        // A new intent has to persist briefly. Use the stable capsule heading
        // once locomotion stops, including the recovery after a dodge or attack.
        const bool bLock = bTracking && bLocked;
        const bool bBody = (bMoving || bFollowBody || bCounter) && !bAcquire && S.bLocomotionRearFollow;
        if (bCounter || RearTime<=0.f || FMath::Abs(FMath::FindDeltaAngleDegrees(Heading,BodyYaw))>55.f)
        {
            Heading = BodyYaw;
            RearTime = 0.f;
        }
        Heading = FRotator::NormalizeAxis(Heading+Alpha(Delta,.08f)*FMath::FindDeltaAngleDegrees(Heading,BodyYaw));
        const float RearError = FMath::FindDeltaAngleDegrees(Yaw,Heading);
        RearTime = bBody && (bLock || FMath::Abs(RearError)>S.RearFollowInnerAngle) ? RearTime+Delta : 0.f;
        const float Delay = bLock ? S.StrafeDelay : S.RearDelay;
        // Latch the fast response through key release. Side taps still use RearDelay.
        bReversing = bBody && !bLock && !bCounter &&
            (bReversing ? FMath::Abs(RearError)>32.f : bMoving && FMath::Abs(RearError)>135.f);
        const bool bFast = bReversing || bCounter;
        const float TargetError = bLock ? FMath::FindDeltaAngleDegrees(Yaw,TargetYaw.GetValue()) : 0.f;
        const bool bEdgeRescue = bLock && (EdgeError>.01f ||
            (Allowance>0.f && FMath::Abs(TargetError)>Allowance));
        const float TravelWeight = bFast || bEdgeRescue ? 1.f : FMath::SmoothStep(Delay,Delay+.14f,RearTime);

        float Arc = RearError;
        float Rate = S.MaxDegreesPerSecond;
        float Weight;
        if (bBody)
        {
            bAlignTarget=false;
            OffAxisTime=0.f;
            if (TravelWeight<=0.f) return Yaw;
            if (bLock)
            {
                const float EnemyYaw=TargetYaw.GetValue();
                const float Offset=LockOffset(Heading,EnemyYaw,Allowance);
                Arc=FMath::FindDeltaAngleDegrees(Yaw,EnemyYaw+Offset);
                if (bEdgeRescue && (Arc*TargetError<0.f || FMath::Abs(TargetError)>140.f))
                    Arc=TargetError;
            }
            Rate=FMath::Lerp(Rate,S.RearFastRate,FMath::SmoothStep(35.f,115.f,FMath::Abs(Arc)));
            if (bFast) Rate=bCounter ? S.CounterRate : S.ReversalRate;
            if (bEdgeRescue) Rate=FMath::Max(Rate,S.EdgeTurnRate);
            const float Outer=FMath::Max(S.RearFollowInnerAngle+1.f,S.RearFollowOuterAngle);
            Weight=bFast || bEdgeRescue ? 1.f :
                ActionWeight*TravelWeight*FMath::SmoothStep(S.RearFollowInnerAngle,Outer,FMath::Abs(Arc));
        }
        else if (bTracking && bLocked)
        {
            const float ToEnemy = FMath::FindDeltaAngleDegrees(Yaw,TargetYaw.GetValue());
            const float Side = FMath::Sign(ToEnemy);
            // Retain a useful shot during brief crossings. Re-establish a rear
            // attack view only after the opponent has stayed on the same flank.
            if (Side!=OffAxisSign || FMath::Abs(ToEnemy)<40.f) OffAxisTime=0.f;
            OffAxisSign = Side;
            if (FMath::Abs(ToEnemy)>=40.f) OffAxisTime += Delta;
            if (bAcquire || OffAxisTime>S.CombatDirectionDelay) bAlignTarget=true;
            if (FMath::Abs(ToEnemy)<12.f) bAlignTarget=false;
            const bool bEdge = EdgeError>.01f;
            if (!bEdge && !bAlignTarget) return Yaw;
            const float Margin = bAlignTarget ? 0.f : FMath::Min(.7f*Allowance,.65f*FMath::Abs(ToEnemy));
            Arc = ToEnemy - Side*Margin;
            const float Urgency = FMath::SmoothStep(0.f, 12.f, EdgeError);
            Rate = FMath::Lerp(Rate, S.EdgeTurnRate, Urgency);
            Weight = TrackingWeight * ActionWeight;
        }
        else
        {
            OffAxisTime = 0.f;
            bAlignTarget = false;
            return Yaw;
        }
        if (Weight <= 0.f) return Yaw;
        if (FMath::Abs(Arc) > 178.f) Arc = LastTurnSign * FMath::Abs(Arc);
        else if (FMath::Abs(Arc) > 1.f) LastTurnSign = FMath::Sign(Arc);
        const float Step = FMath::Max(0.f, Rate * Delta);
        const float HalfLife = bFast || bEdgeRescue ? S.FastTurnHalfLife : S.RotationHalfLife;
        return FRotator::NormalizeAxis(Yaw + Weight * FMath::Clamp(Arc * Alpha(Delta, HalfLife), -Step, Step));
    }

    void Reset() { *this = FReelCombatFollow(); }
    static float Alpha(float Delta, float HalfLife)
    {
        return 1.f-FMath::Exp2(-FMath::Max(0.f, Delta)/FMath::Max(.001f, HalfLife));
    }
    // Required arm length for a point in camera-oriented pivot space. Unlike a
    // near/far threshold this remains continuous as a subject crosses the frame.
    static float FitPoint(const FVector& Point, float TanHalfVertical, float Aspect,
        float HalfWidth = .36f, float Top = .16f, float Bottom = .90f)
    {
        const float Horizontal = FMath::Abs(Point.Y)/(2.f*HalfWidth*TanHalfVertical*Aspect);
        const float Vertical = Point.Z >= 0.f ? Point.Z/(TanHalfVertical*(1.f-2.f*Top)) :
            -Point.Z/(TanHalfVertical*(2.f*Bottom-1.f));
        return FMath::Max(Horizontal, Vertical)-Point.X;
    }
    void FollowPivot(const FVector& Desired, const FVector& Anchor, const FRotator& Rotation,
        const FVector& Damping, float Delta, float TeleportDistance, float LateralSlack = 0.f)
    {
        if (!bInitialized || FVector::DistSquared(Anchor, PreviousAnchor)>FMath::Square(TeleportDistance))
        {
            Pivot = Desired;
            Lead = TargetPan = FVector::ZeroVector;
            bInitialized = true;
        }
        else
        {
            // Depth and height follow immediately. Only allow bounded side travel during actions.
            const FVector Travel = Anchor - PreviousAnchor;
            Pivot += Travel;
            FVector Offset = Rotation.UnrotateVector(Desired-Pivot);
            if (LateralSlack > 0.f)
            {
                const double Side = Offset.Y + Rotation.UnrotateVector(Travel).Y;
                Offset.Y = FMath::Clamp(Side, -double(LateralSlack), double(LateralSlack));
                Pivot = Desired - Rotation.RotateVector(Offset);
            }
            // Recovered damping semantics: each axis leaves 1% after its time.
            for (int32 Axis=0; Axis<3; ++Axis)
                Offset[Axis] *= 1.f-FMath::Exp(-4.605170186f*FMath::Max(0.f,Delta)/FMath::Max(.001f,Damping[Axis]));
            Pivot += Rotation.RotateVector(Offset);
        }
        PreviousAnchor = Anchor;
    }
};
