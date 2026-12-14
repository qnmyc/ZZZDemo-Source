#include "PartyCombat/ReelPartyHUDViews.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/CanvasPanel.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"

namespace
{
UWidget* Child(UWidget* Root, FName Name)
{
    if (!Root) return nullptr;
    if (Root->GetFName() == Name) return Root;
    if (auto* Panel = Cast<UPanelWidget>(Root))
        for (auto* Item : Panel->GetAllChildren())
            if (auto* Found = Child(Item, Name)) return Found;
    return nullptr;
}
float Ratio(float Value, float Maximum) { return Maximum > 0.f ? FMath::Clamp(Value / Maximum, 0.f, 1.f) : 0.f; }
void Text(UTextBlock* Widget, const FString& Value)
{
    if (Widget && Widget->GetText().ToString() != Value) Widget->SetText(FText::FromString(Value));
}
}

bool UReelMemberHUDView::Bind(UCanvasPanel* Group, int32 Index)
{
    Panel = Group;
    Prefix = FString::Printf(TEXT("Member%d"), Index);
    Portrait = Cast<UImage>(Child(Panel, FName(Prefix + TEXT("Portrait"))));
    Health = Cast<UProgressBar>(Child(Panel, FName(Prefix + TEXT("Health"))));
    Energy = Cast<UProgressBar>(Child(Panel, FName(Prefix + TEXT("Energy"))));
    EXThresholdMarker = Cast<UImage>(Child(Panel, FName(Prefix + TEXT("EXThresholdMarker"))));
    Values = Cast<UTextBlock>(Child(Panel, FName(Prefix + TEXT("Values"))));
    return ensureMsgf(Panel && Portrait && Health && Energy && Values,
        TEXT("Incomplete party member group: %s"), *Prefix);
}
FReelMemberViewLayout UReelMemberHUDView::CaptureLayout() const
{
    FReelMemberViewLayout Result;
    if (Panel)
    {
        if (auto* CanvasSlot = Cast<UCanvasPanelSlot>(Panel->Slot)) Result.Group = CanvasSlot->GetLayout();
        for (auto* Widget : Panel->GetAllChildren())
        {
            const FName Suffix(Widget->GetName().RightChop(Prefix.Len()));
            if (auto* CanvasSlot = Cast<UCanvasPanelSlot>(Widget->Slot))
                Result.Children.Add(Suffix, CanvasSlot->GetLayout());
            if (Widget->GetVisibility() == ESlateVisibility::Collapsed || Widget->GetVisibility() == ESlateVisibility::Hidden)
                Result.HiddenChildren.Add(Suffix);
        }
        if (Energy) Result.EnergyStyle = Energy->GetWidgetStyle();
    }
    return Result;
}
void UReelMemberHUDView::SetLayout(const FReelMemberViewLayout& Shape, const FAnchorData& GroupLayout, bool bPrimary)
{
    if (!Panel) return;
    if (auto* CanvasSlot = Cast<UCanvasPanelSlot>(Panel->Slot)) CanvasSlot->SetLayout(GroupLayout);
    for (auto* Widget : Panel->GetAllChildren())
    {
        const FName Suffix(Widget->GetName().RightChop(Prefix.Len()));
        if (auto* CanvasSlot = Cast<UCanvasPanelSlot>(Widget->Slot))
            if (const auto* Layout = Shape.Children.Find(Suffix)) CanvasSlot->SetLayout(*Layout);
        const bool bHidden = Shape.HiddenChildren.Contains(Suffix);
        Widget->SetVisibility(bHidden ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
        Widget->SetRenderOpacity(bHidden ? 0.f : 1.f);
    }
    if (Energy) Energy->SetWidgetStyle(Shape.EnergyStyle);
}
void UReelMemberHUDView::Present(const FReelMemberViewData& Data, UMaterialInterface* PortraitMaterial,
    UMaterialInterface* HealthFill, UTexture2D* HealthBackground)
{
    if (!Panel) return;
    Panel->SetVisibility(Data.bValid ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    if (!Data.bValid || !Portrait || !Health || !Energy) return;
    Health->SetPercent(Ratio(Data.Health, Data.MaxHealth));
    Energy->SetPercent(Ratio(Data.Energy, Data.MaxEnergy));
    if (EXThresholdMarker)
    {
        const bool bHasThreshold = Data.EXEnergyCost > 0.f && Data.MaxEnergy >= Data.EXEnergyCost;
        EXThresholdMarker->SetVisibility(bHasThreshold ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        if (bHasThreshold)
        {
            const auto* EnergySlot = Cast<UCanvasPanelSlot>(Energy->Slot);
            auto* MarkerSlot = Cast<UCanvasPanelSlot>(EXThresholdMarker->Slot);
            if (EnergySlot && MarkerSlot)
            {
                const FVector2D Size = MarkerSlot->GetSize();
                const FVector2D BarSize = EnergySlot->GetSize();
                MarkerSlot->SetPosition(EnergySlot->GetPosition() + FVector2D(
                    BarSize.X * Ratio(Data.EXEnergyCost, Data.MaxEnergy) - Size.X * .5,
                    (BarSize.Y - Size.Y) * .5));
            }
        }
    }
    Text(Values, FString::Printf(TEXT("%.0f/%.0f"), Data.Health, Data.MaxHealth));
    if (HealthFill && Health->GetWidgetStyle().FillImage.GetResourceObject() != HealthFill)
    {
        auto Style = Health->GetWidgetStyle();
        Style.FillImage.SetResourceObject(HealthFill);
        if (HealthBackground) Style.BackgroundImage.SetResourceObject(HealthBackground);
        Health->SetWidgetStyle(Style);
    }
    if (PortraitMaterial)
    {
        if (!Face || Face->Parent != PortraitMaterial) Face = UMaterialInstanceDynamic::Create(PortraitMaterial, this);
        const auto* PortraitSlot = Cast<UCanvasPanelSlot>(Portrait->Slot);
        const auto Size = PortraitSlot ? PortraitSlot->GetSize() : FVector2D(1,1);
        const float Aspect = Data.Portrait ? float(Data.Portrait->GetSizeX()) / FMath::Max(1, Data.Portrait->GetSizeY()) : 1.f;
        const float CropY = .34f;
        const float CropX = CropY * Size.X / FMath::Max(1., Size.Y) / Aspect;
        Face->SetVectorParameterValue(TEXT("CropScale"), FLinearColor(CropX,CropY,0,0));
        Face->SetVectorParameterValue(TEXT("CropOffset"), FLinearColor(.5f-CropX*.5f,.1f,0,0));
        if (Portrait->GetBrush().GetResourceObject() != Face) Portrait->SetBrushFromMaterial(Face);
    }
    else if (Portrait->GetBrush().GetResourceObject() != Data.Portrait) Portrait->SetBrushFromTexture(Data.Portrait);
}

bool UReelSkillHUDView::Bind(UCanvasPanel* Group, FName IconName, FName LabelName)
{
    Icon = Cast<UImage>(Child(Group, IconName));
    Label = LabelName.IsNone() ? nullptr : Cast<UTextBlock>(Child(Group, LabelName));
    return ensureMsgf(Icon, TEXT("Missing skill icon %s"), *IconName.ToString());
}
void UReelSkillHUDView::Present(const FReelSkillViewData& Data, UTexture2D* Texture, const FLinearColor& Tint)
{
    if (!Icon) return;
    if (Texture && Icon->GetBrush().GetResourceObject() != Texture) Icon->SetBrushFromTexture(Texture);
    Icon->SetColorAndOpacity(Tint);
    Icon->SetRenderOpacity(Data.Opacity);
    Text(Label, Data.Label);
}

bool UReelChainHUDView::Bind(UCanvasPanel* Group)
{
    Panel = Group;
    Fill = Cast<UProgressBar>(Child(Panel, TEXT("ChainQTEFill")));
    Time = Cast<UTextBlock>(Child(Panel, TEXT("ChainQTETime")));
    Sides.Reset(); Portraits.Reset(); Names.Reset();
    for (const auto* Prefix : {TEXT("ChainQTELeft"), TEXT("ChainQTERight")})
    {
        Sides.Add(Cast<UCanvasPanel>(Child(Panel, Prefix)));
        Portraits.Add(Cast<UImage>(Child(Panel, FName(FString(Prefix)+TEXT("Portrait")))));
        Names.Add(Cast<UTextBlock>(Child(Panel, FName(FString(Prefix)+TEXT("Name")))));
    }
    return ensureMsgf(Panel && Fill && Time && Sides[0] && Sides[1] && Portraits[0] && Portraits[1], TEXT("Incomplete chain QTE group"));
}
void UReelChainHUDView::Present(const FReelChainViewData& Data,
    const TMap<FName, TObjectPtr<UMaterialInterface>>& Materials, float ServerTime)
{
    if (!Panel) return;
    Panel->SetVisibility(Data.bSelecting ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    if (!Data.bSelecting) return;
    const float Remaining = FMath::Max(0.f, Data.Deadline-ServerTime);
    if (auto* Word = Cast<UImage>(Child(Panel, TEXT("ChainQTESwitchWord"))))
    {
        const FVector2D Viewport = UWidgetLayoutLibrary::GetViewportSize(Panel) /
            FMath::Max(.01f, UWidgetLayoutLibrary::GetViewportScale(Panel));
        const float Age = FMath::Max(0.f, Data.Duration-Remaining);
        const FVector2D WordSize(Viewport.X*.95f, Viewport.X*.475f);
        if (auto* Slot = Cast<UCanvasPanelSlot>(Word->Slot))
        {
            Slot->SetSize(WordSize);
            Slot->SetPosition(FVector2D((720.f-WordSize.X)*.5f, 210.f-Viewport.Y*.5f-WordSize.Y*.5f));
        }
        Word->SetRenderTransformPivot(FVector2D(.5f));
        Word->SetRenderScale(FVector2D(FMath::Lerp(1.08f,1.f,FMath::Clamp(Age/.2f,0.f,1.f))));
        Word->SetRenderOpacity(.8f*FMath::Clamp(Age/.08f,0.f,1.f)*FMath::Clamp(Remaining/.1f,0.f,1.f));
    }
    if (Fill) Fill->SetPercent(Ratio(Remaining, Data.Duration));
    const int32 Centiseconds = FMath::CeilToInt(Remaining*100.f);
    Text(Time, FString::Printf(TEXT("%02d:%02d:%02d"), Centiseconds/6000, (Centiseconds/100)%60, Centiseconds%100));
    for (int32 Side=0; Side<2; ++Side)
    {
        const auto& Candidate = Data.Candidates[Side];
        if (Sides[Side]) Sides[Side]->SetVisibility(Candidate.bValid ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        if (!Candidate.bValid) continue;
        if (auto* Portrait = Portraits[Side].Get())
        {
            const auto* Material = Materials.Find(Candidate.Id);
            if (Material && *Material) Portrait->SetBrushFromMaterial(*Material);
            else Portrait->SetBrushFromTexture(Candidate.ChainPortrait ? Candidate.ChainPortrait : Candidate.Portrait);
        }
        Text(Names[Side], Candidate.Name.ToString());
    }
}

bool UReelEnemyHUDView::Bind(UCanvasPanel* Group, UImage* DirectionWidget)
{
    Panel = Group;
    Direction = DirectionWidget;
    Health = Cast<UProgressBar>(Child(Panel, TEXT("TargetHealth")));
    Daze = Cast<UProgressBar>(Child(Panel, TEXT("TargetDaze")));
    Name = Cast<UTextBlock>(Child(Panel, TEXT("TargetText")));
    HealthValue = Cast<UTextBlock>(Child(Panel, TEXT("TargetHealthValue")));
    return ensureMsgf(Panel && Health && Daze && Name && HealthValue, TEXT("Incomplete enemy HUD group"));
}
void UReelEnemyHUDView::Present(const FReelEnemyViewData& Data, APlayerController* Player, UUserWidget* ViewportContext, TArray<FBox2D>& Occupied, bool bBar)
{
    if (Panel) Panel->SetVisibility(ESlateVisibility::Collapsed);
    if (Direction) Direction->SetVisibility(ESlateVisibility::Collapsed);
    if (!Data.bValid || !Player || !Panel) return;
    const auto View = UWidgetLayoutLibrary::GetViewportSize(ViewportContext) /
        FMath::Max(.01f, UWidgetLayoutLibrary::GetViewportScale(ViewportContext));
    FVector2D Screen;
    const bool bProjected = UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(Player, Data.Location, Screen, true);
    if (bProjected && Screen.X >= 0 && Screen.X <= View.X && Screen.Y >= 0 && Screen.Y <= View.Y)
    {
        if (bBar)
        {
            FVector2D Size(1, 1);
            if (const auto* Slot = Cast<UCanvasPanelSlot>(Panel->Slot)) Size = Slot->GetSize();
            for (auto* Widget : Panel->GetAllChildren())
                if (Widget->GetVisibility() != ESlateVisibility::Collapsed)
                    if (const auto* Slot = Cast<UCanvasPanelSlot>(Widget->Slot))
                        Size = Size.ComponentMax(Slot->GetPosition() + Slot->GetSize());
            const FVector2D Maximum = (View - Size - FVector2D(8, 8)).ComponentMax(FVector2D(8, 8));
            const auto Clamp = [&Maximum](FVector2D Point)
            {
                return FVector2D(FMath::Clamp(Point.X, 8., Maximum.X), FMath::Clamp(Point.Y, 8., Maximum.Y));
            };
            FVector2D Position = Clamp(Screen - FVector2D(Size.X * .5, Size.Y + 6));
            const FVector2D Base = Position;
            // Nearby enemies must not paint over each other's bars.
            for (int32 Attempt = 0; Attempt < 24; ++Attempt)
            {
                const FBox2D Bounds(Position, Position + Size);
                if (!Occupied.ContainsByPredicate([&Bounds](const FBox2D& Other) { return Bounds.Intersect(Other); })) break;
                const int32 Step = Attempt / 2 + 1;
                Position = Clamp(Base + FVector2D(0, (Attempt % 2 ? 1 : -1) * Step * (Size.Y + 4)));
            }
            Occupied.Add(FBox2D(Position, Position + Size));
            Panel->SetVisibility(ESlateVisibility::HitTestInvisible);
            if (auto* CanvasSlot = Cast<UCanvasPanelSlot>(Panel->Slot))
            {
                CanvasSlot->SetAnchors(FAnchors(0, 0));
                CanvasSlot->SetAlignment(FVector2D::ZeroVector);
                CanvasSlot->SetPosition(Position);
            }
        }
    }
    else if (Direction && Player->GetPawn())
    {
        const FVector Delta = Data.Location-Player->GetPawn()->GetActorLocation();
        const FVector Local = FRotator(0,Player->GetControlRotation().Yaw,0).UnrotateVector(Delta);
        FVector2D Bearing(Local.Y,-Local.X);
        Bearing.Normalize();
        const FVector2D Center = View*.5;
        const float Radius = FMath::Min((Center.X-50)/FMath::Max(.001f,FMath::Abs(Bearing.X)),
            (Center.Y-80)/FMath::Max(.001f,FMath::Abs(Bearing.Y)));
        if (auto* CanvasSlot = Cast<UCanvasPanelSlot>(Direction->Slot)) CanvasSlot->SetPosition(Center+Bearing*Radius-FVector2D(17,17));
        Direction->SetRenderTransformAngle(FMath::RadiansToDegrees(FMath::Atan2(Bearing.Y,Bearing.X)));
        Direction->SetVisibility(ESlateVisibility::HitTestInvisible);
    }
    Text(Name, Data.Name);
    if (Health) Health->SetPercent(Ratio(Data.Health,Data.MaxHealth));
    const auto Color = Data.bStunned ? FLinearColor(1,.04f,.02f,1) : FLinearColor(1,.75f,.02f,1);
    if (Daze) { Daze->SetPercent(Ratio(Data.Daze,Data.MaxDaze)); Daze->SetFillColorAndOpacity(Color); }
    Text(HealthValue,FString::Printf(TEXT("%.0f"),Data.Health));
    if (HealthValue) HealthValue->SetColorAndOpacity(FSlateColor(Color));
}

void UReelEnemyHUDView::Remove()
{
    if (Panel) Panel->RemoveFromParent();
    Actor.Reset();
}

UCanvasPanel* UReelEnemyHUDView::CreatePanel(UCanvasPanel* Template, UWidgetTree* Tree)
{
    auto* Parent = Template ? Cast<UCanvasPanel>(Template->GetParent()) : nullptr;
    if (!Parent || !Tree) return nullptr;
    // Designer children belong to WidgetTree rather than their panels. A plain
    // panel duplicate retains those external children, so clone the tree explicitly.
    TFunction<UWidget*(UWidget*, UObject*, FName)> Clone;
    Clone = [&Clone](UWidget* Source, UObject* Outer, FName Name) -> UWidget*
    {
        if (auto* SourcePanel = Cast<UCanvasPanel>(Source))
        {
            auto* Copy = NewObject<UCanvasPanel>(Outer, Name);
            Copy->SetVisibility(SourcePanel->GetVisibility());
            Copy->SetRenderOpacity(SourcePanel->GetRenderOpacity());
            Copy->SetRenderTransform(SourcePanel->GetRenderTransform());
            Copy->SetRenderTransformPivot(SourcePanel->GetRenderTransformPivot());
            Copy->SetClipping(SourcePanel->GetClipping());
            for (auto* ChildWidget : SourcePanel->GetAllChildren())
            {
                auto* ChildCopy = Clone(ChildWidget, Copy, ChildWidget->GetFName());
                auto* NewSlot = Copy->AddChildToCanvas(ChildCopy);
                if (const auto* OldSlot = Cast<UCanvasPanelSlot>(ChildWidget->Slot))
                {
                    NewSlot->SetLayout(OldSlot->GetLayout());
                    NewSlot->SetAutoSize(OldSlot->GetAutoSize());
                    NewSlot->SetZOrder(OldSlot->GetZOrder());
                }
            }
            return Copy;
        }
        // Exclude Slot.Parent so the duplicate cannot pull in the old HUD.
        TGuardValue<TObjectPtr<UPanelSlot>> ParentSlotGuard(Source->Slot, nullptr);
        return DuplicateObject<UWidget>(Source, Outer, Name);
    };
    auto* Panel = CastChecked<UCanvasPanel>(Clone(Template, Tree,
        MakeUniqueObjectName(Tree, UCanvasPanel::StaticClass(), TEXT("EnemyBar"))));
    auto* Slot = Parent->AddChildToCanvas(Panel);
    if (const auto* SourceSlot = Cast<UCanvasPanelSlot>(Template->Slot))
    {
        Slot->SetLayout(SourceSlot->GetLayout());
        Slot->SetZOrder(SourceSlot->GetZOrder());
    }
    return Panel;
}
