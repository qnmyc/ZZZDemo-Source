#include "PartyCombat/ReelPartyPlacement.h"

bool FReelPartyPlacement::FindBehind(const FVector& Anchor, float ViewYaw, float Distance, float Radius,
    TFunctionRef<bool(FVector&)> Validate, FVector& OutLocation, bool bAvoidCameraRay)
{
    if (Anchor.ContainsNaN() || !FMath::IsFinite(ViewYaw) || !FMath::IsFinite(Distance) ||
        !FMath::IsFinite(Radius) || Distance <= 0.f || Radius <= 0.f) return false;
    const FRotator Facing(0.f, ViewYaw, 0.f);
    for (const float Scale : {1.f, .66f, .33f})
    {
        for (const float Side : {0.f, -1.f, 1.f})
        {
            if (bAvoidCameraRay && Side==0.f) continue;
            const float SideDistance = bAvoidCameraRay ? FMath::Max(Radius*4.f,Distance*Scale*.75f) : Radius;
            FVector Point = Anchor + Facing.RotateVector(FVector(-Distance*Scale, SideDistance*Side, 0.f));
            if (Validate(Point) && !Point.ContainsNaN())
            {
                OutLocation = Point;
                return true;
            }
        }
    }
    return false;
}

bool FReelPartyPlacement::Find(const FTransform& Origin, float PreviousHalfHeight, float IncomingHalfHeight,
    float CapsuleRadius, TFunctionRef<bool(FVector&)> Validate, FTransform& OutTransform)
{
    if (Origin.ContainsNaN() || PreviousHalfHeight <= 0.f || IncomingHalfHeight <= 0.f || CapsuleRadius <= 0.f) return false;
    const FVector Center = Origin.GetLocation() + FVector(0, 0, IncomingHalfHeight - PreviousHalfHeight);
    // Start at the same footprint: repeated switches must never accumulate a lateral offset.
    for (int32 Ring = 0; Ring <= 2; ++Ring)
        for (int32 Direction = 0; Direction < (Ring == 0 ? 1 : 8); ++Direction)
        {
            const double Angle = Direction * UE_DOUBLE_PI / 4.;
            FVector Point = Center + Origin.GetRotation().RotateVector(
                FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.) * Ring * CapsuleRadius);
            if (Validate(Point) && !Point.ContainsNaN())
            {
                OutTransform = FTransform(Origin.GetRotation(), Point, FVector::OneVector);
                return true;
            }
        }
    return false;
}
