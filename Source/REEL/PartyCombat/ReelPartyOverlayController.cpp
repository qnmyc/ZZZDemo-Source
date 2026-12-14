#include "PartyCombat/ReelPartyHUD.h"
#include "Combat/ReelTargetingComponent.h"
#include "PartyCombat/ReelPartyRoomPanel.h"
#include "GameFramework/GameStateBase.h"
#include "PartyCombat/ReelPartyPlayerState.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelPartyComponent.h"
#include "PartyCombat/ReelPartyClock.h"
#include "PartyCombat/ReelPartyTags.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "PartyCombat/ReelFighterAttributeSet.h"
#include "PartyCombat/ReelTrainingEnemy.h"
#include "PartyCombat/ReelDazeComponent.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "Components/TextBlock.h"
#include "Components/ProgressBar.h"
#include "Components/Image.h"
#include "Components/CanvasPanelSlot.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture2D.h"
#include "Components/CapsuleComponent.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyActionAbility.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

void UReelPartyOverlayController::Initialize(AReelPartyPlayerState* Player)
{
    if (PlayerState == Player) return;
    Shutdown();
    PlayerState = Player;
    if (!Player) return;
    PartyHandle = Player->GetParty()->OnPartyChanged.AddUObject(this, &ThisClass::RefreshBindings);
    RefreshBindings();
}
void UReelPartyOverlayController::Subscribe(UAbilitySystemComponent* ASC, const TArray<FGameplayAttribute>& Attributes)
{
    if (!ASC) return;
    for (const auto& Attribute : Attributes)
    {
        FSubscription& Entry = Subscriptions.AddDefaulted_GetRef();
        Entry.ASC = ASC;
        Entry.Attribute = Attribute;
        Entry.Handle = ASC->GetGameplayAttributeValueChangeDelegate(Attribute).AddUObject(this, &ThisClass::AttributeChanged);
    }
}
void UReelPartyOverlayController::Unsubscribe()
{
    for (const auto& Entry : Subscriptions)
        if (auto* ASC = Entry.ASC.Get()) ASC->GetGameplayAttributeValueChangeDelegate(Entry.Attribute).Remove(Entry.Handle);
    Subscriptions.Reset();
}
void UReelPartyOverlayController::RefreshBindings()
{
    Unsubscribe();
    BoundMembers.Reset();
    if (auto* Player = PlayerState.Get())
        for (AReelPartyMemberState* Member : Player->GetParty()->Members)
        {
            BoundMembers.Add(Member);
            if (!Member) continue;
            Subscribe(Member->GetASC(), {UReelAttributeSet::GetCurrentHealthAttribute(), UReelAttributeSet::GetMaxHealthAttribute(),
                UReelFighterAttributeSet::GetEnergyAttribute(), UReelFighterAttributeSet::GetMaxEnergyAttribute(),
                UReelFighterAttributeSet::GetDecibelsAttribute(), UReelFighterAttributeSet::GetMaxDecibelsAttribute()});
        }
    for (const auto& Entry : Enemies)
        if (auto* Enemy = Entry.Get())
        Subscribe(Enemy->GetAbilitySystemComponent(), {UReelAttributeSet::GetCurrentHealthAttribute(), UReelAttributeSet::GetMaxHealthAttribute(),
            UReelDazeAttributeSet::GetDazeAttribute(), UReelDazeAttributeSet::GetMaxDazeAttribute()});
    OnChanged.Broadcast();
}
void UReelPartyOverlayController::AttributeChanged(const FOnAttributeChangeData& Data) { OnChanged.Broadcast(); }
void UReelPartyOverlayController::UpdateTargetAndTime(APawn* Pawn)
{
    if (!Pawn || !PlayerState.IsValid()) return;
    AReelTrainingEnemy* Closest = nullptr;
    float Distance = FMath::Square(50000.f);
    TArray<TWeakObjectPtr<AReelTrainingEnemy>> VisibleEnemies;
    for (TActorIterator<AReelTrainingEnemy> It(Pawn->GetWorld()); It; ++It)
    {
        const auto* EnemyASC = It->GetAbilitySystemComponent();
        if (!EnemyASC || It->IsActorBeingDestroyed() || It->IsHidden() ||
            EnemyASC->GetNumericAttribute(UReelAttributeSet::GetCurrentHealthAttribute()) <= 0.f) continue;
        VisibleEnemies.Add(*It);
        const float Candidate = FVector::DistSquared(Pawn->GetActorLocation(), It->GetActorLocation());
        if (Candidate < Distance) { Distance = Candidate; Closest = *It; }
    }
    if(const auto* Targeting=Pawn->FindComponentByClass<UReelTargetingComponent>())
    {
        auto* Preferred=Cast<AReelTrainingEnemy>(Targeting->GetTarget() ? Targeting->GetTarget() : Targeting->GetCombatTarget());
        if(Preferred && VisibleEnemies.ContainsByPredicate([&](const auto& Enemy){return Enemy.Get()==Preferred;}))Closest=Preferred;
    }
    bool bChanged = Target.Get() != Closest || Enemies != VisibleEnemies;
    Enemies = MoveTemp(VisibleEnemies);
    Target = Closest;
    const auto* Party = PlayerState->GetParty();
    bChanged |= BoundMembers.Num() != Party->Members.Num();
    for (int32 Index = 0; !bChanged && Index < BoundMembers.Num(); ++Index) bChanged |= BoundMembers[Index] != Party->Members[Index];
    if (bChanged) RefreshBindings();
    else OnChanged.Broadcast(); // Selection deadline and follow-up prompts use server time.
}
void UReelPartyOverlayController::Shutdown()
{
    Unsubscribe();
    if (auto* Player = PlayerState.Get()) Player->GetParty()->OnPartyChanged.Remove(PartyHandle);
    PlayerState.Reset();
    Target.Reset();
    Enemies.Reset();
    BoundMembers.Reset();
}

