#include "gauntlet/editor/views/script_view.hpp"
#include "gauntlet/editor/core/toolbar.hpp"
#include "wren_language.hpp"

#include <gauntlet/engine/core/macros.hpp>
#include <gauntlet/engine/core/data.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/modules/script.hpp>
#include <gauntlet/engine/modules/script_debug.hpp>
#include <gauntlet/framework/gameobject.hpp>
#include <gauntlet/runtime/runtime.hpp>

#include <imgui.h>
#include <imgui_internal.h>
#include <IconsFontAwesome5.h>
#include <TextEditor.h>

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
#include <vector>

// Ported from the Kaleido studio (GALectures, Source/Studio.cpp): documents, breakpoints, the
// editor panel and the debug panel.

namespace fs = std::filesystem;

namespace
{
	struct Doc
	{
		String path{};  // absolute, '/' separators
		String name{};  // file name, shown on the tab
		TextEditor editor{};
		size_t savedUndo = 0;
		bool readOnly = false;
		fs::file_time_type stamp{};
		bool changedOnDisk = false;
		bool focus = false;
		bool crlf = false;         // saved back with the line endings it had
		bool finalNewline = false; // and with (or without) its last newline
	};

	struct State
	{
		std::vector<std::unique_ptr<Doc>> docs{};
		i32 activeDoc = -1;
		bool editorFocused = false;
		f32 fontSize = 14.0f; // the code font, in pixels before the UI scale
		String errorSignature{};
		double lastDiskCheck = 0;
		i32 closeDoc = -1;
		bool openCloseModal = false;

		// Debugger
		std::map<String, std::set<i32>> breakpoints{}; // file -> 1-based lines
		String breakpointSignature{};
		bool breakOnError = true;
		u32 pauseCount = 0;
		i32 debugFrame = 0;   // the call stack frame being looked at
		String pausedPath{};  // where that frame is
		i32 pausedLine = 0;
		bool focusDebug = false;
		bool focusEditor = false;
		bool showEditor = false; // Open() asks for the panel
	};

