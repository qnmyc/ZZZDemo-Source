#pragma once
#include "PartyCombat/ReelPartyCombatData.h"

class AActor;

/** The ability's source clock owns entry events separately from live steering. */
struct FReelSourceTargetingSample
{
    TArray<int32> EnteredWindows;
    int32 ActiveWindow = INDEX_NONE;
    bool bForbidRotation = false;
    bool bMuteCamera = false;
};

struct FReelSourceTargetingRuntime
{
    void Reset(float MontageStartTime)
    {
        PreviousSourceTime=MontageStartTime;
        EnteredWindows.Reset();
    }

    FReelSourceTargetingSample Advance(const TArray<FReelTargetingWindow>& Windows,float SourceTime)
    {
        FReelSourceTargetingSample Result;
        // Landing may rewind this phase's clock. Preserve entered-event ownership
        // while letting the new clock evaluate its currently active window.
        const float SweepFrom=FMath::Min(PreviousSourceTime,SourceTime);
        for(int32 I=0;I<Windows.Num();++I)
        {
            const auto& W=Windows[I];
            if(W.UntilTime<=W.FromTime)continue;
            if(SourceTime>=W.FromTime && SourceTime<W.UntilTime)
            {
                Result.bForbidRotation|=W.bForbidRotation;
                Result.bMuteCamera|=W.bMuteCamera;
                if(W.Profile)Result.ActiveWindow=I;
            }
            // A long frame can cross both ends of a short zone. Its enter event
            // still runs once, but its ended rotation/camera policy is not active.
            if(W.Profile && !EnteredWindows.Contains(I) && W.FromTime<=SourceTime && W.UntilTime>SweepFrom)
            {
                EnteredWindows.Add(I);
                Result.EnteredWindows.Add(I);
            }
        }
        Result.EnteredWindows.Sort([&Windows](int32 A,int32 B)
        {
            return Windows[A].FromTime==Windows[B].FromTime ? A<B : Windows[A].FromTime<Windows[B].FromTime;
        });
        PreviousSourceTime=SourceTime;
        return Result;
    }

    static bool RequiresConfirmedTarget(EReelPartyAction Kind)
    {
        return Kind==EReelPartyAction::DefensiveAssist || Kind==EReelPartyAction::Chain;
    }

    static AActor* SelectInitialTarget(EReelPartyAction Kind,AActor* ConfirmedTarget,TFunctionRef<AActor*()> Acquire)
    {
        // An expired coordinator reference is intentionally null. It must never
        // turn a confirmed chain/parry into an attack on an unrelated enemy.
        if(RequiresConfirmedTarget(Kind))return ConfirmedTarget;
        return Kind==EReelPartyAction::Dodge ? nullptr : Acquire();
    }

private:
    float PreviousSourceTime=0.f;
    TSet<int32> EnteredWindows;
};
