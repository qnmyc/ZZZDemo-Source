#include "Camera/ReelCombatFeedbackComponent.h"
#include "Camera/ReelCombatCameraSettings.h"
#include "Camera/ReelCombatComposition.h"
#include "Camera/ReelParryFraming.h"
#include "Camera/ReelCombatTimeSubsystem.h"
#include "Camera/ReelCameraFramingProfile.h"
#include "Camera/ReelCameraMode.h"
#include "NativeGameplayTags.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "PartyCombat/ReelTrainingEnemy.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelPartyComponent.h"
#include "Player/ReelGASPlayerController.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ReelCombatFeedback, "Message.Combat.ConfirmedFeedback");
UReelCombatFeedbackComponent::UReelCombatFeedbackComponent() { PrimaryComponentTick.bCanEverTick = false; }
const UReelCombatCameraSettings* UReelCombatFeedbackComponent::GetSettings() const
{
    return Settings ? Settings.Get() : GetDefault<UReelCombatCameraSettings>();
}
UReelCombatFeedbackComponent* UReelCombatFeedbackComponent::Find(const AActor* Actor)
{
    return Actor ? Actor->FindComponentByClass<UReelCombatFeedbackComponent>() : nullptr;
}
void UReelCombatFeedbackComponent::BeginPlay()
{
    Super::BeginPlay();
    if (const auto* PC = Cast<APlayerController>(GetOwner()); PC && PC->IsLocalController())
        Listener = UGameplayMessageSubsystem::Get(this).RegisterListener<FReelCombatFeedbackMessage>(TAG_ReelCombatFeedback, this, &ThisClass::Receive);
}
void UReelCombatFeedbackComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    Listener.Unregister(); ResetFeedback(); Super::EndPlay(Reason);
}
void UReelCombatFeedbackComponent::Publish(const FReelCombatFeedbackMessage& M)
{
    if (!IsValid(M.Source)) return;
    // Defense timing arrives separately, stamped by the server. A delayed
    // presentation RPC must never restart the halt or erase another hit.
    if (M.Kind == EReelCombatFeedback::Hit || M.Kind == EReelCombatFeedback::HeavyHit)
    {
        auto* Time = M.Source->GetWorld()->GetSubsystem<UReelCombatTimeSubsystem>();
        const auto* S = Find(M.Player) ? Find(M.Player)->GetSettings() : GetDefault<UReelCombatCameraSettings>();
        const float DefaultStop = M.Kind == EReelCombatFeedback::HeavyHit ? S->HeavyHitStop : S->AttackerHitStop;
        const float SourceStop=M.AttackerHitStop>=0.f ? M.AttackerHitStop : DefaultStop;
        Time->Pulse(M.Source, TEXT("HitStop"), .001f, SourceStop);
        Time->Pulse(M.Target, TEXT("HitStop"), .001f, M.VictimHitStop>=0.f ? M.VictimHitStop : M.Kind == EReelCombatFeedback::Hit ? S->VictimHitStop : DefaultStop);
    }
    // RPC brings the confirmed event to each process; the message router itself is local.
    if (M.Source->GetNetMode() != NM_DedicatedServer)
        UGameplayMessageSubsystem::Get(M.Source).BroadcastMessage(TAG_ReelCombatFeedback, M);
}
void UReelCombatFeedbackComponent::Receive(FGameplayTag, const FReelCombatFeedbackMessage& M)
{
    if (M.Player != GetOwner() || !M.Player || !IsValid(M.Source)) return;
    // A server-confirmed parry can arrive just before the possession update.
    // Retain it for its source Pawn; ApplyView only displays the controlled source.
    if (M.Kind != EReelCombatFeedback::Parry && M.Kind != EReelCombatFeedback::EvasiveAssist && M.Player->GetPawn() != M.Source) return;
    const FString Key = FString::Printf(TEXT("%u:%u:%d:%u:%d"), GetTypeHash(M.Source), M.Action, M.Phase, M.HitSerial, int32(M.Kind));
    if (RecentEvents.Contains(Key)) return;
    RecentEvents.Add(Key);
    if (RecentEvents.Num() > 64) RecentEvents.RemoveAt(0);
    const double Now = GetWorld()->GetTimeSeconds();
    if (M.Kind==EReelCombatFeedback::EvasiveAssist)
    {
        EvasiveUntil=Now+2.5; EvasiveSource=M.Source;
        FollowTarget=M.Target; FocusUntil=EvasiveUntil;
        return;
    }
    if (M.Kind != EReelCombatFeedback::Parry)
    {
        ImpactAt = Now;
        ImpactKind = M.Kind;
    }
    if (M.Kind == EReelCombatFeedback::Parry && IsValid(M.Target))
    {
        PendingSource = M.Source;
        PendingTarget = M.Target;
        PendingContactYaw = M.ContactYaw;
        PendingUntil = GetWorld()->GetRealTimeSeconds() + GetSettings()->ParryPossessionGrace;
    }
}

