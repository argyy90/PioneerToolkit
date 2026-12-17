// Gate for the developer / test tools (see PTDev.h).
#include "Dev/PTDev.h"
#include "PTLog.h"

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include "Windows/WindowsHWrapper.h"
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace
{
	// Steam friend codes (the 32-bit account id, Steam > Friends > Add a friend) of the developers
	constexpr uint32 DeveloperAccounts[] = { 1842488587u }; // argyy90

	/** account id of the Steam user that is signed in right now, 0 when Steam does not run (or not Windows) */
	uint32 ReadSteamAccount()
	{
#if PLATFORM_WINDOWS
		DWORD Value = 0, Size = sizeof(Value);
		if (::RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam\\ActiveProcess", L"ActiveUser", RRF_RT_REG_DWORD, nullptr, &Value, &Size) == ERROR_SUCCESS)
			return static_cast<uint32>(Value);
#endif
		return 0;
	}
}

bool PTDev::IsDeveloper()
{
	static int32 Cached = -1; // -1: Steam has not answered yet
	if (Cached < 0)
	{
		const uint32 Account = ReadSteamAccount();
		if (Account == 0) return false;
		Cached = 0;
		for (const uint32 Dev : DeveloperAccounts) if (Dev != 0 && Dev == Account) Cached = 1;
		UE_LOG(LogPioneerToolkit, Log, TEXT("Developer tools: %s"), Cached ? TEXT("on") : TEXT("off"));
	}
	return Cached == 1;
}
