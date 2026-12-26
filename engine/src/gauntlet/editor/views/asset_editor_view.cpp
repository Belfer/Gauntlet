#include "gauntlet/editor/views/asset_editor_view.hpp"
#include "gauntlet/editor/views/inspector_view.hpp"
#include "gauntlet/editor/core/assets.hpp"
#include "gauntlet/editor/core/selection.hpp"
#include "gauntlet/editor/core/preview_viewport.hpp"

#include <gauntlet/engine/core/asset_registry.hpp>
#include <gauntlet/engine/core/json.hpp>
#include <gauntlet/engine/core/macros.hpp>
#include <gauntlet/engine/core/resource.hpp>
#include <gauntlet/engine/core/time.hpp>
#include <gauntlet/engine/core/ecs.hpp>
#include <gauntlet/framework/placed_objects.hpp>
#include <gauntlet/framework/gameobject.hpp>
#include <gauntlet/framework/components/transform.hpp>
#include <gauntlet/framework/components/mesh_filter.hpp>
#include <gauntlet/framework/components/mesh_renderer.hpp>
#include <gauntlet/framework/components/animator.hpp>
#include <gauntlet/framework/components/light.hpp>
#include <gauntlet/framework/resources/mesh.hpp>
#include <gauntlet/framework/resources/skeleton.hpp>
#include <gauntlet/framework/resources/animation.hpp>
#include <gauntlet/framework/systems/renderer.hpp>
#include <gauntlet/framework/systems/particles.hpp>
#include <gauntlet/framework/resources/particle_effect.hpp>
#include <gauntlet/framework/resources/particle_effect.serial.hpp>
#include "gauntlet/editor/views/particle_inspector.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>
#include <ImGuizmo.h>
#include <IconsFontAwesome5.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <sstream>

namespace
{
	String FileName(const String& path)
	{
		const SizeType slash = path.find_last_of('/');
		return slash == String::npos ? path : path.substr(slash + 1);
	}

	String Extension(const String& path)
	{
		const SizeType dot = path.find_last_of('.');
		return dot == String::npos ? String() : path.substr(dot + 1);
	}

	Vec3 Translation(const Mat4& m) { return Vec3(m.data[12], m.data[13], m.data[14]); }

	Vec3 TransformPoint(const Mat4& m, const Vec3& p)
	{
		const f32* d = m.data;
		return Vec3(d[0] * p.x + d[4] * p.y + d[8] * p.z + d[12],
		            d[1] * p.x + d[5] * p.y + d[9] * p.z + d[13],
		            d[2] * p.x + d[6] * p.y + d[10] * p.z + d[14]);
	}

	TreeNodeId FindAssetNode(TreeNodeId nodeId, const String& path)
	{
		const auto& tree = AssetManager::GetAssetTree();
		if (!tree.IsValid(nodeId))
			return INVALID_TREENODE_ID;
		const auto& node = tree.GetNode(nodeId);
		if (AssetRegistry::NormalizePath(node.data.path) == path)
			return nodeId;
		for (auto child : node.children)
		{
			const TreeNodeId found = FindAssetNode(child, path);
			if (found != INVALID_TREENODE_ID)
				return found;
		}
		return INVALID_TREENODE_ID;
	}

	// Selects the asset in Assets, so the Inspector shows its controls.
	void SelectAsset(const String& path)
	{
		ObjectRef selected = Selection::GetSelected();
		const auto& tree = AssetManager::GetAssetTree();
		if (selected.Is<TreeNodeId>() && tree.IsValid(*selected.As<TreeNodeId>())
			&& AssetRegistry::NormalizePath(tree.GetNode(*selected.As<TreeNodeId>()).data.path) == path)
			return;
		const TreeNodeId id = FindAssetNode(AssetManager::GetAssetRootId(), path);
		if (id != INVALID_TREENODE_ID)
			Selection::SetSelected(Object<TreeNodeId>(id));
	}

	// The .gameobject assets that use an asset (an Animator with this skeleton or clip).
	List<String> GameObjectsUsing(const String& path)
	{
		List<String> out;
		const AssetId id = AssetRegistry::Resolve(path);
		if (!id.IsValid())
			return out;
		for (const AssetId& user : AssetRegistry::GetReferencedBy(id))
		{
			const String p = AssetRegistry::GetPath(user);
			if (Extension(p) == "gameobject" && std::find(out.begin(), out.end(), p) == out.end())
				out.push_back(p);
		}
		std::sort(out.begin(), out.end());
		return out;
	}

	// Skeletons imported from the same file as an asset (an animation's rig).
	List<String> SkeletonsFromSameSource(const String& path)
	{
		List<String> out;
		const AssetRecord* rec = AssetRegistry::FindByPath(path);
		if (!rec || rec->sourcePath.empty())
			return out;
		const String source = rec->sourcePath;
		AssetRegistry::ForEach([&](const AssetRecord& other)
			{
				if (other.type == "Skeleton" && other.sourcePath == source && !other.IsSubresource())
					out.push_back(other.path);
			});
		std::sort(out.begin(), out.end());
		return out;
	}

	template <typename T>
	T* FindStored(GameObjectData& data)
	{
		for (auto& cmp : data.components)
			if (cmp && cmp->GetTypeId() == Type<T>::Id())
				return static_cast<T*>(cmp.get());
		return nullptr;
	}

	// ---- What a preview shows: a .gameobject's meshes, lights and animator ------------------

	struct PreviewSubject
	{
		String path;							// the .gameobject shown ("" if none)
		std::unique_ptr<GameObjectData> data;	// its own copy
		Mat4 model = Mat4::Identity();			// its Transform without the position
		std::unique_ptr<Animator> animator;		// a copy for the preview (owns its GPU buffer)

		~PreviewSubject() { Reset(); }
		void Reset()
		{
			if (animator)
				animator->OnRemoved();
			animator.reset();
			data.reset();
			path.clear();
			model = Mat4::Identity();
		}

		// From a .gameobject's data; animator copied from its own (or none).
		void Set(const String& from, const GameObjectData& source)
		{
			Reset();
			path = from;
			data = std::make_unique<GameObjectData>(GameObjectData::FromText(GameObjectData::ToText(source)));
			if (const Transform* trx = FindStored<Transform>(*data))
				model = Mat4::TRS(Vec3(0, 0, 0), trx->GetRotation(), trx->GetScale());
			if (const Animator* anim = FindStored<Animator>(*data))
			{
				animator = std::make_unique<Animator>(*anim);
				animator->OnPostCopy();
			}
		}

		bool Load(const String& from)
		{
			try
			{
				Set(from, GameObjectData::Load(from));
				return true;
			}
			catch (std::exception& e)
			{
				GAUNTLET_LOGW("Asset Editor: can't read {}: {}", from, e.what());
				Reset();
				return false;
			}
		}

		// Bounds of the meshes, in the preview's space; false if there are none.
		bool GetBounds(Vec3& center, f32& radius) const
		{
			if (!data)
				return false;
			bool any = false;
			Vec3 mn(1e30f, 1e30f, 1e30f), mx(-1e30f, -1e30f, -1e30f);
			for (auto& cmp : data->components)
			{
				if (!cmp || cmp->GetTypeId() != Type<MeshFilter>::Id())
					continue;
				for (const auto& mesh : static_cast<const MeshFilter&>(*cmp).GetMeshes())
				{
					if (!mesh || mesh->GetBoundsRadius() <= 0.0f)
						continue;
					const Mat4 m = model * mesh->GetMatrix();
					const Vec3 c = TransformPoint(m, mesh->GetBoundsCenter());
					const f32 sx = std::sqrt(m.data[0] * m.data[0] + m.data[1] * m.data[1] + m.data[2] * m.data[2]);
					const f32 r = mesh->GetBoundsRadius() * sx;
					for (int a = 0; a < 3; ++a)
					{
						mn[a] = Math::Min(mn[a], c[a] - r);
						mx[a] = Math::Max(mx[a], c[a] + r);
					}
					any = true;
				}
			}
			if (!any)
				return false;
			center = (mn + mx) * 0.5f;
			radius = (mx - mn).Magnitude() * 0.5f;
			return true;
		}