void UReelCombatFeedbackComponent::StartParry(APlayerController* PC)
{
    const auto* S = GetSettings();
    ParrySource = PendingSource;
    ParryTarget = PendingTarget;
    PendingSource.Reset();
    PendingTarget.Reset();
    const bool bRepeat = PreviousParryEnemy == ParryTarget && ParrySide != 0 &&
        GetWorld()->GetTimeSeconds()-ParryAt < 1.8 &&
        FMath::Abs(FMath::FindDeltaAngleDegrees(ParryAxis,PendingContactYaw)) < 75.f;
    PreviousParryEnemy = ParryTarget;
    ParryAxis = PendingContactYaw;
    ParryAt = GetWorld()->GetTimeSeconds();
    ParryPresentation.Start(ParryAt);
    EvadePawn.Reset();
    FollowTarget = ParryTarget;
    FocusUntil = ParryAt + S->ParryBlendIn + S->ParryHold + S->ParryBlendOut + S->FocusHoldSeconds;

    // Snapshot the last displayed view, including any previous parry. Only the
    // entrance uses the snapshot. The exit blends to the live follow camera.
    ShotFromFOV = 0.f;
    if (PC->PlayerCameraManager)
    {
        const FMinimalViewInfo& Previous = PC->PlayerCameraManager->GetCameraCacheView();
        ShotFromLocation = Previous.Location;
        ShotFromRotation = Previous.Rotation;
        ShotFromFOV = Previous.FOV;
    }
    const FVector Source = ParrySource->GetActorLocation();
    const FVector Pair = ParryTarget->GetActorLocation() - Source;
    const FVector FromCamera = Source - ShotFromLocation;
    const float FromYaw = ShotFromFOV>0.f && FromCamera.SizeSquared2D()>1. ?
        FromCamera.Rotation().Yaw : PC->GetControlRotation().Yaw;
    // The incoming pawn can enter on the same flank for both shots. Use
    // the enemy's position in the view before possession changed.
    const double SinceSwitch=ParryAt-HandoffAt;
    const bool bFresh=SinceSwitch>=0. && SinceSwitch<1.5 && HandoffPawn.Get()!=PC->GetPawn();
    ParryOutgoing=bFresh ? HandoffPawn.Get() : nullptr;
    const FVector OldView=(bFresh ? HandoffRotation : ShotFromRotation).UnrotateVector(
        ParryTarget->GetActorLocation()-(bFresh ? HandoffLocation : ShotFromLocation));
    const int Preferred=bFresh || ShotFromFOV>0.f ?
        FReelParryFraming::ScreenSide(OldView.X,OldView.Y) : 0;
    const float PairYaw=Pair.SizeSquared2D()>1. ? float(Pair.Rotation().Yaw) : ParryAxis;
    // A fixed rear three-quarter angle keeps recoil from changing the silhouette.
    const float Angle=S->ParryRearAngle;
    if (!bRepeat)
        ParrySide=FReelParryFraming::ChooseSide(FromYaw,ParryAxis,PairYaw,Angle,ParrySide,Preferred);
    const float ParryOrbit=FReelParryFraming::OrbitYaw(ParryAxis,ParrySide,Angle);
    FollowRuntime.PairSide=float(ParrySide);
    const auto* Fighter = Cast<AReelPartyCharacter>(ParrySource.Get());
    const auto* Member = Fighter ? Fighter->GetMember() : nullptr;
    const FName MemberId = Member && Member->Definition ? Member->Definition->MemberId : NAME_None;
    const FVector2D* GroundAnchor = S->ParryGroundAnchors.Find(MemberId);
    const float Half = Fighter ? Fighter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
    const FVector Contact = Pair.GetSafeNormal2D()*FMath::Clamp(Pair.Size2D()*.5,40.,150.);
    ParryImpactPoint = Source + Contact + FVector(0,0,35);
    const float TanV = FMath::Tan(FMath::DegreesToRadians(S->ParryVerticalFOV)*.5f);
    int32 W=0,H=0;
    PC->GetViewportSize(W,H);
    const auto* Player = PC->GetLocalPlayer();
    const float Width = W*(Player ? Player->Size.X : 1.f);
    const float HeightPixels = H*(Player ? Player->Size.Y : 1.f);
    const float Aspect = HeightPixels>0 && Width>0 ? Width/HeightPixels : 16.f/9.f;
    const float BodyFit = Half/FMath::Max(.01f,TanV*S->ParryScreenHeight);
    const auto* Opponent = Cast<ACharacter>(ParryTarget.Get());
    const float Radius = Opponent ? Opponent->GetCapsuleComponent()->GetScaledCapsuleRadius() : 40.f;
    const float Height = Opponent ? Opponent->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : Half;
    // A tall boss can extend out of frame. Fit the contact area from the
    // ground up so the centre of its oversized capsule cannot drive a zoom-out.
    const FRotator Orbit(S->ParryShotPitch,ParryOrbit,-ParrySide*S->ParryShotRoll);
    const FVector Enemy = Orbit.UnrotateVector(Pair-FVector(0,0,FMath::Max(0.f,Height-Half*1.25f)));
    const FVector Extent(0, FMath::Min(Radius,Half), FMath::Min(Height*.65f,Half));
    const float PairFit = FMath::Max(
        FReelCombatFollow::FitPoint(Enemy+Extent,TanV,Aspect,.39f),
        FReelCombatFollow::FitPoint(Enemy-Extent,TanV,Aspect,.39f));
    const float Depth = FMath::Min(S->MaximumFitDistance,FMath::Max3(S->ParryShotDistance,BodyFit,PairFit));
    ParryShotOffset = FReelParryFraming::PlaceLens(ParryOrbit, ParrySide,
        GroundAnchor ? *GroundAnchor : FVector2D(.44,.775), S->ParryShotPitch, S->ParryShotRoll,
        Half, Depth, TanV, Aspect, ParryShotRotation);
    ParryShotDistance = ParryShotOffset.Size();
    UE_LOG(LogTemp, Log, TEXT("ParryView fighter=%s member=%s side=%d arm=%.1f rear=%.1f pitch=%.1f roll=%.1f height=%.1f hold=%.3f"),
        *GetNameSafe(ParrySource.Get()), *MemberId.ToString(), ParrySide, ParryShotDistance, Angle,
        ParryShotRotation.Pitch, ParryShotRotation.Roll, Half+ParryShotOffset.Z, S->ParryHold);
}

