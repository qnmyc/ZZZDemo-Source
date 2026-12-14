#pragma once
#include "GameFramework/SaveGame.h"
#include "ReelDemoAccounts.generated.h"

USTRUCT()
struct FReelDemoAccount
{
    GENERATED_BODY()
    UPROPERTY(SaveGame) FString Username;
    UPROPERTY(SaveGame) TArray<uint8> Salt;
    UPROPERTY(SaveGame) TArray<uint8> Verifier;
};

/** Local prototype accounts. This does not replace server admission or CommonUser. */
UCLASS()
class REEL_API UReelDemoAccounts : public USaveGame
{
    GENERATED_BODY()
public:
    UPROPERTY(SaveGame) TMap<FString,FReelDemoAccount> Accounts;
    static bool ValidateInput(const FString& Username,const FString& Password,FString& Error);
    bool Register(const FString& Username,const FString& Password,FString& Error);
    bool Verify(const FString& Username,const FString& Password,FString& Error) const;
    static bool RegisterLocal(const FString& Username,const FString& Password,FString& Error);
    static bool LoginLocal(const FString& Username,const FString& Password,FString& Error);
};
