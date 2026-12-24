#include "gauntlet/editor/views/asset_inspector.hpp"
#include "gauntlet/editor/views/resources_view.hpp"
#include "gauntlet/editor/views/assets_view.hpp"
#include "gauntlet/editor/views/script_view.hpp"
#include "gauntlet/editor/views/asset_editor_view.hpp"
#include "gauntlet/editor/core/asset_importer.hpp"
#include "gauntlet/editor/core/toolbar.hpp"
#include "gauntlet/editor/core/texture_cook.hpp"
#include <gauntlet/engine/core/texture_codec.hpp>

#include <gauntlet/engine/core/macros.hpp>
#include <gauntlet/engine/core/asset_registry.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/core/resource.hpp>
#include <gauntlet/engine/modules/audio.hpp>
#include <gauntlet/engine/modules/graphics/backend/graphics_opengl.hpp>
#include <gauntlet/framework/resources/animation.hpp>
#include <gauntlet/framework/resources/mesh.hpp>
#include <gauntlet/framework/resources/shader.hpp>
#include <gauntlet/framework/resources/skeleton.hpp>
#include <gauntlet/framework/resources/texture.hpp>

#include <imgui.h>
#include <IconsFontAwesome5.h>
#include <stb_image.h>

#include <algorithm>
#include <functional>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>

namespace fs = std::filesystem;

// What the inspector shows about the selected file; rebuilt when the selection changes.
struct AssetInfo
{
	String path;
	u64 bytes = 0;
	String modified;
	List<std::pair<String, String>> facts; // label, value
	List<String> items;                    // classes, channels, bones, properties...
	String itemsLabel;
	String preview;                        // text files
	Resource<Texture> texture;             // .texture
	Resource<Mesh> mesh;
	Resource<Animation> animation;
	Resource<Skeleton> skeleton;
	Resource<Shader> shader;
};
static AssetInfo g_info;

static String HumanSize(u64 bytes)
{
	char buf[32];
	if (bytes < 1024) snprintf(buf, sizeof(buf), "%llu B", (unsigned long long)bytes);
	else if (bytes < 1024 * 1024) snprintf(buf, sizeof(buf), "%.1f KB", bytes / 1024.0);
	else snprintf(buf, sizeof(buf), "%.1f MB", bytes / (1024.0 * 1024.0));
	return buf;
}

static String ReadText(const String& path, SizeType maxBytes)
{
	std::ifstream file(File::GetPath(path), std::ios::binary);
	String text(maxBytes, '\0');
	file.read(text.data(), (std::streamsize)maxBytes);
	text.resize((SizeType)file.gcount());
	return text;
}

static void Fact(const String& label, const String& value)
{
	g_info.facts.emplace_back(label, value);
}

static String Num(f64 value, int decimals = 0)
{
	char buf[32];
	snprintf(buf, sizeof(buf), "%.*f", decimals, value);
	return buf;
}

static bool IsTextFile(const String& ext)
{
	return ext == "wren" || ext == "shader" || ext == "glsl" || ext == "txt" || ext == "json" || ext == "md";
}

