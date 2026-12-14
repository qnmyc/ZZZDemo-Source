#include "PartyCombat/ReelPartyCombatData.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"

bool FReelPartyActionStep::CanAcceptComboInput(float SourceTime, float PhaseFraction) const
{
    if (!bUseSourceTiming) return PhaseFraction >= ComboStart && PhaseFraction <= ComboEnd;
    if (SourceComboCloseTime > SourceComboOpenTime)
        return SourceTime >= SourceComboOpenTime && SourceTime < SourceComboCloseTime;
    return false;
}

float FReelPartyActionStep::ParryBufferSeconds(EReelPartyAction Next, float PhaseElapsed, float DefaultSeconds, float SlowDelay) const
{
    if (Next != EReelPartyAction::AssistFollowUp && Next != EReelPartyAction::Special && Next != EReelPartyAction::SpecialEX)
        return DefaultSeconds;

    // The input queue ages in server seconds, while the phase runs on the
    // slowed avatar clock. Only bridge to the first reachable authored opening.
    const float Rate = FMath::Max(.1f, PlayRate);
    const float SourceNow = PhaseElapsed * Rate + MontageStartTime;
    float Remaining = (SourceRecoveryEndTime - SourceNow) / Rate;
    if (bUseExplicitCancelWindows)
    {
        Remaining = TNumericLimits<float>::Max();
        for (const auto& Window : CancelWindows)
        {
            if (Window.Action != Next || Window.UntilTime <= SourceNow) continue;
            if (AutoAdvanceTime > 0.f && Window.FromTime >= AutoAdvanceTime) continue;
            Remaining = FMath::Min(Remaining, (Window.FromTime - SourceNow) / Rate);
        }
        if (Remaining == TNumericLimits<float>::Max()) return DefaultSeconds;
    }
    return FMath::Max(DefaultSeconds, FMath::Max(0.f, Remaining) + .15f) + SlowDelay;
}

FString UReelCombatActionData::GetConfigurationError() const
{
    FString Error;
    Validate(Error);
    return Error;
}

int32 UReelCombatActionData::FindPhaseIndex(FName Id) const
{
    return Id.IsNone() ? INDEX_NONE : Steps.IndexOfByPredicate([Id](const FReelPartyActionStep& Step){ return Step.PhaseId == Id; });
}