		void AddToRenderer(Renderer& renderer, bool ownLights) const
		{
			if (!data)
				return;
			const MeshFilter* mf = nullptr;
			const MeshRenderer* mr = nullptr;
			for (auto& cmp : data->components)
			{
				if (!cmp) continue;
				if (cmp->GetTypeId() == Type<MeshFilter>::Id()) mf = static_cast<const MeshFilter*>(cmp.get());
				else if (cmp->GetTypeId() == Type<MeshRenderer>::Id()) mr = static_cast<const MeshRenderer*>(cmp.get());
				else if (ownLights && cmp->GetTypeId() == Type<Light>::Id())
				{
					renderer.AddPreviewLight(Vec3(0, 0, 0), static_cast<const Light&>(*cmp)); // where the object is
				}
			}
			if (mf && mr)
				renderer.AddPreviewRenderer(model, *mf, *mr, animator ? animator->GetResources() : INVALID_GRAPHICS_HANDLE);
		}
	};

	// Bones as lines from parent to child, joints as dots; returns the joint nearest the mouse
	// within a few pixels (for picking), -1 if none.
	i32 DrawBones(const PreviewViewport& vp, const Skeleton& skeleton, Animator& anim, const Mat4& model, const String& selectedBone)
	{
		ImDrawList* dl = vp.GetDrawList();
		const ImVec2 mouse = ImGui::GetIO().MousePos;
		i32 nearest = -1;
		f32 nearestDist = 8.0f * 8.0f;
		dl->PushClipRect(vp.GetMin(), vp.GetMax(), true);
		const auto& bones = skeleton.GetBones();
		for (SizeType i = 0; i < bones.size(); ++i)
		{
			const String& name = skeleton.GetBoneName(i);
			const Vec3 p = Translation(model * anim.GetBoneMatrix(name));
			ImVec2 a;
			if (!vp.Project(p, a))
				continue;
			const String parent = skeleton.GetParentName(name);
			ImVec2 b;
			if (!parent.empty() && vp.Project(Translation(model * anim.GetBoneMatrix(parent)), b))
				dl->AddLine(b, a, IM_COL32(120, 220, 255, 200), 1.5f);
			const bool selected = name == selectedBone;
			dl->AddCircleFilled(a, selected ? 4.5f : 2.5f, selected ? IM_COL32(255, 200, 40, 255) : IM_COL32(200, 240, 255, 230));
			const f32 dx = a.x - mouse.x, dy = a.y - mouse.y;
			if (dx * dx + dy * dy < nearestDist)
			{
				nearestDist = dx * dx + dy * dy;
				nearest = (i32)i;
			}
		}
		dl->PopClipRect();
		return nearest;
	}

	void DrawAxes(const PreviewViewport& vp, const Mat4& m, f32 size, bool highlight, const String& label)
	{
		ImDrawList* dl = vp.GetDrawList();
		ImVec2 o, x, y, z;
		if (!vp.Project(Translation(m), o))
			return;
		dl->PushClipRect(vp.GetMin(), vp.GetMax(), true);
		if (vp.Project(TransformPoint(m, Vec3(size, 0, 0)), x)) dl->AddLine(o, x, IM_COL32(240, 70, 70, 255), highlight ? 2.5f : 1.5f);
		if (vp.Project(TransformPoint(m, Vec3(0, size, 0)), y)) dl->AddLine(o, y, IM_COL32(70, 220, 70, 255), highlight ? 2.5f : 1.5f);
		if (vp.Project(TransformPoint(m, Vec3(0, 0, size)), z)) dl->AddLine(o, z, IM_COL32(80, 120, 255, 255), highlight ? 2.5f : 1.5f);
		dl->AddRectFilled(ImVec2(o.x - 3, o.y - 3), ImVec2(o.x + 3, o.y + 3), highlight ? IM_COL32(255, 200, 40, 255) : IM_COL32(255, 255, 255, 220));
		if (!label.empty())
			dl->AddText(ImVec2(o.x + 6, o.y - ImGui::GetTextLineHeight() - 2), highlight ? IM_COL32(255, 220, 120, 255) : IM_COL32(255, 255, 255, 200), label.c_str());
		dl->PopClipRect();
	}

	// ---- Tabs ----------------------------------------------------------------------------

	class AssetTab
	{
	public:
		virtual ~AssetTab() = default;

		String path;
		String name;
		bool focus = true;
		String status;			// the last save's report
		f32 statusTime = 0.0f;

		List<String> history;	// snapshots; history[at] is the working copy now
		SizeType at = 0;
		String saved;			// the snapshot last written

		PreviewViewport viewport;
		bool studioLights = true;
		bool ownLights = false;

		bool Dirty() const { return !history.empty() && history[at] != saved; }

		bool Open()
		{
			if (!Load())
				return false;
			history = { Snapshot() };
			at = 0;
			saved = history[0];
			return true;
		}

		bool Save()
		{
			if (!Write())
				return false;
			saved = history[at];
			return true;
		}

		// Takes a snapshot if the working copy changed since the last one (an undo step).
		void Track()
		{
			String now = Snapshot();
			if (now == history[at])
				return;
			history.resize(at + 1);
			history.emplace_back(std::move(now));
			if (history.size() > 200)
				history.erase(history.begin());
			at = history.size() - 1;
		}

		void Undo() { if (at > 0) Restore(history[--at]); }
		void Redo() { if (at + 1 < history.size()) Restore(history[++at]); }
		// Puts things back as saved (closing without saving).
		virtual void Revert() {}

		virtual const char* Icon() const = 0;
		virtual bool Load() = 0;
		virtual bool Write() = 0;
		virtual String Snapshot() const = 0;
		virtual void Restore(const String& snapshot) = 0;
		virtual void Draw(Renderer& renderer) = 0;	// the tab's view
		virtual void Inspect() = 0;					// its controls, in the Inspector
		// While dragging something in the view: no undo steps mid-drag.
		virtual bool Dragging() const { return ImGuizmo::IsUsing(); }

	protected:
		// The view's toolbar row of toggles common to all tabs.
		void ViewOptions()
		{
			ImGui::Checkbox("Studio lights", &studioLights);
			ImGui::SameLine();
			ImGui::Checkbox("Grid", &viewport.showGrid);
			ImGui::SameLine();
			if (ImGui::SmallButton(ICON_FA_EXPAND " Frame"))
				viewport.Frame();
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("Frame the asset (F over the view)");
		}

		void SetStatus(const String& text)
		{
			status = text;
			statusTime = 6.0f;
		}

		void DrawStatus()
		{
			if (statusTime <= 0.0f || status.empty())
				return;
			statusTime -= Time::GetUnscaledDeltaTime();
			ImGui::GetWindowDrawList()->AddText(ImVec2(viewport.GetMin().x + 8, viewport.GetMax().y - ImGui::GetTextLineHeight() - 6),
				IM_COL32(255, 255, 255, (int)(220 * Math::Min(statusTime, 1.0f))), status.c_str());
		}
	};

	// -- A .gameobject: its meshes in 3D; the Inspector edits its name, properties and components.
	class GameObjectTab : public AssetTab
	{
	public:
		GameObjectData data;
		String savedObject;		// the object as last saved (ToText)
		String savedInline;		// its built-in resources as last saved
		PreviewSubject preview;
		String previewOf;		// the snapshot the preview was made from
		bool playing = true;

		const char* Icon() const override { return ICON_FA_CUBE; }

		bool Load() override
		{
			try
			{
				data = GameObjectData::Load(path);
				GameObject::AddDeclaredComponents(data); // the script's components, shown; saved with the next edit
			}
			catch (std::exception& e)
			{
				GAUNTLET_LOGW("Asset Editor: can't read {}: {}", path, e.what());
				return false;
			}
			savedObject = GameObjectData::ToText(data);
			savedInline = ResourceCache::WriteInline(path);
			return true;
		}

