#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelPartyCombatData.h"
#include "Kismet/GameplayStatics.h"
#include "Animation/ReelSourcePresentation.h"

void AReelPartyCharacter::PlayDeflectSuccess_Implementation(FVector_NetQuantize ImpactLocation)
{
    const auto* Member = GetMember();
    const auto* Data = Member ? Member->Definition.Get() : nullptr;
    if (GetNetMode() == NM_DedicatedServer || !Data) return;
    if (Data->DeflectSuccessSound)
        UGameplayStatics::PlaySoundAtLocation(this, Data->DeflectSuccessSound, ImpactLocation);
    if (Data->DeflectSuccessEffect)
    {
        FReelSourceCue Cue;
        Cue.Effect = Data->DeflectSuccessEffect;
        Cue.bAttached = false;
        AReelSourceEffect::PlayCue(GetMesh(), FTransform(GetActorRotation(), ImpactLocation), Cue);
    }
}