void UReelCombatFeedbackComponent::NotifyPerfectDodge(const APawn* Pawn)
{
    // Owner-only confirmed presentation. Never publish a hit or apply hit stop.
    EvadePawn = Pawn;
    EvadeAt = GetWorld()->GetRealTimeSeconds();
    CounterAt = -100.;
}

void UReelCombatFeedbackComponent::UpdatePresentation(const APawn* Pawn, bool bCounter, bool bExclusive)
{
    auto* PC = Cast<APlayerController>(GetOwner());
    if (!PC || PC->GetPawn()!=Pawn) return;
    const double Now = GetWorld()->GetRealTimeSeconds();
    if (bExclusive || Now>PendingUntil || !PendingTarget.IsValid())
    {
        PendingSource.Reset();
        PendingTarget.Reset();
    }
    else if (PendingSource.Get()==Pawn) StartParry(PC);

    if (bExclusive || ParrySource.Get()!=Pawn)
    {
        ParryPresentation.Reset();
        ParrySource.Reset();
        ParryTarget.Reset();
    }
    if (bExclusive || EvadePawn.Get()!=Pawn || GetParryWeight()>0.f) EvadePawn.Reset();
    if (bCounter && EvadePawn.IsValid() && CounterAt<EvadeAt) CounterAt=Now;
}

float UReelCombatFeedbackComponent::PerfectDodgeWeight() const
{
    const auto* PC = Cast<APlayerController>(GetOwner());
    if (!EvadePawn.IsValid() || !PC || PC->GetPawn()!=EvadePawn.Get()) return 0.f;
    const double Now = GetWorld()->GetRealTimeSeconds();
    const auto* S = GetSettings();
    const float Exit = CounterAt<EvadeAt ? 1.f : 1.f-FMath::SmoothStep(0.f,.12f,float(Now-CounterAt));
    return Exit*Envelope(float(Now-EvadeAt),S->EvadeStretchSeconds,0.f,S->EvadeRecoverSeconds);
}

