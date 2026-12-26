#include <gauntlet/framework/resources/shader.hpp>
#include "gauntlet/editor/views/script_view.hpp"
#include "gauntlet/editor/core/toolbar.hpp"
#include "gauntlet/editor/views/assets_view.hpp"

#include <gauntlet/engine/core/macros.hpp>
#include <gauntlet/engine/core/data.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/modules/script.hpp>
#include <gauntlet/engine/modules/script_debug.hpp>

#include <imgui.h>
#include <imgui_internal.h>
#include <IconsFontAwesome5.h>
#include <imwren/imwren.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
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
		ImGuiID tabId = 0;         // its tab, to keep the files in the order the tabs are dragged to
	};

	struct FindOptions
	{
		bool matchCase = false;
		bool wholeWord = false;
	};

	// The find bar above the code: it searches the file shown
	struct FindBar
	{
		bool open = false;
		bool replace = false;     // the replace row shows too
		bool focusFind = false;
		bool focusReplace = false;
		bool inputActive = false; // one of its fields had the keyboard last frame
		String find{};
		String with{};
		FindOptions options{};
		TextEditor::DocPos anchor{}; // the cursor when the bar opened: typing finds from there

		// The matches in the file shown, found again when the text or the search changes
		Doc* doc = nullptr;
		String key{};
		size_t undo = 0;
		size_t lines = 0;
		double time = 0;
		std::vector<TextEditor::DocSelection> matches{};
	};

	// Find in Files: searches the text files in the project's assets
	struct SearchHit
	{
		i32 line = 0;      // 1-based
		i32 column = 0;    // of the match, in characters, 0-based
		i32 length = 0;    // in characters
		String text{};     // the line, without its indent
		size_t at = 0;     // the match in text, in bytes
		size_t bytes = 0;
	};

	struct SearchFile
	{
		String path{};
		String shown{}; // relative to the assets folder
		std::vector<SearchHit> hits{};
	};

	struct ProjectSearch
	{
		bool show = false;
		bool focus = false;
		bool focusWindow = false;
		bool confirm = false;
		String find{};
		String with{};
		String files{}; // which files: "*.wren, Scripts/"
		FindOptions options{};

		bool searched = false;
		String searchedFor{}; // what the results are for: replacing uses this
		FindOptions searchedOptions{};
		std::vector<SearchFile> results{};
		i32 total = 0;
		bool truncated = false;
		String status{};
	};

	struct State
	{
		std::unique_ptr<ImWren::Session> session{};
		std::vector<std::unique_ptr<Doc>> docs{};
		i32 activeDoc = -1;
		bool editorFocused = false;
		bool searchFocused = false;
		f32 fontSize = 14.0f; // the code font, in pixels before the UI scale
		double lastDiskCheck = 0;
		std::vector<Doc*> closing{}; // unsaved files waiting on the "Save changes?" question
		bool openCloseModal = false;
		FindBar find{};
		ProjectSearch search{};
		bool openGoTo = false;
		bool focusGoTo = false;
		String goToText{};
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
		// Slang is close enough to HLSL to colour as it.
		if (e == ".slang" || (e == ".shader" && Shader::IsSlang(ReadDocText(d))))
			Editor(d).SetLanguage(TextEditor::LookupLanguageByExtension(".hlsl"));
		else if (e == ".hlsl" || e == ".cg")
			Editor(d).SetLanguage(TextEditor::LookupLanguageByExtension(".hlsl"));
		else if (e == ".shader" || e == ".glsl" || e == ".vert" || e == ".frag")
			Editor(d).SetLanguage(TextEditor::LookupLanguageByExtension(".glsl"));
		else if (e == ".scene" || e == ".gameobject" || e == ".material" || e == ".project")
			Editor(d).SetLanguage(TextEditor::LookupLanguageByExtension(".json"));
	}

	// ---- Finding text -------------------------------------------------------------------------

	using DocPos = TextEditor::DocPos;
	using DocSelection = TextEditor::DocSelection;

	constexpr size_t FIND_SQUIGGLE = 0x46494e44; // the find bar's highlights
	constexpr size_t MAX_HIGHLIGHTS = 5000;
	constexpr i32 MAX_PROJECT_HITS = 5000;
	const ImU32 MATCH_COLOR = IM_COL32(230, 170, 50, 80);

	bool IsWordByte(unsigned char c)
	{
		return std::isalnum(c) || c == '_' || c >= 0x80;
	}

	void LowerAscii(String& s)
	{
		for (char& c : s)
			if (c >= 'A' && c <= 'Z')
				c = (char)(c - 'A' + 'a');
	}

	// Characters in UTF-8 text
	size_t Glyphs(const char* begin, const char* end)
	{
		size_t n = 0;
		for (const char* c = begin; c < end; ++c)
			if (((unsigned char)*c & 0xC0) != 0x80)
				++n;
		return n;
	}

	size_t Glyphs(const String& s)
	{
		return Glyphs(s.data(), s.data() + s.size());
	}

	// Where [needle] is in [text], in bytes, left to right without overlaps. Without match case,
	// A to Z match a to z.
	std::vector<size_t> FindAll(const String& text, const String& needle, FindOptions options)
	{
		std::vector<size_t> found;
		if (needle.empty() || needle.size() > text.size())
			return found;
		String hayLower, needleLower;
		const String* hay = &text;
		const String* pat = &needle;
		if (!options.matchCase)
		{
			hayLower = text;
			needleLower = needle;
			LowerAscii(hayLower);
			LowerAscii(needleLower);
			hay = &hayLower;
			pat = &needleLower;
		}
		size_t at = hay->find(*pat);
		while (at != String::npos)
		{
			const size_t end = at + pat->size();
			const bool whole = !options.wholeWord ||
				((at == 0 || !IsWordByte((unsigned char)(*hay)[at - 1])) && (end >= hay->size() || !IsWordByte((unsigned char)(*hay)[end])));
			if (whole)
			{
				found.push_back(at);
				at = hay->find(*pat, end);
			}
			else
				at = hay->find(*pat, at + 1);
		}
		return found;
	}

	// Byte offsets of [length] byte matches in the editor's text, as line and character positions
	std::vector<DocSelection> ToSelections(const String& text, const std::vector<size_t>& offsets, size_t length)
	{
		std::vector<DocSelection> out;
		out.reserve(offsets.size());
		size_t line = 0, index = 0, pos = 0;
		auto advance = [&](size_t to)
		{
			for (; pos < to && pos < text.size(); ++pos)
			{
				const unsigned char c = (unsigned char)text[pos];
				if (c == '\n')
				{
					++line;
					index = 0;
				}
				else if ((c & 0xC0) != 0x80)
					++index;
			}
		};
		for (size_t off : offsets)
		{
			advance(off);
			const DocPos start(line, index);
			advance(off + length);
			out.emplace_back(start, DocPos(line, index));
		}
		return out;
	}

	DocSelection Ordered(DocSelection s)
	{
		if (s.end < s.start)
			std::swap(s.start, s.end);
		return s;
	}

	// Selects a range with a single cursor and scrolls to it if it is out of sight
	void ShowSelection(TextEditor& ed, DocPos start, DocPos end)
	{
		ed.SelectRegion(start, end);
		if (!ed.IsDocPosVisible(start))
			ed.ScrollToLine(start.line, TextEditor::Scroll::alignMiddle);
	}

	// One undoable change: each range (top to bottom, none overlapping) becomes [with]
	void ReplaceRanges(TextEditor& ed, const std::vector<DocSelection>& ranges, const String& with, std::optional<DocPos> cursor)
	{
		TextEditor::Changes changes;
		for (auto it = ranges.rbegin(); it != ranges.rend(); ++it)
		{
			changes.deleteText(it->start, it->end);
			if (!with.empty())
				changes.insertText(it->start, with);
		}
		ed.ApplyChanges(changes, cursor);
	}

	void ClearHighlights()
	{
		auto& f = S().find;
		if (f.doc != nullptr)
			Editor(*f.doc).ClearSquiggles(FIND_SQUIGGLE);
		f.doc = nullptr;
		f.matches.clear();
		f.key.clear();
	}

	// The find bar's matches in [d], found again when the text or the search changed
	void RefreshMatches(Doc& d, bool force = false)
	{
		auto& f = S().find;
		TextEditor& ed = Editor(d);
		String key = f.find;
		key += f.options.matchCase ? 'C' : 'c';
		key += f.options.wholeWord ? 'W' : 'w';
		const double now = ImGui::GetTime();
		if (!force && f.doc == &d && f.key == key && f.undo == ed.GetUndoIndex() && f.lines == ed.GetLineCount() && now - f.time < 0.5)
			return;
		if (f.doc != nullptr && f.doc != &d)
			Editor(*f.doc).ClearSquiggles(FIND_SQUIGGLE);
		f.doc = &d;
		f.key = key;
		f.undo = ed.GetUndoIndex();
		f.lines = ed.GetLineCount();
		f.time = now;
		const String text = ed.GetText();
		f.matches = ToSelections(text, FindAll(text, f.find, f.options), f.find.size());
		ed.ClearSquiggles(FIND_SQUIGGLE);
		for (size_t i = 0; i < f.matches.size() && i < MAX_HIGHLIGHTS; ++i)
			ed.AddSquiggle(f.matches[i].start, f.matches[i].end, FIND_SQUIGGLE, MATCH_COLOR, {}, TextEditor::SquiggleStyle::background);
	}

	// The match the selection is on, or -1
	i32 CurrentMatch(Doc& d)
	{
		const auto sel = Ordered(Editor(d).GetMainCursorSelection());
		const auto& m = S().find.matches;
		auto it = std::lower_bound(m.begin(), m.end(), sel.start, [](const DocSelection& a, const DocPos& p) { return a.start < p; });
		return it != m.end() && it->start == sel.start && it->end == sel.end ? (i32)(it - m.begin()) : -1;
	}

	// Selects the next (or previous) match from the cursor, round to the other end of the file
	void FindStep(Doc& d, bool forward)
	{
		auto& f = S().find;
		RefreshMatches(d);
		const auto& m = f.matches;
		if (m.empty())
			return;
		const auto sel = Ordered(Editor(d).GetMainCursorSelection());
		size_t pick = 0;
		if (forward)
		{
			auto it = std::find_if(m.begin(), m.end(), [&](const DocSelection& x) { return x.start >= sel.end; });
			pick = it == m.end() ? 0 : (size_t)(it - m.begin());
		}
		else
		{
			auto it = std::find_if(m.rbegin(), m.rend(), [&](const DocSelection& x) { return x.end <= sel.start && !(x.start == sel.start); });
			pick = it == m.rend() ? m.size() - 1 : (size_t)(m.rend() - it - 1);
		}
		ShowSelection(Editor(d), m[pick].start, m[pick].end);
	}

	// While typing in the find field: the first match from where the cursor was
	void FindFromAnchor(Doc& d)
	{
		auto& f = S().find;
		RefreshMatches(d, true);
		if (f.matches.empty())
			return;
		auto it = std::find_if(f.matches.begin(), f.matches.end(), [&](const DocSelection& x) { return x.start >= f.anchor; });
		const DocSelection& m = it == f.matches.end() ? f.matches.front() : *it;
		ShowSelection(Editor(d), m.start, m.end);
	}

	// Replaces the match the selection is on and selects the next one
	void ReplaceOne(Doc& d)
	{
		auto& f = S().find;
		if (d.readOnly)
			return;
		RefreshMatches(d, true);
		const i32 i = CurrentMatch(d);
		if (i >= 0)
		{
			const DocSelection m = f.matches[i];
			ReplaceRanges(Editor(d), { m }, f.with, DocPos(m.start.line, m.start.index + Glyphs(f.with)));
			RefreshMatches(d, true);
		}
		FindStep(d, true);
	}

	void ReplaceAllInDoc(Doc& d)
	{
		auto& f = S().find;
		if (d.readOnly)
			return;
		RefreshMatches(d, true);
		if (f.matches.empty())
			return;
		const auto matches = f.matches;
		ReplaceRanges(Editor(d), matches, f.with, matches.front().start);
		RefreshMatches(d, true);
		GAUNTLET_LOGI("Replaced {} in {}", matches.size() == 1 ? String("1 match") : std::to_string(matches.size()) + " matches", d.name);
	}

	// Ctrl+F / Ctrl+H: the bar opens with the selected text, or the word at the cursor
	void OpenFind(Doc& d, bool replace)
	{
		auto& f = S().find;
		TextEditor& ed = Editor(d);
		const auto sel = Ordered(ed.GetMainCursorSelection());
		const bool typing = f.open && f.inputActive; // pressed again in the bar: keep what was typed
		if (!typing && sel.start != sel.end && sel.start.line == sel.end.line)
			f.find = ed.GetSectionText(sel.start, sel.end);
		else if (!typing && sel.start == sel.end && ed.IsWord(sel.start))
			f.find = ed.GetWord(sel.start);
		f.open = true;
		f.replace = (replace || f.replace) && !d.readOnly;
		if (replace && f.replace && !f.find.empty())
			f.focusReplace = true;
		else
			f.focusFind = true;
		f.anchor = sel.start;
		f.key.clear();
	}

	void CloseFind(Doc* d)
	{
		S().find.open = false;
		S().find.inputActive = false;
		ClearHighlights();
		if (d != nullptr)
			Editor(*d).SetFocus();
	}

	// ---- Editing commands ---------------------------------------------------------------------

	// The lines the cursors are on, merged, top to bottom. A selection that ends at the start of
	// a line leaves that line out.
	std::vector<std::pair<size_t, size_t>> CursorLines(const TextEditor& ed)
	{
		std::vector<std::pair<size_t, size_t>> lines;
		for (size_t i = 0; i < ed.GetNumberOfCursors(); ++i)
		{
			const auto s = Ordered(ed.GetCursorSelection(i));
			size_t last = s.end.line;
			if (s.end.line > s.start.line && s.end.index == 0)
				--last;
			lines.emplace_back(s.start.line, last);
		}
		std::sort(lines.begin(), lines.end());
		std::vector<std::pair<size_t, size_t>> merged;
		for (const auto& l : lines)
		{
			if (!merged.empty() && l.first <= merged.back().second)
				merged.back().second = std::max(merged.back().second, l.second);
			else
				merged.push_back(l);
		}
		return merged;
	}

	// Shift+Alt+Up / Down: copies the cursors' lines above or below them. The cursor goes with
	// the copy.
	void DuplicateLines(TextEditor& ed, bool up)
	{
		if (ed.IsReadOnlyEnabled())
			return;
		const auto ranges = CursorLines(ed);
		if (ranges.empty())
			return;
		const auto main = ed.GetMainCursorSelection();
		const size_t mainLine = std::min(main.start.line, main.end.line);
		TextEditor::Changes changes;
		size_t shift = 0;
		for (auto it = ranges.rbegin(); it != ranges.rend(); ++it)
		{
			String text;
			for (size_t l = it->first; l <= it->second; ++l)
			{
				text += ed.GetLineText(l);
				text += '\n';
			}
			changes.insertText(DocPos(it->first, 0), text);
		}
		for (const auto& r : ranges)
		{
			const size_t count = r.second - r.first + 1;
			if (r.second < mainLine || (!up && r.first <= mainLine))
				shift += count;
		}
		ed.ApplyChanges(changes);
		ed.SelectRegion(DocPos(main.start.line + shift, main.start.index), DocPos(main.end.line + shift, main.end.index));
	}

	// Alt+Up / Down: moves the cursors' lines past the line above or below. The text editor's own
	// command leaves the line where it is when the cursor is at its start with nothing selected,
	// so this does it for one cursor (and for that case); several cursors use the editor's, which
	// keeps them all.
	void MoveLines(TextEditor& ed, bool up)
	{
		if (ed.IsReadOnlyEnabled())
			return;
		bool own = ed.GetNumberOfCursors() == 1;
		for (size_t i = 0; i < ed.GetNumberOfCursors() && !own; ++i)
		{
			const auto c = ed.GetCursorSelection(i);
			own = c.start == c.end && c.start.index == 0;
		}
		if (!own)
		{
			if (up)
				ed.MoveUpLines();
			else
				ed.MoveDownLines();
			return;
		}

		// The lines, with touching blocks merged: each block swaps with the line next to it
		std::vector<std::pair<size_t, size_t>> blocks;
		for (const auto& r : CursorLines(ed))
		{
			if (!blocks.empty() && r.first <= blocks.back().second + 1)
				blocks.back().second = std::max(blocks.back().second, r.second);
			else
				blocks.push_back(r);
		}
		const size_t lineCount = ed.GetLineCount();
		if (blocks.empty() || (up && blocks.front().first == 0) || (!up && blocks.back().second + 1 >= lineCount))
			return;

		TextEditor::Changes changes;
		for (auto it = blocks.rbegin(); it != blocks.rend(); ++it)
		{
			const size_t first = it->first, last = it->second;
			if (up)
			{
				// The line above goes after the block
				const String above = ed.GetLineText(first - 1);
				changes.insertText(DocPos(last, Glyphs(ed.GetLineText(last))), "\n" + above);
				changes.deleteText(DocPos(first - 1, 0), DocPos(first, 0));
			}
			else
			{
				// The line below goes before the block
				const String below = ed.GetLineText(last + 1);
				changes.deleteText(DocPos(last, Glyphs(ed.GetLineText(last))), DocPos(last + 1, Glyphs(below)));
				changes.insertText(DocPos(first, 0), below + "\n");
			}
		}
		const auto main = ed.GetMainCursorSelection();
		ed.ApplyChanges(changes);
		const size_t line = up ? (size_t)-1 : 1;
		ed.SelectRegion(DocPos(main.start.line + line, main.start.index), DocPos(main.end.line + line, main.end.index));
	}

	// Ctrl+Shift+K: deletes the cursors' lines (the text editor's own deletes nothing when the
	// cursor is at a line's start)
	void DeleteLines(TextEditor& ed)
	{
		if (ed.IsReadOnlyEnabled())
			return;
		const auto blocks = CursorLines(ed);
		if (blocks.empty())
			return;
		const auto main = Ordered(ed.GetMainCursorSelection());
		const size_t lineCount = ed.GetLineCount();
		TextEditor::Changes changes;
		size_t above = 0, mainFirst = main.start.line;
		for (auto it = blocks.rbegin(); it != blocks.rend(); ++it)
		{
			if (it->second + 1 < lineCount)
				changes.deleteText(DocPos(it->first, 0), DocPos(it->second + 1, 0));
			else if (it->first > 0) // the last line: take the newline before it
				changes.deleteText(DocPos(it->first - 1, Glyphs(ed.GetLineText(it->first - 1))), DocPos(it->second, Glyphs(ed.GetLineText(it->second))));
			else
				changes.deleteText(DocPos(0, 0), DocPos(it->second, Glyphs(ed.GetLineText(it->second))));
		}
		for (const auto& b : blocks)
		{
			if (b.second < main.start.line)
				above += b.second - b.first + 1;
			else if (b.first <= main.start.line)
				mainFirst = b.first;
		}
		ed.ApplyChanges(changes);
		const size_t line = std::min(mainFirst - std::min(mainFirst, above), ed.GetLineCount() - 1);
		ed.SetCursor(DocPos(line, std::min(main.start.index, Glyphs(ed.GetLineText(line)))));
	}

	// With no selection, selects the word at the cursor (true if it did)
	bool SelectWordAtCursor(TextEditor& ed)
	{
		if (ed.CurrentCursorHasSelection())
			return false;
		const DocPos pos = ed.GetCurrentCursorPosition();
		const DocPos start = ed.FindWordStart(pos);
		const DocPos end = ed.FindWordEnd(pos);
		if (start != end)
			ed.SelectRegion(start, end);
		return true;
	}

	// Ctrl+D: the word at the cursor, then each time another cursor on the next match
	void SelectNextOccurrence(TextEditor& ed)
	{
		if (SelectWordAtCursor(ed))
			return;
		ed.AddNextOccurrence();
		const DocPos pos = ed.GetCurrentCursorPosition();
		if (!ed.IsDocPosVisible(pos))
			ed.ScrollToLine(pos.line, TextEditor::Scroll::alignMiddle);
	}

	// Ctrl+Shift+L: a cursor on every match of the selection (or the word at the cursor)
	void SelectAllOccurrences(TextEditor& ed)
	{
		SelectWordAtCursor(ed);
		if (ed.CurrentCursorHasSelection())
			ed.SelectAllOccurrences();
	}

	void OpenProjectSearch(Doc* from);

	// Right-click in the code
	void TextMenu(Doc& d)
	{
		TextEditor& ed = Editor(d);
		const bool ro = d.readOnly;
		const bool selection = ed.AnyCursorHasSelection();
		if (ImGui::MenuItem("Cut", "Ctrl+X", false, !ro && selection)) ed.Cut();
		if (ImGui::MenuItem("Copy", "Ctrl+C", false, selection)) ed.Copy();
		if (ImGui::MenuItem("Paste", "Ctrl+V", false, !ro)) ed.Paste();
		if (ImGui::MenuItem("Select All", "Ctrl+A")) ed.SelectAll();
		ImGui::Separator();
		if (ImGui::MenuItem("Find...", "Ctrl+F")) OpenFind(d, false);
		if (ImGui::MenuItem("Replace...", "Ctrl+H", false, !ro)) OpenFind(d, true);
		if (ImGui::MenuItem("Find in Files...", "Ctrl+Shift+F")) OpenProjectSearch(&d);
		if (ImGui::MenuItem("Go to Line...", "Ctrl+G")) S().openGoTo = true;
		ImGui::Separator();
		if (ImGui::MenuItem("Select Next Match", "Ctrl+D")) SelectNextOccurrence(ed);
		if (ImGui::MenuItem("Select All Matches", "Ctrl+Shift+L")) SelectAllOccurrences(ed);
		ImGui::Separator();
		if (ImGui::MenuItem("Toggle Comment", "Ctrl+/", false, !ro)) ed.ToggleComments();
		if (ImGui::MenuItem("Indent", "Tab, Ctrl+]", false, !ro)) ed.IndentLines();
		if (ImGui::MenuItem("Outdent", "Shift+Tab, Ctrl+[", false, !ro)) ed.DeindentLines();
		if (ImGui::MenuItem("Move Line Up", "Alt+Up", false, !ro)) MoveLines(ed, true);
		if (ImGui::MenuItem("Move Line Down", "Alt+Down", false, !ro)) MoveLines(ed, false);
		if (ImGui::MenuItem("Duplicate Line Up", "Shift+Alt+Up", false, !ro)) DuplicateLines(ed, true);
		if (ImGui::MenuItem("Duplicate Line Down", "Shift+Alt+Down", false, !ro)) DuplicateLines(ed, false);
		if (ImGui::MenuItem("Delete Line", "Ctrl+Shift+K", false, !ro)) DeleteLines(ed);
	}

	// The text editor's own keys, with the script editor's in place of a few
	void ConfigureEditor(Doc& d)
	{
		TextEditor& ed = Editor(d);
		TextEditor::KeyMappings keys = ed.GetKeyMappings();
		// Find, find in files and go to line are the script editor's (see ScriptView::Update)
		keys.deleteMapping(ImGuiMod_Ctrl | ImGuiKey_F);
		keys.deleteMapping(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_F);
		keys.deleteMapping(ImGuiMod_Ctrl | ImGuiKey_G);
		keys.insertMapping(ImGuiMod_Ctrl | ImGuiKey_D, false, TextEditor::Function::custom);
		keys.insertMapping(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_L, false, TextEditor::Function::custom);
		keys.insertMapping(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_K, false, TextEditor::Function::custom);
		keys.insertMapping(ImGuiMod_Alt | ImGuiKey_UpArrow, true, TextEditor::Function::custom);
		keys.insertMapping(ImGuiMod_Alt | ImGuiKey_DownArrow, true, TextEditor::Function::custom);
		keys.insertMapping(ImGuiMod_Shift | ImGuiMod_Alt | ImGuiKey_UpArrow, false, TextEditor::Function::custom);
		keys.insertMapping(ImGuiMod_Shift | ImGuiMod_Alt | ImGuiKey_DownArrow, false, TextEditor::Function::custom);
		ed.SetKeyMappings(keys);

		TextEditor* editor = &ed;
		ed.SetCustomFunctionCallback([editor](ImGuiKeyChord chord)
		{
			if (chord == (ImGuiMod_Ctrl | ImGuiKey_D))
				SelectNextOccurrence(*editor);
			else if (chord == (ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_L))
				SelectAllOccurrences(*editor);
			else if (chord == (ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_K))
				DeleteLines(*editor);
			else if (chord == (ImGuiMod_Alt | ImGuiKey_UpArrow))
				MoveLines(*editor, true);
			else if (chord == (ImGuiMod_Alt | ImGuiKey_DownArrow))
				MoveLines(*editor, false);
			else if (chord == (ImGuiMod_Shift | ImGuiMod_Alt | ImGuiKey_UpArrow))
				DuplicateLines(*editor, true);
			else if (chord == (ImGuiMod_Shift | ImGuiMod_Alt | ImGuiKey_DownArrow))
				DuplicateLines(*editor, false);
		});
		Doc* doc = &d;
		ed.SetTextContextMenuCallback([doc](TextEditor::PopupData&) { TextMenu(*doc); });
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
		ConfigureEditor(*doc);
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

	i32 IndexOf(const Doc* d)
	{
		auto& docs = S().docs;
		for (i32 i = 0; i < (i32)docs.size(); ++i)
			if (docs[i].get() == d)
				return i;
		return -1;
	}

	void CloseDocNow(Doc* d)
	{
		auto& s = S();
		const i32 i = IndexOf(d);
		if (i < 0)
			return;
		if (s.find.doc == d)
		{
			s.find.doc = nullptr;
			s.find.matches.clear();
		}
		s.closing.erase(std::remove(s.closing.begin(), s.closing.end(), d), s.closing.end());
		Doc* active = Active();
		s.docs.erase(s.docs.begin() + i); // the session keeps the closed file's breakpoints
		const i32 stillActive = active != d ? IndexOf(active) : -1;
		s.activeDoc = stillActive >= 0 ? stillActive : std::min(s.activeDoc, (i32)s.docs.size() - 1);
		SaveSettings();
	}

	// Closes the files; the ones with unsaved changes ask first, all in one question
	void RequestClose(const std::vector<Doc*>& docs)
	{
		auto& s = S();
		for (Doc* d : docs)
		{
			if (IndexOf(d) < 0)
				continue;
			if (!Dirty(*d))
				CloseDocNow(d);
			else if (std::find(s.closing.begin(), s.closing.end(), d) == s.closing.end())
				s.closing.push_back(d);
		}
		if (!s.closing.empty())
			s.openCloseModal = true;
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

	// ---- Find in Files ------------------------------------------------------------------------

	bool IsSearchedFile(const String& path)
	{
		return ScriptView::CanOpen(path);
	}

	// "*.wren, Scripts/": a "*.ext" (or ".ext") picks files by extension, anything else by a
	// part of their path. Empty: every file.
	bool PassesFilter(const String& relative, const String& filter)
	{
		String list = Lower(filter);
		std::replace(list.begin(), list.end(), ',', ' ');
		std::replace(list.begin(), list.end(), ';', ' ');
		std::istringstream words(list);
		const String path = Lower(relative);
		String w;
		bool any = false;
		while (words >> w)
		{
			any = true;
			if (w.rfind("*.", 0) == 0)
				w.erase(0, 1);
			if (w[0] == '.' && w.find_first_of("/*") == String::npos)
			{
				if (ExtOf(path) == w)
					return true;
				continue;
			}
			w.erase(std::remove(w.begin(), w.end(), '*'), w.end());
			if (!w.empty() && path.find(w) != String::npos)
				return true;
		}
		return !any;
	}

	// A file's text: an open file's as it is in the editor (with its unsaved changes)
	String SearchText(const String& path)
	{
		if (Doc* d = FindDoc(path))
			return d->doc->GetText();
		std::ifstream file(fs::u8path(path), std::ios::binary);
		String raw((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
		raw.erase(std::remove(raw.begin(), raw.end(), '\r'), raw.end());
		return raw;
	}

	String AssetsRoot()
	{
		return Norm(File::GetProjectDir() + "/assets");
	}

	void RunProjectSearch()
	{
		auto& p = S().search;
		p.results.clear();
		p.total = 0;
		p.truncated = false;
		p.searched = !p.find.empty();
		p.searchedFor = p.find;
		p.searchedOptions = p.options;
		if (!p.searched)
			return;

		const String root = AssetsRoot();
		std::vector<String> files;
		std::error_code ec{};
		for (fs::recursive_directory_iterator it(fs::u8path(root), fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec))
		{
			std::error_code fec{};
			if (!it->is_regular_file(fec) || it->file_size(fec) > 8u * 1024u * 1024u)
				continue;
			const String path = Norm(it->path().u8string());
			if (IsSearchedFile(path))
				files.push_back(path);
		}
		std::sort(files.begin(), files.end());

		for (const String& path : files)
		{
			const String shown = path.rfind(root + "/", 0) == 0 ? path.substr(root.size() + 1) : path;
			if (!PassesFilter(shown, p.files))
				continue;
			const String text = SearchText(path);
			SearchFile file{ path, shown, {} };
			size_t start = 0;
			i32 line = 1;
			while (start < text.size() && !p.truncated)
			{
				size_t end = text.find('\n', start);
				if (end == String::npos)
					end = text.size();
				const String l = text.substr(start, end - start);
				for (size_t at : FindAll(l, p.find, p.options))
				{
					if (p.total >= MAX_PROJECT_HITS)
					{
						p.truncated = true;
						break;
					}
					const size_t indent = std::min(l.find_first_not_of(" \t"), at);
					SearchHit hit;
					hit.line = line;
					hit.column = (i32)Glyphs(l.data(), l.data() + at);
					hit.length = (i32)Glyphs(l.data() + at, l.data() + at + p.find.size());
					hit.text = l.substr(indent);
					hit.at = at - indent;
					hit.bytes = p.find.size();
					file.hits.push_back(std::move(hit));
					++p.total;
				}
				start = end + 1;
				++line;
			}
			if (!file.hits.empty())
				p.results.push_back(std::move(file));
		}
	}

	// Replaces every match the search found: files open in the editor change there (undoable,
	// left unsaved), the others are written straight away.
	void ReplaceInFiles()
	{
		auto& p = S().search;
		const String& needle = p.searchedFor;
		if (needle.empty())
			return;
		size_t replaced = 0;
		i32 files = 0;
		bool reload = false;
		for (const SearchFile& f : p.results)
		{
			if (Doc* d = FindDoc(f.path))
			{
				if (d->readOnly)
					continue;
				const String text = d->doc->GetText();
				const auto found = FindAll(text, needle, p.searchedOptions);
				if (found.empty())
					continue;
				const auto ranges = ToSelections(text, found, needle.size());
				ReplaceRanges(Editor(*d), ranges, p.with, ranges.front().start);
				replaced += found.size();
				++files;
				continue;
			}
			std::ifstream in(fs::u8path(f.path), std::ios::binary);
			const String raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
			in.close();
			const auto found = FindAll(raw, needle, p.searchedOptions);
			if (found.empty())
				continue;
			String out;
			out.reserve(raw.size());
			size_t from = 0;
			for (size_t at : found)
			{
				out.append(raw, from, at - from);
				out += p.with;
				from = at + needle.size();
			}
			out.append(raw, from, String::npos);
			std::ofstream file(fs::u8path(f.path), std::ios::binary | std::ios::trunc);
			if (!file.is_open() || !file.write(out.data(), (std::streamsize)out.size()))
			{
				GAUNTLET_LOGE("Could not save {}", f.path);
				continue;
			}
			replaced += found.size();
			++files;
			reload |= IsWren(f.path);
		}
		if (reload && !Toolbar::IsPlaying())
			Toolbar::ReloadScene();
		p.status = "Replaced " + std::to_string(replaced) + (replaced == 1 ? " match" : " matches") + " in " +
			std::to_string(files) + (files == 1 ? " file." : " files.");
		GAUNTLET_LOGI("{} (\"{}\" with \"{}\")", p.status, needle, p.with);
		RunProjectSearch();
	}

	// Ctrl+Shift+F: the panel comes up with the selected text, if it is on one line
	void OpenProjectSearch(Doc* from)
	{
		auto& p = S().search;
		if (from != nullptr)
		{
			const auto sel = Ordered(Editor(*from).GetMainCursorSelection());
			if (sel.start != sel.end && sel.start.line == sel.end.line)
				p.find = Editor(*from).GetSectionText(sel.start, sel.end);
		}
		p.show = true;
		p.focus = true;
		p.focusWindow = true;
	}

	// ---- The find bar and go to line ----------------------------------------------------------

	bool ToggleButton(const char* label, bool* value, const char* tip)
	{
		if (*value)
			ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
		const bool pressed = ImGui::Button(label);
		if (*value)
			ImGui::PopStyleColor();
		if (pressed)
			*value = !*value;
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
			ImGui::SetTooltip("%s", tip);
		return pressed;
	}

	bool TipButton(const char* label, const char* tip, bool enabled = true)
	{
		ImGui::BeginDisabled(!enabled);
		const bool pressed = ImGui::Button(label);
		ImGui::EndDisabled();
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_AllowWhenDisabled))
			ImGui::SetTooltip("%s", tip);
		return pressed;
	}

	float ButtonWidth(const char* label)
	{
		return ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2.0f;
	}

	bool EnterPressed()
	{
		return ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter);
	}

	void FindBarUI(Doc& d)
	{
		auto& f = S().find;
		if (!f.open)
			return;
		const bool wasActive = f.inputActive;
		// Escape in a field closes the bar (before the field would take back the typing)
		if (wasActive && ImGui::IsKeyPressed(ImGuiKey_Escape, false))
		{
			CloseFind(&d);
			return;
		}
		const ImGuiIO& io = ImGui::GetIO();
		if (wasActive && io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_C, false))
			f.options.matchCase = !f.options.matchCase;
		if (wasActive && io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_W, false))
			f.options.wholeWord = !f.options.wholeWord;
		f.inputActive = false;
		RefreshMatches(d);

		const ImGuiStyle& style = ImGui::GetStyle();
		const float spacing = style.ItemSpacing.x;
		const float countW = ImGui::CalcTextSize("0000 of 0000").x;
		const float right = ButtonWidth("Aa") + ButtonWidth("Word") + countW + ButtonWidth(ICON_FA_ARROW_UP) * 2 +
			ButtonWidth(ICON_FA_EXCHANGE_ALT) + ButtonWidth(ICON_FA_TIMES) + spacing * 7;
		const float fieldW = std::max(120.0f, ImGui::GetContentRegionAvail().x - right);
		ImGui::PushID("##findbar");

		ImGui::SetNextItemWidth(fieldW);
		if (f.focusFind)
		{
			ImGui::SetKeyboardFocusHere();
			f.focusFind = false;
		}
		if (ImGui::InputTextWithHint("##find", "Find", &f.find, ImGuiInputTextFlags_AutoSelectAll))
			FindFromAnchor(d);
		f.inputActive |= ImGui::IsItemActive();
		if (ImGui::IsItemDeactivated() && EnterPressed())
		{
			FindStep(d, !io.KeyShift);
			f.focusFind = true;
		}
		ImGui::SameLine();
		if (ToggleButton("Aa", &f.options.matchCase, "Match case (Alt+C)"))
			FindFromAnchor(d);
		ImGui::SameLine();
		if (ToggleButton("Word", &f.options.wholeWord, "Whole words only (Alt+W)"))
			FindFromAnchor(d);
		ImGui::SameLine();

		// "3 of 12"
		char count[48];
		const i32 current = CurrentMatch(d);
		const i32 total = (i32)f.matches.size();
		if (f.find.empty())
			count[0] = 0;
		else if (total == 0)
			std::snprintf(count, sizeof(count), "No results");
		else if (current >= 0)
			std::snprintf(count, sizeof(count), "%d of %d", current + 1, total);
		else
			std::snprintf(count, sizeof(count), "%d found", total);
		ImGui::AlignTextToFramePadding();
		if (!f.find.empty() && total == 0)
			ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.4f, 1.0f), "%s", count);
		else
			ImGui::TextDisabled("%s", count);
		ImGui::SameLine(0.0f, 0.0f);
		ImGui::Dummy(ImVec2(std::max(0.0f, countW - ImGui::CalcTextSize(count).x), 0.0f));
		ImGui::SameLine();
		if (TipButton(ICON_FA_ARROW_UP, "Previous match (Shift+Enter, Shift+F3)", total > 0))
			FindStep(d, false);
		ImGui::SameLine();
		if (TipButton(ICON_FA_ARROW_DOWN, "Next match (Enter, F3)", total > 0))
			FindStep(d, true);
		ImGui::SameLine();
		bool replace = f.replace;
		ImGui::BeginDisabled(d.readOnly);
		if (ToggleButton(ICON_FA_EXCHANGE_ALT, &replace, "Replace (Ctrl+H)"))
		{
			f.replace = replace;
			f.focusReplace = replace;
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		if (TipButton(ICON_FA_TIMES, "Close (Escape)"))
		{
			ImGui::PopID();
			CloseFind(&d);
			return;
		}

		if (f.replace && !d.readOnly)
		{
			ImGui::SetNextItemWidth(fieldW);
			if (f.focusReplace)
			{
				ImGui::SetKeyboardFocusHere();
				f.focusReplace = false;
			}
			ImGui::InputTextWithHint("##with", "Replace", &f.with);
			f.inputActive |= ImGui::IsItemActive();
			if (ImGui::IsItemDeactivated() && EnterPressed())
			{
				if (io.KeyCtrl && io.KeyAlt)
					ReplaceAllInDoc(d);
				else
					ReplaceOne(d);
				f.focusReplace = true;
			}
			ImGui::SameLine();
			if (TipButton("Replace", "Replace this match and select the next (Enter)", total > 0))
				ReplaceOne(d);
			ImGui::SameLine();
			if (TipButton("Replace All", "Replace every match in this file (Ctrl+Alt+Enter)", total > 0))
				ReplaceAllInDoc(d);
		}
		ImGui::PopID();
	}

	void GoToLine(Doc& d, i32 line, i32 column)
	{
		line = std::clamp(line, 1, (i32)Editor(d).GetLineCount());
		d.doc->GoTo(line);
		if (column > 1)
			Editor(d).SetCursor(DocPos((size_t)line - 1, (size_t)column - 1));
		Editor(d).SetFocus();
	}

	// Ctrl+G, or a click on "Ln, Col": a line, or line:column
	void GoToLineUI(Doc& d)
	{
		auto& s = S();
		if (s.openGoTo)
		{
			ImGui::OpenPopup("Go to line##script");
			s.openGoTo = false;
			s.focusGoTo = true;
			s.goToText.clear();
		}
		const ImVec2 pos = ImGui::GetWindowPos();
		ImGui::SetNextWindowPos(ImVec2(pos.x + ImGui::GetWindowWidth() * 0.5f, pos.y + ImGui::GetFrameHeight() * 2.0f), ImGuiCond_Appearing, ImVec2(0.5f, 0.0f));
		if (ImGui::BeginPopup("Go to line##script"))
		{
			const auto where = Editor(d).GetMainCursorPosition();
			ImGui::TextDisabled("Go to line 1 to %d (now %d), or line:column", (i32)Editor(d).GetLineCount(), (i32)where.line + 1);
			if (s.focusGoTo)
			{
				ImGui::SetKeyboardFocusHere();
				s.focusGoTo = false;
			}
			ImGui::SetNextItemWidth(-FLT_MIN);
			if (ImGui::InputTextWithHint("##line", "Line", &s.goToText, ImGuiInputTextFlags_EnterReturnsTrue))
			{
				i32 line = 0, column = 0;
				if (std::sscanf(s.goToText.c_str(), "%d%*[:, ]%d", &line, &column) >= 1 && line > 0)
					GoToLine(d, line, column);
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}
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
		FindBarUI(d);
		GoToLineUI(d);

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

		// Where the cursor is (click to go to a line), how many cursors, the language
		const auto pos = Editor(d).GetMainCursorPosition();
		char where[64];
		std::snprintf(where, sizeof(where), "Ln %d, Col %d", (i32)pos.line + 1, (i32)pos.index + 1);
		ImGui::AlignTextToFramePadding();
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
		if (ImGui::Selectable(where, false, ImGuiSelectableFlags_None, ImGui::CalcTextSize(where)))
			s.openGoTo = true;
		ImGui::PopStyleColor();
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
			ImGui::SetTooltip("Go to line (Ctrl+G)");
		ImGui::SameLine();
		const size_t cursors = Editor(d).GetNumberOfCursors();
		char extra[32] = "";
		if (cursors > 1)
			std::snprintf(extra, sizeof(extra), "   %d cursors", (i32)cursors);
		ImGui::TextDisabled("%s   %s%s", extra, Editor(d).GetLanguageName().c_str(),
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
			// Only files still open
			s.closing.erase(std::remove_if(s.closing.begin(), s.closing.end(), [](Doc* d) { return IndexOf(d) < 0; }), s.closing.end());
			if (s.closing.size() == 1)
				ImGui::Text("Save changes to %s?", s.closing[0]->name.c_str());
			else
			{
				ImGui::Text("Save changes to these %d files?", (i32)s.closing.size());
				for (Doc* d : s.closing)
					ImGui::BulletText("%s", d->name.c_str());
			}
			ImGui::Spacing();
			const std::vector<Doc*> closing = s.closing;
			bool done = closing.empty();
			if (ImGui::Button(closing.size() > 1 ? "Save all" : "Save", ImVec2(90, 0)))
			{
				for (Doc* d : closing)
					if (SaveDoc(*d))
						CloseDocNow(d);
				done = true;
			}
			ImGui::SameLine();
			if (ImGui::Button("Don't save", ImVec2(90, 0)))
			{
				for (Doc* d : closing)
					CloseDocNow(d);
				done = true;
			}
			ImGui::SameLine();
			if (ImGui::Button("Cancel", ImVec2(90, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
				done = true;
			if (done)
			{
				s.closing.clear();
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}
	}

	void PresentSearch()
	{
		auto& s = S();
		auto& p = s.search;
		s.searchFocused = false;
		if (!p.show)
			return;
		PlaceFirstTimeOver("###Console", ImVec2(560, 420));
		if (p.focusWindow)
		{
			ImGui::SetNextWindowFocus();
			p.focusWindow = false;
		}
		const bool open = ImGui::Begin(ICON_FA_SEARCH "  Find in Files###ScriptSearch", &p.show, ImGuiWindowFlags_NoCollapse);
		s.searchFocused = open && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
		if (!open)
		{
			ImGui::End();
			return;
		}

		const float spacing = ImGui::GetStyle().ItemSpacing.x;
		const float right = std::max(ButtonWidth("Aa") + ButtonWidth("Word") + spacing, ButtonWidth("Replace All")) + spacing;
		const float fieldW = std::max(120.0f, ImGui::GetContentRegionAvail().x - right);
		bool run = false;
		ImGui::SetNextItemWidth(fieldW);
		if (p.focus)
		{
			ImGui::SetKeyboardFocusHere();
			p.focus = false;
		}
		run |= ImGui::InputTextWithHint("##find", "Find in the project's assets (Enter)", &p.find, ImGuiInputTextFlags_EnterReturnsTrue);
		ImGui::SameLine();
		run |= ToggleButton("Aa", &p.options.matchCase, "Match case");
		ImGui::SameLine();
		run |= ToggleButton("Word", &p.options.wholeWord, "Whole words only");

		ImGui::SetNextItemWidth(fieldW);
		ImGui::InputTextWithHint("##with", "Replace with", &p.with);
		ImGui::SameLine();
		if (TipButton("Replace All", "Replace every match listed below", p.total > 0 && !p.truncated))
			p.confirm = true;

		ImGui::SetNextItemWidth(fieldW);
		run |= ImGui::InputTextWithHint("##files", "Files to search, e.g. *.wren, Scripts/ (all text files if empty)", &p.files, ImGuiInputTextFlags_EnterReturnsTrue);
		ImGui::SameLine();
		run |= TipButton(ICON_FA_SEARCH " Search", "Search again (Enter)", !p.find.empty());
		if (run)
		{
			p.status.clear();
			RunProjectSearch();
		}

		if (!p.status.empty())
			ImGui::TextUnformatted(p.status.c_str());
		if (p.searched)
		{
			if (p.total == 0)
				ImGui::TextDisabled("No results for \"%s\".", p.searchedFor.c_str());
			else
				ImGui::TextDisabled("%d %s in %d %s%s", p.total, p.total == 1 ? "result" : "results", (i32)p.results.size(),
					p.results.size() == 1 ? "file" : "files", p.truncated ? " (stopped there: search for something longer to replace)" : "");
		}
		ImGui::Separator();

		ImGui::BeginChild("##results");
		const SearchFile* openFile = nullptr;
		const SearchHit* openHit = nullptr;
		for (const SearchFile& f : p.results)
		{
			ImGui::PushID(f.path.c_str());
			const bool expanded = ImGui::TreeNodeEx("##file", ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth,
				"%s  (%d)", f.shown.c_str(), (i32)f.hits.size());
			if (ImGui::BeginPopupContextItem())
			{
				if (ImGui::MenuItem("Open")) ScriptView::Open(f.path);
				if (ImGui::MenuItem("Copy path")) ImGui::SetClipboardText(f.path.c_str());
				if (ImGui::MenuItem("Show in Assets")) AssetsView::Reveal(f.path);
				ImGui::EndPopup();
			}
			if (expanded)
			{
				const float numberW = ImGui::CalcTextSize("00000").x;
				for (size_t i = 0; i < f.hits.size(); ++i)
				{
					const SearchHit& h = f.hits[i];
					ImGui::PushID((int)i);
					const ImVec2 at = ImGui::GetCursorScreenPos();
					if (ImGui::Selectable("##hit"))
					{
						openFile = &f;
						openHit = &h;
					}
					if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
						ImGui::SetTooltip("%s:%d", f.shown.c_str(), h.line);
					// The line number, then the line with the match marked
					ImDrawList* draw = ImGui::GetWindowDrawList();
					char number[16];
					std::snprintf(number, sizeof(number), "%d", h.line);
					draw->AddText(at, ImGui::GetColorU32(ImGuiCol_TextDisabled), number);
					const char* t = h.text.c_str();
					const char* m0 = t + h.at;
					const char* m1 = m0 + h.bytes;
					const ImU32 text = ImGui::GetColorU32(ImGuiCol_Text);
					float x = at.x + numberW;
					draw->AddText(ImVec2(x, at.y), text, t, m0);
					x += ImGui::CalcTextSize(t, m0).x;
					const ImVec2 size = ImGui::CalcTextSize(m0, m1);
					draw->AddRectFilled(ImVec2(x, at.y), ImVec2(x + size.x, at.y + size.y), MATCH_COLOR, 2.0f);
					draw->AddText(ImVec2(x, at.y), text, m0, m1);
					draw->AddText(ImVec2(x + size.x, at.y), text, m1);
					ImGui::PopID();
				}
				ImGui::TreePop();
			}
			ImGui::PopID();
		}
		ImGui::EndChild();

		if (openFile != nullptr)
		{
			const SearchFile f = *openFile; // opening a file can change the results' order: copy
			const SearchHit h = *openHit;
			if (Doc* d = OpenDoc(f.path, h.line))
			{
				Editor(*d).SelectRegion(DocPos((size_t)h.line - 1, (size_t)h.column), DocPos((size_t)h.line - 1, (size_t)(h.column + h.length)));
				Editor(*d).SetFocus();
				s.focusEditor = true;
			}
		}

		if (p.confirm)
		{
			ImGui::OpenPopup("Replace in files##script");
			p.confirm = false;
		}
		if (ImGui::BeginPopupModal("Replace in files##script", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
		{
			ImGui::Text("Replace %d %s of \"%s\" in %d %s with \"%s\"?", p.total, p.total == 1 ? "match" : "matches", p.searchedFor.c_str(),
				(i32)p.results.size(), p.results.size() == 1 ? "file" : "files", p.with.c_str());
			ImGui::TextDisabled("Files open in the Script Editor change there: save them, or undo with Ctrl+Z.\nThe others are saved straight away, and can't be undone.");
			ImGui::Spacing();
			if (ImGui::Button("Replace", ImVec2(90, 0)))
			{
				ReplaceInFiles();
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button("Cancel", ImVec2(90, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
				ImGui::CloseCurrentPopup();
			ImGui::EndPopup();
		}
		ImGui::End();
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

bool ScriptView::CanOpen(const String& path)
{
	// Shaders: the engine's .shader files and their includes in GLSL or Slang, plus the
	// HLSL, Cg (platform variants such as .ps3hb.cg) and loose GLSL stage files.
	static const char* exts[] = { ".wren", ".shader", ".glsl", ".slang", ".hlsl", ".cg", ".vert", ".frag",
		".txt", ".md", ".json" };
	const String e = ExtOf(path);
	for (const char* x : exts)
		if (e == x)
			return true;
	return false;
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
			if (Doc* d = Active())
				RequestClose({ d });
		if (io.KeyCtrl && (ImGui::IsKeyPressed(ImGuiKey_Equal) || ImGui::IsKeyPressed(ImGuiKey_KeypadAdd)))
			SetFontSize(s.fontSize + 1.0f);
		if (io.KeyCtrl && (ImGui::IsKeyPressed(ImGuiKey_Minus) || ImGui::IsKeyPressed(ImGuiKey_KeypadSubtract)))
			SetFontSize(s.fontSize - 1.0f);
		if (io.KeyCtrl && (ImGui::IsKeyPressed(ImGuiKey_0, false) || ImGui::IsKeyPressed(ImGuiKey_Keypad0, false)))
			SetFontSize(14.0f);

		// Find (Ctrl+F), replace (Ctrl+H), go to line (Ctrl+G); F3 / Shift+F3 the next / previous match
		if (Doc* d = Active())
		{
			FindBar& f = s.find;
			const bool plainCtrl = io.KeyCtrl && !io.KeyShift && !io.KeyAlt;
			if (plainCtrl && ImGui::IsKeyPressed(ImGuiKey_F, false))
				OpenFind(*d, false);
			if (plainCtrl && ImGui::IsKeyPressed(ImGuiKey_H, false))
				OpenFind(*d, true);
			if (plainCtrl && ImGui::IsKeyPressed(ImGuiKey_G, false))
				s.openGoTo = true;
			if (ImGui::IsKeyPressed(ImGuiKey_F3) && !f.find.empty())
			{
				f.open = true;
				FindStep(*d, !io.KeyShift);
			}
			if (f.open && !f.inputActive && !io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_Escape, false) &&
				!ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId) && Editor(*d).GetNumberOfCursors() <= 1)
				CloseFind(d);
		}
	}

	// Find in Files (Ctrl+Shift+F), from the code or the panel itself
	if ((s.editorFocused || s.searchFocused) && io.KeyCtrl && io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_F, false))
		OpenProjectSearch(s.editorFocused ? Active() : nullptr);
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
		PresentSearch();
		return;
	}

	if (s.docs.empty())
	{
		const ImVec2 avail = ImGui::GetContentRegionAvail();
		const char* lines[] = { "No script open.", "Double-click a .wren file in Assets to edit it.", "Ctrl+Shift+F searches the project's files." };
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + avail.y * 0.4f);
		for (auto line : lines)
		{
			ImGui::SetCursorPosX((avail.x - ImGui::CalcTextSize(line).x) * 0.5f);
			ImGui::TextDisabled("%s", line);
		}
		ImGui::End();
		PresentSearch();
		return;
	}

	if (ImGui::BeginTabBar("##docs", ImGuiTabBarFlags_Reorderable | ImGuiTabBarFlags_AutoSelectNewTabs | ImGuiTabBarFlags_FittingPolicyScroll))
	{
		std::vector<Doc*> toClose;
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
			d.tabId = ImGui::GetItemID();
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
				ImGui::SetTooltip("%s%s", d.path.c_str(), d.readOnly ? "\n(read-only)" : "");
			if (ImGui::BeginPopupContextItem())
			{
				// The files are kept in the tabs' order, so "to the right" is what it looks like
				auto docsWhere = [&](auto pick)
				{
					std::vector<Doc*> out;
					for (i32 j = 0; j < (i32)s.docs.size(); ++j)
						if (pick(j, *s.docs[j]))
							out.push_back(s.docs[j].get());
					return out;
				};
				const bool anySaved = !docsWhere([](i32, Doc& o) { return !Dirty(o); }).empty();
				if (ImGui::MenuItem("Save", "Ctrl+S", false, !d.readOnly && Dirty(d))) SaveDoc(d);
				ImGui::Separator();
				if (ImGui::MenuItem("Close", "Ctrl+W")) toClose = { &d };
				if (ImGui::MenuItem("Close Others", nullptr, false, s.docs.size() > 1))
					toClose = docsWhere([&](i32, Doc& o) { return &o != &d; });
				if (ImGui::MenuItem("Close to the Right", nullptr, false, i + 1 < (i32)s.docs.size()))
					toClose = docsWhere([&](i32 j, Doc&) { return j > i; });
				if (ImGui::MenuItem("Close Saved", nullptr, false, anySaved))
					toClose = docsWhere([](i32, Doc& o) { return !Dirty(o); });
				if (ImGui::MenuItem("Close All"))
					toClose = docsWhere([](i32, Doc&) { return true; });
				ImGui::Separator();
				if (ImGui::MenuItem("Copy Path")) ImGui::SetClipboardText(d.path.c_str());
				if (ImGui::MenuItem("Show in Assets", nullptr, false, !d.readOnly)) AssetsView::Reveal(d.path);
				ImGui::EndPopup();
			}
			if (selected)
			{
				s.activeDoc = i;
				EditorBody(d);
				ImGui::EndTabItem();
			}
			if (!keep)
				toClose = { &d };
		}

		// Keep the files in the order their tabs were dragged to (and remember it)
		if (ImGuiTabBar* bar = ImGui::GetCurrentTabBar())
		{
			auto order = [bar](const std::unique_ptr<Doc>& d)
			{
				ImGuiTabItem* tab = d->tabId != 0 ? ImGui::TabBarFindTabByID(bar, d->tabId) : nullptr;
				return tab != nullptr ? ImGui::TabBarGetTabOrder(bar, tab) : INT_MAX;
			};
			auto byTab = [&](const std::unique_ptr<Doc>& a, const std::unique_ptr<Doc>& b) { return order(a) < order(b); };
			if (!std::is_sorted(s.docs.begin(), s.docs.end(), byTab))
			{
				Doc* active = Active();
				std::stable_sort(s.docs.begin(), s.docs.end(), byTab);
				s.activeDoc = IndexOf(active);
				SaveSettings();
			}
		}
		ImGui::EndTabBar();
		if (!toClose.empty())
			RequestClose(toClose);
	}
	CloseModal();
	ImGui::End();
	PresentSearch();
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

// ---- Self-test ------------------------------------------------------------------------------------

namespace
{
	i32 s_checks = 0;
	i32 s_failures = 0;

	void Check(bool ok, const String& what)
	{
		++s_checks;
		if (ok)
			GAUNTLET_LOGI("  ok    {}", what);
		else
		{
			++s_failures;
			GAUNTLET_LOGE("  FAIL  {}", what);
		}
	}

	bool WriteRaw(const String& path, const String& text)
	{
		std::ofstream file(fs::u8path(path), std::ios::binary | std::ios::trunc);
		return file.write(text.data(), (std::streamsize)text.size()).good();
	}

	String ReadRaw(const String& path)
	{
		std::ifstream file(fs::u8path(path), std::ios::binary);
		return String((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	}

	bool Selected(TextEditor& ed, size_t line, size_t from, size_t to)
	{
		const auto sel = Ordered(ed.GetMainCursorSelection());
		return sel.start == DocPos(line, from) && sel.end == DocPos(line, to);
	}
}

bool ScriptView::RunSelfTest()
{
	auto& s = S();
	s_checks = 0;
	s_failures = 0;
	const bool started = s.session != nullptr; // run before the editor's first frame: set up here
	if (!started)
		Initialize();
	s.loading = true; // the open files and settings stay as they were

	const String dir = AssetsRoot() + "/.script-selftest";
	std::error_code ec{};
	fs::remove_all(fs::u8path(dir), ec);
	fs::create_directories(fs::u8path(dir), ec);
	const String wren = dir + "/ScriptEditorSelfTest.wren";
	const String txt = dir + "/notes.txt";
	const String md = dir + "/readme.md";
	WriteRaw(wren, "var Foo = 1\nvar foo = Foo + 2 // Foo\nSystem.print(\"F\xC3\xB6o foo\")\n");
	WriteRaw(txt, "zqxSelfTest one\r\nnothing\r\nzqxSelfTest two zqxSelfTest\r\n");
	WriteRaw(md, "# zqxSelfTest\n");

	GAUNTLET_LOGI("Script editor self-test");

	// Matching
	{
		Check(FindAll("Foo foo FOO", "foo", {}).size() == 3, "find ignores case by default");
		Check(FindAll("Foo foo FOO", "foo", { true, false }).size() == 1, "match case");
		Check(FindAll("foo food _foo foo", "foo", { false, true }).size() == 2, "whole words only");
		Check(FindAll("aaaa", "aa", {}).size() == 2, "matches don't overlap");
		const String t = "ab\nx\xC3\xB6y foo\n";
		const auto sel = ToSelections(t, FindAll(t, "foo", {}), 3);
		Check(sel.size() == 1 && sel[0].start == DocPos(1, 4) && sel[0].end == DocPos(1, 7), "match positions count characters, not bytes");
		Check(PassesFilter("Scripts/player.wren", "*.wren") && !PassesFilter("Scripts/notes.txt", "*.wren"), "file filter by extension");
		Check(PassesFilter("Scripts/notes.txt", "*.wren, scripts/") && !PassesFilter("Shaders/a.glsl", ".wren scripts/"), "file filter by folder");
		Check(PassesFilter("anything.md", "  "), "empty filter takes every file");
		bool shaders = true;
		for (const char* f : { "a.shader", "a.glsl", "a.slang", "a.hlsl", "a.ps3hb.cg", "a.vert", "a.frag", "A.SLANG" })
			shaders = shaders && CanOpen(String("Shaders/") + f);
		Check(shaders, "every kind of shader opens in the code editor");
		Check(CanOpen("Scripts/a.wren") && !CanOpen("Textures/a.png") && !CanOpen("Models/a.fbx"), "scripts open, binary assets don't");
	}

	const size_t before = s.docs.size();
	Doc* d = OpenDoc(wren, -1);
	Check(d != nullptr, "opens the scratch script");
	if (d != nullptr)
	{
		TextEditor& ed = Editor(*d);
		FindBar& f = s.find;

		// The find bar
		f = FindBar{};
		f.open = true;
		f.find = "foo";
		ed.SetCursor(DocPos(0, 0));
		RefreshMatches(*d, true);
		Check(f.matches.size() == 5, "find bar: 5 matches of foo");
		Check(f.matches.size() == 5 && f.matches[4].start == DocPos(2, 18), "find bar: a match after a non-ASCII letter is at the right column");
		FindStep(*d, true);
		Check(Selected(ed, 0, 4, 7) && CurrentMatch(*d) == 0, "next match from the top selects the first");
		FindStep(*d, false);
		Check(CurrentMatch(*d) == 4, "previous match from the first goes round to the last");
		FindStep(*d, true);
		Check(CurrentMatch(*d) == 0, "next match from the last goes round to the first");
		f.options.matchCase = true;
		RefreshMatches(*d);
		Check(f.matches.size() == 2, "find bar: match case leaves 2");
		f.options.matchCase = false;
		f.anchor = DocPos(1, 0);
		FindFromAnchor(*d);
		Check(Selected(ed, 1, 4, 7), "typing finds from where the cursor was");

		f.with = "bar";
		ReplaceOne(*d);
		Check(ed.GetLineText(1).rfind("var bar = Foo", 0) == 0, "replace changes the selected match");
		Check(Selected(ed, 1, 10, 13), "and selects the next one");
		Check(f.matches.size() == 4, "4 matches left");
		f.with = "";
		ReplaceAllInDoc(*d);
		Check(ed.GetText().find("oo") == String::npos || FindAll(ed.GetText(), "foo", {}).empty(), "replace all with nothing removes every match");
		ed.Undo();
		ed.Undo();
		Check(ed.GetLineText(1) == "var foo = Foo + 2 // Foo", "undo brings the replaced text back");
		CloseFind(nullptr);
		Check(f.doc == nullptr && f.matches.empty(), "closing the bar clears its highlights");

		// Duplicating lines
		const size_t lines = ed.GetLineCount();
		ed.SetCursor(DocPos(1, 2));
		DuplicateLines(ed, false);
		Check(ed.GetLineCount() == lines + 1 && ed.GetLineText(1) == ed.GetLineText(2), "duplicate line down copies the line");
		Check(ed.GetMainCursorPosition() == DocPos(2, 2), "and the cursor goes with the copy below");
		DuplicateLines(ed, true);
		Check(ed.GetLineCount() == lines + 2 && ed.GetMainCursorPosition() == DocPos(2, 2), "duplicate line up keeps the cursor on the upper copy");
		ed.Undo();
		ed.Undo();
		Check(ed.GetLineCount() == lines, "undo removes the copies");
		ed.SelectRegion(DocPos(0, 2), DocPos(2, 0));
		DuplicateLines(ed, false);
		Check(ed.GetLineCount() == lines + 2 && ed.GetLineText(2) == "var Foo = 1", "duplicating a selection copies its whole lines (not the line it ends at the start of)");
		ed.Undo();

		// Multiple cursors
		ed.SetCursor(DocPos(0, 5));
		SelectNextOccurrence(ed);
		Check(Selected(ed, 0, 4, 7) && ed.GetNumberOfCursors() == 1, "Ctrl+D with no selection selects the word");
		SelectNextOccurrence(ed);
		Check(ed.GetNumberOfCursors() == 2, "Ctrl+D again adds a cursor on the next match");
		ed.SetCursor(DocPos(0, 5));
		SelectAllOccurrences(ed);
		Check(ed.GetNumberOfCursors() == 3, "Ctrl+Shift+L puts a cursor on every match (case sensitive)");
		ed.ReplaceTextInAllCursors("Baz");
		Check(ed.GetLineText(0) == "var Baz = 1" && ed.GetLineText(1) == "var foo = Baz + 2 // Baz", "typing with several cursors edits each");
		ed.Undo();

		// The library's commands the menu and keys use
		ed.SetCursor(DocPos(0, 0));
		ed.ToggleComments();
		Check(ed.GetLineText(0).rfind("//", 0) == 0, "toggle comment comments the line");
		ed.ToggleComments();
		Check(ed.GetLineText(0) == "var Foo = 1", "and again uncomments it");
		ed.IndentLines();
		Check(ed.GetLineText(0) != "var Foo = 1" && ed.GetLineText(0).find("var Foo = 1") != String::npos, "indent");
		ed.DeindentLines();
		Check(ed.GetLineText(0) == "var Foo = 1", "outdent");
		ed.SetCursor(DocPos(0, 0));
		MoveLines(ed, false);
		Check(ed.GetLineText(1) == "var Foo = 1" && ed.GetLineText(0) == "var foo = Foo + 2 // Foo", "move line down (cursor at the line's start)");
		Check(ed.GetMainCursorPosition() == DocPos(1, 0), "the cursor moves with it");
		MoveLines(ed, true);
		Check(ed.GetLineText(0) == "var Foo = 1" && ed.GetLineText(1) == "var foo = Foo + 2 // Foo", "move line up");
		MoveLines(ed, true);
		Check(ed.GetLineText(0) == "var Foo = 1", "the first line doesn't move up");
		ed.SelectRegion(DocPos(0, 3), DocPos(1, 3));
		MoveLines(ed, false);
		Check(ed.GetLineText(0).rfind("System.print", 0) == 0 && ed.GetLineText(1) == "var Foo = 1" &&
			Ordered(ed.GetMainCursorSelection()).start == DocPos(1, 3), "moving a selection moves its lines and keeps it selected");
		ed.Undo();
		Check(ed.GetLineText(0) == "var Foo = 1" && ed.GetLineText(2).rfind("System.print", 0) == 0, "undo moves them back");
		ed.SetCursor(DocPos(1, 0));
		DeleteLines(ed);
		Check(ed.GetLineCount() == lines - 1 && ed.GetLineText(1).rfind("System.print", 0) == 0 && ed.GetMainCursorPosition() == DocPos(1, 0),
			"delete line (cursor at the line's start)");
		ed.Undo();
		ed.SelectRegion(DocPos(0, 2), DocPos(1, 4));
		DeleteLines(ed);
		Check(ed.GetLineCount() == lines - 2 && ed.GetLineText(0).rfind("System.print", 0) == 0, "delete the selected lines");
		ed.Undo();
		Check(ed.GetLineText(0) == "var Foo = 1" && ed.GetLineCount() == lines, "undo brings them back");
		GoToLine(*d, 3, 5);
		Check(ed.GetMainCursorPosition() == DocPos(2, 4), "go to line:column");
		GoToLine(*d, 999, 0);
		Check(ed.GetMainCursorPosition().line == ed.GetLineCount() - 1, "go to a line past the end goes to the last");
		const auto keys = ed.GetKeyMappings();
		const bool findKeyFree = std::none_of(keys.begin(), keys.end(), [](const TextEditor::KeyMapping& k) { return k.keychord == (ImGuiMod_Ctrl | ImGuiKey_F); });
		Check(findKeyFree, "Ctrl+F is the script editor's, not the text editor's own find window");
	}

	// Find in Files
	{
		ProjectSearch& p = s.search;
		p = ProjectSearch{};
		p.find = "zqxSelfTest";
		RunProjectSearch();
		i32 mine = 0;
		for (const auto& r : p.results)
			if (r.path.find("/.script-selftest/") != String::npos)
				mine += (i32)r.hits.size();
		Check(mine == 4, "find in files finds the 4 matches in the scratch files");
		p.files = "*.txt";
		RunProjectSearch();
		Check(p.results.size() == 1 && p.results[0].path == txt && p.total == 3, "only *.txt files");
		Check(p.total == 3 && p.results[0].hits[2].line == 3 && p.results[0].hits[2].column == 16, "with the line and column of each match");

		// An open file's unsaved text is searched, and replaced in the editor
		if (d != nullptr)
		{
			Editor(*d).SetCursor(DocPos(0, 0));
			Editor(*d).InsertSectionText(DocPos(0, 0), "// zqxSelfTest\n");
		}
		p.files = ".script-selftest/";
		p.with = "zqxDone";
		RunProjectSearch();
		Check(p.total == 5 && p.results.size() == 3, "an open file's unsaved changes are searched");
		ReplaceInFiles();
		Check(ReadRaw(txt) == "zqxDone one\r\nnothing\r\nzqxDone two zqxDone\r\n", "replace in files writes closed files, keeping their line endings");
		Check(ReadRaw(md) == "# zqxDone\n", "every closed file");
		if (d != nullptr)
		{
			Check(Editor(*d).GetLineText(0) == "// zqxDone" && Dirty(*d), "an open file changes in the editor, unsaved");
			Check(ReadRaw(wren).find("zqx") == String::npos, "and not on disk");
		}
		Check(p.total == 0, "searching again finds nothing left");
	}

	// Closing tabs
	{
		Doc* a = OpenDoc(txt, -1);
		Doc* b = OpenDoc(md, -1);
		Check(a != nullptr && b != nullptr && s.docs.size() == before + 3, "three scratch files open");
		if (a != nullptr && b != nullptr && d != nullptr)
		{
			RequestClose({ a, b, d });
			Check(IndexOf(a) < 0 && IndexOf(b) < 0, "closing saved files closes them");
			Check(IndexOf(d) >= 0 && s.closing.size() == 1 && s.openCloseModal, "a file with changes asks first");
			s.closing.clear();
			s.openCloseModal = false;
			CloseDocNow(d);
			d = nullptr;
		}
		Check(s.docs.size() == before, "the scratch files are closed");
	}

	s.find = FindBar{};
	s.search = ProjectSearch{};
	fs::remove_all(fs::u8path(dir), ec);
	s.loading = false;
	if (!started)
		Shutdown();
	GAUNTLET_LOGI("Script editor self-test: {} checks, {} failed", s_checks, s_failures);
	return s_failures == 0;
}
