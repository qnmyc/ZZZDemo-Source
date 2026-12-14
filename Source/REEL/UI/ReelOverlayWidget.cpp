#include "UI/ReelOverlayWidget.h"
#include "Player/ReelGASPlayerController.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Border.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/Button.h"
#include "Styling/CoreStyle.h"
#include "UI/ReelActionButton.h"
#include "Components/ScrollBox.h"
#include "UI/ReelMenuPanel.h"
#include "Online/ReelSessionSubsystem.h"
#include "Engine/GameInstance.h"
#include "Settings/ReelUserSettings.h"

TSharedRef<SWidget> UReelOverlayWidget::RebuildWidget()
{
    if (!WidgetTree) WidgetTree = NewObject<UWidgetTree>(this);
    if (!WidgetTree->RootWidget)
    {
        auto* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("OverlayRoot"));
        WidgetTree->RootWidget = Root;
        auto Place = [Root](UWidget* Widget, FVector2D Anchor, FVector2D Alignment, FVector2D Offset, FVector2D Size)
        {
            auto* Slot = Root->AddChildToCanvas(Widget);
            Slot->SetAnchors(FAnchors(Anchor.X, Anchor.Y));
            Slot->SetAlignment(Alignment);
            Slot->SetPosition(Offset);
            Slot->SetSize(Size);
            return Slot;
        };
        auto Text = [this](FName Name, int32 Size, const FString& Value)
        {
            auto* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
            Label->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", Size));
            Label->SetColorAndOpacity(FSlateColor(FLinearColor(.9f,.94f,1.f)));
            Label->SetText(FText::FromString(Value));
            return Label;
        };
        auto Panel = [this](FName Name, UWidget* Content)
        {
            auto* Frame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), Name);
            Frame->SetBrushColor(PanelColor);
            Frame->SetPadding(FMargin(18.f,14.f));
            Frame->SetContent(Content);
            return Frame;
        };
        auto* Vitals = WidgetTree->ConstructWidget<UVerticalBox>();
        CharacterText = Text(TEXT("Character"),20,TEXT("QUINN"));
        Vitals->AddChildToVerticalBox(CharacterText)->SetPadding(FMargin(0,0,0,10));
        HealthText = Text(TEXT("HealthValue"),12,TEXT("HEALTH"));
        Vitals->AddChild(HealthText);
        HealthBar = WidgetTree->ConstructWidget<UProgressBar>();
        HealthBar->SetFillColorAndOpacity(HealthColor);
        auto* HealthSize = WidgetTree->ConstructWidget<USizeBox>();
        HealthSize->SetHeightOverride(12.f); HealthSize->SetContent(HealthBar);
        Vitals->AddChildToVerticalBox(HealthSize)->SetPadding(FMargin(0,5,0,10));
        RageText = Text(TEXT("RageValue"),12,TEXT("RAGE")); Vitals->AddChild(RageText);
        RageBar = WidgetTree->ConstructWidget<UProgressBar>();
        RageBar->SetFillColorAndOpacity(RageColor);
        auto* RageSize = WidgetTree->ConstructWidget<USizeBox>();
        RageSize->SetHeightOverride(7.f); RageSize->SetContent(RageBar);
        Vitals->AddChildToVerticalBox(RageSize)->SetPadding(FMargin(0,5,0,0));
        XPText = Text(TEXT("Progress"),11,TEXT(""));
        Vitals->AddChildToVerticalBox(XPText)->SetPadding(FMargin(0,10,0,4));
        XPBar = WidgetTree->ConstructWidget<UProgressBar>();
        XPBar->SetFillColorAndOpacity(FLinearColor(.2f,.6f,1.f));
        auto* XPSize = WidgetTree->ConstructWidget<USizeBox>();
        XPSize->SetHeightOverride(5.f); XPSize->SetContent(XPBar); Vitals->AddChild(XPSize);
        Place(Panel(TEXT("VitalsPanel"),Vitals),FVector2D(0,0),FVector2D(0,0),FVector2D(24,24),FVector2D(300,210));

        auto* Weapon = WidgetTree->ConstructWidget<UVerticalBox>();
        WeaponText = Text(TEXT("Weapon"),21,TEXT("UNARMED")); Weapon->AddChild(WeaponText);
        AmmoText = Text(TEXT("Ammo"),30,TEXT(""));
        Weapon->AddChildToVerticalBox(AmmoText)->SetPadding(FMargin(0,8,0,8));
        CooldownsText = Text(TEXT("Cooldowns"),12,TEXT("")); Weapon->AddChild(CooldownsText);
        Place(Panel(TEXT("WeaponPanel"),Weapon),FVector2D(1,1),FVector2D(1,1),FVector2D(-24,-24),FVector2D(340,145));
        EncounterText = Text(TEXT("Encounter"),16,TEXT("G  START ENCOUNTER"));
        Place(EncounterText,FVector2D(.5f,0),FVector2D(.5f,0),FVector2D(0,28),FVector2D(360,32));
        EncounterText->SetJustification(ETextJustify::Center);
        StateText = Text(TEXT("CombatState"),15,TEXT("")); StateText->SetColorAndOpacity(FSlateColor(RageColor));
        Place(StateText,FVector2D(.5f,.7f),FVector2D(.5f,.5f),FVector2D::ZeroVector,FVector2D(600,30));
        StateText->SetJustification(ETextJustify::Center);
        Crosshair = Text(TEXT("Crosshair"),20,TEXT("+")); Crosshair->SetJustification(ETextJustify::Center);
        Place(Crosshair,FVector2D(.5f,.5f),FVector2D(.5f,.5f),FVector2D::ZeroVector,FVector2D(32,32));
        auto* Hints = Text(TEXT("Hints"),12,TEXT("1 AXE   2 SPEAR   3 UNARMED   4 SCAR\nI ATTRIBUTES   K SKILLS   J SAVE   H HELP\nO ROOMS   P SETTINGS   F1 - F4 QUINN"));
        Place(Hints,FVector2D(0,1),FVector2D(0,1),FVector2D(28,-28),FVector2D(370,68));

        auto* MenuContent = WidgetTree->ConstructWidget<UVerticalBox>();
        MenuTitle = Text(TEXT("MenuTitle"),24,TEXT("ATTRIBUTES"));
        MenuContent->AddChildToVerticalBox(MenuTitle)->SetPadding(FMargin(0,0,0,20));
        MenuBody = Text(TEXT("MenuBody"),16,TEXT(""));
        MenuContent->AddChildToVerticalBox(MenuBody);
        auto* Scroller = WidgetTree->ConstructWidget<UScrollBox>();
        ActionRows = WidgetTree->ConstructWidget<UVerticalBox>();
        Scroller->AddChild(ActionRows);
        MenuContent->AddChildToVerticalBox(Scroller)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        auto* Close = WidgetTree->ConstructWidget<UButton>();
        CloseButton = Close;
        Close->SetContent(Text(TEXT("CloseText"),14,TEXT("CLOSE")));
        Close->OnClicked.AddDynamic(this, &ThisClass::ClosePanel);
        MenuContent->AddChildToVerticalBox(Close)->SetPadding(FMargin(0,12,0,0));
        Menu = Panel(TEXT("MenuPanel"), MenuContent);
        MenuLayer = WidgetTree->ConstructWidget<UReelMenuPanel>(UReelMenuPanel::StaticClass(), TEXT("MenuLayer"));
        MenuLayer->SetPanelContent(Menu);
        MenuLayer->OnDeactivated().AddUObject(this, &ThisClass::ClosePanel);
        Place(MenuLayer,FVector2D(.5f,.5f),FVector2D(.5f,.5f),FVector2D::ZeroVector,FVector2D(620,490))->SetZOrder(20);
        if (!IsDesignTime() && GetGameInstance())
        {
            RoomSubsystem = GetGameInstance()->GetSubsystem<UReelSessionSubsystem>();
            RoomsHandle = RoomSubsystem->OnChanged.AddUObject(this, &ThisClass::RoomsChanged);
        }
        Menu->SetVisibility(ESlateVisibility::Collapsed);
    }
    auto Result = Super::RebuildWidget();
    Present(CachedData);
    return Result;
}
void UReelOverlayWidget::SetWidgetController(UReelOverlayController* InController)
{
    if (Controller) Controller->OnDataChanged.RemoveDynamic(this, &ThisClass::Present);
    Controller = InController;
    if (Controller)
    {
        Controller->OnDataChanged.AddUniqueDynamic(this, &ThisClass::Present);
        Present(Controller->Data);
    }
}
void UReelOverlayWidget::Present(const FReelOverlayData& Data)
{
    CachedData = Data;
    if (!CharacterText) return;
    CharacterText->SetText(FText::FromString(FString::Printf(TEXT("%s   LV.%d"),*Data.Character.ToUpper(),Data.Level)));
    XPText->SetText(FText::FromString(FString::Printf(TEXT("XP %d / %d   AP %d   SP %d"),Data.XP,Data.NextXP,Data.AttributePoints,Data.SkillPoints)));
    XPBar->SetPercent(Data.NextXP > Data.PreviousXP ? FMath::Clamp(float(Data.XP-Data.PreviousXP)/(Data.NextXP-Data.PreviousXP),0.f,1.f) : 1.f);
    HealthText->SetText(FText::FromString(FString::Printf(TEXT("HEALTH   %.0f / %.0f"),Data.Health,Data.MaxHealth)));
    HealthBar->SetPercent(Data.MaxHealth > 0.f ? FMath::Clamp(Data.Health / Data.MaxHealth,0.f,1.f) : 0.f);
    RageText->SetText(FText::FromString(FString::Printf(TEXT("RAGE   %.0f / %.0f"),Data.Rage,Data.MaxRage)));
    RageBar->SetPercent(Data.MaxRage > 0.f ? FMath::Clamp(Data.Rage / Data.MaxRage,0.f,1.f) : 0.f);
    WeaponText->SetText(FText::FromString(Data.Weapon.ToUpper()));
    AmmoText->SetText(FText::FromString(Data.bRanged ? FString::Printf(TEXT("%02d  /  %03d"),Data.Magazine,Data.Reserve) : TEXT("LMB COMBO   RMB HEAVY")));
    AmmoText->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", Data.bRanged ? 30 : 16));
    CooldownsText->SetText(FText::FromString(FString::Printf(TEXT("DODGE %.1fs  |  SKILL %.1fs  |  RAGE %.1fs"),Data.DodgeCooldown,Data.WeaponCooldown,Data.RageCooldown)));
    StateText->SetText(FText::FromString(!Data.Notice.IsEmpty() ? Data.Notice : Data.Feedback.IsEmpty() ? Data.State : Data.Feedback + TEXT("  ") + Data.State));
    Crosshair->SetVisibility(Data.bRanged ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    EncounterText->SetText(FText::FromString(Data.Enemies > 0 ? FString::Printf(TEXT("ENCOUNTER %d   /   %d ENEMIES"),Data.Wave,Data.Enemies) : TEXT("G  START ENCOUNTER")));
    RefreshPanel();
}
void UReelOverlayWidget::TogglePanel(FName Panel)
{
    ActivePanel = ActivePanel == Panel ? NAME_None : Panel;
    LastActions.Reset();
    if (Menu) Menu->SetVisibility(ActivePanel.IsNone() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
    if (MenuLayer)
    {
        if (ActivePanel.IsNone()) MenuLayer->DeactivateWidget();
        else MenuLayer->ActivateWidget();
    }
    if (auto* Player = Cast<AReelGASPlayerController>(GetOwningPlayer())) Player->SetCombatMenuOpen(!ActivePanel.IsNone());
    RefreshPanel();
}
void UReelOverlayWidget::RoomsChanged() { LastActions.Reset(); RefreshPanel(); }
void UReelOverlayWidget::ClosePanel() { if (!ActivePanel.IsNone()) TogglePanel(ActivePanel); }
void UReelOverlayWidget::RefreshPanel()
{
    if (!MenuBody || ActivePanel.IsNone()) return;
    FString Body;
    if (ActivePanel == TEXT("Attributes"))
    {
        Body = FString::Printf(TEXT("%s\nHealth %.0f / %.0f   Rage %.0f / %.0f\nAttack %.0f   Defense %.0f\nEquipped %s\n"),
            *CachedData.Character,CachedData.Health,CachedData.MaxHealth,CachedData.Rage,CachedData.MaxRage,CachedData.Attack,CachedData.Defense,*CachedData.Weapon);
    }
    else if (ActivePanel == TEXT("Skills"))
    {
        Body = FString::Printf(TEXT("Skill points: %d   |   C: Cleave after unlocking\n"),CachedData.SkillPoints) + CachedData.Abilities;
        if (!CachedData.Mastery.IsEmpty()) Body += TEXT("Mastery: ") + CachedData.Mastery + TEXT("\n");
    }
    else if (ActivePanel == TEXT("Save")) Body = CachedData.SaveSlots + TEXT("F5 quick save / F9 quick load - Slot 1\n");
    else if (ActivePanel == TEXT("Rooms") && RoomSubsystem.IsValid()) Body = RoomSubsystem->GetStatus();
    else if (ActivePanel == TEXT("Settings"))
    {
        if (const auto* Settings = UReelUserSettings::Get())
            Body = FString::Printf(TEXT("Quality %d   FPS %.0f (0 = unlimited)\nVSync %s   Look sensitivity %.2f\nSettings apply immediately on this computer."),
                Settings->GetOverallScalabilityLevel(), Settings->GetFrameRateLimit(), Settings->IsVSyncEnabled()?TEXT("On"):TEXT("Off"), Settings->GetLookSensitivity());
    }
    else Body = TEXT("WASD Move   Mouse Look   Space Jump\nTab Lock target   Q / E Switch target\n1 Axe   2 Spear   3 Unarmed   4 SCAR\nF1 - F4 Select Quinn   G Start encounter\nT Nearby training target attacks once\nC Cleave (unlock at level 3)\nI Attributes   K Skills   J Save\nO Local rooms   P Settings\nEscape / Gamepad B Close menu");
    MenuTitle->SetText(FText::FromString(ActivePanel.ToString().ToUpper()));
    MenuBody->SetText(FText::FromString(Body));
    FString Signature = ActivePanel.ToString()+FString::Printf(TEXT("%d:%d:%d:%d"),CachedData.Level,CachedData.AttributePoints,CachedData.SkillPoints,int32(CachedData.bHost));
    for (const auto& Skill : CachedData.Skills) Signature += Skill.Tag.ToString()+FString::FromInt(Skill.Rank);
    if (!ActionRows || Signature == LastActions) return;
    LastActions = Signature;
    ActionRows->ClearChildren();
    auto* Player = Cast<AReelGASPlayerController>(GetOwningPlayer());
    auto Add = [this,Player](const FString& Label,EReelUIAction Action,bool bEnabled,FGameplayTag Tag=FGameplayTag(),int32 SaveIndex=0)
    {
        auto* Button = WidgetTree->ConstructWidget<UReelActionButton>();
        Button->Configure(Player,Action,Tag,SaveIndex);
        auto* Text = WidgetTree->ConstructWidget<UTextBlock>();
        Text->SetFont(FCoreStyle::GetDefaultFontStyle("Regular",14));
        Text->SetText(FText::FromString(Label));
        Button->SetContent(Text);
        Button->SetIsEnabled(bEnabled);
        auto* Row = ActionRows->AddChildToVerticalBox(Button);
        Row->SetPadding(FMargin(0,4));
    };
    if (ActivePanel == TEXT("Attributes"))
    {
        Add(FString::Printf(TEXT("Upgrade maximum health   /   %d points available"),CachedData.AttributePoints),EReelUIAction::Health,CachedData.AttributePoints>0);
        Add(TEXT("Upgrade attack"),EReelUIAction::Attack,CachedData.AttributePoints>0);
        Add(TEXT("Upgrade defense"),EReelUIAction::Defense,CachedData.AttributePoints>0);
    }
    else if (ActivePanel == TEXT("Skills"))
    {
        for (const auto& Skill : CachedData.Skills)
            Add(FString::Printf(TEXT("%s   %d/%d   [Level %d]   %s"),*Skill.Name,Skill.Rank,Skill.MaxRank,Skill.RequiredLevel,Skill.Rank==0?TEXT("Unlock"):TEXT("Upgrade")),
                EReelUIAction::Skill,CachedData.SkillPoints>0 && CachedData.Level>=Skill.RequiredLevel && Skill.Rank<Skill.MaxRank,Skill.Tag);
    }
    else if (ActivePanel == TEXT("Save"))
    {
        for (int32 SaveIndex=0; SaveIndex<3; ++SaveIndex)
        {
            Add(FString::Printf(TEXT("SAVE SLOT %d"),SaveIndex+1),EReelUIAction::Save,CachedData.bHost,FGameplayTag(),SaveIndex);
            Add(FString::Printf(TEXT("LOAD SLOT %d"),SaveIndex+1),EReelUIAction::Load,CachedData.bHost,FGameplayTag(),SaveIndex);
        }
        Add(TEXT("Travel to next map"),EReelUIAction::Travel,CachedData.bHost);
    }
    else if (ActivePanel == TEXT("Rooms") && RoomSubsystem.IsValid())
    {
        const bool bReady = !RoomSubsystem->IsBusy();
        Add(TEXT("Host local room (up to 4 players)"), EReelUIAction::Host, bReady);
        Add(TEXT("Find local rooms"), EReelUIAction::Find, bReady);
        const auto& Rooms = RoomSubsystem->GetRooms();
        for (int32 Index = 0; Index < Rooms.Num(); ++Index)
            Add(TEXT("Join ") + Rooms[Index], EReelUIAction::Join, bReady, FGameplayTag(), Index);
        Add(TEXT("Leave room"), EReelUIAction::Leave, bReady);
        Add(TEXT("Reconnect to previous room"), EReelUIAction::Reconnect, bReady);
    }
    else if (ActivePanel == TEXT("Settings"))
    {
        const TArray<FString> Labels = { TEXT("Change quality"), TEXT("Change FPS limit"), TEXT("Toggle VSync"), TEXT("Change look sensitivity") };
        for (int32 Index = 0; Index < Labels.Num(); ++Index)
            Add(Labels[Index], EReelUIAction::Setting, true, FGameplayTag(), Index);
    }
    if (MenuLayer)
    {
        UWidget* Focus = CloseButton;
        for (auto* Child : ActionRows->GetAllChildren()) if (Child->GetIsEnabled()) { Focus = Child; break; }
        MenuLayer->SetFocusTarget(Focus);
    }
}
void UReelOverlayWidget::NativeDestruct()
{
    ClosePanel();
    if (Controller) Controller->OnDataChanged.RemoveDynamic(this, &ThisClass::Present);
    Controller = nullptr;
    if (RoomSubsystem.IsValid()) RoomSubsystem->OnChanged.Remove(RoomsHandle);
    RoomSubsystem.Reset();
    Super::NativeDestruct();
}
