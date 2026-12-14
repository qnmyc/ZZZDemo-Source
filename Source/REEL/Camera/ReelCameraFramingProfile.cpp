#include "Camera/ReelCameraFramingProfile.h"

float FReelCameraSelectionLensRuntime::VerticalToHorizontal(float VerticalFOV, float AspectRatio)
{
    const float HalfVertical = FMath::DegreesToRadians(FMath::Clamp(VerticalFOV, 5.f, 170.f) * .5f);
    return FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(HalfVertical) * FMath::Max(.01f, AspectRatio)));
}

float FReelCameraSelectionLensRuntime::HorizontalToVertical(float HorizontalFOV, float AspectRatio)
{
    const float HalfHorizontal = FMath::DegreesToRadians(FMath::Clamp(HorizontalFOV, 5.f, 170.f) * .5f);
    return FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(HalfHorizontal) / FMath::Max(.01f, AspectRatio)));
}

void FReelCameraSelectionLensRuntime::UpdateWeight(double RealSeconds)
{
    const float Alpha = Blend.Seconds > 0.f ? FMath::Clamp(float((RealSeconds - StartSeconds) / Blend.Seconds), 0.f, 1.f) : 1.f;
    Weight = FMath::Lerp(FromWeight, TargetWeight, Blend.Evaluate(Alpha));
}

float FReelCameraSelectionLensRuntime::Evaluate(const UReelCameraFramingProfile* Profile,
    bool bSelecting, double RealSeconds, float BaseHorizontalFOV, float ProjectionAspectRatio)
{
    if (!Profile || !Profile->SelectionLens.bEnabled)
    {
        Reset();
        return BaseHorizontalFOV;
    }
    // A new profile or a reset world clock invalidates the old blend. A long
    // frame must still complete the transition, not replay its entry from zero.
    if (ActiveProfile.Get() != Profile || RealSeconds < LastSeconds)
    {
        Reset();
        ActiveProfile = Profile;
    }
    UpdateWeight(RealSeconds);
    if (bSelecting != bRequested)
    {
        bRequested = bSelecting;
        FromWeight = Weight;
        TargetWeight = bSelecting ? 1.f : 0.f;
        Blend = bSelecting ? Profile->SelectionLens.BlendIn : Profile->SelectionLens.BlendOut;
        StartSeconds = RealSeconds;
        UpdateWeight(RealSeconds);
    }
    LastSeconds = RealSeconds;
    if (Weight <= 0.f)
    {
        return BaseHorizontalFOV;
    }
    // Blend source lens angles vertically, then encode UE's horizontal FOV.
    // The underlying mode's live lens remains the return destination.
    const float BaseVertical = HorizontalToVertical(BaseHorizontalFOV, ProjectionAspectRatio);
    const float Vertical = FMath::Lerp(BaseVertical, Profile->SelectionLens.VerticalFieldOfView, Weight);
    return VerticalToHorizontal(Vertical, ProjectionAspectRatio);
}

bool UReelCameraFramingProfile::SetSelectionLensCurve(bool bEntering, const TArray<FVector4>& Keys)
{
    for (const FVector4& Key : Keys)
    {
        if (Key.ContainsNaN()) return false;
    }
    auto* Curve = (bEntering ? SelectionLens.BlendIn : SelectionLens.BlendOut).CustomCurve.GetRichCurve();
    Curve->Reset();
    for (const FVector4& Key : Keys)
    {
        const auto Handle = Curve->AddKey(Key.X, Key.Y);
        auto& Entry = Curve->GetKey(Handle);
        Entry.InterpMode = RCIM_Cubic;
        Entry.TangentMode = RCTM_Break;
        Entry.ArriveTangent = Key.Z;
        Entry.LeaveTangent = Key.W;
    }
    return true;
}

TArray<FVector4> UReelCameraFramingProfile::GetSelectionLensCurveKeys(bool bEntering) const
{
    TArray<FVector4> Result;
    const auto* Curve = (bEntering ? SelectionLens.BlendIn : SelectionLens.BlendOut).CustomCurve.GetRichCurveConst();
    for (const auto& Key : Curve->GetConstRefOfKeys())
    {
        Result.Emplace(Key.Time, Key.Value, Key.ArriveTangent, Key.LeaveTangent);
    }
    return Result;
}

