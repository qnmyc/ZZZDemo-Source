#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Animation/AnimSequence.h"
#include "Animation/ReelFootstepNotify.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelMovementNotifyTimingTest, "REEL.Audio.MovementNotifyTiming",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelMovementNotifyTimingTest::RunTest(const FString& Parameters)
{
    const TCHAR* Paths[] = {
        TEXT("/Game/REEL/PartyCombat/Ruby/Animations/Ruby_Walk.Ruby_Walk"),
        TEXT("/Game/REEL/PartyCombat/Ruby/Animations/Ruby_Run.Ruby_Run"),
        TEXT("/Game/REEL/PartyCombat/Blake/RuntimeAssets/Blake_Anim_Walk.Blake_Anim_Walk"),
        TEXT("/Game/REEL/PartyCombat/Blake/RuntimeAssets/Blake_Anim_Run.Blake_Anim_Run"),
        TEXT("/Game/REEL/PartyCombat/Yang/RuntimeAssets/Yang_Anim_Walk.Yang_Anim_Walk"),
        TEXT("/Game/REEL/PartyCombat/Yang/RuntimeAssets/Yang_Anim_Run.Yang_Anim_Run"),
        TEXT("/Game/REEL/PartyCombat/ZZZLocomotion/Anbi/Ruby/AS_Ruby_Sprint.AS_Ruby_Sprint"),
        TEXT("/Game/REEL/PartyCombat/ZZZLocomotion/Anbi/Blake/AS_Blake_Sprint.AS_Blake_Sprint"),
        TEXT("/Game/REEL/PartyCombat/ZZZLocomotion/Anbi/Yang/AS_Yang_Sprint.AS_Yang_Sprint"),
    };
    for (const TCHAR* Path : Paths)
    {
        const auto* Sequence = LoadObject<UAnimSequence>(nullptr, Path);
        if (!TestNotNull(Path, Sequence)) continue;
        int32 Count = 0;
        for (const auto& Event : Sequence->Notifies)
            if (Event.Notify && Event.Notify->IsA<UReelFootstepNotify>())
            {
                ++Count;
                // Validate effective runtime time, not only the editor's nominal timeline position.
                TestTrue(FString::Printf(TEXT("%s trigger lies inside clip"), Path),
                    Event.GetTriggerTime() >= 0.f && Event.GetTriggerTime() < Sequence->GetPlayLength());
                TestTrue(FString::Printf(TEXT("%s offset is a boundary epsilon, not an enum ordinal"), Path),
                    FMath::Abs(Event.GetTriggerTime() - Event.GetTime()) < .001f);
            }
        TestEqual(FString::Printf(TEXT("%s source notify count"), Path), Count,
            FString(Path).Contains(TEXT("Sprint")) ? 4 : 2);
    }
    return true;
}
#endif
