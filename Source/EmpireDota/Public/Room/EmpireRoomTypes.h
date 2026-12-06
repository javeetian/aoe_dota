#pragma once

#include "CoreMinimal.h"
#include "EmpireRoomTypes.generated.h"

// Private admission replies and static pre-login errors carry reasons, never credentials.
UENUM()
enum class EEmpireRoomNotice : uint8
{
    Full, Locked, ReconnectRejected, HostClosed, Unavailable
};

namespace EmpireRoom
{
inline constexpr TCHAR Map[] = TEXT("/Engine/Maps/Entry");
inline constexpr TCHAR FrontOption[] = TEXT("EmpireFront");

inline const TCHAR* Describe(EEmpireRoomNotice Notice)
{
    switch (Notice)
    {
    case EEmpireRoomNotice::Full: return TEXT("The room is full (reserved seats count).");
    case EEmpireRoomNotice::Locked: return TEXT("The match is locked to its current seats.");
    case EEmpireRoomNotice::ReconnectRejected: return TEXT("That saved seat is unavailable or still connected.");
    case EEmpireRoomNotice::HostClosed: return TEXT("The host closed the room.");
    default: return TEXT("Room admission is unavailable. Try again shortly.");
    }
}
}
