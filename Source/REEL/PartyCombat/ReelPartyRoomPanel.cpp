#include "PartyCombat/ReelPartyRoomPanel.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "Online/ReelSessionSubsystem.h"
#include "Player/ReelGASPlayerController.h"
#include "UI/ReelActionButton.h"
#include "UI/ReelInterfaceStyle.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/SizeBox.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "Styling/CoreStyle.h"
#include "InputCoreTypes.h"

UReelPartyRoomPanel::UReelPartyRoomPanel(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
    bSetVisibilityOnActivated = true;
    bSetVisibilityOnDeactivated = true;
    SetVisibility(ESlateVisibility::Collapsed);
}

TSharedRef<SWidget> UReelPartyRoomPanel::RebuildWidget()
{
    if (!WidgetTree) WidgetTree = NewObject<UWidgetTree>(this);
    if (!Actions)
    {
        using namespace ReelInterface;
        auto* Scrim = WidgetTree->ConstructWidget<UBorder>();
        Scrim->SetBrushColor(FLinearColor(0.f,0.f,0.f,.58f));
        Scrim->SetPadding(FMargin(16));
        auto* Scale = WidgetTree->ConstructWidget<UScaleBox>();
        Scale->SetStretch(EStretch::ScaleToFit);
        Scale->SetStretchDirection(EStretchDirection::DownOnly);
        Scrim->SetContent(Scale);
        auto* Frame = WidgetTree->ConstructWidget<USizeBox>();
        Frame->SetWidthOverride(700);
        Frame->SetHeightOverride(684);
        auto* Center = CastChecked<UScaleBoxSlot>(Scale->AddChild(Frame));
        Center->SetHorizontalAlignment(HAlign_Center);
        Center->SetVerticalAlignment(VAlign_Center);

        // The outline includes a 16px halo and a 6px rim around DialogBG.
        auto* Rim = WidgetTree->ConstructWidget<UBorder>();
        Rim->SetBrush(Sprite(TEXT("DialogOutline02"), FVector2D(122,122), .49f));
        Rim->SetPadding(FMargin(21));
        Frame->SetContent(Rim);
        auto* Card = WidgetTree->ConstructWidget<UBorder>();
        Card->SetBrush(Sprite(TEXT("DialogBG"), FVector2D(78,78), .49f));
        Card->SetPadding(FMargin(42,32));
        Rim->SetContent(Card);
        auto* Column = WidgetTree->ConstructWidget<UVerticalBox>();
        Card->SetContent(Column);

        auto* Header = WidgetTree->ConstructWidget<UHorizontalBox>();
        auto* Badge = WidgetTree->ConstructWidget<UImage>();
        Badge->SetBrush(Sprite(TEXT("IconGroup"), FVector2D(41,38), 0, Lime));
        Header->AddChildToHorizontalBox(Badge)->SetVerticalAlignment(VAlign_Center);
        auto* TitleSlot = Header->AddChildToHorizontalBox(Label(WidgetTree, TEXT("联机房间"), 30, FLinearColor::White));
        TitleSlot->SetPadding(FMargin(14,0));
        TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        Header->AddChildToHorizontalBox(Label(WidgetTree, TEXT("CO-OP   /   2P"), 15, Lime))->SetVerticalAlignment(VAlign_Center);
        Column->AddChildToVerticalBox(Header)->SetPadding(FMargin(4,0,4,14));

        auto* Plate = WidgetTree->ConstructWidget<UBorder>();
        Plate->SetBrush(Sprite(TEXT("CoopMatchPageInviteBg"), FVector2D(531,181)));
        Plate->SetPadding(FMargin(32,14,32,16));
        auto* Lines = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("InviteLines"));
        Plate->SetContent(Lines);
        auto AddLine = [Lines](UTextBlock* Line)
        {
            Line->SetAutoWrapText(true);
            auto* LineSlot = Lines->AddChildToVerticalBox(Line);
            LineSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
            LineSlot->SetVerticalAlignment(VAlign_Center);
        };
        StatusText = Label(WidgetTree, TEXT("尚未连接。"), 16, Lime);
        AddLine(StatusText);
        AddLine(Label(WidgetTree, TEXT("创建房间后，队友可搜索并加入。战斗中无法加入。"), 14, Muted));
        auto* Info = WidgetTree->ConstructWidget<USizeBox>();
        Info->SetHeightOverride(152);
        Info->SetContent(Plate);
        Column->AddChildToVerticalBox(Info)->SetPadding(FMargin(0,0,0,10));

        auto* Scroller = WidgetTree->ConstructWidget<UScrollBox>();
        Actions = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("RoomActions"));
        Scroller->AddChild(Actions);
        Column->AddChildToVerticalBox(Scroller)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        CloseButton = WidgetTree->ConstructWidget<UButton>();
        ReelInterface::Action(WidgetTree, CloseButton, TEXT("IconReturn"), TEXT("返回主世界     O / Esc"), false);
        CloseButton->OnClicked.AddDynamic(this, &ThisClass::CloseRooms);
        Column->AddChildToVerticalBox(CloseButton)->SetPadding(FMargin(0,12,0,0));
        SetPanelContent(Scrim);
    }
    return Super::RebuildWidget();
}
void UReelPartyRoomPanel::NativeConstruct()
{
    Super::NativeConstruct();
    Sessions = GetGameInstance()->GetSubsystem<UReelSessionSubsystem>();
    ChangedHandle = Sessions->OnChanged.AddUObject(this, &ThisClass::RefreshRooms);
    RefreshRooms();
}
void UReelPartyRoomPanel::NativeDestruct()
{
    if (Sessions.IsValid()) Sessions->OnChanged.Remove(ChangedHandle);
    Sessions.Reset();
    if (auto* Player = Cast<AReelGASPlayerController>(GetOwningPlayer())) Player->SetCombatMenuOpen(false);
    Super::NativeDestruct();
}
void UReelPartyRoomPanel::NativeOnActivated()
{
    Super::NativeOnActivated();
    if (auto* Player = Cast<AReelGASPlayerController>(GetOwningPlayer()))
    {
        Player->SetCombatMenuOpen(true);
        if (auto* Pawn = Cast<AReelPartyCharacter>(Player->GetPawn()))
        {
            Pawn->ClearBufferedCombatInput();
            Pawn->StopJumping();
        }
    }
    RefreshRooms();
}
void UReelPartyRoomPanel::NativeOnDeactivated()
{
    if (auto* Player = Cast<AReelGASPlayerController>(GetOwningPlayer())) Player->SetCombatMenuOpen(false);
    Super::NativeOnDeactivated();
}
void UReelPartyRoomPanel::CloseRooms() { DeactivateWidget(); }
FReply UReelPartyRoomPanel::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
    if (Event.GetKey() == EKeys::O)
    {
        CloseRooms();
        return FReply::Handled();
    }
    return Super::NativeOnKeyDown(Geometry, Event);
}
void UReelPartyRoomPanel::RefreshRooms()
{
    auto* Player = Cast<AReelGASPlayerController>(GetOwningPlayer());
    if (!Sessions.IsValid() || !StatusText || !Actions || !Player) return;
    StatusText->SetText(FText::FromString(Sessions->GetStatus()));
    Actions->ClearChildren();
    const bool bReady = !Sessions->IsBusy();
    const bool bStandalone = Player->GetNetMode() == NM_Standalone;
    const bool bCanManage = bStandalone || (Player->GetNetMode()==NM_Client && Player->GetWorld()->GetMapName().Contains(TEXT("MainWorld")));
    UWidget* FirstEnabled = nullptr;
    auto Add = [this, Player, &FirstEnabled](const FString& Text, EReelUIAction Action, bool bEnabled, int32 Index = 0)
    {
        auto* Button = WidgetTree->ConstructWidget<UReelActionButton>();
        Button->Configure(Player, Action, FGameplayTag(), Index);
        Button->SetIsEnabled(bEnabled);
        const TCHAR* Icon = Action == EReelUIAction::Host ? TEXT("IconAdd32") :
            Action == EReelUIAction::Find ? TEXT("IconSearch") :
            Action == EReelUIAction::Join ? TEXT("IconOK02") : TEXT("IconExit");
        const bool bPrimary = Action == EReelUIAction::Host || Action == EReelUIAction::Join;
        ReelInterface::Action(WidgetTree, Button, Icon, Text, bPrimary && bEnabled);
        Actions->AddChildToVerticalBox(Button)->SetPadding(FMargin(0, 5));
        if (bEnabled && !FirstEnabled) FirstEnabled = Button;
    };
    Add(TEXT("创建双人房间"), EReelUIAction::Host, bReady && bCanManage);
    Add(TEXT("搜索 / 刷新房间"), EReelUIAction::Find, bReady && bCanManage);
    const auto& Rooms = Sessions->GetRooms();
    for (int32 Index = 0; Index < Rooms.Num(); ++Index)
    {
        Add(TEXT("加入：") + Rooms[Index], EReelUIAction::Join, bReady && bCanManage, Index);
    }
    Add(TEXT("断开连接，返回登录界面"), EReelUIAction::Leave, bReady && !bStandalone);
    SetFocusTarget(FirstEnabled ? FirstEnabled : CloseButton.Get());
}