float UReelCombatFeedbackComponent::Envelope(float Age, float In, float Hold, float Out)
{
    if (Age < 0.f) return 0.f;
    if (Age < In) return FMath::SmoothStep(0.f, 1.f, Age/FMath::Max(.001f, In));
    if (Age < In+Hold) return 1.f;
    return 1.f-FMath::SmoothStep(0.f, 1.f, (Age-In-Hold)/FMath::Max(.001f, Out));
}
float UReelCombatFeedbackComponent::GetParryWeight() const
{
    const auto* PC = Cast<APlayerController>(GetOwner());
    if (!PC || PC->GetPawn()!=ParrySource.Get() || !ParryTarget.IsValid()) return 0.f;
    return ParryPresentation.Sample(GetWorld()->GetTimeSeconds(),*GetSettings()).Shot;
}
bool UReelCombatFeedbackComponent::GetParryReturnYaw(float& OutYaw) const
{
    if (!ParrySource.IsValid() || !ParryTarget.IsValid()) return false;
    const double Age = GetWorld()->GetTimeSeconds()-ParryAt;
    if (Age < 0. || (Age > 0. && GetParryWeight()<=0.f)) return false;
    OutYaw = ParryAxis;
    return true;
}
void UReelCombatFeedbackComponent::CollectHandoffOccluders(const FVector& ViewLocation, TArray<AActor*,TInlineAllocator<3>>& Out)
{
    const auto* PC = Cast<APlayerController>(GetOwner());
    const auto* Incoming = PC ? Cast<AReelPartyCharacter>(PC->GetPawn()) : nullptr;
    if (!Incoming) { HiddenRetreats.Reset(); return; }
    const bool bParry = Incoming==ParrySource.Get() && GetParryWeight()>.01f && ParryTarget.IsValid();
    const auto* Party = Incoming->GetMember() ? Incoming->GetMember()->GetParty() : nullptr;
    TArray<TWeakObjectPtr<APawn>,TInlineAllocator<3>> Retiring;
    auto Inspect = [&](AReelPartyCharacter* Other)
    {
        if (!IsValid(Other) || Other==Incoming || Other->IsActorBeingDestroyed()) return;
        const auto* Member = Other->GetMember();
        const bool bRetiring = Member && Member->Presence==EReelMemberPresence::Retiring;
        const auto* Capsule = Other->GetCapsuleComponent();
        const FVector Center = Other->GetActorLocation();
        const double Half = Capsule->GetScaledCapsuleHalfHeight();
        const double Radius = Capsule->GetScaledCapsuleRadius()+26.;
        const FVector Delta = Incoming->GetActorLocation()-Center;
        const bool bOverlap = FMath::Abs(Delta.Z)<Half &&
            Delta.Size2D()<Radius+Incoming->GetCapsuleComponent()->GetScaledCapsuleRadius();
        const auto Blocks = [&](const FVector& Subject)
        {
            const FVector Ray = Subject-ViewLocation;
            const double T = FVector::DotProduct(Center-ViewLocation,Ray)/FMath::Max(1.,Ray.SizeSquared());
            if (T<=0. || T>=1.) return false;
            const FVector Offset = Center-(ViewLocation+Ray*T);
            return FMath::Abs(Offset.Z)<Half && Offset.SizeSquared2D()<Radius*Radius;
        };
        // A retiring pawn that cleared the lens must not pop back into view.
        // Still-attacking outgoing pawns are only culled while actually blocking.
        if ((bRetiring && HiddenRetreats.Contains(Other)) || bOverlap || Blocks(Incoming->GetActorLocation()) ||
            (bParry && (Blocks(ParryTarget->GetActorLocation()) || Blocks(ParryImpactPoint))))
        {
            Out.AddUnique(Other);
            if (bRetiring) Retiring.AddUnique(Other);
        }
    };
    if (bParry || GetWorld()->GetTimeSeconds()-HandoffAt<.45)
        Inspect(Cast<AReelPartyCharacter>(bParry ? ParryOutgoing.Get() : HandoffPawn.Get()));
    if (Party)
        for (const auto& Member : Party->Members)
            if (Member && (Member->Presence==EReelMemberPresence::Retiring ||
                           Member->Presence==EReelMemberPresence::Outgoing))
                Inspect(Member->Avatar.Get());
    HiddenRetreats = MoveTemp(Retiring);
}

