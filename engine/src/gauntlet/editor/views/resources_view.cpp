#include "gauntlet/editor/views/resources_view.hpp"
#include "gauntlet/editor/views/assets_view.hpp"

#include <gauntlet/engine/core/asset_registry.hpp>
#include <gauntlet/engine/core/resource.hpp>
#include <gauntlet/engine/containers/hash_map.hpp>

#include <imgui.h>
#include <IconsFontAwesome5.h>

#include <algorithm>
#include <cstdio>
#include <cfloat>
#include <cstring>
#include <unordered_set>

// Four tabs over the resource cache and the asset registry, and one detail panel under them for
// the selected asset. The tables are snapshots, refreshed when the cache or registry changes (and
// a few times a second for ages), so drawing never walks the cache while it is being changed.

namespace
{
	enum class Tab { LOADED, REGISTRY, PROBLEMS, HISTORY };

	AssetId s_selected;
	ResourceHandle s_selectedHandle;	// for memory resources, which have no id
	bool s_showRequest = false;
	bool s_focusRegistry = false;

	// Loaded
	List<ResourceInfo> s_loaded;
	u64 s_loadedRevision = 0;
	f64 s_loadedTime = -1.0;
	bool s_loadedSortDirty = true;

	// Registry
	List<AssetRecord> s_records;
	u64 s_recordsRevision = 0;
	HashMap<AssetId, SizeType> s_referencedByCount;
	bool s_recordsSortDirty = true;

	// Shared filters
	ImGuiTextFilter s_filter;
	String s_typeFilter;			// "" for every type
	bool s_onlySelected = false;	// History: only the selected asset

	String HumanSize(SizeType bytes)
	{
		char text[32];
		if (bytes == 0)
			return "-";
		if (bytes < 1024)
			std::snprintf(text, sizeof(text), "%d B", (int)bytes);
		else if (bytes < 1024 * 1024)
			std::snprintf(text, sizeof(text), "%.1f KB", bytes / 1024.0);
		else
			std::snprintf(text, sizeof(text), "%.1f MB", bytes / (1024.0 * 1024.0));
		return text;
	}

	String Age(f64 seconds)
	{
		char text[32];
		if (seconds < 60.0)
			std::snprintf(text, sizeof(text), "%.0f s", seconds);
		else if (seconds < 3600.0)
			std::snprintf(text, sizeof(text), "%.0f min", seconds / 60.0);
		else
			std::snprintf(text, sizeof(text), "%.1f h", seconds / 3600.0);
		return text;
	}

	const char* KindName(const AssetRecord& rec)
	{
		if (rec.IsSubresource())
			return "Inline";
		if (rec.legacy)
			return "No header yet";
		switch (rec.kind)
		{
		case AssetHeaderKind::JSON: return "JSON";
		case AssetHeaderKind::BINARY: return "Binary";
		case AssetHeaderKind::COMMENT: return "Text";
		case AssetHeaderKind::EXTERNAL: return "By path";
		case AssetHeaderKind::NAMED: return "By name";
		default: return "-";
		}
	}

	ImVec4 StateColor(ResourceState state)
	{
		switch (state)
		{
		case ResourceState::LOADED: return ImVec4(0.55f, 0.85f, 0.55f, 1.0f);
		case ResourceState::FAILED: return ImVec4(0.95f, 0.45f, 0.40f, 1.0f);
		case ResourceState::MISSING: return ImVec4(0.95f, 0.75f, 0.35f, 1.0f);
		default: return ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
		}
	}

	String HoldersText(const ResourceInfo& info)
	{
		String text;
		for (const auto& [owner, count] : info.holders)
		{
			if (!text.empty())
				text += ", ";
			const String& name = ResourceCache::GetOwnerName(owner);
			text += name.empty() ? String("unknown") : name;
			if (count > 1)
				text += " x" + std::to_string(count);
		}
		return text;
	}

	void SelectAsset(const AssetId& id, ResourceHandle handle = ResourceHandle())
	{
		s_selected = id;
		s_selectedHandle = id.IsValid() ? ResourceHandle() : handle;
	}