		bool Write() override
		{
			// Scenes keep only what their instances change, so every scene gets the new values
			// when it loads; the open one is brought up to date now.
			const SizeType placed = PlacedObjects::SaveAsset(path, [this] { GameObjectData::Save(path, data); });
			const String now = GameObjectData::ToText(data);
			if (placed > 0)
				SetStatus("Saved. " + std::to_string(placed) + (placed == 1 ? " object" : " objects") + " in the open scene updated.");
			else
				SetStatus("Saved.");
			savedObject = now;
			savedInline = ResourceCache::WriteInline(path);
			return true;
		}

		String Snapshot() const override
		{
			return GameObjectData::ToText(data) + '\x1F' + ResourceCache::WriteInline(path);
		}

		void Restore(const String& snapshot) override
		{
			const SizeType split = snapshot.find('\x1F');
			const String inlineJson = split == String::npos ? String() : snapshot.substr(split + 1);
			if (!inlineJson.empty() && inlineJson != "[]")
				ResourceCache::RestoreInline(path, inlineJson);
			try
			{
				data = GameObjectData::FromText(snapshot.substr(0, split));
			}
			catch (std::exception& e)
			{
				GAUNTLET_LOGW("Asset Editor: can't restore {}: {}", path, e.what());
			}
		}

		void Revert() override
		{
			if (!savedInline.empty() && savedInline != "[]")
				ResourceCache::RestoreInline(path, savedInline);
		}

		void Draw(Renderer& renderer) override
		{
			if (previewOf != history[at] && !ImGui::IsAnyItemActive())
			{
				previewOf = history[at];
				const f32 time = preview.animator ? preview.animator->GetTime() : 0.0f;
				const SizeType clip = preview.animator ? preview.animator->GetCurrent() : SizeType(-1);
				preview.Set(path, data);
				if (preview.animator && clip != SizeType(-1) && clip < preview.animator->GetAnimationCount())
				{
					preview.animator->SetCurrent(clip);
					preview.animator->SetTime(time);
				}
			}

			ViewOptions();
			ImGui::SameLine();
			ImGui::Checkbox("Its lights", &ownLights);
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("The object's own Light component");
			if (preview.animator && preview.animator->GetAnimationCount() > 0)
			{
				ImGui::SameLine();
				ImGui::TextDisabled("|");
				ImGui::SameLine();
				if (ImGui::SmallButton(playing ? ICON_FA_PAUSE : ICON_FA_PLAY))
					playing = !playing;
				ImGui::SameLine();
				const SizeType current = preview.animator->GetCurrent();
				const auto& clips = preview.animator->GetAnimations();
				ImGui::SetNextItemWidth(220);
				if (ImGui::BeginCombo("##clip", current < clips.size() && clips[current] ? FileName(clips[current].GetPath()).c_str() : "(none)"))
				{
					for (SizeType i = 0; i < clips.size(); ++i)
						if (clips[i] && ImGui::Selectable(FileName(clips[i].GetPath()).c_str(), i == current))
							preview.animator->SetCurrent(i);
					ImGui::EndCombo();
				}
			}

			Vec3 center(0, 0.5f, 0);
			f32 radius = 1.0f;
			preview.GetBounds(center, radius);
			viewport.SetBounds(center, radius);
			if (viewport.Begin("##view", ImGui::GetContentRegionAvail()))
			{
				if (preview.animator)
					preview.animator->Update(playing ? Time::GetUnscaledDeltaTime() : 0.0f);
				renderer.BeginPreview();
				preview.AddToRenderer(renderer, ownLights);
				if (studioLights || !ownLights)
					viewport.AddStudioLights(renderer);
				renderer.EndPreview();
				viewport.Render(renderer);
				if (data.components.empty())
				{
					const char* text = "No components saved: the script adds them when the object is placed.";
					const ImVec2 size = ImGui::CalcTextSize(text);
					viewport.GetDrawList()->AddText(ImVec2((viewport.GetMin().x + viewport.GetMax().x - size.x) * 0.5f, (viewport.GetMin().y + viewport.GetMax().y) * 0.5f),
						IM_COL32(255, 255, 255, 160), text);
				}
				DrawStatus();
			}
			viewport.End();
		}

		void Inspect() override
		{
			InspectorView::InspectGameObject(data, path, nullptr);
			ImGui::Spacing();
			ImGui::TextDisabled("Saving changes every object placed from this asset,\nexcept the values an object overrides in its scene.");
		}
	};

	// -- A particle effect: it plays in 3D, looping; the Inspector edits its emitters.
	class ParticleTab : public AssetTab
	{
	public:
		ParticleEffect data;
		Resource<ParticleEffect> live;	// what the preview plays: the working copy
		ParticleSimulation simulation;
		String playingOf;
		bool paused = false;
		bool showShapes = true;
		f32 speed = 1.0f;
		bool moving = false;			// carry the emitter round a circle (trails, WORLD space)
		f32 moveTime = 0.0f;

		const char* Icon() const override { return ICON_FA_FIRE; }

		static String ToJson(const ParticleEffect& effect)
		{
			std::ostringstream out;
			{
				cereal::JSONOutputArchive archive(out);
				archive(cereal::make_nvp("data", effect));
			}
			return out.str();
		}

		bool Load() override
		{
			Resource<ParticleEffect> file(path);
			if (!file)
				return false;
			data = file.GetData();
			live = Resource<ParticleEffect>::Create(data, name + " (preview)");
			simulation.SetEffect(live);
			simulation.Play();
			return true;
		}

		bool Write() override
		{
			Resource<ParticleEffect> file(path);
			if (!file)
				return false;
			// The cached effect takes the new values, so systems playing it in the scene change too.
			file.GetData() = data;
			if (!file.Save(path))
				return false;
			SetStatus("Saved.");
			return true;
		}

		String Snapshot() const override { return ToJson(data); }

		void Restore(const String& snapshot) override
		{
			try
			{
				std::istringstream in(snapshot);
				cereal::JSONInputArchive archive(in);
				ParticleEffect restored;
				archive(cereal::make_nvp("data", restored));
				data = restored;
			}
			catch (std::exception& e)
			{
				GAUNTLET_LOGW("Asset Editor: can't restore {}: {}", path, e.what());
			}
		}

		void Draw(Renderer& renderer) override
		{
			// The preview plays the working copy as it's edited.
			if (live)
				live.GetData() = data;

			ViewOptions();
			ImGui::SameLine();
			ImGui::Checkbox("Shapes", &showShapes);
			ImGui::SameLine();
			ImGui::TextDisabled("|");
			ImGui::SameLine();
			if (ImGui::SmallButton(ICON_FA_REDO))
				simulation.Play();
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("Restart");
			ImGui::SameLine();
			if (ImGui::SmallButton(paused ? ICON_FA_PLAY : ICON_FA_PAUSE))
				paused = !paused;
			ImGui::SameLine();
			ImGui::SetNextItemWidth(90);
			ImGui::SliderFloat("##speed", &speed, 0.05f, 2.0f, "%.2fx");
			ImGui::SameLine();
			ImGui::Checkbox("Move", &moving);
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("Carry the emitter round a circle, to see trails and world-space particles");
			ImGui::SameLine();
			ImGui::TextDisabled("%u particles  %.1f s", simulation.GetParticleCount(), simulation.GetTime());

			const f32 dt = paused ? 0.0f : Time::GetUnscaledDeltaTime() * speed;
			if (moving)
				moveTime += dt;
			const Mat4 world = moving ? Mat4::Translate(Vec3(std::cos(moveTime * 1.5f) * 1.5f, 0.0f, std::sin(moveTime * 1.5f) * 1.5f)) : Mat4::Identity();
			// Plays on a loop, so one-shot effects can be watched.
			if (!paused && !simulation.IsAlive())
				simulation.Play();
			simulation.Simulate(dt, world);

			viewport.SetBounds(Vec3(0, 0.75f, 0), moving ? 2.5f : 1.5f);
			if (viewport.Begin("##view", ImGui::GetContentRegionAvail()))
			{
				renderer.BeginPreview();
				Particles::AppendDraws(renderer, simulation);
				if (studioLights)
					viewport.AddStudioLights(renderer);
				renderer.EndPreview();
				Particles::SetPreview(&simulation);
				viewport.Render(renderer);
				Particles::SetPreview(nullptr);

				if (showShapes)
				{
					List<Vec3> lines;
					for (const auto& e : data.emitters)
						if (e.enabled)
							ParticleInspector::ShapeOutline(e, world, lines);
					ImDrawList* draw = viewport.GetDrawList();
					draw->PushClipRect(viewport.GetMin(), viewport.GetMax(), true);
					for (SizeType i = 0; i + 1 < lines.size(); i += 2)
					{
						ImVec2 a, b;
						if (viewport.Project(lines[i], a) && viewport.Project(lines[i + 1], b))
							draw->AddLine(a, b, IM_COL32(120, 200, 255, 160));
					}
					draw->PopClipRect();
				}
				DrawStatus();
			}
			viewport.End();
		}

