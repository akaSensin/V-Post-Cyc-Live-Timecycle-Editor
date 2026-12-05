#include "core/tc_engine.h"
#include "game/game.h"
#include "ui/menu.h"
#include "utils/config.h"
#include "utils/log.h"
#include "utils/memory.h"

#include <main.h>
#include <Windows.h>
#include <filesystem>

namespace
{
	HMODULE g_selfModule = nullptr;

	void ScriptMain()
	{
		Config::get().load(g_selfModule);
		logger::init((std::filesystem::path(Config::get().moduleDir) / "TimecycleEditor.log").string());
		logger::write("info", "TimecycleEditor initialized (toggleKey=%s, vk=0x%X)",
			Config::get().toggleKeyLabel.c_str(), Config::get().toggleKey);

		memory::init();
		if (!game::isSupportedGame())
		{
			logger::write("info", "Unsupported exe '%s' - hooks dormant", game::exeName());
		}
		else
		{
			game::resolve();
			tc_engine::installHooks();
		}

		tc_engine::loadDocuments();
		if (Config::get().redirectFromFolder && tc_engine::isHookReady() && !tc_engine::cycleDocs().empty())
		{
			tc_engine::requestFullCycleReload();
		}

		while (true)
		{
			ui_menu::tick();
			WAIT(0);
		}
	}
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID reserved)
{
	if (reason == DLL_PROCESS_ATTACH)
	{
		DisableThreadLibraryCalls(hModule);
		g_selfModule = hModule;
		scriptRegister(hModule, ScriptMain);
		keyboardHandlerRegister(ui_menu::onKeyMessage);
	}
	else if (reason == DLL_PROCESS_DETACH)
	{
		keyboardHandlerUnregister(ui_menu::onKeyMessage);
		scriptUnregister(hModule);
		if (reserved == nullptr)
		{
			MH_DisableHook(MH_ALL_HOOKS);
			MH_Uninitialize();
		}
	}
	return TRUE;
}