	bool IsSelected(const AssetId& id, ResourceHandle handle)
	{
		if (id.IsValid())
			return id == s_selected;
		return handle.IsValid() && handle == s_selectedHandle;
	}

	// A clickable path that selects an asset.
	void AssetLink(const AssetId& id, const String& label)
	{
		ImGui::PushID(&id);
		if (ImGui::Selectable(label.c_str(), IsSelected(id, ResourceHandle())))
			SelectAsset(id);
		ImGui::PopID();
	}

	// Filters ------------------------------------------------------------------

	void TypeCombo(const List<String>& types)
	{
		ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.0f);
		if (ImGui::BeginCombo("##type", s_typeFilter.empty() ? "All types" : s_typeFilter.c_str()))
		{
			if (ImGui::Selectable("All types", s_typeFilter.empty()))
				s_typeFilter.clear();
			for (const String& type : types)
				if (ImGui::Selectable(type.c_str(), s_typeFilter == type))
					s_typeFilter = type;
			ImGui::EndCombo();
		}
	}

	void SearchBox()
	{
		ImGui::SameLine();
		s_filter.Draw(ICON_FA_SEARCH "##search", ImGui::GetFontSize() * 14.0f);
	}

	bool Passes(const String& type, const String& path)
	{
		if (!s_typeFilter.empty() && type != s_typeFilter)
			return false;
		return s_filter.PassFilter(path.c_str()) || s_filter.PassFilter(type.c_str());
	}

	// Loaded --------------------------------------------------------------------

	void RefreshLoaded()
	{
		const f64 now = ResourceCache::GetTime();
		if (ResourceCache::GetRevision() == s_loadedRevision && now - s_loadedTime < 0.5)
			return;
		s_loadedRevision = ResourceCache::GetRevision();
		s_loadedTime = now;
		s_loaded.clear();
		ResourceCache::ForEach([](const ResourceInfo& info) { s_loaded.push_back(info); });
		s_loadedSortDirty = true;
	}

	void SortLoaded(const ImGuiTableSortSpecs* specs)
	{
		if (!specs || specs->SpecsCount == 0)
			return;
		const ImGuiTableColumnSortSpecs& spec = specs->Specs[0];
		const bool ascending = spec.SortDirection == ImGuiSortDirection_Ascending;
		const auto less = [&](const ResourceInfo& a, const ResourceInfo& b)
		{
			bool less = false;
			switch (spec.ColumnIndex)
			{
			case 0: less = a.path < b.path; break;
			case 1: less = a.type < b.type; break;
			case 2: less = a.state < b.state; break;
			case 3: less = a.origin < b.origin; break;
			case 4: less = a.refCount < b.refCount; break;
			case 5: less = a.holders.size() < b.holders.size(); break;
			case 6: less = a.loadedAt > b.loadedAt; break;	// age: newest first
			case 7: less = a.loadMs < b.loadMs; break;
			case 8: less = a.bytes < b.bytes; break;
			}
			return less;
		};
		std::stable_sort(s_loaded.begin(), s_loaded.end(), [&](const ResourceInfo& a, const ResourceInfo& b)
		{
			return ascending ? less(a, b) : less(b, a);
		});
	}

	void DrawLoaded()
	{
		RefreshLoaded();

		List<String> types;
		for (const ResourceTypeInfo* info : ResourceCache::GetTypes())
			types.push_back(info->name);
		std::sort(types.begin(), types.end());
		TypeCombo(types);
		SearchBox();

		SizeType loaded = 0, failed = 0, missing = 0, bytes = 0;
		for (const ResourceInfo& info : s_loaded)
		{
			loaded += info.state == ResourceState::LOADED;
			failed += info.state == ResourceState::FAILED;
			missing += info.state == ResourceState::MISSING;
			bytes += info.bytes;
		}
		ImGui::SameLine();
		ImGui::TextDisabled("%d loaded, %d failed, %d missing, %s", (int)loaded, (int)failed, (int)missing, HumanSize(bytes).c_str());

		List<const ResourceInfo*> rows;
		const f64 now = ResourceCache::GetTime();
		const ImGuiTableFlags flags = ImGuiTableFlags_Resizable | ImGuiTableFlags_Sortable | ImGuiTableFlags_RowBg
			| ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Hideable | ImGuiTableFlags_SizingStretchProp;
		if (!ImGui::BeginTable("##loaded", 9, flags))
			return;
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableSetupColumn("Asset", ImGuiTableColumnFlags_DefaultSort, 4.0f);
		ImGui::TableSetupColumn("Type", 0, 1.0f);
		ImGui::TableSetupColumn("State", 0, 1.0f);
		ImGui::TableSetupColumn("Origin", 0, 1.0f);
		ImGui::TableSetupColumn("Refs", ImGuiTableColumnFlags_PreferSortDescending, 0.6f);
		ImGui::TableSetupColumn("Holders", ImGuiTableColumnFlags_PreferSortDescending, 3.0f);
		ImGui::TableSetupColumn("Age", 0, 0.8f);
		ImGui::TableSetupColumn("Load ms", ImGuiTableColumnFlags_PreferSortDescending, 0.8f);
		ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_PreferSortDescending, 0.8f);
		ImGui::TableHeadersRow();

		if (ImGuiTableSortSpecs* specs = ImGui::TableGetSortSpecs())
		{
			if (specs->SpecsDirty || s_loadedSortDirty)
			{
				SortLoaded(specs);
				specs->SpecsDirty = false;
				s_loadedSortDirty = false;
			}
		}
		for (const ResourceInfo& info : s_loaded)
			if (Passes(info.type, info.path))
				rows.push_back(&info);

		ImGuiListClipper clipper;
		clipper.Begin((int)rows.size());
		while (clipper.Step())
		{
			for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++)
			{
				const ResourceInfo& info = *rows[i];
				ImGui::TableNextRow();
				ImGui::PushID(i);
				ImGui::TableNextColumn();
				const String label = info.path.empty() ? info.id.ToString() : info.path;
				if (ImGui::Selectable(label.c_str(), IsSelected(info.id, info.handle), ImGuiSelectableFlags_SpanAllColumns))
					SelectAsset(info.id, info.handle);
				if (info.pendingUnload && ImGui::IsItemHovered())
					ImGui::SetTooltip("Unreferenced: unloads at the end of this frame");
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(info.type.c_str());
				ImGui::TableNextColumn();
				ImGui::TextColored(StateColor(info.state), "%s", ResourceStateName(info.state));
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(ResourceOriginName(info.origin));
				ImGui::TableNextColumn();
				ImGui::Text("%u", info.refCount);
				ImGui::TableNextColumn();
				const String holders = HoldersText(info);
				ImGui::TextUnformatted(holders.c_str());
				if (!holders.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
					ImGui::SetTooltip("%s", holders.c_str());
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(info.state == ResourceState::LOADED ? Age(now - info.loadedAt).c_str() : "-");
				ImGui::TableNextColumn();
				if (info.loadMs > 0.0)
					ImGui::Text("%.1f", info.loadMs);
				else
					ImGui::TextDisabled("-");
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(HumanSize(info.bytes).c_str());
				ImGui::PopID();
			}
		}
		ImGui::EndTable();
	}

	// Registry ------------------------------------------------------------------

	void RefreshRecords()
	{
		if (AssetRegistry::GetRevision() == s_recordsRevision && !s_records.empty())
			return;
		s_recordsRevision = AssetRegistry::GetRevision();
		s_records.clear();
		s_referencedByCount.clear();
		AssetRegistry::ForEach([](const AssetRecord& rec)
		{
			s_records.push_back(rec);
			for (const AssetId& ref : rec.references)
				s_referencedByCount[ref]++;
		});
		s_recordsSortDirty = true;
	}

	SizeType ReferencedByCount(const AssetId& id)
	{
		const auto it = s_referencedByCount.find(id);
		return it == s_referencedByCount.end() ? 0 : it->second;
	}

	void SortRecords(const ImGuiTableSortSpecs* specs)
	{
		if (!specs || specs->SpecsCount == 0)
			return;
		const ImGuiTableColumnSortSpecs& spec = specs->Specs[0];
		const bool ascending = spec.SortDirection == ImGuiSortDirection_Ascending;
		std::stable_sort(s_records.begin(), s_records.end(), [&](const AssetRecord& a, const AssetRecord& b)
		{
			int order = 0;
			switch (spec.ColumnIndex)
			{
			case 0: order = a.DisplayPath() < b.DisplayPath() ? -1 : (b.DisplayPath() < a.DisplayPath() ? 1 : 0); break;
			case 1: order = a.type < b.type ? -1 : (b.type < a.type ? 1 : 0); break;
			case 2: order = strcmp(KindName(a), KindName(b)); break;
			case 3: order = (int)a.references.size() - (int)b.references.size(); break;
			case 4: order = (int)ReferencedByCount(a.id) - (int)ReferencedByCount(b.id); break;
			}
			return ascending ? order < 0 : order > 0;
		});
	}

	void DrawRegistry()
	{
		RefreshRecords();

		List<String> types;
		{
			std::unordered_set<String> seen;
			for (const AssetRecord& rec : s_records)
				if (seen.insert(rec.type).second)
					types.push_back(rec.type);
			std::sort(types.begin(), types.end());
		}
		TypeCombo(types);
		SearchBox();
		ImGui::SameLine();
		ImGui::TextDisabled("%d assets", (int)s_records.size());

		const ImGuiTableFlags flags = ImGuiTableFlags_Resizable | ImGuiTableFlags_Sortable | ImGuiTableFlags_RowBg
			| ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp;
		if (!ImGui::BeginTable("##registry", 5, flags))
			return;
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableSetupColumn("Asset", ImGuiTableColumnFlags_DefaultSort, 5.0f);
		ImGui::TableSetupColumn("Type", 0, 1.0f);
		ImGui::TableSetupColumn("Header", 0, 1.0f);
		ImGui::TableSetupColumn("Uses", ImGuiTableColumnFlags_PreferSortDescending, 0.6f);
		ImGui::TableSetupColumn("Used by", ImGuiTableColumnFlags_PreferSortDescending, 0.6f);
		ImGui::TableHeadersRow();

		if (ImGuiTableSortSpecs* specs = ImGui::TableGetSortSpecs())
		{
			if (specs->SpecsDirty || s_recordsSortDirty)
			{
				SortRecords(specs);
				specs->SpecsDirty = false;
				s_recordsSortDirty = false;
			}
		}

		List<const AssetRecord*> rows;
		for (const AssetRecord& rec : s_records)
			if (Passes(rec.type, rec.DisplayPath()))
				rows.push_back(&rec);

		// Scroll to the selection once when another panel selected something.
		int scrollTo = -1;
		if (s_focusRegistry)
		{
			for (int i = 0; i < (int)rows.size(); i++)
				if (rows[i]->id == s_selected)
					scrollTo = i;
			s_focusRegistry = false;
		}

		ImGuiListClipper clipper;
		clipper.Begin((int)rows.size());
		if (scrollTo >= 0)
			clipper.IncludeItemByIndex(scrollTo);
		while (clipper.Step())
		{
			for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++)
			{
				const AssetRecord& rec = *rows[i];
				ImGui::TableNextRow();
				ImGui::PushID(i);
				ImGui::TableNextColumn();
				if (ImGui::Selectable(rec.DisplayPath().c_str(), rec.id == s_selected, ImGuiSelectableFlags_SpanAllColumns))
					SelectAsset(rec.id);
				if (i == scrollTo)
					ImGui::SetScrollHereY(0.5f);
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(rec.type.c_str());
				ImGui::TableNextColumn();
				if (rec.legacy)
					ImGui::TextColored(StateColor(ResourceState::MISSING), "%s", KindName(rec));
				else
					ImGui::TextDisabled("%s", KindName(rec));
				ImGui::TableNextColumn();
				ImGui::Text("%d", (int)rec.references.size());
				ImGui::TableNextColumn();
				ImGui::Text("%d", (int)ReferencedByCount(rec.id));
				ImGui::PopID();
			}
		}
		ImGui::EndTable();
	}

	// Problems ------------------------------------------------------------------

	void DrawProblems()
	{
		const List<AssetProblem> problems = AssetRegistry::GetProblems();
		SearchBox();
		ImGui::SameLine();
		if (problems.empty())
			ImGui::TextDisabled("No problems");
		else
			ImGui::TextDisabled("%d problems", (int)problems.size());

		const ImGuiTableFlags flags = ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY
			| ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp;
		if (!ImGui::BeginTable("##problems", 3, flags))
			return;
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableSetupColumn("Problem", 0, 1.2f);
		ImGui::TableSetupColumn("In", 0, 3.0f);
		ImGui::TableSetupColumn("Detail", 0, 4.0f);
		ImGui::TableHeadersRow();
		for (int i = 0; i < (int)problems.size(); i++)
		{
			const AssetProblem& problem = problems[i];
			const String detail = problem.id.IsValid() && problem.kind == AssetProblemKind::MISSING_REFERENCE
				? problem.detail + " (" + problem.id.ToString() + ")" : problem.detail;
			if (!s_filter.PassFilter(problem.path.c_str()) && !s_filter.PassFilter(detail.c_str()))
				continue;
			ImGui::TableNextRow();
			ImGui::PushID(i);
			ImGui::TableNextColumn();
			ImGui::TextColored(StateColor(ResourceState::MISSING), "%s", AssetProblemKindName(problem.kind));
			ImGui::TableNextColumn();
			// Select the file the problem is in (the referencing file for missing references).
			const AssetId inId = AssetRegistry::Resolve(problem.path);
			if (ImGui::Selectable(problem.path.c_str(), inId.IsValid() && inId == s_selected, ImGuiSelectableFlags_SpanAllColumns))
				SelectAsset(inId.IsValid() ? inId : problem.id);
			ImGui::TableNextColumn();
			ImGui::TextWrapped("%s", detail.c_str());
			ImGui::PopID();
		}
		ImGui::EndTable();
	}

	// History -------------------------------------------------------------------

	void DrawHistory()
	{
		const List<ResourceEvent> events = ResourceCache::GetEvents();
		SearchBox();
		ImGui::SameLine();
		ImGui::Checkbox("Selected asset only", &s_onlySelected);
		ImGui::SameLine();
		ImGui::TextDisabled("%d events", (int)events.size());

		List<const ResourceEvent*> rows;
		for (auto it = events.rbegin(); it != events.rend(); ++it)	// newest first
		{
			if (s_onlySelected && it->id != s_selected)
				continue;
			const String& owner = ResourceCache::GetOwnerName(it->owner);
			if (!s_filter.PassFilter(it->path.c_str()) && !s_filter.PassFilter(it->type.c_str()) && !s_filter.PassFilter(owner.c_str())
				&& !s_filter.PassFilter(ResourceEventKindName(it->kind)))
				continue;
			rows.push_back(&*it);
		}

		const ImGuiTableFlags flags = ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY
			| ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp;
		if (!ImGui::BeginTable("##history", 7, flags))
			return;
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableSetupColumn("Time", 0, 0.7f);
		ImGui::TableSetupColumn("Frame", 0, 0.6f);
		ImGui::TableSetupColumn("Event", 0, 0.8f);
		ImGui::TableSetupColumn("Type", 0, 0.8f);
		ImGui::TableSetupColumn("Asset", 0, 4.0f);
		ImGui::TableSetupColumn("Owner", 0, 2.5f);
		ImGui::TableSetupColumn("ms", 0, 0.5f);
		ImGui::TableHeadersRow();

		ImGuiListClipper clipper;
		clipper.Begin((int)rows.size());
		while (clipper.Step())
		{
			for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++)
			{
				const ResourceEvent& ev = *rows[i];
				ImGui::TableNextRow();
				ImGui::PushID(i);
				ImGui::TableNextColumn();
				ImGui::Text("%.2f", ev.time);
				ImGui::TableNextColumn();
				ImGui::Text("%llu", (unsigned long long)ev.frame);
				ImGui::TableNextColumn();
				const bool bad = ev.kind == ResourceEvent::Kind::FAIL || ev.kind == ResourceEvent::Kind::MISSING || ev.kind == ResourceEvent::Kind::LEAK;
				if (bad)
					ImGui::TextColored(StateColor(ResourceState::FAILED), "%s", ResourceEventKindName(ev.kind));
				else
					ImGui::TextUnformatted(ResourceEventKindName(ev.kind));
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(ev.type.c_str());
				ImGui::TableNextColumn();
				if (ImGui::Selectable(ev.path.c_str(), ev.id.IsValid() && ev.id == s_selected, ImGuiSelectableFlags_SpanAllColumns))
					SelectAsset(ev.id);
				ImGui::TableNextColumn();
				const String& owner = ResourceCache::GetOwnerName(ev.owner);
				ImGui::TextUnformatted(owner.c_str());
				ImGui::TableNextColumn();
				if (ev.ms > 0.0)
					ImGui::Text("%.1f", ev.ms);
				ImGui::PopID();
			}
		}
		ImGui::EndTable();
	}

	// Detail --------------------------------------------------------------------

	void Fact(const char* label, const String& value)
	{
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		ImGui::TextDisabled("%s", label);
		ImGui::TableNextColumn();
		ImGui::TextWrapped("%s", value.c_str());
	}

	void DrawDetail()
	{
		const AssetRecord* rec = s_selected.IsValid() ? AssetRegistry::Find(s_selected) : nullptr;
		const ResourceInfo* entry = nullptr;
		for (const ResourceInfo& info : s_loaded)
			if (IsSelected(info.id, info.handle))
				entry = &info;

		if (!rec && !entry)
		{
			if (s_selected.IsValid())
				ImGui::TextDisabled("No asset has the id %s", s_selected.ToString().c_str());
			else
				ImGui::TextDisabled("Select an asset to see its header, holders and references.");
			return;
		}

		const String path = rec ? rec->DisplayPath() : entry->path;
		ImGui::TextUnformatted(path.c_str());
		ImGui::SameLine();
		ImGui::TextDisabled("%s", rec ? rec->type.c_str() : entry->type.c_str());

		if (rec && !rec->IsSubresource())
		{
			if (ImGui::SmallButton(ICON_FA_FOLDER_OPEN " Show in Assets"))
				AssetsView::Reveal(rec->path);
			ImGui::SameLine();
		}
		if (s_selected.IsValid())
		{
			if (ImGui::SmallButton(ICON_FA_COPY " Copy id"))
				ImGui::SetClipboardText(s_selected.ToString().c_str());
			ImGui::SameLine();
		}
		if (entry && entry->origin == ResourceOrigin::FILE && entry->state != ResourceState::MISSING)
		{
			if (ImGui::SmallButton(ICON_FA_SYNC " Reload"))
				ResourceCache::Reload(entry->id);
			ImGui::SameLine();
		}
		ImGui::NewLine();

		if (ImGui::BeginTable("##facts", 2, ImGuiTableFlags_SizingStretchProp))
		{
			ImGui::TableSetupColumn("##label", ImGuiTableColumnFlags_WidthFixed);
			ImGui::TableSetupColumn("##value", ImGuiTableColumnFlags_WidthStretch);
			if (s_selected.IsValid())
				Fact("Id", s_selected.ToString());
			if (rec)
			{
				if (rec->IsSubresource())
					Fact("Header", "Inline in " + rec->path + " as \"" + rec->name + "\"");
				else if (rec->IsExternal())
					Fact("Header", "None: someone else's format, found by its path");
				else if (rec->IsNamed())
					Fact("Header", rec->formerId.IsValid() ? "An old one, still answering to " + rec->formerId.ToString() + " (File > Convert removes it)"
						: String("None: found by its file name, which is unique in the project"));
				else if (rec->legacy)
					Fact("Header", "None yet: found by its path until the project is converted");
				else
					Fact("Header", KindName(*rec));
				if (!rec->sourcePath.empty())
					Fact("Imported from", rec->sourcePath + (rec->sourceKey.empty() ? String() : "  (" + rec->sourceKey + ")"));
			}
			if (entry)
			{
				Fact("State", String(ResourceStateName(entry->state)) + (entry->pendingUnload ? ", unloads at the end of the frame" : ""));
				Fact("Origin", ResourceOriginName(entry->origin));
				Fact("References", std::to_string(entry->refCount));
				if (entry->state == ResourceState::LOADED)
				{
					char text[96];
					std::snprintf(text, sizeof(text), "%s ago, in %.1f ms", Age(ResourceCache::GetTime() - entry->loadedAt).c_str(), entry->loadMs);
					Fact("Loaded", text);
				}
				if (entry->bytes)
					Fact("Size", HumanSize(entry->bytes));
			}
			else
			{
				Fact("State", "Not loaded");
			}
			ImGui::EndTable();
		}

		if (entry && !entry->holders.empty())
		{
			ImGui::SetNextItemOpen(true, ImGuiCond_Once);
			if (ImGui::TreeNode("##holders", "Held by (%d)", (int)entry->holders.size()))
			{
				for (const auto& [owner, count] : entry->holders)
				{
					const String& name = ResourceCache::GetOwnerName(owner);
					ImGui::BulletText("%s%s", name.empty() ? "unknown" : name.c_str(), count > 1 ? (" x" + std::to_string(count)).c_str() : "");
				}
				ImGui::TreePop();
			}
		}

		if (rec && !rec->references.empty())
		{
			if (ImGui::TreeNode("##uses", "Uses (%d)", (int)rec->references.size()))
			{
				for (const AssetId& ref : rec->references)
				{
					const AssetRecord* target = AssetRegistry::Find(ref);
					AssetLink(ref, target ? target->DisplayPath() : "missing " + ref.ToString());
				}
				ImGui::TreePop();
			}
		}

		if (s_selected.IsValid())
		{
			const List<AssetId> users = AssetRegistry::GetReferencedBy(s_selected);
			ImGui::SetNextItemOpen(true, ImGuiCond_Once);
			if (ImGui::TreeNode("##usedby", "Used by (%d)", (int)users.size()))
			{
				if (users.empty())
					ImGui::TextDisabled(rec && rec->IsPathBased() ? "Nothing refers to it by id (references to it use its path)" : "Nothing refers to it");
				for (const AssetId& user : users)
				{
					const AssetRecord* from = AssetRegistry::Find(user);
					AssetLink(user, from ? from->DisplayPath() : user.ToString());
				}
				ImGui::TreePop();
			}
		}
	}
}

