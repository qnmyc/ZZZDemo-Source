#include "Camera/ReelCombatTimeSubsystem.h"
#include "Camera/ReelCombatCameraSettings.h"
#include "PartyCombat/ReelPartyComponent.h"
#include "PartyCombat/ReelPartyClock.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelTrainingEnemy.h"
#include "PartyCombat/ReelPartyProjectile.h"
#include "PartyCombat/ReelPartyEcho.h"
#include "Animation/ReelSourcePresentation.h"
#include "AI/ReelEnemyProjectile.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"

float UReelCombatTimeSubsystem::BlendRate(float From, float To, float Elapsed, float Seconds)
{
    if (Elapsed >= Seconds) return To;
    return FMath::Lerp(From, To, FMath::Clamp(Elapsed / FMath::Max(.001f, Seconds), 0.f, 1.f));
}
void UReelCombatTimeSubsystem::Pulse(AActor* Actor, FName Key, float Rate, float Seconds)
{
    if (!IsValid(Actor)) return;
    for (int32 I = Pulses.Num()-1; I >= 0; --I)
        if (Pulses[I].Actor == Actor && Pulses[I].Key == Key) Pulses.RemoveAtSwap(I);
    if (Seconds > 0.f && Rate < 1.f)
        Pulses.Add({Actor, Key, FMath::Clamp(Rate, .001f, 1.f), GetWorld()->GetTimeSeconds()+Seconds});
}
void UReelCombatTimeSubsystem::AddDefense(const FReelDefenseTime& Event, AActor* Fighter, AActor* Opponent)
{
    const float Age = FMath::Max(0.f, ReelPartyServerTime(GetWorld()) - Event.Start);
    if (Event.Stop>0.f || Opponent)
        UE_LOG(LogTemp, Log, TEXT("ParryTime fighter=%s opponent=%s age=%.3f stop=%.3f rate=%.3f hold=%.3f release=%.3f remaining=%.3f"),
            *GetNameSafe(Fighter),*GetNameSafe(Opponent),Age,Event.Stop,Event.Rate,Event.Hold,Event.Release,
            FMath::Max(0.f,Event.Duration()-Age));
    if (Age >= Event.Duration()) return;
    if (Age < Event.Stop)
    {
        Pulse(Fighter, TEXT("ParryStop"), .001f, Event.Stop-Age);
        Pulse(Opponent, TEXT("ParryStop"), .001f, Event.Stop-Age);
    }
    Defenses.Add(Event);
}
void UReelCombatTimeSubsystem::SetSelection(UReelPartyComponent* Party, bool bActive, FVector Center)
{
    if (!IsValid(Party)) return;
    auto* Lease = Selections.FindByPredicate([Party](const auto& L) { return L.Party == Party; });
    if (!Lease)
    {
        if (!bActive) return;
        Lease = &Selections.AddDefaulted_GetRef();
        Lease->Party = Party;
    }
    const float Target = bActive ? GetDefault<UReelCombatCameraSettings>()->SelectionRate : 1.f;
    if (Lease->Target != Target)
    {
        Lease->From = Lease->Rate;
        Lease->Target = Target;
        Lease->StartedAt = GetWorld()->GetTimeSeconds();
    }
    if (bActive) Lease->Center = Center;
}
void UReelCombatTimeSubsystem::Tick(float DeltaTime)
{
    const double Now = GetWorld()->GetTimeSeconds();
    TMap<TWeakObjectPtr<AActor>, float> Rates;
    auto AddRate = [&Rates](AActor* Actor, float Rate)
    {
        if (IsValid(Actor))
        {
            float& Value = Rates.FindOrAdd(Actor, 1.f);
            Value = FMath::Min(Value, Rate);
        }
    };
    Pulses.RemoveAll([Now](const auto& L) { return !L.Actor.IsValid() || Now >= L.EndsAt; });
    for (const auto& L : Pulses)
    {
        AddRate(L.Actor.Get(), L.Rate);
        if (L.Key != TEXT("ExtremeVision")) continue;
        // Replicated enemy vision lease covers hostile simulation in the encounter,
        // including projectiles spawned AFTER the assist. Players/UI remain unscaled.
        const FVector Center = L.Actor->GetActorLocation();
        for (TActorIterator<AActor> It(GetWorld()); It; ++It)
            if ((It->IsA<AReelTrainingEnemy>() || It->IsA<AReelEnemyProjectile>()) &&
                FVector::DistSquared(It->GetActorLocation(),Center)<FMath::Square(18000.f))
                AddRate(*It,L.Rate);
    }
    // Both types of slow motion share the existing encounter scope. Sample new
    // projectiles and effects too, without changing camera, UI or network clocks.
    auto ApplyEncounter = [&](const FVector& Center, float Rate, bool bParry = false)
    {
        for (TActorIterator<AActor> It(GetWorld()); It; ++It)
        {
            if (!(It->IsA<AReelPartyCharacter>() || It->IsA<AReelTrainingEnemy>() ||
                It->IsA<AReelPartyProjectile>() || It->IsA<AReelPartyEcho>() || It->IsA<AReelSourceEffect>() || It->IsA<AReelEnemyProjectile>())) continue;
            if (FVector::DistSquared(It->GetActorLocation(), Center) > FMath::Square(18000.f)) continue;
            // Let already-retiring teammates clear the contact area at normal speed.
            if (bParry)
                if (const auto* Pawn = Cast<AReelPartyCharacter>(*It); Pawn && Pawn->GetMember() &&
                    Pawn->GetMember()->Presence == EReelMemberPresence::Retiring) continue;
            AddRate(*It, Rate);
        }
    };
    if (!Defenses.IsEmpty())
    {
        const float ServerNow = ReelPartyServerTime(GetWorld());
        Defenses.RemoveAllSwap([ServerNow](const auto& E){ return ServerNow-E.Start >= E.Duration(); });
        for (const auto& E : Defenses)
            ApplyEncounter(E.Center, E.Sample(FMath::Max(0.f,ServerNow-E.Start)), E.Stop>0.f);
    }
    for (auto& L : Selections)
    {
        if ((!L.Party.IsValid() || !IsValid(L.Party->GetOwner()) || L.Party->GetOwner()->IsActorBeingDestroyed()) && L.Target < 1.f)
        {
            L.From = L.Rate; L.Target = 1.f; L.StartedAt = Now;
        }
        L.Rate = BlendRate(L.From, L.Target, Now-L.StartedAt, GetDefault<UReelCombatCameraSettings>()->SelectionBlend);
        if (L.Rate >= .9999f && L.Target == 1.f) continue;
        ApplyEncounter(L.Center, L.Rate);
    }
    Selections.RemoveAll([](const auto& L) { return L.Target == 1.f && L.Rate >= .9999f; });
    for (auto It = Applied.CreateIterator(); It; ++It)
    {
        AActor* Actor = It.Key().Get();
        if (!Actor) { It.RemoveCurrent(); continue; }
        // An external absolute write becomes the new baseline; never divide it by
        // a near-zero halt factor and restore an enormous rate at the end.
        auto& State = It.Value();
        if (!FMath::IsNearlyEqual(Actor->CustomTimeDilation, State.Applied))
            State.Original = Actor->CustomTimeDilation;
        if (!Rates.Contains(It.Key()))
        {
            Actor->CustomTimeDilation = State.Original;
            It.RemoveCurrent();
        }
    }
    for (const auto& Pair : Rates)
    {
        if (AActor* Actor = Pair.Key.Get())
        {
            if (!Applied.Contains(Pair.Key)) Applied.Add(Pair.Key, {Actor->CustomTimeDilation, Actor->CustomTimeDilation});
            auto& State = Applied.FindChecked(Pair.Key);
            State.Applied = State.Original * Pair.Value;
            Actor->CustomTimeDilation = State.Applied;
            // Actor lifespan uses a world timer, unlike movement/animation. Preserve
            // remaining projectile/clone lifetime while local simulation is slowed.
            const float Life = Actor->GetLifeSpan();
            if (Life > 0.f) Actor->SetLifeSpan(Life+DeltaTime*(1.f-Pair.Value));
        }
    }
}
TStatId UReelCombatTimeSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UReelCombatTimeSubsystem, STATGROUP_Tickables); }
void UReelCombatTimeSubsystem::RestoreAll()
{
    for (const auto& Pair : Applied) if (auto* Actor = Pair.Key.Get()) Actor->CustomTimeDilation = Pair.Value.Original;
    Applied.Reset(); Pulses.Reset(); Selections.Reset(); Defenses.Reset();
}
void UReelCombatTimeSubsystem::Deinitialize()
{
    RestoreAll();
    Super::Deinitialize();
}
