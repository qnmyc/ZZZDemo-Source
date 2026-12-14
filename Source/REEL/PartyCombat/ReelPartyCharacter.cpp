#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelPartyPlayerState.h"
#include "PartyCombat/ReelPartyComponent.h"
#include "PartyCombat/ReelPartyActionAbility.h"
#include "PartyCombat/ReelFighterAttributeSet.h"
#include "PartyCombat/ReelPartyTags.h"
#include "PartyCombat/ReelPartyClock.h"
#include "PartyCombat/ReelPartyCombatGameMode.h"
#include "PartyCombat/ReelPartyPlacement.h"
#include "Player/ReelPawnExtensionComponent.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "Combat/ReelCombatComponent.h"
#include "Combat/ReelHitFlightComponent.h"
#include "Data/ReelPawnData.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/MeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"
#include "Net/UnrealNetwork.h"
#include "Player/ReelGASPlayerController.h"
#include "Camera/ReelCameraComponent.h"
#include "Camera/ReelCameraMode_ThirdPerson.h"
#include "Character/ReelCharacterMovementComponent.h"
#include "PartyCombat/ReelPartyAnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundAttenuation.h"
#include "EngineUtils.h"

AReelPartyCharacter::AReelPartyCharacter(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer.SetDefaultSubobjectClass<UReelCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
    CharacterControl = CreateDefaultSubobject<UReelCharacterControlComponent>(TEXT("CharacterControl"));
    // Outgoing characters have no Controller but must finish authority root motion.
    GetCharacterMovement()->bRunPhysicsWithNoController = true;
    CastChecked<UReelCharacterMovementComponent>(GetCharacterMovement())->bUseSourceGravity = false;
    CreateDefaultSubobject<UReelHitFlightComponent>(TEXT("HitFlight"));
    CombatCamera = CreateDefaultSubobject<UReelCameraComponent>(TEXT("CombatCamera"));
    CombatCamera->SetupAttachment(GetRootComponent());
    DefaultCameraMode = UReelCameraMode_ThirdPerson::StaticClass();
    CombatCamera->DetermineCameraModeDelegate.BindUObject(this, &ThisClass::DetermineCameraMode);
    GetFollowCamera()->SetAutoActivate(false);
}
TSubclassOf<UReelCameraMode> AReelPartyCharacter::DetermineCameraMode() const
{
    return DefaultCameraMode ? DefaultCameraMode.Get() : UReelCameraMode_ThirdPerson::StaticClass();
}
void AReelPartyCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
    // Explicit selection avoids the inherited template camera being chosen first.
    CombatCamera->GetCameraView(DeltaTime, OutResult);
    UpdateCameraBodyVisibility(OutResult.Location);
}
void AReelPartyCharacter::DoMove(float Right,float Forward)
{
    if (!Controller || CharacterControl->IsMovementBlocked()) return;
    // Immediate camera recentering must not feed back into held WASD direction.
    // Capture the basis on direction changes; intentional mouse input still turns it.
    const float Yaw=CharacterControl->ResolveMovementYaw(FVector2D(Right,Forward),Controller->GetControlRotation().Yaw);
    const FRotator Basis(0,Yaw,0);
    AddMovementInput(Basis.Vector(),Forward);
    AddMovementInput(Basis.RotateVector(FVector::RightVector),Right);
}
void AReelPartyCharacter::UpdateCameraBodyVisibility(const FVector& CameraLocation, bool bRestore)
{
    const float Radius = GetCapsuleComponent()->GetScaledCapsuleRadius();
    const float HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const FVector Body = GetActorLocation();
    const auto* ViewOwner=Cast<AReelGASPlayerController>(GetController());
    const bool bHide = !bRestore && !(ViewOwner && ViewOwner->IsPortraitActive()) && IsLocallyControlled() &&
        FMath::Abs(CameraLocation.Z-Body.Z) < HalfHeight+30.f &&
        FVector::Dist2D(CameraLocation,Body) < Radius+(bCameraBodyHidden ? 95.f : 55.f);
    if (bHide == bCameraBodyHidden) return;
    bCameraBodyHidden = bHide;
    if (bHide)
    {
        TArray<AActor*> Parts;
        GetAttachedActors(Parts,true,true);
        Parts.Add(this);
        for (AActor* Part : Parts)
        {
            TInlineComponentArray<UMeshComponent*> Meshes(Part);
            for (UMeshComponent* Visual : Meshes)
            {
                CameraHiddenMeshes.Add(Visual,Visual->bOwnerNoSee);
                Visual->SetOwnerNoSee(true);
            }
        }
    }
    else
    {
        for (const auto& Saved : CameraHiddenMeshes)
            if (UMeshComponent* Visual = Saved.Key.Get()) Visual->SetOwnerNoSee(Saved.Value);
        CameraHiddenMeshes.Reset();
    }
}
void AReelPartyCharacter::EndViewTarget(APlayerController* PC)
{
    UpdateCameraBodyVisibility(FVector::ZeroVector,true);
    Super::EndViewTarget(PC);
}
void AReelPartyCharacter::BecomeViewTarget(APlayerController* PC)
{
    Super::BecomeViewTarget(PC);
    // A reused outgoing Pawn must not resume its old pre-switch follow history.
    CombatCamera->NotifyViewTargetChanged();
}
bool AReelPartyCharacter::ShouldSuppressCameraLock() const
{
    return IsChainSelectionCameraActive();
}
bool AReelPartyCharacter::IsChainSelectionCameraActive() const
{
    const auto* Party = MemberState ? MemberState->GetParty() : nullptr;
    return Party && Party->ChainSession.bSelecting;
}
void AReelPartyCharacter::PreReplication(IRepChangedPropertyTracker& Tracker)
{
    Super::PreReplication(Tracker);
    const auto* Move = GetCharacterMovement();
    const double Max = FMath::Max(1.f, Move->MaxAcceleration);
    const FVector Accel = Move->GetCurrentAcceleration();
    double Magnitude, Angle;
    FMath::CartesianToPolar(Accel.X, Accel.Y, Magnitude, Angle);
    if (Angle < 0.) Angle += TWO_PI;
    ReplicatedAcceleration.XYDirection = FMath::RoundToInt(Angle / TWO_PI * 255.);
    ReplicatedAcceleration.XYMagnitude = FMath::Clamp(FMath::RoundToInt(Magnitude / Max * 255.), 0, 255);
    ReplicatedAcceleration.Z = FMath::Clamp(FMath::RoundToInt(Accel.Z / Max * 127.), -127, 127);
}
void AReelPartyCharacter::OnRep_Acceleration()
{
    if (auto* Move = Cast<UReelCharacterMovementComponent>(GetCharacterMovement()))
    {
        FVector Accel = FVector::ZeroVector;
        FMath::PolarToCartesian(double(ReplicatedAcceleration.XYMagnitude) * Move->MaxAcceleration / 255.,
            double(ReplicatedAcceleration.XYDirection) * TWO_PI / 255., Accel.X, Accel.Y);
        Accel.Z = double(ReplicatedAcceleration.Z) * Move->MaxAcceleration / 127.;
        Move->SetReplicatedAcceleration(Accel);
    }
}
UAbilitySystemComponent* AReelPartyCharacter::GetAbilitySystemComponent() const
{
    return MemberState ? MemberState->GetASC() : nullptr;
}
void AReelPartyCharacter::SetMember(AReelPartyMemberState* Member)
{
    if (!HasAuthority() || !Member) return;
    MemberState = Member;
    PawnData = Member->Definition ? Member->Definition->PawnData : nullptr;
}
bool AReelPartyCharacter::HasAbilitySystemContext() const
{
    return MemberState && MemberState->GetPartyPlayerState() && PawnData && MemberState->Avatar == this;
}
bool AReelPartyCharacter::RetainAbilitySystemOnUnpossess() const
{
    return MemberState && MemberState->Avatar == this && MemberState->Presence != EReelMemberPresence::Retiring;
}
void AReelPartyCharacter::RefreshMemberBinding()
{
    if (MemberState && MemberState->Definition) PawnData = MemberState->Definition->PawnData;
    UpdatePresenceCollision();
    if (!HasAbilitySystemContext()) return;
    InitializeAbilitySystem();
    // PawnData/Member can replicate after ClientRestart created the input component.
    RefreshAbilityInput();
    // Incoming and still-finishing members share a footprint. Apply the same
    // movement ignores after replicated bindings arrive on remote clients.
    if (const auto* Party = MemberState->GetParty())
    {
        for (const auto& Other : Party->Members)
        {
            if (!Other || !IsValid(Other->Avatar) || Other->Avatar == this) continue;
            GetCapsuleComponent()->IgnoreActorWhenMoving(Other->Avatar, true);
            Other->Avatar->GetCapsuleComponent()->IgnoreActorWhenMoving(this, true);
        }
    }
    if (MemberState->Presence == EReelMemberPresence::Controlled)
    {
        GetWorldTimerManager().ClearTimer(RetirementTimer);
        bRequestedSwitchOut = false;
    }
    OnRep_AssistApproach();
}
void AReelPartyCharacter::UpdatePresenceCollision()
{
    if (!MemberState) return;
    const bool bOutgoing=MemberState->Presence==EReelMemberPresence::Outgoing || MemberState->Presence==EReelMemberPresence::Retiring;
    const auto* Defaults=GetClass()->GetDefaultObject<AReelPartyCharacter>();
    // A retiring body is presentation, not an obstacle to the incoming actor's
    // movement/penetration resolution. World collision and floor support remain.
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn,bOutgoing ? ECR_Ignore :
        Defaults->GetCapsuleComponent()->GetCollisionResponseToChannel(ECC_Pawn));
}
void AReelPartyCharacter::BindAbilitySystem()
{
    if (!HasAbilitySystemContext()) return;
    auto* ASC = MemberState->GetASC();
    if (BoundASC.IsValid() && BoundASC != ASC) DetachAbilitySystem();
    MemberState->RefreshContext();
    PawnExtension->InitializeAbilitySystem(ASC);
    BoundASC = ASC;
    if (ASC->AbilityActorInfo.IsValid() && ASC->AbilityActorInfo->GetAnimInstance() != GetMesh()->GetAnimInstance())
        ASC->RefreshAbilityActorInfo();
    Combat->Initialize(ASC, PawnData->CombatData);
    if (auto* Anim = Cast<UReelPartyAnimInstance>(GetMesh()->GetAnimInstance())) Anim->InitializeWithAbilitySystem(ASC);
}
void AReelPartyCharacter::DetachAbilitySystem()
{
    StopAssistApproachPresentation();
    bCameraEntering = false;
    CharacterControl->ResetControl();
    CombatCamera->ResetActionFraming();
    CombatCamera->ResetFollowInterpolation();
    StopActionRecovery();
    if (auto* Anim = Cast<UReelPartyAnimInstance>(GetMesh()->GetAnimInstance())) Anim->InitializeWithAbilitySystem(nullptr);
    GetWorldTimerManager().ClearTimer(RetirementTimer);
    GetInputBuffer().Pending = FGameplayTag();
    GetInputBuffer().HeldRoutes.Reset();
    if (MemberState && MemberState->Avatar == this) MemberState->DetachAvatar(this);
    Super::DetachAbilitySystem();
}
void AReelPartyCharacter::OnRep_Member() { RefreshMemberBinding(); }
void AReelPartyCharacter::SetAction(UReelPartyActionAbility* Action)
{
    // The new montage supplies its own source blend-in; do not pre-fade it via the old tail.
    ActionRecovery.Reset();
    CharacterControl->ResetControl();
    CurrentAction = Action;
    UpdateUnarmedPresentation();
}
void AReelPartyCharacter::BeginActionRecovery(UAnimMontage* Montage, bool bFinishBeforeLocomotion,
    float MoveExitTime, float MoveExitBlend)
{
    ActionRecovery.Begin(*this, Montage, bFinishBeforeLocomotion, MoveExitTime, MoveExitBlend);
}
void AReelPartyCharacter::StopActionRecovery(float BlendSeconds) { ActionRecovery.Stop(*this, BlendSeconds); }
void AReelPartyCharacter::ClearAction(UReelPartyActionAbility* Action)
{
    if (CurrentAction.Get() == Action)
    {
        CurrentAction.Reset();
        CharacterControl->UpdateLocomotion(0.f,ActionRecovery.BlocksSprint(*this));
    }
}
bool AReelPartyCharacter::CanSwitchOut(bool bConfirmedOpportunity) const
{
    if (bCameraEntering || bAssistApproaching) return false;
    if (bConfirmedOpportunity) return true;
    const auto* Action = CurrentAction.Get();
    return !Action || Action->CanSwitchOut();
}
bool AReelPartyCharacter::CanReturnToControl() const
{
    if (!MemberState || !MemberState->IsAlive() || MemberState->Presence == EReelMemberPresence::Retiring) return false;
    const auto* Action = CurrentAction.Get();
    return !Action || Action->CanYieldTo(EReelPartyAction::Basic);
}
void AReelPartyCharacter::BeginOutgoing(float ViewYaw, bool bPlayRetreat)
{
    if (!HasAuthority() || !MemberState || MemberState->Avatar != this) return;
    MemberState->SetPresence(EReelMemberPresence::Outgoing);
    bRequestedSwitchOut = bPlayRetreat;
    RetirementViewYaw = ViewYaw;
    MemberState->GetASC()->ClearInput();
    GetInputBuffer().Pending = FGameplayTag();
    GetInputBuffer().HeldRoutes.Reset();
    if (auto* Action = CurrentAction.Get()) Action->SwitchedOut();
    if (IsActorBeingDestroyed() || bPlayingSwitchOut) return;
    if (!CurrentAction.IsValid())
    {
        CompleteOutgoingAction();
        return;
    }
    const auto* Party = MemberState->GetParty();
    const float Timeout = Party && Party->Definition ? Party->Definition->MaxOutgoingSeconds : 12.f;
    GetWorldTimerManager().SetTimer(RetirementTimer, this, &ThisClass::FinishRetiring, FMath::Max(.1f, Timeout), false);
}
void AReelPartyCharacter::CompleteOutgoingAction()
{
    if (!HasAuthority() || IsPlayerControlled() || IsActorBeingDestroyed() || bPlayingSwitchOut) return;
    if (!bRequestedSwitchOut || !SwitchOutMontage || !MemberState || !MemberState->IsAlive())
    {
        FinishRetiring();
        return;
    }
    bRequestedSwitchOut = false;
    MemberState->SetPresence(EReelMemberPresence::Retiring);
    StopActionRecovery(.08f);
    GetCharacterMovement()->StopMovementImmediately();
    GetWorldTimerManager().ClearTimer(RetirementTimer);
    FVector Retreat = GetActorLocation();
    if (GetCharacterMovement()->IsMovingOnGround())
        FindHandoffPoint(GetActorLocation(), RetirementViewYaw, MemberState->Definition->RetreatDistance, Retreat);
    if (!MemberState->StartHandoff(FTransform(FRotator(0.f, RetirementViewYaw, 0.f), Retreat), true)) FinishRetiring();
    ForceNetUpdate();
}
void AReelPartyCharacter::StartRetreatPresentation()
{
    if (!HasAuthority()) return;
    SwitchOutStartedAt = ReelPartyServerTime(GetWorld());
    OnRep_SwitchOut();
    ForceNetUpdate();
}
bool AReelPartyCharacter::FindHandoffPoint(const FVector& Anchor, float ViewYaw, float Distance, FVector& OutPoint,
    const AReelPartyCharacter* ShapeCharacter) const
{
    const auto* Move = GetCharacterMovement();
    const auto* ShapeComponent = ShapeCharacter ? ShapeCharacter->GetCapsuleComponent() : GetCapsuleComponent();
    const float Half = ShapeComponent->GetScaledCapsuleHalfHeight();
    const float Radius = ShapeComponent->GetScaledCapsuleRadius();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ReelPartyHandoff), false, this);
    if (const auto* Party = MemberState ? MemberState->GetParty() : nullptr)
        for (const auto& Other : Party->Members) if (Other && IsValid(Other->Avatar)) Query.AddIgnoredActor(Other->Avatar);
    const FCollisionResponseParams Responses(ShapeComponent->GetCollisionResponseToChannels());
    const ECollisionChannel Channel = ShapeComponent->GetCollisionObjectType();
    const auto Capsule = FCollisionShape::MakeCapsule(Radius, Half);
    float CameraSide=0.f;
    const FVector ViewRight=FRotator(0,ViewYaw,0).RotateVector(FVector::RightVector);
    if (ShapeCharacter && GetController())
    {
        FVector ViewLocation; FRotator ViewRotation;
        GetController()->GetPlayerViewPoint(ViewLocation,ViewRotation);
        CameraSide=FVector::DotProduct(ViewLocation-Anchor,ViewRight);
    }
    else if (!ShapeCharacter && MemberState)
    {
        // Retreat on the shoulder opposite the actual incoming lane. If that
        // lane is blocked, retire in place instead of crossing the new pawn.
        const auto* Party = MemberState->GetParty();
        const auto* Incoming = Party ? Party->GetCurrentMember() : nullptr;
        if (Incoming && Incoming!=MemberState && IsValid(Incoming->Avatar))
            CameraSide=FVector::DotProduct(Incoming->Avatar->GetActorLocation()-Anchor,ViewRight);
    }
    return FReelPartyPlacement::FindBehind(Anchor, ViewYaw, Distance, Radius, [&](FVector& Point)
    {
        // Prefer the shoulder opposite the camera's target-composition offset.
        // This keeps the entering head away from the lens on sideways fights.
        if (FMath::Abs(CameraSide)>20.f && FVector::DotProduct(Point-Anchor,ViewRight)*CameraSide>0.f) return false;
        const int32 Samples = FMath::Max(1, FMath::CeilToInt(FVector::Dist2D(Point, Anchor)/50.f));
        FVector Previous = Anchor;
        for (int32 Sample = 1; Sample <= Samples; ++Sample)
        {
            FVector Center = FMath::Lerp(Anchor, Point, double(Sample)/Samples);
            FHitResult Floor;
            const FVector Feet = Center-FVector(0,0,Half);
            if (!GetWorld()->LineTraceSingleByChannel(Floor, Feet+FVector(0,0,Move->MaxStepHeight+5.f),
                Feet-FVector(0,0,Move->MaxStepHeight+5.f), Channel, Query, Responses) || !Move->IsWalkable(Floor)) return false;
            Center.Z = Floor.ImpactPoint.Z+Half+2.f;
            if (GetWorld()->OverlapBlockingTestByChannel(Center,FQuat::Identity,Channel,Capsule,Query,Responses)) return false;
            FHitResult Wall;
            if (GetWorld()->SweepSingleByChannel(Wall, Previous, Center, FQuat::Identity, Channel, Capsule, Query, Responses)) return false;
            Previous = Center;
        }
        Point = Previous;
        return true;
    // Both entry and retreat stay off the camera's central ray. A retiring
    // character moving straight backward otherwise fills the lens and hides
    // the newly controlled character even though the camera itself is clear.
    }, OutPoint, true);
}
void AReelPartyCharacter::SetCameraEntry(bool bActive, const FVector& Anchor)
{
    if (!HasAuthority()) return;
    bCameraEntering = bActive;
    EntryCameraAnchor = Anchor;
    CharacterControl->ResetControl();
    ForceNetUpdate();
}

