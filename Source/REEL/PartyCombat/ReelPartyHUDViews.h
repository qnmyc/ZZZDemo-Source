#pragma once
#include "CoreMinimal.h"
#include "Components/CanvasPanelSlot.h"
#include "Styling/SlateTypes.h"
#include "ReelPartyHUDViews.generated.h"

class UUserWidget;
class UWidgetTree;
class UCanvasPanel;
class UImage;
class UProgressBar;
class UTextBlock;
class UTexture2D;
class UMaterialInterface;
class UMaterialInstanceDynamic;

struct FReelMemberViewData
{
    bool bValid = false;
    FName Id;
    FText Name;
    UTexture2D* Portrait = nullptr;
    UTexture2D* ChainPortrait = nullptr;
    float Health = 0.f, MaxHealth = 1.f, Energy = 0.f, MaxEnergy = 1.f;
    float EXEnergyCost = -1.f;
};
struct FReelSkillViewData
{
    bool bReady = false;
    float Opacity = 1.f;
    FString Label;
};
struct FReelChainViewData
{
    bool bSelecting = false;
    float Deadline = 0.f, Duration = 3.f;
    FReelMemberViewData Candidates[2];
};
struct FReelEnemyViewData
{
    TWeakObjectPtr<AActor> Actor;
    bool bValid = false, bStunned = false;
    FString Name;
    FVector Location = FVector::ZeroVector;
    float Health = 0.f, MaxHealth = 1.f, Daze = 0.f, MaxDaze = 1.f;
};
struct FReelPartyHUDViewData
{
    TArray<FReelMemberViewData> Members;
    int32 CurrentIndex = INDEX_NONE;
    FReelSkillViewData Skills[4];
    bool bSwitchReady = false;
    float UltimateEnergy = 0.f;
    FReelChainViewData Chain;
    FReelEnemyViewData Enemy;
    TArray<FReelEnemyViewData> Enemies;
    FString Support, Hits, AirHint, Prompt, PerfectDodge, Parry;
};

/** Layout templates come from the saved designer tree, not duplicated C++ coordinates. */
struct FReelMemberViewLayout
{
    FAnchorData Group;
    TMap<FName, FAnchorData> Children;
    TSet<FName> HiddenChildren;
    FProgressBarStyle EnergyStyle;
};

/** View objects bind existing groups once; no gameplay state or authority lives in these objects. */
UCLASS()
class REEL_API UReelMemberHUDView : public UObject
{
    GENERATED_BODY()
public:
    bool Bind(UCanvasPanel* Group, int32 Index);
    FReelMemberViewLayout CaptureLayout() const;
    void SetLayout(const FReelMemberViewLayout& Shape, const FAnchorData& GroupLayout, bool bPrimary);
    void Present(const FReelMemberViewData& Data, UMaterialInterface* PortraitMaterial,
        UMaterialInterface* HealthFill, UTexture2D* HealthBackground);
private:
    UPROPERTY() TObjectPtr<UCanvasPanel> Panel;
    UPROPERTY() TObjectPtr<UImage> Portrait;
    UPROPERTY() TObjectPtr<UProgressBar> Health;
    UPROPERTY() TObjectPtr<UProgressBar> Energy;
    UPROPERTY() TObjectPtr<UImage> EXThresholdMarker;
    UPROPERTY() TObjectPtr<UTextBlock> Values;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Face;
    FString Prefix;
};

UCLASS()
class REEL_API UReelSkillHUDView : public UObject
{
    GENERATED_BODY()
public:
    bool Bind(UCanvasPanel* Group, FName IconName, FName LabelName = NAME_None);
    void Present(const FReelSkillViewData& Data, UTexture2D* Texture, const FLinearColor& Tint);
private:
    UPROPERTY() TObjectPtr<UImage> Icon;
    UPROPERTY() TObjectPtr<UTextBlock> Label;
};

UCLASS()
class REEL_API UReelChainHUDView : public UObject
{
    GENERATED_BODY()
public:
    bool Bind(UCanvasPanel* Group);
    void Present(const FReelChainViewData& Data, const TMap<FName, TObjectPtr<UMaterialInterface>>& Materials, float ServerTime);
private:
    UPROPERTY() TObjectPtr<UCanvasPanel> Panel;
    UPROPERTY() TObjectPtr<UProgressBar> Fill;
    UPROPERTY() TObjectPtr<UTextBlock> Time;
    UPROPERTY() TArray<TObjectPtr<UCanvasPanel>> Sides;
    UPROPERTY() TArray<TObjectPtr<UImage>> Portraits;
    UPROPERTY() TArray<TObjectPtr<UTextBlock>> Names;
};

UCLASS()
class REEL_API UReelEnemyHUDView : public UObject
{
    GENERATED_BODY()
public:
    static UCanvasPanel* CreatePanel(UCanvasPanel* Template, UWidgetTree* Tree);
    bool Bind(UCanvasPanel* Group, UImage* DirectionWidget);
    void Present(const FReelEnemyViewData& Data, APlayerController* Player, UUserWidget* ViewportContext, TArray<FBox2D>& Occupied, bool bBar = true);
    void Remove();
    TWeakObjectPtr<AActor> Actor;
private:
    UPROPERTY() TObjectPtr<UCanvasPanel> Panel;
    UPROPERTY() TObjectPtr<UImage> Direction;
    UPROPERTY() TObjectPtr<UProgressBar> Health;
    UPROPERTY() TObjectPtr<UProgressBar> Daze;
    UPROPERTY() TObjectPtr<UTextBlock> Name;
    UPROPERTY() TObjectPtr<UTextBlock> HealthValue;
};
