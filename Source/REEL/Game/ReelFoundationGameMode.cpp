// Copyright Epic Games, Inc. All Rights Reserved.
// Loading/spawn gate adapted from Lyra GameMode and ExperienceManager.
#include "Game/ReelFoundationGameMode.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "REEL.h"
#include "Player/ReelPlayerState.h"
#include "Player/ReelGASCharacter.h"
#include "Player/ReelGASPlayerController.h"
#include "Data/ReelCharacterRoster.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UI/ReelSelectionHUD.h"
#include "Character/ReelEnemyCharacter.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "Save/ReelSaveSubsystem.h"
#include "Engine/GameInstance.h"
#include "Equipment/ReelEquipmentComponent.h"
AReelFoundationGameMode::AReelFoundationGameMode()
{
    PlayerStateClass = AReelPlayerState::StaticClass();
    DefaultPawnClass = AReelGASCharacter::StaticClass();
    PlayerControllerClass = AReelGASPlayerController::StaticClass();
    HUDClass = AReelSelectionHUD::StaticClass();
    // Lyra CommonSession uses server travel with GI-owned restoration. Keep the
    // same path for these WP/non-WP maps; in-process WP seamless travel asserts
    // while releasing WorldDataLayers in this local UE 5.8 build.
    bUseSeamlessTravel = false;
    TravelMaps.Add(TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/ThirdPerson/Lvl_ThirdPerson.Lvl_ThirdPerson"))));
    TravelMaps.Add(TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/REEL/Maps/CombatYard.CombatYard"))));
}
void AReelFoundationGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    Super::InitGame(MapName, Options, ErrorMessage);
    if (CharacterRoster.IsNull())
    {
        // Native test worlds may intentionally omit a roster and use DefaultPawnClass.
        bCharacterContentReady = true;
        return;
    }
    CharacterContentHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
        CharacterRoster.ToSoftObjectPath(), FStreamableDelegate(), FStreamableManager::AsyncLoadHighPriority);
    if (!CharacterContentHandle.IsValid() || CharacterContentHandle->HasLoadCompleted())
    {
        OnCharacterContentLoaded();
    }
    else
    {
        CharacterContentHandle->BindCompleteDelegate(FStreamableDelegate::CreateUObject(
            this, &AReelFoundationGameMode::OnCharacterContentLoaded));
    }
}

void AReelFoundationGameMode::OnCharacterContentLoaded()
{
    LoadedCharacterRoster = CharacterRoster.Get();
    if (!LoadedCharacterRoster || LoadedCharacterRoster->Characters.IsEmpty())
    {
        UE_LOG(LogREEL, Error, TEXT("Character content failed to load: %s"), *CharacterRoster.ToString());
        return;
    }
    for (const FReelCharacterOption& Choice : LoadedCharacterRoster->Characters)
    {
        if (!Choice.PawnClass || Choice.CharacterId.IsNone())
        {
            UE_LOG(LogREEL, Error, TEXT("Invalid character content: %s"), *CharacterRoster.ToString());
            return;
        }
    }
    bCharacterContentReady = true;
    // Lyra's completion path starts players who arrived while content was loading.
    for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        APlayerController* Player = It->Get();
        if (IsValid(Player) && !Player->GetPawn() && PlayerCanRestart(Player))
        {
            RestartPlayer(Player);
        }
    }
}

void AReelFoundationGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
    if (bCharacterContentReady)
    {
        Super::HandleStartingNewPlayer_Implementation(NewPlayer);
    }
}

void AReelFoundationGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    // Cancel before world teardown; no completion delegate may spawn into an old map.
    if (CharacterContentHandle.IsValid())
    {
        CharacterContentHandle->CancelHandle();
        CharacterContentHandle.Reset();
    }
    bCharacterContentReady = false;
    LoadedCharacterRoster = nullptr;
    Super::EndPlay(EndPlayReason);
}