void AReelPartyCharacter::GetIgnoredActorsForCameraPentration(TArray<const AActor*>& OutActors) const
{
    if (const auto* Party=MemberState ? MemberState->GetParty() : nullptr)
        for (const auto& Member : Party->Members)
            if (Member && IsValid(Member->Avatar)) OutActors.Add(Member->Avatar);
    // A nearby enemy behind the player must not collapse the camera arm into
    // the player's head. Apply this in normal combat as well as chain shots.
    // World geometry still blocks the camera through the normal Lyra sweeps.
    for (TActorIterator<APawn> It(GetWorld()); It; ++It) OutActors.AddUnique(*It);
}
void AReelPartyCharacter::FinishCameraEntry(bool bCancelled)
{
    if (!HasAuthority() || !MemberState || MemberState->Avatar != this || !MemberState->IsControlled()) return;
    SetCameraEntry(false, GetActorLocation());
    if (auto* Action = GetAction(); Action && Action->IsWaitingForCameraEntry())
    {
        if (bCancelled) Action->CancelAbility(Action->GetCurrentAbilitySpecHandle(), Action->GetCurrentActorInfo(), Action->GetCurrentActivationInfo(), true);
        else Action->CompleteCameraEntry();
    }
}
void AReelPartyCharacter::OnRep_SwitchOut()
{
    if (SwitchOutStartedAt < 0.f || !SwitchOutMontage) return;
    bPlayingSwitchOut = true;
    UpdateUnarmedPresentation();
    // The retiring ASC still has its PlayerState owner. GAS deliberately skips
    // montage replication to that local owner, so this non-ability presentation
    // uses a replicated server timestamp for both the owner and observers.
    const float Elapsed = FMath::Max(0.f, ReelPartyServerTime(GetWorld()) - SwitchOutStartedAt);
    if (auto* Anim = GetMesh()->GetAnimInstance(); Anim && Elapsed < SwitchOutMontage->GetPlayLength())
    {
        // Extract the clip root from the pose, but let the handoff Root Motion
        // Source own displacement. Montage root motion otherwise wins over the
        // validated side-retreat path and sends the old body through the lens.
        // Retiring avatars cannot return to control and are destroyed at exit.
        Anim->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
        Anim->Montage_Play(SwitchOutMontage, 1.f, EMontagePlayReturnType::MontageLength, Elapsed);
    }
}
void AReelPartyCharacter::StartNormalEntryPresentation()
{
    if (!HasAuthority() || IsInMainWorld() || !NormalEntryMontage) return;
    NormalEntryStartedAt=ReelPartyServerTime(GetWorld());
    OnRep_NormalEntry();ForceNetUpdate();
}
void AReelPartyCharacter::OnRep_NormalEntry()
{
    if (NormalEntryStartedAt<0.f || !NormalEntryMontage || GetAction()) return;
    const float Age=FMath::Max(0.f,ReelPartyServerTime(GetWorld())-NormalEntryStartedAt);
    if (auto* Anim=GetMesh()->GetAnimInstance();Anim && Age<NormalEntryMontage->GetPlayLength())
    {
        StopActionRecovery(.08f);
        Anim->Montage_Play(NormalEntryMontage,1.f,EMontagePlayReturnType::MontageLength,Age);
        BeginActionRecovery(NormalEntryMontage,true,NormalEntryMoveExitTime,.1f);
    }
}
void AReelPartyCharacter::FinishRetiring()
{
    if (!HasAuthority() || IsActorBeingDestroyed() || IsPlayerControlled()) return;
    GetWorldTimerManager().ClearTimer(RetirementTimer);
    if (MemberState && MemberState->Avatar == this)
    {
        if (MemberState->IsAlive()) MemberState->SetPresence(EReelMemberPresence::Retiring);
        MemberState->DetachAvatar(this);
    }
    Destroy();
}
void AReelPartyCharacter::ArmDashAttack(bool bEnterSprint)
{
    DashAttackUntil = ReelPartyServerTime(GetWorld()) + 1.5f;
    CharacterControl->ArmFromDodge(bEnterSprint);
}
bool AReelPartyCharacter::IsInMainWorld() const
{
    return CharacterControl->IsCity();
}
void AReelPartyCharacter::SetCityRunning(bool bValue)
{
    CharacterControl->SetCityRunning(bValue);
}
void AReelPartyCharacter::SetAssistApproaching(bool bValue)
{
    if (!HasAuthority()) return;
    if (bAssistApproaching == bValue) return;
    bAssistApproaching = bValue;
    AssistApproachStartedAt = bValue ? ReelPartyServerTime(GetWorld()) : -1.f;
    OnRep_AssistApproach();
    ForceNetUpdate();
}
void AReelPartyCharacter::StopAssistApproachPresentation()
{
    // Only stop this presentation. A late replicated end must not stop Counter.
    if (ActiveAssistApproachMontage)
    {
        if (auto* Anim = GetMesh()->GetAnimInstance())
            Anim->Montage_Stop(.05f, ActiveAssistApproachMontage);
        ActiveAssistApproachMontage = nullptr;
    }
}
void AReelPartyCharacter::OnRep_AssistApproach()
{
    if (!bAssistApproaching || AssistApproachStartedAt < 0.f)
    {
        StopAssistApproachPresentation();
        return;
    }
    if (!MemberState || !MemberState->Definition || !MemberState->IsAlive()) return;
    // A server entry-ready event can reach the owner before this property update.
    // Never replace an already started Counter with its earlier entry pose.
    if (const auto* Action = CurrentAction.Get(); Action && !Action->IsWaitingForParryEntry()) return;
    auto* Montage = MemberState->Definition->AssistApproachMontage.Get();
    auto* Anim = GetMesh()->GetAnimInstance();
    if (!Montage || !Anim || ActiveAssistApproachMontage == Montage) return;
    StopAssistApproachPresentation();
    const float Elapsed = FMath::Max(0.f, ReelPartyServerTime(GetWorld()) - AssistApproachStartedAt);
    const float Position = FMath::Min(Elapsed, FMath::Max(0.f, Montage->GetPlayLength() - .001f));
    // Like retreat presentation, use the server timestamp for the locally owned
    // Pawn as well as observers; GAS montage replication skips the local owner.
    // The dedicated non-root-motion montage holds its end until arrival/cancel.
    if (Anim->Montage_Play(Montage, 1.f, EMontagePlayReturnType::MontageLength, Position) > 0.f)
        ActiveAssistApproachMontage = Montage;
}
void AReelPartyCharacter::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UpdateUnarmedPresentation();
    if (!HasAuthority() && !IsLocallyControlled()) return;
    ActionRecovery.Update(*this);
    // Source combo-open may equal recovery-end. That ability retires its clock
    // before it can flush the pending press; the controlled Pawn retains the
    // request and routes it through the normal ASC input queue on the next tick.
    if (!CurrentAction.IsValid()) FlushBufferedInput();
    // Sprint time advances with CharacterMovement simulation, including saved-move replay.
}
bool AReelPartyCharacter::ConsumeFootstepCue(uint8 SoundKind, bool bGateGait)
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (SoundKind > 2 || (bGateGait && (SoundKind == 0) == IsSprinting())) return false;
    if (Now - LastFootstepAt[SoundKind] < .1) return false;
    LastFootstepAt[SoundKind] = Now;
    return true;
}
void AReelPartyCharacter::UpdateUnarmedPresentation()
{
    auto* CharacterMesh = GetMesh();
    if (!CharacterMesh) return;
    // Combat sprint and dash attacks keep the same equipped presentation.
    // City and handoff visibility are independent of gait on all peers.
    const bool bUnarmed = IsInMainWorld() || bPlayingSwitchOut || bAssistApproaching;
    for (FName Bone : UnarmedPresentationBones)
    {
        const int32 Index = CharacterMesh->GetBoneIndex(Bone);
        if (Index == INDEX_NONE) continue;
        if (bUnarmed)
        {
            CharacterMesh->HideBoneByName(Bone, PBO_None);
            PresentationHiddenBones.Add(Bone);
        }
        else if (!bUnarmed && PresentationHiddenBones.Remove(Bone)) CharacterMesh->UnHideBoneByName(Bone);
    }
}
bool AReelPartyCharacter::CanJumpInternal_Implementation() const
{
    // Locomotion has no player jump. Skill-authored RootMotionSources may still lift.
    return false;
}
void AReelPartyCharacter::Landed(const FHitResult& Hit)
{
    Super::Landed(Hit);
    if (auto* Action = CurrentAction.Get()) Action->Landed();
    StopActionRecovery();
    ClearBufferedCombatInput();
}
void AReelPartyCharacter::ClearBufferedCombatInput()
{
    GetInputBuffer().Pending = FGameplayTag();
    DashAttackUntil = 0.f;
}
void AReelPartyCharacter::InputPressed(FGameplayTag Tag)
{
    if (IsInMainWorld() && Tag == ReelPartyTags::Input_Dodge)
    {
        if (auto* PC = Cast<AReelPartyPlayerController>(GetController())) PC->SetCityRunInput(true);
        return;
    }
    if (IsInMainWorld() && Tag != ReelPartyTags::Input_Next) return;
    const auto* Player = Cast<AReelGASPlayerController>(GetController());
    if (Player && Player->IsCombatMenuOpen()) return;
    if (!MemberState || !MemberState->IsControlled()) return;
    auto* Party = MemberState->GetParty();
    if (!Party) return;
    if (Party->ChainSession.bSelecting)
    {
        if (Tag == ReelPartyTags::Input_Attack) Party->RequestChainChoice(false);
        else if (Tag == ReelPartyTags::Input_Dodge) Party->RequestChainChoice(true);
        else if (Tag == ReelPartyTags::Input_CancelChain) Party->RequestCancelChain();
        return;
    }
    if (Tag == ReelPartyTags::Input_Next) { Party->RequestSwitch(1); return; }
    if (Tag == ReelPartyTags::Input_Previous) { Party->RequestSwitch(-1); return; }
    if (Tag == ReelPartyTags::Input_CancelChain) { Party->RequestCancelChain(); return; }
    if (Party->ChainSession.bSelecting || Party->ChainSession.bExecuting) return;
    EReelPartyAction Kind;
    if (Tag == ReelPartyTags::Input_Attack)
    {
        if (GetCharacterMovement()->IsFalling()) return;
        // A late owner update must not turn a buffered parry press into a basic.
        // Waiting only chooses the route. Authority still grants the follow-up at contact.
        const bool bParryFollowUp = CurrentAction.IsValid() &&
            (CurrentAction->IsWaitingForParryEntry() ||
             (CurrentAction->GetKind() == EReelPartyAction::DefensiveAssist && MemberState->HasFollowUp()));
        const bool bInFollowUp = CurrentAction.IsValid() && CurrentAction->GetKind() == EReelPartyAction::AssistFollowUp;
        Kind = bParryFollowUp ? EReelPartyAction::AssistFollowUp :
            MemberState->HasDodgeCounter() ? EReelPartyAction::DodgeCounter :
            MemberState->HasFollowUp() && !bInFollowUp ? EReelPartyAction::AssistFollowUp :
            (IsSprinting() || DashAttackUntil > ReelPartyServerTime(GetWorld()) ||
                (CurrentAction.IsValid() && CurrentAction->GetKind() == EReelPartyAction::Dodge)) ? EReelPartyAction::DashAttack : EReelPartyAction::Basic;
        DashAttackUntil = 0.f;
    }
    else if (Tag == ReelPartyTags::Input_Dodge)
    {
        if (CurrentAction.IsValid() && CurrentAction->IsInAuthoredLift()) return;
        Kind = EReelPartyAction::Dodge;
    }
    else if (Tag == ReelPartyTags::Input_Ultimate) Kind = EReelPartyAction::Ultimate;
    else if (Tag == ReelPartyTags::Input_Special)
    {
        const auto* EX = MemberState->Definition->FindAction(EReelPartyAction::SpecialEX);
        Kind = EX && MemberState->GetResources()->GetEnergy() >= EX->EnergyCost ? EReelPartyAction::SpecialEX : EReelPartyAction::Special;
    }
    else return;
    const FGameplayTag Route = ReelPartyTags::ActionTag(static_cast<uint8>(Kind));
    GetInputBuffer().HeldRoutes.Add(Tag, Route);
    if (const auto* Action = CurrentAction.Get(); Action && !(Action->GetKind() == Kind && Action->HasInputContinuation()) && !Action->CanYieldTo(Kind))
    {
        GetInputBuffer().Pending = Route;
        GetInputBuffer().PendingKind = Kind;
        const float BufferSeconds = Action->GetInputBufferSeconds(Kind);
        GetInputBuffer().Until = ReelPartyServerTime(GetWorld()) + BufferSeconds;
        if (Action->GetKind() == EReelPartyAction::DefensiveAssist)
            UE_LOG(LogTemp, Log, TEXT("ParryInput queued pawn=%s action=%s seconds=%.3f waiting=%d"),
                *GetName(), *Route.ToString(), BufferSeconds, Action->IsWaitingForParryEntry());
        return;
    }
    // A newer immediately legal input supersedes any older delayed parry press.
    if (CurrentAction.IsValid() && CurrentAction->GetKind() == EReelPartyAction::DefensiveAssist)
        GetInputBuffer().Pending = FGameplayTag();
    MemberState->GetASC()->InputTagPressed(Route);
}
void AReelPartyCharacter::InputReleased(FGameplayTag Tag)
{
    if (IsInMainWorld() && Tag == ReelPartyTags::Input_Dodge)
    {
        if (auto* PC = Cast<AReelPartyPlayerController>(GetController())) PC->SetCityRunInput(false);
        return;
    }
    FGameplayTag Route;
    if (GetInputBuffer().HeldRoutes.RemoveAndCopyValue(Tag, Route) && MemberState) MemberState->GetASC()->InputTagReleased(Route);
}
void AReelPartyCharacter::FlushBufferedInput()
{
    const auto* Player = Cast<AReelGASPlayerController>(GetController());
    if (Player && Player->IsCombatMenuOpen())
    {
        ClearBufferedCombatInput();
        return;
    }
    if (!GetInputBuffer().Pending.IsValid() || !MemberState || !MemberState->IsControlled()) return;
    if (ReelPartyServerTime(GetWorld()) > GetInputBuffer().Until) { GetInputBuffer().Pending = FGameplayTag(); return; }
    const auto* Action = CurrentAction.Get();
    if (Action && !Action->CanYieldTo(GetInputBuffer().PendingKind)) return;
    if (GetInputBuffer().PendingKind == EReelPartyAction::AssistFollowUp && !MemberState->HasFollowUp()) return;
    if (Action && Action->GetKind() == EReelPartyAction::DefensiveAssist)
        UE_LOG(LogTemp, Log, TEXT("ParryInput dispatch pawn=%s action=%s"), *GetName(), *GetInputBuffer().Pending.ToString());
    MemberState->GetASC()->InputTagPressed(GetInputBuffer().Pending);
    // The cached request is one press, not a transferred held input.
    MemberState->GetASC()->InputTagReleased(GetInputBuffer().Pending);
    GetInputBuffer().Pending = FGameplayTag();
}
void AReelPartyCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ThisClass, MemberState);
    DOREPLIFETIME(ThisClass, bAssistApproaching);
    DOREPLIFETIME(ThisClass, AssistApproachStartedAt);
    DOREPLIFETIME(ThisClass, bCameraEntering);
    DOREPLIFETIME(ThisClass, EntryCameraAnchor);
    DOREPLIFETIME(ThisClass, SwitchOutStartedAt);
    DOREPLIFETIME(ThisClass, NormalEntryStartedAt);
    DOREPLIFETIME_CONDITION(ThisClass, ReplicatedAcceleration, COND_SimulatedOnly);
}

