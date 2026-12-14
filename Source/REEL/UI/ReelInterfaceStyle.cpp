#include "UI/ReelInterfaceStyle.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Styling/CoreStyle.h"

namespace ReelInterface
{
FSlateBrush Sprite(const TCHAR* Name, FVector2D Size, float Slice, FLinearColor Tint)
{
    const FString Path = FString::Printf(TEXT("/Game/REEL/Presentation/Interface/T_%s.T_%s"), Name, Name);
    FSlateBrush Brush;
    Brush.SetResourceObject(LoadObject<UTexture2D>(nullptr, *Path));
    Brush.ImageSize = Size;
    Brush.TintColor = Tint;
    Brush.DrawAs = Slice > 0 ? ESlateBrushDrawType::Box : ESlateBrushDrawType::Image;
    Brush.Margin = FMargin(Slice);
    return Brush;
}

FButtonStyle ButtonStyle(bool bAccent)
{
    // Preserve the slanted end caps of the original General_Packer sprite.
    FSlateBrush Face = Sprite(TEXT("CircleSpecial60Bg03"), FVector2D(76,56), .48f);
    auto Fill = [&Face](FLinearColor Color)
    {
        FSlateBrush State = Face;
        State.TintColor = Color;
        return State;
    };
    FButtonStyle Style;
    Style.SetNormal(Fill(bAccent ? Lime : FLinearColor(.064f,.064f,.073f)))
        .SetHovered(Fill(bAccent ? FLinearColor(.95f,1.f,.64f) : FLinearColor(.16f,.16f,.18f)))
        .SetPressed(Fill(bAccent ? FLinearColor(.44f,.72f,.015f) : FLinearColor(.035f,.035f,.04f)))
        .SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0,2,0,-2));
    return Style;
}

UTextBlock* Label(UWidgetTree* Tree, const FString& Text, int32 Size, FLinearColor Color)
{
    auto* Block = Tree->ConstructWidget<UTextBlock>();
    Block->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", Size));
    Block->SetText(FText::FromString(Text));
    Block->SetColorAndOpacity(FSlateColor(Color));
    Block->SetVisibility(ESlateVisibility::HitTestInvisible);
    return Block;
}

void Action(UWidgetTree* Tree, UButton* Button, const TCHAR* Icon, const FString& Text,
            bool bAccent, const TCHAR* Key)
{
    Button->SetStyle(ButtonStyle(bAccent));
    const auto Foreground = bAccent ? Ink : FLinearColor::White;
    auto* Row = Tree->ConstructWidget<UHorizontalBox>();
    auto* Badge = Tree->ConstructWidget<UImage>();
    const bool bHDD = FCString::Strcmp(Icon, TEXT("IconHDD")) == 0;
    Badge->SetBrush(Sprite(Icon, bHDD ? FVector2D(43,34) : FVector2D(25,25), 0, Foreground));
    Row->AddChildToHorizontalBox(Badge)->SetVerticalAlignment(VAlign_Center);
    auto* Caption = Label(Tree, Text, Key ? 20 : 18, Foreground);
    Caption->SetJustification(ETextJustify::Center);
    auto* TitleSlot = Row->AddChildToHorizontalBox(Caption);
    TitleSlot->SetPadding(FMargin(10,0,0,0));
    TitleSlot->SetVerticalAlignment(VAlign_Center);
    if (Key)
    {
        auto* Keycap = Tree->ConstructWidget<UBorder>();
        Keycap->SetBrush(Sprite(TEXT("InputFieldBackground"), FVector2D(24,24), .38f, bAccent ? Ink : Lime));
        Keycap->SetPadding(FMargin(9,3));
        Keycap->SetContent(Label(Tree, Key, 15, bAccent ? Lime : Ink));
        auto* KeySlot = Row->AddChildToHorizontalBox(Keycap);
        KeySlot->SetPadding(FMargin(16,0,0,0));
        KeySlot->SetVerticalAlignment(VAlign_Center);
    }
    auto* Box = Tree->ConstructWidget<USizeBox>();
    Box->SetMinDesiredHeight(Key ? 56.f : 52.f);
    Box->SetContent(Row);
    Box->SetVisibility(ESlateVisibility::HitTestInvisible);
    auto* Slot = CastChecked<UButtonSlot>(Button->AddChild(Box));
    Slot->SetHorizontalAlignment(HAlign_Center);
    Slot->SetVerticalAlignment(VAlign_Center);
    Slot->SetPadding(FMargin(0));
}
}
