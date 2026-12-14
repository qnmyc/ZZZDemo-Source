#include "PartyCombat/ReelTrainingEnemy.h"
#include "Combat/ReelHitFlightComponent.h"
#include "PartyCombat/ReelDazeComponent.h"
#include "PartyCombat/ReelPartyTags.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Combat/ReelCombatComponent.h"
#include "Data/ReelPawnData.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Net/UnrealNetwork.h"
#include "AI/ReelRWBYAIController.h"
#include "AI/ReelRWBYBehaviorData.h"
#include "AbilitySystem/ReelDamageExecution.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "EngineUtils.h"
#include "NavigationSystem.h"
#include "Character/ReelCharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "Animation/AnimMontage.h"
#include "PartyCombat/ReelCombatEffectContext.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"

AReelTrainingEnemy::AReelTrainingEnemy(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer.SetDefaultSubobjectClass<UReelCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
    CastChecked<UReelCharacterMovementComponent>(GetCharacterMovement())->bUseSourceGravity = true;
    CreateDefaultSubobject<UReelHitFlightComponent>(TEXT("HitFlight"));
    bTrainingTarget = true;
    bPassiveTraining = true;
    AutoPossessAI = EAutoPossessAI::Disabled;
    AIControllerClass = nullptr;
    Daze = CreateDefaultSubobject<UReelDazeComponent>(TEXT("Daze"));
    DazeAttributes = CreateDefaultSubobject<UReelDazeAttributeSet>(TEXT("DazeAttributes"));
    bReplicateUsingRegisteredSubObjectList = true;
}
void AReelTrainingEnemy::ReceivedHit(const FGameplayEventData* Event)
{
    if (!HasAuthority() || !Event || !Definition || bBurrowed || bReportedDeath ||
        Attributes->GetCurrentHealth() <= 0.f ||
        AbilitySystem->HasMatchingGameplayTag(ReelTags::State_Invulnerable)) return;
    const auto* Context = Event->ContextHandle.Get();
    const auto* Hit = Context && Context->GetScriptStruct()->IsChildOf(FReelCombatEffectContext::StaticStruct()) ?
        static_cast<const FReelCombatEffectContext*>(Context) : nullptr;
    const bool bDazed = Daze && Daze->IsStunned();
    const bool bSpecialRanged = Hit && Hit->bRangedReaction && !Definition->RangedGroundHitMontages.IsEmpty();
    // BaseCharacter does not restart an immune enemy's active attack. Deathstalker's
    // override only reacts while vulnerable; REEL's fixed daze cycle supplies that state.
    if (Definition->SourceHitState == 2 && bRecoveringFromStun) return;
    if (!bDazed && (Definition->bHitOnlyWhileDazed ||
        (Definition->SourceHitState == 2 && !bRangedVulnerable && !(Hit && Hit->bCounterReaction) &&
            AbilitySystem->HasMatchingGameplayTag(ReelTags::State_Attacking)))) return;
    const bool bSmash = Hit && Hit->bSmashTarget && Definition->bCanBeSmashed && !bPassiveTraining;
    const float Lift = Hit && Definition->bCanBeKnockedUp && !bPassiveTraining ? Hit->KnockUpSpeed : 0.f;
    const bool bRising = Lift > 0.f || GetCharacterMovement()->Velocity.Z > 0.f;
    const bool bGuarded = Definition->SourceHitState != 0 && !bDazed && !bSpecialRanged && !bRangedVulnerable;
    const auto& Clips = bSpecialRanged ? (bRising ? Definition->RangedAirHitMontages : Definition->RangedGroundHitMontages) :
        bGuarded ? (bRising ? Definition->GuardedAirHitMontages : Definition->GuardedGroundHitMontages) :
        (bRising ? Definition->AirHitMontages : Hit && Hit->bHeavyImpact && !Definition->HeavyGroundHitMontages.IsEmpty() ?
            Definition->HeavyGroundHitMontages : Definition->GroundHitMontages);
    UAnimMontage* Montage = Clips.IsEmpty() ? nullptr : Clips[AirHitIndex++ % Clips.Num()].Get();
    if (!Montage && !bSmash && Lift <= 0.f) return;
    // GrimmCharacter.GetHit_Standard -> CharacterFX.HitSound (including guarded
    // reactions). The server emits presentation only after an accepted hit.
    if (!Definition->HitSoundLayers.IsEmpty()) PlayHitAudio(FMath::Rand());
    const float PreviousZ = GetCharacterMovement()->Velocity.Z;
    BeginHitReaction();
    if (bSpecialRanged) bRangedVulnerable = true;
    if (Definition->bRotateOnHit && Context)
    {
        const auto* SourceASC = Context->GetOriginalInstigatorAbilitySystemComponent();
        const AActor* Attacker = SourceASC ? SourceASC->GetAvatarActor() : Event->Instigator.Get();
        if (Attacker && Attacker != this)
            SetActorRotation((Attacker->GetActorLocation() - GetActorLocation()).GetSafeNormal2D().Rotation());
    }
    if (bSmash)
    {
        if (Definition->SmashMontage) AbilitySystem->PlayMontage(nullptr, FGameplayAbilityActivationInfo(), Definition->SmashMontage, 1.f);
        if (GetCharacterMovement()->IsMovingOnGround())
        {
            StartSmashRecovery();
            return;
        }
        // GrimmCharacter's smash loop moves down at 30 m/s until the capsule lands.
        // A replicated root-motion source keeps collision and proxy movement in UE.
        auto Motion = MakeShared<FRootMotionSource_ConstantForce>();
        Motion->InstanceName = TEXT("EnemySmash");
        Motion->Priority = 1000;
        Motion->AccumulateMode = ERootMotionAccumulateMode::Override;
        Motion->Force = FVector(0.f, 0.f, -3000.f);
        Motion->Duration = 5.f;
        Motion->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::MaintainLastRootMotionVelocity;
        SmashRootMotionId = GetCharacterMovement()->ApplyRootMotionSource(Motion);
        bWaitingForSmashLanding = true;
        GetWorldTimerManager().SetTimer(HitReactionTimer, this, &ThisClass::FinishHitReaction, 5.f, false);
        return;
    }

    const float Recovery = Montage ? FMath::Max(.01f, Montage->GetPlayLength() - .1f) : Definition->AirHitRecoverySeconds;
    if (Montage) AbilitySystem->PlayMontage(nullptr, FGameplayAbilityActivationInfo(), Montage, 1.f);
    // Replacement, never addition: each valid hit resets the source gravity value to knockUp.
    if (Lift > 0.f) FindComponentByClass<UReelHitFlightComponent>()->Launch(Lift, Hit->HitGravityAcceleration, Hit->HitFlightDuration);
    else if (GetCharacterMovement()->IsFalling()) GetCharacterMovement()->Velocity.Z = PreviousZ;
    if (bSpecialRanged && Definition->RangedVulnerableLoopMontage)
    {
        RangedLoopSeconds = FMath::Max(.01f, Definition->RangedVulnerableSeconds - (Montage ? Montage->GetPlayLength() : 0.f) - .1f);
        GetWorldTimerManager().SetTimer(HitReactionTimer, this, &ThisClass::PlayRangedVulnerableLoop, FMath::Max(.01f, Recovery), false);
    }
    else GetWorldTimerManager().SetTimer(HitReactionTimer, this, &ThisClass::FinishHitReaction, FMath::Max(.01f, Recovery), false);
}
void AReelTrainingEnemy::PlayRangedVulnerableLoop()
{
    if (!Definition || bReportedDeath || bEndingPlay) return;
    if (Daze && Daze->IsStunned()) { PlayStunLoop(); return; }
    AbilitySystem->PlayMontage(nullptr, FGameplayAbilityActivationInfo(), Definition->RangedVulnerableLoopMontage, 1.f);
    GetWorldTimerManager().SetTimer(HitReactionTimer, this, &ThisClass::FinishHitReaction, RangedLoopSeconds, false);
}
void AReelTrainingEnemy::PlayHitAudio_Implementation(int32 Seed)
{
    if (GetNetMode() == NM_DedicatedServer || !Definition || bEndingPlay) return;
    for (auto& Previous : ActiveHitAudio)
    {
        if (auto* Audio = Previous.Get()) Audio->FadeOut(.25f, 0.f);
    }
    ActiveHitAudio.Reset();
    FRandomStream Random(Seed);
    for (const auto& Layer : Definition->HitSoundLayers)
    {
        if (Layer.Clips.IsEmpty()) continue;
        auto* Clip = Layer.Clips[Random.RandRange(0, Layer.Clips.Num() - 1)].Get();
        if (!Clip) continue;
        // Register first, apply attenuation before Play; no transient 2D burst.
        auto* Audio = NewObject<UAudioComponent>(this);
        Audio->bAutoActivate = false;
        Audio->bAutoDestroy = true;
        Audio->bStopWhenOwnerDestroyed = true;
        Audio->SetupAttachment(GetRootComponent());
        Audio->SetSound(Clip);
        Audio->SetVolumeMultiplier(Layer.Volume);
        Audio->SetPitchMultiplier(Layer.Pitch);
        FSoundAttenuationSettings Settings;
        Settings.bAttenuate = true;
        Settings.bSpatialize = true;
        Settings.DistanceAlgorithm = EAttenuationDistanceModel::Custom;
        Settings.AttenuationShape = EAttenuationShape::Sphere;
        Settings.AttenuationShapeExtents = FVector::ZeroVector;
        Settings.FalloffDistance = Layer.MaxDistance;
        auto* Curve = Settings.CustomAttenuationCurve.GetRichCurve();
        for (const auto& Point : Layer.DistanceCurve)
        {
            const auto Handle = Curve->AddKey(Point.X, Point.Y);
            auto& Key = Curve->GetKey(Handle);
            Key.InterpMode = RCIM_Cubic;
            Key.TangentMode = RCTM_User;
            Key.ArriveTangent = Point.Z;
            Key.LeaveTangent = Point.W;
        }
        Audio->AdjustAttenuation(Settings);
        Audio->RegisterComponent();
        Audio->Play();
        ActiveHitAudio.Add(Audio);
    }
}