	State& S()
	{
		static State s;
		return s;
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
		static const String root = Norm(String(GAUNTLET_PATH) + "/wren/");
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
	void SyncBreakpoints();

	void SetFontSize(f32 size)
	{
		S().fontSize = std::clamp(std::round(size), 8.0f, 40.0f);
		SaveSettings();
	}
	void BreakpointGutter(Doc& d, TextEditor::Decorator& dec);

	// ---- Documents ----------------------------------------------------------------------------

	bool Dirty(const Doc& d)
	{
		return !d.readOnly && d.editor.GetUndoIndex() != d.savedUndo;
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
		String text = d.editor.GetText();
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

	void SetupEditor(Doc& d)
	{
		const String e = ExtOf(d.path);
		if (e == ".wren")
			d.editor.SetLanguage(WrenLanguage::Get());
		else if (e == ".shader")
			d.editor.SetLanguage(TextEditor::LookupLanguageByExtension(".glsl"));
		else if (e == ".scene" || e == ".gameobject" || e == ".material")
			d.editor.SetLanguage(TextEditor::LookupLanguageByExtension(".json"));
		else
			d.editor.SetLanguage(TextEditor::LookupLanguageByExtension(e));

		TextEditor::Palette p = TextEditor::GetDarkPalette();
		auto set = [&p](TextEditor::Color c, ImU32 v) { p[(size_t)c] = v; };
		// Colours are ABGR
		set(TextEditor::Color::text, 0xFFEBDED6);
		set(TextEditor::Color::keyword, 0xFFDDC458);
		set(TextEditor::Color::declaration, 0xFFEA92C7);
		set(TextEditor::Color::identifier, 0xFF6BCBFF);
		set(TextEditor::Color::number, 0xFF6C8CF7);
		set(TextEditor::Color::string, 0xFF8DE8C3);
		set(TextEditor::Color::punctuation, 0xFFB8A79A);
		set(TextEditor::Color::comment, 0xFF907A6B);
		set(TextEditor::Color::background, ImGui::ColorConvertFloat4ToU32(ImGui::GetStyle().Colors[ImGuiCol_WindowBg]));
		set(TextEditor::Color::lineNumber, 0xFF6E625A);
		set(TextEditor::Color::currentLineNumber, 0xFFDDC458);
		set(TextEditor::Color::currentLineHighlight, 0x14FFFFFF);
		set(TextEditor::Color::currentLineHighlightBorder, 0x00000000);
		set(TextEditor::Color::selection, 0x66A2842A);
		set(TextEditor::Color::cursor, 0xFFDDC458);
		d.editor.SetPalette(p);
		d.editor.SetTabSize(4);
		d.editor.SetShowWhitespacesEnabled(false);
		d.editor.SetReadOnlyEnabled(d.readOnly);
		// A margin for breakpoints (and the arrow at the paused line)
		if (e == ".wren")
		{
			Doc* doc = &d;
			d.editor.SetLineDecorator(2, [doc](TextEditor::Decorator& dec) { BreakpointGutter(*doc, dec); });
		}
	}

	void ApplyMarkers(Doc& d)
	{
		auto& s = S();
		d.editor.ClearMarkers();
		for (const auto& e : ScriptDebug::Errors())
			if (e.line > 0 && !e.path.empty() && e.path == d.path)
				d.editor.AddMarker((size_t)(e.line - 1), 0x705050F0, 0x302828C8, e.message, e.message);
		if (s.pausedLine > 0 && s.pausedPath == d.path)
		{
			const String why = ScriptDebug::AtError() ? ScriptDebug::Reason() : "";
			d.editor.AddMarker((size_t)(s.pausedLine - 1), 0x5000C8FF, 0x3000C8FF, why, why);
		}
	}

	void ApplyBreakpoints(Doc& d)
	{
		auto it = S().breakpoints.find(d.path);
		if (it != S().breakpoints.end())
			for (i32 line : it->second)
				d.editor.SetUserData((size_t)(line - 1), (void*)1);
	}

	void GoToLine(Doc& d, i32 line)
	{
		if (line <= 0)
			return;
		d.editor.SetCursor(TextEditor::DocPos((size_t)(line - 1), 0));
		d.editor.ScrollToLine((size_t)(line - 1));
	}

	Doc* OpenDoc(const String& file, i32 line)
	{
		auto& s = S();
		const String path = Norm(file);
		if (Doc* d = FindDoc(path))
		{
			d->focus = true;
			GoToLine(*d, line);
			d->editor.SetFocus();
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
		SetupEditor(*doc);
		doc->editor.SetText(ReadDocText(*doc));
		ApplyBreakpoints(*doc);
		doc->savedUndo = doc->editor.GetUndoIndex();
		doc->stamp = fs::last_write_time(fs::path(path), ec);
		doc->focus = true;
		GoToLine(*doc, line);
		doc->editor.SetFocus();
		ApplyMarkers(*doc);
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
		d.savedUndo = d.editor.GetUndoIndex();
		d.stamp = fs::last_write_time(fs::path(d.path), ec);
		d.changedOnDisk = false;

		if (IsWren(d.path))
		{
			if (Toolbar::IsPlaying())
			{
				GAUNTLET_LOGI("Saved {}. Stop and play again to run the change.", d.name);
			}
			else
			{
				SyncBreakpoints();
				Toolbar::ReloadScene();
			}
		}
		return true;
	}

	void CloseDocNow(i32 i)
	{
		auto& s = S();
		if (i < 0 || i >= (i32)s.docs.size())
			return;
		SyncBreakpoints(); // the closed file keeps its breakpoints
		s.docs.erase(s.docs.begin() + i);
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
				const auto cursor = d->editor.GetMainCursorPosition();
				d->editor.SetText(ReadDocText(*d));
				d->savedUndo = d->editor.GetUndoIndex();
				d->editor.SetCursor(cursor);
				ApplyMarkers(*d);
			}
		}
	}

	void UpdateMarkers()
	{
		auto& s = S();
		String sig;
		for (const auto& e : ScriptDebug::Errors())
			sig += e.path + ":" + std::to_string(e.line) + ":" + e.message + "\n";
		s.pausedPath.clear();
		s.pausedLine = 0;
		if (ScriptDebug::IsPaused())
		{
			const auto frames = ScriptDebug::Frames();
			if (!frames.empty())
			{
				s.debugFrame = (std::max)(0, (std::min)(s.debugFrame, (i32)frames.size() - 1));
				const auto& f = frames[(size_t)s.debugFrame];
				s.pausedPath = f.path;
				s.pausedLine = f.line;
			}
			sig += "@" + s.pausedPath + ":" + std::to_string(s.pausedLine);
		}
		if (sig == s.errorSignature)
			return;
		s.errorSignature = sig;
		for (auto& d : s.docs)
			ApplyMarkers(*d);
	}

	// ---- Debugger: breakpoints and pauses -------------------------------------------------------

	// An open file keeps its breakpoints on its lines, so they move with edits
	std::set<i32> DocBreakpoints(const Doc& d)
	{
		std::set<i32> lines;
		d.editor.IterateUserData([&lines](size_t line, void* data) { if (data) lines.insert((i32)line + 1); });
		return lines;
	}

	// Hands every breakpoint (open files and closed ones) to the debugger when they change
	void SyncBreakpoints()
	{
		auto& s = S();
		for (auto& d : s.docs)
		{
			if (!IsWren(d->path))
				continue;
			auto lines = DocBreakpoints(*d);
			if (lines.empty())
				s.breakpoints.erase(d->path);
			else
				s.breakpoints[d->path] = lines;
		}
		List<std::pair<String, i32>> all;
		String sig;
		for (const auto& b : s.breakpoints)
		{
			for (i32 line : b.second)
			{
				all.push_back({ b.first, line });
				sig += b.first + ":" + std::to_string(line) + "\n";
			}
		}
		if (sig == s.breakpointSignature)
			return;
		s.breakpointSignature = sig;
		ScriptDebug::SetBreakpoints(all);
		SaveSettings();
	}

	void ToggleBreakpoint(const String& file, i32 line)
	{
		auto& s = S();
		if (line <= 0)
			return;
		const String path = Norm(file);
		if (Doc* d = FindDoc(path))
		{
			const size_t l = (size_t)(line - 1);
			d->editor.SetUserData(l, d->editor.GetUserData(l) ? nullptr : (void*)1);
		}
		else
		{
			auto& lines = s.breakpoints[path];
			if (!lines.erase(line))
				lines.insert(line);
			if (lines.empty())
				s.breakpoints.erase(path);
		}
		SyncBreakpoints();
	}

	void ToggleBreakpointAtCursor()
	{
		Doc* d = Active();
		if (d != nullptr && IsWren(d->path))
			ToggleBreakpoint(d->path, (i32)d->editor.GetMainCursorPosition().line + 1);
	}

	void ClearBreakpoints()
	{
		auto& s = S();
		for (auto& d : s.docs)
			for (i32 line : DocBreakpoints(*d))
				d->editor.SetUserData((size_t)(line - 1), nullptr);
		s.breakpoints.clear();
		SyncBreakpoints();
	}

	void SetBreakOnError(bool on)
	{
		S().breakOnError = on;
		ScriptDebug::SetBreakOnError(on);
		SaveSettings();
	}

	// The margin left of the line numbers: click to add or remove a breakpoint
	void BreakpointGutter(Doc& d, TextEditor::Decorator& dec)
	{
		auto& s = S();
		const ImVec2 p = ImGui::GetCursorScreenPos();
		const i32 line = (i32)dec.line + 1;
		ImGui::InvisibleButton("##bp", ImVec2(dec.width, dec.height));
		const bool hovered = ImGui::IsItemHovered();
		if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
			ToggleBreakpoint(d.path, line);

		ImDrawList* draw = ImGui::GetWindowDrawList();
		const ImVec2 c(std::round(p.x + dec.width * 0.5f), std::round(p.y + dec.height * 0.5f));
		const float r = std::round(dec.glyphSize.y * 0.3f);
		if (dec.userData)
			draw->AddCircleFilled(c, r, IM_COL32(229, 72, 77, 255));
		else if (hovered)
			draw->AddCircleFilled(c, r, IM_COL32(229, 72, 77, 80));
		if (line == s.pausedLine && d.path == s.pausedPath)
		{
			const float h = std::round(dec.glyphSize.y * 0.34f);
			draw->AddTriangleFilled(ImVec2(c.x - h, c.y - h), ImVec2(c.x - h, c.y + h), ImVec2(c.x + h, c.y), IM_COL32(255, 200, 0, 255));
		}
		if (hovered && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
			ImGui::SetTooltip(dec.userData ? "Remove the breakpoint (F9)" : "Add a breakpoint (F9)");
	}

	// Hovering a name while paused shows its value
	void HoverValue(Doc& d, TextEditor::PopupData& data)
	{
		const String word = d.editor.GetWord(data.pos);
		ScriptDebugVar v{};
		if (word.empty() || !ScriptDebug::Lookup(S().debugFrame, word.c_str(), v))
		{
			ImGui::CloseCurrentPopup();
			return;
		}
		ImGui::PushFont(MonoFont(), 0.0f);
		ImGui::Text("%s = %s", v.name.c_str(), v.value.c_str());
		ImGui::PopFont();
		ImGui::TextDisabled("%s", v.type.c_str());
		if (v.expandable)
		{
			i32 shown = 0;
			const auto children = ScriptDebug::Children(v.id);
			ImGui::Separator();
			ImGui::PushFont(MonoFont(), 0.0f);
			for (const auto& c : children)
			{
				if (++shown > 12)
				{
					ImGui::TextDisabled("... %d more in the Debugger", (i32)children.size() - 12);
					break;
				}
				ImGui::Text("%s = %s", c.name.c_str(), c.value.c_str());
			}
			ImGui::PopFont();
		}
	}

	// Each time the debugger stops: bring the panels up and show the line
	void CheckPause(bool& showEditor, bool& showDebugger)
	{
		auto& s = S();
		const u32 count = ScriptDebug::PauseCount();
		if (count == s.pauseCount)
			return;
		s.pauseCount = count;
		if (!ScriptDebug::IsPaused())
			return;
		s.debugFrame = 0;
		showDebugger = true;
		showEditor = true;
		s.focusDebug = true;
		s.focusEditor = true;
		const auto frames = ScriptDebug::Frames();
		if (!frames.empty() && !frames[0].path.empty())
			OpenDoc(frames[0].path, frames[0].line);
	}

	// ---- Settings -----------------------------------------------------------------------------

	void SaveSettings()
	{
		auto& s = S();
		String open;
		for (auto& d : s.docs)
			open += d->path + "\n";
		Data::SetString("Script Open Files", open, DataTarget::EDITOR);

		String bps;
		for (const auto& b : s.breakpoints)
			for (i32 line : b.second)
				bps += b.first + "|" + std::to_string(line) + "\n";
		Data::SetString("Script Breakpoints", bps, DataTarget::EDITOR);
		Data::SetBool("Script Break On Error", s.breakOnError, DataTarget::EDITOR);
		Data::SetFloat("Script Font Size", s.fontSize, DataTarget::EDITOR);
	}

	void LoadSettings()
	{
		auto& s = S();
		s.breakOnError = Data::GetBool("Script Break On Error", true, DataTarget::EDITOR);
		s.fontSize = Data::GetFloat("Script Font Size", 14.0f, DataTarget::EDITOR);
		ScriptDebug::SetBreakOnError(s.breakOnError);

		std::istringstream bps(Data::GetString("Script Breakpoints", "", DataTarget::EDITOR));
		String entry;
		while (std::getline(bps, entry))
		{
			const auto bar = entry.rfind('|');
			if (bar == String::npos)
				continue;
			const i32 line = std::atoi(entry.c_str() + bar + 1);
			if (line > 0)
				s.breakpoints[entry.substr(0, bar)].insert(line);
		}

		std::istringstream open(Data::GetString("Script Open Files", "", DataTarget::EDITOR));
		while (std::getline(open, entry))
		{
			std::error_code ec{};
			if (!entry.empty() && fs::exists(fs::path(entry), ec))
				OpenDoc(entry, -1);
		}
		SyncBreakpoints();
	}

	// ---- Debug panel --------------------------------------------------------------------------

	void VarRows(const List<ScriptDebugVar>& vars, i32 depth)
	{
		for (i32 i = 0; i < (i32)vars.size(); ++i)
		{
			const ScriptDebugVar& v = vars[(size_t)i];
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::PushID(i);
			ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAllColumns | ImGuiTreeNodeFlags_DrawLinesToNodes;
			if (!v.expandable)
				flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
			const bool open = ImGui::TreeNodeEx(v.name.c_str(), flags);
			if (ImGui::BeginPopupContextItem("##var"))
			{
				if (ImGui::MenuItem("Copy value")) ImGui::SetClipboardText(v.value.c_str());
				if (ImGui::MenuItem("Copy name")) ImGui::SetClipboardText(v.name.c_str());
				ImGui::EndPopup();
			}
			ImGui::TableNextColumn();
			ImGui::PushFont(MonoFont(), 0.0f);
			ImGui::TextUnformatted(v.value.c_str());
			ImGui::PopFont();
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) && ImGui::GetItemRectSize().x > ImGui::GetContentRegionAvail().x)
				ImGui::SetTooltip("%s", v.value.c_str());
			ImGui::TableNextColumn();
			ImGui::TextDisabled("%s", v.type.c_str());
			if (open && v.expandable)
			{
				if (depth < 24)
					VarRows(ScriptDebug::Children(v.id), depth + 1);
				ImGui::TreePop();
			}
			ImGui::PopID();
		}
	}

