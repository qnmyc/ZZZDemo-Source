#pragma once
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateTypes.h"
#include "GameFramework/GameModeBase.h"
#include "ReelServerConnection.generated.h"
class SWidget;
class SEditableTextBox;
class APlayerController;
struct FStreamableHandle;

/** Minimal local account form followed by the existing development server admission. */
UCLASS()
class REEL_API UReelServerConnection : public UGameInstanceSubsystem, public FTickableGameObject
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UReelServerConnection,STATGROUP_Tickables); }
    virtual bool IsTickable() const override;
    UFUNCTION(BlueprintCallable) void Connect();
    void Disconnect();
    void Accepted();
    void PrepareMap(const FString& Map);
    void Failed(const FString& Reason);
    UFUNCTION(BlueprintPure) FString GetStatus() const { return Status; }
    static bool IsValidDevelopmentIdentity(const FString& Identity);
    FString GetDevelopmentIdentity();
private:
    friend class FReelDemoLoginTest;
    TSharedRef<SWidget> BuildLoginForm();
    void Register();
    void FormError(const FString& Error);
    void ApplyOverlayInputMode();
    void ShowOverlay(bool bLogin);
    void HideOverlay();
    FString Status=TEXT("连接服务器后进入游戏");
    FString ExpectedMap;
    bool bConnecting=false;
    bool bLoginOverlay=false;
    double Deadline=0.;
    TSharedPtr<SWidget> Overlay;
    TSharedPtr<SEditableTextBox> UsernameInput;
    TSharedPtr<SEditableTextBox> PasswordInput;
    TWeakObjectPtr<APlayerController> OverlayController;
    FString DevelopmentIdentity;
    UPROPERTY() TObjectPtr<class UTexture2D> LoginBackground;
    FSlateBrush LoginBackgroundBrush;
    // Slate references these styles by address while the viewport overlay is alive.
    UPROPERTY(Transient) FSlateBrush LoginPanel;
    UPROPERTY(Transient) FSlateBrush LoginRim;
    UPROPERTY(Transient) FSlateBrush LoginMark;
    UPROPERTY(Transient) FSlateBrush LoginIcon;
    UPROPERTY(Transient) FEditableTextBoxStyle EntryStyle;
    UPROPERTY(Transient) FButtonStyle SignInStyle;
    UPROPERTY(Transient) FButtonStyle RegisterStyle;
    TSharedPtr<FStreamableHandle> Preload;
};

UCLASS()
class REEL_API AReelLoginGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AReelLoginGameMode();
};
