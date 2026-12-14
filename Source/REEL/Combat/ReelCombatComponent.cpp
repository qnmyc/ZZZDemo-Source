#include "Combat/ReelCombatComponent.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelDamageExecution.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "Data/ReelMeleeData.h"
#include "Game/ReelFoundationGameMode.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimMontage.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "AbilitySystem/ReelLightAttackAbility.h"
#include "AbilitySystem/ReelCombatEffects.h"
#include "Combat/ReelTargetingComponent.h"
#include "Equipment/ReelEquipmentComponent.h"
#include "Equipment/ReelWeaponActor.h"
#include "Data/ReelWeaponDefinition.h"
#include "MotionWarpingComponent.h"
#include "Engine/OverlapResult.h"
#include "Player/ReelPlayerState.h"
#include "Progression/ReelProgressionComponent.h"
#include "Character/ReelEnemyCharacter.h"
#include "AI/ReelEnemyAIData.h"
#include "Player/ReelGASCharacter.h"
#include "PartyCombat/ReelTrainingEnemy.h"
namespace
{
void GainRage(UAbilitySystemComponent* ASC, float Amount)
{
    if (!ASC || !ASC->IsOwnerActorAuthoritative()) return;
    auto Spec = ASC->MakeOutgoingSpec(UReelRageGain::StaticClass(), 1.f, ASC->MakeEffectContext());
    if (Spec.IsValid()) { Spec.Data->SetSetByCallerMagnitude(ReelTags::Data_Rage_Gain, Amount); ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get()); }
}
}

