#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Online/ReelDemoAccounts.h"
#include "Online/ReelServerConnection.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SBoxPanel.h"
#include "Framework/Application/SlateApplication.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelDemoLoginTest,"REEL.Data.DevelopmentLogin",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FReelDemoLoginTest::RunTest(const FString&)
{
    // No world, network connection or on-disk account store is created here.
    TStrongObjectPtr<UReelDemoAccounts> Store(NewObject<UReelDemoAccounts>());
    FString Error;
    TestFalse(TEXT("Empty username rejected"),Store->Register(TEXT(" "),TEXT("pass"),Error));
    TestFalse(TEXT("Blank password rejected"),Store->Register(TEXT("user"),TEXT(" "),Error));
    TestTrue(TEXT("Register account"),Store->Register(TEXT(" User "),TEXT("demo-password"),Error));
    TestTrue(TEXT("Trimmed case-insensitive username"),Store->Verify(TEXT("USER"),TEXT("demo-password"),Error));
    TestFalse(TEXT("Duplicate rejected"),Store->Register(TEXT("user"),TEXT("other"),Error));
    TestFalse(TEXT("Wrong password rejected"),Store->Verify(TEXT("user"),TEXT("wrong"),Error));
    TestFalse(TEXT("Unknown account rejected"),Store->Verify(TEXT("missing"),TEXT("demo-password"),Error));
    TestTrue(TEXT("Second account"),Store->Register(TEXT("other"),TEXT("demo-password"),Error));
    TestTrue(TEXT("Independent random salts"),Store->Accounts[TEXT("user")].Salt!=Store->Accounts[TEXT("other")].Salt);
    TestTrue(TEXT("Independent verifiers"),Store->Accounts[TEXT("user")].Verifier!=Store->Accounts[TEXT("other")].Verifier);
    TArray<uint8> Bytes;
    TestTrue(TEXT("Serialize verifiers"),UGameplayStatics::SaveGameToMemory(Store.Get(),Bytes));
    TStrongObjectPtr<UReelDemoAccounts> Loaded(Cast<UReelDemoAccounts>(UGameplayStatics::LoadGameFromMemory(Bytes)));
    if (TestNotNull(TEXT("Restore account store"),Loaded.Get()))
        TestTrue(TEXT("Password works after reload"),Loaded->Verify(TEXT("user"),TEXT("demo-password"),Error));
    const FTCHARToUTF8 Plain(TEXT("demo-password"));
    bool bPlaintext=false;
    for (int32 Index=0;Index+Plain.Length()<=Bytes.Num();++Index)
        bPlaintext|=FMemory::Memcmp(Bytes.GetData()+Index,Plain.Get(),Plain.Length())==0;
    TestFalse(TEXT("Password not serialized"),bPlaintext);

    if (!FSlateApplication::IsInitialized())
    {
        AddInfo(TEXT("Account checks complete; Slate widget checks require an initialized editor application."));
        return true;
    }

    TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>());
    TStrongObjectPtr<UReelServerConnection> Connection(NewObject<UReelServerConnection>(GI.Get()));
    auto Form=Connection->BuildLoginForm();
    TestEqual(TEXT("Exactly two input rows and one button row"),Form->GetChildren()->Num(),3);
    TestEqual(TEXT("Username placeholder"),Connection->UsernameInput->GetHintText().ToString(),FString(TEXT("用户名")));
    TestEqual(TEXT("Password placeholder"),Connection->PasswordInput->GetHintText().ToString(),FString(TEXT("密码")));
    TestTrue(TEXT("Masked password"),Connection->PasswordInput->IsPassword());
    TestTrue(TEXT("Username starts empty"),Connection->UsernameInput->GetText().IsEmpty());
    TestTrue(TEXT("Password starts empty"),Connection->PasswordInput->GetText().IsEmpty());
    auto Buttons=Form->GetChildren()->GetChildAt(2);
    TestEqual(TEXT("Exactly two buttons"),Buttons->GetChildren()->Num(),2);
    for (int32 Index=0;Index<2;++Index)
    {
        auto Button=Buttons->GetChildren()->GetChildAt(Index);
        TestEqual(TEXT("Button widget"),Button->GetType(),FName(TEXT("SButton")));
        auto Label=StaticCastSharedRef<STextBlock>(Button->GetChildren()->GetChildAt(0));
        TestEqual(TEXT("Button label"),Label->GetText().ToString(),FString(Index==0 ? TEXT("注册") : TEXT("登录")));
    }
    Connection->PasswordInput->SetText(FText::FromString(TEXT("temporary")));
    Connection->HideOverlay();
    auto FreshForm=Connection->BuildLoginForm();
    TestTrue(TEXT("Password cleared for next login"),Connection->PasswordInput->GetText().IsEmpty());
    TestTrue(TEXT("Username cleared for next login"),Connection->UsernameInput->GetText().IsEmpty());
    TestEqual(TEXT("Stable development identity"),Connection->GetDevelopmentIdentity(),Connection->GetDevelopmentIdentity());
    return true;
}
#endif
