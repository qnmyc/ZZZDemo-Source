#pragma once
#include "GameplayEffect.h"
#include "ReelInitialAttributes.generated.h"

// 原生默认初始化 GE；可以在 PawnData 中替换为蓝图 GE。
UCLASS()
class REEL_API UReelInitialAttributes : public UGameplayEffect
{
    GENERATED_BODY()
public:
    UReelInitialAttributes();
};
