// Copyright Epic Games, Inc. All Rights Reserved.
#include "Game/ReelGameInstance.h"
#include "Components/GameFrameworkComponentManager.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "CommonUserSubsystem.h"
#include "CommonUISettings.h"
#include "ICommonUIModule.h"
void UReelGameInstance::Init()
{
    Super::Init();
    auto* Manager = GetSubsystem<UGameFrameworkComponentManager>();
    Manager->RegisterInitState(ReelTags::InitState_Spawned, false, FGameplayTag());
    Manager->RegisterInitState(ReelTags::InitState_DataAvailable, false, ReelTags::InitState_Spawned);
    Manager->RegisterInitState(ReelTags::InitState_DataInitialized, false, ReelTags::InitState_DataAvailable);
    Manager->RegisterInitState(ReelTags::InitState_GameplayReady, false, ReelTags::InitState_DataInitialized);
    GetSubsystem<UCommonUserSubsystem>()->SetTraitTags(ICommonUIModule::GetSettings().GetPlatformTraits());
}