static void Build(const Asset& asset)
{
	g_info = AssetInfo();
	g_info.path = asset.path;

	std::error_code ec;
	const fs::path full = fs::u8path(File::GetPath(asset.path));
	if (!asset.isDirectory)
		g_info.bytes = fs::file_size(full, ec);
	const auto time = fs::last_write_time(full, ec);
	if (!ec)
	{
		const auto sys = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
			time - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
		const std::time_t t = std::chrono::system_clock::to_time_t(sys);
		char buf[64];
		std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", std::localtime(&t));
		g_info.modified = buf;
	}

	const String& ext = asset.extension;
	if (asset.isDirectory)
	{
		SizeType files = 0, folders = 0;
		u64 total = 0;
		for (const auto& entry : fs::recursive_directory_iterator(full, ec))
		{
			if (entry.is_directory()) folders++;
			else { files++; total += entry.file_size(ec); }
		}
		Fact("Files", std::to_string(files));
		Fact("Folders", std::to_string(folders));
		Fact("Total size", HumanSize(total));
	}
	else if (ext == "scene")
	{
		const String text = ReadText(asset.path, (SizeType)g_info.bytes);
		SizeType objects = 0;
		for (SizeType at = text.find("\"className\""); at != String::npos; at = text.find("\"className\"", at + 1))
			objects++;
		Fact("Objects", std::to_string(objects));
	}
	else if (ext == "wren")
	{
		g_info.preview = ReadText(asset.path, 64 * 1024);
		const std::regex classRe(R"(^\s*(?:foreign\s+)?class\s+(\w+)(?:\s+is\s+(\w+))?)");
		std::istringstream lines(g_info.preview);
		String line;
		SizeType count = 0;
		while (std::getline(lines, line))
		{
			count++;
			std::smatch m;
			if (std::regex_search(line, m, classRe))
				g_info.items.push_back(m[2].matched ? m[1].str() + "  is " + m[2].str() : m[1].str());
		}
		g_info.itemsLabel = "Classes";
		Fact("Lines", std::to_string(count));
	}
	else if (ext == "shader")
	{
		g_info.preview = ReadText(asset.path, 64 * 1024);
		g_info.shader = Resource<Shader>(asset.path);
		if (g_info.shader)
		{
			const Shader& shader = g_info.shader.GetData();
			Fact("Queue", shader.GetQueue() == ShaderQueue::TRANSLUCENT ? "Translucent" : "Geometry");
			Fact("Depth write", shader.GetDepthWrite() ? "Yes" : "No");
			for (const auto& prop : shader.GetProperties())
			{
				const char* type = prop.type == ShaderPropertyType::FLOAT ? "float"
					: prop.type == ShaderPropertyType::COLOR ? "color"
					: prop.type == ShaderPropertyType::VECTOR ? "vector" : "texture";
				g_info.items.push_back(prop.name + "  " + type);
			}
			g_info.itemsLabel = "Properties";
		}
	}
	else if (ext == "texture")
	{
		g_info.texture = Resource<Texture>(asset.path);
		if (g_info.texture)
		{
			const Texture& tex = g_info.texture.GetData();
			Fact("Size", std::to_string(tex.width) + " x " + std::to_string(tex.height));
			Fact("Channels", std::to_string(tex.channels));
		}
	}
	else if (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "tga")
	{
		int w = 0, h = 0, c = 0;
		if (stbi_info(File::GetPath(asset.path).c_str(), &w, &h, &c))
		{
			Fact("Size", std::to_string(w) + " x " + std::to_string(h));
			Fact("Channels", std::to_string(c));
		}
		Fact("Note", "Source image: right-click > Import makes a .texture");
	}
	else if (ext == "mesh")
	{
		g_info.mesh = Resource<Mesh>(asset.path);
		if (g_info.mesh)
		{
			const Mesh& mesh = g_info.mesh.GetData();
			Fact("Vertices", std::to_string(mesh.GetVertices().size()));
			Fact("Triangles", std::to_string(mesh.GetTriangles().size() / 3));
			Fact("Skinned", mesh.GetBones().empty() ? "No" : "Yes");
			Fact("UVs", mesh.GetUvs().empty() ? "No" : "Yes");
			if (!mesh.GetVertices().empty())
			{
				Vec3 lo = mesh.GetVertices()[0], hi = lo;
				for (const auto& v : mesh.GetVertices())
				{
					lo = Vec3(Math::Min(lo.x, v.x), Math::Min(lo.y, v.y), Math::Min(lo.z, v.z));
					hi = Vec3(Math::Max(hi.x, v.x), Math::Max(hi.y, v.y), Math::Max(hi.z, v.z));
				}
				const Vec3 size = hi - lo;
				Fact("Bounds size", Num(size.x, 2) + " x " + Num(size.y, 2) + " x " + Num(size.z, 2));
			}
		}
	}
	else if (ext == "animation")
	{
		g_info.animation = Resource<Animation>(asset.path);
		if (g_info.animation)
		{
			const Animation& anim = g_info.animation.GetData();
			const f32 tps = anim.GetTicksPerSecond() > 0.0f ? anim.GetTicksPerSecond() : 25.0f;
			Fact("Name", anim.GetName());
			Fact("Length", Num(anim.GetDuration() / tps, 2) + " s");
			Fact("Channels", std::to_string(anim.GetChannels().size()));
			Fact("Form", anim.IsBinaryFile() ? "Binary" : "JSON text");
			for (const auto& channel : anim.GetChannels())
				g_info.items.push_back(channel.first);
			std::sort(g_info.items.begin(), g_info.items.end());
			g_info.itemsLabel = "Channels";
		}
	}
	else if (ext == "skeleton")
	{
		g_info.skeleton = Resource<Skeleton>(asset.path);
		if (g_info.skeleton)
		{
			const Skeleton& skel = g_info.skeleton.GetData();
			Fact("Bones", std::to_string(skel.GetBones().size()));
			Fact("Form", skel.IsBinaryFile() ? "Binary" : "JSON text");
			for (const auto& bone : skel.GetBoneMap())
				g_info.items.push_back(bone.first);
			std::sort(g_info.items.begin(), g_info.items.end());
			g_info.itemsLabel = "Bones";
		}
	}
	else if (ext == "ogg" || ext == "wav")
	{
		Fact("Format", ext == "ogg" ? "Ogg Vorbis" : "WAV");
	}
	else if (ext == "fbx" || ext == "gltf" || ext == "glb" || ext == "obj")
	{
		Fact("Note", "Source model: right-click > Import makes its meshes, skeleton and animations");
	}
	else if (ext == "ttf" || ext == "otf")
	{
		Fact("Format", "Font");
	}
	else if (IsTextFile(ext))
	{
		g_info.preview = ReadText(asset.path, 64 * 1024);
	}
}

