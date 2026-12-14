#include "PartyCombat/ReelDazeComponent.h"
#include "Camera/ReelCombatTimeSubsystem.h"
#include "PartyCombat/ReelPartyComponent.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelPartyTags.h"
#include "PartyCombat/ReelPartyClock.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "GameplayEffectExtension.h"
#include "Net/UnrealNetwork.h"

void UReelDazeAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
    Super::PreAttributeChange(Attribute, NewValue);
    if (Attribute == GetMaxDazeAttribute()) NewValue = FMath::Max(1.f, NewValue);
    if (Attribute == GetDazeAttribute()) NewValue = FMath::Clamp(NewValue, 0.f, GetMaxDaze());
}
void UReelDazeAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
    Super::PostGameplayEffectExecute(Data);
    SetDaze(FMath::Clamp(GetDaze(), 0.f, GetMaxDaze()));
}
void UReelDazeAttributeSet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION_NOTIFY(ThisClass, Daze, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(ThisClass, MaxDaze, COND_None, REPNOTIFY_Always);
}
void UReelDazeAttributeSet::OnRep_Daze(const FGameplayAttributeData& Old) { GAMEPLAYATTRIBUTE_REPNOTIFY(ThisClass, Daze, Old); }
void UReelDazeAttributeSet::OnRep_MaxDaze(const FGameplayAttributeData& Old) { GAMEPLAYATTRIBUTE_REPNOTIFY(ThisClass, MaxDaze, Old); }