void UReelCombatFeedbackComponent::ApplyView(FReelCameraModeView& View, float Aspect, bool bSelecting)
{
    const auto* S = GetSettings();
    const auto* LocalPC=Cast<APlayerController>(GetOwner());
    if (!bSelecting && LocalPC && LocalPC->GetPawn()==EvasiveSource.Get())
    {
        // Avatar_Common_EvadeAid_CamZoom_01: 70 vertical degrees, .25/.5/1.5 seconds.
        const float Weight=Envelope(GetWorld()->GetTimeSeconds()-(EvasiveUntil-2.5),.25f,.5f,1.5f);
        View.FieldOfView=FMath::Lerp(View.FieldOfView,FReelCameraSelectionLensRuntime::VerticalToHorizontal(70.f,Aspect),Weight);
    }
    const auto ParrySample = ParryPresentation.Sample(GetWorld()->GetTimeSeconds(),*S);
    const float Parry = GetParryWeight();
    // Selection lens is applied later and owns its FOV. Do not fight it with parry offsets.
    const bool bFirstFrame = LocalPC && LocalPC->GetPawn()==ParrySource.Get() &&
        ParryPresentation.GetStartedAt()==GetWorld()->GetTimeSeconds();
    if (!bSelecting && (Parry>0.f || bFirstFrame) && ParrySource.IsValid() && ParryTarget.IsValid())
    {
        // Follow translation only. Re-aiming at the moving contact each frame
        // would change lens elevation as soon as the defender recoils.
        const FVector Body = ParrySource->GetActorLocation();
        const bool bEntering = ShotFromFOV>0.f && GetWorld()->GetTimeSeconds()-ParryAt<S->ParryBlendIn;
        // A straight crossfade from a front view can run through the capsule.
        // Interpolate the arm around the body on both entrance and release.
        const FVector From = (bEntering ? ShotFromLocation : View.Location) - Body;
        const FQuat Arm = FQuat::Slerp(From.Rotation().Quaternion(),ParryShotOffset.Rotation().Quaternion(),Parry);
        View.Location = Body + Arm.GetForwardVector()*FMath::Lerp(From.Size(),double(ParryShotDistance),Parry);
        const FRotator Lens(ParryShotRotation.Pitch,ParryShotRotation.Yaw,0.f);
        View.Rotation = FQuat::Slerp((bEntering ? ShotFromRotation : View.Rotation).Quaternion(),Lens.Quaternion(),Parry).Rotator();
        View.FieldOfView = FMath::Lerp(bEntering ? ShotFromFOV : View.FieldOfView,
            FReelCameraSelectionLensRuntime::VerticalToHorizontal(S->ParryVerticalFOV, Aspect), Parry);
        View.Rotation.Pitch += ParrySample.Pitch;
        View.Rotation.Yaw += ParrySample.Yaw;
        View.Rotation.Roll -= ParrySide*ParrySample.Roll;
        View.Location += View.Rotation.RotateVector(FVector(0,ParrySample.Lateral,0));
        // Ordinary hits cannot replace the stronger confirmed parry presentation.
        return;
    }
    if (!bSelecting) View.Location.Z -= S->EvadeDropCm*PerfectDodgeWeight();
    const float Age = GetWorld()->GetTimeSeconds()-ImpactAt;
    const float ShakeDuration = S->ShakeSeconds;
    if (bSelecting || Age < 0.f || Age >= ShakeDuration) return;
    const bool bHeavy = ImpactKind != EReelCombatFeedback::Hit;
    const float Frequency = bHeavy ? S->HeavyFrequency : S->HitFrequency;
    const float Amplitude = bHeavy ? S->HeavyShakeDegrees : S->HitShakeDegrees;
    const float Decay = FMath::Square(1.f-Age/FMath::Max(.001f, ShakeDuration));
    View.Rotation.Pitch += FMath::Sin(Age*Frequency*2.f*PI)*Amplitude*Decay;
    View.Rotation.Yaw += FMath::Sin(Age*Frequency*2.f*PI*1.37f)*Amplitude*.6f*Decay;
    // Never feed the shake back into ControlRotation or gameplay aim.
}
void UReelCombatFeedbackComponent::ApplyPostProcess(FMinimalViewInfo& View, float SelectionWeight)
{
    const auto* S = GetSettings();
    const float Age = GetWorld()->GetTimeSeconds()-ImpactAt;
    const float ImpactBlur = ImpactKind == EReelCombatFeedback::Hit ? 0.f :
        S->HeavyBlur*Envelope(Age, .025f, .025f, .2f);
    const bool bParrying = GetParryWeight()>0.f;
    const auto ParrySample = bParrying ?
        ParryPresentation.Sample(GetWorld()->GetTimeSeconds(),*S) : FReelParryPresentationSample{};
    const float ParryBlur = S->ParryBlur*ParrySample.Blur;
    // Keep the selection blur through the entry handoff, then release it with
    // the chain presentation. It used to vanish as soon as the choice was made.
    const float ChainBlurWeight = FMath::Max(SelectionWeight, ChainFramingWeight*.65f);
    const auto* PC=Cast<APlayerController>(GetOwner());
    const float Vision=PC && PC->GetPawn()==EvasiveSource.Get() ?
        FMath::Clamp(float(EvasiveUntil-GetWorld()->GetTimeSeconds())/.3f,0.f,1.f) : 0.f;
    const float EvadeBlur = ChainBlurWeight>.01f || ParryBlur>0.f || Vision>0.f ? 0.f :
        S->EvadeBlur * PerfectDodgeWeight() * (1.f-FMath::SmoothStep(.32f,.55f,float(GetWorld()->GetRealTimeSeconds()-EvadeAt)));
    const float Strength = bParrying ? ParryBlur :
        FMath::Max(FMath::Max3(ImpactBlur,S->SelectionBlur*ChainBlurWeight,Vision*.11f),EvadeBlur);
    // Keep parry grading subtler than evasive vision. It remains available
    // on camera settings that do not supply a radial blur material.
    const float Grade=FMath::Max(Vision,ParrySample.Slow*.60f);
    if (Grade>0.f)
    {
        // Vignette and colour adjustment are adapted from evade aid for UE.
        View.PostProcessSettings.bOverride_VignetteIntensity=true;
        View.PostProcessSettings.VignetteIntensity=FMath::Lerp(.4f,.7f,Grade);
        View.PostProcessSettings.bOverride_ColorSaturation=true;
        View.PostProcessSettings.ColorSaturation=FVector4(1,1,1,FMath::Lerp(1.f,.55f,Grade));
        View.PostProcessBlendWeight=1.f;
    }
    if (!S->RadialBlurMaterial) return;
    if (!BlurMID) BlurMID = UMaterialInstanceDynamic::Create(S->RadialBlurMaterial, this);
    if (!BlurMID) return;
    BlurMID->SetScalarParameterValue(TEXT("Strength"), Strength);
    FVector2D Center(.5f,.5f);
    if (ParryBlur>0.f)
    {
        FVector2D Projected;
        if (FReelCombatComposition::Project(ParryImpactPoint,View.Location,View.Rotation,View.FOV,View.AspectRatio,Projected))
            Center = FVector2D(FMath::Clamp(Projected.X,.15f,.85f),FMath::Clamp(Projected.Y,.15f,.85f));
    }
    BlurMID->SetVectorParameterValue(TEXT("Center"),FLinearColor(Center.X,Center.Y,0,0));
    View.PostProcessSettings.AddBlendable(BlurMID, 1.f);
    View.PostProcessBlendWeight = FMath::Max(1.f, View.PostProcessBlendWeight);
}
void UReelCombatFeedbackComponent::NotifyLookInput(float Value, bool bPitch)
{
    if (FMath::IsNearlyZero(Value)) return;
    if (bPitch) LastPitchAt=GetWorld()->GetRealTimeSeconds();
    else LastLookAt=GetWorld()->GetRealTimeSeconds();
    ParryPresentation.NotifyLook(Value,GetWorld()->GetTimeSeconds(),*GetSettings());
}
bool UReelCombatFeedbackComponent::IsManualPitchRecent() const
{
    return GetWorld()->GetRealTimeSeconds()-LastPitchAt < GetSettings()->ManualInputGrace;
}
bool UReelCombatFeedbackComponent::IsManualLookRecent() const
{
    return GetWorld()->GetRealTimeSeconds()-LastLookAt < GetSettings()->ManualInputGrace;
}
void UReelCombatFeedbackComponent::ResetFeedback()
{
    LastLookAt=LastPitchAt=-100.;
    EvasiveUntil=-100.; EvasiveSource.Reset();
    ChainFramingWeight=0.f;
    ChainClearance.Reset();
    FollowTarget.Reset();
    FollowRuntime.Reset();
    PendingSource.Reset(); PendingTarget.Reset(); PendingUntil = -100.;
    EvadePawn.Reset(); EvadeAt = CounterAt = -100.;
    FocusUntil = 0.; bHadLock = false; ImpactAt = ParryAt = -100.;
    ParrySource.Reset(); ParryTarget.Reset(); PreviousParryEnemy.Reset(); ParrySide = 0;
    ParryPresentation.Reset(); ParryShotDistance = 0.f;
    ParryImpactPoint = FVector::ZeroVector;
    HandoffPawn.Reset(); ParryOutgoing.Reset();
    HiddenRetreats.Reset();
    RecentEvents.Reset(); BlurMID = nullptr; HandoffAt = -100.;
}

