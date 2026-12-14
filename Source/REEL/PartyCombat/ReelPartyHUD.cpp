#include "PartyCombat/ReelPartyHUD.h"
#include "PartyCombat/ReelCityWidget.h"
#include "PartyCombat/ReelGameplayInputWidget.h"
#include "InputCoreTypes.h"
#include "PartyCombat/ReelBattleCompleteWidget.h"
#include "PartyCombat/ReelWorldFlow.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "PartyCombat/ReelPartyRoomPanel.h"
#include "PartyCombat/ReelPartyPlayerState.h"
#include "PartyCombat/ReelPartyComponent.h"
#include "PartyCombat/ReelPartyClock.h"
#include "Components/CanvasPanel.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Blueprint/WidgetTree.h"
#include "GameFramework/PlayerController.h"

void UReelPartyHUDWidget::InitializeViews()
{
    if (MemberViews.Num()) return;
    for (int32 Index=0; Index<3; ++Index)
    {
        auto* View = NewObject<UReelMemberHUDView>(this);
        View->Bind(Cast<UCanvasPanel>(GetWidgetFromName(FName(FString::Printf(TEXT("Member%d"),Index)))),Index);
        MemberViews.Add(View);
        MemberLayouts.Add(View->CaptureLayout());
    }
    const FName Groups[] = {TEXT("Evade"),TEXT("AAtk"),TEXT("ESkill"),TEXT("QSkill")};
    for (int32 Index=0; Index<4; ++Index)
    {
        auto* View = NewObject<UReelSkillHUDView>(this);
        View->Bind(Cast<UCanvasPanel>(GetWidgetFromName(Groups[Index])),
            FName(FString::Printf(TEXT("ActionIcon%d"),Index)),FName(FString::Printf(TEXT("ActionLabel%d"),Index)));
        SkillViews.Add(View);
    }
    SwitchView = NewObject<UReelSkillHUDView>(this);
    SwitchView->Bind(Cast<UCanvasPanel>(GetWidgetFromName(TEXT("SwitchSkill"))),TEXT("SwitchIcon"));
    ChainView = NewObject<UReelChainHUDView>(this);
    ChainView->Bind(Cast<UCanvasPanel>(GetWidgetFromName(TEXT("ChainQTEPanel"))));
    EnemyView = NewObject<UReelEnemyHUDView>(this);
    EnemyView->Bind(Cast<UCanvasPanel>(GetWidgetFromName(TEXT("TargetPanel"))),Cast<UImage>(GetWidgetFromName(TEXT("EnemyDirection"))));
    for (const FName Name : {FName(TEXT("SupportText")),FName(TEXT("HitCount")),FName(TEXT("AirHint")),FName(TEXT("ChainText")),FName(TEXT("PerfectDodgeText")),FName(TEXT("ParryText")),FName(TEXT("ActionLabel3"))})
        StatusTexts.Add(Name,Cast<UTextBlock>(GetWidgetFromName(Name)));
}
void UReelPartyHUDWidget::SetController(UReelPartyOverlayController* InController)
{
    if (Controller) Controller->OnChanged.Remove(ChangedHandle);
    Controller = InController;
    LayoutCurrentIndex = INDEX_NONE;
    if (Controller) ChangedHandle = Controller->OnChanged.AddUObject(this,&ThisClass::RefreshDisplay);
    RefreshDisplay();
}
void UReelPartyHUDWidget::NativeDestruct()
{
    SetController(nullptr);
    for (const auto& View : EnemyViews) View->Remove();
    EnemyViews.Reset();
    Super::NativeDestruct();
}
FReply UReelPartyHUDWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
    auto* Player = Controller ? Controller->GetPlayer() : nullptr;
    auto* Party = Player ? Player->GetParty() : nullptr;
    const FKey Button = Event.GetEffectingButton();
    if (Party && Party->ChainSession.bSelecting && (Button == EKeys::LeftMouseButton || Button == EKeys::RightMouseButton))
    {
        // QTE also accepts the pointer path when UI holds capture/focus. The
        // server checks session, candidate and deadline just like keyboard input.
        Party->RequestChainChoice(Button == EKeys::RightMouseButton);
        return FReply::Handled();
    }
    return Super::NativeOnMouseButtonDown(Geometry,Event);
}
FReply UReelPartyHUDWidget::NativeOnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event)
{
    return NativeOnMouseButtonDown(Geometry,Event);
}
void UReelPartyHUDWidget::RefreshDisplay()
{
    if (!Controller || !Controller->GetPlayer()) return;
    InitializeViews();
    const auto Data = Controller->BuildSnapshot();
    for (int32 Index=0; Index<MemberViews.Num(); ++Index)
    {
        const bool bPrimary = Index==Data.CurrentIndex;
        const int32 Rank = Data.CurrentIndex==INDEX_NONE ? Index : (Index-Data.CurrentIndex+3)%3;
        if (LayoutCurrentIndex!=Data.CurrentIndex)
            MemberViews[Index]->SetLayout(MemberLayouts[bPrimary ? 0 : 1],MemberLayouts[Rank].Group,bPrimary);
        const auto Member = Data.Members.IsValidIndex(Index) ? Data.Members[Index] : FReelMemberViewData();
        MemberViews[Index]->Present(Member,PortraitFaceMaterials.FindRef(Member.Id),
            bPrimary ? PrimaryHealthFill.Get() : ReserveHealthFill.Get(),
            bPrimary ? PrimaryHealthBackground.Get() : ReserveHealthBackground.Get());
    }
    LayoutCurrentIndex = Data.CurrentIndex;
    const FLinearColor Gray(.32f,.32f,.32f,1.f);
    SkillViews[0]->Present(Data.Skills[0],nullptr,FLinearColor::White);
    SkillViews[1]->Present(Data.Skills[1],nullptr,FLinearColor::White);
    SkillViews[2]->Present(Data.Skills[2],Data.Skills[2].bReady ? SpecialReadyIcon.Get() : SpecialInactiveIcon.Get(),
        Data.Skills[2].bReady ? FLinearColor::White : Gray);
    SkillViews[3]->Present(Data.Skills[3],UltimateStateIcon,Data.Skills[3].bReady ? FLinearColor(1,.5f,.02f,1) : Gray);
    SwitchView->Present(FReelSkillViewData(),SwitchStateIcon,Data.bSwitchReady ? FLinearColor(1,.8f,.02f,1) : Gray);
    ChainView->Present(Data.Chain,ChainPortraitMaterials,ReelPartyServerTime(GetWorld()));
    TArray<FBox2D> Occupied;
    EnemyView->Present(Data.Enemy, GetOwningPlayer(), this, Occupied, false);
    for (int32 Index = EnemyViews.Num() - 1; Index >= 0; --Index)
    {
        const auto Actor = EnemyViews[Index]->Actor;
        if (!Actor.IsValid() || !Data.Enemies.ContainsByPredicate([Actor](const FReelEnemyViewData& Enemy) { return Enemy.Actor == Actor; }))
        {
            EnemyViews[Index]->Remove();
            EnemyViews.RemoveAt(Index);
        }
    }
    auto* Template = Cast<UCanvasPanel>(GetWidgetFromName(TEXT("TargetPanel")));
    auto* Parent = Template ? Cast<UCanvasPanel>(Template->GetParent()) : nullptr;
    for (const auto& Enemy : Data.Enemies)
    {
        auto* Found = EnemyViews.FindByPredicate([&Enemy](const auto& View) { return View->Actor == Enemy.Actor; });
        UReelEnemyHUDView* View = Found ? Found->Get() : nullptr;
        if (!View && Parent)
        {
            auto* Panel = UReelEnemyHUDView::CreatePanel(Template, WidgetTree);
            View = NewObject<UReelEnemyHUDView>(this);
            View->Bind(Panel, nullptr);
            View->Actor = Enemy.Actor;
            EnemyViews.Add(View);
        }
        if (View) View->Present(Enemy, GetOwningPlayer(), this, Occupied);
    }
    const auto Text = [this](FName Name,const FString& Value)
    {
        if (UTextBlock* Widget = StatusTexts.FindRef(Name); Widget && Widget->GetText().ToString()!=Value)
            Widget->SetText(FText::FromString(Value));
    };
    Text(TEXT("SupportText"),Data.Support);
    Text(TEXT("HitCount"),Data.Hits);
    if (auto* Hits=GetWidgetFromName(TEXT("HitCount"))) Hits->SetVisibility(ESlateVisibility::Collapsed);
    Text(TEXT("AirHint"),Data.AirHint);
    Text(TEXT("ChainText"),Data.Prompt);
    Text(TEXT("PerfectDodgeText"),Data.PerfectDodge);
    Text(TEXT("ParryText"),Data.Parry);
    Text(TEXT("ActionLabel3"),FString::Printf(TEXT("喧 %.0f"),Data.UltimateEnergy));
}
AReelPartyHUD::AReelPartyHUD() { PrimaryActorTick.bCanEverTick = true; }
void AReelPartyHUD::ToggleRooms()
{
    if (!GetWorld()->GetMapName().Contains(TEXT("MainWorld")) || !bOpenedOnlineFromButton) return;
    auto* Player = GetOwningPlayerController();
    if (!Player || !Player->IsLocalController()) return;
    if (!RoomPanel)
    {
        RoomPanel = CreateWidget<UReelPartyRoomPanel>(Player);
        if (!RoomPanel) return;
        RoomPanel->AddToPlayerScreen(100);
        // Full-player scrim; the room panel scales its dialog to fit internally.
    }
    if (RoomPanel->IsActivated()) RoomPanel->DeactivateWidget();
    else RoomPanel->ActivateWidget();
}
void AReelPartyHUD::OpenOnlineFromButton()
{
    if (!GetWorld()->GetMapName().Contains(TEXT("MainWorld"))) return;
    bOpenedOnlineFromButton=true;
    ToggleRooms();
}
void AReelPartyHUD::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    auto* Player = GetOwningPlayerController();
    if (Player && Player->IsLocalController() && GetWorld()->GetMapName().Contains(TEXT("MainWorld")))
    {
        if (BattleInputWidget) {BattleInputWidget->DeactivateWidget();BattleInputWidget->RemoveFromParent();BattleInputWidget=nullptr;}
        if (CompleteWidget) { CompleteWidget->DeactivateWidget(); CompleteWidget->RemoveFromParent(); CompleteWidget = nullptr; }
        if (Widget) Widget->SetVisibility(ESlateVisibility::Collapsed);
        if (!CityWidget)
        {
            CityWidget=CreateWidget<UReelCityWidget>(Player);
            CityWidget->AddToPlayerScreen(10);
            CityWidget->ActivateWidget();
            // The active CommonUI root owns capture; gameplay is relative mouse look.
        }
        if (!RoomPanel || !RoomPanel->IsActivated())
            CityWidget->SetCursorInteraction(Player->IsInputKeyDown(EKeys::LeftAlt) || Player->IsInputKeyDown(EKeys::RightAlt));
        return;
    }
    // A local HUD may be retained during seamless travel. Retire the city input
    // root explicitly instead of relying solely on actor EndPlay.
    if (CityWidget)
    {
        if (RoomPanel) {RoomPanel->DeactivateWidget();RoomPanel->RemoveFromParent();RoomPanel=nullptr;}
        CityWidget->DeactivateWidget();CityWidget->RemoveFromParent();CityWidget=nullptr;
        bOpenedOnlineFromButton=false;
    }
    bool bComplete = false;
    for (TActorIterator<AReelWaveEncounter> It(GetWorld()); It; ++It) bComplete |= It->IsComplete();
    if (Player && Player->IsLocalController())
    {
        if (bComplete && BattleInputWidget) BattleInputWidget->DeactivateWidget();
        else if (!bComplete)
        {
            if (!BattleInputWidget)
            {
                BattleInputWidget=CreateWidget<UReelGameplayInputWidget>(Player);
                BattleInputWidget->AddToPlayerScreen(-1);
            }
            BattleInputWidget->ActivateWidget();
            BattleInputWidget->SetCursorInteraction(Player->IsInputKeyDown(EKeys::LeftAlt) || Player->IsInputKeyDown(EKeys::RightAlt));
        }
    }
    if (bComplete && !CompleteWidget && Player && Player->IsLocalController())
    {
        CompleteWidget = CreateWidget<UReelBattleCompleteWidget>(Player);
        CompleteWidget->AddToPlayerScreen(20);
        CompleteWidget->ActivateWidget();
    }
    else if (!bComplete && CompleteWidget)
    {
        CompleteWidget->DeactivateWidget();
        CompleteWidget->RemoveFromParent();
        CompleteWidget = nullptr;
    }
    if (Widget) Widget->SetVisibility(ESlateVisibility::Visible);
    auto* State = Player ? Player->GetPlayerState<AReelPartyPlayerState>() : nullptr;
    if (!State || !WidgetClass) return;
    if (!Overlay) Overlay = NewObject<UReelPartyOverlayController>(this);
    Overlay->Initialize(State);
    if (!Widget)
    {
        Widget = CreateWidget<UReelPartyHUDWidget>(Player, WidgetClass);
        if (!Widget) return;
        Widget->SetController(Overlay);
        // Use the same per-player layer as interactive prompts. A global viewport
        // HUD otherwise sits above the entire player layer and consumes clicks.
        Widget->AddToPlayerScreen(0);
    }
    NextRefresh -= DeltaSeconds;
    if (NextRefresh <= 0.f)
    {
        NextRefresh = .1f;
        Overlay->UpdateTargetAndTime(Player->GetPawn());
    }
}
void AReelPartyHUD::EndPlay(const EEndPlayReason::Type Reason)
{
    if (BattleInputWidget) {BattleInputWidget->DeactivateWidget();BattleInputWidget->RemoveFromParent();BattleInputWidget=nullptr;}
    if (CompleteWidget) { CompleteWidget->DeactivateWidget(); CompleteWidget->RemoveFromParent(); CompleteWidget = nullptr; }
    if (CityWidget) {CityWidget->DeactivateWidget();CityWidget->RemoveFromParent();CityWidget=nullptr;}
    if (auto* Player=GetOwningPlayerController();Player && Player->IsLocalController())
    {
        Player->bShowMouseCursor=false;
        Player->SetInputMode(FInputModeGameOnly());
    }
    if (RoomPanel)
    {
        RoomPanel->DeactivateWidget();
        RoomPanel->RemoveFromParent();
        RoomPanel = nullptr;
    }
    if (Widget) { Widget->SetController(nullptr); Widget->RemoveFromParent(); }
    if (Overlay) Overlay->Shutdown();
    Super::EndPlay(Reason);
}