bool UReelCombatActionData::Validate(FString& Error) const
{
    if (ActionId.IsNone() || Steps.IsEmpty())
    {
        Error = TEXT("Action needs an ID and at least one phase.");
        return false;
    }
    if (!FMath::IsFinite(ParryRecoilDistance) || ParryRecoilDistance < 0.f ||
        (ParryRecoilDistance > 0.f && (Kind != EReelPartyAction::DefensiveAssist ||
        !FMath::IsFinite(ParryRecoilSeconds) || ParryRecoilSeconds <= 0.f ||
        !FMath::IsFinite(ParryRecoilPoseTime) || ParryRecoilPoseTime < 0.f ||
        ParryRecoilPoseTime + ParryRecoilSeconds > Steps[0].SourceRecoveryEndTime)))
    {
        Error = TEXT("Parry recoil must fit inside the existing defensive recovery.");
        return false;
    }
    TSet<FName> PhaseIds;
    if(!StationaryEntryPhase.IsNone() && FindPhaseIndex(StationaryEntryPhase)==INDEX_NONE)
    {Error=TEXT("Stationary entry names a missing phase.");return false;}
    for (const FReelPartyActionStep& Step : Steps)
    {
        if (Step.PhaseId.IsNone() || PhaseIds.Contains(Step.PhaseId))
        {
            Error=TEXT("Every phase needs a unique ID for deterministic completion branches.");
            return false;
        }
        PhaseIds.Add(Step.PhaseId);
    }
    for (const FReelPartyActionStep& Step : Steps)
    {
        if ((!Step.HeldNextPhase.IsNone() && FindPhaseIndex(Step.HeldNextPhase)==INDEX_NONE) ||
            (!Step.ReleasedNextPhase.IsNone() && FindPhaseIndex(Step.ReleasedNextPhase)==INDEX_NONE) ||
            (!Step.ComboNextPhase.IsNone() && FindPhaseIndex(Step.ComboNextPhase)==INDEX_NONE) ||
            (!Step.CompletionNextPhase.IsNone() && FindPhaseIndex(Step.CompletionNextPhase)==INDEX_NONE))
        {
            Error=TEXT("A held/released phase branch names a missing phase.");return false;
        }
        if (!Step.HeldNextPhase.IsNone() && Step.ReleasedNextPhase.IsNone())
        {
            Error=TEXT("Held actions require an explicit release phase.");return false;
        }
        const float ClipDuration=Step.Montage ? Step.Montage->GetPlayLength() : Step.SourceAnimation ? Step.SourceAnimation->GetPlayLength() : 0.f;
        const auto ValidWindow=[ClipDuration](float From,float Until){return FMath::IsFinite(From) && FMath::IsFinite(Until) && From>=0.f && Until>From && Until<=ClipDuration+.001f;};
        TSet<FName> AnchorNames;
        float PreviousProgressTime=-1.f;
        for(const auto& Event:Step.ProgressEvents)
        {
            if(Event.Counter.IsNone() || !FMath::IsFinite(Event.Amount) || Event.Amount<=0.f ||
                !FMath::IsFinite(Event.Time) || Event.Time<0.f || Event.Time>=ClipDuration || Event.Time<PreviousProgressTime)
            {Error=TEXT("Action progress events need positive increments and ordered source times.");return false;}
            PreviousProgressTime=Event.Time;
        }
        for(const auto& Anchor:Step.WorldAnchors)
        {
            if(Anchor.Name.IsNone() || AnchorNames.Contains(Anchor.Name) || Anchor.FeetOffset.ContainsNaN() ||
                !FMath::IsFinite(Anchor.Time) || Anchor.Time<0.f || Anchor.Time>=ClipDuration)
            {Error=TEXT("Phase anchors need unique names and finite source times and offsets.");return false;}
            AnchorNames.Add(Anchor.Name);
        }
        for(const auto& Branch:Step.InputBranches)
            if(FindPhaseIndex(Branch.NextPhase)==INDEX_NONE || !ValidWindow(Branch.FromTime,Branch.UntilTime) ||
                (Branch.ProgressGate!=EReelPhaseInputGate::Any && (Branch.ProgressCounter.IsNone() || !FMath::IsFinite(Branch.ProgressThreshold) || Branch.ProgressThreshold<=0.f)) ||
                (Branch.bUseMoveDirection && (!FMath::IsFinite(Branch.MoveDirectionFrom) || !FMath::IsFinite(Branch.MoveDirectionUntil) ||
                    Branch.MoveDirectionFrom<0.f || Branch.MoveDirectionUntil>360.f || Branch.MoveDirectionUntil<=Branch.MoveDirectionFrom)))
            {Error=TEXT("Input branch needs a named phase and a bounded source window.");return false;}
        for(const auto& Exit:Step.ActionExits)
            if(Exit.NextPhase.IsNone() || !ValidWindow(Exit.FromTime,Exit.UntilTime))
            {Error=TEXT("Action exit needs a destination phase and bounded source window.");return false;}
        for(const auto& Window:Step.CancelWindows)
            if(!ValidWindow(Window.FromTime,Window.UntilTime)){Error=TEXT("Invalid source cancel window.");return false;}
        for(const auto& Window:Step.StateWindows)
            if(!Window.State.IsValid() || !ValidWindow(Window.FromTime,Window.UntilTime)){Error=TEXT("Invalid phase-owned state window.");return false;}
        if(!FMath::IsFinite(Step.SwitchOpenTime) || !FMath::IsFinite(Step.PerfectDodgeSeconds) || Step.PerfectDodgeSeconds<0.f)
        {Error=TEXT("Invalid source switch or perfect-dodge window.");return false;}
        for (const auto& Range : Step.AttackRanges)
        {
            if (!Range.HasValidGeometry() ||
                !FMath::IsFinite(Range.FromTime) || !FMath::IsFinite(Range.UntilTime) ||
                Range.FromTime < 0.f || Range.UntilTime <= Range.FromTime)
            {
                Error = TEXT("Source attack ranges need finite positive geometry and ordered times.");
                return false;
            }
        }
        for (const auto& Hit : Step.HitEvents)
        {
            if(!FMath::IsFinite(Hit.ActiveUntil) || Hit.ActiveUntil<0.f || Hit.MaxHitsPerTarget<0 ||
                !FMath::IsFinite(Hit.HitInterval) || Hit.HitInterval<0.f ||
                (Hit.ActiveUntil>0.f && (Hit.ActiveUntil<=Hit.Time || Hit.ActiveUntil>ClipDuration+.001f ||
                    (Hit.MaxHitsPerTarget!=1 && Hit.HitInterval<=0.f) ||
                    (Hit.Delivery!=EReelHitDelivery::MeleeSweep && Hit.Delivery!=EReelHitDelivery::Area))))
            {Error=TEXT("Persistent hits need a valid lifetime, delivery and repeat limit.");return false;}
            if (Hit.SourceEvent.IsNone() || !FMath::IsFinite(Hit.DamageScale) || Hit.DamageScale<0.f ||
                !FMath::IsFinite(Hit.Daze) || Hit.Daze<0.f || !FMath::IsFinite(Hit.KnockUpSpeed) || Hit.KnockUpSpeed<0.f ||
                !FMath::IsFinite(Hit.HitGravityAcceleration) || Hit.HitGravityAcceleration<0.f ||
                !FMath::IsFinite(Hit.HitFlightDuration) || Hit.HitFlightDuration<0.f ||
                (Hit.HitGravityAcceleration>0.f && (Hit.KnockUpSpeed<=0.f || Hit.HitFlightDuration<=0.f)) ||
                !FMath::IsFinite(Hit.ProjectileSpeed) || Hit.ProjectileSpeed<0.f ||
                !FMath::IsFinite(Hit.ProjectileRadius) || Hit.ProjectileRadius<0.f ||
                !FMath::IsFinite(Hit.ProjectileRange) || Hit.ProjectileRange<0.f ||
                !FMath::IsFinite(Hit.AttackerHitStop) || Hit.AttackerHitStop< -1.f ||
                !FMath::IsFinite(Hit.VictimHitStop) || Hit.VictimHitStop< -1.f ||
                ((Hit.Delivery==EReelHitDelivery::Area || Hit.Delivery==EReelHitDelivery::MeleeSweep) && Hit.Ranges.IsEmpty()))
            { Error=TEXT("Every source hit needs its identity, finite damage and reaction, and contact geometry.");return false; }
            for (const auto& Range : Hit.Ranges)
            {
                if(!Range.Anchor.IsNone() && !Step.WorldAnchors.ContainsByPredicate([&](const FReelPhaseWorldAnchor& A){return A.Name==Range.Anchor && A.Time<=Hit.Time;}))
                {Error=TEXT("A hit references an anchor that has not been created at its source frame.");return false;}
                if (!Range.HasValidGeometry() || !FMath::IsFinite(Range.FromTime) || !FMath::IsFinite(Range.UntilTime) ||
                    Range.FromTime<0.f || Range.UntilTime<=Range.FromTime || Hit.Time<Range.FromTime || Hit.Time>=Range.UntilTime)
                { Error=TEXT("Source hit geometry must be valid and active at its scheduled time.");return false; }
            }
        }
        if ((!Step.HitEvents.IsEmpty() && !Step.ShotTimes.IsEmpty()) ||
            (Step.HitDelivery == EReelHitDelivery::Area && Step.AttackRanges.IsEmpty() && Step.HitEvents.IsEmpty()) ||
            !FMath::IsFinite(Step.TargetAcquisitionRange) || Step.TargetAcquisitionRange <= 0.f)
        {
            Error = TEXT("Invalid source ranged targeting mode.");
            return false;
        }
        if (!FMath::IsFinite(Step.MontageStartTime) || Step.MontageStartTime < 0.f ||
            (Step.MontageStartTime > 0.f && (!Step.Montage || Step.MontageStartTime >= Step.Montage->GetPlayLength())) ||
            (Step.bRecoveryStartsOnLanding && (!Step.bUseSourceTiming || Step.SourceRecoveryEndTime <= 0.f || Step.bCompleteOnLanding)))
        {
            Error = TEXT("Invalid source clip offset or landing-relative recovery.");
            return false;
        }
        if (!FMath::IsFinite(Step.KnockUpSpeed) || Step.KnockUpSpeed < 0.f)
        {
            Error = TEXT("Invalid target lift configuration.");
            return false;
        }
        if ((Step.bIndependentEcho && !Step.EchoAnimation) ||
            (!Step.EchoHitTimes.IsEmpty() && (!Step.bIndependentEcho || Step.EchoDamageRadius <= 0.f || !Step.bDealsDamage)))
        {
            Error = TEXT("Independent clone damage needs an animation, radius and damage-enabled phase.");
            return false;
        }
        float PreviousEchoHit = -1.f;
        for (float Time : Step.EchoHitTimes)
        {
            if (!FMath::IsFinite(Time) || Time < 0.f || Time <= PreviousEchoHit || Time > 10.f)
            {
                Error = TEXT("Clone damage times must be ordered, unique and bounded to ten seconds.");
                return false;
            }
            PreviousEchoHit = Time;
        }
        if ((Step.bUseSourceTiming && (Step.SourceComboOpenTime < 0.f || Step.SourceComboCloseTime < Step.SourceComboOpenTime ||
            Step.SourceRecoveryEndTime < 0.f || (Step.SourceRecoveryEndTime > 0.f &&
            (!Step.Montage || Step.SourceRecoveryEndTime > Step.Montage->GetPlayLength())))) ||
            Step.AutoAdvanceTime < 0.f || (Step.AutoAdvanceTime > 0.f &&
            ((Step.CompletionNextPhase.IsNone() && Step.HeldNextPhase.IsNone() && (&Step == &Steps.Last() || !Step.bContinueWithoutInput)) ||
                !Step.Montage || Step.AutoAdvanceTime >= Step.Montage->GetPlayLength())) ||
            Step.ComboEnd < Step.ComboStart || Step.ComboEnd > 1.f)
        {
            Error = TEXT("Invalid source timing window or automatic handoff.");
            return false;
        }
        if ((Step.bLaunchFromGround && !Step.VerticalTravelSpeed) ||
            (Step.bCompleteOnLanding && (!Step.bLaunchFromGround || !Step.bUseSourceTiming)))
        {
            Error = TEXT("Ground lift needs a vertical curve; landing completion also needs source timing.");
            return false;
        }
        if (Step.VerticalTravelSpeed && (Step.TravelDistance != 0.f ||
            (Step.SourceAnimation && Step.SourceAnimation->bEnableRootMotion)))
        {
            Error = TEXT("Vertical action velocity cannot overlap extracted root motion or fixed travel.");
            return false;
        }
        if (Step.AttackTravelSpeed && (Step.TravelDistance != 0.f ||
            (Step.SourceAnimation && Step.SourceAnimation->bEnableRootMotion)))
        {
            Error = TEXT("Attack travel curve cannot overlap scripted travel or animation root motion.");
            return false;
        }
        if (Step.UsesShotSchedule())
        {
            const float Duration = Step.Montage ? Step.Montage->GetPlayLength() :
                Step.SourceAnimation ? Step.SourceAnimation->GetPlayLength() : 0.f;
            if (Step.ProjectileCount < 1 || Step.ProjectileCount > 16 || Step.GetShotCount() > 256 ||
                !FMath::IsFinite(Step.ProjectileSpeed) || Step.ProjectileSpeed <= 0.f ||
                !FMath::IsFinite(Step.ShotRange) || Step.ShotRange <= 0.f ||
                !FMath::IsFinite(Step.ProjectileRadius) || Step.ProjectileRadius <= 0.f)
            {
                Error = TEXT("Shot phase needs valid projectile geometry and a bounded release schedule.");
                return false;
            }
            float Previous = -1.f;
            for (int32 Index = 0; Index < Step.GetShotCount(); ++Index)
            {
                const float Time = Step.GetShotTime(Index);
                if (!FMath::IsFinite(Time) || Time < Step.MontageStartTime || Time < Previous ||
                    (Step.HitEvents.IsEmpty() && Time==Previous) || Time >= Duration)
                {
                    Error = TEXT("Hit times must be ordered and inside the played interval; legacy shots must also be unique.");
                    return false;
                }
                Previous = Time;
            }
        }
        if ((!Step.Montage && !Step.SourceAnimation) || Step.PlayRate <= 0.f ||
            Step.HitStart < 0.f || Step.HitEnd > 1.f || Step.HitStart > Step.HitEnd ||
            Step.ComboStart < 0.f || Step.ComboStart > 1.f || Step.CancelStart < 0.f || Step.CancelStart > 1.f)
        {
            Error = FString::Printf(TEXT("Invalid animation or windows in %s / %s."), *ActionId.ToString(), *Step.PhaseId.ToString());
            return false;
        }
        if (Step.TravelDistance != 0.f && Step.SourceAnimation && Step.SourceAnimation->bEnableRootMotion)
        {
            Error = TEXT("A phase cannot apply scripted travel and extracted root motion together.");
            return false;
        }
    }
    return true;
}

const UReelCombatActionData* UReelPartyMemberDefinition::FindAction(EReelPartyAction Kind) const
{
    for (const UReelCombatActionData* Action : Actions)
    {
        if (Action && Action->Kind == Kind) return Action;
    }
    return nullptr;
}
