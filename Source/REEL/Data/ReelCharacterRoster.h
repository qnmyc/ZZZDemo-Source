#pragma once
#include "Engine/DataAsset.h"
#include "ReelCharacterRoster.generated.h"
class AReelGASCharacter;

USTRUCT(BlueprintType)
struct FReelCharacterOption
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName CharacterId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FText DisplayName;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TSubclassOf<AReelGASCharacter> PawnClass;
};

// 名单决定角色身份与 Pawn 类；四个 Pawn 共用同一个 PawnData 配置动作和能力。
UCLASS(BlueprintType)
class REEL_API UReelCharacterRoster : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Characters")
    TArray<FReelCharacterOption> Characters;
};
