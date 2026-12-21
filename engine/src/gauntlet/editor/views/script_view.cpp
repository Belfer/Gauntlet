#include "gauntlet/editor/views/script_view.hpp"
#include "gauntlet/editor/core/toolbar.hpp"

#include <gauntlet/engine/core/macros.hpp>
#include <gauntlet/engine/core/data.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/modules/script.hpp>
#include <gauntlet/engine/modules/script_debug.hpp>

#include <imgui.h>
#include <imgui_internal.h>
#include <IconsFontAwesome5.h>
#include <imwren/imwren.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <utility>
#include <vector>

// The script editor and debugger are ImWren's (engine/extern/ImWren): its documents draw the
// code with the breakpoint gutter, markers and values on hover, and its session keeps the
// breakpoints and draws the debug panel. This file is the editor's side: the tabs, loading and
// saving, files changed on disk, the text size and the settings kept between runs.

namespace fs = std::filesystem;

namespace
{
	struct Doc
	{
		std::unique_ptr<ImWren::Document> doc{};
		String path{};  // absolute, '/' separators
		String name{};  // file name, shown on the tab
		bool readOnly = false;
		fs::file_time_type stamp{};
		bool changedOnDisk = false;
		bool focus = false;
		bool crlf = false;         // saved back with the line endings it had
		bool finalNewline = false; // and with (or without) its last newline
	};

	struct State
	{
		std::unique_ptr<ImWren::Session> session{};
		std::vector<std::unique_ptr<Doc>> docs{};
		i32 activeDoc = -1;
		bool editorFocused = false;
		f32 fontSize = 14.0f; // the code font, in pixels before the UI scale
		double lastDiskCheck = 0;
		i32 closeDoc = -1;
		bool openCloseModal = false;
		bool focusDebug = false;
		bool focusEditor = false;
		bool focusEditorLast = false; // after the debug panel took focus, so the code shows too
		bool showEditor = false; // Open() asks for the panel
		bool stopPlaying = false; // the debug panel's Stop: leave play mode next frame
		bool loading = false;     // settings are being read back: don't write them meanwhile
	};

	State& S()
	{
		static State s;
		return s;
	}

	ImWren::Session& Session()
	{
		return *S().session;
	}

	// ---- Small helpers ------------------------------------------------------------------------

	String Lower(String s)
	{
		std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
		return s;
	}

	String ExtOf(const String& path)
	{
		return Lower(fs::path(path).extension().string());
	}

	String Norm(const String& path)
	{
		return ScriptDebug::NormalizePath(path);
	}

	bool IsWren(const String& path)
	{
		return ExtOf(path) == ".wren";
	}

	// The engine's own script API is shown read-only.
	bool IsEngineModule(const String& path)
	{
		static const String root = Norm(File::GetEngineDir() + "/wren/");
		return path.rfind(root, 0) == 0;
	}

	ImFont* MonoFont() { return Toolbar::GetMonoFont(); }
	ImFont* BoldFont() { return Toolbar::GetBoldFont(); }

	void Banner(ImU32 color, const char* icon, const String& text)
	{
		ImDrawList* draw = ImGui::GetWindowDrawList();
		const ImVec2 p = ImGui::GetCursorScreenPos();
		const float w = ImGui::GetContentRegionAvail().x;
		const float h = ImGui::GetFrameHeight() + 6;
		draw->AddRectFilled(p, ImVec2(p.x + w, p.y + h), color, 5.0f);
		ImGui::SetCursorScreenPos(ImVec2(p.x + 8, p.y + 3));
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(icon);
		ImGui::SameLine();
		ImGui::PushTextWrapPos(p.x + w - 8);
		ImGui::TextUnformatted(text.c_str());
		ImGui::PopTextWrapPos();
	}