FReelPartyHUDViewData UReelPartyOverlayController::BuildSnapshot() const
{
    FReelPartyHUDViewData Result;
    const auto* Player = PlayerState.Get();
    if (!Player) return Result;
    const auto* Party = Player->GetParty();
    Result.CurrentIndex = Party->CurrentIndex;
    for (const AReelPartyMemberState* Member : Party->Members)
    {
        auto& Data = Result.Members.AddDefaulted_GetRef();
        if (!Member || !Member->Definition) continue;
        Data.bValid = true;
        Data.Id = Member->Definition->MemberId;
        Data.Name = Member->Definition->DisplayName;
        Data.Portrait = Member->Definition->Portrait;
        Data.ChainPortrait = Member->Definition->ChainPortrait;
        Data.Health = Member->GetAttributes()->GetCurrentHealth();
        Data.MaxHealth = Member->GetAttributes()->GetMaxHealth();
        Data.Energy = Member->GetResources()->GetEnergy();
        Data.MaxEnergy = Member->GetResources()->GetMaxEnergy();
        if (const auto* EX = Member->Definition->FindAction(EReelPartyAction::SpecialEX)) Data.EXEnergyCost = EX->EnergyCost;
    }
    const float Now = ReelPartyServerTime(GetWorld());
    Result.Support = FString::Printf(TEXT("支援点  %d / %d"), Party->AssistPoints, Party->Definition ? Party->Definition->MaxAssistPoints : 6);
    Result.Hits = Party->HitCount>0 && Now-Party->LastHitTime<=3. ? FString::Printf(TEXT("%02d  HITS"),Party->HitCount) : TEXT("");
    const auto* Current = Party->GetCurrentMember();
    const auto* Pawn = Current ? Current->Avatar.Get() : nullptr;
    const bool bAir = Pawn && Pawn->GetCharacterMovement()->IsFalling();
    Result.AirHint = FText::GetEmpty().ToString();
    Result.Skills[0].Opacity = bAir ? .25f : 1.f;
    if (Current && Current->Definition)
    {
        const auto* EX = Current->Definition->FindAction(EReelPartyAction::SpecialEX);
        Result.Skills[2].bReady = EX && Current->GetResources()->GetEnergy()>=EX->EnergyCost;
        Result.Skills[2].Label = Result.Skills[2].bReady ? TEXT("强化特殊技") : TEXT("特殊技");
        const auto* Ultimate = Current->Definition->FindAction(EReelPartyAction::Ultimate);
        Result.UltimateEnergy = Current->GetResources()->GetDecibels();
        Result.Skills[3].bReady = Ultimate && Current->GetResources()->GetDecibels()>=Ultimate->DecibelCost;
        Result.Skills[3].Label = FString::Printf(TEXT("%.0f / %.0f"), Current->GetResources()->GetDecibels(),
            Ultimate ? Ultimate->DecibelCost : Current->GetResources()->GetMaxDecibels());
        Result.PerfectDodge = Current->IsPerfectDodgeNoticeActive() ? TEXT("极限闪避") : TEXT("");
    }
    Result.bSwitchReady = Party->ChainSession.bSelecting || (Party->AssistOpportunity.bPerfect &&
        (Party->IsAssistAvailableFor(Party->FindRelativeMember(1),Party->AssistOpportunity.Id) ||
         Party->IsAssistAvailableFor(Party->FindRelativeMember(-1),Party->AssistOpportunity.Id)));
    const auto& Opportunity = Party->AssistOpportunity;
    if (Opportunity.bPerfect && Opportunity.bParryable && IsValid(Opportunity.Source) &&
        Opportunity.ControlRevision == Party->ControlRevision && Opportunity.ExpiresAt > ReelPartyServerTime(GetWorld()) &&
        Party->IsWithinAssistPursuit(Opportunity.Source))
        if (const auto* AttackerASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Opportunity.Source))
            if (AttackerASC->HasMatchingGameplayTag(ReelPartyTags::State_EnemyParryWindow)) Result.Parry = TEXT("可弹刀");
    Result.Chain.bSelecting = Party->ChainSession.bSelecting;
    Result.Chain.Deadline = Party->ChainSession.SelectionDeadline;
    Result.Chain.Duration = Party->ChainSession.SelectionDuration;
    for (int32 Side=0; Side<2; ++Side)
    {
        const int32 Index = Side==0 ? Party->ChainSession.LeftCandidate : Party->ChainSession.RightCandidate;
        if (Result.Members.IsValidIndex(Index) && Party->Members[Index] && Party->Members[Index]->IsAlive())
            Result.Chain.Candidates[Side] = Result.Members[Index];
    }
    if (Result.Chain.bSelecting) Result.Prompt = TEXT("X 取消连携");
    else if (Party->ChainSession.bExecuting) Result.Prompt = TEXT("连携攻击中");
    else if (Current && Current->HasDodgeCounter()) Result.Prompt = TEXT("左键：闪避反击");
    else if (Current && Current->HasFollowUp()) Result.Prompt = TEXT("左键：支援突击");
    else if (Party->AssistOpportunity.Id)
        Result.Prompt = Party->IsAssistAvailableFor(Party->FindRelativeMember(1),Party->AssistOpportunity.Id) ?
            TEXT("支援机会：Space 切入") : TEXT("当前接替角色无法发动极限支援");
    const auto* GameState = GetWorld()->GetGameState();
    const TCHAR* NetworkRole = GetWorld()->GetNetMode()==NM_Client ? TEXT("客户端") :
        GetWorld()->GetNetMode()==NM_ListenServer ? TEXT("主机") : TEXT("单人");
    Result.Prompt += FString::Printf(TEXT("\n%s %d/2"), NetworkRole, GameState ? GameState->PlayerArray.Num() : 1);
    for (const auto& Entry : Enemies)
    {
        const auto* Enemy = Entry.Get();
        if (!Enemy) continue;
        auto& Data = Result.Enemies.AddDefaulted_GetRef();
        Data.Actor = Entry;
        Data.bValid = true;
        Data.Location = Enemy->GetHealthBarLocation();
        Data.Name = FString::Printf(TEXT("%s  ·  训练目标"),Enemy->Definition ? *Enemy->Definition->DisplayName.ToString() : TEXT("Enemy"));
        const auto* ASC = Enemy->GetAbilitySystemComponent();
        if (ASC->HasMatchingGameplayTag(ReelPartyTags::State_EnemyParryWindow)) Data.Name += TEXT("  ·  可弹刀");
        Data.Health = ASC->GetNumericAttribute(UReelAttributeSet::GetCurrentHealthAttribute());
        Data.MaxHealth = ASC->GetNumericAttribute(UReelAttributeSet::GetMaxHealthAttribute());
        Data.Daze = ASC->GetNumericAttribute(UReelDazeAttributeSet::GetDazeAttribute());
        Data.MaxDaze = ASC->GetNumericAttribute(UReelDazeAttributeSet::GetMaxDazeAttribute());
        const auto* Daze = Enemy->FindComponentByClass<UReelDazeComponent>();
        Data.bStunned = Daze && Daze->IsStunned();
        if (Enemy == Target.Get()) Result.Enemy = Data;
    }
    return Result;
}