		void Inspect() override
		{
			ParticleInspector::InspectEffect(data);
		}
	};

	// -- A skeleton: its bones in 3D (on a .gameobject that uses it), and its sockets.
	class SkeletonTab : public AssetTab
	{
	public:
		Resource<Skeleton> skeleton;
		List<Skeleton::Socket> sockets;
		i32 selectedSocket = -1;
		String selectedBone;
		List<String> candidates;	// .gameobjects that use this skeleton, to show it on
		PreviewSubject preview;
		std::unique_ptr<Animator> bones;	// bind pose of this skeleton
		ImGuizmo::OPERATION gizmo = ImGuizmo::TRANSLATE;
		bool showMesh = true;

		~SkeletonTab() override { if (bones) bones->OnRemoved(); }

		const char* Icon() const override { return ICON_FA_BONE; }

		bool Load() override
		{
			skeleton = Resource<Skeleton>(path);
			if (!skeleton)
				return false;
			sockets = skeleton->GetSockets();
			candidates = GameObjectsUsing(path);
			if (!candidates.empty())
				preview.Load(candidates.front());
			bones = std::make_unique<Animator>();
			bones->SetSkeleton(skeleton);
			bones->SetBindPoseWhenIdle(true);
			return true;
		}

		bool Write() override
		{
			skeleton.GetData().SetSockets(sockets);
			if (!skeleton.Save(path))
				return false;
			SetStatus("Saved.");
			return true;
		}

		String Snapshot() const override
		{
			String out = "[";
			for (const auto& s : sockets)
			{
				out += out.size() > 1 ? ",{" : "{";
				out += "\"name\":"; Json::AppendString(out, s.name);
				out += ",\"bone\":"; Json::AppendString(out, s.bone);
				const f32 values[] = { s.position.x, s.position.y, s.position.z, s.rotation.x, s.rotation.y, s.rotation.z, s.rotation.w, s.scale.x, s.scale.y, s.scale.z };
				out += ",\"v\":[";
				for (int i = 0; i < 10; ++i)
				{
					if (i) out += ",";
					Json::AppendNumber(out, values[i]);
				}
				out += "]}";
			}
			return out + "]";
		}

		void Restore(const String& snapshot) override
		{
			sockets.clear();
			const JsonDocument doc = JsonDocument::Parse(snapshot);
			doc.Root().ForEachElement([&](JsonValue v)
				{
					Skeleton::Socket s;
					s.name = v["name"].GetString();
					s.bone = v["bone"].GetString();
					const JsonValue a = v["v"];
					f32 f[10];
					for (int i = 0; i < 10; ++i)
						f[i] = (f32)a.At(i).GetNumber();
					s.position = Vec3(f[0], f[1], f[2]);
					s.rotation = Quat(f[3], f[4], f[5], f[6]);
					s.scale = Vec3(f[7], f[8], f[9]);
					sockets.push_back(s);
				});
			if (selectedSocket >= (i32)sockets.size())
				selectedSocket = (i32)sockets.size() - 1;
		}

		void Draw(Renderer& renderer) override
		{
			ViewOptions();
			ImGui::SameLine();
			ImGui::TextDisabled("|");
			ImGui::SameLine();
			if (!candidates.empty())
			{
				ImGui::Checkbox("Mesh", &showMesh);
				ImGui::SameLine();
				ImGui::SetNextItemWidth(200);
				if (ImGui::BeginCombo("##on", FileName(preview.path).c_str()))
				{
					for (const auto& c : candidates)
						if (ImGui::Selectable(FileName(c).c_str(), c == preview.path))
							preview.Load(c);
					ImGui::EndCombo();
				}
				if (ImGui::IsItemHovered())
					ImGui::SetTooltip("The object the skeleton is shown on");
				ImGui::SameLine();
			}
			if (ImGui::RadioButton("Move", gizmo == ImGuizmo::TRANSLATE)) gizmo = ImGuizmo::TRANSLATE;
			ImGui::SameLine();
			if (ImGui::RadioButton("Rotate", gizmo == ImGuizmo::ROTATE)) gizmo = ImGuizmo::ROTATE;

			const Mat4 model = preview.model;
			Vec3 center(0, 1, 0);
			f32 radius = 1.0f;
			bones->Update(0.0f);
			if (!preview.GetBounds(center, radius))
			{
				// Bones only: their spread.
				Vec3 mn(1e30f, 1e30f, 1e30f), mx(-1e30f, -1e30f, -1e30f);
				for (SizeType i = 0; i < skeleton->GetBones().size(); ++i)
				{
					const Vec3 p = Translation(model * bones->GetBoneMatrix(skeleton->GetBoneName(i)));
					for (int a = 0; a < 3; ++a) { mn[a] = Math::Min(mn[a], p[a]); mx[a] = Math::Max(mx[a], p[a]); }
				}
				if (mn.x <= mx.x)
				{
					center = (mn + mx) * 0.5f;
					radius = Math::Max((mx - mn).Magnitude() * 0.5f, 0.1f);
				}
			}
			viewport.SetBounds(center, radius);

			if (viewport.Begin("##view", ImGui::GetContentRegionAvail()))
			{
				renderer.BeginPreview();
				if (showMesh && preview.data)
				{
					// The object's meshes in this skeleton's bind pose.
					std::unique_ptr<Animator>& anim = preview.animator;
					if (anim)
					{
						anim->SetSkeleton(skeleton);
						anim->SetBindPoseWhenIdle(true);
						anim->SetCurrent(SizeType(-1));
						anim->Update(0.0f);
					}
					preview.AddToRenderer(renderer, false);
				}
				viewport.AddStudioLights(renderer);
				renderer.EndPreview();
				viewport.Render(renderer);

				const i32 hit = DrawBones(viewport, skeleton.GetData(), *bones, model, selectedBone);
				for (SizeType i = 0; i < sockets.size(); ++i)
				{
					const Mat4 m = model * bones->GetBoneMatrix(sockets[i].bone) * sockets[i].GetLocalMatrix();
					DrawAxes(viewport, m, radius * 0.08f, (i32)i == selectedSocket, sockets[i].name);
				}

				// The selected socket's gizmo, in the bone's space.
				bool overGizmo = false;
				if (selectedSocket >= 0 && selectedSocket < (i32)sockets.size())
				{
					auto& socket = sockets[selectedSocket];
					const Mat4 parent = model * bones->GetBoneMatrix(socket.bone);
					Mat4 world = parent * socket.GetLocalMatrix();
					ImGuizmo::SetOrthographic(false);
					ImGuizmo::SetDrawlist(viewport.GetDrawList());
					ImGuizmo::SetRect(viewport.GetMin().x, viewport.GetMin().y, viewport.GetMax().x - viewport.GetMin().x, viewport.GetMax().y - viewport.GetMin().y);
					ImGuizmo::PushID(this);
					if (ImGuizmo::Manipulate(viewport.GetView().data, viewport.GetProjection().data, gizmo, ImGuizmo::LOCAL, world.data))
					{
						const Mat4 local = parent.Inverse() * world;
						f32 t[3], r[3], s[3];
						ImGuizmo::DecomposeMatrixToComponents(local.data, t, r, s);
						socket.position = Vec3(t[0], t[1], t[2]);
						socket.rotation = Quat::Euler(r[0], r[1], r[2]);
					}
					overGizmo = ImGuizmo::IsOver() || ImGuizmo::IsUsing();
					ImGuizmo::PopID();
				}

				// Click a joint to select its bone; a socket's square to select the socket.
				if (viewport.IsHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !overGizmo && !ImGui::GetIO().KeyAlt)
				{
					i32 pickedSocket = -1;
					const ImVec2 mouse = ImGui::GetIO().MousePos;
					for (SizeType i = 0; i < sockets.size(); ++i)
					{
						ImVec2 p;
						const Mat4 m = model * bones->GetBoneMatrix(sockets[i].bone) * sockets[i].GetLocalMatrix();
						if (viewport.Project(Translation(m), p) && std::fabs(p.x - mouse.x) < 6 && std::fabs(p.y - mouse.y) < 6)
							pickedSocket = (i32)i;
					}
					if (pickedSocket >= 0)
						selectedSocket = pickedSocket;
					else if (hit >= 0)
					{
						selectedBone = skeleton->GetBoneName(hit);
						selectedSocket = -1;
					}
				}
				DrawStatus();
			}
			viewport.End();
		}