void ResourcesView::Select(const AssetId& id)
{
	SelectAsset(id);
	s_showRequest = true;
	s_focusRegistry = true;
}

bool ResourcesView::ConsumeShowRequest()
{
	const bool request = s_showRequest;
	s_showRequest = false;
	return request;
}

void ResourcesView::Present(bool& show)
{
	const float em = ImGui::GetFontSize();
	ImGui::SetNextWindowSize(ImVec2(em * 60.0f, em * 40.0f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSizeConstraints(ImVec2(em * 24.0f, em * 16.0f), ImVec2(FLT_MAX, FLT_MAX));
	if (!ImGui::Begin(ICON_FA_CUBES " Resources", &show))
	{
		ImGui::End();
		return;
	}

	// The loaded snapshot also feeds the detail panel, whatever the tab.
	RefreshLoaded();

	const float detailHeight = ImGui::GetContentRegionAvail().y * 0.38f;
	ImGui::BeginChild("##tabs", ImVec2(0, -detailHeight));
	if (ImGui::BeginTabBar("##resourceTabs"))
	{
		if (ImGui::BeginTabItem("Loaded"))
		{
			DrawLoaded();
			ImGui::EndTabItem();
		}
		const ImGuiTabItemFlags registryFlags = s_focusRegistry ? ImGuiTabItemFlags_SetSelected : 0;
		if (ImGui::BeginTabItem("Registry", nullptr, registryFlags))
		{
			DrawRegistry();
			ImGui::EndTabItem();
		}
		const SizeType problemCount = AssetRegistry::GetProblems().size();
		const String problemsLabel = problemCount ? "Problems (" + std::to_string(problemCount) + ")###problems" : String("Problems###problems");
		if (ImGui::BeginTabItem(problemsLabel.c_str()))
		{
			DrawProblems();
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("History"))
		{
			DrawHistory();
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
	ImGui::EndChild();

	ImGui::Separator();
	ImGui::BeginChild("##detail", ImVec2(0, 0));
	DrawDetail();
	ImGui::EndChild();

	ImGui::End();
}