AActor* UReelCombatFeedbackComponent::ResolveFollowTarget(const APawn* Pawn, AActor* Locked,
    AActor* ActionTarget, bool bDodge)
{
    const auto* S = GetSettings();
    const double Now = GetWorld()->GetTimeSeconds();
    auto Alive = [](AActor* Target)
    {
        if (!IsValid(Target) || Target->IsActorBeingDestroyed()) return false;
        const auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
        return ASC && !ASC->HasMatchingGameplayTag(ReelTags::State_Dead);
    };
    // Only follow targets selected by gameplay. Never scan for new enemies here.
    if (Alive(Locked))
    {
        bHadLock = true;
        FollowTarget.Reset();
        return Locked;
    }
    if (bHadLock || IsManualLookRecent())
    {
        bHadLock = false;
        FollowTarget.Reset();
        FocusUntil = 0.;
        return nullptr;
    }
    if (Alive(ActionTarget))
    {
        FollowTarget = ActionTarget;
        FocusUntil = Now + S->FocusHoldSeconds;
    }
    AActor* Target = FollowTarget.Get();
    if (!Alive(Target) || (!bDodge && Now>=FocusUntil) ||
        FVector::DistSquared(Pawn->GetActorLocation(),Target->GetActorLocation())>FMath::Square(S->FocusReleaseDistance))
    {
        FollowTarget.Reset();
        return nullptr;
    }
    return Target;
}

