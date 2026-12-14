#include "UI/ReelDamageNumber.h"
#include "PartyCombat/ReelTrainingEnemy.h"
#include "AbilitySystemComponent.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/Pawn.h"
#include "Player/ReelGASPlayerController.h"
#include "Styling/CoreStyle.h"

TSharedRef<SWidget> UReelDamageNumberWidget::RebuildWidget()
{
    if (!WidgetTree) WidgetTree = NewObject<UWidgetTree>(this);
    DamageText = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("DamageText")));
    if (!WidgetTree->RootWidget)
    {
        DamageText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DamageText"));
        auto Font = FCoreStyle::GetDefaultFontStyle("Bold", 24);
        Font.OutlineSettings.OutlineSize = 2;
        Font.OutlineSettings.OutlineColor = FLinearColor::Black;
        DamageText->SetFont(Font);
        DamageText->SetJustification(ETextJustify::Center);
        WidgetTree->RootWidget = DamageText;
    }
    return Super::RebuildWidget();
}

void UReelDamageNumberWidget::ActivateNumber(float Damage, bool bIncoming)
{
    StopAllAnimations();
    SetRenderOpacity(1.f);
    SetRenderTransform(FWidgetTransform());
    SetVisibility(ESlateVisibility::HitTestInvisible);
    if (DamageText)
    {
        FNumberFormattingOptions Format;
        Format.SetUseGrouping(false);
        Format.SetMaximumFractionalDigits(0);
        DamageText->SetText(FText::AsNumber(FMath::Max(1.f, Damage), &Format));
        DamageText->SetColorAndOpacity(FSlateColor(bIncoming ? IncomingColor : OutgoingColor));
    }
}

void UReelDamageNumberWidget::ResetNumber()
{
    StopAllAnimations();
    SetVisibility(ESlateVisibility::Collapsed);
    SetRenderOpacity(1.f);
    SetRenderTransform(FWidgetTransform());
    if (DamageText) DamageText->SetText(FText::GetEmpty());
    RemoveFromParent();
}

UReelDamageNumberComponent::UReelDamageNumberComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    WidgetClass = UReelDamageNumberWidget::StaticClass();
}

namespace
{
    AReelGASPlayerController* DamageController(UAbilitySystemComponent* ASC)
    {
        if (!ASC) return nullptr;
        // The PlayerState remains valid when an old member Pawn loses possession.
        if (auto* State = Cast<APlayerState>(ASC->GetOwnerActor()))
            return Cast<AReelGASPlayerController>(State->GetOwner());
        if (auto* Pawn = Cast<APawn>(ASC->GetAvatarActor()))
            return Cast<AReelGASPlayerController>(Pawn->GetController());
        return nullptr;
    }
}

void UReelDamageNumberComponent::NotifyDamage(UAbilitySystemComponent* Source, UAbilitySystemComponent* Target, float Damage)
{
    if (!Target || !Target->IsOwnerActorAuthoritative() || !FMath::IsFinite(Damage) || Damage <= 0.f) return;
    AActor* Avatar = Target->GetAvatarActor();
    if (!IsValid(Avatar)) return;
    const auto* Enemy = Cast<AReelTrainingEnemy>(Avatar);
    const FVector Location = Enemy ? Enemy->GetDamageNumberLocation() : Avatar->GetActorLocation() + FVector(0.f, 0.f, 80.f);
    auto* Attacker = DamageController(Source);
    auto* Victim = DamageController(Target);
    // Snapshot coordinates before hit/death callbacks can remove the target. No replicated Actor dependency.
    if (Attacker) Attacker->ClientShowDamageNumber(Damage, Location, Attacker == Victim);
    if (Victim && Victim != Attacker) Victim->ClientShowDamageNumber(Damage, Location, true);
}

void UReelDamageNumberComponent::ShowNumber(float Damage, const FVector& Location, bool bIncoming)
{
    auto* PC = Cast<APlayerController>(GetOwner());
    if (!PC || !PC->IsLocalController() || !PC->GetLocalPlayer() || !WidgetClass ||
        !FMath::IsFinite(Damage) || Damage <= 0.f || Location.ContainsNaN()) return;
    FVector2D Screen;
    if (!UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC, Location, Screen, true)) return;
    const int32 Limit = FMath::Clamp(MaxNumbers, 1, 256);
    while (Active.Num() >= Limit) ReleaseNumber(0);
    if (!Pool.IsInitialized())
    {
        Pool.SetWorld(GetWorld());
        Pool.SetDefaultPlayerController(PC);
    }
    auto* Widget = Pool.GetOrCreateInstance<UReelDamageNumberWidget>(WidgetClass);
    if (!Widget) return;
    Widget->ActivateNumber(Damage, bIncoming);
    Widget->SetAlignmentInViewport(FVector2D(.5f, .5f));
    const FVector2D Offset((static_cast<int32>(Sequence++ % 5) - 2) * 14.f, 0.f);
    Widget->SetPositionInViewport(Screen + Offset, false); // Projection already removes DPI scale.
    if (!Widget->AddToPlayerScreen(30))
    {
        Widget->ResetNumber();
        Pool.Release(Widget);
        return;
    }
    Active.Add({Widget, Location, Offset, 0.f});
    SetComponentTickEnabled(true);
}

void UReelDamageNumberComponent::ReleaseNumber(int32 Index)
{
    auto* Widget = Active[Index].Widget;
    Widget->ResetNumber();
    Pool.Release(Widget); // Keep Slate cached for reuse; EndPlay releases it explicitly.
    Active.RemoveAt(Index);
}

void UReelDamageNumberComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime, TickType, TickFunction);
    auto* PC = Cast<APlayerController>(GetOwner());
    for (int32 Index = Active.Num() - 1; Index >= 0; --Index)
    {
        auto& Entry = Active[Index];
        Entry.Age += DeltaTime;
        const float Progress = Entry.Age / FMath::Max(.1f, Lifetime);
        if (!PC || Progress >= 1.f)
        {
            ReleaseNumber(Index);
            continue;
        }
        FVector2D Screen;
        const bool bVisible = UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC, Entry.Location, Screen, true);
        Entry.Widget->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        if (bVisible)
        {
            Entry.Widget->SetPositionInViewport(Screen + Entry.Offset + FVector2D(0.f, -RisePixels * Progress), false);
            Entry.Widget->SetRenderOpacity(1.f - FMath::Clamp((Progress - .55f) / .45f, 0.f, 1.f));
        }
    }
    if (Active.IsEmpty()) SetComponentTickEnabled(false);
}

void UReelDamageNumberComponent::ClearNumbers()
{
    while (!Active.IsEmpty()) ReleaseNumber(Active.Num() - 1);
    Pool.ResetPool(); // Break cached Slate/UObject references on travel and disconnect.
    Pool.SetWorld(nullptr);
    Pool.SetDefaultPlayerController(nullptr);
    Sequence = 0;
    SetComponentTickEnabled(false);
}

void UReelDamageNumberComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    ClearNumbers();
    Super::EndPlay(Reason);
}
