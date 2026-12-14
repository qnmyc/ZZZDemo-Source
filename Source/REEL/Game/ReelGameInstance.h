// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once
#include "Engine/GameInstance.h"
#include "ReelGameInstance.generated.h"
/** Lyra initialization-state registration; CommonUser remains a reusable GI subsystem. */
UCLASS()
class REEL_API UReelGameInstance : public UGameInstance
{
    GENERATED_BODY()
public:
    virtual void Init() override;
};
