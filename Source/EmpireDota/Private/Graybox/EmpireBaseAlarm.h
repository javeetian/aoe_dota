#pragma once

class UObject;

namespace EmpireBaseAlarm
{
bool IsEnabled();
void Toggle();
void Play(const UObject* WorldContext);
}