void AReelTrainingEnemy::BeginHitReaction()
{
    GetWorldTimerManager().ClearTimer(HitReactionTimer);
    RemoveSmashMotion();
    bPlayingStunLoop = false;
    bRecoveringFromStun = false;
    if (Definition && Definition->RangedVulnerableLoopMontage && AbilitySystem->GetCurrentMontage() == Definition->RangedVulnerableLoopMontage)
        AbilitySystem->CurrentMontageStop(.1f);
    if (!bOwnsHitReaction)
    {
        AbilitySystem->AddLooseGameplayTag(ReelPartyTags::State_EnemyHitReaction, 1, EGameplayTagReplicationState::TagOnly);
        bOwnsHitReaction = true;
    }
    const FGameplayTagContainer Attacks(ReelTags::Ability_Attack_Light);
    AbilitySystem->CancelAbilities(&Attacks);
    if (auto* AI = Cast<AReelRWBYAIController>(GetController()))
    {
        AI->StopMovement();
        AI->ClearFocus(EAIFocusPriority::Gameplay);
    }
    GetCharacterMovement()->StopMovementImmediately();
}
void AReelTrainingEnemy::PlayStunLoop()
{
    if (bPlayingStunLoop || !Definition || bReportedDeath || bEndingPlay) return;
    bPlayingStunLoop = true;
    if (Definition->StunnedLoopMontage)
        AbilitySystem->PlayMontage(nullptr, FGameplayAbilityActivationInfo(), Definition->StunnedLoopMontage, 1.f);
}
void AReelTrainingEnemy::DazeStateChanged(FGameplayTag Tag, int32 Count)
{
    if (!HasAuthority() || bReportedDeath || bEndingPlay || !Definition) return;
    if (Count > 0)
    {
        // Let the hit that filled daze finish, then enter the loop. Its duration never
        // changes DazeComponent's server deadline, even when subsequent hits restart it.
        if (!bOwnsHitReaction)
        {
            BeginHitReaction();
            PlayStunLoop();
        }
    }
    else StartStunRecovery();
}
void AReelTrainingEnemy::StartStunRecovery()
{
    BeginHitReaction();
    bRangedVulnerable = false;
    bRecoveringFromStun = true;
    if (Definition && Definition->StunnedRecoverMontage)
    {
        AbilitySystem->PlayMontage(nullptr, FGameplayAbilityActivationInfo(), Definition->StunnedRecoverMontage, 1.f);
        GetWorldTimerManager().SetTimer(HitReactionTimer, this, &ThisClass::FinishHitReaction,
            FMath::Max(.01f, Definition->StunnedRecoverMontage->GetPlayLength() - .1f), false);
    }
    else FinishHitReaction();
}
void AReelTrainingEnemy::RemoveSmashMotion()
{
    if (SmashRootMotionId) GetCharacterMovement()->RemoveRootMotionSourceByID(SmashRootMotionId);
    SmashRootMotionId = 0;
    bWaitingForSmashLanding = false;
}
void AReelTrainingEnemy::Landed(const FHitResult& Hit)
{
    Super::Landed(Hit);
    if (HasAuthority() && bWaitingForSmashLanding) StartSmashRecovery();
}
void AReelTrainingEnemy::StartSmashRecovery()
{
    RemoveSmashMotion();
    UAnimMontage* Montage = Definition ? Definition->SmashRecoverMontage.Get() : nullptr;
    if (Montage) AbilitySystem->PlayMontage(nullptr, FGameplayAbilityActivationInfo(), Montage, 1.f);
    const float Seconds = FMath::Max(1.1f, Montage ? Montage->GetPlayLength() : 0.f);
    GetWorldTimerManager().SetTimer(HitReactionTimer, this, &ThisClass::FinishHitReaction, Seconds, false);
}
void AReelTrainingEnemy::FinishHitReaction()
{
    GetWorldTimerManager().ClearTimer(HitReactionTimer);
    RemoveSmashMotion();
    if (!bReportedDeath && !bEndingPlay && Daze && Daze->IsStunned())
    {
        PlayStunLoop();
        return;
    }
    if (!bReportedDeath && !bEndingPlay && bRangedVulnerable)
    {
        StartStunRecovery();
        return;
    }
    bRangedVulnerable = false;
    bRecoveringFromStun = false;
    bPlayingStunLoop = false;
    if (bOwnsHitReaction)
    {
        if (Definition && Definition->RangedVulnerableLoopMontage && AbilitySystem->GetCurrentMontage() == Definition->RangedVulnerableLoopMontage)
            AbilitySystem->CurrentMontageStop(.1f);
        AbilitySystem->RemoveLooseGameplayTag(ReelPartyTags::State_EnemyHitReaction, 1, EGameplayTagReplicationState::TagOnly);
        bOwnsHitReaction = false;
        if (!bReportedDeath && GetCharacterMovement()->IsFalling()) GetCharacterMovement()->Velocity.Z = -1000.f;
    }
}
void AReelTrainingEnemy::Configure(UReelTrainingEnemyDefinition* Data, int32 Generation)
{
    if (!HasAuthority()) return;
    Definition = Data;
    SpawnGeneration = Generation;
    PawnData = Data ? Data->PawnData : nullptr;
    OnRep_Definition();
}
void AReelTrainingEnemy::OnRep_Definition()
{
    if (!Definition) return;
    PawnData = Definition->PawnData;
    bPassiveTraining = Definition->bPassive;
    CastChecked<UReelCharacterMovementComponent>(GetCharacterMovement())->bUseSourceGravity = Definition->bUseLegacyGravity;
    AIControllerClass = Definition->bPassive ? nullptr : AReelRWBYAIController::StaticClass();
    GetCapsuleComponent()->SetCapsuleSize(Definition->CapsuleRadius, Definition->CapsuleHalfHeight);
    GetMesh()->SetSkeletalMeshAsset(Definition->Mesh);
    GetMesh()->SetRelativeLocationAndRotation(Definition->MeshOffset, Definition->MeshRotation);
    GetMesh()->SetRelativeScale3D(FVector(Definition->MeshScale));
    GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    if (Definition->AnimClass)
        GetMesh()->SetAnimInstanceClass(Definition->AnimClass);
    else if (Definition->Idle) GetMesh()->PlayAnimation(Definition->Idle, true);
    if (bPassiveTraining)
    {
        GetCharacterMovement()->StopMovementImmediately();
        GetCharacterMovement()->DisableMovement();
    }
    if (HasActorBegunPlay())
    {
        Combat->Initialize(AbilitySystem, PawnData ? PawnData->CombatData : nullptr);
        Daze->Initialize(AbilitySystem, Definition->Rank, Definition->MaxDaze);
        ParryWindowChanged(ReelPartyTags::State_EnemyParryWindow,
            AbilitySystem->GetTagCount(ReelPartyTags::State_EnemyParryWindow));
    }
}
void AReelTrainingEnemy::BeginPlay()
{
    Super::BeginPlay();
    OnRep_Definition();
    AbilitySystem->AddAttributeSetSubobject(DazeAttributes.Get());
    Daze->Initialize(AbilitySystem, Definition ? Definition->Rank : EReelEnemyRank::Normal, Definition ? Definition->MaxDaze : 100.f);
    DeathHandle = AbilitySystem->GenericGameplayEventCallbacks.FindOrAdd(ReelTags::Event_Death).AddUObject(this, &ThisClass::Died);
    HitHandle = AbilitySystem->GenericGameplayEventCallbacks.FindOrAdd(ReelTags::Event_Hit).AddUObject(this, &ThisClass::ReceivedHit);
    DazeHandle = AbilitySystem->RegisterGameplayTagEvent(ReelPartyTags::State_Dazed).AddUObject(this, &ThisClass::DazeStateChanged);
    ParryWarningHandle = AbilitySystem->RegisterGameplayTagEvent(ReelPartyTags::State_EnemyParryWindow)
        .AddUObject(this, &ThisClass::ParryWindowChanged);
    ParryWindowChanged(ReelPartyTags::State_EnemyParryWindow,
        AbilitySystem->GetTagCount(ReelPartyTags::State_EnemyParryWindow));
    if (bPassiveTraining) GetCharacterMovement()->DisableMovement();
    if (!HasAuthority()) return;
    AbilitySystem->SetLooseGameplayTagCount(ReelPartyTags::State_PassiveTarget, bPassiveTraining ? 1 : 0, EGameplayTagReplicationState::TagOnly);
    AbilitySystem->SetNumericAttributeBase(UReelAttributeSet::GetMaxHealthAttribute(), Definition ? Definition->MaxHealth : 1000.f);
    AbilitySystem->SetNumericAttributeBase(UReelAttributeSet::GetCurrentHealthAttribute(), Attributes->GetMaxHealth());
    AbilitySystem->SetNumericAttributeBase(UReelAttributeSet::GetDefensePowerAttribute(), Definition ? Definition->Defense : 0.f);
    if (!bPassiveTraining)
    {
        // Attack data supplies damage, so no hidden base AttackPower is added to each hit.
        AbilitySystem->SetNumericAttributeBase(UReelAttributeSet::GetAttackPowerAttribute(), 0.f);
        GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        SpawnDefaultController();
    }
}
void AReelTrainingEnemy::Died(const FGameplayEventData* Event)
{
    if (!HasAuthority() || bReportedDeath) return;
    bReportedDeath = true;
    if (bDestroyImmediatelyOnDeath)
    {
        AbilitySystem->SetLooseGameplayTagCount(ReelTags::State_Dead,1,EGameplayTagReplicationState::TagOnly);
        Daze->HandleDeath();
        OnTrainingDeath.Broadcast();
        Destroy();
        return;
    }
    FinishHitReaction();
    AbilitySystem->SetLooseGameplayTagCount(ReelTags::State_Dead, 1, EGameplayTagReplicationState::TagOnly);
    const FGameplayTagContainer Attacks(ReelTags::Ability_Attack_Light);
    AbilitySystem->CancelAbilities(&Attacks);
    if (Definition && Definition->DeathMontage)
        AbilitySystem->PlayMontage(nullptr, FGameplayAbilityActivationInfo(), Definition->DeathMontage, 1.f);
    if (auto* AI = Cast<AReelRWBYAIController>(GetController()))
    {
        AI->UnPossess();
        AI->Destroy();
    }
    GetCharacterMovement()->StopMovementImmediately();
    GetCharacterMovement()->DisableMovement();
    if (!bPassiveTraining && Definition && Definition->Behavior && Definition->Behavior->bExplodeOnDeath)
        GetWorldTimerManager().SetTimer(ExplosionTimer, this, &ThisClass::ExplodeAfterDeath, .75f, false);
    Daze->HandleDeath();
    OnTrainingDeath.Broadcast();
    if (GetOwner() && GetOwner()->IsA<AReelTrainingEnemy>())
        SetLifeSpan(FMath::Max(3.f, Definition && Definition->DeathMontage ? Definition->DeathMontage->GetPlayLength() + .1f : 0.f));
}
void AReelTrainingEnemy::ExplodeAfterDeath()
{
    if (HasAuthority())
    {
        // BombCreep.OnDeath: one authority radial damage segment; presentation is a Blueprint concern.
        auto Spec = AbilitySystem->MakeOutgoingSpec(UReelDamageEffect::StaticClass(), 1.f, AbilitySystem->MakeEffectContext());
        if (Spec.IsValid())
        {
            Spec.Data->SetSetByCallerMagnitude(ReelTags::Data_Damage_Base, 30.f);
            for (TActorIterator<AReelPartyCharacter> It(GetWorld()); It; ++It)
                if (AReelRWBYAIController::IsLivingPartyTarget(*It) && FVector::DistSquared(GetActorLocation(), It->GetActorLocation()) < FMath::Square(350.f))
                    AbilitySystem->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), It->GetAbilitySystemComponent());
        }
    }
}
void AReelTrainingEnemy::SpawnMinions()
{
    if (!HasAuthority() || bPassiveTraining || !Definition || !Definition->Behavior) return;
    auto* Data = Definition->Behavior.Get();
    auto* Summon = Data->SummonedEnemy.Get();
    if (!Summon || Summon->bPassive || !Summon->EnemyClass) return;
    Summons.RemoveAll([](const AReelTrainingEnemy* Enemy) { return !IsValid(Enemy) || Enemy->IsActorBeingDestroyed(); });
    auto* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
    const int32 Maximum = FMath::Clamp(Data->MaxSummons, 0, 8);
    for (int32 Index = Summons.Num(); Index < Maximum; ++Index)
    {
        const FVector Offset = FVector(650.f,0.f,0.f).RotateAngleAxis(Index * 360.f / FMath::Max(1,Maximum), FVector::UpVector);
        FNavLocation Point;
        if (!Nav || !Nav->ProjectPointToNavigation(GetActorLocation() + Offset, Point, FVector(200,200,600))) continue;
        const FTransform Transform(GetActorRotation(), Point.Location + FVector(0,0,Summon->CapsuleHalfHeight + 5.f));
        auto* Enemy = GetWorld()->SpawnActorDeferred<AReelTrainingEnemy>(Summon->EnemyClass, Transform, this, nullptr,
            ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
        if (!Enemy) continue;
        Enemy->Configure(Summon, SpawnGeneration);
        Enemy->FinishSpawning(Transform);
        Summons.Add(Enemy);
    }
}
void AReelTrainingEnemy::EndPlay(const EEndPlayReason::Type Reason)
{
    bEndingPlay = true;
    ParryWindowChanged(ReelPartyTags::State_EnemyParryWindow, 0);
    for (auto& Active : ActiveHitAudio)
    {
        if (auto* Audio = Active.Get()) Audio->Stop();
    }
    ActiveHitAudio.Reset();
    FinishHitReaction();
    GetWorldTimerManager().ClearTimer(ExplosionTimer);
    if (HasAuthority())
    {
        AbilitySystem->CancelAllAbilities();
        // Owner-linked projectiles must not retain a dead enemy's effect context
        // into the next wave. Snapshot because Destroy mutates Children.
        const auto OwnedChildren=Children;
        for (AActor* Child : OwnedChildren)
            if (IsValid(Child) && Child->GetOwner()==this && !Child->IsA<AController>()) Child->Destroy();
        if (auto* AI = Cast<AReelRWBYAIController>(GetController())) { AI->UnPossess(); AI->Destroy(); }
        for (AReelTrainingEnemy* Enemy : Summons) if (IsValid(Enemy)) Enemy->Destroy();
    }
    Summons.Reset();
    AbilitySystem->GenericGameplayEventCallbacks.FindOrAdd(ReelTags::Event_Death).Remove(DeathHandle);
    AbilitySystem->GenericGameplayEventCallbacks.FindOrAdd(ReelTags::Event_Hit).Remove(HitHandle);
    AbilitySystem->RegisterGameplayTagEvent(ReelPartyTags::State_Dazed).Remove(DazeHandle);
    AbilitySystem->RegisterGameplayTagEvent(ReelPartyTags::State_EnemyParryWindow).Remove(ParryWarningHandle);
    Super::EndPlay(Reason);
}

void AReelTrainingEnemy::ParryWindowChanged(FGameplayTag Tag, int32 Count)
{
    if (Count <= 0 || bEndingPlay || !Definition)
    {
        if (IsValid(ParryWarningComponent))
        {
            ParryWarningComponent->DeactivateImmediate();
            ParryWarningComponent->DestroyComponent();
        }
        ParryWarningComponent = nullptr;
        return;
    }
    if (GetNetMode() == NM_DedicatedServer || IsValid(ParryWarningComponent)) return;
    if (Definition->ParryWarningEffect)
    {
        const bool bSocket = !Definition->ParryWarningSocket.IsNone() && GetMesh()->DoesSocketExist(Definition->ParryWarningSocket);
        const FVector Offset = Definition->ParryWarningOffset +
            (bSocket ? FVector::ZeroVector : FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * .6f));
        USceneComponent* Attach = bSocket ? GetMesh() : GetRootComponent();
        // Cosmetic lifetime follows the existing replicated eligibility tag, never a new attack timer.
        ParryWarningComponent = UNiagaraFunctionLibrary::SpawnSystemAttached(Definition->ParryWarningEffect,
            Attach, bSocket ? Definition->ParryWarningSocket : NAME_None, Offset, FRotator::ZeroRotator,
            EAttachLocation::KeepRelativeOffset, false, true, ENCPoolMethod::None, true);
        if (ParryWarningComponent) ParryWarningComponent->SetRelativeScale3D(FVector(Definition->ParryWarningScale));
    }
    if (Definition->ParryWarningSound)
        UGameplayStatics::SpawnSoundAttached(Definition->ParryWarningSound, GetRootComponent(), NAME_None,
            FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, true);
}
void AReelTrainingEnemy::SetBurrowed(bool bValue)
{
    if (!HasAuthority() || bPassiveTraining) return;
    bBurrowed = bValue;
    OnRep_Burrowed();
    ForceNetUpdate();
}
void AReelTrainingEnemy::OnRep_Burrowed()
{
    GetMesh()->SetVisibility(!bBurrowed, true);
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, bBurrowed ? ECR_Ignore : ECR_Block);
}
void AReelTrainingEnemy::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ThisClass, Definition);
    DOREPLIFETIME(ThisClass, SpawnGeneration);
    DOREPLIFETIME(ThisClass, bBurrowed);
}
AReelTrainingEnemySpawner::AReelTrainingEnemySpawner()
{
    bReplicates = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("SpawnPoint"));
}
void AReelTrainingEnemySpawner::BeginPlay()
{
    Super::BeginPlay();
    InitialTransform = GetActorTransform();
    if (HasAuthority() && bEnabledAtStart && !SpawnTarget())
        GetWorldTimerManager().SetTimer(ResetTimer, this, &ThisClass::ResetTarget, 1.f, false);
}
bool AReelTrainingEnemySpawner::SpawnTarget()
{
    if (!HasAuthority() || !Definition || IsValid(CurrentEnemy)) return false;
    TSubclassOf<AReelTrainingEnemy> Class = Definition->EnemyClass ? Definition->EnemyClass.Get() : AReelTrainingEnemy::StaticClass();
    auto* Enemy = GetWorld()->SpawnActorDeferred<AReelTrainingEnemy>(Class, InitialTransform, this, nullptr,
        ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!Enemy) return false;
    Enemy->Configure(Definition, ++Generation);
    Enemy->FinishSpawning(InitialTransform);
    CurrentEnemy = Enemy;
    DeathHandle = Enemy->OnTrainingDeath.AddUObject(this, &ThisClass::TargetDied);
    bResetPending = false;
    ForceNetUpdate();
    return true;
}
void AReelTrainingEnemySpawner::TargetDied()
{
    if (!HasAuthority() || bResetPending) return;
    bResetPending = true;
    const float DeathSeconds = Definition && Definition->DeathMontage ? Definition->DeathMontage->GetPlayLength() + .1f : 0.f;
    GetWorldTimerManager().SetTimer(ResetTimer, this, &ThisClass::ResetTarget, FMath::Max(FMath::Max(.1f, ResetSeconds), DeathSeconds), false);
}
void AReelTrainingEnemySpawner::ResetTarget()
{
    if (!HasAuthority()) return;
    if (IsValid(CurrentEnemy))
    {
        CurrentEnemy->OnTrainingDeath.Remove(DeathHandle);
        CurrentEnemy->Destroy();
    }
    CurrentEnemy = nullptr;
    if (!SpawnTarget()) GetWorldTimerManager().SetTimer(ResetTimer, this, &ThisClass::ResetTarget, 1.f, false);
}
void AReelTrainingEnemySpawner::EndPlay(const EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(ResetTimer);
    if (HasAuthority() && IsValid(CurrentEnemy))
    {
        CurrentEnemy->OnTrainingDeath.Remove(DeathHandle);
        CurrentEnemy->Destroy();
    }
    Super::EndPlay(Reason);
}
void AReelTrainingEnemySpawner::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ThisClass, CurrentEnemy);
    DOREPLIFETIME(ThisClass, Generation);
}

FVector AReelTrainingEnemy::GetHealthBarLocation() const
{
    // Prefer the model's head over its oversized navigation capsule.
    FVector Location = GetActorLocation();
    for (const FName Bone : {FName(TEXT("Bip01-Head")), FName(TEXT("Android-Head")), FName(TEXT("Boar_Head")), FName(TEXT("Ursa-Head"))})
    {
        if (GetMesh()->DoesSocketExist(Bone))
        {
            Location.Z = GetMesh()->GetSocketLocation(Bone).Z + 18.f;
            return Location;
        }
    }
    Location.Z += GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * .3f;
    return Location;
}
FVector AReelTrainingEnemy::GetDamageNumberLocation() const
{
    const float Floor = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    FVector Location = GetActorLocation();
    Location.Z = FMath::Lerp(Floor, GetHealthBarLocation().Z - 18.f, .65f);
    return Location;
}