		void Inspect() override
		{
			if (ImGui::CollapsingHeader("Skeleton", ImGuiTreeNodeFlags_DefaultOpen))
			{
				ImGui::Indent(10);
				ImGui::TextDisabled("%d bones", (int)skeleton->GetBones().size());
				if (!selectedBone.empty())
				{
					ImGui::Text("Bone: %s", selectedBone.c_str());
					const String parent = skeleton->GetParentName(selectedBone);
					ImGui::TextDisabled("Parent: %s", parent.empty() ? "(root)" : parent.c_str());
					if (ImGui::Button(ICON_FA_PLUS " Add socket on this bone"))
					{
						Skeleton::Socket s;
						s.bone = selectedBone;
						s.name = UniqueName(selectedBone + "_socket");
						sockets.push_back(s);
						selectedSocket = (i32)sockets.size() - 1;
					}
				}
				else
					ImGui::TextDisabled("Click a joint in the view (or a bone below) to select it.");
				if (ImGui::TreeNode("Bones"))
				{
					const auto& tree = skeleton->GetBoneTree();
					if (tree.IsValid(tree.GetRoot()))
						BoneTree(tree, tree.GetRoot());
					ImGui::TreePop();
				}
				ImGui::Unindent(10);
			}

			if (ImGui::CollapsingHeader("Sockets", ImGuiTreeNodeFlags_DefaultOpen))
			{
				ImGui::Indent(10);
				ImGui::TextWrapped("Points on bones to attach things to. In Wren: animator.getSocketMatrix(\"name\").");
				i32 remove = -1;
				for (SizeType i = 0; i < sockets.size(); ++i)
				{
					ImGui::PushID((int)i);
					auto& s = sockets[i];
					const bool selected = (i32)i == selectedSocket;
					if (ImGui::Selectable((s.name + "##sel").c_str(), selected))
						selectedSocket = (i32)i;
					ImGui::SameLine(ImGui::GetContentRegionAvail().x - 10);
					if (ImGui::SmallButton(ICON_FA_TIMES))
						remove = (i32)i;
					if (selected)
					{
						ImGui::Indent(8);
						Row("Name"); ImGui::InputText("##name", &s.name);
						Row("Bone");
						if (ImGui::BeginCombo("##bone", s.bone.c_str()))
						{
							for (SizeType b = 0; b < skeleton->GetBones().size(); ++b)
							{
								const String& bone = skeleton->GetBoneName(b);
								if (ImGui::Selectable(bone.c_str(), bone == s.bone))
									s.bone = bone;
							}
							ImGui::EndCombo();
						}
						Row("Position"); ImGui::DragFloat3("##pos", s.position.data, 0.005f);
						Vec3 euler = s.rotation.EulerAngles();
						Row("Rotation");
						if (ImGui::DragFloat3("##rot", euler.data, 0.5f))
							s.rotation = Quat::Euler(euler.x, euler.y, euler.z);
						Row("Scale"); ImGui::DragFloat3("##scale", s.scale.data, 0.01f);
						ImGui::Unindent(8);
					}
					ImGui::PopID();
				}
				if (remove >= 0)
				{
					sockets.erase(sockets.begin() + remove);
					if (selectedSocket >= (i32)sockets.size())
						selectedSocket = (i32)sockets.size() - 1;
				}
				if (sockets.empty())
					ImGui::TextDisabled("No sockets yet.");
				ImGui::Unindent(10);
			}
		}

	private:
		static void Row(const char* label)
		{
			ImGui::AlignTextToFramePadding();
			ImGui::TextDisabled("%s", label);
			ImGui::SameLine(80);
			ImGui::SetNextItemWidth(-1);
		}

		String UniqueName(const String& base) const
		{
			String name = base;
			for (int n = 2; std::any_of(sockets.begin(), sockets.end(), [&](const Skeleton::Socket& s) { return s.name == name; }); ++n)
				name = base + std::to_string(n);
			return name;
		}

		void BoneTree(const Tree<String>& tree, TreeNodeId id)
		{
			const auto& node = tree.GetNode(id);
			ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DefaultOpen;
			if (node.children.empty())
				flags |= ImGuiTreeNodeFlags_Leaf;
			if (node.data == selectedBone)
				flags |= ImGuiTreeNodeFlags_Selected;
			const bool open = ImGui::TreeNodeEx(node.data.c_str(), flags);
			if (ImGui::IsItemClicked())
			{
				selectedBone = node.data;
				selectedSocket = -1;
			}
			if (open)
			{
				for (auto child : node.children)
					BoneTree(tree, child);
				ImGui::TreePop();
			}
		}
	};

	// -- An animation: played on a .gameobject that uses it, with a timeline of its events.
	class AnimationTab : public AssetTab
	{
	public:
		Resource<Animation> animation;
		List<Animation::Event> events;
		i32 selectedEvent = -1;
		List<String> candidates;
		PreviewSubject preview;
		Resource<Skeleton> rig;				// when no .gameobject uses it: the skeleton imported with it
		std::unique_ptr<Animator> rigAnim;
		bool playing = true;
		bool looping = true;
		f32 speed = 1.0f;
		f32 time = 0.0f;
		bool scrubbing = false;
		i32 draggingEvent = -1;
		List<std::pair<String, f32>> fired;	// recently fired events, fading

		~AnimationTab() override { if (rigAnim) rigAnim->OnRemoved(); }

		const char* Icon() const override { return ICON_FA_RUNNING; }

		bool Load() override
		{
			animation = Resource<Animation>(path);
			if (!animation)
				return false;
			events = animation->GetEvents();
			candidates = GameObjectsUsing(path);
			for (const auto& skel : SkeletonsFromSameSource(path))
				for (const auto& go : GameObjectsUsing(skel))
					if (std::find(candidates.begin(), candidates.end(), go) == candidates.end())
						candidates.push_back(go);
			if (!candidates.empty())
				ShowOn(candidates.front());
			else
			{
				const List<String> skels = SkeletonsFromSameSource(path);
				if (!skels.empty())
				{
					rig = Resource<Skeleton>(skels.front());
					rigAnim = std::make_unique<Animator>();
					rigAnim->SetSkeleton(rig);
					rigAnim->AddAnimation(animation);
					rigAnim->SetCurrent(0);
				}
			}
			return true;
		}