float FReelCameraFollowRuntime::Damp(float Displacement, float DampingSeconds, float DeltaSeconds)
{
    // Cinemachine 2.9 Damper.Damp semantics (Predictor.cs): time to 1% residual.
    // This exponential response is not UE's FInterpTo speed parameter.
    constexpr float Epsilon = .0001f;
    if (DampingSeconds < Epsilon || FMath::Abs(Displacement) < Epsilon)
    {
        return Displacement;
    }
    if (DeltaSeconds < Epsilon)
    {
        return 0.f;
    }
    return Displacement * (1.f - FMath::Exp(-4.605170186f * DeltaSeconds / DampingSeconds));
}

FVector FReelCameraFollowRuntime::Update(const FVector& Pivot, const FRotator& Rotation,
    float DeltaSeconds, const FReelCameraFollowSettings& Settings)
{
    const bool bDiscontinuous = Settings.TeleportResetDistance > 0.f &&
        FVector::DistSquared(Pivot, PreviousPivot) > FMath::Square(Settings.TeleportResetDistance);
    if (!bInitialized || !Settings.bEnabled || DeltaSeconds < 0.f || bDiscontinuous)
    {
        SmoothedPivot = Pivot;
        bInitialized = Settings.bEnabled;
    }
    else
    {
        FVector LocalDelta = Rotation.UnrotateVector(Pivot - SmoothedPivot);
        for (int32 Axis = 0; Axis < 3; ++Axis)
        {
            LocalDelta[Axis] = Damp(LocalDelta[Axis], Settings.PositionDamping[Axis], DeltaSeconds);
        }
        SmoothedPivot += Rotation.RotateVector(LocalDelta);
    }
    PreviousPivot = Pivot;
    return SmoothedPivot;
}

bool UReelCameraFramingProfile::SetBlendCurve(int32 Index, const TArray<FVector4>& Keys)
{
    if (!Blends.IsValidIndex(Index)) return false;
    auto* Curve = Blends[Index].CustomCurve.GetRichCurve();
    Curve->Reset();
    for (const FVector4& Key : Keys)
    {
        if (Key.ContainsNaN()) return false;
        const auto Handle = Curve->AddKey(Key.X, Key.Y);
        auto& Entry = Curve->GetKey(Handle);
        Entry.InterpMode = RCIM_Cubic;
        Entry.TangentMode = RCTM_Break;
        Entry.ArriveTangent = Key.Z;
        Entry.LeaveTangent = Key.W;
    }
    return true;
}

TArray<FVector4> UReelCameraFramingProfile::GetBlendCurveKeys(int32 Index) const
{
    TArray<FVector4> Result;
    if (Blends.IsValidIndex(Index))
    {
        for (const auto& Key : Blends[Index].CustomCurve.GetRichCurveConst()->GetConstRefOfKeys())
        {
            Result.Emplace(Key.Time, Key.Value, Key.ArriveTangent, Key.LeaveTangent);
        }
    }
    return Result;
}

float FReelCameraBlendRule::Evaluate(float Alpha) const
{
    const float T = FMath::Clamp(Alpha, 0.f, 1.f);
    if (Style == EReelSourceCameraBlend::Cut || T >= 1.f) return 1.f;
    // Cinemachine 2.x standard curves are cubic Hermite curves. The source's
    // EaseIn/EaseOut labels are not interchangeable with Lyra's power curves.
    float StartSlope = 0.f;
    float EndSlope = 0.f;
    switch (Style)
    {
    case EReelSourceCameraBlend::Custom:
        return FMath::Clamp(CustomCurve.GetRichCurveConst()->Eval(T, T), 0.f, 1.f);
    case EReelSourceCameraBlend::Linear: return T;
    case EReelSourceCameraBlend::EaseIn: StartSlope = 1.4f; break;
    case EReelSourceCameraBlend::EaseOut: EndSlope = 1.4f; break;
    case EReelSourceCameraBlend::HardIn: EndSlope = 3.f; break;
    case EReelSourceCameraBlend::HardOut: StartSlope = 3.f; break;
    default: break;
    }
    return FMath::Clamp(FMath::CubicInterp(0.f, StartSlope, 1.f, EndSlope, T), 0.f, 1.f);
}

