#include "Online/ReelServerConnection.h"
#include "Online/ReelDemoAccounts.h"
#include "CommonUserSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/PlayerController.h"
#include "PartyCombat/ReelPartyCombatGameMode.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/PackageName.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Images/SThrobber.h"
#include "Widgets/Images/SImage.h"
#include "UI/ReelInterfaceStyle.h"
#include "Widgets/SLeafWidget.h"
#include "Rendering/DrawElements.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Engine/Texture2D.h"
#include "TimerManager.h"

namespace
{
/** Uniform cover scaling independent of the login panel's desired size. */
class SReelLoginBackground final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SReelLoginBackground) {} SLATE_ARGUMENT(const FSlateBrush*, Brush) SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        Brush=Args._Brush;
        SetVisibility(EVisibility::HitTestInvisible);
        SetClipping(EWidgetClipping::ClipToBounds);
    }
    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry& Geometry,const FSlateRect&,FSlateWindowElementList& Elements,
        int32 Layer,const FWidgetStyle& Style,bool) const override
    {
        if (!Brush || Brush->ImageSize.X<=0 || Brush->ImageSize.Y<=0) return Layer;
        const FVector2D ViewSize=Geometry.GetLocalSize();
        const FVector2D SourceSize(Brush->ImageSize);
        const float Scale=FMath::Max(ViewSize.X/SourceSize.X,ViewSize.Y/SourceSize.Y);
        const FVector2D DrawSize=SourceSize*Scale;
        const FVector2D Offset=(ViewSize-DrawSize)*.5f;
        FSlateDrawElement::MakeBox(Elements,Layer,Geometry.ToPaintGeometry(DrawSize,FSlateLayoutTransform(Offset)),
            Brush,ESlateDrawEffect::None,Style.GetColorAndOpacityTint());
        return Layer;
    }
private:
    const FSlateBrush* Brush=nullptr;
};
}