		void ShowOn(const String& go)
		{
			preview.Load(go);
			if (!preview.animator)
				return;
			// Play this clip on it (added if the object doesn't list it).
			const auto& clips = preview.animator->GetAnimations();
			SizeType index = clips.size();
			for (SizeType i = 0; i < clips.size(); ++i)
				if (clips[i].GetId() == animation.GetId())
					index = i;
			if (index == clips.size())
				preview.animator->AddAnimation(animation);
			preview.animator->SetBlendTime(0.0f);
			preview.animator->SetCurrent(index);
			preview.animator->SetTime(time);
		}

		Animator* Anim() { return preview.animator ? preview.animator.get() : rigAnim.get(); }

		bool Write() override
		{
			animation.GetData().SetEvents(events);
			if (!animation.Save(path))
				return false;
			SetStatus("Saved.");
			return true;
		}

		String Snapshot() const override
		{
			String out = "[";
			for (const auto& e : events)
			{
				out += out.size() > 1 ? ",{\"time\":" : "{\"time\":";
				Json::AppendNumber(out, e.time);
				out += ",\"name\":";
				Json::AppendString(out, e.name);
				out += "}";
			}
			return out + "]";
		}

		void Restore(const String& snapshot) override
		{
			events.clear();
			const JsonDocument doc = JsonDocument::Parse(snapshot);
			doc.Root().ForEachElement([&](JsonValue v) { events.push_back({ (f32)v["time"].GetNumber(), v["name"].GetString() }); });
			if (selectedEvent >= (i32)events.size())
				selectedEvent = (i32)events.size() - 1;
		}

		bool Dragging() const override { return scrubbing || draggingEvent >= 0; }

		void Draw(Renderer& renderer) override
		{
			ViewOptions();
			if (!candidates.empty())
			{
				ImGui::SameLine();
				ImGui::TextDisabled("|");
				ImGui::SameLine();
				ImGui::SetNextItemWidth(200);
				if (ImGui::BeginCombo("##on", FileName(preview.path).c_str()))
				{
					for (const auto& c : candidates)
						if (ImGui::Selectable(FileName(c).c_str(), c == preview.path))
							ShowOn(c);
					ImGui::EndCombo();
				}
				if (ImGui::IsItemHovered())
					ImGui::SetTooltip("The object the animation plays on");
			}

			const f32 length = Math::Max(animation->GetLength(), 0.001f);
			Animator* anim = Anim();

			// Time: played forward, or held where the timeline puts it.
			const f32 before = time;
			if (playing && !scrubbing)
			{
				time += Time::GetUnscaledDeltaTime() * speed;
				if (time >= length)
					time = looping ? std::fmod(time, length) : length;
			}
			if (anim)
			{
				anim->SetLooping(looping);
				anim->SetTime(time);
				anim->Update(0.0f);
			}
			// Events the playhead passed, shown as they fire (from the working copy).
			if (playing && !scrubbing && time != before)
			{
				for (const auto& e : events)
				{
					const bool wrapped = time < before;
					if (wrapped ? (e.time > before || e.time <= time) : (e.time > before && e.time <= time))
						fired.push_back({ e.name, 1.5f });
				}
			}

			const f32 timelineHeight = ImGui::GetFrameHeight() * 2.0f + 34.0f;
			ImVec2 avail = ImGui::GetContentRegionAvail();
			avail.y = Math::Max(avail.y - timelineHeight, 32.0f);

			Vec3 center(0, 1, 0);
			f32 radius = 1.0f;
			preview.GetBounds(center, radius);
			viewport.SetBounds(center, radius);
			if (viewport.Begin("##view", avail))
			{
				renderer.BeginPreview();
				preview.AddToRenderer(renderer, false);
				viewport.AddStudioLights(renderer);
				renderer.EndPreview();
				viewport.Render(renderer);
				if (!preview.data && rigAnim)
					DrawBones(viewport, rig.GetData(), *rigAnim, Mat4::Identity(), String());
				if (!anim)
				{
					const char* text = "No .gameobject or skeleton uses this animation: add it to an Animator to preview it.";
					const ImVec2 size = ImGui::CalcTextSize(text);
					viewport.GetDrawList()->AddText(ImVec2((viewport.GetMin().x + viewport.GetMax().x - size.x) * 0.5f, (viewport.GetMin().y + viewport.GetMax().y) * 0.5f),
						IM_COL32(255, 255, 255, 160), text);
				}
				// Fired events, newest at the bottom.
				f32 y = viewport.GetMin().y + 8;
				for (auto it = fired.begin(); it != fired.end();)
				{
					it->second -= Time::GetUnscaledDeltaTime();
					if (it->second <= 0.0f) { it = fired.erase(it); continue; }
					viewport.GetDrawList()->AddText(ImVec2(viewport.GetMin().x + 8, y), IM_COL32(255, 210, 90, (int)(255 * Math::Min(it->second, 1.0f))), (ICON_FA_BOLT " " + it->first).c_str());
					y += ImGui::GetTextLineHeightWithSpacing();
					++it;
				}
				DrawStatus();
			}
			viewport.End();

			Timeline(length);
		}

		// Transport buttons, then a strip with seconds, the playhead and the events.
		void Timeline(f32 length)
		{
			if (ImGui::SmallButton(ICON_FA_STEP_BACKWARD)) time = 0.0f;
			ImGui::SameLine();
			if (ImGui::SmallButton(playing ? ICON_FA_PAUSE : ICON_FA_PLAY))
			{
				playing = !playing;
				if (playing && time >= length && !looping)
					time = 0.0f;
			}
			ImGui::SameLine();
			if (ImGui::SmallButton(ICON_FA_STEP_FORWARD)) time = length;
			ImGui::SameLine();
			ImGui::Checkbox("Loop", &looping);
			ImGui::SameLine();
			ImGui::SetNextItemWidth(70);
			ImGui::DragFloat("##speed", &speed, 0.01f, 0.05f, 4.0f, "x%.2f");
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("Playback speed (preview only)");
			ImGui::SameLine();
			ImGui::Text("%.2f / %.2f s", time, length);
			ImGui::SameLine();
			ImGui::TextDisabled("frame %d / %d", (int)std::round(time * animation->GetTicksPerSecond()), (int)std::round(animation->GetDuration()));
			ImGui::SameLine();
			if (ImGui::SmallButton(ICON_FA_PLUS " Event here"))
				AddEvent(time);

			const ImVec2 size(ImGui::GetContentRegionAvail().x, Math::Max(ImGui::GetContentRegionAvail().y, 28.0f));
			const ImVec2 min = ImGui::GetCursorScreenPos();
			const ImVec2 max(min.x + size.x, min.y + size.y);
			ImGui::InvisibleButton("##timeline", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
			const bool hovered = ImGui::IsItemHovered();
			ImDrawList* dl = ImGui::GetWindowDrawList();
			dl->AddRectFilled(min, max, ImGui::GetColorU32(ImGuiCol_FrameBg), 3.0f);

			const f32 pad = 10.0f;
			auto toX = [&](f32 t) { return min.x + pad + (t / length) * (size.x - 2 * pad); };
			auto toTime = [&](f32 x) { return Math::Clamp((x - min.x - pad) / (size.x - 2 * pad) * length, 0.0f, length); };

			// Ticks: a step that gives some room between labels.
			f32 step = 0.05f;
			while (step / length * (size.x - 2 * pad) < 60.0f)
				step *= 2.0f;
			for (f32 t = 0.0f; t <= length + 1e-4f; t += step)
			{
				const f32 x = toX(t);
				dl->AddLine(ImVec2(x, min.y), ImVec2(x, min.y + 6), ImGui::GetColorU32(ImGuiCol_TextDisabled));
				char label[16];
				snprintf(label, sizeof(label), "%.2f", t);
				dl->AddText(ImVec2(x + 2, min.y + 1), ImGui::GetColorU32(ImGuiCol_TextDisabled), label);
			}

			// Events: diamonds on a lane under the ticks; drag to move, right-click to delete.
			const f32 laneY = min.y + size.y * 0.65f;
			i32 hoveredEvent = -1;
			const ImVec2 mouse = ImGui::GetIO().MousePos;
			for (SizeType i = 0; i < events.size(); ++i)
			{
				const f32 x = toX(events[i].time);
				const bool selected = (i32)i == selectedEvent;
				const f32 r = selected ? 6.5f : 5.0f;
				const ImU32 col = selected ? IM_COL32(255, 200, 40, 255) : IM_COL32(255, 150, 60, 230);
				dl->AddQuadFilled(ImVec2(x, laneY - r), ImVec2(x + r, laneY), ImVec2(x, laneY + r), ImVec2(x - r, laneY), col);
				dl->AddText(ImVec2(x + r + 2, laneY - ImGui::GetTextLineHeight() * 0.5f), IM_COL32(255, 255, 255, 200), events[i].name.c_str());
				if (std::fabs(mouse.x - x) < r + 2 && std::fabs(mouse.y - laneY) < r + 4)
					hoveredEvent = (i32)i;
			}

			if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
			{
				if (hoveredEvent >= 0)
				{
					selectedEvent = hoveredEvent;
					draggingEvent = hoveredEvent;
				}
				else
					scrubbing = true;
			}
			if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && hoveredEvent < 0)
			{
				scrubbing = false;
				AddEvent(toTime(mouse.x));
			}
			if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && hoveredEvent >= 0)
			{
				events.erase(events.begin() + hoveredEvent);
				selectedEvent = -1;
			}
			if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
			{
				scrubbing = false;
				draggingEvent = -1;
			}
			if (scrubbing)
				time = toTime(mouse.x);
			if (draggingEvent >= 0 && draggingEvent < (i32)events.size())
				events[draggingEvent].time = std::round(toTime(mouse.x) * 1000.0f) / 1000.0f;
			if (hovered && hoveredEvent >= 0 && draggingEvent < 0)
				ImGui::SetTooltip("%s at %.3f s\nDrag to move, right-click to delete", events[hoveredEvent].name.c_str(), events[hoveredEvent].time);
			else if (hovered && draggingEvent < 0 && !scrubbing)
				ImGui::SetTooltip("Click or drag to scrub. Double-click to add an event.");