// The asset's identity: its id and header, or how it is found when it has none, and what uses it.
static void AssetIdentity(const AssetRecord* rec)
{
	if (!rec)
		return;

	const List<AssetId> users = AssetRegistry::GetReferencedBy(rec->id);
	if (ImGui::BeginTable("##identity", 2, ImGuiTableFlags_SizingStretchProp))
	{
		ImGui::TableSetupColumn("##label", ImGuiTableColumnFlags_WidthFixed);
		ImGui::TableSetupColumn("##value", ImGuiTableColumnFlags_WidthStretch);
		const auto row = [](const char* label, const String& value)
		{
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::TextDisabled("%s", label);
			ImGui::TableNextColumn();
			ImGui::TextWrapped("%s", value.c_str());
		};
		if (rec->IsExternal())
		{
			row("Asset", rec->type + ", found by its path (no header)");
		}
		else if (rec->IsNamed())
		{
			row("Asset", rec->type + ", found by its file name (no header)");
		}
		else if (rec->legacy)
		{
			row("Asset", rec->type + ", no header yet (File > Convert to asset ids...)");
		}
		else
		{
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::TextDisabled("Id");
			ImGui::TableNextColumn();
			const String id = rec->id.ToString();
			ImGui::TextUnformatted(id.c_str());
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
				ImGui::SetTooltip("Click to copy");
			if (ImGui::IsItemClicked())
				ImGui::SetClipboardText(id.c_str());
			row("Type", rec->type);
		}
		if (!rec->sourcePath.empty())
			row("Imported from", rec->sourcePath);
		if (!rec->subresources.empty())
			row("Inline resources", std::to_string(rec->subresources.size()));
		row("Used by", users.empty() ? String("nothing (by id)") : std::to_string(users.size()) + (users.size() == 1 ? " asset" : " assets"));
		ImGui::EndTable();
	}
	if (ImGui::SmallButton(ICON_FA_CUBES "  Show in Resources"))
		ResourcesView::Select(rec->id);
}

static void ShowInExplorer(const String& path)
{
#ifdef _WIN32
	String full = File::GetPath(path);
	std::replace(full.begin(), full.end(), '/', '\\');
	const String cmd = "explorer /select,\"" + full + "\"";
	std::system(("start \"\" " + cmd).c_str());
#endif
}

static bool CanOpenAsText(const String& ext)
{
	return IsTextFile(ext);
}