void AReelPartyCharacter::PlayHitFlyPresentation(bool bFromFront)
{
    if (!HasAuthority() || !MemberState || !MemberState->IsAlive()) return;
    UAnimMontage* Montage = bFromFront ? HitFlyFrontMontage : HitFlyBackMontage;
    // GAS owns the replicated montage, including its recovered source root motion.
    if (Montage)
        if (auto* ASC = GetAbilitySystemComponent())
        {
            ASC->PlayMontage(nullptr, FGameplayAbilityActivationInfo(), Montage, 1.f);
            ClientPlayHitFlyPresentation(bFromFront, ReelPartyServerTime(GetWorld()));
        }
}
void AReelPartyCharacter::ClientPlayHitFlyPresentation_Implementation(bool bFromFront, float ServerStartedAt)
{
    // GAS montage replication skips the autonomous owner. Observers still use GAS.
    if (HasAuthority() || !IsLocallyControlled()) return;
    UAnimMontage* Montage = bFromFront ? HitFlyFrontMontage : HitFlyBackMontage;
    auto* Anim = GetMesh()->GetAnimInstance();
    const float Elapsed = FMath::Max(0.f, ReelPartyServerTime(GetWorld()) - ServerStartedAt);
    if (Montage && Anim && Elapsed < Montage->GetPlayLength())
        Anim->Montage_Play(Montage, 1.f, EMontagePlayReturnType::MontageLength, Elapsed);
}
void AReelPartyCharacter::ClientPlayGroundHit_Implementation(UAnimMontage* Montage,float ServerStartedAt)
{
    if (HasAuthority() || !IsLocallyControlled() || !Montage) return;
    auto* Anim=GetMesh()->GetAnimInstance();
    const float Age=FMath::Max(0.f,ReelPartyServerTime(GetWorld())-ServerStartedAt);
    if (!Anim || Age>=Montage->GetPlayLength()) return;
    if (auto* Action=GetAction())
        Action->CancelAbility(Action->GetCurrentAbilitySpecHandle(),Action->GetCurrentActorInfo(),Action->GetCurrentActivationInfo(),false);
    StopActionRecovery(.05f);
    ClearBufferedCombatInput();
    Anim->Montage_Play(Montage,1.f,EMontagePlayReturnType::MontageLength,Age);
    BeginActionRecovery(Montage);
}
