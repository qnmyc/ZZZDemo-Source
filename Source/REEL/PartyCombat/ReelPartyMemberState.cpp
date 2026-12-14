#include "PartyCombat/ReelPartyMemberState.h"
#include "Combat/ReelHitFlightComponent.h"
#include "PartyCombat/ReelPartyPlayerState.h"
#include "PartyCombat/ReelPartyComponent.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyActionAbility.h"
#include "PartyCombat/ReelPartyHandoffAbility.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "PartyCombat/ReelFighterAttributeSet.h"
#include "PartyCombat/ReelPartyEffects.h"
#include "PartyCombat/ReelPartyTags.h"
#include "PartyCombat/ReelPartyClock.h"
#include "PartyCombat/ReelCombatEffectContext.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Net/UnrealNetwork.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "GameFramework/CharacterMovementComponent.h"

void AReelPartyMemberState::PlayConfirmedImpact_Implementation(UReelCombatActionData* Action, int32 Phase, FVector_NetQuantize Location, int32 Seed)
{
    if (GetNetMode()==NM_DedicatedServer || !Action || !Action->Steps.IsValidIndex(Phase)) return;
    FRandomStream Random(Seed);
    for (const auto& Layer : Action->Steps[Phase].ImpactSoundLayers)
    {
        if (Layer.Clips.IsEmpty()) continue;
        auto* Clip=Layer.Clips[Random.RandRange(0,Layer.Clips.Num()-1)].Get();
        if (!Clip) continue;
        auto* Attenuation=NewObject<USoundAttenuation>(this);
        auto& Settings=Attenuation->Attenuation;
        Settings.DistanceAlgorithm=EAttenuationDistanceModel::Custom;
        Settings.AttenuationShapeExtents=FVector::ZeroVector;
        Settings.FalloffDistance=Layer.MaxDistance;
        auto* Curve=Settings.CustomAttenuationCurve.GetRichCurve();
        for (auto& Point : Layer.DistanceCurve)
        {
            auto& Key=Curve->GetKey(Curve->AddKey(Point.X,Point.Y));
            Key.InterpMode=RCIM_Cubic;Key.TangentMode=RCTM_User;
            Key.ArriveTangent=Point.Z;Key.LeaveTangent=Point.W;
        }
        UGameplayStatics::PlaySoundAtLocation(this,Clip,Location,Layer.Volume,Layer.Pitch,0.f,Attenuation);
    }
}