			// Playhead.
			const f32 px = toX(time);
			dl->AddLine(ImVec2(px, min.y), ImVec2(px, max.y), IM_COL32(255, 80, 80, 255), 2.0f);
			dl->AddTriangleFilled(ImVec2(px - 5, min.y), ImVec2(px + 5, min.y), ImVec2(px, min.y + 7), IM_COL32(255, 80, 80, 255));
		}

		void AddEvent(f32 at)
		{
			String name = "event";
			for (int n = 2; std::any_of(events.begin(), events.end(), [&](const Animation::Event& e) { return e.name == name; }); ++n)
				name = "event" + std::to_string(n);
			events.push_back({ std::round(at * 1000.0f) / 1000.0f, name });
			selectedEvent = (i32)events.size() - 1;
		}

		void Inspect() override
		{
			if (ImGui::CollapsingHeader("Animation", ImGuiTreeNodeFlags_DefaultOpen))
			{
				ImGui::Indent(10);
				ImGui::TextDisabled("Length");
				ImGui::SameLine(110);
				ImGui::Text("%.3f s (%d frames at %.0f fps)", animation->GetLength(), (int)std::round(animation->GetDuration()), animation->GetTicksPerSecond());
				ImGui::TextDisabled("Bones");
				ImGui::SameLine(110);
				ImGui::Text("%d animated", (int)animation->GetChannels().size());
				ImGui::Unindent(10);
			}
			if (ImGui::CollapsingHeader("Events", ImGuiTreeNodeFlags_DefaultOpen))
			{
				ImGui::Indent(10);
				ImGui::TextWrapped("Named moments in the clip (a footstep, a hit). An Animator playing it lists them in animator.events on the frame they pass.");
				i32 remove = -1;
				for (SizeType i = 0; i < events.size(); ++i)
				{
					ImGui::PushID((int)i);
					auto& e = events[i];
					const bool selected = (i32)i == selectedEvent;
					ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
					if (ImGui::InputText("##name", &e.name) || ImGui::IsItemActivated())
						selectedEvent = (i32)i;
					ImGui::SameLine();
					ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 30);
					if (ImGui::DragFloat("##time", &e.time, 0.001f, 0.0f, animation->GetLength(), "%.3f s"))
						selectedEvent = (i32)i;
					if (selected)
						ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), IM_COL32(255, 200, 40, 200));
					ImGui::SameLine();
					if (ImGui::SmallButton(ICON_FA_TIMES))
						remove = (i32)i;
					ImGui::PopID();
				}
				if (remove >= 0)
				{
					events.erase(events.begin() + remove);
					selectedEvent = -1;
				}
				if (ImGui::Button(ICON_FA_PLUS " Add event at the playhead"))
					AddEvent(time);
				ImGui::Unindent(10);
			}
		}
	};

	// ---- The panel ----------------------------------------------------------------------

	struct State
	{
		List<std::unique_ptr<AssetTab>> tabs;
		i32 active = -1;
		bool showRequest = false;
		bool focusWindow = false;
		bool windowFocused = false;
		String inspected;			// the asset the Inspector showed controls for last frame
		bool inspectorFocused = false;
		i32 closePrompt = -1;		// a dirty tab waiting on "save changes?"
		u64 frame = 0;
	};

	State& S()
	{
		static State s;
		return s;
	}

	AssetTab* FindTab(const String& path)
	{
		const String p = AssetRegistry::NormalizePath(path);
		for (auto& tab : S().tabs)
			if (tab->path == p)
				return tab.get();
		return nullptr;
	}

	AssetTab* ActiveTab()
	{
		auto& s = S();
		return s.active >= 0 && s.active < (i32)s.tabs.size() ? s.tabs[s.active].get() : nullptr;
	}

	// The tab the shortcuts act on: the Inspector's when it has focus, else the active one.
	AssetTab* ShortcutTab()
	{
		auto& s = S();
		if (s.inspectorFocused && !s.inspected.empty())
			return FindTab(s.inspected);
		return s.windowFocused ? ActiveTab() : nullptr;
	}

	void CloseTab(i32 index, bool revert)
	{
		auto& s = S();
		if (index < 0 || index >= (i32)s.tabs.size())
			return;
		if (revert)
			s.tabs[index]->Revert();
		s.tabs.erase(s.tabs.begin() + index);
		if (s.active >= (i32)s.tabs.size())
			s.active = (i32)s.tabs.size() - 1;
	}

	void RequestClose(i32 index)
	{
		auto& s = S();
		if (index < 0 || index >= (i32)s.tabs.size())
			return;
		if (s.tabs[index]->Dirty())
			s.closePrompt = index;
		else
			CloseTab(index, false);
	}

	void ClosePrompt()
	{
		auto& s = S();
		if (s.closePrompt >= 0 && !ImGui::IsPopupOpen("Save changes?##asset"))
			ImGui::OpenPopup("Save changes?##asset");
		if (!ImGui::BeginPopupModal("Save changes?##asset", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
			return;
		if (s.closePrompt < 0 || s.closePrompt >= (i32)s.tabs.size())
		{
			s.closePrompt = -1;
			ImGui::CloseCurrentPopup();
			ImGui::EndPopup();
			return;
		}
		AssetTab& tab = *s.tabs[s.closePrompt];
		ImGui::Text("Save the changes to %s?", tab.name.c_str());
		ImGui::Spacing();
		const float w = ImGui::GetFrameHeight() * 4.5f;
		if (ImGui::Button("Save", ImVec2(w, 0)))
		{
			if (tab.Save())
				CloseTab(s.closePrompt, false);
			s.closePrompt = -1;
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button("Don't save", ImVec2(w, 0)))
		{
			CloseTab(s.closePrompt, true);
			s.closePrompt = -1;
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button("Cancel", ImVec2(w, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
		{
			s.closePrompt = -1;
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}

	// Undo steps: once an edit settles, compare the working copy with the last snapshot.
	void TrackChanges(AssetTab* tab)
	{
		if (!tab || ImGui::IsAnyItemActive() || tab->Dragging() || ImGui::IsMouseDown(ImGuiMouseButton_Left))
			return;
		const ImGuiIO& io = ImGui::GetIO();
		const bool settled = ImGui::IsMouseReleased(ImGuiMouseButton_Left) || ImGui::IsMouseReleased(ImGuiMouseButton_Right)
			|| io.InputQueueCharacters.Size > 0 || ImGui::IsKeyReleased(ImGuiKey_Enter) || ImGui::IsKeyReleased(ImGuiKey_Delete);
		if (!settled && S().frame % 20 != 0)
			return;
		tab->Track();
	}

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
}

void AssetEditorView::Initialize()
{
}

void AssetEditorView::Shutdown()
{
	S().tabs.clear();
	S().active = -1;
}

bool AssetEditorView::CanOpen(const String& path)
{
	const String ext = Extension(path);
	return ext == "gameobject" || ext == "skeleton" || ext == "animation" || ext == "particles";
}

bool AssetEditorView::IsOpen(const String& path)
{
	return FindTab(path) != nullptr;
}

void AssetEditorView::Open(const String& path)
{
	auto& s = S();
	s.showRequest = true;
	s.focusWindow = true;
	if (AssetTab* tab = FindTab(path))
	{
		tab->focus = true;
		return;
	}

	std::unique_ptr<AssetTab> tab;
	const String ext = Extension(path);
	if (ext == "gameobject") tab = std::make_unique<GameObjectTab>();
	else if (ext == "skeleton") tab = std::make_unique<SkeletonTab>();
	else if (ext == "animation") tab = std::make_unique<AnimationTab>();
	else if (ext == "particles") tab = std::make_unique<ParticleTab>();
	else return;

	tab->path = AssetRegistry::NormalizePath(path);
	tab->name = FileName(tab->path);
	if (!tab->Open())
	{
		GAUNTLET_LOGW("Asset Editor: couldn't open {}", path);
		return;
	}
	s.tabs.emplace_back(std::move(tab));
	SelectAsset(s.tabs.back()->path);
}

bool AssetEditorView::ConsumeShowRequest()
{
	const bool show = S().showRequest;
	S().showRequest = false;
	return show;
}

bool AssetEditorView::Inspect(const String& path)
{
	AssetTab* tab = FindTab(path);
	if (!tab)
		return false;
	auto& s = S();
	s.inspected = tab->path;
	s.inspectorFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);

	ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
	ImGui::TextWrapped(ICON_FA_PEN " Editing the copy open in the Asset Editor%s. Ctrl+S saves, Ctrl+Z undoes.", tab->Dirty() ? " (not saved)" : "");
	ImGui::PopStyleColor();
	ImGui::Spacing();
	tab->Inspect();
	TrackChanges(tab);
	return true;
}

bool AssetEditorView::HandleShortcuts()
{
	AssetTab* tab = ShortcutTab();
	if (!tab)
		return false;
	const ImGuiIO& io = ImGui::GetIO();
	if (!io.KeyCtrl)
		return false;
	if (ImGui::IsKeyPressed(ImGuiKey_S, false))
	{
		tab->Track();
		tab->Save();
	}
	else if (ImGui::IsKeyPressed(ImGuiKey_Z, false))
	{
		tab->Track();
		if (io.KeyShift) tab->Redo();
		else tab->Undo();
	}
	else if (ImGui::IsKeyPressed(ImGuiKey_Y, false))
		tab->Redo();
	else if (ImGui::IsKeyPressed(ImGuiKey_W, false) && S().windowFocused)
		RequestClose(S().active);
	else
		return false;
	return true;
}

bool AssetEditorView::HasUnsavedChanges()
{
	return UnsavedCount() > 0;
}

int AssetEditorView::UnsavedCount()
{
	int count = 0;
	for (auto& tab : S().tabs)
	{
		tab->Track();
		if (tab->Dirty())
			++count;
	}
	return count;
}

bool AssetEditorView::SaveAll()
{
	bool ok = true;
	for (auto& tab : S().tabs)
	{
		tab->Track();
		if (tab->Dirty() && !tab->Save())
			ok = false;
	}
	return ok;
}

void AssetEditorView::Present(bool& show)
{
	auto& s = S();
	s.frame++;
	// What the Inspector reports comes in again each frame.
	const String inspectedLastFrame = s.inspected;
	s.inspected.clear();
	if (inspectedLastFrame.empty())
		s.inspectorFocused = false;
	else
		s.inspected = inspectedLastFrame;

	PlaceFirstTimeOver("###Scene", ImVec2(900, 600));
	if (s.focusWindow)
	{
		ImGui::SetNextWindowFocus();
		s.focusWindow = false;
	}
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4, 4));
	const bool open = ImGui::Begin(ICON_FA_PHOTO_VIDEO "  Asset Editor###AssetEditor", &show, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
	ImGui::PopStyleVar();
	s.windowFocused = open && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
	if (!open)
	{
		ImGui::End();
		s.inspected.clear();
		return;
	}

	if (s.tabs.empty())
	{
		const ImVec2 avail = ImGui::GetContentRegionAvail();
		const char* lines[] = { "No asset open.", "Double-click a .gameobject, .skeleton, .animation or .particles in Assets to see it here." };
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + avail.y * 0.4f);
		for (auto line : lines)
		{
			ImGui::SetCursorPosX((avail.x - ImGui::CalcTextSize(line).x) * 0.5f);
			ImGui::TextDisabled("%s", line);
		}
		ImGui::End();
		s.inspected.clear();
		return;
	}

	Renderer& renderer = SystemManager::GetSystem<Renderer>();
	if (ImGui::BeginTabBar("##assets", ImGuiTabBarFlags_Reorderable | ImGuiTabBarFlags_AutoSelectNewTabs | ImGuiTabBarFlags_FittingPolicyScroll))
	{
		i32 closeIndex = -1;
		for (i32 i = 0; i < (i32)s.tabs.size(); ++i)
		{
			AssetTab& tab = *s.tabs[i];
			ImGuiTabItemFlags flags = tab.Dirty() ? ImGuiTabItemFlags_UnsavedDocument : 0;
			if (tab.focus)
			{
				flags |= ImGuiTabItemFlags_SetSelected;
				tab.focus = false;
			}
			bool keep = true;
			const String label = String(tab.Icon()) + " " + tab.name + (tab.Dirty() ? " *" : "") + "###" + tab.path;
			const bool selected = ImGui::BeginTabItem(label.c_str(), &keep, flags);
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
				ImGui::SetTooltip("%s", tab.path.c_str());
			if (ImGui::BeginPopupContextItem())
			{
				if (ImGui::MenuItem("Save", "Ctrl+S", false, tab.Dirty())) { tab.Track(); tab.Save(); }
				if (ImGui::MenuItem("Undo", "Ctrl+Z", false, tab.at > 0)) tab.Undo();
				if (ImGui::MenuItem("Redo", "Ctrl+Y", false, tab.at + 1 < tab.history.size())) tab.Redo();
				if (ImGui::MenuItem("Close", "Ctrl+W")) closeIndex = i;
				if (ImGui::MenuItem("Copy path")) ImGui::SetClipboardText(tab.path.c_str());
				ImGui::EndPopup();
			}
			if (selected)
			{
				if (s.active != i)
				{
					s.active = i;
					SelectAsset(tab.path);
				}
				tab.Draw(renderer);
				TrackChanges(&tab);
				ImGui::EndTabItem();
			}
			if (!keep)
				closeIndex = i;
		}
		ImGui::EndTabBar();
		if (closeIndex >= 0)
			RequestClose(closeIndex);
	}
	ClosePrompt();
	ImGui::End();
}
