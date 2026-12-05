#include "menu.h"
#include "../core/categories.h"
#include "../core/tc_engine.h"
#include "../core/var_docs.h"
#include "../utils/config.h"
#include "../utils/log.h"
#include "../utils/updater.h"

#include <natives.h>
#include <types.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace
{
	enum class Page
	{
		Main = 0,
		CycleFileList,
		CycleRegionList,
		CycleCategoryList,
		CycleVarList,
		ModFileList,
		ModGroupList,
		ModVarList,
		WorldControls,
		EditorSettings,
		ThemeSettings,
		SaveExport,
		ModifiedList
	};

	enum class KbMode
	{
		None = 0,
		CycleFloat,
		ModFloat,
		SearchCycleVars,
		SearchModGroups,
		SearchFromMain
	};

	struct ThemePreset
	{
		const char* name;
		int r, g, b;
	};

	constexpr ThemePreset kThemePresets[] = {
		{ "Ice Blue", 56,  189, 248 },
		{ "Emerald",  52,  211, 153 },
		{ "Amber",    251, 191, 36  },
		{ "Crimson",  248, 113, 113 },
		{ "Cyan",     34,  211, 238 },
		{ "Orange",   251, 146, 60  },
		{ "Silver",   203, 213, 225 }
	};
	constexpr int kNumThemePresets = (int)(sizeof(kThemePresets) / sizeof(kThemePresets[0]));

	struct MenuState
	{
		bool open = false;
		std::vector<Page> stack;
		std::vector<int>  cursorStack;
		int  cursor = 0;

		// Selection context
		int  cycleDocIdx   = 0;
		int  cycleGroupIdx = 0;      // 0 = GLOBAL, 1 = URBAN
		VarCategory category = VarCategory::All;
		int  keyframeIdx   = 6;      // 0..12
		bool editAllHours  = false;
		bool syncTimeToSlot = true;  // Auto-sync & lock game clock when scrubbing keyframes

		int  modDocIdx     = 0;
		int  modGroupIdx   = 0;
		bool previewMod    = false;
		float previewStrength = 1.0f;

		// Editing state
		float stepSize     = 0.05f;
		bool  clockFrozen  = false;
		int   frozenHour   = 12;
		int   frozenMinute = 0;
		bool  weatherLocked = false;
		std::string lockedWeather;

		// UI Theme state
		int themePresetIdx = 0;

		// Search filters
		std::string cycleSearch;
		std::string modSearch;

		// On-screen keyboard prompt
		KbMode kbMode       = KbMode::None;
		size_t kbRowIdx     = 0;
		int    kbModValSlot = 0; // 0 = v1, 1 = v2

		// Status toast
		std::string statusText;
		ULONGLONG   statusUntil = 0;

		// Debounced cycle reload
		bool      cycleReloadPending = false;
		ULONGLONG cycleReloadAt      = 0;
	} g_st;

	// Key repeat tracking
	struct KeyState
	{
		bool      down       = false;
		ULONGLONG pressedAt  = 0;
		ULONGLONG lastRepeat = 0;
		bool      justPressed = false;
	};
	KeyState g_keys[256]{};

	void setStatus(const std::string& msg, DWORD ms = 2500)
	{
		g_st.statusText  = msg;
		g_st.statusUntil = GetTickCount64() + ms;
	}

	std::string currentWeatherLabel()
	{
		Hash h = GAMEPLAY::_GET_CURRENT_WEATHER_TYPE();
		const char* wn = tc_engine::weatherNameForHash(h);
		if (wn) return wn;
		char buf[24];
		std::snprintf(buf, sizeof(buf), "0x%08X", (unsigned int)h);
		return buf;
	}

	void applyLockedTime(int hour, int minute = 0)
	{
		g_st.frozenHour   = ((hour % 24) + 24) % 24;
		g_st.frozenMinute = std::clamp(minute, 0, 59);
		TIME::SET_CLOCK_TIME(g_st.frozenHour, g_st.frozenMinute, 0);
		if (g_st.clockFrozen)
			TIME::PAUSE_CLOCK(TRUE);
	}

	void syncThemePresetIdx()
	{
		const auto& cfg = Config::get();
		for (int i = 0; i < kNumThemePresets; ++i)
		{
			if (kThemePresets[i].r == cfg.accentR &&
				kThemePresets[i].g == cfg.accentG &&
				kThemePresets[i].b == cfg.accentB)
			{
				g_st.themePresetIdx = i;
				return;
			}
		}
		g_st.themePresetIdx = kNumThemePresets; // Custom
	}

	Page currentPage()
	{
		return g_st.stack.empty() ? Page::Main : g_st.stack.back();
	}

	void pushPage(Page p)
	{
		g_st.stack.push_back(p);
		g_st.cursorStack.push_back(g_st.cursor);
		g_st.cursor = 0;
	}

	void popPage()
	{
		if (g_st.stack.empty())
		{
			g_st.open = false;
			return;
		}
		g_st.stack.pop_back();
		g_st.cursor = g_st.cursorStack.empty() ? 0 : g_st.cursorStack.back();
		if (!g_st.cursorStack.empty()) g_st.cursorStack.pop_back();
	}

	bool consumeKey(int vk, bool allowRepeat = false)
	{
		if (vk < 0 || vk >= 256) return false;
		auto& k = g_keys[vk];
		if (k.justPressed)
		{
			k.justPressed = false;
			return true;
		}
		if (allowRepeat && k.down)
		{
			ULONGLONG now = GetTickCount64();
			if (now - k.pressedAt > 340 && now - k.lastRepeat > 55)
			{
				k.lastRepeat = now;
				return true;
			}
		}
		return false;
	}

	void clearJustPressed(int exceptVk = -1)
	{
		for (int i = 0; i < 256; ++i)
		{
			if (i != exceptVk)
				g_keys[i].justPressed = false;
		}
	}

	float effectiveStep()
	{
		const auto& cfg = Config::get();
		const float base = cfg.stepDefault > 0.0f ? cfg.stepDefault : 0.05f;
		const float scale = g_st.stepSize / base;
		bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
		bool ctrl  = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
		if (shift) return cfg.stepCoarse * scale;
		if (ctrl)  return cfg.stepFine * scale;
		return g_st.stepSize;
	}

	// --- Drawing helpers (normalized 0..1 screen coords) ---------------------
	void drawRectTL(float x, float y, float w, float h, int r, int g, int b, int a)
	{
		GRAPHICS::DRAW_RECT(x + w * 0.5f, y + h * 0.5f, w, h, r, g, b, a);
	}

	void drawText(const std::string& text, float x, float y, float scale, int r, int g, int b, int a, int font = 0, bool rightAlign = false, float wrapRight = 0.0f)
	{
		UI::SET_TEXT_FONT(font);
		UI::SET_TEXT_SCALE(0.0f, scale);
		UI::SET_TEXT_COLOUR(r, g, b, a);
		UI::SET_TEXT_DROPSHADOW(0, 0, 0, 0, 0);
		UI::SET_TEXT_EDGE(0, 0, 0, 0, 0);
		if (rightAlign)
		{
			UI::SET_TEXT_RIGHT_JUSTIFY(TRUE);
			UI::SET_TEXT_WRAP(0.0f, wrapRight);
		}
		else
		{
			UI::SET_TEXT_CENTRE(FALSE);
		}
		UI::_SET_TEXT_ENTRY((char*)"STRING");
		UI::_ADD_TEXT_COMPONENT_STRING((char*)text.c_str());
		UI::_DRAW_TEXT(x, y);
	}

	struct RowItem
	{
		std::string left;
		std::string right;
		std::string desc;
		std::string hint;
		bool        accent = false;
		bool        hasColor = false;
		int         cr = 0, cg = 0, cb = 0;
		bool        hasCombinedColor = false;
		int         ccr = 0, ccg = 0, ccb = 0;
		size_t      docIdx  = 0;
		size_t      dataIdx = 0;
		int         extra   = 0;
	};

	bool containsICase(const std::string& haystack, const std::string& needle)
	{
		if (needle.empty()) return true;
		auto it = std::search(
			haystack.begin(), haystack.end(),
			needle.begin(), needle.end(),
			[](char a, char b) { return std::tolower((unsigned char)a) == std::tolower((unsigned char)b); });
		return it != haystack.end();
	}

	bool findCombinedRgb(const XmlDoc& doc, size_t groupIdx, const std::string& varName, int keyframeIdx, int& outR, int& outG, int& outB)
	{
		std::string prefix = tc_cat::colorBasePrefix(varName);
		if (prefix.empty() || groupIdx >= doc.groups.size()) return false;
		float r = 0.0f, g = 0.0f, b = 0.0f;
		bool gotR = false, gotG = false, gotB = false;
		for (size_t idx : doc.groups[groupIdx].rowIndices)
		{
			const auto& row = doc.rows[idx];
			if (tc_cat::colorBasePrefix(row.name) != prefix) continue;
			int ch = tc_cat::colorChannel(row.name);
			float v = (keyframeIdx >= 0 && keyframeIdx < (int)row.values.size()) ? row.values[keyframeIdx] : 0.0f;
			if (ch == 1) { r = v; gotR = true; }
			else if (ch == 2) { g = v; gotG = true; }
			else if (ch == 3) { b = v; gotB = true; }
		}
		if (!gotR || !gotG || !gotB) return false;
		outR = std::clamp((int)(r * 255.0f), 0, 255);
		outG = std::clamp((int)(g * 255.0f), 0, 255);
		outB = std::clamp((int)(b * 255.0f), 0, 255);
		return true;
	}

	std::vector<size_t> filteredCycleRows(VarCategory cat, const std::string& search)
	{
		std::vector<size_t> out;
		auto& docs = tc_engine::cycleDocs();
		if (g_st.cycleDocIdx < 0 || g_st.cycleDocIdx >= (int)docs.size()) return out;
		const auto& doc = docs[g_st.cycleDocIdx];
		if (g_st.cycleGroupIdx < 0 || g_st.cycleGroupIdx >= (int)doc.groups.size()) return out;

		for (size_t rIdx : doc.groups[g_st.cycleGroupIdx].rowIndices)
		{
			const auto& row = doc.rows[rIdx];
			bool catMatch = false;
			if (cat == VarCategory::All) catMatch = true;
			else if (cat == VarCategory::ModifiedOnly) catMatch = row.dirty;
			else catMatch = (tc_cat::classify(row.name) == cat);

			if (catMatch && containsICase(row.name, search))
				out.push_back(rIdx);
		}
		return out;
	}

	void scheduleCycleApply(int docIdx)
	{
		auto& docs = tc_engine::cycleDocs();
		if (docIdx < 0 || docIdx >= (int)docs.size()) return;
		docs[docIdx].writeLiveCache(Config::get().liveDir);
		g_st.cycleReloadPending = true;
		g_st.cycleReloadAt      = GetTickCount64() + 50;
	}

	void startKeyboardFloat(bool isMod, size_t rowIdx, int modValSlot, float currentVal)
	{
		char def[64];
		std::snprintf(def, sizeof(def), "%.4f", currentVal);
		g_st.kbMode       = isMod ? KbMode::ModFloat : KbMode::CycleFloat;
		g_st.kbRowIdx     = rowIdx;
		g_st.kbModValSlot = modValSlot;
		GAMEPLAY::DISPLAY_ONSCREEN_KEYBOARD(TRUE, (char*)"FMMC_KEY_TIP8", (char*)"", def, (char*)"", (char*)"", (char*)"", 24);
	}

	void startKeyboardSearch(KbMode mode, const std::string& currentQuery)
	{
		g_st.kbMode = mode;
		GAMEPLAY::DISPLAY_ONSCREEN_KEYBOARD(TRUE, (char*)"FMMC_KEY_TIP8", (char*)"", (char*)currentQuery.c_str(), (char*)"", (char*)"", (char*)"", 48);
	}

	void pollKeyboardInput()
	{
		if (g_st.kbMode == KbMode::None) return;
		int st = GAMEPLAY::UPDATE_ONSCREEN_KEYBOARD();
		if (st == 0) return; // still editing
		KbMode mode = g_st.kbMode;
		g_st.kbMode = KbMode::None;
		if (st != 1) return; // cancelled

		const char* res = GAMEPLAY::GET_ONSCREEN_KEYBOARD_RESULT();
		std::string text = res ? res : "";

		if (mode == KbMode::SearchCycleVars)
		{
			g_st.cycleSearch = text;
			g_st.cursor = 0;
			setStatus(text.empty() ? "Variable filter cleared" : ("Filter: " + text));
			return;
		}
		if (mode == KbMode::SearchModGroups)
		{
			g_st.modSearch = text;
			g_st.cursor = 0;
			setStatus(text.empty() ? "Modifier filter cleared" : ("Filter: " + text));
			return;
		}
		if (mode == KbMode::SearchFromMain)
		{
			g_st.cycleSearch = text;
			int idx = tc_engine::findCycleIndexByWeatherHash(GAMEPLAY::_GET_CURRENT_WEATHER_TYPE());
			if (idx < 0 && !tc_engine::cycleDocs().empty()) idx = 0;
			if (idx >= 0)
			{
				g_st.cycleDocIdx   = idx;
				g_st.cycleGroupIdx = 0;
				g_st.keyframeIdx   = tc_cat::hourToKeyframe(TIME::GET_CLOCK_HOURS());
				g_st.category      = VarCategory::All;
				pushPage(Page::CycleVarList);
				setStatus(text.empty() ? "Showing all variables" : ("Search: " + text));
			}
			else
			{
				setStatus("No w_*.xml files found in timecycle/");
			}
			return;
		}

		if (text.empty()) return;
		char* end = nullptr;
		float val = std::strtof(text.c_str(), &end);
		if (end == text.c_str()) return;
		while (*end && std::isspace((unsigned char)*end)) ++end;
		if (*end != '\0')
		{
			setStatus("Invalid number: " + text);
			return;
		}

		if (mode == KbMode::CycleFloat)
		{
			auto& docs = tc_engine::cycleDocs();
			if (g_st.cycleDocIdx >= 0 && g_st.cycleDocIdx < (int)docs.size())
			{
				auto& doc = docs[g_st.cycleDocIdx];
				if (g_st.kbRowIdx < doc.rows.size())
				{
					auto& row = doc.rows[g_st.kbRowIdx];
					if (g_st.editAllHours)
					{
						for (float& v : row.values) v = val;
					}
					else if (g_st.keyframeIdx >= 0 && g_st.keyframeIdx < (int)row.values.size())
					{
						row.values[g_st.keyframeIdx] = val;
					}
					doc.markRowDirty(g_st.kbRowIdx);
					scheduleCycleApply(g_st.cycleDocIdx);
				}
			}
		}
		else if (mode == KbMode::ModFloat)
		{
			auto& docs = tc_engine::modDocs();
			if (g_st.modDocIdx >= 0 && g_st.modDocIdx < (int)docs.size())
			{
				auto& doc = docs[g_st.modDocIdx];
				if (g_st.kbRowIdx < doc.rows.size())
				{
					auto& row = doc.rows[g_st.kbRowIdx];
					if (g_st.kbModValSlot >= 0 && g_st.kbModValSlot < (int)row.values.size())
					{
						row.values[g_st.kbModValSlot] = val;
						doc.markRowDirty(g_st.kbRowIdx);
						float v1 = row.values.size() > 0 ? row.values[0] : 0.0f;
						float v2 = row.values.size() > 1 ? row.values[1] : 0.0f;
						tc_engine::applyModifierLive(row.group, row.name, v1, v2);
					}
				}
			}
		}
	}

	void buildRows(std::string& title, std::string& subtitle, std::vector<RowItem>& items)
	{
		items.clear();
		const Page p = currentPage();

		int totalDirtyRows = 0;
		for (const auto& d : tc_engine::cycleDocs())
			for (const auto& r : d.rows) if (r.dirty) ++totalDirtyRows;
		for (const auto& d : tc_engine::modDocs())
			for (const auto& r : d.rows) if (r.dirty) ++totalDirtyRows;

		if (p == Page::Main)
		{
			title = "TIMECYCLE EDITOR";
			Hash curWeather = GAMEPLAY::_GET_CURRENT_WEATHER_TYPE();
			int  curHour    = TIME::GET_CLOCK_HOURS();
			std::string wn  = currentWeatherLabel();
			char subBuf[128];
			std::snprintf(subBuf, sizeof(subBuf), "%s | %s %02d:00%s",
				tc_engine::isMarshalReady() ? "LIVE" : "XML ONLY",
				wn.c_str(), curHour, g_st.clockFrozen ? " [LOCKED]" : "");
			subtitle = subBuf;

			int curCycIdx = tc_engine::findCycleIndexByWeatherHash(curWeather);
			std::string curLabel = "Quick Edit: " + wn;
			if (curCycIdx >= 0)
			{
				char buf[96];
				std::snprintf(buf, sizeof(buf), "Quick Edit: %s (%02d:00)", wn.c_str(), curHour);
				curLabel = buf;
			}

			{
				RowItem it;
				it.left   = curLabel;
				it.right  = "GLOBAL >";
				it.accent = true;
				it.desc   = "Jump straight to the active weather cycle at the current game hour (defaults to GLOBAL region).";
				it.hint   = "Enter to browse categories";
				items.push_back(std::move(it));
			}
			{
				RowItem it;
				it.left   = "Search Variables";
				it.right  = g_st.cycleSearch.empty() ? "FIND >" : (g_st.cycleSearch + " >");
				it.desc   = "Search all 423 variables in the current weather cycle by name (e.g. bloom, fog_start, ssao).";
				it.hint   = "Enter to type query";
				items.push_back(std::move(it));
			}
			{
				RowItem it;
				it.left   = "Weather Cycles (w_*.xml)";
				it.right  = std::to_string(tc_engine::cycleDocs().size()) + " files >";
				it.desc   = "Browse all loaded weather XMLs (CLEAR, RAIN, FOGGY, etc.) and choose GLOBAL or URBAN region.";
				items.push_back(std::move(it));
			}
			{
				RowItem it;
				it.left   = "Timecycle Modifiers (mods)";
				it.right  = std::to_string(tc_engine::modDocs().size()) + " files >";
				it.desc   = "Edit post-process/interior/cutscene modifier presets (timecycle_mods_*.xml) with live preview.";
				items.push_back(std::move(it));
			}
			{
				RowItem it;
				it.left   = "Modified Changes Review";
				it.right  = std::to_string(totalDirtyRows) + " edited >";
				it.accent = (totalDirtyRows > 0);
				it.desc   = "Review every variable you have modified across all weather cycles and modifiers in one list.";
				it.hint   = "Enter to jump/inspect | R to reset";
				items.push_back(std::move(it));
			}
			{
				RowItem it;
				it.left   = "World Time & Weather";
				it.right  = wn + " >";
				it.desc   = "Change or lock the in-game clock hour and force/lock any weather type for testing.";
				items.push_back(std::move(it));
			}
			{
				RowItem it;
				it.left   = "Editor Settings & UI Colors";
				it.right  = ">";
				it.desc   = "Configure adjustment step size, description panel visibility, UI accent color, and opacity.";
				items.push_back(std::move(it));
			}
			{
				RowItem it;
				it.left   = "Save / Export / Reset";
				it.right  = (totalDirtyRows > 0) ? "* >" : ">";
				it.accent = (totalDirtyRows > 0);
				it.desc   = "Export modified XMLs safely to export/, save to timecycle/ with backup, reload, or discard.";
				items.push_back(std::move(it));
			}
		}
		else if (p == Page::CycleFileList)
		{
			title    = "WEATHER CYCLES";
			subtitle = "Current: " + currentWeatherLabel();
			const Hash curWeather = GAMEPLAY::_GET_CURRENT_WEATHER_TYPE();
			const int  curIdx     = tc_engine::findCycleIndexByWeatherHash(curWeather);
			const auto& docs = tc_engine::cycleDocs();
			for (size_t i = 0; i < docs.size(); ++i)
			{
				const bool isCur = ((int)i == curIdx);
				std::string right;
				if (isCur) right += "[CURRENT] ";
				right += docs[i].dirty ? "*MOD >" : ">";

				RowItem it;
				it.left    = docs[i].filename;
				it.right   = right;
				it.accent  = isCur || docs[i].dirty;
				it.dataIdx = i;
				it.desc    = isCur
					? "Active in-game weather cycle. Edits apply live to the world."
					: "Weather cycle XML. Switch to this weather in World Time & Weather to see edits live.";
				items.push_back(std::move(it));
			}
		}
		else if (p == Page::CycleRegionList)
		{
			const auto& docs = tc_engine::cycleDocs();
			if (g_st.cycleDocIdx < 0 || g_st.cycleDocIdx >= (int)docs.size()) return;
			const auto& doc = docs[g_st.cycleDocIdx];
			title    = doc.filename;
			subtitle = "Select Region";
			for (size_t i = 0; i < doc.groups.size(); ++i)
			{
				RowItem it;
				it.left    = doc.groups[i].name;
				it.right   = std::to_string(doc.groups[i].rowIndices.size()) + " vars >";
				it.dataIdx = i;
				it.desc    = (_stricmp(doc.groups[i].name.c_str(), "URBAN") == 0)
					? "URBAN region overrides used inside dense city areas."
					: "GLOBAL region used across the open world and as the base for all areas.";
				items.push_back(std::move(it));
			}
		}
		else if (p == Page::CycleCategoryList)
		{
			const auto& docs = tc_engine::cycleDocs();
			if (g_st.cycleDocIdx < 0 || g_st.cycleDocIdx >= (int)docs.size()) return;
			const auto& doc = docs[g_st.cycleDocIdx];
			if (g_st.cycleGroupIdx < 0 || g_st.cycleGroupIdx >= (int)doc.groups.size()) return;
			const auto& grp = doc.groups[g_st.cycleGroupIdx];
			title    = doc.filename;
			subtitle = grp.name + " / Category";

			// Quick Region Switcher row
			{
				RowItem it;
				it.left   = "< Active Region >";
				it.right  = grp.name;
				it.accent = true;
				it.extra  = -1;
				it.desc   = "Switch between GLOBAL (open world) and URBAN (city) regions without backing out.";
				it.hint   = "Left / Right or Enter to switch region";
				items.push_back(std::move(it));
			}

			for (int c = 0; c < (int)VarCategory::Count; ++c)
			{
				VarCategory vc = (VarCategory)c;
				int count = 0;
				bool hasDirty = false;
				for (size_t rIdx : grp.rowIndices)
				{
					const auto& r = doc.rows[rIdx];
					bool match = (vc == VarCategory::All)
						|| (vc == VarCategory::ModifiedOnly && r.dirty)
						|| (vc != VarCategory::ModifiedOnly && tc_cat::classify(r.name) == vc);
					if (match)
					{
						++count;
						if (r.dirty) hasDirty = true;
					}
				}

				RowItem it;
				it.left    = categoryName(vc);
				it.right   = std::string(hasDirty ? "* " : "") + std::to_string(count) + " >";
				it.accent  = hasDirty || (vc == VarCategory::ModifiedOnly && count > 0);
				it.dataIdx = (size_t)c;
				it.extra   = 1;
				it.desc    = categoryDesc(vc);
				items.push_back(std::move(it));
			}
		}
		else if (p == Page::CycleVarList)
		{
			const auto& docs = tc_engine::cycleDocs();
			if (g_st.cycleDocIdx < 0 || g_st.cycleDocIdx >= (int)docs.size()) return;
			const auto& doc = docs[g_st.cycleDocIdx];
			if (g_st.cycleGroupIdx < 0 || g_st.cycleGroupIdx >= (int)doc.groups.size()) return;
			title    = categoryName(g_st.category);
			subtitle = doc.filename + " [" + doc.groups[g_st.cycleGroupIdx].name + "]";

			const int kf = std::clamp(g_st.keyframeIdx, 0, 12);
			std::string kfLabel = g_st.editAllHours ? "ALL 13 HOURS" : tc_cat::kKeyframeLabels[kf];
			{
				RowItem it;
				it.left   = "< Keyframe Slot >";
				it.right  = kfLabel;
				it.accent = true;
				it.extra  = -1;
				it.desc   = "Selects which of GTA V's 13 daily time keyframes (00:00-22:00) to edit. Enter toggles ALL 13 HOURS.";
				it.hint   = "Left / Right: step hour | Enter: toggle All 13";
				items.push_back(std::move(it));
			}
			{
				RowItem it;
				it.left   = "Lock Game Time to Slot";
				it.right  = g_st.syncTimeToSlot ? "ON" : "OFF";
				it.accent = g_st.syncTimeToSlot;
				it.extra  = -2;
				it.desc   = "Automatically freezes the in-game clock to the selected keyframe hour so edits match what you see.";
				it.hint   = "Enter or Left / Right to toggle";
				items.push_back(std::move(it));
			}
			{
				RowItem it;
				it.left   = "[Search Filter]";
				it.right  = g_st.cycleSearch.empty() ? "ALL (Enter)" : (g_st.cycleSearch + " (R=Clr)");
				it.accent = !g_st.cycleSearch.empty();
				it.extra  = -3;
				it.desc   = "Filter variables in this category by substring. Press R or Delete to clear the active filter.";
				it.hint   = "Enter: type filter | R/Del: clear";
				items.push_back(std::move(it));
			}

			auto rowIdxs = filteredCycleRows(g_st.category, g_st.cycleSearch);
			for (size_t rIdx : rowIdxs)
			{
				const auto& r = doc.rows[rIdx];
				float v = (g_st.keyframeIdx >= 0 && g_st.keyframeIdx < (int)r.values.size()) ? r.values[g_st.keyframeIdx] : 0.0f;
				float origV = (g_st.keyframeIdx >= 0 && g_st.keyframeIdx < (int)r.orig.size()) ? r.orig[g_st.keyframeIdx] : v;
				char valBuf[64];
				std::snprintf(valBuf, sizeof(valBuf), "%s%.4f", r.dirty ? "* " : "", v);

				auto info = tc_docs::describeVariable(r.name);
				char hintBuf[128];
				std::snprintf(hintBuf, sizeof(hintBuf), "Range: %s | Orig: %.4f (Delta: %+.4f)",
					info.range, origV, v - origV);

				RowItem item;
				item.left    = r.name;
				item.right   = valBuf;
				item.desc    = info.summary;
				item.hint    = hintBuf;
				item.accent  = r.dirty;
				item.dataIdx = rIdx;
				item.extra   = 1;

				int ch = tc_cat::colorChannel(r.name);
				if (ch >= 1 && ch <= 3)
				{
					int cval = std::clamp((int)(v * 255.0f), 0, 255);
					item.hasColor = true;
					item.cr = (ch == 1) ? cval : 20;
					item.cg = (ch == 2) ? cval : 20;
					item.cb = (ch == 3) ? cval : 20;
					int cr = 0, cg = 0, cb = 0;
					if (findCombinedRgb(doc, (size_t)g_st.cycleGroupIdx, r.name, kf, cr, cg, cb))
					{
						item.hasCombinedColor = true;
						item.ccr = cr;
						item.ccg = cg;
						item.ccb = cb;
					}
				}
				items.push_back(std::move(item));
			}
		}
		else if (p == Page::ModFileList)
		{
			title    = "TIMECYCLE MODIFIERS";
			subtitle = "Select a timecycle_mods_*.xml file";
			const auto& docs = tc_engine::modDocs();
			for (size_t i = 0; i < docs.size(); ++i)
			{
				std::string right = std::to_string(docs[i].groups.size()) + " mods" + (docs[i].dirty ? " * >" : " >");
				RowItem it;
				it.left    = docs[i].filename;
				it.right   = right;
				it.accent  = docs[i].dirty;
				it.dataIdx = i;
				it.desc    = "Contains named modifier presets (interiors, filters, weather overlays, cutscenes).";
				items.push_back(std::move(it));
			}
		}
		else if (p == Page::ModGroupList)
		{
			const auto& docs = tc_engine::modDocs();
			if (g_st.modDocIdx < 0 || g_st.modDocIdx >= (int)docs.size()) return;
			const auto& doc = docs[g_st.modDocIdx];
			title    = doc.filename;
			subtitle = "Select Modifier (" + std::to_string(doc.groups.size()) + ")";

			{
				RowItem it;
				it.left   = "[Search Modifiers]";
				it.right  = g_st.modSearch.empty() ? "ALL (Enter)" : (g_st.modSearch + " (R=Clr)");
				it.accent = !g_st.modSearch.empty();
				it.extra  = -1;
				it.desc   = "Filter modifier presets by name. Press R or Delete to clear the filter.";
				it.hint   = "Enter: type filter | R/Del: clear";
				items.push_back(std::move(it));
			}

			for (size_t i = 0; i < doc.groups.size(); ++i)
			{
				if (!containsICase(doc.groups[i].name, g_st.modSearch)) continue;
				bool grpDirty = false;
				for (size_t rIdx : doc.groups[i].rowIndices)
				{
					if (doc.rows[rIdx].dirty) { grpDirty = true; break; }
				}
				RowItem it;
				it.left    = doc.groups[i].name;
				it.right   = std::string(grpDirty ? "* " : "") + std::to_string(doc.groups[i].rowIndices.size()) + " vars >";
				it.accent  = grpDirty;
				it.dataIdx = i;
				it.extra   = 1;
				it.desc    = "Open this modifier preset to preview it in-game and edit its variable overrides.";
				items.push_back(std::move(it));
			}
		}
		else if (p == Page::ModVarList)
		{
			const auto& docs = tc_engine::modDocs();
			if (g_st.modDocIdx < 0 || g_st.modDocIdx >= (int)docs.size()) return;
			const auto& doc = docs[g_st.modDocIdx];
			if (g_st.modGroupIdx < 0 || g_st.modGroupIdx >= (int)doc.groups.size()) return;
			const auto& grp = doc.groups[g_st.modGroupIdx];
			title    = grp.name;
			subtitle = doc.filename + " (In-Place Live Patch)";

			{
				RowItem it;
				it.left   = "Preview This Modifier";
				it.right  = g_st.previewMod ? "ON" : "OFF";
				it.accent = g_st.previewMod;
				it.extra  = -1;
				it.desc   = "Applies this modifier in-game via SET_TIMECYCLE_MODIFIER so you can see your edits live.";
				it.hint   = "Enter or Left / Right to toggle";
				items.push_back(std::move(it));
			}
			{
				char sBuf[32];
				std::snprintf(sBuf, sizeof(sBuf), "%.2f", g_st.previewStrength);
				RowItem it;
				it.left  = "< Preview Strength >";
				it.right = sBuf;
				it.extra = -2;
				it.desc  = "Blend strength of the active modifier preview (0.00 = none, 1.00 = full, up to 2.00).";
				it.hint  = "Left / Right to adjust";
				items.push_back(std::move(it));
			}

			for (size_t rIdx : grp.rowIndices)
			{
				const auto& r = doc.rows[rIdx];
				float v1 = r.values.size() > 0 ? r.values[0] : 0.0f;
				float v2 = r.values.size() > 1 ? r.values[1] : 0.0f;
				float o1 = r.orig.size() > 0 ? r.orig[0] : v1;
				float o2 = r.orig.size() > 1 ? r.orig[1] : v2;
				char b1[48], b2[48];
				std::snprintf(b1, sizeof(b1), "%s%.3f", r.dirty ? "* " : "", v1);
				std::snprintf(b2, sizeof(b2), "%s%.3f", r.dirty ? "* " : "", v2);

				auto info = tc_docs::describeVariable(r.name);
				char h1[128], h2[128];
				std::snprintf(h1, sizeof(h1), "[v1] Target/Multiplier | Orig: %.3f (Delta: %+.3f)", o1, v1 - o1);
				std::snprintf(h2, sizeof(h2), "[v2] Blend/Secondary | Orig: %.3f (Delta: %+.3f)", o2, v2 - o2);

				RowItem i1;
				i1.left    = r.name + " [v1]";
				i1.right   = b1;
				i1.desc    = info.summary;
				i1.hint    = h1;
				i1.accent  = r.dirty;
				i1.dataIdx = rIdx;
				i1.extra   = 0;
				items.push_back(std::move(i1));

				RowItem i2;
				i2.left    = r.name + " [v2]";
				i2.right   = b2;
				i2.desc    = info.summary;
				i2.hint    = h2;
				i2.accent  = r.dirty;
				i2.dataIdx = rIdx;
				i2.extra   = 1;
				items.push_back(std::move(i2));
			}
		}
		else if (p == Page::WorldControls)
		{
			std::string curW = currentWeatherLabel();
			char hBuf[32];
			std::snprintf(hBuf, sizeof(hBuf), "%02d:%02d%s",
				TIME::GET_CLOCK_HOURS(), TIME::GET_CLOCK_MINUTES(),
				g_st.clockFrozen ? " [LOCK]" : "");
			title    = "WORLD TIME & WEATHER";
			subtitle = "Weather: " + curW + (g_st.weatherLocked ? " [LOCKED]" : "");

			items.push_back({ "< Set Clock Hour >", hBuf,
				"Scrub the in-game hour (00:00 - 23:00) to inspect how your timecycle transitions across the day.",
				"Left / Right to change hour" });
			items.push_back({ "Lock Time", g_st.clockFrozen ? "ON" : "OFF",
				"Freezes the in-game clock at the current hour and minute.",
				"Enter or Left / Right to toggle", g_st.clockFrozen });
			items.push_back({ "Lock Current Weather", g_st.weatherLocked ? "ON" : "OFF",
				"Prevents GTA V from naturally transitioning to another weather type.",
				"Enter or Left / Right to toggle", g_st.weatherLocked });
			items.push_back({ "Clear Active Modifier", "APPLY",
				"Calls CLEAR_TIMECYCLE_MODIFIER() to remove any active modifier preview or game effect." });

			static const char* weathers[] = {
				"CLEAR", "EXTRASUNNY", "CLOUDS", "OVERCAST", "RAIN",
				"THUNDER", "CLEARING", "NEUTRAL", "SMOG", "FOGGY", "XMAS", "HALLOWEEN"
			};
			for (const char* w : weathers)
			{
				const bool isCur = (_stricmp(curW.c_str(), w) == 0);
				items.push_back({ std::string("Weather: ") + w, isCur ? "CURRENT" : "SET",
					std::string("Immediately switch in-game weather to ") + w + " (persists if weather lock is ON).",
					"Enter to apply", isCur });
			}
		}
		else if (p == Page::EditorSettings)
		{
			title    = "EDITOR SETTINGS";
			subtitle = "Hold Shift = 10x | Ctrl = 0.1x";
			char sBuf[32];
			std::snprintf(sBuf, sizeof(sBuf), "%.4f", g_st.stepSize);
			items.push_back({ "< Adjust Step Size >", sBuf,
				"Base increment used when pressing Left/Right on a variable. Hold Shift for 10x or Ctrl for 0.1x.",
				"Left / Right to cycle step" });
			items.push_back({ "Edit All 13 Hours Together", g_st.editAllHours ? "ON" : "OFF",
				"When ON, Left/Right or numeric input updates all 13 daily keyframes of a variable at once.",
				"Enter or Left / Right to toggle", g_st.editAllHours });
			items.push_back({ "Show Descriptions Panel", Config::get().showDescriptions ? "ON" : "OFF",
				"Shows or hides this bottom explanation & variable inspector box (saved in TimecycleEditor.ini).",
				"Enter or Left / Right to toggle", Config::get().showDescriptions });
			items.push_back({ "UI Theme & Colors", ">",
				"Customize the menu accent color, presets, and background panel opacity.",
				"Enter to open", true });
			items.push_back({ "Menu Key (from .ini)", Config::get().toggleKeyLabel,
				"Configured in TimecycleEditor.ini under [General] ToggleKey." });
			items.push_back({ "Update Mod via Nexus mods", "OPEN >",
				"Opens the mod page on Nexus Mods in your default browser." });
			items.push_back({ "Update via github", "OPEN >",
				"Opens the author's GitHub profile (github.com/akaSensin) in your default browser." });
		}
		else if (p == Page::ThemeSettings)
		{
			const auto& cfg = Config::get();
			title    = "UI THEME & COLORS";
			subtitle = "Customize accent color & opacity";

			const char* presetLabel = (g_st.themePresetIdx >= 0 && g_st.themePresetIdx < kNumThemePresets)
				? kThemePresets[g_st.themePresetIdx].name
				: "Custom";
			items.push_back({ "< Color Preset >", presetLabel,
				"Cycle through built-in dark-UI accent color presets.", "Left / Right or Enter",
				true, true, cfg.accentR, cfg.accentG, cfg.accentB });
			items.push_back({ "< Accent Red >", std::to_string(cfg.accentR),
				"Red channel (0-255) of the menu accent color.", "Hold Shift for +/-20, Ctrl for +/-1",
				false, true, cfg.accentR, 20, 20 });
			items.push_back({ "< Accent Green >", std::to_string(cfg.accentG),
				"Green channel (0-255) of the menu accent color.", "Hold Shift for +/-20, Ctrl for +/-1",
				false, true, 20, cfg.accentG, 20 });
			items.push_back({ "< Accent Blue >", std::to_string(cfg.accentB),
				"Blue channel (0-255) of the menu accent color.", "Hold Shift for +/-20, Ctrl for +/-1",
				false, true, 20, 20, cfg.accentB });
			items.push_back({ "< Panel Opacity >", std::to_string(cfg.bgAlpha),
				"Background opacity of menu panels (140 = translucent, 255 = solid).", "Left / Right to adjust" });
			items.push_back({ "Save UI Colors to .ini", "SAVE",
				"Writes your current theme colors and description setting to TimecycleEditor.ini." });
			items.push_back({ "Reset Default Colors", "RESET",
				"Restores the default Ice Blue accent and opacity and saves TimecycleEditor.ini." });
		}
		else if (p == Page::SaveExport)
		{
			title    = "SAVE / EXPORT / RESET";
			subtitle = "Export never touches original XMLs";
			int dirtyDocs = 0;
			for (const auto& d : tc_engine::cycleDocs()) if (d.dirty) ++dirtyDocs;
			for (const auto& d : tc_engine::modDocs())   if (d.dirty) ++dirtyDocs;

			items.push_back({ "Export All Modified to export/", std::to_string(dirtyDocs) + " files",
				"Safely writes modified XMLs to timecycle/export/ without overwriting your original timecycle/ files.",
				"Recommended for sharing or packaging", dirtyDocs > 0 });
			items.push_back({ "Save All Modified to timecycle/", "with backup",
				"Overwrites active XMLs in timecycle/ after creating a backup in timecycle/backup/.",
				"Makes your edits permanent on reload", dirtyDocs > 0 });
			items.push_back({ "Reload Cycles In-Game", "Init(4)",
				"Calls GTA V's native timecycle reload (Init(4)) so live XML edits re-apply cleanly." });
			items.push_back({ "Discard All Live Changes", "RESET",
				"Reverts every unsaved edit in memory back to the original XML values loaded at startup." });
		}
		else if (p == Page::ModifiedList)
		{
			title    = "MODIFIED CHANGES";
			subtitle = std::to_string(totalDirtyRows) + " edited variable(s)";

			const auto& cycDocs = tc_engine::cycleDocs();
			for (size_t di = 0; di < cycDocs.size(); ++di)
			{
				const auto& doc = cycDocs[di];
				if (!doc.dirty) continue;
				for (size_t ri = 0; ri < doc.rows.size(); ++ri)
				{
					const auto& r = doc.rows[ri];
					if (!r.dirty) continue;
					auto info = tc_docs::describeVariable(r.name);
					RowItem it;
					it.left    = "[" + doc.filename + "] " + r.name;
					it.right   = r.group + " >";
					it.desc    = info.summary;
					it.hint    = "Enter: jump to edit | R/Del: reset all hours";
					it.accent  = true;
					it.docIdx  = di;
					it.dataIdx = ri;
					it.extra   = 1; // cycle row
					items.push_back(std::move(it));
				}
			}

			const auto& modDocs = tc_engine::modDocs();
			for (size_t di = 0; di < modDocs.size(); ++di)
			{
				const auto& doc = modDocs[di];
				if (!doc.dirty) continue;
				for (size_t ri = 0; ri < doc.rows.size(); ++ri)
				{
					const auto& r = doc.rows[ri];
					if (!r.dirty) continue;
					auto info = tc_docs::describeVariable(r.name);
					RowItem it;
					it.left    = "[" + doc.filename + "] " + r.name;
					it.right   = r.group + " >";
					it.desc    = info.summary;
					it.hint    = "Enter: jump to modifier | R/Del: reset";
					it.accent  = true;
					it.docIdx  = di;
					it.dataIdx = ri;
					it.extra   = 2; // mod row
					items.push_back(std::move(it));
				}
			}

			if (items.empty())
			{
				items.push_back({ "No modified variables yet", "",
					"Edit any weather cycle or modifier variable and it will appear here for quick review.",
					"Press Back to return" });
			}
		}
	}

	void handleInput(const std::vector<RowItem>& items)
	{
		const bool backA = consumeKey(VK_BACK);
		const bool backB = consumeKey(VK_NUMPAD0);
		if (backA || backB)
		{
			AUDIO::PLAY_SOUND_FRONTEND(-1, (char*)"BACK", (char*)"HUD_FRONTEND_DEFAULT_SOUNDSET", FALSE);
			popPage();
			return;
		}

		const int n = (int)items.size();
		if (n > 0)
		{
			const bool upA = consumeKey(VK_UP, true);
			const bool upB = consumeKey(VK_NUMPAD8, true);
			if (upA || upB)
			{
				g_st.cursor = (g_st.cursor - 1 + n) % n;
				AUDIO::PLAY_SOUND_FRONTEND(-1, (char*)"NAV_UP_DOWN", (char*)"HUD_FRONTEND_DEFAULT_SOUNDSET", FALSE);
			}
			const bool downA = consumeKey(VK_DOWN, true);
			const bool downB = consumeKey(VK_NUMPAD2, true);
			if (downA || downB)
			{
				g_st.cursor = (g_st.cursor + 1) % n;
				AUDIO::PLAY_SOUND_FRONTEND(-1, (char*)"NAV_UP_DOWN", (char*)"HUD_FRONTEND_DEFAULT_SOUNDSET", FALSE);
			}
			if (g_st.cursor >= n) g_st.cursor = n - 1;
			if (g_st.cursor < 0)  g_st.cursor = 0;
		}

		const Page p = currentPage();
		const bool leftA  = consumeKey(VK_LEFT, true);
		const bool leftB  = consumeKey(VK_NUMPAD4, true);
		const int leftPressed  = (leftA || leftB) ? 1 : 0;
		const bool rightA = consumeKey(VK_RIGHT, true);
		const bool rightB = consumeKey(VK_NUMPAD6, true);
		const int rightPressed = (rightA || rightB) ? 1 : 0;
		const int dir = rightPressed - leftPressed;
		const bool enterA = consumeKey(VK_RETURN);
		const bool enterB = consumeKey(VK_NUMPAD5);
		const bool enterPressed = enterA || enterB;
		const bool resetA = consumeKey('R');
		const bool resetB = consumeKey(VK_DELETE);
		const bool resetPressed = resetA || resetB;

		if (n == 0) return;
		const auto& sel = items[g_st.cursor];

		// Page-specific actions
		if (p == Page::Main && enterPressed)
		{
			AUDIO::PLAY_SOUND_FRONTEND(-1, (char*)"SELECT", (char*)"HUD_FRONTEND_DEFAULT_SOUNDSET", FALSE);
			if (g_st.cursor == 0)
			{
				int idx = tc_engine::findCycleIndexByWeatherHash(GAMEPLAY::_GET_CURRENT_WEATHER_TYPE());
				if (idx < 0 && !tc_engine::cycleDocs().empty()) idx = 0;
				if (idx >= 0)
				{
					g_st.cycleDocIdx   = idx;
					g_st.cycleGroupIdx = 0;
					g_st.keyframeIdx   = tc_cat::hourToKeyframe(TIME::GET_CLOCK_HOURS());
					g_st.category      = VarCategory::FogAndHaze;
					pushPage(Page::CycleCategoryList);
				}
				else setStatus("No w_*.xml files found in timecycle/");
			}
			else if (g_st.cursor == 1) startKeyboardSearch(KbMode::SearchFromMain, g_st.cycleSearch);
			else if (g_st.cursor == 2) pushPage(Page::CycleFileList);
			else if (g_st.cursor == 3) pushPage(Page::ModFileList);
			else if (g_st.cursor == 4) pushPage(Page::ModifiedList);
			else if (g_st.cursor == 5) pushPage(Page::WorldControls);
			else if (g_st.cursor == 6) pushPage(Page::EditorSettings);
			else if (g_st.cursor == 7) pushPage(Page::SaveExport);
		}
		else if (p == Page::CycleFileList && enterPressed)
		{
			g_st.cycleDocIdx = (int)sel.dataIdx;
			g_st.keyframeIdx = tc_cat::hourToKeyframe(TIME::GET_CLOCK_HOURS());
			pushPage(Page::CycleRegionList);
		}
		else if (p == Page::CycleRegionList && enterPressed)
		{
			g_st.cycleGroupIdx = (int)sel.dataIdx;
			pushPage(Page::CycleCategoryList);
		}
		else if (p == Page::CycleCategoryList)
		{
			if (sel.extra == -1 && (enterPressed || dir != 0))
			{
				const auto& docs = tc_engine::cycleDocs();
				if (g_st.cycleDocIdx >= 0 && g_st.cycleDocIdx < (int)docs.size())
				{
					const int nGrp = (int)docs[g_st.cycleDocIdx].groups.size();
					if (nGrp > 0)
					{
						int step = (dir != 0) ? dir : 1;
						g_st.cycleGroupIdx = (g_st.cycleGroupIdx + step + nGrp) % nGrp;
						setStatus("Region: " + docs[g_st.cycleDocIdx].groups[g_st.cycleGroupIdx].name);
					}
				}
			}
			else if (sel.extra == 1 && enterPressed)
			{
				g_st.category = (VarCategory)sel.dataIdx;
				pushPage(Page::CycleVarList);
			}
		}
		else if (p == Page::CycleVarList)
		{
			if (sel.extra == -1)
			{
				if (dir != 0)
				{
					if (g_st.editAllHours)
					{
						g_st.editAllHours = false;
						g_st.keyframeIdx = (dir > 0) ? 0 : 12;
					}
					else
					{
						int next = g_st.keyframeIdx + dir;
						if (next < 0 || next > 12) g_st.editAllHours = true;
						else g_st.keyframeIdx = next;
					}
					if (!g_st.editAllHours && g_st.syncTimeToSlot && g_st.keyframeIdx >= 0 && g_st.keyframeIdx < 13)
					{
						g_st.clockFrozen = true;
						applyLockedTime(tc_cat::kKeyframeHours[g_st.keyframeIdx], 0);
					}
				}
				else if (enterPressed)
				{
					g_st.editAllHours = !g_st.editAllHours;
					if (!g_st.editAllHours && g_st.syncTimeToSlot && g_st.keyframeIdx >= 0 && g_st.keyframeIdx < 13)
					{
						g_st.clockFrozen = true;
						applyLockedTime(tc_cat::kKeyframeHours[g_st.keyframeIdx], 0);
					}
				}
			}
			else if (sel.extra == -2)
			{
				if (enterPressed || dir != 0)
				{
					g_st.syncTimeToSlot = !g_st.syncTimeToSlot;
					if (g_st.syncTimeToSlot && !g_st.editAllHours && g_st.keyframeIdx >= 0 && g_st.keyframeIdx < 13)
					{
						g_st.clockFrozen = true;
						applyLockedTime(tc_cat::kKeyframeHours[g_st.keyframeIdx], 0);
						setStatus("Time locked to keyframe slot");
					}
					else if (!g_st.syncTimeToSlot)
					{
						setStatus("Slot time sync OFF");
					}
				}
			}
			else if (sel.extra == -3)
			{
				if (enterPressed)
				{
					startKeyboardSearch(KbMode::SearchCycleVars, g_st.cycleSearch);
				}
				else if (resetPressed && !g_st.cycleSearch.empty())
				{
					g_st.cycleSearch.clear();
					setStatus("Variable filter cleared");
				}
			}
			else if (sel.extra == 1)
			{
				auto& docs = tc_engine::cycleDocs();
				if (g_st.cycleDocIdx < 0 || g_st.cycleDocIdx >= (int)docs.size()) return;
				auto& doc = docs[g_st.cycleDocIdx];
				if (sel.dataIdx >= doc.rows.size()) return;
				auto& row = doc.rows[sel.dataIdx];
				if (dir != 0)
				{
					float delta = (float)dir * effectiveStep();
					if (g_st.editAllHours)
					{
						for (float& v : row.values) v += delta;
					}
					else if (g_st.keyframeIdx >= 0 && g_st.keyframeIdx < (int)row.values.size())
					{
						row.values[g_st.keyframeIdx] += delta;
					}
					doc.markRowDirty(sel.dataIdx);
					scheduleCycleApply(g_st.cycleDocIdx);
				}
				else if (enterPressed)
				{
					float curV = (g_st.keyframeIdx >= 0 && g_st.keyframeIdx < (int)row.values.size()) ? row.values[g_st.keyframeIdx] : 0.0f;
					startKeyboardFloat(false, sel.dataIdx, 0, curV);
				}
				else if (resetPressed)
				{
					if (g_st.editAllHours)
					{
						doc.resetRow(sel.dataIdx);
						setStatus("Reset " + row.name + " (all hours)");
					}
					else if (g_st.keyframeIdx >= 0 && g_st.keyframeIdx < (int)row.values.size() && g_st.keyframeIdx < (int)row.orig.size())
					{
						float origV = row.orig[g_st.keyframeIdx];
						row.values[g_st.keyframeIdx] = origV;
						bool stillDirty = false;
						for (size_t k = 0; k < row.values.size() && k < row.orig.size(); ++k)
						{
							if (row.values[k] != row.orig[k]) { stillDirty = true; break; }
						}
						if (stillDirty) doc.markRowDirty(sel.dataIdx);
						else            doc.resetRow(sel.dataIdx);
						char msg[96];
						std::snprintf(msg, sizeof(msg), "Reset %s -> %.4f", row.name.c_str(), origV);
						setStatus(msg);
					}
					AUDIO::PLAY_SOUND_FRONTEND(-1, (char*)"BACK", (char*)"HUD_FRONTEND_DEFAULT_SOUNDSET", FALSE);
					scheduleCycleApply(g_st.cycleDocIdx);
				}
			}
		}
		else if (p == Page::ModFileList && enterPressed)
		{
			g_st.modDocIdx = (int)sel.dataIdx;
			pushPage(Page::ModGroupList);
		}
		else if (p == Page::ModGroupList)
		{
			if (sel.extra == -1)
			{
				if (enterPressed)
					startKeyboardSearch(KbMode::SearchModGroups, g_st.modSearch);
				else if (resetPressed && !g_st.modSearch.empty())
				{
					g_st.modSearch.clear();
					setStatus("Modifier filter cleared");
				}
			}
			else if (sel.extra == 1 && enterPressed)
			{
				if (g_st.modGroupIdx != (int)sel.dataIdx && g_st.previewMod)
				{
					GRAPHICS::CLEAR_TIMECYCLE_MODIFIER();
					g_st.previewMod = false;
				}
				g_st.modGroupIdx = (int)sel.dataIdx;
				pushPage(Page::ModVarList);
			}
		}
		else if (p == Page::ModVarList)
		{
			auto& docs = tc_engine::modDocs();
			if (g_st.modDocIdx < 0 || g_st.modDocIdx >= (int)docs.size()) return;
			auto& doc = docs[g_st.modDocIdx];
			if (g_st.modGroupIdx < 0 || g_st.modGroupIdx >= (int)doc.groups.size()) return;
			const auto& grp = doc.groups[g_st.modGroupIdx];

			if (sel.extra == -1 && (enterPressed || dir != 0))
			{
				g_st.previewMod = !g_st.previewMod;
				if (g_st.previewMod)
				{
					GRAPHICS::SET_TIMECYCLE_MODIFIER((char*)grp.name.c_str());
					GRAPHICS::SET_TIMECYCLE_MODIFIER_STRENGTH(g_st.previewStrength);
					setStatus("Previewing: " + grp.name);
				}
				else
				{
					GRAPHICS::CLEAR_TIMECYCLE_MODIFIER();
					setStatus("Modifier preview cleared");
				}
			}
			else if (sel.extra == -2 && dir != 0)
			{
				g_st.previewStrength = std::clamp(g_st.previewStrength + (float)dir * 0.05f, 0.0f, 2.0f);
				if (g_st.previewMod)
					GRAPHICS::SET_TIMECYCLE_MODIFIER_STRENGTH(g_st.previewStrength);
			}
			else if (sel.extra >= 0)
			{
				if (sel.dataIdx >= doc.rows.size()) return;
				auto& row = doc.rows[sel.dataIdx];
				if (dir != 0 && sel.extra < (int)row.values.size())
				{
					row.values[sel.extra] += (float)dir * effectiveStep();
					doc.markRowDirty(sel.dataIdx);
					float v1 = row.values.size() > 0 ? row.values[0] : 0.0f;
					float v2 = row.values.size() > 1 ? row.values[1] : 0.0f;
					tc_engine::applyModifierLive(row.group, row.name, v1, v2);
				}
				else if (enterPressed && sel.extra < (int)row.values.size())
				{
					startKeyboardFloat(true, sel.dataIdx, sel.extra, row.values[sel.extra]);
				}
				else if (resetPressed && sel.extra < (int)row.values.size() && sel.extra < (int)row.orig.size())
				{
					float origV = row.orig[sel.extra];
					row.values[sel.extra] = origV;
					bool stillDirty = false;
					for (size_t k = 0; k < row.values.size() && k < row.orig.size(); ++k)
					{
						if (row.values[k] != row.orig[k]) { stillDirty = true; break; }
					}
					if (stillDirty) doc.markRowDirty(sel.dataIdx);
					else            doc.resetRow(sel.dataIdx);
					float v1 = row.values.size() > 0 ? row.values[0] : 0.0f;
					float v2 = row.values.size() > 1 ? row.values[1] : 0.0f;
					tc_engine::applyModifierLive(row.group, row.name, v1, v2);
					AUDIO::PLAY_SOUND_FRONTEND(-1, (char*)"BACK", (char*)"HUD_FRONTEND_DEFAULT_SOUNDSET", FALSE);
					char msg[96];
					std::snprintf(msg, sizeof(msg), "Reset %s -> %.3f", row.name.c_str(), origV);
					setStatus(msg);
				}
			}
		}
		else if (p == Page::WorldControls)
		{
			if (g_st.cursor == 0 && dir != 0)
			{
				int h = (TIME::GET_CLOCK_HOURS() + dir + 24) % 24;
				applyLockedTime(h, 0);
			}
			else if (g_st.cursor == 1 && (enterPressed || dir != 0))
			{
				g_st.clockFrozen = !g_st.clockFrozen;
				if (g_st.clockFrozen)
				{
					applyLockedTime(TIME::GET_CLOCK_HOURS(), TIME::GET_CLOCK_MINUTES());
					setStatus("Time locked");
				}
				else
				{
					TIME::PAUSE_CLOCK(FALSE);
					setStatus("Time unlocked");
				}
			}
			else if (g_st.cursor == 2 && (enterPressed || dir != 0))
			{
				if (!g_st.weatherLocked)
				{
					const char* wn = tc_engine::weatherNameForHash(GAMEPLAY::_GET_CURRENT_WEATHER_TYPE());
					if (!wn)
					{
						setStatus("Unknown weather hash - pick one below");
					}
					else
					{
						g_st.weatherLocked = true;
						g_st.lockedWeather = wn;
						GAMEPLAY::CLEAR_WEATHER_TYPE_PERSIST();
						GAMEPLAY::SET_WEATHER_TYPE_NOW_PERSIST((char*)g_st.lockedWeather.c_str());
						setStatus("Weather locked: " + g_st.lockedWeather);
					}
				}
				else
				{
					g_st.weatherLocked = false;
					g_st.lockedWeather.clear();
					GAMEPLAY::CLEAR_WEATHER_TYPE_PERSIST();
					setStatus("Weather unlocked");
				}
			}
			else if (g_st.cursor == 3 && enterPressed)
			{
				GRAPHICS::CLEAR_TIMECYCLE_MODIFIER();
				g_st.previewMod = false;
				setStatus("Timecycle modifier cleared");
			}
			else if (g_st.cursor >= 4 && enterPressed)
			{
				static const char* weathers[] = {
					"CLEAR", "EXTRASUNNY", "CLOUDS", "OVERCAST", "RAIN",
					"THUNDER", "CLEARING", "NEUTRAL", "SMOG", "FOGGY", "XMAS", "HALLOWEEN"
				};
				int wi = g_st.cursor - 4;
				if (wi >= 0 && wi < 12)
				{
					GAMEPLAY::CLEAR_WEATHER_TYPE_PERSIST();
					GAMEPLAY::SET_WEATHER_TYPE_NOW_PERSIST((char*)weathers[wi]);
					if (g_st.weatherLocked)
						g_st.lockedWeather = weathers[wi];
					setStatus(std::string("Weather set: ") + weathers[wi]);
				}
			}
		}
		else if (p == Page::EditorSettings)
		{
			static const float steps[] = { 0.001f, 0.005f, 0.01f, 0.05f, 0.1f, 0.5f, 1.0f, 5.0f };
			if (g_st.cursor == 0 && dir != 0)
			{
				int idx = 0;
				float bestDiff = 1e9f;
				for (int i = 0; i < 8; ++i)
				{
					float d = std::abs(g_st.stepSize - steps[i]);
					if (d < bestDiff) { bestDiff = d; idx = i; }
				}
				idx = std::clamp(idx + dir, 0, 7);
				g_st.stepSize = steps[idx];
			}
			else if (g_st.cursor == 1 && (enterPressed || dir != 0))
			{
				g_st.editAllHours = !g_st.editAllHours;
			}
			else if (g_st.cursor == 2 && (enterPressed || dir != 0))
			{
				auto& cfg = Config::get();
				cfg.showDescriptions = !cfg.showDescriptions;
				cfg.save();
				setStatus(cfg.showDescriptions ? "Descriptions panel ON" : "Descriptions panel OFF");
			}
			else if (g_st.cursor == 3 && enterPressed)
			{
				syncThemePresetIdx();
				pushPage(Page::ThemeSettings);
			}
			else if (g_st.cursor == 5 && enterPressed)
			{
				updater::openNexusPage();
				setStatus("Opening Nexus Mods page...");
			}
			else if (g_st.cursor == 6 && enterPressed)
			{
				updater::openGithubPage();
				setStatus("Opening github.com/akaSensin...");
			}
		}
		else if (p == Page::ThemeSettings)
		{
			auto& cfg = Config::get();
			const int colorStep = (GetAsyncKeyState(VK_SHIFT) & 0x8000) ? 20
				: ((GetAsyncKeyState(VK_CONTROL) & 0x8000) ? 1 : 5);

			if (g_st.cursor == 0 && (dir != 0 || enterPressed))
			{
				int d = (dir != 0) ? dir : 1;
				int cur = (g_st.themePresetIdx >= 0 && g_st.themePresetIdx < kNumThemePresets)
					? g_st.themePresetIdx : -1;
				int next = (cur + d + kNumThemePresets) % kNumThemePresets;
				g_st.themePresetIdx = next;
				cfg.accentR = kThemePresets[next].r;
				cfg.accentG = kThemePresets[next].g;
				cfg.accentB = kThemePresets[next].b;
				setStatus(std::string("Theme: ") + kThemePresets[next].name);
			}
			else if (g_st.cursor == 1 && dir != 0)
			{
				cfg.accentR = std::clamp(cfg.accentR + dir * colorStep, 0, 255);
				syncThemePresetIdx();
			}
			else if (g_st.cursor == 2 && dir != 0)
			{
				cfg.accentG = std::clamp(cfg.accentG + dir * colorStep, 0, 255);
				syncThemePresetIdx();
			}
			else if (g_st.cursor == 3 && dir != 0)
			{
				cfg.accentB = std::clamp(cfg.accentB + dir * colorStep, 0, 255);
				syncThemePresetIdx();
			}
			else if (g_st.cursor == 4 && dir != 0)
			{
				cfg.bgAlpha = std::clamp(cfg.bgAlpha + dir * colorStep, 140, 255);
			}
			else if (g_st.cursor == 5 && enterPressed)
			{
				if (cfg.save())
					setStatus("Saved UI colors to TimecycleEditor.ini");
				else
					setStatus("Failed to save TimecycleEditor.ini");
			}
			else if (g_st.cursor == 6 && enterPressed)
			{
				cfg.accentR = 56;
				cfg.accentG = 189;
				cfg.accentB = 248;
				cfg.bgAlpha = 238;
				syncThemePresetIdx();
				cfg.save();
				setStatus("Reset UI colors to default");
			}
		}
		else if (p == Page::SaveExport && enterPressed)
		{
			if (g_st.cursor == 0)
			{
				int nExp = tc_engine::exportAllModified();
				setStatus("Exported " + std::to_string(nExp) + " file(s) to export/");
			}
			else if (g_st.cursor == 1)
			{
				int nSav = tc_engine::saveAllModified();
				setStatus("Saved " + std::to_string(nSav) + " file(s) with backup");
			}
			else if (g_st.cursor == 2)
			{
				tc_engine::requestFullCycleReload();
				setStatus("Reloaded weather cycles");
			}
			else if (g_st.cursor == 3)
			{
				tc_engine::discardAllLive();
				setStatus("Discarded live changes");
			}
		}
		else if (p == Page::ModifiedList)
		{
			if (sel.extra == 1)
			{
				size_t di = sel.docIdx;
				size_t ri = sel.dataIdx;
				auto& docs = tc_engine::cycleDocs();
				if (di < docs.size() && ri < docs[di].rows.size())
				{
					if (resetPressed)
					{
						std::string rname = docs[di].rows[ri].name;
						docs[di].resetRow(ri);
						scheduleCycleApply((int)di);
						AUDIO::PLAY_SOUND_FRONTEND(-1, (char*)"BACK", (char*)"HUD_FRONTEND_DEFAULT_SOUNDSET", FALSE);
						setStatus("Reset " + rname);
					}
					else if (enterPressed)
					{
						g_st.cycleDocIdx = (int)di;
						g_st.cycleGroupIdx = 0;
						for (size_t gi = 0; gi < docs[di].groups.size(); ++gi)
						{
							if (_stricmp(docs[di].groups[gi].name.c_str(), docs[di].rows[ri].group.c_str()) == 0)
							{
								g_st.cycleGroupIdx = (int)gi;
								break;
							}
						}
						g_st.category = tc_cat::classify(docs[di].rows[ri].name);
						g_st.cycleSearch.clear();
						pushPage(Page::CycleVarList);
					}
				}
			}
			else if (sel.extra == 2)
			{
				size_t di = sel.docIdx;
				size_t ri = sel.dataIdx;
				auto& docs = tc_engine::modDocs();
				if (di < docs.size() && ri < docs[di].rows.size())
				{
					if (resetPressed)
					{
						auto& row = docs[di].rows[ri];
						docs[di].resetRow(ri);
						float v1 = row.values.size() > 0 ? row.values[0] : 0.0f;
						float v2 = row.values.size() > 1 ? row.values[1] : 0.0f;
						tc_engine::applyModifierLive(row.group, row.name, v1, v2);
						AUDIO::PLAY_SOUND_FRONTEND(-1, (char*)"BACK", (char*)"HUD_FRONTEND_DEFAULT_SOUNDSET", FALSE);
						setStatus("Reset " + row.name);
					}
					else if (enterPressed)
					{
						g_st.modDocIdx = (int)di;
						g_st.modGroupIdx = 0;
						for (size_t gi = 0; gi < docs[di].groups.size(); ++gi)
						{
							if (_stricmp(docs[di].groups[gi].name.c_str(), docs[di].rows[ri].group.c_str()) == 0)
							{
								g_st.modGroupIdx = (int)gi;
								break;
							}
						}
						pushPage(Page::ModVarList);
					}
				}
			}
		}
	}

	std::vector<std::string> wrapTextLines(const std::string& text, size_t maxChars, size_t maxLines)
	{
		std::vector<std::string> lines;
		if (text.empty() || maxChars == 0 || maxLines == 0) return lines;
		size_t pos = 0;
		while (pos < text.size() && lines.size() < maxLines)
		{
			while (pos < text.size() && text[pos] == ' ') ++pos;
			if (pos >= text.size()) break;
			if (text.size() - pos <= maxChars)
			{
				lines.push_back(text.substr(pos));
				break;
			}
			size_t end = pos + maxChars;
			size_t space = text.rfind(' ', end);
			if (space != std::string::npos && space > pos)
				end = space;
			lines.push_back(text.substr(pos, end - pos));
			pos = end;
		}
		return lines;
	}

	void drawMenu(const std::string& title, const std::string& subtitle, const std::vector<RowItem>& items)
	{
		const auto& cfg = Config::get();
		const float x = cfg.menuX;
		const float y = cfg.menuY;
		const float w = cfg.menuWidth;
		const int ar = cfg.accentR;
		const int ag = cfg.accentG;
		const int ab = cfg.accentB;
		const int bgA = cfg.bgAlpha;
		const bool darkAccent = (0.299f * ar + 0.587f * ag + 0.114f * ab) < 90.0f;
		const int atr = darkAccent ? 235 : ar;
		const int atg = darkAccent ? 240 : ag;
		const int atb = darkAccent ? 248 : ab;

		const float accentH = 0.0025f;
		const float headerH = 0.052f;
		const float subH    = 0.026f;
		const float rowH    = 0.028f;
		const float footerH = 0.026f;

		const int total   = (int)items.size();
		const int maxVis  = cfg.maxVisibleRows;
		const int visCnt  = std::min(total, maxVis);
		int startIdx = 0;
		if (total > maxVis)
		{
			startIdx = std::clamp(g_st.cursor - maxVis / 2, 0, total - maxVis);
		}

		const float totalH = accentH + headerH + subH + (float)visCnt * rowH + footerH;

		// Crisp 1px-style outer border
		drawRectTL(x - 0.0012f, y - 0.0020f, w + 0.0024f, totalH + 0.0040f, 45, 50, 62, 255);

		// Top accent bar
		drawRectTL(x, y, w, accentH, ar, ag, ab, 255);

		// Header
		const float hdrY = y + accentH;
		drawRectTL(x, hdrY, w, headerH, 9, 10, 13, std::min(255, bgA + 12));
		drawText(title, x + 0.008f, hdrY + 0.007f, 0.33f, 244, 244, 245, 255, 0);
		drawText(std::string("Mod v") + updater::kModVersion,
			x + 0.008f, hdrY + 0.029f, 0.21f, atr, atg, atb, 235, 0);
		drawText("Made by sensin", x, hdrY + 0.008f, 0.22f, 203, 213, 225, 255, 0, true, x + w - 0.008f);
		drawText("akasensin on github", x, hdrY + 0.026f, 0.20f, 148, 163, 184, 255, 0, true, x + w - 0.008f);

		// Subtitle bar
		const float subY = hdrY + headerH;
		drawRectTL(x, subY, w, subH, 16, 18, 24, std::min(255, bgA + 6));
		drawText(subtitle, x + 0.008f, subY + 0.004f, 0.26f, 148, 163, 184, 255, 0);
		if (total > 0)
		{
			char cntBuf[32];
			std::snprintf(cntBuf, sizeof(cntBuf), "%d / %d", g_st.cursor + 1, total);
			drawText(cntBuf, x, subY + 0.004f, 0.26f, atr, atg, atb, 255, 0, true, x + w - 0.008f);
		}
		drawRectTL(x, subY + subH - 0.0012f, w, 0.0012f, 36, 40, 50, 255);

		// Rows
		const bool hasScroll = (total > maxVis && visCnt > 0);
		const float contentRightPad = hasScroll ? 0.013f : 0.008f;
		float rowY = subY + subH;
		for (int i = 0; i < visCnt; ++i)
		{
			const int idx = startIdx + i;
			const auto& item = items[idx];
			const bool active = (idx == g_st.cursor);

			if (active)
			{
				drawRectTL(x, rowY, w, rowH, 28, 33, 44, std::min(255, bgA + 15));
				drawRectTL(x, rowY, 0.0028f, rowH, ar, ag, ab, 255);
			}
			else
			{
				const int rowBg = (i % 2 == 0) ? 11 : 14;
				drawRectTL(x, rowY, w, rowH, rowBg, rowBg + 1, rowBg + 5, bgA);
			}

			const int tr = active ? 248 : (item.accent ? atr : 226);
			const int tg = active ? 250 : (item.accent ? atg : 230);
			const int tb = active ? 252 : (item.accent ? atb : 236);

			const int rr = active ? atr : tr;
			const int rg = active ? atg : tg;
			const int rb = active ? atb : tb;

			drawText(item.left, x + 0.008f, rowY + 0.0045f, 0.29f, tr, tg, tb, 255, 0);

			float rightMargin = x + w - contentRightPad;
			if (item.hasColor)
			{
				drawRectTL(rightMargin - 0.012f, rowY + 0.006f, 0.012f, rowH - 0.012f, item.cr, item.cg, item.cb, 255);
				rightMargin -= 0.016f;
			}
			if (!item.right.empty())
				drawText(item.right, x, rowY + 0.0045f, 0.29f, rr, rg, rb, 255, 0, true, rightMargin);

			rowY += rowH;
		}

		// Scrollbar track & thumb when list exceeds visible rows
		if (hasScroll)
		{
			const float listH = (float)visCnt * rowH;
			const float sbX = x + w - 0.0045f;
			const float sbY = subY + subH;
			drawRectTL(sbX, sbY, 0.0028f, listH, 22, 25, 33, 220);
			const float thumbH = std::max(0.014f, listH * ((float)visCnt / (float)total));
			const float frac   = (total > visCnt) ? ((float)startIdx / (float)(total - visCnt)) : 0.0f;
			const float thumbY = sbY + (listH - thumbH) * frac;
			drawRectTL(sbX, thumbY, 0.0028f, thumbH, ar, ag, ab, 230);
		}

		// Footer
		drawRectTL(x, rowY, w, 0.0012f, 36, 40, 50, 255);
		drawRectTL(x, rowY + 0.0012f, w, footerH - 0.0012f, 9, 10, 13, std::min(255, bgA + 12));
		const Page curP = currentPage();
		std::string foot = (curP == Page::CycleVarList || curP == Page::ModVarList)
			? ("[" + cfg.toggleKeyLabel + "] Close  [Enter] Input  [R/Del] Reset  [Shift] 10x")
			: ("[" + cfg.toggleKeyLabel + "] Close  [Arrows] Edit  [Enter] Select  [Back] Return");
		drawText(foot, x + 0.008f, rowY + 0.004f, 0.24f, 128, 138, 156, 255, 0);

		// Description & Inspector Panel
		if (cfg.showDescriptions && total > 0 && g_st.cursor >= 0 && g_st.cursor < total)
		{
			const auto& sel = items[g_st.cursor];
			if (!sel.desc.empty() || !sel.hint.empty())
			{
				const size_t maxChars = (size_t)std::max(34, (int)(w * 175.0f) - (sel.hasCombinedColor ? 8 : 0));
				auto descLines = wrapTextLines(sel.desc, maxChars, 3);
				const float lineH   = 0.0175f;
				const float padTop  = 0.007f;
				const float padBot  = 0.007f;
				const float hintH   = sel.hint.empty() ? 0.0f : 0.019f;
				const float infoH   = padTop + (float)descLines.size() * lineH + hintH + padBot;
				const float infoY   = rowY + footerH + 0.004f;

				drawRectTL(x - 0.0012f, infoY - 0.0012f, w + 0.0024f, infoH + 0.0024f, 45, 50, 62, 255);
				drawRectTL(x, infoY, w, infoH, 9, 10, 13, std::min(255, bgA + 10));
				drawRectTL(x, infoY, 0.0028f, infoH, ar, ag, ab, 230);

				float textY = infoY + padTop;
				for (const auto& line : descLines)
				{
					drawText(line, x + 0.008f, textY, 0.245f, 212, 218, 228, 255, 0);
					textY += lineH;
				}
				if (!sel.hint.empty())
				{
					drawText(sel.hint, x + 0.008f, textY + 0.001f, 0.225f, atr, atg, atb, 240, 0);
				}

				if (sel.hasCombinedColor)
				{
					const float swW = 0.022f;
					const float swH = std::min(0.030f, infoH - 0.012f);
					const float swX = x + w - swW - 0.008f;
					const float swY = infoY + (infoH - swH) * 0.5f;
					drawRectTL(swX - 0.0010f, swY - 0.0012f, swW + 0.0020f, swH + 0.0024f, 70, 78, 94, 255);
					drawRectTL(swX, swY, swW, swH, sel.ccr, sel.ccg, sel.ccb, 255);
				}
			}
		}
	}
}