void UReelCombatFeedbackComponent::BeginHandoff()
{
    auto* PC = Cast<APlayerController>(GetOwner());
    if (!PC || !PC->IsLocalController() || !PC->PlayerCameraManager) return;
    HandoffPawn = PC->GetPawn();
    const FMinimalViewInfo& POV = PC->PlayerCameraManager->GetCameraCacheView();
    HandoffLocation = POV.Location; HandoffRotation = POV.Rotation; HandoffFOV = POV.FOV;
    HandoffAt = GetWorld()->GetTimeSeconds();
    const auto* PartyPC=Cast<AReelGASPlayerController>(PC);
    if (PartyPC && PartyPC->GetSelectionLensRuntime().GetWeight()>.05f) ChainFramingWeight=1.f;
}
void UReelCombatFeedbackComponent::UpdateChainFraming(bool bActive,float Delta)
{
    ChainFramingWeight=FMath::Lerp(ChainFramingWeight,bActive ? 1.f : 0.f,
        FReelCombatFollow::Alpha(Delta,bActive ? .10f : .24f));
    if (!bActive && ChainFramingWeight<.001f) ChainFramingWeight=0.f;
}
void UReelCombatFeedbackComponent::ApplyHandoff(FMinimalViewInfo& View)
{
    // The parry has its own acquisition blend. Reapplying the party handoff
    // afterward erased the close-range impact shot and its strongest shake.
    if (GetParryWeight()>0.f || (ParrySource.IsValid() && ParryPresentation.GetStartedAt()==GetWorld()->GetTimeSeconds()))
    {
        ChainClearance.Reset();
        return;
    }
    const float Age = GetWorld()->GetTimeSeconds()-HandoffAt;
    if (Age < 0.f || Age >= .3f) { ApplyChainClearance(View); return; }
    // Source change-avatar curve endpoint tangents 2 -> 0: 2t-t^2.
    const float T = FMath::Clamp(Age/.3f, 0.f, 1.f);
    const float Alpha = 2.f*T-T*T;
    View.Location = FMath::Lerp(HandoffLocation, View.Location, Alpha);
    View.Rotation = FQuat::Slerp(HandoffRotation.Quaternion(), View.Rotation.Quaternion(), Alpha).Rotator();
    View.FOV = FMath::Lerp(HandoffFOV, View.FOV, Alpha);
    if (const auto* PC = Cast<APlayerController>(GetOwner()); PC && PC->GetPawn())
    {
        FHitResult Hit;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(ReelHandoffCamera), false, PC->GetPawn());
        if (const auto* Assist=Cast<IReelCameraAssistInterface>(PC->GetPawn()))
        {
            TArray<const AActor*> Ignored;
            Assist->GetIgnoredActorsForCameraPentration(Ignored);
            Query.AddIgnoredActors(Ignored);
        }
        FVector Pivot = PC->GetPawn()->GetPawnViewLocation();
        if (const auto* Fighter = Cast<AReelPartyCharacter>(PC->GetPawn())) Pivot += Fighter->GetEntryCameraOffset();
        if (GetWorld()->SweepSingleByChannel(Hit, Pivot, View.Location, FQuat::Identity, ECC_Camera,
            FCollisionShape::MakeSphere(10.f), Query) && !Hit.bStartPenetrating) View.Location = Hit.Location;
    }
    ApplyChainClearance(View);
}

