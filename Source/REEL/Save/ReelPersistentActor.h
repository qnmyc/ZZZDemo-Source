#pragma once
#include "UObject/Interface.h"
#include "ReelPersistentActor.generated.h"

UINTERFACE(MinimalAPI)
class UReelPersistentActor : public UInterface { GENERATED_BODY() };

class REEL_API IReelPersistentActor
{
    GENERATED_BODY()
public:
    virtual FName GetPersistentId() const = 0;
    virtual bool GetSavedFlag() const = 0;
    virtual void RestoreSavedFlag(bool bFlag) = 0;
};