	// The first time a panel opens it takes another panel's place: a tab next to it when that
	// one is docked, else the same spot on top of it. After that it stays where it is left.
	void PlaceFirstTimeOver(const char* other, ImVec2 size)
	{
		ImGuiWindow* w = ImGui::FindWindowByName(other);
		if (w == nullptr)
		{
			ImGui::SetNextWindowSize(size, ImGuiCond_FirstUseEver);
			return;
		}
		if (w->DockId != 0)
			ImGui::SetNextWindowDockID(w->DockId, ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowPos(w->Pos, ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(w->Size, ImGuiCond_FirstUseEver);
	}

	void SaveSettings();

	void SetFontSize(f32 size)
	{
		S().fontSize = std::clamp(std::round(size), 8.0f, 40.0f);
		SaveSettings();
	}

	// ---- Documents ----------------------------------------------------------------------------

	bool Dirty(const Doc& d)
	{
		return d.doc->IsDirty();
	}

	TextEditor& Editor(Doc& d)
	{
		return d.doc->Editor();
	}

	// Files are read and written as bytes, so saving changes only what was edited.
	String ReadDocText(Doc& d)
	{
		std::ifstream file(fs::path(d.path), std::ios::binary);
		String raw((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
		d.crlf = raw.find("\r\n") != String::npos;
		d.finalNewline = !raw.empty() && raw.back() == '\n';
		raw.erase(std::remove(raw.begin(), raw.end(), '\r'), raw.end());
		return raw;
	}

	bool WriteDocText(Doc& d)
	{
		String text = d.doc->GetText();
		if (!d.finalNewline && !text.empty() && text.back() == '\n') // GetText ends every line
			text.pop_back();
		if (d.crlf)
		{
			String out;
			out.reserve(text.size() + text.size() / 32);
			for (char c : text)
			{
				if (c == '\n')
					out += '\r';
				out += c;
			}
			text.swap(out);
		}
		std::ofstream file(fs::path(d.path), std::ios::binary | std::ios::trunc);
		if (!file.is_open())
			return false;
		file.write(text.data(), (std::streamsize)text.size());
		return file.good();
	}

	Doc* Active()
	{
		auto& s = S();
		return s.activeDoc >= 0 && s.activeDoc < (i32)s.docs.size() ? s.docs[s.activeDoc].get() : nullptr;
	}

	Doc* FindDoc(const String& path)
	{
		for (auto& d : S().docs)
			if (d->path == path)
				return d.get();
		return nullptr;
	}

	// ImWren colours Wren; the engine's other text files borrow a language that fits.
	void SetupLanguage(Doc& d)
	{
		const String e = ExtOf(d.path);
		if (e == ".shader")
			Editor(d).SetLanguage(TextEditor::LookupLanguageByExtension(".glsl"));
		else if (e == ".scene" || e == ".gameobject" || e == ".material" || e == ".project")
			Editor(d).SetLanguage(TextEditor::LookupLanguageByExtension(".json"));
	}

	Doc* OpenDoc(const String& file, i32 line)
	{
		auto& s = S();
		const String path = Norm(file);
		if (Doc* d = FindDoc(path))
		{
			d->focus = true;
			d->doc->GoTo(line);
			return d;
		}

		std::error_code ec{};
		if (!fs::exists(fs::path(path), ec) || fs::is_directory(fs::path(path), ec))
		{
			GAUNTLET_LOGW("Cannot open {}", file);
			return nullptr;
		}
		auto doc = std::make_unique<Doc>();
		doc->path = path;
		doc->name = fs::path(path).filename().string();
		doc->readOnly = IsEngineModule(path);
		doc->doc = std::make_unique<ImWren::Document>(Session(), path);
		SetupLanguage(*doc);
		doc->doc->SetText(ReadDocText(*doc));
		doc->doc->SetReadOnly(doc->readOnly);
		doc->stamp = fs::last_write_time(fs::path(path), ec);
		doc->focus = true;
		doc->doc->GoTo(line);
		s.docs.push_back(std::move(doc));
		SaveSettings();
		return s.docs.back().get();
	}

	// Saving a script outside play mode reloads the scripts, so the change runs straight away.
	bool SaveDoc(Doc& d)
	{
		if (d.readOnly)
			return true;
		if (!WriteDocText(d))
		{
			GAUNTLET_LOGE("Could not save {}", d.path);
			return false;
		}
		std::error_code ec{};
		d.doc->MarkSaved();
		d.stamp = fs::last_write_time(fs::path(d.path), ec);
		d.changedOnDisk = false;

		if (IsWren(d.path))
		{
			if (Toolbar::IsPlaying())
				GAUNTLET_LOGI("Saved {}. Stop and play again to run the change.", d.name);
			else
				Toolbar::ReloadScene();
		}
		return true;
	}

	void CloseDocNow(i32 i)
	{
		auto& s = S();
		if (i < 0 || i >= (i32)s.docs.size())
			return;
		s.docs.erase(s.docs.begin() + i); // the session keeps the closed file's breakpoints
		if (s.activeDoc >= (i32)s.docs.size())
			s.activeDoc = (i32)s.docs.size() - 1;
		SaveSettings();
	}

	void RequestCloseDoc(i32 i)
	{
		auto& s = S();
		if (i < 0 || i >= (i32)s.docs.size())
			return;
		if (Dirty(*s.docs[i]))
		{
			s.closeDoc = i;
			s.openCloseModal = true;
		}
		else
			CloseDocNow(i);
	}

	void CheckDisk()
	{
		auto& s = S();
		const double now = ImGui::GetTime();
		if (now - s.lastDiskCheck < 1.0)
			return;
		s.lastDiskCheck = now;
		for (auto& d : s.docs)
		{
			std::error_code ec{};
			const auto stamp = fs::last_write_time(fs::path(d->path), ec);
			if (ec || stamp == d->stamp)
				continue;
			d->stamp = stamp;
			if (Dirty(*d))
				d->changedOnDisk = true;
			else
			{
				// Changed by another program and not edited here: follow it
				const auto cursor = Editor(*d).GetMainCursorPosition();
				d->doc->SetText(ReadDocText(*d));
				Editor(*d).SetCursor(cursor);
			}
		}
	}

	// The script errors, marked in the files they happened in
	void UpdateErrors()
	{
		std::vector<ImWren::Error> errors;
		for (const auto& e : ScriptDebug::Errors())
			errors.push_back({ e.path, e.line, e.message });
		Session().SetErrors(errors);
	}

	// ---- Settings -----------------------------------------------------------------------------

	void SaveSettings()
	{
		auto& s = S();
		if (s.loading || !s.session)
			return;
		String open;
		for (auto& d : s.docs)
			open += d->path + "\n";
		Data::SetString("Script Open Files", open, DataTarget::EDITOR);

		String bps;
		for (const auto& b : Session().Breakpoints())
			for (i32 line : b.second)
				bps += b.first + "|" + std::to_string(line) + "\n";
		Data::SetString("Script Breakpoints", bps, DataTarget::EDITOR);
		Data::SetBool("Script Break On Error", Session().BreakOnError(), DataTarget::EDITOR);
		Data::SetFloat("Script Font Size", s.fontSize, DataTarget::EDITOR);
	}

	void LoadSettings()
	{
		auto& s = S();
		s.loading = true;
		s.fontSize = Data::GetFloat("Script Font Size", 14.0f, DataTarget::EDITOR);
		Session().SetBreakOnError(Data::GetBool("Script Break On Error", true, DataTarget::EDITOR));

		std::map<std::string, std::set<int>> breakpoints;
		std::istringstream bps(Data::GetString("Script Breakpoints", "", DataTarget::EDITOR));
		String entry;
		while (std::getline(bps, entry))
		{
			const auto bar = entry.rfind('|');
			if (bar == String::npos)
				continue;
			const i32 line = std::atoi(entry.c_str() + bar + 1);
			if (line > 0)
				breakpoints[entry.substr(0, bar)].insert(line);
		}
		Session().SetBreakpoints(breakpoints);

		std::istringstream open(Data::GetString("Script Open Files", "", DataTarget::EDITOR));
		while (std::getline(open, entry))
		{
			std::error_code ec{};
			if (!entry.empty() && fs::exists(fs::path(entry), ec))
				OpenDoc(entry, -1);
		}
		s.loading = false;
	}

	// ---- Editor -------------------------------------------------------------------------------

	void EditorBody(Doc& d)
	{
		auto& s = S();

		// The script's error, if it is in this file
		for (const auto& e : ScriptDebug::Errors())
		{
			if (e.path.empty() || e.path != d.path || e.line <= 0)
				continue;
			char text[1024];
			std::snprintf(text, sizeof(text), "Line %d: %s", e.line, e.message.c_str());
			Banner(IM_COL32(150, 40, 40, 140), ICON_FA_TIMES_CIRCLE, text);
			ImGui::SameLine();
			if (ImGui::SmallButton("Go to"))
				d.doc->GoTo(e.line);
			break;
		}
		if (d.changedOnDisk)
		{
			Banner(IM_COL32(160, 120, 30, 120), ICON_FA_EXCLAMATION_TRIANGLE, "This file changed on disk.");
			ImGui::SameLine();
			if (ImGui::SmallButton("Reload it"))
			{
				d.doc->SetText(ReadDocText(d));
				d.changedOnDisk = false;
			}
			ImGui::SameLine();
			if (ImGui::SmallButton("Keep mine"))
				d.changedOnDisk = false;
		}
		if (d.readOnly)
			Banner(IM_COL32(40, 110, 140, 110), ICON_FA_LOCK, "The engine's script API, opened read-only.");

		// The code at the chosen text size (the session's mono font would reset it to the font's own)
		const float statusH = ImGui::GetFrameHeightWithSpacing() + 2;
		ImGui::PushFont(MonoFont(), s.fontSize);
		ImFont* mono = std::exchange(Session().style.monoFont, nullptr);
		d.doc->Render("##text", ImVec2(0, -statusH));
		Session().style.monoFont = mono;
		ImGui::PopFont();

		// Ctrl+wheel over the code zooms it, instead of scrolling
		const ImGuiIO& io = ImGui::GetIO();
		if (io.KeyCtrl && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem))
		{
			ImGui::SetKeyOwner(ImGuiKey_MouseWheelY, ImGui::GetID("##zoom"));
			if (io.MouseWheel != 0.0f)
				SetFontSize(s.fontSize + (io.MouseWheel > 0.0f ? 1.0f : -1.0f));
		}

		const auto pos = Editor(d).GetMainCursorPosition();
		ImGui::AlignTextToFramePadding();
		ImGui::TextDisabled("Ln %d, Col %d    %s%s", (i32)pos.line + 1, (i32)pos.index + 1, Editor(d).GetLanguageName().c_str(),
			d.readOnly ? "    read-only" : Dirty(d) ? "    unsaved" : "");

		// Text size, bottom right
		char size[16];
		std::snprintf(size, sizeof(size), "%.0f px", s.fontSize);
		const ImGuiStyle& style = ImGui::GetStyle();
		const float buttonW = ImGui::GetFrameHeight();
		const float sizeW = ImGui::CalcTextSize("00 px").x;
		ImGui::SameLine(ImGui::GetContentRegionMax().x - buttonW * 2 - sizeW - style.ItemSpacing.x * 2);
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
		if (ImGui::Button(ICON_FA_MINUS "##smaller", ImVec2(buttonW, 0)))
			SetFontSize(s.fontSize - 1.0f);
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
			ImGui::SetTooltip("Smaller text (Ctrl+-)");
		ImGui::SameLine();
		ImGui::SetNextItemWidth(sizeW);
		if (ImGui::Selectable(size, false, ImGuiSelectableFlags_None, ImVec2(sizeW, 0)))
			SetFontSize(14.0f);
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
			ImGui::SetTooltip("Text size. Click to reset (Ctrl+0)");
		ImGui::SameLine();
		if (ImGui::Button(ICON_FA_PLUS "##bigger", ImVec2(buttonW, 0)))
			SetFontSize(s.fontSize + 1.0f);
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
			ImGui::SetTooltip("Bigger text (Ctrl+=, Ctrl+wheel)");
		ImGui::PopStyleColor();
	}

	void CloseModal()
	{
		auto& s = S();
		if (s.openCloseModal)
		{
			ImGui::OpenPopup("Unsaved changes##script");
			s.openCloseModal = false;
		}
		if (ImGui::BeginPopupModal("Unsaved changes##script", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
		{
			const bool valid = s.closeDoc >= 0 && s.closeDoc < (i32)s.docs.size();
			ImGui::Text("Save changes to %s?", valid ? s.docs[s.closeDoc]->name.c_str() : "the file");
			ImGui::Spacing();
			if (ImGui::Button("Save", ImVec2(90, 0)))
			{
				if (valid && SaveDoc(*s.docs[s.closeDoc]))
					CloseDocNow(s.closeDoc);
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button("Don't save", ImVec2(90, 0)))
			{
				if (valid)
					CloseDocNow(s.closeDoc);
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button("Cancel", ImVec2(90, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
				ImGui::CloseCurrentPopup();
			ImGui::EndPopup();
		}
	}
}

void ScriptView::Initialize()
{
	Data::Declare<float>("Script Font Size", 14.0f, DataTarget::EDITOR, "The script editor's text size (Ctrl + mouse wheel).");
	Data::Declare<bool>("Script Break On Error", true, DataTarget::EDITOR, "Whether a script error pauses the game in the debugger.");
	Data::Declare<String>("Script Breakpoints", "", DataTarget::EDITOR, "The debugger's breakpoints, one file|line per line.");
	Data::Declare<String>("Script Open Files", "", DataTarget::EDITOR, "The scripts open in the script editor.");

	auto& s = S();
	// The engine's classes are coloured like Wren's own
	ImWren::AddClassNames({ "Time", "Log", "Data", "Input", "Key", "MouseButton", "Screen", "Math", "Vec2", "Vec3", "Vec4",
		"Quat", "Mat4", "Color", "Physics", "CollisionFlags", "Audio", "Graphics", "UI", "Particles",
		"Entity", "Scene", "GameObject", "Transform", "MeshFilter", "MeshRenderer", "Animator",
		"Camera", "Light", "LightSource", "Collider", "Rigidbody", "CharacterController", "Attributes",
		"AudioSource", "AudioListener", "Spline", "Game" });
	s.session = std::make_unique<ImWren::Session>(ScriptDebug::Get());
	ImWren::Session& session = *s.session;

	ImWren::Style& style = session.style;
	style.icons.resume = ICON_FA_PLAY;
	style.icons.pause = ICON_FA_PAUSE;
	style.icons.stepOver = ICON_FA_REDO;
	style.icons.stepInto = ICON_FA_ARROW_DOWN;
	style.icons.stepOut = ICON_FA_ARROW_UP;
	style.icons.stop = ICON_FA_STOP;
	style.icons.remove = ICON_FA_TIMES;

	// The call stack, the breakpoint list and a pause all show their file here
	session.openFile = [](const std::string& file, int line)
	{
		if (OpenDoc(file, line) != nullptr)
			S().showEditor = true;
	};
	session.onChanged = [] { SaveSettings(); };
	// The panel's Stop drops the paused call; the game stops with it, as Shift+F5 does
	ScriptDebug::Get().onStop = [] { S().stopPlaying = true; };

	LoadSettings();
}

void ScriptView::Shutdown()
{
	auto& s = S();
	SaveSettings();
	ScriptDebug::Get().onStop = nullptr;
	s.docs.clear();
	s.session.reset();
}

void ScriptView::Open(const String& path, i32 line)
{
	if (OpenDoc(path, line) != nullptr)
	{
		S().focusEditor = true;
		S().showEditor = true;
	}
}

bool ScriptView::HasUnsavedChanges()
{
	return UnsavedCount() > 0;
}

int ScriptView::UnsavedCount()
{
	int count = 0;
	for (auto& d : S().docs)
		if (Dirty(*d))
			++count;
	return count;
}

bool ScriptView::SaveAll()
{
	bool ok = true;
	for (auto& d : S().docs)
		if (Dirty(*d) && !SaveDoc(*d))
			ok = false;
	return ok;
}

void ScriptView::Update(bool& showEditor, bool& showDebugger)
{
	auto& s = S();
	ImWren::Session& session = Session();
	session.style.monoFont = MonoFont();
	session.style.boldFont = BoldFont();
	session.running = Toolbar::IsPlaying() && !Script::HasError();

	if (s.stopPlaying)
	{
		s.stopPlaying = false;
		Toolbar::StopPlaying();
	}

	UpdateErrors();
	// Each time the debugger stops, the session shows the line; bring both panels up
	if (session.Update())
	{
		showDebugger = true;
		showEditor = true;
		s.focusDebug = true;
		s.focusEditorLast = true;
	}
	if (s.showEditor)
	{
		showEditor = true;
		s.showEditor = false;
	}
	CheckDisk();

	// Debugger keys, as in most IDEs. F5 and Shift+F5 also play and stop the game (Toolbar).
	ImWren::Debugger& dbg = ScriptDebug::Get();
	const ImGuiIO& io = ImGui::GetIO();
	if (ScriptDebug::IsPaused())
	{
		if (ImGui::IsKeyPressed(ImGuiKey_F5, false) && io.KeyShift) Toolbar::StopPlaying();
		else if (ImGui::IsKeyPressed(ImGuiKey_F5, false)) dbg.Command(ImWren::Step::Continue);
		else if (ImGui::IsKeyPressed(ImGuiKey_F10, false)) dbg.Command(ImWren::Step::Over);
		else if (ImGui::IsKeyPressed(ImGuiKey_F11, false) && io.KeyShift) dbg.Command(ImWren::Step::Out);
		else if (ImGui::IsKeyPressed(ImGuiKey_F11, false)) dbg.Command(ImWren::Step::Into);
	}
	else if (ImGui::IsKeyPressed(ImGuiKey_Pause, false) && session.running)
		dbg.Command(ImWren::Step::Pause);

	if (s.editorFocused)
	{
		if (ImGui::IsKeyPressed(ImGuiKey_F9, false))
			if (Doc* d = Active())
				session.ToggleBreakpointAtCursor(*d->doc);
		if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false))
			if (Doc* d = Active())
				SaveDoc(*d);
		if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_W, false))
			RequestCloseDoc(s.activeDoc);
		if (io.KeyCtrl && (ImGui::IsKeyPressed(ImGuiKey_Equal) || ImGui::IsKeyPressed(ImGuiKey_KeypadAdd)))
			SetFontSize(s.fontSize + 1.0f);
		if (io.KeyCtrl && (ImGui::IsKeyPressed(ImGuiKey_Minus) || ImGui::IsKeyPressed(ImGuiKey_KeypadSubtract)))
			SetFontSize(s.fontSize - 1.0f);
		if (io.KeyCtrl && (ImGui::IsKeyPressed(ImGuiKey_0, false) || ImGui::IsKeyPressed(ImGuiKey_Keypad0, false)))
			SetFontSize(14.0f);
	}
}

void ScriptView::Present(bool& show)
{
	auto& s = S();
	PlaceFirstTimeOver("###Scene", ImVec2(900, 600));
	if (s.focusEditor)
	{
		ImGui::SetNextWindowFocus();
		s.focusEditor = false;
	}
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4, 4));
	const bool open = ImGui::Begin(ICON_FA_CODE "  Script Editor###ScriptEditor", &show, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar);
	ImGui::PopStyleVar();
	s.editorFocused = open && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
	if (!open)
	{
		ImGui::End();
		return;
	}

	if (s.docs.empty())
	{
		const ImVec2 avail = ImGui::GetContentRegionAvail();
		const char* lines[] = { "No script open.", "Double-click a .wren file in Assets to edit it." };
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + avail.y * 0.4f);
		for (auto line : lines)
		{
			ImGui::SetCursorPosX((avail.x - ImGui::CalcTextSize(line).x) * 0.5f);
			ImGui::TextDisabled("%s", line);
		}
		ImGui::End();
		return;
	}

	if (ImGui::BeginTabBar("##docs", ImGuiTabBarFlags_Reorderable | ImGuiTabBarFlags_AutoSelectNewTabs | ImGuiTabBarFlags_FittingPolicyScroll))
	{
		i32 closeIndex = -1;
		for (i32 i = 0; i < (i32)s.docs.size(); ++i)
		{
			Doc& d = *s.docs[i];
			ImGuiTabItemFlags flags = Dirty(d) ? ImGuiTabItemFlags_UnsavedDocument : 0;
			if (d.focus)
			{
				flags |= ImGuiTabItemFlags_SetSelected;
				d.focus = false;
			}
			bool keep = true;
			const String label = String(d.readOnly ? ICON_FA_LOCK " " : "") + d.name + "###" + d.path;
			const bool selected = ImGui::BeginTabItem(label.c_str(), &keep, flags);
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
				ImGui::SetTooltip("%s%s", d.path.c_str(), d.readOnly ? "\n(read-only)" : "");
			if (ImGui::BeginPopupContextItem())
			{
				if (ImGui::MenuItem("Save", "Ctrl+S", false, !d.readOnly)) SaveDoc(d);
				if (ImGui::MenuItem("Close", "Ctrl+W")) closeIndex = i;
				if (ImGui::MenuItem("Copy path")) ImGui::SetClipboardText(d.path.c_str());
				ImGui::EndPopup();
			}
			if (selected)
			{
				s.activeDoc = i;
				EditorBody(d);
				ImGui::EndTabItem();
			}
			if (!keep)
				closeIndex = i;
		}
		ImGui::EndTabBar();
		if (closeIndex >= 0)
			RequestCloseDoc(closeIndex);
	}
	CloseModal();
	ImGui::End();
}

void ScriptView::PresentDebugger(bool& show)
{
	auto& s = S();
	PlaceFirstTimeOver("###Console", ImVec2(800, 320));
	if (s.focusDebug)
	{
		ImGui::SetNextWindowFocus();
		s.focusDebug = false;
	}
	const bool open = ImGui::Begin(ICON_FA_BUG "  Debugger###Debugger", &show, ImGuiWindowFlags_NoCollapse);
	if (open)
	{
		if (!Toolbar::IsPlaying() && !ScriptDebug::IsPaused())
			ImGui::TextDisabled("Press Play to run the game. Click left of a line number (or press F9) for a breakpoint.");
		Session().DrawDebugPanel();
	}
	ImGui::End();

	// A pause brings up both panels: the debugger first, then the code (each in its own dock)
	if (s.focusEditorLast)
	{
		s.focusEditorLast = false;
		ImGui::SetWindowFocus("###ScriptEditor");
	}
}