const FReelCameraFramingState* UReelCameraFramingProfile::FindState(FName Name) const
{
    return States.FindByPredicate([Name](const auto& State) { return State.SourceName == Name; });
}

const FReelCameraBlendRule* UReelCameraFramingProfile::FindBlend(FName From, FName To) const
{
    // Preserve source array order and its first-match wildcard precedence.
    // In particular, duplicate ANY->AtkOrbit entries must not be deduplicated.
    static const FName Any(TEXT("**ANY CAMERA**"));
    const FReelCameraBlendRule* AnyTo = nullptr;
    const FReelCameraBlendRule* FromAny = nullptr;
    const FReelCameraBlendRule* Fallback = nullptr;
    for (const auto& Rule : Blends)
    {
        if (Rule.From == From && Rule.To == To) return &Rule;
        if (Rule.From == Any)
        {
            if (!To.IsNone() && Rule.To == To && !AnyTo) AnyTo = &Rule;
            else if (Rule.To == Any) Fallback = &Rule;
        }
        else if (!From.IsNone() && Rule.From == From && Rule.To == Any && !FromAny)
        {
            FromAny = &Rule;
        }
    }
    return AnyTo ? AnyTo : (FromAny ? FromAny : Fallback);
}

void FReelCameraFramingRuntime::Reset()
{
    *this = FReelCameraFramingRuntime();
}

void FReelCameraFramingRuntime::ApplyTo(FVector& ViewLocation, const FRotator& ViewRotation, float& ViewFOV) const
{
    // The caller supplies this frame's follow view; never cache its world position.
    ViewLocation += ViewRotation.RotateVector(Offset);
    ViewFOV = FMath::Clamp(ViewFOV + FOVOffset, 5.f, 170.f);
}

void FReelCameraFramingRuntime::Transition(const UReelCameraFramingProfile* Profile, FName State)
{
    const auto* Framing = Profile ? Profile->FindState(State) : nullptr;
    if (!Framing || StateName == State) return;
    FromOffset = Offset;
    FromFOVOffset = FOVOffset;
    TargetOffset = Framing->LocalOffset;
    TargetFOVOffset = Framing->HorizontalFOVOffset;
    const auto* Rule = Profile->FindBlend(StateName, State);
    Blend = Rule ? *Rule : FReelCameraBlendRule();
    StateName = State;
    Elapsed = 0.f;
}

void FReelCameraFramingRuntime::Request(const UReelCameraFramingProfile* Profile, FName State, const UObject* Owner, uint32 Generation)
{
    if (!Profile || !Profile->FindState(State) || !IsValid(Owner)) return;
    if (ActiveProfile.Get() != Profile)
    {
        Reset();
        ActiveProfile = Profile;
    }
    RequestOwner = Owner;
    RequestGeneration = Generation;
    bHasRequest = true;
    Transition(Profile, State);
}

void FReelCameraFramingRuntime::Release(const UReelCameraFramingProfile* Profile, const UObject* Owner, uint32 Generation)
{
    // Mirrors Lyra's owning-spec check: an outgoing ability cannot clear a new shot.
    if (!bHasRequest || RequestOwner.Get() != Owner || RequestGeneration != Generation) return;
    RequestOwner.Reset();
    bHasRequest = false;
    Transition(Profile, Profile ? Profile->DefaultState : NAME_None);
}

void FReelCameraFramingRuntime::Update(const UReelCameraFramingProfile* Profile, float DeltaSeconds)
{
    if (!Profile)
    {
        Reset();
        return;
    }
    if (ActiveProfile.Get() != Profile)
    {
        Reset();
        ActiveProfile = Profile;
    }
    if (bHasRequest && !RequestOwner.IsValid())
    {
        bHasRequest = false;
        Transition(Profile, Profile->DefaultState);
    }
    if (StateName.IsNone()) Transition(Profile, Profile->DefaultState);
    Elapsed += FMath::Max(0.f, DeltaSeconds);
    const float Alpha = Blend.Evaluate(Blend.Seconds > 0.f ? Elapsed / Blend.Seconds : 1.f);
    Offset = FMath::Lerp(FromOffset, TargetOffset, Alpha);
    FOVOffset = FMath::Lerp(FromFOVOffset, TargetFOVOffset, Alpha);
}
