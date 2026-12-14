#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateTypes.h"

class UButton;
class UWidgetTree;
class UTextBlock;

namespace ReelInterface
{
    inline const FLinearColor Lime = FLinearColor::FromSRGBColor(FColor(208,255,42));
    inline const FLinearColor Ink = FLinearColor::FromSRGBColor(FColor(14,14,16));
    inline const FLinearColor Muted = FLinearColor::FromSRGBColor(FColor(192,194,200));

    // The calling Slate style or UMG widget owns the texture reference.
    FSlateBrush Sprite(const TCHAR* Name, FVector2D Size, float Slice = 0.f,
                       FLinearColor Tint = FLinearColor::White);
    FButtonStyle ButtonStyle(bool bAccent);
    UTextBlock* Label(UWidgetTree* Tree, const FString& Text, int32 Size, FLinearColor Color);
    void Action(UWidgetTree* Tree, UButton* Button, const TCHAR* Icon, const FString& Text,
                bool bAccent, const TCHAR* Key = nullptr);
}
