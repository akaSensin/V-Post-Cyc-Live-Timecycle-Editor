#include "updater.h"

#include <Windows.h>
#include <shellapi.h>

namespace updater
{
	void openGithubPage()
	{
		ShellExecuteA(nullptr, "open", kGithubProfile, nullptr, nullptr, SW_SHOWNORMAL);
	}

	void openNexusPage()
	{
		ShellExecuteA(nullptr, "open", kNexusModPage, nullptr, nullptr, SW_SHOWNORMAL);
	}
}