int32 AReelFoundationGameMode::FindCharacterIndex(FName Id) const
{
    if (!LoadedCharacterRoster) return -1;
    return LoadedCharacterRoster->Characters.IndexOfByPredicate([Id](const auto& C) { return C.CharacterId == Id; });
}
void AReelFoundationGameMode::Logout(AController* Exiting)
{
    if (auto* PS = Exiting ? Exiting->GetPlayerState<AReelPlayerState>() : nullptr)
        GetGameInstance()->GetSubsystem<UReelSaveSubsystem>()->RememberPlayer(PS);
    Super::Logout(Exiting);
}
void AReelFoundationGameMode::RestartPlayer(AController* NewPlayer)
{
    if (!bCharacterContentReady)
    {
        return;
    }
    Super::RestartPlayer(NewPlayer);
    auto* PS = NewPlayer ? NewPlayer->GetPlayerState<AReelPlayerState>() : nullptr;
    if (!PS || !NewPlayer->GetPawn()) return;
    GetGameInstance()->GetSubsystem<UReelSaveSubsystem>()->RestoreRemembered(PS);
    if (PS->HasCheckpoint()) NewPlayer->GetPawn()->SetActorTransform(PS->GetCheckpointTransform(),false,nullptr,ETeleportType::TeleportPhysics);
}
void AReelFoundationGameMode::StartPlay()
{
    Super::StartPlay();
    GetGameInstance()->GetSubsystem<UReelSaveSubsystem>()->WorldReady(GetWorld());
}
bool AReelFoundationGameMode::IsAllowedMap(const FString& Map) const
{
    for (const auto& Level : TravelMaps) if (Level.ToSoftObjectPath().GetLongPackageName() == Map) return true;
    return false;
}
bool AReelFoundationGameMode::TravelToNextMap()
{
    const FString Current = UReelSaveSubsystem::CurrentMap(GetWorld());
    for (const auto& Level : TravelMaps)
        if (Level.ToSoftObjectPath().GetLongPackageName() != Current)
        {
            auto* Saves = GetGameInstance()->GetSubsystem<UReelSaveSubsystem>();
            Saves->PrepareTravel(GetWorld(),Level.ToSoftObjectPath().GetLongPackageName());
            return GetWorld()->ServerTravel(Level.ToSoftObjectPath().GetLongPackageName()+TEXT("?listen"));
        }
    return false;
}
void AReelFoundationGameMode::QueueCombatRespawn(ACharacter* DeadCharacter)
{
    if (!HasAuthority() || !DeadCharacter) return;
    if (const auto* Enemy = Cast<AReelEnemyCharacter>(DeadCharacter); Enemy && !Enemy->AllowsTrainingCommands())
    {
        DeadCharacter->SetLifeSpan(3.f);
        return;
    }
    const TWeakObjectPtr<ACharacter> WeakCharacter(DeadCharacter);
    const TWeakObjectPtr<AReelGASPlayerController> WeakController(Cast<AReelGASPlayerController>(DeadCharacter->GetController()));
    const FTransform SpawnTransform = DeadCharacter->GetActorTransform();
    TSubclassOf<ACharacter> CharacterClass = DeadCharacter->GetClass();
    FTimerHandle Timer;
    GetWorldTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(this,
        [this, WeakCharacter, WeakController, SpawnTransform, CharacterClass]()
        {
            if (!WeakCharacter.IsValid()) return;
            if (auto* Controller = WeakController.Get())
            {
                if (Controller->GetPawn() != WeakCharacter.Get()) return;
                if (auto* PS = Controller->GetPlayerState<AReelPlayerState>())
                {
                    Controller->UnPossess();
                    RestartPlayer(Controller);
                    if (Controller->GetPawn())
                    {
                        PS->RestoreHealthForRespawn();
                        // Possession binds the new Pawn while State.Dead is still present.
                        // Equip only after the successful spawn has restored the player.
                        if (auto* Equipment = Controller->GetPawn()->FindComponentByClass<UReelEquipmentComponent>())
                            Equipment->Equip(PS->GetEquippedWeaponIndex());
                        WeakCharacter->Destroy();
                    }
                    else
                    {
                        // 出生点暂时不可用时保留死亡状态和旧 Pawn，再次尝试。
                        Controller->Possess(WeakCharacter.Get());
                        QueueCombatRespawn(WeakCharacter.Get());
                    }
                }
            }
            else if (Cast<AReelEnemyCharacter>(WeakCharacter.Get()))
            {
                // 首个里程碑的固定训练目标自动补充；以后由波次模式接管。
                FActorSpawnParameters SpawnInfo;
                SpawnInfo.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
                if (GetWorld()->SpawnActor<ACharacter>(CharacterClass, SpawnTransform, SpawnInfo)) WeakCharacter->Destroy();
            }
        }), 3.f, false);
}
UClass* AReelFoundationGameMode::GetDefaultPawnClassForController_Implementation(AController* InController)
{
    const auto* PS = InController ? InController->GetPlayerState<AReelPlayerState>() : nullptr;
    const int32 Index = PS ? PS->GetSelectedCharacterIndex() : 0;
    if (LoadedCharacterRoster && LoadedCharacterRoster->Characters.IsValidIndex(Index))
        if (const auto PawnClass = LoadedCharacterRoster->Characters[Index].PawnClass) return PawnClass;
    return Super::GetDefaultPawnClassForController_Implementation(InController);
}
bool AReelFoundationGameMode::SwitchCharacter(AReelGASPlayerController* Controller, int32 Index)
{
    if (!HasAuthority() || !Controller || Controller->GetWorld() != GetWorld() || !LoadedCharacterRoster ||
        !LoadedCharacterRoster->Characters.IsValidIndex(Index)) return false;
    auto* PS = Controller->GetPlayerState<AReelPlayerState>();
    auto* OldPawn = Cast<AReelGASCharacter>(Controller->GetPawn());
    const auto& Choice = LoadedCharacterRoster->Characters[Index];
    if (!PS || !OldPawn || !Choice.PawnClass || Choice.CharacterId.IsNone()) return false;
    if (PS->GetSelectedCharacterIndex() == Index && OldPawn->GetClass() == Choice.PawnClass) return true;
    const auto* ASC = PS->GetReelASC();
    if (PS->GetAttributes()->GetCurrentHealth() <= 0.f || ASC->HasMatchingGameplayTag(ReelTags::State_Dead) ||
        ASC->HasMatchingGameplayTag(ReelTags::State_Stunned) || ASC->HasMatchingGameplayTag(ReelTags::State_InputBlocked)) return false;

    // 先确认新 Pawn 可以生成，再替换控制权；失败时保留原角色。
    const FRotator ViewRotation = Controller->GetControlRotation();
    const bool bOldCollision = OldPawn->GetActorEnableCollision();
    OldPawn->SetActorEnableCollision(false);
    FActorSpawnParameters SpawnInfo;
    SpawnInfo.Owner = Controller;
    SpawnInfo.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
    auto* NewPawn = GetWorld()->SpawnActor<AReelGASCharacter>(Choice.PawnClass, OldPawn->GetActorTransform(), SpawnInfo);
    if (!NewPawn)
    {
        OldPawn->SetActorEnableCollision(bOldCollision);
        return false;
    }
    NewPawn->GetCharacterMovement()->Velocity = OldPawn->GetCharacterMovement()->Velocity;
    Controller->Possess(NewPawn);
    if (Controller->GetPawn() != NewPawn)
    {
        NewPawn->Destroy();
        OldPawn->SetActorEnableCollision(bOldCollision);
        Controller->Possess(OldPawn);
        return false;
    }
    PS->SetSelectedCharacter(Index, Choice.CharacterId);
    Controller->SetControlRotation(ViewRotation);
    Controller->ClientSetRotation(ViewRotation, false);
    OldPawn->Destroy();
    return true;
}
