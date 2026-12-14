#pragma once
#include "Player/ReelPlayerState.h"
#include "ReelPartyPlayerState.generated.h"

class UReelPartyComponent;

UCLASS()
class REEL_API AReelPartyPlayerState : public AReelPlayerState
{
    GENERATED_BODY()
public:
    AReelPartyPlayerState(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
    virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
    virtual UReelAbilitySystemComponent* GetReelASC() const override;
    virtual const UReelAttributeSet* GetAttributes() const override;
    virtual void InitializeForPawn(APawn* Pawn, const UReelPawnData* Data) override;
    virtual void RestoreHealthForRespawn() override;
    UFUNCTION(BlueprintPure) UReelPartyComponent* GetParty() const { return Party; }
protected:
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UReelPartyComponent> Party;
};
