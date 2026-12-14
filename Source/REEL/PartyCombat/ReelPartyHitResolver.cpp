#include "PartyCombat/ReelPartyHitResolver.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelPartyComponent.h"
#include "PartyCombat/ReelPartyCombatData.h"
#include "PartyCombat/ReelDazeComponent.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "PartyCombat/ReelTrainingEnemy.h"
#include "PartyCombat/ReelCombatEffectContext.h"
#include "PartyCombat/ReelPartyPlayerState.h"
#include "PartyCombat/ReelPartyCharacter.h"

bool FReelPartyHitResolver::Apply(AReelPartyMemberState* Source, const UReelCombatActionData* Action,
    int32 Phase, uint32 ActionInstance, AActor* Target, const FGameplayEffectSpecHandle& Damage, const FHitResult* Hit, int32 HitOrdinal, int32 RepeatOrdinal)
{
    if (!IsValid(Source) || !Source->HasAuthority() || !IsValid(Target) || !Action ||
        !Action->Steps.IsValidIndex(Phase) || !Action->Steps[Phase].bDealsDamage || !Damage.IsValid()) return false;
    auto* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
    if (!TargetASC || TargetASC->HasMatchingGameplayTag(ReelTags::State_Dead)) return false;
    auto* Daze = Target->FindComponentByClass<UReelDazeComponent>();
    const bool bAlreadyStunned = Daze && Daze->IsStunned();
    const float PreviousHealth = TargetASC->GetNumericAttribute(UReelAttributeSet::GetCurrentHealthAttribute());
    const auto& Step = Action->Steps[Phase];
    const FReelPartyHitEvent* SourceHit=Step.HitEvents.IsValidIndex(HitOrdinal/16) ? &Step.HitEvents[HitOrdinal/16] : nullptr;
    FGameplayEffectSpec Spec(*Damage.Data.Get());
    if (SourceHit) Spec.SetSetByCallerMagnitude(ReelTags::Data_Damage_Scale,SourceHit->DamageScale);
    auto Context = Spec.GetContext().Duplicate();
    uint32 HitSerial=0;
    if (Context.Get() && Context.Get()->GetScriptStruct()->IsChildOf(FReelCombatEffectContext::StaticStruct()))
    {
        auto* Reaction = static_cast<FReelCombatEffectContext*>(Context.Get());
        Reaction->KnockUpSpeed = SourceHit ? SourceHit->KnockUpSpeed : Step.KnockUpSpeed;
        Reaction->HitGravityAcceleration = SourceHit ? SourceHit->HitGravityAcceleration : 0.f;
        Reaction->HitFlightDuration = SourceHit ? SourceHit->HitFlightDuration : 0.f;
        Reaction->bSmashTarget = SourceHit ? SourceHit->bSmashTarget : Step.bSmashTarget;
        Reaction->bHeavyImpact = SourceHit ? SourceHit->bHeavyImpact : Step.bHeavyImpact;
        Reaction->ActionInstance = ActionInstance;
        Reaction->HitId += HitOrdinal;
        if(RepeatOrdinal>0)Reaction->HitId=static_cast<int32>(HashCombineFast(static_cast<uint32>(Reaction->HitId),static_cast<uint32>(RepeatOrdinal)));
        HitSerial=Reaction->HitId;
        const EReelHitDelivery Delivery=SourceHit ? SourceHit->Delivery : Step.HitDelivery;
        Reaction->bRangedReaction = Delivery==EReelHitDelivery::Hitscan || Delivery==EReelHitDelivery::Projectile;
        Reaction->bCounterReaction = Action->Kind == EReelPartyAction::DodgeCounter;
    }
    if (Hit) Context.AddHitResult(*Hit, true);
    Spec.SetContext(Context);
    Source->GetASC()->ApplyGameplayEffectSpecToTarget(Spec, TargetASC);
    if (TargetASC->GetNumericAttribute(UReelAttributeSet::GetCurrentHealthAttribute()) >= PreviousHealth) return false;
    Source->PlayConfirmedImpact(const_cast<UReelCombatActionData*>(Action),Phase,
        FVector_NetQuantize(Hit ? FVector(Hit->ImpactPoint) : Target->GetActorLocation()),FMath::Rand());

    FReelCombatFeedbackMessage Feedback;
    Feedback.Source = Source->Avatar;
    Feedback.Target = Target;
    Feedback.Player = Source->GetPartyPlayerState() ? Source->GetPartyPlayerState()->GetPlayerController() : nullptr;
    Feedback.Action = ActionInstance;
    Feedback.Phase = Phase;
    Feedback.HitSerial=HitSerial;
    if(SourceHit){Feedback.AttackerHitStop=SourceHit->AttackerHitStop;Feedback.VictimHitStop=SourceHit->VictimHitStop;}
    const bool bHeavyImpact=SourceHit ? SourceHit->bHeavyImpact : Step.bHeavyImpact;
    Feedback.Kind = bHeavyImpact ? EReelCombatFeedback::HeavyHit : EReelCombatFeedback::Hit;
    Source->ConfirmCombatFeedback(Feedback);
    Source->AddResources(Action->EnergyPerHit, Action->DecibelsPerHit);
    auto* Party = Source->GetParty();
    if (Party) Party->RegisterConfirmedHit();
    if (TargetASC->HasMatchingGameplayTag(ReelTags::State_Dead) || !Daze) return true;
    Daze->AddDaze(Source->GetASC(), SourceHit ? SourceHit->Daze : Step.Daze);
    if (bHeavyImpact && bAlreadyStunned && Party)
    {
        if (Action->Kind == EReelPartyAction::Chain) Party->ConfirmChainHit(Daze, Source, ActionInstance);
        else Party->TryStartChain(Daze, Source, ActionInstance);
    }
    return true;
}