// A texture's cook settings (how the packager ships it), kept in its header's "cook" member.
// Each can be left to the project's default (Settings: Cook Texture ...).
static void TextureCookSettingsUI(const String& path)
{
	AssetHeader header;
	if (!AssetFile::ReadHeader(path, AssetHeaderKind::BINARY, header))
		return;
	const TextureCookSettings defaults = TextureCook::ProjectDefaults();
	const TextureCookSettings resolved = TextureCook::Resolve(header, defaults);
	bool changed = false;

	ImGui::SetNextItemOpen(false, ImGuiCond_Once);
	if (!ImGui::CollapsingHeader("Cook (packaging)"))
		return;

	const String format = header.GetCook("format");
	const String formatLabel = format.empty() ? "Project (" + defaults.format + ")" : format;
	ImGui::SetNextItemWidth(180);
	if (ImGui::BeginCombo("Format", formatLabel.c_str()))
	{
		if (ImGui::Selectable(("Project (" + defaults.format + ")").c_str(), format.empty()))
			header.SetCook("format", ""), changed = true;
		for (const char* name : TextureCook::FormatNames())
			if (ImGui::Selectable(name, format == name))
				header.SetCook("format", name), changed = true;
		ImGui::EndCombo();
	}
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
		ImGui::SetTooltip("The GPU format it ships in. auto and bc7: RGBA, close to the source, a quarter of RGBA8's memory.\nbc1: RGB at half that (colours to 5:6:5 bits). bc4: red only. bc5: red and green (normal maps whose shader rebuilds z).\nrgba8: exactly as imported, for UI and pixel art. Sizes that aren't multiples of 4 stay rgba8.");

	const String mips = header.GetCook("mips");
	const char* mipsLabels[] = { "Project", "On", "Off" };
	int mipsIndex = mips == "on" ? 1 : mips == "off" ? 2 : 0;
	ImGui::SetNextItemWidth(180);
	if (ImGui::Combo("Mips", &mipsIndex, mipsLabels, 3))
		header.SetCook("mips", mipsIndex == 1 ? "on" : mipsIndex == 2 ? "off" : ""), changed = true;
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
		ImGui::SetTooltip("A full mip chain: smoother and faster to draw far away, a third more memory.\nOff draws it as the editor does (one level).");

	const String maxSize = header.GetCook("maxSize");
	int maxIndex = 0;
	const int sizes[] = { -1, 0, 4096, 2048, 1024, 512, 256, 128 };
	const char* sizeLabels[] = { "Project", "Keep", "4096", "2048", "1024", "512", "256", "128" };
	if (!maxSize.empty())
		for (int i = 1; i < 8; i++)
			if (std::atoi(maxSize.c_str()) == sizes[i])
				maxIndex = i;
	ImGui::SetNextItemWidth(180);
	if (ImGui::Combo("Max size", &maxIndex, sizeLabels, 8))
		header.SetCook("maxSize", maxIndex == 0 ? "" : std::to_string(sizes[maxIndex])), changed = true;

	if (g_info.texture)
	{
		const Texture& tex = g_info.texture.GetData();
		Texture probe;
		probe.width = tex.width;
		probe.height = tex.height;
		u32 w = (u32)tex.width, h = (u32)tex.height;
		while (resolved.maxSize > 0 && Math::Max(w, h) > (u32)resolved.maxSize && Math::Max(w, h) > 1)
			w = Math::Max(1u, w / 2), h = Math::Max(1u, h / 2);
		probe.width = (i32)w;
		probe.height = (i32)h;
		const TextureFormat shipped = TextureCook::Choose(probe, resolved.format);
		const u32 levels = resolved.mips ? TextureCodec::FullMipCount(w, h) : 1;
		const char* names[] = { "RGBA8", "BC1", "BC4", "BC5", "BC7" };
		const int n = shipped == TextureFormat::BC1_UNORM ? 1 : shipped == TextureFormat::BC4_UNORM ? 2 : shipped == TextureFormat::BC5_UNORM ? 3 : shipped == TextureFormat::BC7_UNORM ? 4 : 0;
		ImGui::TextDisabled("Ships as %s, %u x %u, %u level%s: %s of GPU memory (now %s)", names[n], w, h, levels, levels == 1 ? "" : "s",
			HumanSize(TextureCodec::Bytes(shipped, w, h, levels)).c_str(), HumanSize(u64(tex.width) * tex.height * 4).c_str());
	}

	if (changed && !AssetFile::RewriteHeader(path, AssetHeaderKind::BINARY, header))
		GAUNTLET_LOGW("Couldn't save the cook settings of {}", path);
}

