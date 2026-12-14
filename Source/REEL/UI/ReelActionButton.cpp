#include "UI/ReelActionButton.h"
#include "Player/ReelGASPlayerController.h"
#include "Online/ReelSessionSubsystem.h"
#include "Engine/GameInstance.h"
UReelActionButton::UReelActionButton() { OnClicked.AddDynamic(this,&ThisClass::HandleClick); }
void UReelActionButton::Configure(AReelGASPlayerController* Player,EReelUIAction InAction,FGameplayTag InTag,int32 InSlot)
{
    Controller = Player;
    Action = InAction;
    Tag = InTag;
    Slot = InSlot;
}
void UReelActionButton::HandleClick()
{
    auto* Player = Controller.Get();
    if (!Player) return;
    switch (Action)
    {
    case EReelUIAction::Health: Player->SpendAttribute(EReelAttributeUpgrade::Health); break;
    case EReelUIAction::Attack: Player->SpendAttribute(EReelAttributeUpgrade::Attack); break;
    case EReelUIAction::Defense: Player->SpendAttribute(EReelAttributeUpgrade::Defense); break;
    case EReelUIAction::Skill: Player->SpendSkill(Tag); break;
    case EReelUIAction::Save: Player->ManageSaveSlot(Slot,false); break;
    case EReelUIAction::Load: Player->ManageSaveSlot(Slot,true); break;
    case EReelUIAction::Travel: Player->TravelToNextMap(); break;
    case EReelUIAction::Host: Player->GetGameInstance()->GetSubsystem<UReelSessionSubsystem>()->Host(Player); break;
    case EReelUIAction::Find: Player->GetGameInstance()->GetSubsystem<UReelSessionSubsystem>()->Find(Player); break;
    case EReelUIAction::Join: Player->GetGameInstance()->GetSubsystem<UReelSessionSubsystem>()->Join(Player, Slot); break;
    case EReelUIAction::Leave: Player->GetGameInstance()->GetSubsystem<UReelSessionSubsystem>()->Leave(Player); break;
    case EReelUIAction::Reconnect: Player->GetGameInstance()->GetSubsystem<UReelSessionSubsystem>()->Reconnect(Player); break;
    case EReelUIAction::Setting: Player->ChangeLocalSetting(Slot); break;
    }
}