void UReelCombatFeedbackComponent::ApplyChainClearance(FMinimalViewInfo& View)
{
    const auto* PC = Cast<APlayerController>(GetOwner());
    const auto* Pawn = PC ? Cast<AReelPartyCharacter>(PC->GetPawn()) : nullptr;
    if (!Pawn || (ChainFramingWeight<.01f && !Pawn->IsChainSelectionCameraActive()))
    {
        ChainClearance.Reset();
        return;
    }
    const FVector Body = Pawn->GetActorLocation()+FVector(0,0,25.f);
    const FVector Desired = ChainClearance.Update(View.Location,Body,View.Rotation.Vector(),GetWorld()->GetDeltaSeconds());
    if (Desired.Equals(View.Location,.01f)) return;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ReelChainClearance),false,Pawn);
    for (TActorIterator<APawn> It(GetWorld()); It; ++It) Query.AddIgnoredActor(*It);
    const auto Shape = FCollisionShape::MakeSphere(12.f);
    const FVector Original = View.Location;
    FVector Best = Original;
    float BestDistance = FVector::DistSquared(Original,Body);
    bool bUsedSideRoute = false;
    const FVector Offset = Desired-Body;
    // Try the existing azimuth first. Only when world geometry blocks it do we
    // inspect a bounded set of nearby side routes; no collision is disabled.
    for (const float Yaw : {0.f,25.f,-25.f,50.f,-50.f,80.f,-80.f})
    {
        FVector Candidate = Body+Offset.RotateAngleAxis(Yaw,FVector::UpVector);
        bool bBlocked = false;
        FHitResult Occlusion;
        if (GetWorld()->SweepSingleByChannel(Occlusion,Body,Candidate,FQuat::Identity,ECC_Camera,Shape,Query))
        {
            bBlocked = true;
            if (Occlusion.bStartPenetrating) continue;
            Candidate = Occlusion.Location+Occlusion.Normal*2.f;
        }
        FHitResult Travel;
        if (GetWorld()->SweepSingleByChannel(Travel,Original,Candidate,FQuat::Identity,ECC_Camera,Shape,Query))
        {
            bBlocked = true;
            if (Travel.bStartPenetrating) continue;
            Candidate = Travel.Location+Travel.Normal*2.f;
        }
        const float Distance = FVector::DistSquared(Candidate,Body);
        if (Distance>BestDistance)
        {
            Best=Candidate;
            BestDistance=Distance;
            bUsedSideRoute = Yaw != 0.f;
        }
        if (!bBlocked && Yaw==0.f) break;
        if (Distance>=FMath::Square(350.f)) break;
    }
    View.Location=Best;
    if (bUsedSideRoute)
    {
        // A sideways escape from a wall must still frame the same subject.
        // Keep the original aim point at body depth, rather than retaining a
        // parallel sightline that leaves the character outside the screen.
        const FVector Forward = View.Rotation.Vector();
        const FVector Aim = Original+Forward*FMath::Max(100.f,FVector::DotProduct(Body-Original,Forward));
        const float Roll = View.Rotation.Roll;
        View.Rotation = (Aim-Best).Rotation();
        View.Rotation.Roll = Roll;
    }
}

FString UReelCombatFeedbackComponent::GetPresentationDebug() const
{
    const auto* S = GetSettings();
    const auto Sample = ParryPresentation.Sample(GetWorld()->GetTimeSeconds(),*S);
    return FString::Printf(TEXT("{\"settings\":\"%s\",\"material\":\"%s\",\"age\":%.5f,\"shot\":%.5f,\"blur\":%.5f,\"roll\":%.5f,\"distance\":%.5f,\"rear\":%d,\"manual\":%d,\"focus\":\"%s\"}"),
        *GetPathNameSafe(Settings),*GetPathNameSafe(S->RadialBlurMaterial),
        GetWorld()->GetTimeSeconds()-ParryPresentation.GetStartedAt(),GetParryWeight(),Sample.Blur*S->ParryBlur,-ParrySide*Sample.Roll,ParryShotDistance,
        FollowRuntime.bFollowBody,IsManualLookRecent(),*GetNameSafe(FollowRuntime.ExplicitTarget.IsValid() ? FollowRuntime.ExplicitTarget.Get() : FollowTarget.Get()));
}