void AssetInspector::Inspect(const Asset& asset, bool hasOwnEditor)
{
	// Details (path, size, id, users) open from the info icon; closed again for each new selection.
	static bool s_details = false;
	const bool selected = g_info.path != asset.path;
	if (selected)
	{
		Build(asset);
		s_details = false;
	}

	const String& ext = asset.extension;
	const AssetRecord* rec = asset.isDirectory ? nullptr : AssetRegistry::FindByPath(AssetRegistry::NormalizePath(asset.path));

	// One line: its name and type, then what can be done with it as icons at the end (tooltips
	// say what each does). Everything else (path, size, id, users) is under Details.
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(asset.name.c_str());
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
		ImGui::SetTooltip("%s", asset.path.c_str());
	ImGui::SameLine();
	if (asset.isDirectory)
		ImGui::TextDisabled("Folder");
	else if (rec && !rec->type.empty())
		ImGui::TextDisabled("%s", rec->type.c_str());
	else
		ImGui::TextDisabled(".%s", ext.c_str());

	struct Action
	{
		const char* icon;
		String tip;
		std::function<void()> run;
	};
	List<Action> actions;
	if (ext == "scene")
		actions.push_back({ ICON_FA_FOLDER_OPEN, "Open scene", [&] { Toolbar::OpenScene(asset.path); } });
	if (AssetEditorView::CanOpen(asset.path) && !AssetEditorView::IsOpen(asset.path))
		actions.push_back({ ICON_FA_PHOTO_VIDEO, "Open in Asset Editor", [&] { AssetEditorView::Open(asset.path); } });
	if (CanOpenAsText(ext))
		actions.push_back({ ICON_FA_CODE, "Open in Script Editor", [&] { ScriptView::Open(asset.path); } });
	if (ext == "ogg" || ext == "wav")
	{
		actions.push_back({ ICON_FA_PLAY, "Play", [&] { Audio::Play(asset.path, 1.0f, 1.0f); } });
		actions.push_back({ ICON_FA_STOP, "Stop", [] { Audio::StopAll(); } });
	}
	if ((ext == "animation" && g_info.animation) || (ext == "skeleton" && g_info.skeleton))
	{
		// Clips and rigs come in two forms under one extension; this file's can be switched.
		const bool binary = ext == "animation" ? g_info.animation->IsBinaryFile() : g_info.skeleton->IsBinaryFile();
		actions.push_back({ binary ? ICON_FA_FILE_ALT : ICON_FA_FILE_ARCHIVE,
			binary ? "Save as JSON: readable, and easy to write by hand or by AI" : "Save as binary: about a quarter of the size.\nThe form is kept in its header, so reimporting keeps it.",
			[&, binary]
			{
				if (!AssetImporter::SetClipFormat(asset.path, !binary))
					GAUNTLET_LOGW("Couldn't rewrite {}", asset.path);
				Build(asset);
			} });
	}
	actions.push_back({ ICON_FA_INFO_CIRCLE, s_details ? "Hide details" : "Details: path, size, id and what uses it", [] { s_details = !s_details; } });
	actions.push_back({ ICON_FA_CROSSHAIRS, "Show in Assets", [&] { AssetsView::Reveal(asset.path); } });
	actions.push_back({ ICON_FA_EXTERNAL_LINK_ALT, "Show in Explorer", [&] { ShowInExplorer(asset.path); } });

	const f32 size = ImGui::GetFrameHeight();
	const f32 spacing = ImGui::GetStyle().ItemSpacing.x * 0.5f;
	const f32 width = actions.size() * size + (actions.size() - 1) * spacing;
	ImGui::SameLine(Math::Max(ImGui::GetCursorPosX(), ImGui::GetContentRegionMax().x - width));
	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
	for (SizeType i = 0; i < actions.size(); i++)
	{
		if (i > 0)
			ImGui::SameLine(0, spacing);
		ImGui::PushID(int(i));
		const bool reveal = i + 3 >= actions.size();	// details and the two "show in" ones are quieter
		const bool on = i + 3 == actions.size() && s_details;
		if (reveal)
			ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(on ? ImGuiCol_Text : ImGuiCol_TextDisabled));
		if (ImGui::Button(actions[i].icon, ImVec2(size, size)))
			actions[i].run();
		if (reveal)
			ImGui::PopStyleColor();
		if (ImGui::IsItemHovered())
			ImGui::SetTooltip("%s", actions[i].tip.c_str());
		ImGui::PopID();
	}
	ImGui::PopStyleColor();

	// Details: plain grey text under the name line, not a header (headers are components).
	if (s_details)
	{
		ImGui::Indent(ImGui::GetStyle().IndentSpacing * 0.5f);
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
		ImGui::TextWrapped("%s", asset.path.c_str());
		if (!asset.isDirectory)
			ImGui::Text("%s%s%s", HumanSize(g_info.bytes).c_str(), g_info.modified.empty() ? "" : ", changed ", g_info.modified.c_str());
		ImGui::PopStyleColor();
		AssetIdentity(rec);
		ImGui::Unindent(ImGui::GetStyle().IndentSpacing * 0.5f);
	}
	ImGui::Separator();

	// A model's import settings, kept in its outputs' headers (the model itself has none).
	if (ext == "fbx" || ext == "gltf" || ext == "glb" || ext == "obj")
	{
		List<String> clips;
		SizeType binary = 0;
		const String source = AssetRegistry::NormalizePath(asset.path);
		AssetRegistry::ForEach([&](const AssetRecord& rec)
			{
				if ((rec.type == "Animation" || rec.type == "Skeleton") && !rec.IsSubresource() && rec.sourcePath == source)
				{
					clips.push_back(rec.path);
					binary += AssetImporter::WantsBinary(rec.path) ? 1 : 0;
				}
			});
		if (!clips.empty())
		{
			ImGui::AlignTextToFramePadding();
			ImGui::TextDisabled("Animations as");
			ImGui::SameLine();
			const char* current = binary == 0 ? "JSON text" : binary == clips.size() ? "Binary" : "Mixed";
			ImGui::SetNextItemWidth(140);
			if (ImGui::BeginCombo("##clipform", current))
			{
				for (int want = 0; want < 2; ++want)
				{
					if (!ImGui::Selectable(want ? "Binary" : "JSON text", want == 1 ? binary == clips.size() : binary == 0))
						continue;
					SizeType failed = 0;
					for (const String& clip : clips)
						if (!AssetImporter::SetClipFormat(clip, want == 1))
							failed++;
					if (failed)
						GAUNTLET_LOGW("Couldn't rewrite {} of {}'s clips and rigs", failed, asset.name);
				}
				ImGui::EndCombo();
			}
			ImGui::SameLine();
			ImGui::TextDisabled("(%d files)", (int)clips.size());
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("The form of the skeletons and animations imported from this model.\nJSON is readable and easy to write by hand or by AI; binary is about a quarter of the size.\nKept in each file's header, so reimporting keeps it.");
			ImGui::Separator();
		}
	}

	if (ext == "texture")
	{
		TextureCookSettingsUI(asset.path);
		ImGui::Separator();
	}

	if (hasOwnEditor)
		return;

	if (!g_info.facts.empty() && ImGui::BeginTable("##facts", 2, ImGuiTableFlags_SizingStretchProp))
	{
		for (const auto& fact : g_info.facts)
		{
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::TextDisabled("%s", fact.first.c_str());
			ImGui::TableNextColumn();
			ImGui::TextWrapped("%s", fact.second.c_str());
		}
		ImGui::EndTable();
	}

	if (g_info.texture)
	{
		const Texture& tex = g_info.texture.GetData();
		const float w = ImGui::GetContentRegionAvail().x;
		const float h = tex.width > 0 ? w * tex.height / (float)tex.width : w;
		ImGui::Image((void*)(intptr_t)GraphicsOpenGL::GetTextureHandle(tex.GetTexture()), ImVec2(w, h));
	}

	if (!g_info.items.empty())
	{
		ImGui::SetNextItemOpen(true, ImGuiCond_Once);
		const String header = g_info.itemsLabel + "  (" + std::to_string(g_info.items.size()) + ")";
		if (ImGui::CollapsingHeader(header.c_str()))
		{
			const SizeType shown = Math::Min<SizeType>(g_info.items.size(), 300);
			for (SizeType i = 0; i < shown; i++)
				ImGui::BulletText("%s", g_info.items[i].c_str());
			if (shown < g_info.items.size())
				ImGui::TextDisabled("... %d more", (int)(g_info.items.size() - shown));
		}
	}

	if (!g_info.preview.empty())
	{
		ImGui::SetNextItemOpen(ext != "wren", ImGuiCond_Once);
		if (ImGui::CollapsingHeader("Preview"))
		{
			ImGui::PushFont(Toolbar::GetMonoFont(), 0.0f);
			ImGui::BeginChild("##preview", ImVec2(0, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
			ImGui::TextUnformatted(g_info.preview.c_str(), g_info.preview.c_str() + g_info.preview.size());
			ImGui::EndChild();
			ImGui::PopFont();
		}
	}
}

void AssetInspector::Clear()
{
	g_info = AssetInfo();
}
