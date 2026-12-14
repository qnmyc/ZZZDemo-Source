#include "PartyCombat/ReelPartyAssetLibrary.h"
#include "Animation/ReelFootstepNotify.h"
#include "Animation/AnimSequence.h"

TArray<float> UReelPartyAssetLibrary::GetSourceFootstepTimes(UAnimSequence* Sequence)
{
    TArray<float> Times;
    if (Sequence)
        for (const FAnimNotifyEvent& Event : Sequence->Notifies)
            if (Event.Notify && Event.Notify->IsA<UReelFootstepNotify>()) Times.Add(Event.GetTime());
    return Times;
}

bool UReelPartyAssetLibrary::ConfigureSourceFootsteps(UAnimSequence* Sequence, const TArray<float>& Times)
{
#if WITH_EDITOR
    if (!Sequence || Times.IsEmpty()) return false;
    for (const float Time : Times)
        if (!FMath::IsFinite(Time) || Time < 0.f || Time >= Sequence->GetPlayLength()) return false;
    Sequence->Modify();
    Sequence->Notifies.RemoveAll([](const FAnimNotifyEvent& Event)
    {
        return Event.Notify && Event.Notify->IsA<UReelFootstepNotify>();
    });
    int32 TrackIndex = Sequence->AnimNotifyTracks.IndexOfByPredicate([](const FAnimNotifyTrack& Track)
    {
        return Track.TrackName == TEXT("SourceFootsteps");
    });
    if (TrackIndex == INDEX_NONE)
    {
        TrackIndex = Sequence->AnimNotifyTracks.Add(FAnimNotifyTrack(TEXT("SourceFootsteps"), FLinearColor::Green));
    }
    for (const float Time : Times)
    {
        FAnimNotifyEvent& Event = Sequence->Notifies.AddDefaulted_GetRef();
        Event.NotifyName = TEXT("RWBYStep");
        Event.Notify = NewObject<UReelFootstepNotify>(Sequence);
        Event.TrackIndex = TrackIndex;
        // Walk/run transition weights can remain below one half. The Pawn deduplicates simultaneous cues.
        Event.TriggerWeightThreshold = .05f;
        Event.Link(Sequence, Time);
        Event.TriggerTimeOffset = GetTriggerTimeOffsetForType(Sequence->CalculateOffsetForNotify(Time));
    }
    Sequence->RefreshCacheData();
    Sequence->PostEditChange();
    Sequence->MarkPackageDirty();
    return true;
#else
    return false;
#endif
}

bool UReelPartyAssetLibrary::ConfigureAnbiSprintSounds(UAnimSequence* Sequence)
{
#if WITH_EDITOR
    // Anbi Run_Loop events adapted to the imported 60 Hz sprint sequence.
    const TArray<float> Times = {1.f/60.f, 14.f/60.f, 4.f/60.f, 18.f/60.f};
    if (!ConfigureSourceFootsteps(Sequence, Times)) return false;
    int32 Count = 0;
    for (FAnimNotifyEvent& Event : Sequence->Notifies)
    {
        if (auto* Notify = Cast<UReelFootstepNotify>(Event.Notify))
        {
            const float Time = Event.GetTime();
            Notify->SoundKind = (FMath::IsNearlyEqual(Time, Times[0]) || FMath::IsNearlyEqual(Time, Times[1])) ? 1 : 2;
            Event.NotifyName = Notify->SoundKind == 1 ? TEXT("AnbiSprintStep") : TEXT("AnbiSprintArmor");
            ++Count;
        }
    }
    Sequence->RefreshCacheData();
    Sequence->PostEditChange();
    Sequence->MarkPackageDirty();
    return Count == 4;
#else
    return false;
#endif
}