	void VarSection(const char* label, const char* help, const List<ScriptDebugVar>& vars, bool open)
	{
		if (vars.empty())
			return;
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		ImGui::PushFont(BoldFont(), 0.0f);
		const bool expanded = ImGui::TreeNodeEx(label, ImGuiTreeNodeFlags_SpanAllColumns | (open ? ImGuiTreeNodeFlags_DefaultOpen : 0));
		ImGui::PopFont();
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
			ImGui::SetTooltip("%s", help);
		ImGui::TableNextColumn();
		ImGui::TextDisabled("%d", (i32)vars.size());
		ImGui::TableNextColumn();
		if (expanded)
		{
			VarRows(vars, 0);
			ImGui::TreePop();
		}
	}

	bool ToolButton(const char* icon, const char* id, const char* tip, bool enabled, bool accent = false)
	{
		ImGui::BeginDisabled(!enabled);
		if (accent) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.345f, 0.769f, 0.867f, 1.0f));
		const String label = String(icon) + "##" + id;
		const bool pressed = ImGui::Button(label.c_str(), ImVec2(ImGui::GetFrameHeight() * 1.4f, 0));
		if (accent) ImGui::PopStyleColor();
		ImGui::EndDisabled();
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_AllowWhenDisabled))
			ImGui::SetTooltip("%s", tip);
		ImGui::SameLine();
		return pressed;
	}

	String FileLabel(const String& path, i32 line)
	{
		return fs::path(path).filename().string() + ":" + std::to_string(line);
	}

	// ---- Editor -------------------------------------------------------------------------------

	void EditorBody(Doc& d)
	{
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
			{
				GoToLine(d, e.line);
				d.editor.SetFocus();
			}
			break;
		}
		if (d.changedOnDisk)
		{
			Banner(IM_COL32(160, 120, 30, 120), ICON_FA_EXCLAMATION_TRIANGLE, "This file changed on disk.");
			ImGui::SameLine();
			if (ImGui::SmallButton("Reload it"))
			{
				d.editor.SetText(ReadDocText(d));
				ApplyBreakpoints(d);
				d.savedUndo = d.editor.GetUndoIndex();
				d.changedOnDisk = false;
			}
			ImGui::SameLine();
			if (ImGui::SmallButton("Keep mine"))
				d.changedOnDisk = false;
		}
		if (d.readOnly)
			Banner(IM_COL32(40, 110, 140, 110), ICON_FA_LOCK, "The engine's script API, opened read-only.");

		// Paused, hovering a name shows its value
		if (ScriptDebug::IsPaused() && IsWren(d.path))
		{
			Doc* doc = &d;
			d.editor.SetTextHoverCallback([doc](TextEditor::PopupData& data) { HoverValue(*doc, data); });
		}
		else if (d.editor.HasTextHoverCallback())
			d.editor.ClearTextHoverCallback();

		auto& s = S();
		const float statusH = ImGui::GetFrameHeightWithSpacing() + 2;
		ImGui::PushFont(MonoFont(), s.fontSize);
		d.editor.Render("##text", ImVec2(0, -statusH));
		ImGui::PopFont();

		// Ctrl+wheel over the code zooms it, instead of scrolling
		const ImGuiIO& io = ImGui::GetIO();
		if (io.KeyCtrl && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem))
		{
			ImGui::SetKeyOwner(ImGuiKey_MouseWheelY, ImGui::GetID("##zoom"));
			if (io.MouseWheel != 0.0f)
				SetFontSize(s.fontSize + (io.MouseWheel > 0.0f ? 1.0f : -1.0f));
		}

		const auto pos = d.editor.GetMainCursorPosition();
		ImGui::AlignTextToFramePadding();
		ImGui::TextDisabled("Ln %d, Col %d    %s%s", (i32)pos.line + 1, (i32)pos.index + 1, d.editor.GetLanguageName().c_str(),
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
	LoadSettings();
}

