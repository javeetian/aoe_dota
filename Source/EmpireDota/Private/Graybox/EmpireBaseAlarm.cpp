#include "Graybox/EmpireBaseAlarm.h"

#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Sound/SoundWaveProcedural.h"

namespace
{
constexpr TCHAR BaseAlarmSection[] = TEXT("EmpireDota.Audio");
constexpr TCHAR BaseAlarmEnabledKey[] = TEXT("BaseAlertEnabled");
}

bool EmpireBaseAlarm::IsEnabled()
{
    bool bEnabled = true;
    if (GConfig)
    {
        GConfig->GetBool(BaseAlarmSection, BaseAlarmEnabledKey, bEnabled, GGameUserSettingsIni);
    }
    return bEnabled;
}

void EmpireBaseAlarm::Toggle()
{
    if (GConfig)
    {
        GConfig->SetBool(BaseAlarmSection, BaseAlarmEnabledKey, !IsEnabled(), GGameUserSettingsIni);
        GConfig->Flush(false, GGameUserSettingsIni);
    }
}

void EmpireBaseAlarm::Play(const UObject* WorldContext)
{
    if (!FApp::CanEverRenderAudio())
    {
        return;
    }
    constexpr int32 Rate = 24000;
    constexpr float Duration = 0.41f;
    TArray<int16> PCM;
    PCM.SetNumUninitialized(FMath::RoundToInt(Rate * Duration));
    for (int32 Index = 0; Index < PCM.Num(); ++Index)
    {
        const float Time = static_cast<float>(Index) / Rate;
        const bool bFirst = Time < 0.20f;
        const float Beat = bFirst ? Time : Time - 0.20f;
        const float Envelope = FMath::Clamp(FMath::Min(Beat / 0.016f, (0.155f - Beat) / 0.042f), 0.0f, 1.0f);
        const float Frequency = bFirst ? 830.0f : 520.0f;
        PCM[Index] = static_cast<int16>(12000.0f * Envelope * FMath::Sin(2.0f * PI * Frequency * Beat));
    }

    auto* Wave = NewObject<USoundWaveProcedural>();
    Wave->SetSampleRate(Rate);
    Wave->NumChannels = 1;
    Wave->Duration = Duration;
    Wave->bLooping = false;
    Wave->QueueAudio(reinterpret_cast<const uint8*>(PCM.GetData()), PCM.Num() * static_cast<int32>(sizeof(int16)));
    if (auto* Audio = UGameplayStatics::SpawnSound2D(WorldContext, Wave, 0.45f))
    {
        // A procedural wave underflow may keep returning silence; release the voice after the cue.
        Audio->StopDelayed(Duration + 0.12f);
    }
}