AReelPartyMemberState::AReelPartyMemberState()
{
    bReplicates = true;
    bAlwaysRelevant = true;
    bReplicateUsingRegisteredSubObjectList = true;
    SetNetUpdateFrequency(60.f);
    AbilitySystem = CreateDefaultSubobject<UReelAbilitySystemComponent>(TEXT("MemberASC"));
    AbilitySystem->SetIsReplicated(true);
    AbilitySystem->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);
    Attributes = CreateDefaultSubobject<UReelAttributeSet>(TEXT("Attributes"));
    Resources = CreateDefaultSubobject<UReelFighterAttributeSet>(TEXT("Resources"));
}
UAbilitySystemComponent* AReelPartyMemberState::GetAbilitySystemComponent() const { return AbilitySystem; }
AReelPartyPlayerState* AReelPartyMemberState::GetPartyPlayerState() const { return Cast<AReelPartyPlayerState>(GetOwner()); }
UReelPartyComponent* AReelPartyMemberState::GetParty() const
{
    const auto* Player = GetPartyPlayerState();
    return Player ? Player->GetParty() : nullptr;
}
void AReelPartyMemberState::Initialize(AReelPartyPlayerState* Player, UReelPartyMemberDefinition* Data)
{
    if (!HasAuthority() || bInitialized || !Player || !Data) return;
    SetOwner(Player);
    Definition = Data;
    AbilitySystem->SetTagRelationshipMapping(Data->TagRelationships);
    RefreshContext();
    AbilitySystem->AddAttributeSetSubobject(Attributes.Get());
    AbilitySystem->AddAttributeSetSubobject(Resources.Get());
    // Only initial base values are assigned here. Gameplay changes use effects.
    AbilitySystem->SetNumericAttributeBase(UReelAttributeSet::GetMaxHealthAttribute(), FMath::Max(1.f, Data->MaxHealth));
    AbilitySystem->SetNumericAttributeBase(UReelAttributeSet::GetCurrentHealthAttribute(), Attributes->GetMaxHealth());
    AbilitySystem->SetNumericAttributeBase(UReelAttributeSet::GetAttackPowerAttribute(), Data->Attack);
    AbilitySystem->SetNumericAttributeBase(UReelAttributeSet::GetDefensePowerAttribute(), Data->Defense);
    DeathHandle = AbilitySystem->GenericGameplayEventCallbacks.FindOrAdd(ReelTags::Event_Death).AddUObject(this, &ThisClass::OnDeath);
    HitHandle = AbilitySystem->GenericGameplayEventCallbacks.FindOrAdd(ReelTags::Event_Hit).AddUObject(this, &ThisClass::OnHit);
    for (UReelCombatActionData* Action : Data->Actions)
    {
        if (!Action) continue;
        const bool bEntry = Action->Kind == EReelPartyAction::QuickAssist || Action->Kind == EReelPartyAction::DefensiveAssist ||
            Action->Kind == EReelPartyAction::EvasiveAssist || Action->Kind == EReelPartyAction::Chain;
        UClass* AbilityClass = Action->AbilityClass ? Action->AbilityClass.Get() :
            bEntry ? UReelPartyEntryAbility::StaticClass() : UReelPartyActionAbility::StaticClass();
        FGameplayAbilitySpec Spec(AbilityClass, 1, INDEX_NONE, Action);
        Spec.GetDynamicSpecSourceTags().AddTag(ReelPartyTags::ActionTag(static_cast<uint8>(Action->Kind)));
        Grants.AddAbilitySpecHandle(AbilitySystem->GiveAbility(Spec));
    }
    // One persistent grant per member; source data and handle share the same
    // lifetime as that member's other abilities, never the transient Pawn.
    Grants.AddAbilitySpecHandle(AbilitySystem->GiveAbility(FGameplayAbilitySpec(UReelPartyHandoffAbility::StaticClass(), 1, INDEX_NONE, Data)));
    bInitialized = true;
    ForceNetUpdate();
}
void AReelPartyMemberState::RefreshContext()
{
    if (auto* Player = GetPartyPlayerState())
    {
        // InitAbilityActorInfo resets montage replication; never repeat it for unchanged bindings.
        if (AbilitySystem->GetOwnerActor() != Player || AbilitySystem->GetAvatarActor() != Avatar)
        {
            AbilitySystem->InitAbilityActorInfo(Player, Avatar);
        }
    }
}
void AReelPartyMemberState::AttachAvatar(AReelPartyCharacter* Pawn)
{
    if (!HasAuthority() || !Pawn || Pawn->GetMember() != this) return;
    if (Avatar && Avatar != Pawn) return;
    if (Avatar != Pawn)
    {
        Avatar = Pawn;
        ++AvatarGeneration;
    }
    RefreshContext();
    Pawn->RefreshMemberBinding();
    ForceNetUpdate();
}
void AReelPartyMemberState::DetachAvatar(AReelPartyCharacter* Pawn)
{
    if (!Pawn || Avatar != Pawn || AbilitySystem->GetAvatarActor() != Pawn) return;
    AbilitySystem->ClearInput();
    AbilitySystem->CancelAllAbilities();
    // Preserve the PlayerState owner, attributes and active effect handles.
    AbilitySystem->SetAvatarActor(nullptr);
    Avatar = nullptr;
    if (HasAuthority() && Presence != EReelMemberPresence::Dead) SetPresence(EReelMemberPresence::OffField);
    ForceNetUpdate();
}
void AReelPartyMemberState::SetPresence(EReelMemberPresence NewPresence)
{
    if (!HasAuthority()) return;
    Presence = NewPresence;
    if (Avatar) Avatar->UpdatePresenceCollision();
    AbilitySystem->SetLooseGameplayTagCount(ReelPartyTags::State_Outgoing,
        Presence == EReelMemberPresence::Outgoing ? 1 : 0, EGameplayTagReplicationState::TagOnly);
    OnChanged.Broadcast();
    ForceNetUpdate();
}
bool AReelPartyMemberState::IsAlive() const
{
    return Attributes->GetCurrentHealth() > 0.f && Presence != EReelMemberPresence::Dead;
}
bool AReelPartyMemberState::IsControlled() const
{
    const auto* Party = GetParty();
    return Party && Party->GetCurrentMember() == this && Presence == EReelMemberPresence::Controlled;
}
FGameplayAbilitySpecHandle AReelPartyMemberState::FindActionSpec(EReelPartyAction Kind) const
{
    const FGameplayTag Tag = ReelPartyTags::ActionTag(static_cast<uint8>(Kind));
    for (const FGameplayAbilitySpec& Spec : AbilitySystem->GetActivatableAbilities())
    {
        if (Spec.GetDynamicSpecSourceTags().HasTagExact(Tag)) return Spec.Handle;
    }
    return FGameplayAbilitySpecHandle();
}
bool AReelPartyMemberState::ActivateAction(EReelPartyAction Kind, bool bCoordinator)
{
    TGuardValue<bool> Guard(bCoordinatorActivation, HasAuthority() && bCoordinator);
    const FGameplayAbilitySpecHandle Spec = FindActionSpec(Kind);
    const FGameplayAbilitySpec* AbilitySpec = AbilitySystem->FindAbilitySpecFromHandle(Spec);
    if (!AbilitySpec || !AbilitySpec->Ability) return false;
    const UGameplayAbility* Ability = AbilitySpec->GetPrimaryInstance();
    if (!Ability) Ability = AbilitySpec->Ability;
    // UE may return true after dispatching ClientTryActivateAbility, before checking
    // a remote owner's LocalPredicted ability. Validate this explicit request first.
    if (!Ability->CanActivateAbility(Spec, AbilitySystem->AbilityActorInfo.Get())) return false;
    return AbilitySystem->TryActivateAbility(Spec);
}
void AReelPartyMemberState::ConfirmEntry(FGameplayAbilitySpecHandle Spec, FPredictionKey PredictionKey)
{
    if (!HasAuthority() || !Avatar) return;
    EntryConfirmation.Spec=Spec;
    EntryConfirmation.PredictionKey=PredictionKey;
    EntryConfirmation.Avatar=Avatar;
    EntryConfirmation.StartedAt=ReelPartyServerTime(GetWorld());
    ForceNetUpdate();
}
bool AReelPartyMemberState::IsEntryConfirmed(FGameplayAbilitySpecHandle Spec, const FPredictionKey& PredictionKey, const AReelPartyCharacter* Pawn) const
{
    return Pawn && EntryConfirmation.Avatar==Pawn && EntryConfirmation.Spec==Spec &&
        EntryConfirmation.PredictionKey==PredictionKey;
}
bool AReelPartyMemberState::CanStartAction(EReelPartyAction Kind) const
{
    if (!IsAlive() || !Avatar || !IsControlled()) return false;
    const bool bEntryAction = Kind == EReelPartyAction::QuickAssist || Kind == EReelPartyAction::DefensiveAssist ||
        Kind == EReelPartyAction::EvasiveAssist || Kind == EReelPartyAction::Chain;
    if (Avatar->IsCameraEntering() && !bCoordinatorActivation && !bEntryAction) return false;
    if (const auto* Party = GetParty(); HasAuthority() && Party && (Party->ChainSession.bSelecting || Party->ChainSession.bExecuting))
    {
        if (Kind != EReelPartyAction::Chain || !bCoordinatorActivation) return false;
    }
    if (Kind == EReelPartyAction::AssistFollowUp) return HasFollowUp();
    if (Kind == EReelPartyAction::DodgeCounter) return HasDodgeCounter();
    if (Kind == EReelPartyAction::QuickAssist || Kind == EReelPartyAction::DefensiveAssist ||
        Kind == EReelPartyAction::EvasiveAssist || Kind == EReelPartyAction::Chain)
    {
        // Clients may receive server-started presentation. They cannot authorize these actions.
        return !HasAuthority() || bCoordinatorActivation;
    }
    return true;
}
bool AReelPartyMemberState::StartHandoff(const FTransform& Destination, bool bRetreat)
{
    if (!HasAuthority() || !IsAlive() || !Avatar || !Definition || Destination.ContainsNaN()) return false;
    if (bRetreat ? Presence != EReelMemberPresence::Retiring : !IsControlled()) return false;
    FGameplayEventData Event;
    Event.EventTag = bRetreat ? ReelPartyTags::Event_HandoffExit : ReelPartyTags::Event_HandoffEntry;
    Event.Instigator = Avatar;
    Event.Target = Avatar;
    Event.EventMagnitude = ReelPartyServerTime(GetWorld());
    auto* Location = new FGameplayAbilityTargetData_LocationInfo();
    Location->SourceLocation.LocationType = EGameplayAbilityTargetingLocationType::LiteralTransform;
    Location->SourceLocation.LiteralTransform = Avatar->GetActorTransform();
    Location->TargetLocation.LocationType = EGameplayAbilityTargetingLocationType::LiteralTransform;
    Location->TargetLocation.LiteralTransform = Destination;
    Event.TargetData.Add(Location);
    return AbilitySystem->HandleGameplayEvent(Event.EventTag, &Event) > 0;
}
void AReelPartyMemberState::AddResources(float Energy, float Decibels)
{
    if (!HasAuthority() || !IsAlive()) return;
    auto Spec = AbilitySystem->MakeOutgoingSpec(UReelPartyResourceEffect::StaticClass(), 1.f, AbilitySystem->MakeEffectContext());
    if (Spec.IsValid())
    {
        Spec.Data->SetSetByCallerMagnitude(ReelPartyTags::Data_Energy, Energy);
        Spec.Data->SetSetByCallerMagnitude(ReelPartyTags::Data_Decibels, Decibels);
        AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
    }
}
void AReelPartyMemberState::OnActionFinished(EReelPartyAction Kind, bool bCancelled)
{
    if (!HasAuthority()) return;
    if (Kind == EReelPartyAction::Chain)
    {
        if (auto* Party = GetParty())
        {
            if (bCancelled) Party->EndChain();
            else Party->OnChainActionFinished(this);
        }
    }
    if (Presence == EReelMemberPresence::Outgoing && Avatar) Avatar->CompleteOutgoingAction();
}
float AReelPartyMemberState::BeginDefenseTime(AActor* ParriedOpponent)
{
    if (!HasAuthority() || !IsValid(Avatar)) return 0.f;
    const auto* Feedback = UReelCombatFeedbackComponent::Find(Avatar->GetController());
    const auto* S = Feedback ? Feedback->GetSettings() : GetDefault<UReelCombatCameraSettings>();
    FReelDefenseTime Event;
    Event.Center = Avatar->GetActorLocation();
    Event.Start = ReelPartyServerTime(GetWorld());
    Event.Stop = ParriedOpponent ? FMath::Max(0.f,S->ParryHitStop) : 0.f;
    Event.Rate = FMath::Clamp(ParriedOpponent ? S->ParrySlowRate : S->PerfectDodgeSlowRate,.01f,1.f);
    Event.Hold = FMath::Max(0.f,ParriedOpponent ? S->ParrySlowHold : S->PerfectDodgeSlowHold);
    Event.Release = FMath::Max(0.f,S->DefenseSlowRelease);
    ConfirmDefenseTime(Event, Avatar, ParriedOpponent);
    return Event.RemainingDelay(0.f);
}
void AReelPartyMemberState::ConfirmDefenseTime_Implementation(FReelDefenseTime Event, AActor* Fighter, AActor* Opponent)
{
    LatestDefense = Event;
    if (auto* Time = GetWorld()->GetSubsystem<UReelCombatTimeSubsystem>())
        Time->AddDefense(Event, Fighter, Opponent);
}
float AReelPartyMemberState::RemainingDefenseDelay() const
{
    return LatestDefense.RemainingDelay(FMath::Max(0.f,ReelPartyServerTime(GetWorld())-LatestDefense.Start));
}
void AReelPartyMemberState::OpenFollowUp(float Seconds)
{
    if (HasAuthority()) FollowUpUntil = ReelPartyServerTime(GetWorld()) + FMath::Max(0.f, Seconds);
}
void AReelPartyMemberState::OpenDodgeCounter(float Seconds)
{
    if (HasAuthority())
    {
        DodgeCounterUntil = ReelPartyServerTime(GetWorld()) + FMath::Max(0.f, Seconds);
        PerfectDodgeNoticeUntil = ReelPartyServerTime(GetWorld()) + 1.f;
        OnRep_PerfectDodgeNotice(); // RepNotifies are not invoked locally on the authority.
        ForceNetUpdate();
    }
}
void AReelPartyMemberState::OnRep_PerfectDodgeNotice()
{
    if (!IsValid(Avatar) || !Avatar->IsLocallyControlled() || !IsPerfectDodgeNoticeActive()) return;
    if (auto* Feedback = UReelCombatFeedbackComponent::Find(Avatar->GetController()))
        Feedback->NotifyPerfectDodge(Avatar);
}
bool AReelPartyMemberState::IsPerfectDodgeNoticeActive() const { return IsControlled() && IsAlive() && PerfectDodgeNoticeUntil > ReelPartyServerTime(GetWorld()); }
bool AReelPartyMemberState::HasFollowUp() const { return FollowUpUntil > ReelPartyServerTime(GetWorld()); }
bool AReelPartyMemberState::HasDodgeCounter() const { return DodgeCounterUntil > ReelPartyServerTime(GetWorld()); }
void AReelPartyMemberState::ConsumeFollowUp() { if (HasAuthority()) FollowUpUntil = 0.f; }
void AReelPartyMemberState::ConsumeDodgeCounter() { if (HasAuthority()) DodgeCounterUntil = 0.f; }
void AReelPartyMemberState::OnHit(const FGameplayEventData* Event)
{
    if (!HasAuthority() || !IsAlive() || !IsControlled() || !Event) return;
    const auto* Context = Event->ContextHandle.Get();
    if (!Context || !Context->GetScriptStruct()->IsChildOf(FReelCombatEffectContext::StaticStruct())) return;
    const auto* CombatContext = static_cast<const FReelCombatEffectContext*>(Context);
    AActor* Causer = Context->GetEffectCauser();
    const bool bFront = !Causer || !Avatar || FVector::DotProduct(Avatar->GetActorForwardVector(),
        Causer->GetActorLocation() - Avatar->GetActorLocation()) >= 0.f;
    const bool bCanReact = Avatar && !AbilitySystem->HasMatchingGameplayTag(ReelTags::State_SuperArmor);
    if (bCanReact) Avatar->StopActionRecovery();
    // Only an authored launch event requests the airborne reaction. Ordinary
    // damage and quick-assist eligibility do not imply a knock-up.
    if (bCanReact && CombatContext->KnockUpSpeed > 0.f)
    {
        // A launch owns movement immediately; the independent entry root motion
        // must not drag the hit reaction back to its old destination.
        if (Avatar->IsCameraEntering())
            if (const auto* Handoff = AbilitySystem->FindAbilitySpecFromClass(UReelPartyHandoffAbility::StaticClass()))
                AbilitySystem->CancelAbilityHandle(Handoff->Handle);
        AbilitySystem->CancelAllAbilities();
        if (auto* Flight = Avatar->FindComponentByClass<UReelHitFlightComponent>())
            Flight->Launch(CombatContext->KnockUpSpeed, CombatContext->HitGravityAcceleration, CombatContext->HitFlightDuration);
        Avatar->PlayHitFlyPresentation(bFront);
    }
    else if (bCanReact && !Avatar->GetCharacterMovement()->IsFalling() && Definition)
    {
        const FName ReactionName(*FString::Printf(TEXT("Hit_%s_%s"),CombatContext->bHeavyImpact ? TEXT("H") : TEXT("L"),
            bFront ? TEXT("F") : TEXT("B")));
        if (const auto* Reaction = Definition->GroundHitReactions.Find(ReactionName); Reaction && Reaction->Montage)
        {
            AbilitySystem->CancelAllAbilities();
            Avatar->ClearBufferedCombatInput();
            AbilitySystem->RemoveActiveGameplayEffect(HitReactionEffect);
            auto Spec = AbilitySystem->MakeOutgoingSpec(UReelPartyTimedEffect::StaticClass(),1.f,AbilitySystem->MakeEffectContext());
            if (Spec.IsValid())
            {
                Spec.Data->SetSetByCallerMagnitude(ReelPartyTags::Data_Duration,FMath::Max(.01f,Reaction->RecoverySeconds));
                Spec.Data->DynamicGrantedTags.AddTag(ReelTags::State_Stunned);
                HitReactionEffect = AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
            }
            // GAS replicates the reaction montage; its original non-voice SFX are montage cues.
            AbilitySystem->PlayMontage(nullptr,FGameplayAbilityActivationInfo(),Reaction->Montage,1.f);
            Avatar->ClientPlayGroundHit(Reaction->Montage,ReelPartyServerTime(GetWorld()));
            Avatar->BeginActionRecovery(Reaction->Montage);
        }
    }
    if (!CombatContext->bOpensQuickAssist) return;
    AActor* Source = Context->GetEffectCauser() ? Context->GetEffectCauser() : Context->GetOriginalInstigator();
    if (auto* Party = GetParty()) Party->OpenAssistOpportunity(Source, CombatContext->ActionInstance, 1.5f, false, false, 0);
}
void AReelPartyMemberState::OnDeath(const FGameplayEventData* Event)
{
    if (!HasAuthority() || Presence == EReelMemberPresence::Dead) return;
    SetPresence(EReelMemberPresence::Dead);
    AbilitySystem->SetLooseGameplayTagCount(ReelTags::State_Dead, 1, EGameplayTagReplicationState::TagOnly);
    AbilitySystem->ClearInput();
    AbilitySystem->CancelAllAbilities();
    FollowUpUntil = DodgeCounterUntil = 0.f;
    if (Avatar) Avatar->StopActionRecovery();
    if (auto* Party = GetParty()) Party->MemberDied(this);
}
void AReelPartyMemberState::OnRep_Context()
{
    if (Definition) AbilitySystem->SetTagRelationshipMapping(Definition->TagRelationships);
    RefreshContext();
    if (Avatar) Avatar->RefreshMemberBinding();
    OnChanged.Broadcast();
    if (auto* Party = GetParty()) Party->OnPartyChanged.Broadcast();
}
void AReelPartyMemberState::OnRep_Owner()
{
    Super::OnRep_Owner();
    OnRep_Context();
}
void AReelPartyMemberState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ThisClass, Definition);
    DOREPLIFETIME(ThisClass, Avatar);
    DOREPLIFETIME(ThisClass, Presence);
    DOREPLIFETIME(ThisClass, AvatarGeneration);
    DOREPLIFETIME_CONDITION(ThisClass, EntryConfirmation, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ThisClass, FollowUpUntil, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ThisClass, DodgeCounterUntil, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ThisClass, PerfectDodgeNoticeUntil, COND_OwnerOnly);
}
void AReelPartyMemberState::EndPlay(const EEndPlayReason::Type Reason)
{
    AbilitySystem->GenericGameplayEventCallbacks.FindOrAdd(ReelTags::Event_Death).Remove(DeathHandle);
    AbilitySystem->GenericGameplayEventCallbacks.FindOrAdd(ReelTags::Event_Hit).Remove(HitHandle);
    AbilitySystem->ClearInput();
    if (HasAuthority())
    {
        Grants.TakeFromAbilitySystem(AbilitySystem);
        if (Avatar) Avatar->Destroy();
    }
    Super::EndPlay(Reason);
}

void AReelPartyMemberState::ConfirmCombatFeedback_Implementation(FReelCombatFeedbackMessage Message)
{
    UReelCombatFeedbackComponent::Publish(Message);
}
void AReelPartyMemberState::ConfirmAssistFeedback_Implementation(FReelCombatFeedbackMessage Message)
{
    UReelCombatFeedbackComponent::Publish(Message);
}