void ScriptView::Shutdown()
{
	SyncBreakpoints();
	SaveSettings();
	S().docs.clear();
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
	for (auto& d : S().docs)
		if (Dirty(*d))
			return true;
	return false;
}

void ScriptView::Update(bool& showEditor, bool& showDebugger)
{
	auto& s = S();
	if (s.showEditor)
	{
		showEditor = true;
		s.showEditor = false;
	}
	CheckPause(showEditor, showDebugger);
	CheckDisk();
	UpdateMarkers();

	// Debugger keys, as in most IDEs
	const ImGuiIO& io = ImGui::GetIO();
	if (ScriptDebug::IsPaused())
	{
		if (ImGui::IsKeyPressed(ImGuiKey_F5, false) && io.KeyShift) Toolbar::StopPlaying();
		else if (ImGui::IsKeyPressed(ImGuiKey_F5, false)) ScriptDebug::Step(ScriptDebugStep::CONTINUE);
		else if (ImGui::IsKeyPressed(ImGuiKey_F10, false)) ScriptDebug::Step(ScriptDebugStep::STEP_OVER);
		else if (ImGui::IsKeyPressed(ImGuiKey_F11, false) && io.KeyShift) ScriptDebug::Step(ScriptDebugStep::STEP_OUT);
		else if (ImGui::IsKeyPressed(ImGuiKey_F11, false)) ScriptDebug::Step(ScriptDebugStep::STEP_INTO);
	}

	if (s.editorFocused)
	{
		if (ImGui::IsKeyPressed(ImGuiKey_F9, false))
			ToggleBreakpointAtCursor();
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
	if (!open)
	{
		ImGui::End();
		return;
	}

	const bool paused = ScriptDebug::IsPaused();
	const bool running = Toolbar::IsPlaying() && !Script::HasError();

	// Toolbar
	if (paused)
	{
		if (ToolButton(ICON_FA_PLAY, "continue", "Continue (F5)", true, true)) ScriptDebug::Step(ScriptDebugStep::CONTINUE);
	}
	else if (ToolButton(ICON_FA_PAUSE, "break", "Break: stop at the next line of game code", running && !ScriptDebug::IsPauseRequested()))
		ScriptDebug::Step(ScriptDebugStep::PAUSE);
	if (ToolButton(ICON_FA_REDO, "over", "Step over (F10)", paused)) ScriptDebug::Step(ScriptDebugStep::STEP_OVER);
	if (ToolButton(ICON_FA_ARROW_DOWN, "into", "Step into (F11)", paused)) ScriptDebug::Step(ScriptDebugStep::STEP_INTO);
	if (ToolButton(ICON_FA_ARROW_UP, "out", "Step out (Shift+F11)", paused)) ScriptDebug::Step(ScriptDebugStep::STEP_OUT);
	if (ToolButton(ICON_FA_STOP, "stop", "Stop playing (Shift+F5)", Toolbar::IsPlaying())) Toolbar::StopPlaying();
	ImGui::SameLine(0, ImGui::GetStyle().ItemSpacing.x * 2);
	bool brk = s.breakOnError;
	if (ImGui::Checkbox("Break on errors", &brk))
		SetBreakOnError(brk);
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
		ImGui::SetTooltip("Pause at a runtime error, with its values, before it stops the game");

	// Where it is
	const auto frames = paused ? ScriptDebug::Frames() : List<ScriptDebugFrame>{};
	if (paused && ScriptDebug::AtError())
		Banner(IM_COL32(150, 40, 40, 140), ICON_FA_TIMES_CIRCLE, ScriptDebug::Reason() + "   (continue to stop on the error)");
	else if (paused && !frames.empty())
		ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), ICON_FA_PAUSE "  %s in %s, %s", ScriptDebug::Reason().c_str(),
			frames[0].function.c_str(), FileLabel(frames[0].path, frames[0].line).c_str());
	else if (ScriptDebug::IsPauseRequested())
		ImGui::TextDisabled("Waiting for the next line of game code...");
	else if (running)
		ImGui::TextDisabled("Running. Click left of a line number (or press F9) for a breakpoint.");
	else
		ImGui::TextDisabled("Press Play to run the game. Breakpoints stop it on their line.");
	ImGui::Spacing();

	if (ImGui::BeginTable("##debug", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV, ImGui::GetContentRegionAvail()))
	{
		ImGui::TableSetupColumn("left", ImGuiTableColumnFlags_WidthStretch, 0.34f);
		ImGui::TableSetupColumn("right", ImGuiTableColumnFlags_WidthStretch, 0.66f);
		ImGui::TableNextRow();

		// Call stack and breakpoints
		ImGui::TableNextColumn();
		ImGui::BeginChild("##stack", ImVec2(0, 0));
		ImGui::PushFont(BoldFont(), 0.0f);
		ImGui::TextUnformatted("Call stack");
		ImGui::PopFont();
		if (frames.empty())
			ImGui::TextDisabled(paused ? "(no game code)" : running ? "(running)" : "(not playing)");
		for (i32 i = 0; i < (i32)frames.size(); ++i)
		{
			const auto& f = frames[(size_t)i];
			const String label = f.function + "##frame" + std::to_string(i);
			if (ImGui::Selectable(label.c_str(), i == s.debugFrame))
			{
				s.debugFrame = i;
				if (!f.path.empty())
					OpenDoc(f.path, f.line);
			}
			ImGui::SameLine();
			ImGui::TextDisabled("%s", FileLabel(f.path, f.line).c_str());
		}
		ImGui::Spacing();
		ImGui::PushFont(BoldFont(), 0.0f);
		ImGui::TextUnformatted("Breakpoints");
		ImGui::PopFont();
		if (!s.breakpoints.empty())
		{
			ImGui::SameLine();
			if (ImGui::SmallButton("Remove all"))
				ClearBreakpoints();
		}
		if (s.breakpoints.empty())
			ImGui::TextDisabled("None yet");
		String removeFile;
		i32 removeLine = 0;
		for (const auto& b : s.breakpoints)
		{
			for (i32 line : b.second)
			{
				ImGui::PushID((b.first + std::to_string(line)).c_str());
				ImGui::TextColored(ImVec4(0.9f, 0.28f, 0.3f, 1.0f), ICON_FA_CIRCLE);
				ImGui::SameLine();
				if (ImGui::Selectable(FileLabel(b.first, line).c_str(), false, ImGuiSelectableFlags_AllowOverlap))
					OpenDoc(b.first, line);
				if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
					ImGui::SetTooltip("%s", b.first.c_str());
				ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - ImGui::GetFrameHeight());
				if (ImGui::SmallButton(ICON_FA_TIMES))
				{
					removeFile = b.first;
					removeLine = line;
				}
				ImGui::PopID();
			}
		}
		if (removeLine > 0)
			ToggleBreakpoint(removeFile, removeLine);
		ImGui::EndChild();

		// Variables
		ImGui::TableNextColumn();
		if (!paused)
		{
			ImGui::TextDisabled("Variables show here while the game is paused in the debugger.");
		}
		else if (ImGui::BeginTable("##vars", 3, ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV))
		{
			ImGui::TableSetupScrollFreeze(0, 1);
			ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.32f);
			ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.5f);
			ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthStretch, 0.18f);
			ImGui::TableHeadersRow();
			ImGui::PushID(s.debugFrame);
			VarSection("Locals", "this, the parameters and the variables in scope", ScriptDebug::Locals(s.debugFrame), true);
			VarSection("Captured", "Static fields (__name) and variables a function closes over", ScriptDebug::Captured(s.debugFrame), true);
			VarSection("Module", "The module's top-level variables", ScriptDebug::ModuleVars(s.debugFrame), false);
			ImGui::PopID();
			ImGui::EndTable();
		}
		ImGui::EndTable();
	}
	ImGui::End();
}