namespace ui_menu
{
	bool isOpen() { return g_st.open; }

	void onKeyMessage(DWORD key, WORD /*repeats*/, BYTE /*scanCode*/, BOOL /*isExtended*/, BOOL /*isWithAlt*/, BOOL wasDownBefore, BOOL isUpNow)
	{
		if (key >= 256) return;
		auto& k = g_keys[key];
		if (isUpNow)
		{
			k.down = false;
		}
		else if (!wasDownBefore)
		{
			k.down        = true;
			k.justPressed = true;
			k.pressedAt   = GetTickCount64();
			k.lastRepeat  = k.pressedAt;
		}
	}

	void tick()
	{
		static bool s_inited = false;
		if (!s_inited)
		{
			s_inited = true;
			g_st.stepSize = Config::get().stepDefault;
			syncThemePresetIdx();
		}

		// Keep time and weather locked every frame when enabled
		if (g_st.clockFrozen)
		{
			TIME::PAUSE_CLOCK(TRUE);
			TIME::SET_CLOCK_TIME(g_st.frozenHour, g_st.frozenMinute, 0);
		}
		if (g_st.weatherLocked && !g_st.lockedWeather.empty())
		{
			if (currentWeatherLabel() != g_st.lockedWeather)
				GAMEPLAY::SET_WEATHER_TYPE_NOW_PERSIST((char*)g_st.lockedWeather.c_str());
		}

		// Flush debounced cycle reload
		if (g_st.cycleReloadPending && GetTickCount64() >= g_st.cycleReloadAt)
		{
			g_st.cycleReloadPending = false;
			tc_engine::requestFullCycleReload();
		}

		// Toggle menu key
		if (g_st.kbMode == KbMode::None && consumeKey(Config::get().toggleKey))
		{
			g_st.open = !g_st.open;
			if (g_st.open)
				clearJustPressed();
			AUDIO::PLAY_SOUND_FRONTEND(-1,
				(char*)(g_st.open ? "SELECT" : "BACK"),
				(char*)"HUD_FRONTEND_DEFAULT_SOUNDSET", FALSE);
		}

		pollKeyboardInput();

		// Status toast
		if (!g_st.statusText.empty() && GetTickCount64() < g_st.statusUntil)
		{
			const auto& cfg = Config::get();
			const bool darkAccent = (0.299f * cfg.accentR + 0.587f * cfg.accentG + 0.114f * cfg.accentB) < 90.0f;
			drawRectTL(0.36f, 0.02f, 0.28f, 0.032f, 11, 12, 15, 238);
			drawRectTL(0.36f, 0.02f, 0.0028f, 0.032f, cfg.accentR, cfg.accentG, cfg.accentB, 255);
			drawText(g_st.statusText, 0.37f, 0.025f, 0.31f,
				darkAccent ? 235 : cfg.accentR,
				darkAccent ? 240 : cfg.accentG,
				darkAccent ? 248 : cfg.accentB, 255, 0);
		}

		if (!g_st.open)
		{
			clearJustPressed(Config::get().toggleKey);
			return;
		}

		// Disable conflicting frontend/combat actions while menu is open
		CONTROLS::DISABLE_CONTROL_ACTION(2, 27, TRUE);  // Phone
		CONTROLS::DISABLE_CONTROL_ACTION(2, 19, TRUE);  // Character wheel
		CONTROLS::DISABLE_CONTROL_ACTION(2, 172, TRUE); // Frontend Up
		CONTROLS::DISABLE_CONTROL_ACTION(2, 173, TRUE); // Frontend Down
		CONTROLS::DISABLE_CONTROL_ACTION(2, 174, TRUE); // Frontend Left
		CONTROLS::DISABLE_CONTROL_ACTION(2, 175, TRUE); // Frontend Right
		CONTROLS::DISABLE_CONTROL_ACTION(2, 176, TRUE); // Frontend Accept
		CONTROLS::DISABLE_CONTROL_ACTION(2, 177, TRUE); // Frontend Cancel

		std::string title, subtitle;
		std::vector<RowItem> items;
		buildRows(title, subtitle, items);

		if (g_st.kbMode != KbMode::None)
		{
			clearJustPressed();
		}
		else
		{
			handleInput(items);
			if (!g_st.open) return;
			buildRows(title, subtitle, items);
		}

		drawMenu(title, subtitle, items);
	}
}