UReelDazeComponent::UReelDazeComponent()
{
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickInterval = .05f;
}
void UReelDazeComponent::Initialize(UAbilitySystemComponent* ASC, EReelEnemyRank InRank, float Maximum)
{
    if (auto* Old = AbilitySystem.Get()) Old->GetGameplayAttributeValueChangeDelegate(UReelDazeAttributeSet::GetDazeAttribute()).Remove(DazeHandle);
    AbilitySystem = ASC;
    Rank = InRank;
    if (!ASC) return;
    if (GetOwner()->HasAuthority()) ASC->SetNumericAttributeBase(UReelDazeAttributeSet::GetMaxDazeAttribute(), FMath::Max(1.f, Maximum));
    DazeHandle = ASC->GetGameplayAttributeValueChangeDelegate(UReelDazeAttributeSet::GetDazeAttribute()).AddUObject(this, &ThisClass::ValueChanged);
}
void UReelDazeComponent::AddDaze(UAbilitySystemComponent* Source, float Amount)
{
    auto* ASC = AbilitySystem.Get();
    if (!GetOwner()->HasAuthority() || !ASC || !Source || bDead || bStunned || Amount <= 0.f) return;
    // Instant effects have no persistent UObject to replicate. The resulting attribute is replicated.
    UGameplayEffect* Effect = NewObject<UGameplayEffect>(GetTransientPackage());
    Effect->DurationPolicy = EGameplayEffectDurationType::Instant;
    auto& Modifier = Effect->Modifiers.AddDefaulted_GetRef();
    Modifier.Attribute = UReelDazeAttributeSet::GetDazeAttribute();
    Modifier.ModifierOp = EGameplayModOp::Additive;
    Modifier.ModifierMagnitude = FScalableFloat(Amount);
    FGameplayEffectSpec Spec(Effect, Source->MakeEffectContext(), 1.f);
    Source->ApplyGameplayEffectSpecToTarget(Spec, ASC);
}
void UReelDazeComponent::ValueChanged(const FOnAttributeChangeData& Data)
{
    OnDazeChanged.Broadcast();
    auto* ASC = AbilitySystem.Get();
    if (!GetOwner()->HasAuthority() || !ASC || bDead || bStunned || Data.NewValue < ASC->GetNumericAttribute(UReelDazeAttributeSet::GetMaxDazeAttribute())) return;
    bStunned = true;
    ++StunCycle;
    UsedSteps = 0;
    UsedMembers.Reset();
    TriggeredActions.Reset();
    StunEndsAt = ReelPartyServerTime(GetWorld()) + StunSeconds;
    ASC->SetLooseGameplayTagCount(ReelPartyTags::State_Dazed, 1, EGameplayTagReplicationState::TagOnly);
    GetOwner()->ForceNetUpdate();
}
int32 UReelDazeComponent::GetLimit(int32 AliveCount) const
{
    if (AliveCount < 2) return 0;
    return AliveCount < 3 ? 1 : static_cast<int32>(Rank) + 1;
}
bool UReelDazeComponent::CanUseMember(const AReelPartyMemberState* Member, int32 AliveCount) const
{
    if (!bStunned || bDead || ReelPartyServerTime(GetWorld()) >= StunEndsAt ||
        !Member || !Member->IsAlive() || !Member->Definition || UsedSteps >= GetLimit(AliveCount)) return false;

    const FName Id = Member->Definition->MemberId;
    // On the third consecutive pick the first attacker is a reserve again.
    // Release clears this history even when a stun still has steps left.
    return !UsedMembers.Contains(Id) ||
        (UsedSteps == 2 && UsedMembers.Num() == 2 && UsedMembers[0] == Id);
}
bool UReelDazeComponent::TryReserve(UReelPartyComponent* Party, AReelPartyMemberState* TriggerMember, uint32 ActionId)
{
    if (!GetOwner()->HasAuthority() || !Party || !TriggerMember || !bStunned || bDead ||
        ReservedParty.IsValid() || ReelPartyServerTime(GetWorld()) >= StunEndsAt || UsedSteps >= GetLimit(Party->GetAliveMemberCount())) return false;
    const FString Key = FString::Printf(TEXT("%s:%u"), *TriggerMember->GetPathName(), ActionId);
    if (TriggeredActions.Contains(Key)) return false;
    TriggeredActions.Add(Key);
    ReservedParty = Party;
    ReservedAt = ReelPartyServerTime(GetWorld());
    return true;
}
bool UReelDazeComponent::ConsumeStep(AReelPartyMemberState* Member, int32 AliveCount)
{
    if (!GetOwner()->HasAuthority() || !CanUseMember(Member, AliveCount) || ReservedParty.Get() != Member->GetParty()) return false;
    ++UsedSteps;
    UsedMembers.Add(Member->Definition->MemberId);
    GetOwner()->ForceNetUpdate();
    return true;
}
void UReelDazeComponent::Release(UReelPartyComponent* Party)
{
    if (!GetOwner()->HasAuthority() || ReservedParty.Get() != Party) return;
    ReservedParty.Reset();
    // Member reuse is scoped to the uninterrupted chain; the stun's total budget is retained.
    UsedMembers.Reset();
    GetOwner()->ForceNetUpdate();
}
void UReelDazeComponent::HandleDeath()
{
    if (!GetOwner()->HasAuthority() || bDead) return;
    bDead = true;
    if (auto* Party = ReservedParty.Get()) Party->EndChain();
    FinishStun();
}
void UReelDazeComponent::FinishStun()
{
    bStunned = false;
    ReservedParty.Reset();
    if (auto* ASC = AbilitySystem.Get())
    {
        ASC->SetLooseGameplayTagCount(ReelPartyTags::State_Dazed, 0, EGameplayTagReplicationState::TagOnly);
        ASC->SetNumericAttributeBase(UReelDazeAttributeSet::GetDazeAttribute(), 0.f);
    }
    GetOwner()->ForceNetUpdate();
    OnDazeChanged.Broadcast();
}
void UReelDazeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* Tick)
{
    Super::TickComponent(DeltaTime, TickType, Tick);
    if (GetOwner()->HasAuthority() && VisionRate < 1.f && ReelPartyServerTime(GetWorld()) >= VisionEndsAt)
    {
        VisionRate = 1.f;
        OnRep_Vision();
        GetOwner()->ForceNetUpdate();
    }
    if (!GetOwner()->HasAuthority() || !bStunned || bDead) return;
    const float Now = ReelPartyServerTime(GetWorld());
    // The entire stun cycle has one deadline; opening or cancelling a QTE cannot extend it.
    if (Now >= StunEndsAt)
    {
        if (auto* Party = ReservedParty.Get()) Party->EndChain();
        FinishStun();
    }
}
void UReelDazeComponent::ApplyExtremeVision(float Rate, float Seconds)
{
    if (!GetOwner()->HasAuthority() || Seconds <= 0.f) return;
    VisionRate = FMath::Clamp(Rate, .05f, 1.f);
    VisionEndsAt = ReelPartyServerTime(GetWorld()) + Seconds;
    OnRep_Vision();
    GetOwner()->ForceNetUpdate();
}
void UReelDazeComponent::OnRep_Vision()
{
    if (GetWorld() && GetWorld()->IsGameWorld())
        GetWorld()->GetSubsystem<UReelCombatTimeSubsystem>()->Pulse(GetOwner(), TEXT("ExtremeVision"), VisionRate,
            FMath::Max(0.f, VisionEndsAt-ReelPartyServerTime(GetWorld())));
}
void UReelDazeComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ThisClass, Rank);
    DOREPLIFETIME(ThisClass, UsedSteps);
    DOREPLIFETIME(ThisClass, UsedMembers);
    DOREPLIFETIME(ThisClass, bStunned);
    DOREPLIFETIME(ThisClass, StunCycle);
    DOREPLIFETIME(ThisClass, StunEndsAt);
    DOREPLIFETIME(ThisClass, VisionRate);
    DOREPLIFETIME(ThisClass, VisionEndsAt);
}
void UReelDazeComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (GetOwner()->HasAuthority()) HandleDeath();
    if (auto* ASC = AbilitySystem.Get()) ASC->GetGameplayAttributeValueChangeDelegate(UReelDazeAttributeSet::GetDazeAttribute()).Remove(DazeHandle);
    Super::EndPlay(Reason);
}
