#include "Online/ReelDemoAccounts.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/StrongObjectPtr.h"
#include "HAL/CriticalSection.h"
#include "Misc/ScopeLock.h"
THIRD_PARTY_INCLUDES_START
// OpenSSL's UI typedef conflicts with UE's UI namespace (same adaptation as engine Crypto.cpp).
#define UI UI_ST
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/crypto.h>
#undef UI
THIRD_PARTY_INCLUDES_END

namespace
{
constexpr const TCHAR* AccountSlot=TEXT("ZZZDemo_LocalAccounts");
FCriticalSection AccountFileMutex;
bool Derive(const FString& Password,const TArray<uint8>& Salt,TArray<uint8>& Result)
{
    if (Salt.Num()!=16) return false;
    const FTCHARToUTF8 Bytes(*Password);
    Result.SetNumUninitialized(32);
    return PKCS5_PBKDF2_HMAC(Bytes.Get(),Bytes.Length(),Salt.GetData(),Salt.Num(),600000,EVP_sha256(),Result.Num(),Result.GetData())==1;
}
TStrongObjectPtr<UReelDemoAccounts> LoadAccounts(FString& Error)
{
    UReelDemoAccounts* Store=nullptr;
    if (UGameplayStatics::DoesSaveGameExist(AccountSlot,0))
    {
        Store=Cast<UReelDemoAccounts>(UGameplayStatics::LoadGameFromSlot(AccountSlot,0));
        if (!Store) Error=TEXT("读取失败");
    }
    else Store=NewObject<UReelDemoAccounts>();
    return TStrongObjectPtr<UReelDemoAccounts>(Store);
}
}
bool UReelDemoAccounts::ValidateInput(const FString& Username,const FString& Password,FString& Error)
{
    Error.Reset();
    const FString Name=Username.TrimStartAndEnd();
    if (Name.IsEmpty() || Name.Len()>32) {Error=TEXT("请输入用户名");return false;}
    for (TCHAR C:Name) if (FChar::IsControl(C)) {Error=TEXT("用户名无效");return false;}
    if (Password.TrimStartAndEnd().IsEmpty() || Password.Len()>128) {Error=TEXT("请输入密码");return false;}
    return true;
}
bool UReelDemoAccounts::Register(const FString& Username,const FString& Password,FString& Error)
{
    if (!ValidateInput(Username,Password,Error)) return false;
    const FString Name=Username.TrimStartAndEnd();
    const FString Key=Name.ToLower();
    if (Accounts.Contains(Key)) {Error=TEXT("用户名已存在");return false;}
    FReelDemoAccount Record;Record.Username=Name;Record.Salt.SetNumUninitialized(16);
    if (RAND_bytes(Record.Salt.GetData(),Record.Salt.Num())!=1 || !Derive(Password,Record.Salt,Record.Verifier))
    {Error=TEXT("注册失败");return false;}
    Accounts.Add(Key,MoveTemp(Record));
    return true;
}
bool UReelDemoAccounts::Verify(const FString& Username,const FString& Password,FString& Error) const
{
    if (!ValidateInput(Username,Password,Error)) return false;
    const auto* Record=Accounts.Find(Username.TrimStartAndEnd().ToLower());
    TArray<uint8> Attempt;
    if (!Record || Record->Verifier.Num()!=32 || !Derive(Password,Record->Salt,Attempt) ||
        CRYPTO_memcmp(Record->Verifier.GetData(),Attempt.GetData(),32)!=0)
    {Error=TEXT("用户名或密码错误");return false;}
    return true;
}
bool UReelDemoAccounts::RegisterLocal(const FString& Username,const FString& Password,FString& Error)
{
    FScopeLock Lock(&AccountFileMutex);
    FSystemWideCriticalSection ProcessLock(TEXT("ZZZDemo_LocalAccounts"),FTimespan::FromSeconds(5));
    if (!ProcessLock.IsValid()) {Error=TEXT("请重试");return false;}
    auto Store=LoadAccounts(Error);
    if (!Store || !Store->Register(Username,Password,Error)) return false;
    if (!UGameplayStatics::SaveGameToSlot(Store.Get(),AccountSlot,0)) {Error=TEXT("保存失败");return false;}
    return true;
}
bool UReelDemoAccounts::LoginLocal(const FString& Username,const FString& Password,FString& Error)
{
    FScopeLock Lock(&AccountFileMutex);
    FSystemWideCriticalSection ProcessLock(TEXT("ZZZDemo_LocalAccounts"),FTimespan::FromSeconds(5));
    if (!ProcessLock.IsValid()) {Error=TEXT("请重试");return false;}
    auto Store=LoadAccounts(Error);
    return Store && Store->Verify(Username,Password,Error);
}