UReelCombatComponent::UReelCombatComponent() { SetIsReplicatedByDefault(true); }
void UReelCombatComponent::Initialize(UReelAbilitySystemComponent* ASC, UReelMeleeData* InData)
{
    Data = InData;
    if (bDead) OnRep_Dead();
    if (AbilitySystem.Get() == ASC) return;
    Uninitialize();
    AbilitySystem = ASC;
    if (!ASC) return;
    HitHandle = ASC->GenericGameplayEventCallbacks.FindOrAdd(ReelTags::Event_Hit).AddUObject(this, &ThisClass::OnHit);
    DeathHandle = ASC->GenericGameplayEventCallbacks.FindOrAdd(ReelTags::Event_Death).AddUObject(this, &ThisClass::OnDeath);
    BlockHandle = ASC->GenericGameplayEventCallbacks.FindOrAdd(ReelTags::Event_Blocked).AddUObject(this, &ThisClass::OnResolution);
    ParryHandle = ASC->GenericGameplayEventCallbacks.FindOrAdd(ReelTags::Event_Parried).AddUObject(this, &ThisClass::OnResolution);
    EvadeHandle = ASC->GenericGameplayEventCallbacks.FindOrAdd(ReelTags::Event_Evaded).AddUObject(this, &ThisClass::OnResolution);
    StunHandle = ASC->RegisterGameplayTagEvent(ReelTags::State_Stunned).AddUObject(this, &ThisClass::OnStunChanged);
    BlockStateHandle = ASC->RegisterGameplayTagEvent(ReelTags::State_Blocking).AddUObject(this, &ThisClass::OnBlockChanged);
    if (const auto* Character = Cast<ACharacter>(GetOwner())) OriginalWalkSpeed = Character->GetCharacterMovement()->MaxWalkSpeed;
}
void UReelCombatComponent::Uninitialize()
{
    EndAttack();
    if (auto* ASC = AbilitySystem.Get())
    {
        ASC->GenericGameplayEventCallbacks.FindOrAdd(ReelTags::Event_Hit).Remove(HitHandle);
        ASC->GenericGameplayEventCallbacks.FindOrAdd(ReelTags::Event_Death).Remove(DeathHandle);
        ASC->GenericGameplayEventCallbacks.FindOrAdd(ReelTags::Event_Blocked).Remove(BlockHandle);
        ASC->GenericGameplayEventCallbacks.FindOrAdd(ReelTags::Event_Parried).Remove(ParryHandle);
        ASC->GenericGameplayEventCallbacks.FindOrAdd(ReelTags::Event_Evaded).Remove(EvadeHandle);
        ASC->RegisterGameplayTagEvent(ReelTags::State_Stunned).Remove(StunHandle);
        ASC->RegisterGameplayTagEvent(ReelTags::State_Blocking).Remove(BlockStateHandle);
    }
    AbilitySystem.Reset();
}
bool UReelCombatComponent::BeginAttack(bool bRadial)
{
    bRadialAttack = bRadial;
    if (!GetOwner()->HasAuthority()) { bAttackActive = true; return true; }
    auto* ASC = AbilitySystem.Get();
    if (!ASC || !Data || bDead || bAttackActive) return false;
    bAttackActive = true;
    HitActors.Reset();
    return true;
}
void UReelCombatComponent::EndAttack()
{
    TraceMesh.Reset();
    SourceRanges.Reset();
    SourcePrimary.Reset();
    SourceRangeTime = 0.f;
    ActiveAttack.Reset(); bCancelWindow = false;
    bAttackActive = false;
    CloseHitWindow();
    HitActors.Reset();
}
void UReelCombatComponent::SetTraceMesh(USkeletalMeshComponent* Mesh)
{
    if (GetOwner()->HasAuthority()) TraceMesh = Mesh;
}
void UReelCombatComponent::SetSourceRanges(const TArray<FReelAttackRange>& Ranges, AActor* Primary)
{
    SourceRanges = Ranges;
    SourcePrimary = Primary;
    SourceRangeTime = 0.f;
}
void UReelCombatComponent::OpenHitWindow()
{
    if (!GetOwner()->HasAuthority() || !bAttackActive || bDead || bHitWindowOpen) return;
    if (const auto* Character = Cast<ACharacter>(GetOwner()))
    {
        const auto* Mesh = TraceMesh.IsValid() ? TraceMesh.Get() : Character->GetMesh();
        PreviousTracePosition = Mesh->DoesSocketExist(Data->TraceSocket) ? Mesh->GetSocketLocation(Data->TraceSocket) : Character->GetActorLocation();
        PreviousTraceEnd = PreviousTracePosition;
        if (const auto* Equipment = Character->FindComponentByClass<UReelEquipmentComponent>())
            if (auto* Weapon = Equipment->GetWeapon()) { PreviousTracePosition = Weapon->GetTraceStart(); PreviousTraceEnd = Weapon->GetTraceEnd(); }
        bHitWindowOpen = true;
        TraceHitWindow();
    }
}
void UReelCombatComponent::CloseHitWindow() { bHitWindowOpen = false; }
void UReelCombatComponent::TraceHitWindow()
{
    auto* Character = Cast<ACharacter>(GetOwner());
    if (!Character || !Character->HasAuthority() || !bAttackActive || !bHitWindowOpen || bDead) return;
    const auto* Mesh = TraceMesh.IsValid() ? TraceMesh.Get() : Character->GetMesh();
    FVector Current = Mesh->DoesSocketExist(Data->TraceSocket) ? Mesh->GetSocketLocation(Data->TraceSocket) : Character->GetActorLocation();
    FVector CurrentEnd = Current;
    const auto* Equipment = Character->FindComponentByClass<UReelEquipmentComponent>();
    const auto* Definition = Equipment ? Equipment->GetDefinition() : nullptr;
    if (Equipment && Equipment->GetWeapon()) { Current = Equipment->GetWeapon()->GetTraceStart(); CurrentEnd = Equipment->GetWeapon()->GetTraceEnd(); }
    FCollisionObjectQueryParams Objects;
    Objects.AddObjectTypesToQuery(ECC_Pawn);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ReelMeleeTrace), false, Character);
    TArray<FHitResult> Hits;
    if (!SourceRanges.IsEmpty())
    {
        TArray<AActor*> Targets;
        FReelAttackRangeQuery::Gather(GetWorld(), FReelAttackRangeQuery::FeetFrame(Character),
            SourceRanges, SourceRangeTime, SourcePrimary.Get(), Targets);
        for (AActor* Target : Targets)
            Hits.Emplace(Target, Cast<UPrimitiveComponent>(Target->GetRootComponent()), Target->GetActorLocation(), FVector::UpVector);
    }
    else
    {
    GetWorld()->SweepMultiByObjectType(Hits, PreviousTracePosition, Current, FQuat::Identity, Objects, FCollisionShape::MakeSphere(Data->TraceRadius), Query);
    TArray<FHitResult> ReachHits;
    GetWorld()->SweepMultiByObjectType(ReachHits, CurrentEnd, CurrentEnd + Character->GetActorForwardVector() * (Definition ? Definition->TraceReach : Data->TraceReach),
        FQuat::Identity, Objects, FCollisionShape::MakeSphere(Data->TraceRadius), Query);
    Hits.Append(ReachHits);
    TArray<FHitResult> BladeHits;
    GetWorld()->SweepMultiByObjectType(BladeHits, PreviousTraceEnd, CurrentEnd, FQuat::Identity, Objects, FCollisionShape::MakeSphere(Data->TraceRadius), Query);
    Hits.Append(BladeHits);
    if (bRadialAttack)
    {
        TArray<FOverlapResult> Overlaps;
        GetWorld()->OverlapMultiByObjectType(Overlaps, Character->GetActorLocation(), FQuat::Identity, Objects, FCollisionShape::MakeSphere(220.f), Query);
        for (const auto& Overlap : Overlaps) if (auto* Actor = Overlap.GetActor())
        { FHitResult Hit(Actor, Cast<UPrimitiveComponent>(Overlap.GetComponent()), Actor->GetActorLocation(), FVector::UpVector); Hits.Add(Hit); }
    }
    }
    PreviousTracePosition = Current;
    PreviousTraceEnd = CurrentEnd;
    for (const FHitResult& Hit : Hits)
    {
        if (!bAttackActive) break;
        AActor* Target = Hit.GetActor();
        const APawn* TargetPawn = Cast<APawn>(Target);
        // Team identity survives unpossession while an outgoing party Pawn finishes its attack.
        const bool bPlayerSource = Character->IsA<AReelGASCharacter>() || Character->IsPlayerControlled();
        const bool bPlayerTarget = TargetPawn && (TargetPawn->IsA<AReelGASCharacter>() || TargetPawn->IsPlayerControlled());
        if (!TargetPawn || Target == Character || HitActors.Contains(Target) || bPlayerSource == bPlayerTarget) continue;
        auto* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
        if (!TargetASC || TargetASC->HasMatchingGameplayTag(ReelTags::State_Dead)) continue;
        FCollisionQueryParams Sight(Query);
        Sight.AddIgnoredActor(Target);
        FHitResult Obstruction;
        if (SourceRanges.IsEmpty() && GetWorld()->LineTraceSingleByChannel(Obstruction, Character->GetActorLocation(), Target->GetActorLocation() + FVector(0.f, 0.f, 15.f), ECC_Visibility, Sight)) continue;
        HitActors.Add(Target);
        // Warrior's MeleeHit boundary: sampling reports a verified hit; the active
        // ability owns the damage spec and consumes this server-local event.
        auto Context = AbilitySystem->MakeEffectContext();
        Context.AddHitResult(Hit, true);
        FGameplayEventData Event;
        Event.EventTag = ReelTags::Event_MeleeHit;
        Event.Instigator = Character;
        Event.Target = Target;
        Event.ContextHandle = Context;
        AbilitySystem->HandleGameplayEvent(Event.EventTag, &Event);
    }
}
void UReelCombatComponent::OnHit(const FGameplayEventData* Event)
{
    if (!GetOwner()->HasAuthority() || bDead || !Event) return;
    auto* SourceASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(const_cast<AActor*>(Event->Instigator.Get()));
    if (SourceASC && SourceASC != AbilitySystem.Get()) GainRage(SourceASC, 8.f);
    SetFeedback(EReelCombatOutcome::Hit);
    auto* ASC = AbilitySystem.Get();
    if (!ASC || ASC->GetNumericAttribute(UReelAttributeSet::GetCurrentHealthAttribute()) <= 0.f) return;
    GainRage(ASC, 5.f);
    if (ASC->HasMatchingGameplayTag(ReelTags::State_SuperArmor)) return;
    FGameplayTagContainer Cancel; Cancel.AddTag(ReelTags::Ability_Attack); Cancel.AddTag(ReelTags::Ability_Weapon_Special);
    ASC->CancelAbilities(&Cancel);
    MulticastHitReaction();
}
void UReelCombatComponent::MulticastHitReaction_Implementation()
{
    if (bDead || !Data || !Data->HitReactionAnimation) return;
    if (auto* Character = Cast<ACharacter>(GetOwner()))
        if (auto* Anim = Character->GetMesh()->GetAnimInstance())
            Anim->Montage_Play(UAnimMontage::CreateSlotAnimationAsDynamicMontage(Data->HitReactionAnimation, Data->MontageSlot, .05f, .08f, 1.5f), 1.5f);
}
void UReelCombatComponent::OnDeath(const FGameplayEventData* Event)
{
    if (!GetOwner()->HasAuthority() || bDead) return;
    bDead = true;
    if (const auto* Enemy = Cast<AReelEnemyCharacter>(GetOwner()); Enemy && Enemy->GrantsCombatRewards() && Enemy->GetAIData() && Event)
        if (auto* Source = Event->ContextHandle.GetOriginalInstigatorAbilitySystemComponent())
            if (auto* PS = Cast<AReelPlayerState>(Source->GetOwnerActor())) PS->GetProgression()->AddXP(Enemy->GetAIData()->XPReward*Enemy->GetEnemyLevel());
    EndAttack();
    if (auto* ASC = AbilitySystem.Get())
    {
        ASC->SetLooseGameplayTagCount(ReelTags::State_Dead, 1, EGameplayTagReplicationState::TagOnly);
        ASC->ClearInput();
        ASC->CancelAllAbilities();
        FGameplayTagContainer Clear; Clear.AddTag(ReelTags::State_Raging); Clear.AddTag(ReelTags::State_Invulnerable); Clear.AddTag(ReelTags::State_Stunned);
        ASC->RemoveActiveEffectsWithGrantedTags(Clear);
    }
    OnRep_Dead();
    GetOwner()->ForceNetUpdate();
    // Passive targets belong to their spawn point; the legacy GameMode must not schedule a second replacement.
    if (!GetOwner()->IsA<AReelTrainingEnemy>())
        if (auto* Mode = GetWorld()->GetAuthGameMode<AReelFoundationGameMode>()) Mode->QueueCombatRespawn(Cast<ACharacter>(GetOwner()));
}
void UReelCombatComponent::OnRep_Dead()
{
    if (!bDead) return;
    if (auto* Character = Cast<ACharacter>(GetOwner()))
    {
        Character->GetCharacterMovement()->StopMovementImmediately();
        Character->GetCharacterMovement()->DisableMovement();
        Character->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if (Data && Data->DeathAnimation) Character->GetMesh()->PlayAnimation(Data->DeathAnimation, false);
    }
}
void UReelCombatComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UReelCombatComponent, bDead);
    DOREPLIFETIME(UReelCombatComponent, Feedback);
    DOREPLIFETIME(UReelCombatComponent, AttackWarpTransform);
}
void UReelCombatComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    Uninitialize();
    Super::EndPlay(Reason);
}
void UReelCombatComponent::SetComboWindow(bool bOpen)
{
    if (ActiveAttack.IsValid()) ActiveAttack->ComboWindowChanged(bOpen);
}
void UReelCombatComponent::SetActiveAttack(UReelAttackAbility* Ability) { ActiveAttack = Ability; }
int32 UReelCombatComponent::GetActiveComboIndex() const { return ActiveAttack.IsValid() ? ActiveAttack->GetComboIndex() : -1; }
void UReelCombatComponent::PrepareAttackWarp()
{
    FVector Position = GetOwner()->GetActorLocation();
    FRotator Facing = GetOwner()->GetActorRotation();
    if (const auto* Targeting = GetOwner()->FindComponentByClass<UReelTargetingComponent>())
        if (auto* Target = Targeting->GetTarget())
        {
            const FVector Direction = (Target->GetActorLocation() - Position).GetSafeNormal2D();
            const FVector Desired = Target->GetActorLocation() - Direction * 110.f;
            const FVector Offset = (Desired - Position).GetClampedToMaxSize(150.f);
            Position += FVector(Offset.X, Offset.Y, 0.f); Facing = Direction.Rotation();
        }
    AttackWarpTransform = FTransform(Facing, Position);
    OnRep_Warp();
    if (GetOwner()->HasAuthority()) GetOwner()->ForceNetUpdate();
}
void UReelCombatComponent::OnRep_Warp()
{
    if (auto* Warp = GetOwner()->FindComponentByClass<UMotionWarpingComponent>())
        Warp->AddOrUpdateWarpTargetFromTransform(TEXT("AttackTarget"), AttackWarpTransform);
}
void UReelCombatComponent::SetFeedback(EReelCombatOutcome Outcome)
{
    Feedback.Outcome = Outcome; ++Feedback.Sequence; OnRep_Feedback(); GetOwner()->ForceNetUpdate();
}
void UReelCombatComponent::OnRep_Feedback()
{
    FeedbackTime = FPlatformTime::Seconds();
    OnFeedbackChanged.Broadcast();
}
void UReelCombatComponent::OnResolution(const FGameplayEventData* Event)
{
    if (!Event || !GetOwner()->HasAuthority() || bDead) return;
    const bool bParry = Event->EventTag == ReelTags::Event_Parried;
    const bool bEvade = Event->EventTag == ReelTags::Event_Evaded;
    SetFeedback(bEvade ? EReelCombatOutcome::Evaded : bParry ? EReelCombatOutcome::Parried : EReelCombatOutcome::Blocked);
    if (bEvade) return;
    GainRage(AbilitySystem.Get(), bParry ? 20.f : 3.f);
    if (bParry)
        if (auto* Source = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(const_cast<AActor*>(Event->Instigator.Get())))
        {
            Source->ApplyGameplayEffectToSelf(GetDefault<UReelStunEffect>(), 1.f, Source->MakeEffectContext());
            FGameplayTagContainer Cancel; Cancel.AddTag(ReelTags::Ability_Attack); Cancel.AddTag(ReelTags::Ability_Weapon_Special);
            Source->CancelAbilities(&Cancel);
        }
}
void UReelCombatComponent::OnStunChanged(FGameplayTag Tag, int32 Count)
{
    if (Count <= 0) return;
    if (auto* Character = Cast<ACharacter>(GetOwner())) Character->GetCharacterMovement()->StopMovementImmediately();
    if (GetOwner()->HasAuthority()) if (auto* ASC = AbilitySystem.Get())
    {
        ASC->ClearInput(); ASC->CancelAllAbilities();
    }
}
void UReelCombatComponent::OnBlockChanged(FGameplayTag Tag, int32 Count)
{
    if (auto* Character = Cast<ACharacter>(GetOwner())) Character->GetCharacterMovement()->MaxWalkSpeed = Count > 0 ? OriginalWalkSpeed * .4f : OriginalWalkSpeed;
}