AReelLoginGameMode::AReelLoginGameMode() { DefaultPawnClass=nullptr;HUDClass=nullptr; }
void UReelServerConnection::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);Collection.InitializeDependency<UCommonUserSubsystem>();
}
void UReelServerConnection::Deinitialize()
{
    if (Preload) Preload->CancelHandle();Preload.Reset();HideOverlay();Super::Deinitialize();
}
bool UReelServerConnection::IsTickable() const
{
    return !IsTemplate() && GetWorld() && GetWorld()->IsGameWorld() && GetWorld()->GetNetMode()!=NM_DedicatedServer;
}
bool UReelServerConnection::IsValidDevelopmentIdentity(const FString& Identity)
{
    if (Identity.Len()<3 || Identity.Len()>48) return false;
    for (TCHAR C:Identity) if (!FChar::IsAlnum(C) && C!='_' && C!='-') return false;
    return true;
}
FString UReelServerConnection::GetDevelopmentIdentity()
{
    if (DevelopmentIdentity.IsEmpty())
    {
        DevelopmentIdentity=TEXT("Dev_")+FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(12);
        FParse::Value(FCommandLine::Get(),TEXT("ReelDevUser="),DevelopmentIdentity);
    }
    return DevelopmentIdentity;
}
TSharedRef<SWidget> UReelServerConnection::BuildLoginForm()
{
    auto ClearError=[this](const FText&)
    {
        if (UsernameInput) UsernameInput->SetError(FText::GetEmpty());
        if (PasswordInput) PasswordInput->SetError(FText::GetEmpty());
    };
    using namespace ReelInterface;
    EntryStyle = FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
    EntryStyle.SetBackgroundColor(FLinearColor::White)
        .SetBackgroundImageNormal(Sprite(TEXT("InputFieldBackground"), FVector2D(32,32), .38f, FLinearColor(.70f,.70f,.73f)))
        .SetBackgroundImageHovered(Sprite(TEXT("InputFieldBackground"), FVector2D(32,32), .38f))
        .SetBackgroundImageFocused(Sprite(TEXT("InputFieldBackground"), FVector2D(32,32), .38f, FLinearColor(.9f,1.f,.69f)))
        .SetForegroundColor(Ink).SetFocusedForegroundColor(Ink).SetPadding(FMargin(22,15));
    SignInStyle = ButtonStyle(true);
    RegisterStyle = ButtonStyle(false);
    return SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,12)
        [SAssignNew(UsernameInput,SEditableTextBox).Style(&EntryStyle).HintText(FText::FromString(TEXT("用户名")))
            .Font(FCoreStyle::GetDefaultFontStyle("Bold",19)).OnTextChanged_Lambda(ClearError)]
        +SVerticalBox::Slot().AutoHeight()
        [SAssignNew(PasswordInput,SEditableTextBox).Style(&EntryStyle).HintText(FText::FromString(TEXT("密码"))).IsPassword(true)
            .Font(FCoreStyle::GetDefaultFontStyle("Bold",19)).OnTextChanged_Lambda(ClearError)
            .OnTextCommitted_Lambda([this](const FText&,ETextCommit::Type Type){if (Type==ETextCommit::OnEnter) Connect();})]
        +SVerticalBox::Slot().AutoHeight().Padding(0,24,0,0)
        [SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(.4f).Padding(0,0,6,0)
            [SNew(SButton).ButtonStyle(&RegisterStyle).HAlign(HAlign_Center).ContentPadding(FMargin(18,14))
                .OnClicked_Lambda([this]{Register();return FReply::Handled();})
                [SNew(STextBlock).ColorAndOpacity(FLinearColor::White).Font(FCoreStyle::GetDefaultFontStyle("Bold",20)).Text(FText::FromString(TEXT("注册")))]]
            +SHorizontalBox::Slot().FillWidth(.6f).Padding(6,0,0,0)
            [SNew(SButton).ButtonStyle(&SignInStyle).HAlign(HAlign_Center).ContentPadding(FMargin(18,14))
                .OnClicked_Lambda([this]{Connect();return FReply::Handled();})
                [SNew(STextBlock).ColorAndOpacity(Ink).Font(FCoreStyle::GetDefaultFontStyle("Bold",20)).Text(FText::FromString(TEXT("登录")))]]];
}
void UReelServerConnection::FormError(const FString& Error)
{
    if (PasswordInput) PasswordInput->SetError(FText::FromString(Error));
}
void UReelServerConnection::Register()
{
    if (bConnecting || !UsernameInput || !PasswordInput) return;
    FString Error;
    if (!UReelDemoAccounts::RegisterLocal(UsernameInput->GetText().ToString(),PasswordInput->GetText().ToString(),Error))
    {FormError(Error);return;}
    Connect();
}
void UReelServerConnection::ApplyOverlayInputMode()
{
    auto* PC=GetGameInstance()->GetFirstLocalPlayerController();
    if (!PC || OverlayController.Get()==PC) return;
    FInputModeUIOnly Mode;
    if (bLoginOverlay && UsernameInput) Mode.SetWidgetToFocus(UsernameInput);
    PC->SetInputMode(Mode);PC->bShowMouseCursor=bLoginOverlay;OverlayController=PC;
}
void UReelServerConnection::ShowOverlay(bool bLogin)
{
    if (!GetGameInstance()->GetGameViewportClient()) return;
    if (Overlay && bLoginOverlay==bLogin) {ApplyOverlayInputMode();return;}
    HideOverlay();bLoginOverlay=bLogin;
    if (!LoginBackground)
        LoginBackground=LoadObject<UTexture2D>(nullptr,TEXT("/Game/REEL/Presentation/T_LoginBackground.T_LoginBackground"));
    if (LoginBackground)
    {
        LoginBackgroundBrush.SetResourceObject(LoginBackground);
        // In editor-based game clients, GetSizeX/Y may report the square default
        // texture while async compilation is pending. Imported dimensions remain
        // stable both before upload and in cooked builds.
        const FIntPoint ImportedSize=LoginBackground->GetImportedSize();
        LoginBackgroundBrush.ImageSize=FVector2D(ImportedSize.X,ImportedSize.Y);
        LoginBackgroundBrush.DrawAs=ESlateBrushDrawType::Image;
    }
    using namespace ReelInterface;
    LoginPanel = Sprite(TEXT("DialogBG"), FVector2D(78,78), .49f);
    LoginRim = Sprite(TEXT("DialogOutline02"), FVector2D(122,122), .49f);
    LoginMark = Sprite(TEXT("GeneralPageBG1"), FVector2D(257,16), 0, Muted);
    LoginIcon = Sprite(TEXT("IconAgent"), FVector2D(40,40), 0, Lime);
    TSharedRef<SWidget> Content = bLogin ? BuildLoginForm() :
        StaticCastSharedRef<SWidget>(SNew(SThrobber));
    Overlay=SNew(SOverlay)
        +SOverlay::Slot()[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Ink)]
        +SOverlay::Slot()[SNew(SReelLoginBackground).Brush(&LoginBackgroundBrush)]
        +SOverlay::Slot().Padding(48,24)
        [
            SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
            .HAlign(HAlign_Left).VAlign(VAlign_Center)
            [
                SNew(SBorder).BorderImage(&LoginRim).Padding(21)
                [
                    SNew(SBorder).BorderImage(&LoginPanel).Padding(40,36)
                    [
                        SNew(SBox).WidthOverride(424.f)
                        [
                            SNew(SVerticalBox)
                            +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
                            [SNew(SImage).Image(&LoginMark)]
                            +SVerticalBox::Slot().AutoHeight().Padding(0,14,0,24)
                            [
                                SNew(SHorizontalBox)
                                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                                [SNew(SImage).Image(&LoginIcon)]
                                +SHorizontalBox::Slot().AutoWidth().Padding(12,0)
                                [SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",30))
                                    .ColorAndOpacity(FLinearColor::White)
                                    .Text(FText::FromString(bLogin ? TEXT("账号登录") : TEXT("正在连接")))]
                            ]
                            +SVerticalBox::Slot().AutoHeight()[Content]
                        ]
                    ]
                ]
            ]
        ];
    GetGameInstance()->GetGameViewportClient()->AddViewportWidgetContent(Overlay.ToSharedRef(),10000);
    ApplyOverlayInputMode();
}
void UReelServerConnection::HideOverlay()
{
    if (Overlay && GetGameInstance()->GetGameViewportClient()) GetGameInstance()->GetGameViewportClient()->RemoveViewportWidgetContent(Overlay.ToSharedRef());
    if (PasswordInput) PasswordInput->SetText(FText::GetEmpty());
    Overlay.Reset();UsernameInput.Reset();PasswordInput.Reset();OverlayController.Reset();
}
void UReelServerConnection::Connect()
{
    if (bConnecting) return;
    auto* PC=GetGameInstance()->GetFirstLocalPlayerController();if (!PC) return;
    if (!UsernameInput || !PasswordInput) {ShowOverlay(true);return;}
    FString Error;
    if (!UReelDemoAccounts::LoginLocal(UsernameInput->GetText().ToString(),PasswordInput->GetText().ToString(),Error))
    {FormError(Error);return;}
    FString Address=TEXT("127.0.0.1:7777");FParse::Value(FCommandLine::Get(),TEXT("ReelServer="),Address);
    const FString Identity=GetDevelopmentIdentity();
    if (!IsValidDevelopmentIdentity(Identity)) {FormError(TEXT("连接失败"));return;}
    // CommonUser initializes the local platform user; UE's server PreLogin grants admission.
    GetGameInstance()->GetSubsystem<UCommonUserSubsystem>()->TryToInitializeForLocalPlay(0,FInputDeviceId(),false);
    bConnecting=true;Deadline=FPlatformTime::Seconds()+60.;Status=TEXT("正在连接服务器……");ExpectedMap.Reset();ShowOverlay(false);
    PC->ClientTravel(Address+TEXT("?DevUser=")+Identity,TRAVEL_Absolute);
}
void UReelServerConnection::Accepted()
{
    UE_LOG(LogTemp,Display,TEXT("ServerConnection: development admission accepted by server"));
    bConnecting=true;Deadline=FPlatformTime::Seconds()+60.;Status=TEXT("服务器已接受开发身份，正在准备场景……");ShowOverlay(false);
}
void UReelServerConnection::PrepareMap(const FString& Map)
{
    if (Map!=TEXT("/Game/REEL/Maps/MainWorld") && Map!=TEXT("/Game/REEL/Maps/PartyCombatYard")) return;
    bConnecting=true;Deadline=FPlatformTime::Seconds()+90.;ExpectedMap=Map;
    Status=Map.EndsWith(TEXT("MainWorld")) ? TEXT("正在加载主场景……") : TEXT("正在加载战斗场景……");ShowOverlay(false);
    UE_LOG(LogTemp,Display,TEXT("ServerConnection: async preparing %s"),*Map);
    if (Preload) Preload->CancelHandle();
    Preload=UAssetManager::GetStreamableManager().RequestAsyncLoad(FSoftObjectPath(Map+TEXT(".")+FPackageName::GetShortName(Map)),
        FStreamableDelegate::CreateWeakLambda(this,[this,Map]
        {
            if (auto* PC=Cast<AReelPartyPlayerController>(GetGameInstance()->GetFirstLocalPlayerController())) PC->ServerMapPrepared(Map);
        }));
}
void UReelServerConnection::Failed(const FString& Reason)
{
    bConnecting=false;ExpectedMap.Reset();Status=TEXT("连接未完成：")+Reason;
    HideOverlay();
    if (Preload) Preload->CancelHandle();Preload.Reset();
    if (GetWorld()) UGameplayStatics::OpenLevel(GetWorld(),TEXT("/Game/REEL/Maps/Bootstrap"));
    ShowOverlay(true);
}
void UReelServerConnection::Disconnect() {Failed(TEXT("已断开，可重新连接"));}
void UReelServerConnection::Tick(float DeltaTime)
{
    auto* World=GetWorld();if (!World) return;
    if (World->GetMapName().Contains(TEXT("Bootstrap")) && !bConnecting) ShowOverlay(true);
    auto* PC=GetGameInstance()->GetFirstLocalPlayerController();
    if (bConnecting && World->GetNetMode()==NM_Client && PC && PC->GetPawn() &&
        (ExpectedMap.IsEmpty() || World->GetMapName().Contains(FPackageName::GetShortName(ExpectedMap))))
    {
        bConnecting=false;Status=TEXT("已连接服务器");HideOverlay();PC->SetInputMode(FInputModeGameOnly());PC->bShowMouseCursor=false;Preload.Reset();
        UE_LOG(LogTemp,Display,TEXT("ServerConnection: playable client world %s, authority=%d"),*World->GetMapName(),PC->GetPawn()->HasAuthority());
    }
    else if (bConnecting && FPlatformTime::Seconds()>Deadline) Failed(TEXT("服务器或场景加载超时"));
}
