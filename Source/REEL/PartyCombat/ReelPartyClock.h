#pragma once
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"

inline float ReelPartyServerTime(const UWorld* World)
{
    if (!World) return 0.f;
    const AGameStateBase* State = World->GetGameState();
    return State ? State->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
}
