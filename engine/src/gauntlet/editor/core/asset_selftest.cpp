#include "gauntlet/editor/core/asset_selftest.hpp"

#include <gauntlet/engine/core/asset_registry.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/json.hpp>
#include <gauntlet/engine/core/macros.hpp>
#include <gauntlet/engine/core/resource.hpp>
#include <gauntlet/engine/core/resource.serial.hpp>

#include <gauntlet/framework/resources/material.hpp>
#include <gauntlet/framework/resources/material.serial.hpp>
#include <gauntlet/framework/resources/texture.hpp>
#include <gauntlet/framework/resources/data_asset.hpp>
#include <gauntlet/framework/resources/animation.hpp>
#include <gauntlet/framework/resources/skeleton.hpp>
#include <gauntlet/framework/resources/mesh.hpp>
#include <gauntlet/framework/resources/mesh.serial.hpp>
#include <cereal/archives/portable_binary.hpp>
#include <gauntlet/framework/resources/shader.hpp>
#include <gauntlet/framework/components/animator.hpp>
#include <gauntlet/framework/placed_objects.hpp>
#include <gauntlet/framework/gameobject.hpp>
#include "gauntlet/editor/core/asset_importer.hpp"
#include "gauntlet/editor/core/pack_writer.hpp"
#include "gauntlet/editor/core/shader_cook.hpp"
#include "gauntlet/editor/core/hardened_key.hpp"
#include "gauntlet/editor/core/texture_cook.hpp"
#include "gauntlet/editor/core/mesh_cook.hpp"
#include "gauntlet/editor/core/anim_cook.hpp"
#include <meshoptimizer.h>
#include <gauntlet/engine/core/texture_codec.hpp>
#include "gauntlet/editor/core/packager.hpp"
#include <gauntlet/engine/core/asset_id.hpp>
#include <gauntlet/engine/core/pack.hpp>
#include <gauntlet/engine/core/secrets.hpp>
#include <gauntlet/engine/modules/script.hpp>
#include <gauntlet/runtime/runtime.hpp>

#include <cereal/archives/json.hpp>
#include <algorithm>
#include <array>
#include <filesystem>
#include <tuple>
#include <cstring>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace
{
	const String ROOT = "[assets]/.asset-selftest";
	int s_failures = 0;
	int s_checks = 0;

	void Check(bool ok, const String& what)
	{
		s_checks++;
		if (ok)
			GAUNTLET_LOGI("  ok    {}", what);
		else
		{
			s_failures++;
			GAUNTLET_LOGE("  FAIL  {}", what);
		}
	}

	fs::path Full(const String& path)
	{
		return fs::u8path(File::GetPath(path));
	}

	String Read(const String& path)
	{
		std::ifstream stream(Full(path), std::ios::binary);
		std::stringstream buffer;
		buffer << stream.rdbuf();
		return buffer.str();
	}

	void Write(const String& path, const String& text)
	{
		std::error_code ec;
		fs::create_directories(Full(path).parent_path(), ec);
		std::ofstream stream(Full(path), std::ios::binary | std::ios::trunc);
		stream << text;
	}

	// A JSON file shaped like a .gameobject, holding one material reference.
	String HolderJson(const String& uuid, const String& path)
	{
		return "{\n    \"gameobject\": {\n        \"material\": { \"uuid\": \"" + uuid + "\", \"path\": \"" + path + "\" }\n    }\n}\n";
	}

	void TestIds()
	{
		GAUNTLET_LOGI("Asset ids");
		const AssetId a = AssetId::Generate();
		const AssetId b = AssetId::Generate();
		Check(a.IsValid() && a != b, "fresh ids are valid and distinct");
		const String text = a.ToString();
		Check(text.size() == 36 && text[14] == '4', "text form is 8-4-4-4-12, version 4");
		Check(AssetId::FromString(text) == a, "text round trip");
		Check(!AssetId::FromString("not-an-id").IsValid(), "malformed text gives nil");
		const AssetId d1 = AssetId::Derive(a, "mesh/Body_0");
		Check(d1 == AssetId::Derive(a, "mesh/Body_0") && d1 != AssetId::Derive(a, "mesh/Body_1") && d1 != AssetId::Derive(b, "mesh/Body_0"),
			"derived ids are stable and depend on base and key");
		Check(d1.ToString()[14] == '8', "derived ids are version 8");
		Check(AssetId::FromLegacyPath("[assets]\\a.mesh") == AssetId::FromLegacyPath("[assets]/a.mesh"), "legacy ids ignore the separator");
	}

	void TestHeaders()
	{
		GAUNTLET_LOGI("Headers");
		AssetHeader header;
		header.id = AssetId::Generate();
		header.type = "Mesh";
		header.sourcePath = "[assets]/x.fbx";
		header.sourceKey = "mesh/_Body_0";

		String json = "{\r\n    \"material\": {\r\n        \"x\": 1\r\n    }\r\n}";
		Check(AssetFile::SpliceJsonHeader(json, header), "splice a header into JSON");
		AssetHeader back;
		Check(AssetFile::ReadJsonHeader(json, back) && back.id == header.id && back.sourceKey == header.sourceKey, "read the spliced header back");
		Check(json.find("\"material\"") != String::npos && JsonDocument::Parse(json).Root()["material"]["x"].GetInt() == 1, "the rest of the document is intact");
		header.id = AssetId::Generate();
		AssetFile::SpliceJsonHeader(json, header);
		Check(AssetFile::ReadJsonHeader(json, back) && back.id == header.id && json.find("\"meta\"") == json.rfind("\"meta\""), "splicing again replaces the header");
		Check(json.find("\r\n") != String::npos && json.find("\n") == json.find("\r\n") + 1, "line endings are kept");

		const String bin = ROOT + "/payload.texture";
		Write(bin, String("PAYLOAD\0BYTES", 13));
		Check(AssetFile::RewriteHeader(bin, AssetHeaderKind::BINARY, header), "add a header to a binary file");
		Check(AssetFile::ReadHeader(bin, AssetHeaderKind::BINARY, back) && back.id == header.id, "read the binary header");
		header.id = AssetId::Generate();
		AssetFile::RewriteHeader(bin, AssetHeaderKind::BINARY, header);
		std::ifstream stream(Full(bin), std::ios::binary);
		AssetFile::ReadBinaryHeader(stream, &back);
		std::stringstream rest;
		rest << stream.rdbuf();
		Check(back.id == header.id && rest.str() == String("PAYLOAD\0BYTES", 13), "rewriting keeps the payload byte for byte");

		header.id = AssetId::Generate();
		const String text = ROOT + "/x.shader";
		Write(text, "#pragma property A float 1\nvoid main() {}\n");
		AssetFile::RewriteHeader(text, AssetHeaderKind::COMMENT, header);
		SizeType start = 0;
		const String shader = Read(text);
		Check(AssetFile::ReadCommentHeader(shader, back, &start) && back.id == header.id && shader.substr(start) == "#pragma property A float 1\nvoid main() {}\n",
			"comment header on a text file");
	}

	void TestRegistryAndReferences()
	{
		GAUNTLET_LOGI("Registry and references");

		// A material saved through the cache gets a header with a fresh id.
		Resource<Material> made = Resource<Material>::Create(Material(), "selftest material");
		const String matPath = ROOT + "/a.material";
		Check(made.Save(matPath), "save a memory material to a file");
		AssetHeader header;
		Check(AssetFile::ReadHeader(matPath, AssetHeaderKind::JSON, header) && header.type == "Material", "the saved file has a header");
		const AssetId id = header.id;
		Check(made.GetId() == id && made.GetOrigin() == ResourceOrigin::FILE, "the memory resource became the file's");
		Check(AssetRegistry::Resolve(matPath) == id, "the registry knows it by path");

		const String holder = ROOT + "/holder.gameobject";
		Write(holder, HolderJson(id.ToString(), matPath));
		AssetRegistry::Scan();
		const List<AssetId> users = AssetRegistry::GetReferencedBy(id);
		const AssetRecord* holderRec = AssetRegistry::FindByPath(holder);
		Check(holderRec && std::find(users.begin(), users.end(), holderRec->id) != users.end(), "referenced-by finds the file that refers to it");

		// Moving keeps the id, so the reference by id still resolves.
		const String moved = ROOT + "/sub/b.material";
		fs::create_directories(Full(ROOT + "/sub"));
		Check(AssetRegistry::Move(matPath, moved), "move the material");
		const AssetRecord* rec = AssetRegistry::Find(id);
		Check(rec && rec->path == moved, "the id now points at the new path");
		Check(made.GetPath() == moved, "a loaded handle shows the new path");
		Resource<Material> byId(id, matPath);
		Check(byId.IsValid() && byId == made, "a reference by id still finds it");
		AssetRegistry::Scan();
		Check(AssetRegistry::Find(id) && AssetRegistry::Find(id)->path == moved, "a rescan agrees");

		// Saving a reference writes the id and the current path.
		{
			std::ostringstream out;
			{
				cereal::JSONOutputArchive ar(out);
				ar(cereal::make_nvp("material", byId));
			}
			const JsonDocument doc = JsonDocument::Parse(out.str());
			Check(doc.Root()["material"]["uuid"].GetString() == id.ToString() && doc.Root()["material"]["path"].GetString() == moved,
				"a reference is written as { uuid, path } with the new path");
		}

		// Old-style references still load.
		{
			std::istringstream in("{ \"material\": { \"storage\": 1, \"filename\": \"" + moved + "\" } }");
			cereal::JSONInputArchive ar(in);
			Resource<Material> legacy;
			ar(cereal::make_nvp("material", legacy));
			Check(legacy.IsValid() && legacy.GetId() == id, "an old { storage, filename } reference loads");
		}

		// A copy made outside the editor has the same id: the editor gives the copy a new one.
		std::error_code ec;
		fs::copy_file(Full(moved), Full(ROOT + "/copy.material"), ec);
		AssetRegistry::Scan();
		const AssetRecord* copy = AssetRegistry::FindByPath(ROOT + "/copy.material");
		AssetHeader copyHeader;
		AssetFile::ReadHeader(ROOT + "/copy.material", AssetHeaderKind::JSON, copyHeader);
		Check(AssetRegistry::Find(id) && AssetRegistry::Find(id)->path == moved, "the original keeps its id");
		Check(copy && copy->id != id && copyHeader.id == copy->id, "the copy got a new id, written into its file");

		// A missing id keeps its reference, so saving doesn't lose it.
		const AssetId gone = AssetId::Generate();
		Resource<Material> missing(gone, "[assets]/nowhere.material");
		Check(!missing.IsValid() && missing.HasReference() && missing.GetState() == ResourceState::MISSING, "a missing id gives a missing handle");
		{
			std::ostringstream out;
			{
				cereal::JSONOutputArchive ar(out);
				ar(cereal::make_nvp("material", missing));
			}
			Check(JsonDocument::Parse(out.str()).Root()["material"]["uuid"].GetString() == gone.ToString(), "saving keeps the missing reference");
		}
		Write(ROOT + "/broken.gameobject", HolderJson(gone.ToString(), "[assets]/nowhere.material"));
		AssetRegistry::Scan();
		bool listed = false;
		for (const AssetProblem& p : AssetRegistry::GetProblems())
			listed |= p.kind == AssetProblemKind::MISSING_REFERENCE && p.id == gone;
		Check(listed, "the missing reference is listed as a problem");

		// Unreferenced resources stay until Collect().
		const ResourceHandle handle = byId.GetHandle();
		made = Resource<Material>();
		byId = Resource<Material>();
		Check(ResourceCache::GetData(handle, Type<Material>::Id()) != nullptr, "released resources stay loaded until Collect");
		ResourceCache::Collect();
		Check(ResourceCache::GetData(handle, Type<Material>::Id()) == nullptr, "Collect unloads them, and the old handle reads as nothing");
	}

	void TestInlineResources()
	{
		GAUNTLET_LOGI("Inline resources");
		const String container = ROOT + "/inline.gameobject";
		Material base;
		base.SetValue("u_selftest", 0.25f);
		Resource<Material> made = Resource<Material>::CreateInline(new Material(base), container, "Body");
		Check(made.IsValid() && made.GetOrigin() == ResourceOrigin::SUBRESOURCE && made.GetId().IsValid(), "an inline material has its own id");
		Check(made.GetPath() == container + "#Body", "its path is container#name");
		Check(ResourceCache::UniqueInlineName(container, "Body") != "Body", "a second one gets a different name");
		const AssetId id = made.GetId();

		// Write it into the container the way a .gameobject is saved.
		String text = "{\n    \"gameobject\": {\n        \"material\": { \"uuid\": \"" + id.ToString() + "\", \"path\": \"" + container + "#Body\" }\n    }\n}\n";
		Check(AssetFile::InsertJsonMember(text, "resources", ResourceCache::WriteInline(container)), "write the inline section into the file");
		Write(container, text);
		const JsonDocument doc = JsonDocument::Parse(text);
		Check(doc.Root()["resources"].IsArray() && doc.Root()["resources"].At(0)["uuid"].GetString() == id.ToString()
			&& doc.Root()["resources"].At(0)["name"].GetString() == "Body" && doc.Root()["resources"].At(0)["type"].GetString() == "Material",
			"the section lists it by uuid, type and name");
		AssetRegistry::Scan();
		const AssetRecord* rec = AssetRegistry::Find(id);
		Check(rec && rec->IsSubresource() && AssetRegistry::Resolve(container + "#Body") == id, "the registry finds it inside its file");

		// Released and collected, it loads again from the file's section.
		made = Resource<Material>();
		ResourceCache::Collect();
		Resource<Material> again(id, container + "#Body");
		Check(again.IsValid() && again.GetOrigin() == ResourceOrigin::SUBRESOURCE, "a reference by id loads it from its file");
		Check(again.IsValid() && again->GetValue("u_selftest").x == 0.25f, "with its data");

		// Undo restores the section: unchanged data keeps the loaded resource.
		const ResourceHandle before = again.GetHandle();
		ResourceCache::RestoreInline(container, ResourceCache::WriteInline(container));
		Check(again.GetHandle() == before && again->GetValue("u_selftest").x == 0.25f, "restoring the same section changes nothing");

		// A copy is unique to its slot.
		Resource<Material> copy = again.CopyInline(container, ResourceCache::UniqueInlineName(container, "Body"));
		Check(copy.IsValid() && copy.GetId() != id && copy->GetValue("u_selftest").x == 0.25f, "a copy gets a new id and the same data");
		Check(ResourceCache::GetInline(container).size() == 2, "the container now holds two");

		// Saving as a file keeps the id, so references don't change.
		const String file = ROOT + "/inline_body.material";
		Check(again.Save(file) && again.GetOrigin() == ResourceOrigin::FILE && again.GetId() == id, "save as file keeps the id");
		AssetHeader header;
		Check(AssetFile::ReadHeader(file, AssetHeaderKind::JSON, header) && header.id == id, "the new file's header has that id");
		Check(AssetRegistry::Find(id) && AssetRegistry::Find(id)->path == file && !AssetRegistry::Find(id)->IsSubresource(), "the registry now knows it as a file");
		Check(ResourceCache::GetInline(container).size() == 1, "and it left the container");

		// Moving the container moves its inline resources.
		ResourceCache::RenameContainer(container, ROOT + "/renamed.gameobject");
		Check(copy.GetPath().rfind(ROOT + "/renamed.gameobject#", 0) == 0, "renaming the container renames their paths");

		copy = Resource<Material>();
		again = Resource<Material>();
	}

	// Saves [data] to [a], loads it back, saves that to [b]: the two files must match.
	template <typename T>
	bool RoundTrips(const T& data, const String& a, const String& b)
	{
		AssetHeader header;
		header.id = AssetId::Generate();
		header.type = "Test";
		T back;
		if (!Resource<T>::Save(a, data, header) || !Resource<T>::Load(a, back) || back.IsBinaryFile() != data.IsBinaryFile())
			return false;
		if (!data.IsBinaryFile())
			return Resource<T>::Save(b, back, header) && Read(a) == Read(b);
		// Binary isn't byte-stable (hash maps keep no order): compare what was saved with what
		// came back, written as JSON.
		T original = data, loaded = back;
		original.SetBinaryFile(false);
		loaded.SetBinaryFile(false);
		return Resource<T>::Save(a + ".json", original, header) && Resource<T>::Save(b + ".json", loaded, header) && Read(a + ".json") == Read(b + ".json");
	}

	// The Asset Editor's runtime side: sockets and events reach an Animator, and objects placed
	// from a .gameobject are kept as asset + overrides, so they follow the asset.
	void TestAnimatorAndPlacedObjects()
	{
		GAUNTLET_LOGI("Animator sockets and events, placed objects as asset + overrides");
		List<Skeleton::Bone> bones(2);
		bones[1].local.data[12] = 0.25f;
		HashMap<String, SizeType> boneMap{ { "Root", 0 }, { "Spine", 1 } };
		Tree<String> tree;
		const TreeNodeId root = tree.CreateNode("Root");
		const TreeNodeId spine = tree.CreateNode("Spine");
		tree.AddChild(root, spine);
		Skeleton skeleton(bones, boneMap, tree);
		Skeleton::Socket socket;
		socket.name = "weapon";
		socket.bone = "Spine";
		socket.position = Vec3(0, 0.5f, 0);
		skeleton.SetSockets({ socket });
		Animation walk("Walk", 24.0f, 30.0f, HashMap<String, Animation::Keyframes>());
		walk.SetEvents({ { 0.0f, "Start" }, { 0.4f, "Footstep" } });

		Animator anim;
		anim.SetSkeleton(Resource<Skeleton>::Create(skeleton, "[selftest]/a.skeleton"));
		anim.AddAnimation(Resource<Animation>::Create(walk, "[selftest]/a.animation"));
		anim.SetBlendTime(0.0f);
		anim.SetCurrent(0);
		anim.Update(0.3f);
		Check(anim.GetFiredEvents() == List<String>{ "Start" }, "an event at the start fires when the clip starts");
		anim.Update(0.2f);
		Check(anim.GetFiredEvents() == List<String>{ "Footstep" }, "an event fires when the playhead passes it");
		anim.Update(0.5f);
		Check(anim.GetFiredEvents() == List<String>{ "Start" } && std::fabs(anim.GetTime() - 0.2f) < 1e-4f, "and again round the loop");
		anim.SetTime(0.4f);
		anim.Update(0.0f);
		Check(std::fabs(anim.GetTime() - 0.4f) < 1e-4f && anim.GetFiredEvents().empty(), "setting the time jumps there without firing");
		const Mat4 bone = anim.GetBoneMatrix("Spine");
		const Mat4 sock = anim.GetSocketMatrix("weapon");
		Check(std::fabs(sock.data[12] - bone.data[12]) < 1e-5f && std::fabs(sock.data[13] - (bone.data[13] + 0.5f)) < 1e-5f, "a socket's matrix is its bone's plus its offset");
		Check(anim.GetSocketMatrix("Spine").data[12] == bone.data[12], "a bone's name works as a socket");
		anim.OnRemoved();

		auto light = [](const char* id, bool named, const char* intensity, const String& color) {
			return String("{\"polymorphic_id\":") + id + (named ? ",\"polymorphic_name\":\"Light\"" : "") + ",\"ptr_wrapper\":{\"id\":2147483649"
				+ ",\"data\":{\"intensity\":" + intensity + ",\"color\":" + color + ",\"range\":5.0}}}";
		};
		const String white = "{\"x\":1.0,\"y\":1.0,\"z\":1.0}", red = "{\"x\":1.0,\"y\":0.0,\"z\":0.0}", green = "{\"x\":0.0,\"y\":1.0,\"z\":0.0}";
		auto transform = [](const char* id, bool named) {
			return String("{\"polymorphic_id\":") + id + (named ? ",\"polymorphic_name\":\"Transform\"" : "") + ",\"ptr_wrapper\":{\"id\":2147483649"
				+ ",\"data\":{\"position\":{\"x\":4.0,\"y\":0.0,\"z\":0.0}}}}";
		};
		const String assetPath = ROOT + "/L.gameobject";
		auto asset = [&](const char* intensity, const String& color) {
			Write(assetPath, "{\"meta\":{\"type\":\"GameObject\"},\"gameobject\":{\"name\":\"L\",\"className\":\"L\",\"components\":[" + light("2147483649", true, intensity, color) + "]}}");
			PlacedObjects::InvalidateAsset(assetPath);
		};
		asset("1.0", white);
		auto object = [&](const char* name, const char* assetFile, const String& components) {
			return String("{\"name\":\"") + name + "\",\"className\":\"L\",\"entity\":{\"id\":1},\"components\":[" + components + "],\"asset\":\"" + assetFile + "\",\"properties\":[]}";
		};
		const String L = assetPath, other = ROOT + "/Missing.gameobject";
		const String scene = "{\"scene\":{\"gameObjects\":["
			+ object("a", L.c_str(), transform("2147483649", true) + "," + light("2147483650", true, "1.0", green)) + ","
			+ object("b", L.c_str(), light("2", false, "3.0", white)) + ","
			+ object("c", other.c_str(), light("2", false, "1.0", white)) + ","
			+ object("d", L.c_str(), light("2", false, "1.0", white)) + ","
			+ object("e", L.c_str(), transform("1", false)) + ","
			+ object("f", "", light("2", false, "1.0", white)) + "]}}";

		PlacedObjects::Stats stats;
		const String compact = PlacedObjects::Compact(scene, &stats);
		const JsonDocument cdoc = JsonDocument::Parse(compact);
		const JsonValue cobjs = cdoc.Root()["scene"]["gameObjects"];
		auto overrides = [&](SizeType o) { return cobjs.At(o)["overrides"]; };
		Check(stats.instances == 4 && stats.missing == 1, "a scene keeps the objects placed from an asset as asset + overrides");
		Check(!cobjs.At(0)["components"].Exists() && overrides(0)["components"]["Light"]["color"]["y"].GetNumber() == 1.0
			&& !overrides(0)["components"]["Light"]["intensity"].Exists(), "an override holds only the values that differ from the asset");
		Check(!overrides(0)["components"]["Transform"].Exists() && !overrides(0)["added"].Exists(), "a component the asset doesn't have isn't kept: instances have their asset's components");
		Check(overrides(1)["components"]["Light"]["intensity"].GetNumber() == 3.0 && !overrides(1)["components"]["Light"]["color"].Exists(), "another instance keeps its own overrides");
		Check(overrides(3).IsObject() && !overrides(3)["components"].Exists(), "an instance like its asset overrides nothing");
		Check(overrides(4).IsObject() && !overrides(4)["removed"].Exists() && !overrides(4)["components"].Exists(), "nor does one that lacks an asset component: it comes back");
		Check(cobjs.At(2)["components"].IsArray() && cobjs.At(5)["components"].IsArray(), "objects whose asset is missing, or with none, keep their components");
		Check(compact.find("\"polymorphic_name\": \"Light\"") != String::npos && compact.find("polymorphic_name") == compact.rfind("polymorphic_name")
			&& compact.find("\"id\": 2147483650") != String::npos && compact.find("\"id\": 2147483651") == String::npos,
			"what's left is numbered again: a type named where it first appears, pointers counted");

		auto light0 = [](const JsonValue& objs, SizeType o) {
			const JsonValue comps = objs.At(o)["components"];
			for (SizeType i = 0; i < comps.Size(); ++i)
				if (comps.At(i)["ptr_wrapper"]["data"]["intensity"].Exists())
					return comps.At(i)["ptr_wrapper"]["data"];
			return JsonValue();
		};
		{
			const String expanded = PlacedObjects::Expand(compact);
			const JsonDocument edoc = JsonDocument::Parse(expanded);
			const JsonValue objs = edoc.Root()["scene"]["gameObjects"];
			Check(light0(objs, 0)["intensity"].GetNumber() == 1.0 && light0(objs, 0)["color"]["y"].GetNumber() == 1.0 && objs.At(0)["components"].Size() == 1
				&& light0(objs, 1)["intensity"].GetNumber() == 3.0, "loading puts each instance back as it was saved");
			Check(objs.At(4)["components"].Size() == 1 && light0(objs, 4)["intensity"].GetNumber() == 1.0, "with its asset's components");
			Check(PlacedObjects::Compact(expanded) == compact, "compacting what loading gives is the same scene");
			SizeType names = 0, pos = 0;
			while ((pos = expanded.find("polymorphic_name", pos)) != String::npos) { names++; pos++; }
			Check(names == 1 && expanded.find("\"id\": 2147483654") != String::npos && expanded.find("\"id\": 2147483655") == String::npos,
				"types and pointers are numbered as cereal numbers them");
		}
		{
			// Scenes from before: an "added" component the asset has is read as its changes, others go.
			const String legacy = "{\"scene\":{\"gameObjects\":[{\"name\":\"g\",\"className\":\"L\",\"entity\":{\"id\":1},\"overrides\":{"
				"\"added\":[{\"type\":\"Light\",\"data\":{\"intensity\":9.0}},{\"type\":\"Camera\",\"data\":{}}],\"removed\":[\"Light\"]},"
				"\"asset\":\"" + L + "\",\"properties\":[]}]}}";
			const JsonDocument edoc = JsonDocument::Parse(PlacedObjects::Expand(legacy));
			const JsonValue objs = edoc.Root()["scene"]["gameObjects"];
			Check(objs.At(0)["components"].Size() == 1 && light0(objs, 0)["intensity"].GetNumber() == 9.0 && light0(objs, 0)["range"].GetNumber() == 5.0,
				"an older scene's added component the asset has becomes its overrides; one it hasn't, and removals, are dropped");
		}

		asset("2.0", red);
		{
			const JsonDocument edoc = JsonDocument::Parse(PlacedObjects::Expand(compact));
			const JsonValue objs = edoc.Root()["scene"]["gameObjects"];
			Check(light0(objs, 0)["intensity"].GetNumber() == 2.0 && light0(objs, 0)["color"]["y"].GetNumber() == 1.0,
				"changing the asset changes its instances: a value an instance doesn't override follows the asset");
			Check(light0(objs, 1)["intensity"].GetNumber() == 3.0 && light0(objs, 1)["color"]["y"].GetNumber() == 0.0, "an override stays over the asset's new value");
			Check(light0(objs, 3)["intensity"].GetNumber() == 2.0 && light0(objs, 3)["color"]["x"].GetNumber() == 1.0, "an instance that overrides nothing is the asset as it is now");
		}
		fs::remove(Full(assetPath));
		PlacedObjects::InvalidateAsset(assetPath);

		// The project's own scenes: what loading makes of each, compacted, is the file again.
		SizeType scenes = 0, stable = 0, instances = 0;
		AssetRegistry::ForEach([&](const AssetRecord& rec)
		{
			if (rec.path.size() < 6 || rec.path.compare(rec.path.size() - 6, 6, ".scene") != 0)
				return;
			const String text = Read(rec.path);
			PlacedObjects::Stats stats;
			const String expanded = PlacedObjects::Expand(text, &stats);
			scenes++;
			instances += stats.instances;
			stable += stats.missing == 0 && PlacedObjects::Compact(expanded) == PlacedObjects::Compact(text) ? 1 : 0;
		});
		Check(stable == scenes, "each of the project's " + std::to_string(scenes) + " scenes (" + std::to_string(instances) + " instances) expands and compacts back to itself");

		// A real instance in a loaded scene: its overrides, and reverting them field by field.
		const String crypt = "[assets]/Scenes/crypt.scene";
		if (File::Exists(crypt))
		{
			Scene::Load(crypt);
			// An instance that overrides its Transform and a field of another component.
			GameObjectBase* instance = nullptr;
			String component, field;
			for (GameObjectBase* obj : Scene::GetCurrent().GetGameObjects())
			{
				const JsonDocument doc = JsonDocument::Parse(PlacedObjects::ObjectOverrides(*obj));
				if (!doc.Root()["components"]["Transform"].Exists())
					continue;
				doc.Root()["components"].ForEachMember([&](std::string_view key, JsonValue value) {
					if (key == "Transform" || !component.empty())
						return;
					value.ForEachMember([&](std::string_view name, JsonValue) {
						if (field.empty())
							field = String(name);
					});
					if (!field.empty())
						component = String(key);
				});
				if (!component.empty())
				{
					instance = obj;
					break;
				}
			}
			Check(instance != nullptr, "an instance in a loaded scene reports what it overrides");
			if (instance)
			{
				auto overridden = [&](const String& f) {
					const JsonDocument doc = JsonDocument::Parse(PlacedObjects::ObjectOverrides(*instance));
					return f.empty() ? doc.Root()["components"][component].Exists() : doc.Root()["components"][component][f].Exists();
				};
				auto transform = [&] { return JsonDocument::Parse(PlacedObjects::ObjectOverrides(*instance)).Root()["components"]["Transform"].Exists(); };
				const bool one = PlacedObjects::Revert(*instance, component, field);
				Check(one && !overridden(field) && transform(), "reverting a field (" + component + "." + field + ") puts the asset's value back in it alone");
				Check(!PlacedObjects::Revert(*instance, component, field), "reverting a field that isn't overridden changes nothing");
				PlacedObjects::Revert(*instance, component);
				Check(!overridden("") && transform(), "reverting a component puts all of it back and leaves the others");
			}

			// Components a class declares (#!components): there before its constructor, and required.
			auto names = [](const List<String>& list) { String s; for (const auto& n : list) s += n + " "; return s; };
			if (GameObject::IsRegistered("Barrel") && GameObject::IsRegistered("Chest"))
			{
				const auto& barrel = GameObject::GetClassMetaData("Barrel");
				Check(names(barrel.components) == "Transform MeshFilter MeshRenderer Collider ", "a class's #!components are read, in component order (" + names(barrel.components) + ")");
				Check(names(GameObject::GetClassMetaData("Chest").components) == "Transform MeshFilter MeshRenderer Collider ",
					"a subclass (Chest) has its base class's components (Interactable's)");

				GameObjectData data;
				data.name = "SelfTestBarrel";
				data.className = "Barrel";
				data.entity = Entity::Invalid();
				data.components.push_back(Script::FindComponentClass("Light")->make());
				GameObjectBase& made = GameObject::NewFromData(Scene::GetCurrent(), data);
				String order;
				for (ComponentBase* c : made.GetEntity().GetComponents())
					order += Script::FindComponentClass(c->GetTypeId())->name + " ";
				Check(order == "Transform MeshFilter MeshRenderer Collider Light ", "an object has its class's components and its data's (an asset's light), in component order (" + order + ")");

				GameObjectData bare;
				bare.className = "Barrel";
				bare.components.push_back(Script::FindComponentClass("Light")->make());
				Check(GameObject::AddDeclaredComponents(bare) && bare.components.size() == 5 && bare.components[0]->GetTypeId() == Script::FindComponentClass("Transform")->typeId
					&& !GameObject::AddDeclaredComponents(bare), "an asset is given the components its class declares, once");
			}
			Scene::LoadFromString("{\"scene\":{\"gameObjects\":[]}}");	// no objects left for shutdown
		}
	}

	void TestFormats()
	{
		GAUNTLET_LOGI("Skeleton and animation formats");
		List<Skeleton::Bone> bones(3);
		bones[1].local.data[12] = 0.25f;
		bones[2].offset.data[13] = -1.5e-7f;
		HashMap<String, SizeType> boneMap{ { "Root", 0 }, { "Spine", 1 }, { "Hand \"R\"", 2 } };
		Tree<String> tree;
		const TreeNodeId root = tree.CreateNode("Root");
		const TreeNodeId spine = tree.CreateNode("Spine");
		const TreeNodeId hand = tree.CreateNode("Hand \"R\"");
		tree.AddChild(root, spine);
		tree.AddChild(spine, hand);
		Skeleton skeleton(bones, boneMap, tree);
		Skeleton::Socket socket;
		socket.name = "weapon";
		socket.bone = "Hand \"R\"";
		socket.position = Vec3(0.1f, 0.2f, 0.3f);
		skeleton.SetSockets({ socket });
		Check(RoundTrips(skeleton, ROOT + "/a.skeleton", ROOT + "/b.skeleton"), "a skeleton survives saving and loading");
		Skeleton back;
		Resource<Skeleton>::Load(ROOT + "/a.skeleton", back);
		Check(back.GetBones().size() == 3 && back.GetBones()[back.GetBoneMap().at("Spine")].local.data[12] == 0.25f
			&& back.GetParentName("Hand \"R\"") == "Spine" && back.GetParentName("Root").empty()
			&& back.GetBoneTree().GetNode(back.GetBoneTree().GetRoot()).data == "Root", "its bones, matrices and hierarchy");
		Check(back.FindSocket("weapon") && back.FindSocket("weapon")->position.y == 0.2f && back.FindSocket("weapon")->bone == "Hand \"R\"", "and its sockets");
		Check(JsonDocument::Parse(Read(ROOT + "/a.skeleton")).Root()["skeleton"]["bones"].Size() == 3, "the file is JSON");

		Animation::Keyframes keys;
		keys.positionKeys.push_back({ Vec3(1, 2, 3), 0.0f });
		keys.positionKeys.push_back({ Vec3(1.5f, 2, 3), 12.0f });
		keys.rotationKeys.push_back({ Quat(0, 0.7071068f, 0, 0.7071068f), 0.0f });
		Animation animation("Walk", 24.0f, 30.0f, { { "Spine", keys }, { "Root", Animation::Keyframes() } });
		animation.SetEvents({ { 0.4f, "Footstep" } });
		Check(RoundTrips(animation, ROOT + "/a.animation", ROOT + "/b.animation"), "an animation survives saving and loading");
		Animation clip;
		Resource<Animation>::Load(ROOT + "/a.animation", clip);
		const auto& spineKeys = clip.GetChannels().at("Spine");
		Check(clip.GetName() == "Walk" && clip.GetDuration() == 24.0f && spineKeys.positionKeys.size() == 2 && spineKeys.positionKeys[1].position.x == 1.5f
			&& spineKeys.positionKeys[1].timeStamp == 12.0f && spineKeys.rotationKeys[0].rotation.w == 0.7071068f, "its keys");
		Check(clip.GetEvents().size() == 1 && clip.GetEvents()[0].name == "Footstep" && clip.GetEvents()[0].time == 0.4f && clip.GetLength() == 0.8f, "and its events");

		// The binary form, under the same extension: loading tells the forms apart and saving keeps it.
		Check(!clip.IsBinaryFile() && !back.IsBinaryFile(), "files written as JSON load as JSON");
		animation.SetBinaryFile(true);
		skeleton.SetBinaryFile(true);
		Check(RoundTrips(animation, ROOT + "/c.animation", ROOT + "/d.animation") && RoundTrips(skeleton, ROOT + "/c.skeleton", ROOT + "/d.skeleton"),
			"binary clips and rigs load back the same, and stay binary");
		Animation binClip;
		Skeleton binSkel;
		Resource<Animation>::Load(ROOT + "/c.animation", binClip);
		Resource<Skeleton>::Load(ROOT + "/c.skeleton", binSkel);
		Check(binClip.IsBinaryFile() && binSkel.IsBinaryFile() && Read(ROOT + "/c.animation").compare(0, 4, "GRES") == 0, "they're binary, with the binary header");
		Check(binClip.GetEvents().size() == 1 && binClip.GetEvents()[0].name == "Footstep" && binClip.GetChannels().at("Spine").positionKeys[1].position.x == 1.5f
			&& binSkel.FindSocket("weapon") && binSkel.FindSocket("weapon")->position.z == 0.3f, "with their keys, events and sockets");
		AssetHeader binHeader;
		Check(AssetFile::ReadHeader(ROOT + "/c.animation", AssetHeaderKind::JSON, binHeader) && binHeader.type == "Test", "the registry reads a binary file's header under the JSON extension");
		Check(Read(ROOT + "/c.animation").size() * 2 < Read(ROOT + "/a.animation").size() + 400, "binary is smaller");

		// Import settings live in the header, in either form.
		AssetHeader withImport;
		withImport.id = AssetId::Generate();
		withImport.type = "Animation";
		withImport.sourcePath = "[assets]/Model.fbx";
		withImport.SetImport("format", "binary");
		withImport.SetImport("scale", "0.01");
		AssetHeader readText, readBinary;
		animation.SetBinaryFile(false);
		const bool savedText = Resource<Animation>::Save(ROOT + "/e.animation", animation, withImport);
		animation.SetBinaryFile(true);
		const bool savedBinary = Resource<Animation>::Save(ROOT + "/f.animation", animation, withImport);
		Check(savedText && savedBinary && AssetFile::ReadHeader(ROOT + "/e.animation", AssetHeaderKind::JSON, readText)
			&& AssetFile::ReadHeader(ROOT + "/f.animation", AssetHeaderKind::JSON, readBinary)
			&& readText.GetImport("format") == "binary" && readText.GetImport("scale") == "0.01" && readBinary.import == withImport.import,
			"import settings survive in a JSON header and a binary one");
		Check(AssetImporter::SetClipFormat(ROOT + "/f.animation", false) && Read(ROOT + "/f.animation").find('{') == 0
			&& AssetFile::ReadHeader(ROOT + "/f.animation", AssetHeaderKind::JSON, readBinary) && readBinary.GetImport("format") == "text"
			&& readBinary.GetImport("scale") == "0.01" && !AssetImporter::WantsBinary(ROOT + "/f.animation"),
			"switching a clip's form records it as its import setting, keeping the others");

		// Every skeleton and animation in the project: what's loaded saves and loads back the same.
		SizeType total = 0;
		SizeType same = 0;
		String first;
		File::FindEach("[assets]", ".skeleton", [&](const String& path, const String&)
			{
				Skeleton data;
				total++;
				if (Resource<Skeleton>::Load(path, data) && RoundTrips(data, ROOT + "/p.skeleton", ROOT + "/q.skeleton"))
					same++;
				else if (first.empty())
					first = path;
			});
		File::FindEach("[assets]", ".animation", [&](const String& path, const String&)
			{
				Animation data;
				total++;
				if (Resource<Animation>::Load(path, data) && RoundTrips(data, ROOT + "/p.animation", ROOT + "/q.animation"))
					same++;
				else if (first.empty())
					first = path;
			});
		Check(total == same, fmt::format("all {} skeletons and animations in the project round-trip exactly{}", total, first.empty() ? "" : " (not " + first + ")"));
	}

	void TestDataAssets()
	{
		GAUNTLET_LOGI("Data assets");
		Write(ROOT + "/selftest_sword.wren",
			"import \"framework\" for DataAsset\n"
			"class SelftestSword is DataAsset {\n"
			"    #!property(type = \"float\", default = 10)\n"
			"    damage { property(\"damage\") }\n"
			"    #!property(type = \"string\", default = \"Sword\")\n"
			"    title { property(\"title\") }\n"
			"}\n");
		Runtime::Reload();
		const List<GameObjectPropertyDecl>* decls = DataAsset::GetClassProperties("SelftestSword");
		Check(decls && decls->size() == 2, "a script class that is DataAsset is registered with its fields");

		DataAsset sword;
		sword.className = "SelftestSword";
		Check(sword.Get("damage") && sword.Get("damage")->value.x == 10.0f, "an unset field is the class default");
		GameObjectProperty damage;
		damage.name = "damage";
		damage.value.x = 42.0f;
		sword.Set(damage);
		const String path = ROOT + "/sword.data";
		Check(Resource<DataAsset>::Create(sword, "sword").Save(path), "save a data asset");
		AssetHeader header;
		Check(AssetFile::ReadHeader(path, AssetHeaderKind::JSON, header) && header.type == "DataAsset", "the file has a DataAsset header");
		ResourceCache::Collect();
		Resource<DataAsset> loaded(path);
		Check(loaded && loaded->className == "SelftestSword" && loaded->Get("damage")->value.x == 42.0f && loaded->Get("title")->text == "Sword",
			"it loads back with its values and the defaults");

		Check(Script::Run("selftest_data",
			"import \"framework\" for DataAsset\n"
			"var s = DataAsset.load(\"" + path + "\")\n"
			"if (s == null) Fiber.abort(\"load gave null\")\n"
			"if (s.type.name != \"SelftestSword\" || !(s is DataAsset)) Fiber.abort(\"wrong class %(s.type)\")\n"
			"if (s.damage != 42 || s.title != \"Sword\") Fiber.abort(\"wrong values %(s.damage) %(s.title)\")\n"
			"if (DataAsset.load(\"[assets]/nowhere.data\") != null) Fiber.abort(\"a missing file should give null\")\n"),
			"DataAsset.load in Wren gives an object of its class with its values");

		// Built in to a .gameobject, like a material.
		const String container = ROOT + "/holder2.gameobject";
		Resource<DataAsset> builtIn = Resource<DataAsset>::CreateInline(new DataAsset(sword), container, "Stats");
		const String section = ResourceCache::WriteInline(container);
		const JsonDocument doc = JsonDocument::Parse(section);
		Check(builtIn && doc.Root().At(0)["type"].GetString() == "DataAsset" && doc.Root().At(0)["data"]["class"].GetString() == "SelftestSword",
			"a data asset can be built in to a file");
		builtIn = Resource<DataAsset>();
		loaded = Resource<DataAsset>();
		fs::remove(Full(ROOT + "/selftest_sword.wren"));
		Runtime::Reload();
	}

	void TestExternalFiles()
	{
		GAUNTLET_LOGI("Someone else's files and plain text");
		const String source = ROOT + "/art/picture.png";
		const String script = ROOT + "/art/tool.wren";
		const String output = ROOT + "/art/picture.texture";
		Write(source, "not really a png");
		Write(script, "System.print(\"hi\")");
		Write(output, String("PAYLOAD", 7));
		AssetHeader header;
		header.id = AssetId::Generate();
		header.type = "Texture";
		header.sourcePath = source;
		header.sourceKey = "texture/";
		AssetFile::RewriteHeader(output, AssetHeaderKind::BINARY, header);
		AssetRegistry::Scan();

		const AssetRecord* rec = AssetRegistry::FindByPath(source);
		Check(rec && rec->IsExternal() && !rec->legacy, "an image is found by its path and needs no converting");
		Check(AssetRegistry::Resolve(source) == AssetId::FromLegacyPath(source) && AssetRegistry::PersistentId(source).empty(), "its id comes from its path, so references keep only the path");
		const AssetRecord* code = AssetRegistry::FindByPath(script);
		Check(code && code->IsNamed() && code->id == AssetId::FromName("tool.wren"), "a script is plain text, found by its name");
		Check(AssetRegistry::Resolve("tool.wren") == code->id, "a script resolves by its file name alone");

		const AssetId codeId = code ? code->id : AssetId();	// a scan replaces the records

		// A new empty scene (the asset browser's New Scene) is an asset with an id of its own.
		const String emptyScene = ROOT + "/art/empty.scene";
		Scene::Create(emptyScene);
		AssetRegistry::Scan();
		const AssetRecord* sceneRec = AssetRegistry::FindByPath(emptyScene);
		Check(sceneRec && sceneRec->type == "Scene" && !sceneRec->legacy, "a new empty scene has a header with an id");
		fs::remove(Full(emptyScene));

		// New Asset > Animation and Skeleton: empty, in the JSON form, with ids.
		const String clipPath = ROOT + "/art/NewAnimation.animation";
		const String rigPath = ROOT + "/art/NewSkeleton.skeleton";
		Animation clip("NewAnimation", 30.0f, 30.0f, {});
		clip.SetBinaryFile(false);
		Resource<Animation>::Create(clip, "NewAnimation").Save(clipPath);
		Skeleton rig;
		rig.SetBinaryFile(false);
		Resource<Skeleton>::Create(rig, "NewSkeleton").Save(rigPath);
		AssetRegistry::Scan();
		const AssetRecord* clipRec = AssetRegistry::FindByPath(clipPath);
		const AssetRecord* rigRec = AssetRegistry::FindByPath(rigPath);
		Check(clipRec && !clipRec->legacy && Read(clipPath).find('{') == 0, "a new animation is JSON with an id");
		Check(rigRec && !rigRec->legacy && Read(rigPath).find('{') == 0, "a new skeleton is JSON with an id");
		Animation back;
		Check(Resource<Animation>::Load(clipPath, back) && back.GetName() == "NewAnimation", "a new animation loads back");
		fs::remove(Full(clipPath));
		fs::remove(Full(rigPath));

		// What uses a file, before it's deleted: a script that imports it, and (in a project with
		// Gilded Sin's shaders) the shaders that include an include.
		Write(ROOT + "/art/user.wren", "import \"tool\" for Tool\n");
		AssetRegistry::Scan();
		const List<String> scriptUsers = AssetRegistry::GetUsers(script);
		Check(std::find(scriptUsers.begin(), scriptUsers.end(), ROOT + "/art/user.wren") != scriptUsers.end(), "a script that imports a script uses it");
		Check(AssetRegistry::GetUsers(ROOT + "/art").empty(), "a folder isn't used by the files inside it");
		fs::remove(Full(ROOT + "/art/user.wren"));
		if (AssetRegistry::FindByName("Gauntlet.slang") && AssetRegistry::FindByName("SimpleLit.shader"))
		{
			const List<String> includers = AssetRegistry::GetUsers(AssetRegistry::FindByName("Gauntlet.slang")->path);
			Check(std::find(includers.begin(), includers.end(), AssetRegistry::FindByName("SimpleLit.shader")->path) != includers.end(), "a shader that includes an include uses it");
			Check(!AssetRegistry::GetUsers(AssetRegistry::FindByName("SimpleLit.shader")->path).empty(), "a shader is used by its materials");
		}
		AssetRegistry::Scan();

		// Names are unique: a second file with a name already taken is reported, and a rename onto one refused.
		const String other = ROOT + "/art/other.wren";
		Write(other, "System.print(\"other\")");
		AssetRegistry::Scan();
		Check(AssetRegistry::NameTakenBy(ROOT + "/elsewhere/tool.wren") == script, "a name another script has is taken");
		Check(AssetRegistry::NameTakenBy(script).empty(), "a script's own name isn't taken by itself");
		Check(!AssetRegistry::Move(other, ROOT + "/art/sub/tool.wren") && File::Exists(other), "renaming a script to a taken name is refused");
		Write(ROOT + "/copy/tool.wren", "System.print(\"copy\")");
		AssetRegistry::Scan();
		bool duplicate = false;
		for (const AssetProblem& problem : AssetRegistry::GetProblems())
			duplicate |= problem.kind == AssetProblemKind::DUPLICATE_NAME && problem.path == ROOT + "/copy/tool.wren";
		Check(duplicate && AssetRegistry::Resolve("tool.wren") == codeId, "a copy made outside the editor is a duplicate name; the first keeps it");
		fs::remove(Full(ROOT + "/copy/tool.wren"));
		fs::remove(Full(other));
		AssetRegistry::Scan();
		bool sourceMissing = false;
		for (const AssetProblem& problem : AssetRegistry::GetProblems())
			sourceMissing |= problem.kind == AssetProblemKind::MISSING_SOURCE && problem.path == output;
		Check(!sourceMissing, "the output finds its source");

		Check(AssetRegistry::Move(source, ROOT + "/art/renamed.png"), "move the source in the editor");
		AssetHeader moved;
		Check(AssetFile::ReadHeader(output, AssetHeaderKind::BINARY, moved) && moved.sourcePath == ROOT + "/art/renamed.png" && moved.id == header.id, "the output now names the moved source and keeps its id");
		Check(AssetRegistry::Resolve(ROOT + "/art/renamed.png") == AssetId::FromLegacyPath(ROOT + "/art/renamed.png"), "the moved source is found at its new path");

		bool second = false;
		for (const auto& entry : fs::recursive_directory_iterator(Full(ROOT)))
			second |= entry.path().extension() == ".meta";
		Check(!second, "no file anywhere has a second file next to it");
	}

	// .gpak: write, read back through a mount, the cook cache, and damage detection.
	void TestPacks()
	{
		GAUNTLET_LOGI("Packs");
		const fs::path dir = Full(ROOT) / "pack";
		std::error_code ec;
		fs::create_directories(dir / "src" / "Sub", ec);
		String json = "{\n";
		for (int i = 0; i < 500; i++)
			json += "    \"key" + std::to_string(i) + "\": [1, 2, 3, 4],\n";
		json += "    \"end\": 0\n}\n";
		String noise;
		u32 x = 12345;
		for (int i = 0; i < 4096; i++) { x = x * 1103515245u + 12345u; noise += static_cast<char>(x >> 24); }
		const auto put = [&](const char* name, const String& text)
		{
			std::ofstream out(dir / "src" / name, std::ios::binary);
			out << text;
		};
		put("a.json", json);
		put("Sub/Noise.bin", noise);
		put("Sub/sound.ogg", "OggS fake");
		put("empty.txt", "");
		const List<PackInput> inputs = {
			{ "a.json", (dir / "src" / "a.json").u8string() },
			{ "Sub/Noise.bin", (dir / "src" / "Sub" / "Noise.bin").u8string() },
			{ "Sub/sound.ogg", (dir / "src" / "Sub" / "sound.ogg").u8string() },
			{ "empty.txt", (dir / "src" / "empty.txt").u8string() },
		};
		PackWriteOptions options;
		options.level = 3;
		options.cacheDir = (dir / "cache").u8string();
		PackWriteResult result;
		const String packPath = (dir / "test.gpak").u8string();
		Check(PackWriter::Write(packPath, inputs, options, result) && result.files == 4 && result.cached == 0, "write a pack");
		Check(result.storedBytes < result.rawBytes, "it's smaller than its files");

		auto pack = std::make_shared<PackMount>();
		String error;
		Check(pack->Open(packPath, Pack::Key(), &error), "open it" + (error.empty() ? String() : ": " + error));
		const auto entry = [&](const String& path) -> const Pack::Entry*
		{
			for (const auto& e : pack->GetEntries())
				if (e.path == path) return &e;
			return nullptr;
		};
		Check(entry("a.json") && entry("a.json")->codec == Pack::Codec::ZSTD, "text is compressed");
		Check(entry("Sub/Noise.bin") && entry("Sub/Noise.bin")->codec == Pack::Codec::RAW, "data zstd can't shrink is stored as is");
		Check(entry("Sub/sound.ogg") && entry("Sub/sound.ogg")->codec == Pack::Codec::RAW, ".ogg is stored without trying");
		bool aligned = true, verified = true;
		for (const auto& e : pack->GetEntries())
		{
			aligned = aligned && e.offset % Pack::ALIGNMENT == 0;
			verified = verified && pack->Verify(e);
		}
		Check(aligned && verified, "every blob is aligned and matches its hash");

		const String root = "[selftestpack]";
		File::Mount(root, pack);
		File::SetLooseFiles(root, false);
		Check(File::ReadTextFile(root + "/a.json") == json && File::ReadBinaryFile(root + "/sub/noise.bin").size() == noise.size()
			&& File::Exists(root + "/empty.txt") && File::ReadBinaryFile(root + "/empty.txt").empty(), "files read back through the mount");
		List<FileHandle> listed;
		File::ListFiles(root + "/Sub", listed);
		Check(listed.size() == 2 && File::Exists(root + "/Sub") && !File::Exists(root + "/nope.json"), "folders list and missing files are missing");
		File::Unmount(pack.get());
		File::SetLooseFiles(root, true);
		pack.reset();

		Check(PackWriter::Write(packPath, inputs, options, result) && result.cached == 2, "packing again takes the compressed blobs from the cook cache");
		{
			PackMount again;
			Check(again.Open(packPath) && again.GetEntries().size() == 4 && again.Verify(again.GetEntries()[0]), "and makes a pack that reads the same");
		}

		// Damage: flip a byte inside a compressed blob, then break the header.
		{
			PackMount reader;
			reader.Open(packPath);
			u64 at = 0;
			for (const auto& e : reader.GetEntries())
				if (e.path == "a.json") at = e.offset + e.storedSize / 2;
			std::fstream file(fs::u8path(packPath), std::ios::in | std::ios::out | std::ios::binary);
			file.seekg(static_cast<std::streamoff>(at));
			char c = 0;
			file.get(c);
			file.seekp(static_cast<std::streamoff>(at));
			file.put(static_cast<char>(c ^ 0x5A));
		}
		{
			PackMount damaged;
			damaged.Open(packPath);
			const Pack::Entry* e = nullptr;
			for (const auto& item : damaged.GetEntries())
				if (item.path == "a.json") e = &item;
			Check(e && !damaged.Verify(*e), "a damaged blob fails its check");
		}
		{
			std::fstream file(fs::u8path(packPath), std::ios::in | std::ios::out | std::ios::binary);
			file.seekp(0);
			file.write("JUNK", 4);
		}
		{
			PackMount junk;
			String why;
			Check(!junk.Open(packPath, Pack::Key(), &why) && !why.empty(), "a file that isn't a pack is refused");
		}
	}

	// Encrypted packs, the player's key slot, hidden entries and the secrets store.
	String Num(double value, int decimals)
	{
		char buffer[32];
		std::snprintf(buffer, sizeof(buffer), "%.*f", decimals, value);
		return buffer;
	}

	// Largest and mean per-channel difference between two RGBA8 images, over the channels in mask.
	void Difference(const List<u8>& a, const List<u8>& b, size_t pixels, const bool mask[4], int& worst, double& mean)
	{
		worst = 0;
		double sum = 0;
		int counted = 0;
		for (size_t i = 0; i < pixels * 4; i++)
		{
			if (!mask[i % 4])
				continue;
			const int d = std::abs(int(a[i]) - int(b[i]));
			worst = std::max(worst, d);
			sum += d;
			counted++;
		}
		mean = counted ? sum / counted : 0;
	}

	void TestTextureCook()
	{
		GAUNTLET_LOGI("Texture cooking");
		Check(TextureCodec::LevelBytes(TextureFormat::BC7_UNORM, 8, 8) == 64 && TextureCodec::LevelBytes(TextureFormat::BC1_UNORM, 6, 2) == 16
			&& TextureCodec::LevelBytes(TextureFormat::RGBA8_UNORM, 3, 3) == 36 && TextureCodec::FullMipCount(1024, 512) == 11 && TextureCodec::FullMipCount(1, 1) == 1
			&& TextureCodec::Bytes(TextureFormat::BC4_UNORM, 8, 8, 4) == 32 + 8 + 8 + 8,
			"level and chain sizes (blocks round up, small levels are one block)");

		// A smooth gradient with an alpha ramp, and a palette of flat 8x8 cells like the models'.
		Texture gradient;
		gradient.width = gradient.height = 64;
		gradient.channels = 4;
		gradient.depth = 1;
		gradient.pixels.resize(64 * 64 * 4);
		Texture palette = gradient;
		for (int y = 0; y < 64; y++)
			for (int x = 0; x < 64; x++)
			{
				u8* g = &gradient.pixels[(y * 64 + x) * 4];
				g[0] = u8(x * 4); g[1] = u8(y * 4); g[2] = u8(255 - x * 2); g[3] = u8(128 + y);
				u8* p = &palette.pixels[(y * 64 + x) * 4];
				const int cell = (y / 8) * 8 + x / 8;
				p[0] = u8(cell * 37); p[1] = u8(cell * 91 + 13); p[2] = u8(cell * 53 + 101); p[3] = 255;
			}

		const auto cook = [](const Texture& source, const char* format, bool mips, int maxSize, Texture& out)
		{
			TextureCookSettings settings;
			settings.format = format;
			settings.mips = mips;
			settings.maxSize = maxSize;
			String error;
			return TextureCook::Cook(source, settings, out, error);
		};
		const auto decoded = [](const Texture& t, List<u8>& rgba)
		{
			return TextureCodec::Decode(t.format, t.width, t.height, t.levels, t.pixels, rgba);
		};
		const bool all[4] = { true, true, true, true }, rgb[4] = { true, true, true, false };

		Texture out;
		List<u8> rgba;
		int worst = 0;
		double mean = 0;
		bool ok = cook(gradient, "auto", false, 0, out) && out.format == TextureFormat::BC7_UNORM && out.levels == 1 && out.pixels.size() == 64 * 64 && decoded(out, rgba);
		if (ok) Difference(gradient.pixels, rgba, 64 * 64, all, worst, mean);
		Check(ok && mean < 2.0 && worst < 16, "auto is BC7 and keeps a gradient with alpha close (mean " + Num(mean, 2) + ", worst " + std::to_string(worst) + ")");

		ok = cook(palette, "bc7", false, 0, out) && decoded(out, rgba);
		if (ok) Difference(palette.pixels, rgba, 64 * 64, all, worst, mean);
		Check(ok && worst <= 2, "BC7 keeps flat palette cells (worst " + std::to_string(worst) + ")");

		ok = cook(gradient, "bc1", false, 0, out) && out.format == TextureFormat::BC1_UNORM && out.pixels.size() == 64 * 64 / 2 && decoded(out, rgba);
		if (ok) Difference(gradient.pixels, rgba, 64 * 64, rgb, worst, mean);
		bool opaque = ok;
		for (size_t i = 3; ok && i < rgba.size(); i += 4)
			opaque = opaque && rgba[i] == 255;
		Check(ok && mean < 4.0 && opaque, "BC1 is opaque RGB at half BC7's size (mean " + Num(mean, 2) + ")");

		ok = cook(gradient, "bc4", false, 0, out) && out.format == TextureFormat::BC4_UNORM && decoded(out, rgba);
		bool redOnly = ok;
		for (size_t i = 0; ok && i < rgba.size(); i += 4)
			redOnly = redOnly && std::abs(int(rgba[i]) - int(gradient.pixels[i])) <= 4 && rgba[i + 1] == 0 && rgba[i + 2] == 0 && rgba[i + 3] == 255;
		Check(redOnly, "BC4 keeps red and reads (r, 0, 0, 1)");

		ok = cook(gradient, "bc5", false, 0, out) && out.format == TextureFormat::BC5_UNORM && decoded(out, rgba);
		bool redGreen = ok;
		for (size_t i = 0; ok && i < rgba.size(); i += 4)
			redGreen = redGreen && std::abs(int(rgba[i]) - int(gradient.pixels[i])) <= 4 && std::abs(int(rgba[i + 1]) - int(gradient.pixels[i + 1])) <= 4 && rgba[i + 2] == 0;
		Check(redGreen, "BC5 keeps red and green");

		ok = cook(palette, "bc7", true, 0, out) && out.levels == 7 && out.pixels.size() == TextureCodec::Bytes(TextureFormat::BC7_UNORM, 64, 64, 7) && decoded(out, rgba);
		bool lastIsMean = ok;
		if (ok)
		{
			const u8* last = rgba.data() + rgba.size() - 4;
			for (int c = 0; c < 3; c++)
			{
				double sum = 0;
				for (size_t i = c; i < palette.pixels.size(); i += 4)
					sum += palette.pixels[i];
				lastIsMean = lastIsMean && std::abs(last[c] - sum / (64 * 64)) <= 3;
			}
		}
		Check(lastIsMean, "mips go down to 1x1, which is the image's average");

		ok = cook(gradient, "rgba8", false, 16, out) && out.width == 16 && out.height == 16 && out.format == TextureFormat::RGBA8_UNORM && out.pixels.size() == 16 * 16 * 4;
		Check(ok && std::abs(int(out.pixels[0]) - 6) <= 1, "max size scales down by halves, averaging (rgba8 stays uncompressed)");

		Texture odd = gradient;
		odd.width = odd.height = 6;
		odd.pixels.resize(6 * 6 * 4);
		Check(cook(odd, "bc7", false, 0, out) && out.format == TextureFormat::RGBA8_UNORM, "a size that isn't a multiple of 4 stays RGBA8");

		// Files: cooking a .texture's bytes keeps its header, and loads like any texture.
		AssetHeader header;
		header.type = "Texture";
		header.id = AssetId::Generate();
		const auto bytesOf = [](const Texture& t, const AssetHeader& h)
		{
			std::ostringstream stream(std::ios::binary);
			Texture::Write(stream, t, h);
			const std::string text = stream.str();
			return List<char>(text.begin(), text.end());
		};
		const auto readBack = [](const List<char>& bytes, Texture& t, AssetHeader& h)
		{
			std::istringstream stream(std::string(bytes.data(), bytes.size()), std::ios::binary);
			return Texture::Read(stream, t, &h);
		};
		TextureCookSettings defaults;
		List<char> file = bytesOf(palette, header);
		const List<char> source = file;
		String error;
		Texture back;
		AssetHeader backHeader;
		ok = TextureCook::CookFile(file, defaults, error) && readBack(file, back, backHeader);
		Check(ok && back.format == TextureFormat::BC7_UNORM && backHeader.id == header.id && backHeader.version == Texture::COOKED_VERSION && file.size() < source.size() / 3,
			"a .texture file cooks in place, keeping its id (version 2)");
		const List<char> cookedOnce = file;
		Check(TextureCook::CookFile(file, defaults, error) && file == cookedOnce, "a cooked file isn't cooked again");

		defaults.format = "rgba8";
		file = source;
		Check(TextureCook::CookFile(file, defaults, error) && file == source, "rgba8 without mips or resize leaves the file as it is");

		AssetHeader overridden = header;
		overridden.SetCook("format", "bc1");
		overridden.SetCook("mips", "on");
		file = bytesOf(palette, overridden);
		ok = TextureCook::CookFile(file, defaults, error) && readBack(file, back, backHeader);
		Check(ok && back.format == TextureFormat::BC1_UNORM && back.levels == 7 && backHeader.GetCook("format") == "bc1",
			"a texture's own cook settings win over the project's");

		{
			const String path = ROOT + "/cooked.texture";
			std::ofstream(Full(path), std::ios::binary).write(file.data(), static_cast<std::streamsize>(file.size()));
			Texture loaded;
			ok = Resource<Texture>::Load(path, loaded);
			Check(ok && loaded.levels == 7 && loaded.GetTexture() != INVALID_GRAPHICS_HANDLE
				&& (loaded.format == TextureFormat::BC1_UNORM || (!Graphics::IsFormatSupported(TextureFormat::BC1_UNORM) && loaded.format == TextureFormat::RGBA8_UNORM)),
				String("a cooked texture loads with its mips (") + (Graphics::IsFormatSupported(TextureFormat::BC1_UNORM) ? "on the GPU as BC1" : "decoded, no BC1 here") + ")");
			if (ok)
				Resource<Texture>::Unload(loaded);
		}
	}

	void TestMeshCook()
	{
		GAUNTLET_LOGI("Mesh cooking");
		// A grid of quads, each with its own four vertices (so neighbours' corners are duplicates),
		// skinned to two bones with weights that don't round evenly.
		const int N = 12;
		List<Vec3> positions, normals, tangents;
		List<Vec4> colors, weights;
		List<Vec2> uvs;
		List<Vec4i> bones;
		List<u32> triangles;
		for (int y = 0; y < N; y++)
			for (int x = 0; x < N; x++)
			{
				const u32 base = static_cast<u32>(positions.size());
				const int corners[4][2] = { { x, y }, { x + 1, y }, { x + 1, y + 1 }, { x, y + 1 } };
				for (const auto& c : corners)
				{
					positions.push_back(Vec3(c[0] * 0.5f, 0.0f, c[1] * 0.5f));
					const f32 tilt = c[0] * 0.05f;
					const f32 len = std::sqrt(tilt * tilt + 1.0f);
					normals.push_back(Vec3(tilt / len, 1.0f / len, 0.0f));
					tangents.push_back(Vec3(1, 0, 0));
					colors.push_back(Vec4(c[0] / f32(N), c[1] / f32(N), 0.5f, 1.0f));
					uvs.push_back(Vec2(c[0] / f32(N), c[1] / f32(N)));
					bones.push_back(Vec4i(c[0] % 3, 1 + c[1] % 2, 0, 0));
					const f32 w = 0.3333f + 0.01f * c[1];
					weights.push_back(Vec4(w, 1.0f - w, 0.0f, 0.0f));
				}
				for (u32 i : { 0u, 2u, 1u, 0u, 3u, 2u })
					triangles.push_back(base + i);
			}
		Mesh mesh(Mat4::Identity(), positions, colors, normals, tangents, uvs, bones, weights, triangles);

		List<Mesh::Vertex> packed;
		Mesh::PackVertices(mesh, packed);
		Mesh back;
		Mesh::UnpackVertices(packed, back);
		bool exact = true, close = true, sums = true;
		for (SizeType i = 0; i < packed.size(); i++)
		{
			exact = exact && back.GetVertices()[i].x == positions[i].x && back.GetVertices()[i].z == positions[i].z && back.GetUvs()[i].x == uvs[i].x
				&& back.GetBones()[i].x == bones[i].x && back.GetBones()[i].y == bones[i].y;
			close = close && std::fabs(back.GetNormals()[i].x - normals[i].x) <= 0.5f / 127 + 1e-6f && std::fabs(back.GetColors()[i].x - colors[i].x) <= 0.5f / 255 + 1e-6f;
			sums = sums && packed[i].weights[0] + packed[i].weights[1] + packed[i].weights[2] + packed[i].weights[3] == 255;
		}
		Check(sizeof(Mesh::Vertex) == 44 && exact, "the GPU vertex is 44 bytes; positions, uvs and bones are exact");
		Check(close, "normals and colours round to the nearest step");
		Check(sums, "skin weights still add up to one after rounding");

		AssetHeader header;
		header.type = "Mesh";
		header.id = AssetId::Generate();
		const auto bytesOf = [](const Mesh& m, const AssetHeader& h)
		{
			std::ostringstream stream(std::ios::binary);
			AssetHeader written = h;
			written.version = 1;
			AssetFile::WriteBinaryHeader(stream, written);
			{
				cereal::PortableBinaryOutputArchive archive(stream);
				archive(cereal::make_nvp("mesh", m));
			}
			const std::string text = stream.str();
			return List<char>(text.begin(), text.end());
		};
		List<char> file = bytesOf(mesh, header);
		const List<char> source = file;
		String error;
		MeshCook::Stats stats;
		Mesh cooked;
		AssetHeader cookedHeader;
		List<Mesh::Vertex> cookedVertices;
		bool ok = MeshCook::CookFile(file, true, error, &stats);
		{
			std::istringstream in(std::string(file.data(), file.size()), std::ios::binary);
			ok = ok && Mesh::Read(in, cooked, &cookedHeader, &cookedVertices);
		}
		Check(ok && cookedHeader.version == Mesh::COOKED_VERSION && cookedHeader.id == header.id && file.size() < source.size() / 3,
			"a .mesh file cooks in place, keeping its id, at a third of the size or less (" + std::to_string(source.size()) + " -> " + std::to_string(file.size()) + " bytes)");
		Check(ok && stats.merged > 0 && cooked.GetVertices().size() == positions.size() - stats.merged && cookedVertices.size() == cooked.GetVertices().size(),
			"identical vertices are merged (" + std::to_string(stats.vertices) + " -> " + std::to_string(stats.vertices - stats.merged) + ")");

		// The same triangles over the same corners, whatever the order.
		const auto corners = [](const Mesh& m)
		{
			List<std::array<f32, 9>> tris;
			const auto& t = m.GetTriangles();
			const auto& v = m.GetVertices();
			for (SizeType i = 0; i + 2 < t.size(); i += 3)
			{
				std::array<Vec3, 3> c = { v[t[i]], v[t[i + 1]], v[t[i + 2]] };
				// Rotate so the smallest corner leads, keeping the winding.
				int lead = 0;
				for (int k = 1; k < 3; k++)
					if (std::tie(c[k].x, c[k].y, c[k].z) < std::tie(c[lead].x, c[lead].y, c[lead].z))
						lead = k;
				std::array<f32, 9> key;
				for (int k = 0; k < 3; k++)
				{
					const Vec3& p = c[(lead + k) % 3];
					key[k * 3] = p.x; key[k * 3 + 1] = p.y; key[k * 3 + 2] = p.z;
				}
				tris.push_back(key);
			}
			std::sort(tris.begin(), tris.end());
			return tris;
		};
		Check(ok && corners(cooked) == corners(mesh), "the cooked mesh has the same triangles, with the same winding");
		Check(ok && stats.acmrAfter <= stats.acmrBefore, "the vertex cache does as well or better (ACMR " + Num(stats.acmrBefore, 2) + " -> " + Num(stats.acmrAfter, 2) + ")");

		const List<char> cookedOnce = file;
		Check(MeshCook::CookFile(file, true, error) && file == cookedOnce, "a cooked mesh isn't cooked again");
		file = source;
		Check(MeshCook::CookFile(file, false, error) && file == source, "with Cook Meshes off it ships as it is");
		AssetHeader off = header;
		off.SetCook("optimize", "off");
		file = bytesOf(mesh, off);
		const List<char> offSource = file;
		Check(MeshCook::CookFile(file, true, error) && file == offSource, "a mesh's own \"optimize\": \"off\" wins");

		{
			const String path = ROOT + "/cooked.mesh";
			std::ofstream(Full(path), std::ios::binary).write(cookedOnce.data(), static_cast<std::streamsize>(cookedOnce.size()));
			Mesh loaded;
			ok = Resource<Mesh>::Load(path, loaded);
			Check(ok && loaded.GetVertexBuffers() != INVALID_GRAPHICS_HANDLE && loaded.GetTriangles().size() == triangles.size() && loaded.GetBoundsRadius() > 0,
				"a cooked mesh loads, with its buffers and bounds");
			if (ok)
				Resource<Mesh>::Unload(loaded);
		}
	}

	// What the animator computes for a track at a time (animator.cpp: the segment's lerp/slerp,
	// extrapolating past the ends).
	template <typename TKey, typename TLerp>
	auto SampleTrack(const List<TKey>& keys, f32 time, TLerp lerp)
	{
		if (keys.size() == 1)
			return lerp(keys[0], keys[0], 0.0f);
		const auto it = std::upper_bound(keys.begin() + 1, keys.end() - 1, time, [](f32 t, const TKey& key) { return t < key.timeStamp; });
		const SizeType i0 = (SizeType)(it - (keys.begin() + 1));
		const f32 t = (time - keys[i0].timeStamp) / (keys[i0 + 1].timeStamp - keys[i0].timeStamp);
		return lerp(keys[i0], keys[i0 + 1], t);
	}

	void TestAnimCook()
	{
		GAUNTLET_LOGI("Animation cooking");
		// 61 keys a track: a hip that walks in a straight line (reducible to its ends), a spine that
		// sways (a curve), a bone that never moves, and a constant scale.
		HashMap<String, Animation::Keyframes> channels;
		auto& hips = channels["Hips"];
		auto& spine = channels["Spine"];
		auto& still = channels["Hand"];
		for (int i = 0; i <= 60; i++)
		{
			const f32 t = f32(i);
			hips.positionKeys.push_back({ Vec3(0.0f, 95.0f, t * 2.5f), t });
			hips.rotationKeys.push_back({ Quat(0, 0, 0, 1), t });
			const f32 angle = 0.4f * std::sin(t * 0.21f);
			spine.rotationKeys.push_back({ Quat(0.0f, std::sin(angle * 0.5f), 0.0f, std::cos(angle * 0.5f)), t });
			spine.positionKeys.push_back({ Vec3(0.0f, 10.0f + 0.5f * std::sin(t * 0.3f), 0.0f), t });
			still.positionKeys.push_back({ Vec3(3.0f, 0.0f, 0.0f), t });
			still.rotationKeys.push_back({ Quat(0.1f, 0.2f, 0.3f, std::sqrt(1.0f - 0.14f)), t });
			still.scaleKeys.push_back({ Vec3(1, 1, 1), t });
		}
		Animation clip("Walk", 60.0f, 30.0f, channels);
		clip.SetEvents({ { 0.5f, "Footstep" }, { 1.5f, "Footstep" } });
		Animation reduced = clip;
		AnimCook::Stats stats;
		AnimCook::Reduce(reduced, &stats);
		const auto& r = reduced.GetChannels();
		Check(r.at("Hips").positionKeys.size() == 4 && r.at("Hips").rotationKeys.size() == 1 && r.at("Hand").positionKeys.size() == 1
			&& r.at("Hand").rotationKeys.size() == 1 && r.at("Hand").scaleKeys.size() == 1,
			"a straight line keeps its end keys, a still bone one key a track");
		Check(r.at("Spine").rotationKeys.size() > 4 && r.at("Spine").rotationKeys.size() < 61, "a curve keeps the keys it needs (" + std::to_string(r.at("Spine").rotationKeys.size()) + " of 61)");

		// Sampled densely, including past the ends, the reduced clip moves as the original did.
		const auto lerpPos = [](const Animation::PositionKey& a, const Animation::PositionKey& b, f32 t) { return Vec3::Lerp(a.position, b.position, t); };
		const auto slerp = [](const Animation::RotationKey& a, const Animation::RotationKey& b, f32 t) { return Quat::Slerp(a.rotation, b.rotation, t); };
		const auto angleBetween = [](const Quat& a, const Quat& b) { return AnimCook::AngleDegrees(a, b); };
		f32 worstAngle = 0.0f, worstPos = 0.0f;
		for (f32 time = -2.0f; time <= 62.0f; time += 0.05f)
			for (const char* bone : { "Hips", "Spine", "Hand" })
			{
				worstAngle = std::max(worstAngle, angleBetween(SampleTrack(clip.GetChannels().at(bone).rotationKeys, time, slerp), SampleTrack(r.at(bone).rotationKeys, time, slerp)));
				const Vec3 a = SampleTrack(clip.GetChannels().at(bone).positionKeys, time, lerpPos), b = SampleTrack(r.at(bone).positionKeys, time, lerpPos);
				worstPos = std::max(worstPos, std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)));
			}
		Check(worstAngle <= AnimCook::ROTATION_TOLERANCE_DEGREES * 1.01f && worstPos <= 150.0f * AnimCook::POSITION_TOLERANCE * 1.01f,
			"the reduced clip stays within the tolerances everywhere (" + Num(worstAngle, 4) + " degrees, " + Num(worstPos, 5) + " units)");

		// Files: a JSON clip cooks to the compact binary form, and reads back.
		AssetHeader header;
		header.type = "Animation";
		header.id = AssetId::Generate();
		const String path = ROOT + "/walk.animation";
		Check(Resource<Animation>::Create(clip, path).Save(path, &header), "save a JSON clip");
		List<char> file = File::ReadBinaryFile(path);
		const List<char> source = file;
		String error;
		Animation cooked;
		AssetHeader cookedHeader;
		bool ok = AnimCook::CookFile(file, true, error) && Animation::Read(file, cooked, &cookedHeader);
		Check(ok && cooked.IsBinaryFile() && cookedHeader.version == Animation::COOKED_VERSION && cookedHeader.id == header.id && file.size() * 10 < source.size(),
			"a JSON clip cooks to binary at a tenth of the size or less (" + std::to_string(source.size()) + " -> " + std::to_string(file.size()) + " bytes)");
		bool same = ok && cooked.GetName() == "Walk" && cooked.GetDuration() == 60.0f && cooked.GetTicksPerSecond() == 30.0f && cooked.GetEvents().size() == 2
			&& cooked.GetEvents()[1].name == "Footstep" && cooked.GetChannels().size() == 3;
		f32 packedAngle = 0.0f;
		for (SizeType i = 0; same && i < r.at("Spine").rotationKeys.size(); i++)
		{
			same = same && cooked.GetChannels().at("Spine").rotationKeys[i].timeStamp == r.at("Spine").rotationKeys[i].timeStamp;
			packedAngle = std::max(packedAngle, angleBetween(cooked.GetChannels().at("Spine").rotationKeys[i].rotation, r.at("Spine").rotationKeys[i].rotation));
		}
		Check(same && packedAngle < 0.01f, "the cooked clip keeps its name, length, events and key times; rotations within " + Num(packedAngle, 4) + " degrees");

		const List<char> cookedOnce = file;
		Check(AnimCook::CookFile(file, true, error) && file == cookedOnce, "a cooked clip isn't cooked again");
		file = source;
		Check(AnimCook::CookFile(file, false, error) && file == source, "with Cook Animations off it ships as it is");
		{
			std::ofstream(Full(path), std::ios::binary).write(cookedOnce.data(), static_cast<std::streamsize>(cookedOnce.size()));
			ResourceCache::Collect();
			Animation loaded;
			Check(Resource<Animation>::Load(path, loaded) && loaded.GetChannels().at("Hips").positionKeys.size() == 4, "a cooked clip loads like any other");
		}

		// Patch packs: only files the packs underneath don't have as they are.
		List<PackInput> inputs = { { "a.txt", "", { 'a' } }, { "b.txt", "", { 'b' } }, { "c.txt", "", { 'c', '2' } } };
		HashMap<String, u64> before;
		before["a.txt"] = Pack::Hash("a", 1);
		before["c.txt"] = Pack::Hash("c", 1);
		PackWriteOptions options;
		options.unchanged = [&](const String& relative, u64 hash) { auto it = before.find(relative); return it != before.end() && it->second == hash; };
		PackWriteResult result;
		ok = PackWriter::Write(Full(ROOT + "/patch.gpak").u8string(), inputs, options, result);
		PackMount patch;
		ok = ok && patch.Open(Full(ROOT + "/patch.gpak").u8string());
		Check(ok && result.unchanged == 1 && result.files == 2 && patch.GetEntries().size() == 2 && !patch.Exists("a.txt") && patch.Exists("b.txt") && patch.Exists("c.txt"),
			"a patch pack holds the new and changed files, not the unchanged ones");
		Check(result.entries.size() == 2 && result.entries[0].relative == "b.txt" && result.entries[0].sourceBytes == 1 && result.entries[1].rawBytes == 2,
			"the writer reports each entry's sizes (for the package report)");
	}

	void TestShippedSettings()
	{
		GAUNTLET_LOGI("Shipped project settings");
		const String project = "{\n  \"Name\": \"Test\", \"Engine\": \"1.0.1\",\n"
			"  \"bool\": {\"Demo Unchained\": false, \"Cook Meshes\": true},\n"
			"  \"int\": {\"Max Players\": 4, \"Cook Texture Max Size\": 2048},\n"
			"  \"string\": {\"Main Scene\": \"[assets]/main.scene\", \"Package Exclude\": \"*.fbx\", \"Package Player\": \"standard\", \"Project Id\": \"abc\", \"Title\": \"Test\"}\n}";
		const String shipped = Packager::ShippedSettings(project);
		Check(shipped.find("Cook ") == String::npos && shipped.find("Package ") == String::npos && shipped.find("Project Id") == String::npos,
			"the editor's settings (Cook, Package, Project Id) are left out");
		Check(shipped.find("\"Name\": \"Test\"") != String::npos && shipped.find("Demo Unchained") != String::npos && shipped.find("\"Max Players\": 4") != String::npos
			&& shipped.find("[assets]/main.scene") != String::npos && shipped.find("\"Title\": \"Test\"") != String::npos, "the game's settings and the file's name stay");
		Check(Packager::ShippedSettings("not json").empty(), "a broken .project file gives nothing");
	}

	void TestHardenedKey()
	{
		GAUNTLET_LOGI("Hardened key code");
		const Pack::Key key = Pack::Key::Generate();
		bool roundTrips = true;
		for (int i = 0; i < 20 && roundTrips; i++)
		{
			const HardenedKey::Program program = HardenedKey::Make(key);
			const Pack::Key back = HardenedKey::Run(program);
			roundTrips = back.valid && std::memcmp(back.bytes, key.bytes, 32) == 0 && program.steps.size() >= 24 && program.steps.size() <= 40;
		}
		Check(roundTrips, "programs run forwards give the key back (20 programs)");

		const HardenedKey::Program a = HardenedKey::Make(key), b = HardenedKey::Make(key);
		Check(std::memcmp(a.stored, b.stored, 32) != 0 && std::memcmp(a.stored, key.bytes, 32) != 0, "each program stores different bytes, none of them the key");
		const String sourceA = HardenedKey::Emit(a, key), sourceB = HardenedKey::Emit(b, key);
		Check(sourceA != sourceB && sourceA.find("GauntletHardenedKey") != String::npos && sourceA.find("g_gauntletHardenedInfo") != String::npos,
			"each program's code is different and defines the player's functions");

		// The key's bytes as the code would write them, in any run of four: none should appear.
		bool keyHidden = true;
		const String hex = key.ToHex();
		for (int i = 0; i + 8 <= 64 && keyHidden; i += 2)
			keyHidden = sourceA.find(hex.substr(i, 8)) == String::npos;
		String asLiterals;
		for (int i = 0; i < 4; i++)
		{
			char buffer[8];
			std::snprintf(buffer, sizeof(buffer), "0x%02X, ", key.bytes[i]);
			asLiterals += buffer;
		}
		Check(keyHidden && sourceA.find(asLiterals) == String::npos, "the code doesn't hold the key's bytes");

		// A fake player: the info array's bytes somewhere in a blob.
		const String marker = "g_gauntletHardenedInfo[24] = { ";
		const size_t at = sourceA.find(marker);
		List<char> exe(4096, '\x11');
		bool parsed = at != String::npos;
		if (parsed)
		{
			const char* p = sourceA.c_str() + at + marker.size();
			for (int i = 0; i < 24; i++)
			{
				char* end = nullptr;
				exe[1000 + i] = static_cast<char>(std::strtoul(p, &end, 16));
				p = end + 2;
			}
		}
		u32 check = 0;
		Check(parsed && HardenedKey::ReadPlayerCheck(exe, check) && check == key.Check(), "the packager reads a hardened player's key check");
		List<char> plain(4096, '\x11');
		Check(!HardenedKey::ReadPlayerCheck(plain, check), "a standard player isn't taken for a hardened one");
	}

	void TestEncryption()
	{
		GAUNTLET_LOGI("Encryption and secrets");
		const Pack::Key key = Pack::Key::Generate();
		const Pack::Key other = Pack::Key::Generate();
		Check(key.valid && Pack::Key::FromHex(key.ToHex()).valid && std::memcmp(Pack::Key::FromHex(key.ToHex()).bytes, key.bytes, 32) == 0
			&& !Pack::Key::FromHex("abc").valid && key.Check() != other.Check(), "keys round trip through hex and have distinct checks");

		List<char> data = { 'h', 'e', 'l', 'l', 'o' };
		List<char> sealed = data;
		Pack::Seal(key, "a.txt", sealed);
		List<char> copy = sealed;
		Check(sealed.size() == data.size() + Pack::SEAL_OVERHEAD && Pack::Unseal(key, "a.txt", copy) && copy == data, "seal and unseal");
		copy = sealed;
		Check(!Pack::Unseal(other, "a.txt", copy), "the wrong key fails");
		copy = sealed;
		Check(!Pack::Unseal(key, "b.txt", copy), "another entry's path fails (blobs can't be swapped)");
		copy = sealed;
		copy.back() ^= 1;
		Check(!Pack::Unseal(key, "a.txt", copy), "a changed byte fails");
		List<char> again = data;
		Pack::Seal(key, "a.txt", again);
		Check(again != sealed, "sealing twice gives different bytes (fresh nonce)");

		// The key slot, in a fake executable with the marker the real slot has.
		const Pack::Key none = Pack::PlayerKey();
		Check(!none.valid, "the editor's own slot holds no key");
		{
			List<char> exe(4096, 'x');
			const u8 marker[16] = { 0xC7, 0x3A, 'G', 'K', 'e', 'y', 'S', 'l', 'o', 't', 0x91, 0x5E, 0x02, 0xD4, 0x6B, 0xA8 };
			std::memcpy(exe.data() + 1000, marker, 16);
			std::fill(exe.begin() + 1016, exe.begin() + 1080, '\0');
			Check(!Pack::ReadKeySlot(exe).valid, "an unwritten slot has no key");
			Check(Pack::WriteKeySlot(exe, key), "write a key into the slot");
			const Pack::Key back = Pack::ReadKeySlot(exe);
			Check(back.valid && std::memcmp(back.bytes, key.bytes, 32) == 0, "read it back");
			bool plain = false;
			for (size_t i = 0; i + 32 <= exe.size(); i++)
				plain = plain || std::memcmp(exe.data() + i, key.bytes, 32) == 0;
			Check(!plain, "the key isn't stored as plain bytes");
			std::memcpy(exe.data() + 3000, marker, 16);
			Check(!Pack::WriteKeySlot(exe, key), "two markers: refused");
		}
		{
			// The built player, if it's next to the editor: exactly one slot.
			const String player = Packager::GetGameExecutable();
			std::ifstream in(fs::u8path(player), std::ios::binary);
			if (in)
			{
				List<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
				List<char> keyed = bytes;
				Check(Pack::WriteKeySlot(keyed, key) && keyed.size() == bytes.size(), "the built player has one key slot");
			}
		}

		// An encrypted pack with a hidden entry.
		const fs::path dir = Full(ROOT) / "crypt";
		std::error_code ec;
		fs::create_directories(dir, ec);
		{
			std::ofstream out(dir / "a.json", std::ios::binary);
			for (int i = 0; i < 200; i++) out << "{\"x\": " << i << "}\n";
		}
		List<PackInput> inputs = { { "Docs/a.json", (dir / "a.json").u8string() } };
		PackInput secret;
		secret.relative = Pack::SECRETS_ENTRY;
		const String json = Secrets::ToJson({ { "EOS.ClientSecret", "s3cr3t" } });
		secret.data.assign(json.begin(), json.end());
		secret.hidden = true;
		inputs.push_back(secret);
		PackInput settings;
		settings.relative = Pack::PROJECT_ENTRY;
		const String settingsJson = "{\"string\": {\"Main Scene\": \"[assets]/selftest-level.scene\"}}";
		settings.data.assign(settingsJson.begin(), settingsJson.end());
		settings.hidden = true;
		inputs.push_back(settings);
		PackWriteOptions options;
		options.level = 3;
		options.key = key;
		PackWriteResult result;
		const String packPath = (dir / "crypt.gpak").u8string();
		Check(PackWriter::Write(packPath, inputs, options, result), "write an encrypted pack");
		{
			std::ifstream in(fs::u8path(packPath), std::ios::binary);
			const String bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
			Check(bytes.find("Docs/a.json") == String::npos && bytes.find("s3cr3t") == String::npos && bytes.find("selftest-level") == String::npos, "no file name, secret or project setting shows in its bytes");
		}
		{
			PackMount noKey, wrongKey;
			String why;
			Check(!noKey.Open(packPath, Pack::Key(), &why) && why.find("no key") != String::npos, "without a key it won't open");
			Check(!wrongKey.Open(packPath, other, &why) && why.find("another key") != String::npos, "with another key it says so");
		}
		auto pack = std::make_shared<PackMount>();
		String error;
		Check(pack->Open(packPath, key, &error) && pack->IsEncrypted(), "with its key it opens" + (error.empty() ? String() : ": " + error));
		bool verified = true;
		for (const auto& e : pack->GetEntries())
			verified = verified && pack->Verify(e);
		Check(verified, "every blob decrypts and matches its hash");
		const String root = "[selftestcrypt]";
		File::Mount(root, pack);
		File::SetLooseFiles(root, false);
		List<FileHandle> listed;
		File::ListFiles(root, listed);
		Check(File::ReadTextFile(root + "/Docs/a.json").size() > 100 && !File::Exists(root + "/secrets") && !File::Exists(root + "/project") && listed.size() == 1, "files read through the mount; the hidden entries aren't files");
		List<char> shipped;
		Check(pack->ReadHidden(Pack::SECRETS_ENTRY, shipped) && String(shipped.begin(), shipped.end()) == json, "the engine reads the hidden entry");
		Check(pack->ReadHidden(Pack::PROJECT_ENTRY, shipped) && String(shipped.begin(), shipped.end()) == settingsJson, "and the project settings beside it");
		File::Unmount(pack.get());
		File::SetLooseFiles(root, true);

		// The per-user store, under a throwaway project id.
		const String savedId = Secrets::GetProjectId();
		const String testId = "selftest-" + AssetId::Generate().ToString();
		Secrets::SetProjectId(testId);
		String value;
		Check(Secrets::Set("Test.Value", "abc 123") && Secrets::Get("Test.Value", value) && value == "abc 123" && Secrets::Source("Test.Value") == "this user", "a value saves in this user's store");
		{
			std::ifstream in(fs::u8path(Secrets::StorePath()), std::ios::binary);
			const String bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
			Check(!bytes.empty() && bytes.find("abc 123") == String::npos && bytes.find("Test.Value") == String::npos, "the store file doesn't show it");
		}
		Secrets::Reload();
		Check(Secrets::Get("Test.Value", value) && value == "abc 123", "and reads back from the file");
		Check(Secrets::Remove("Test.Value") && !Secrets::Get("Test.Value", value), "remove it");
		Check(Secrets::EnvironmentName("EOS.ClientId") == "GAUNTLET_SECRET_EOS_CLIENTID", "environment names");
		Check(Secrets::ParseNames(" A.b ; c,,A.b ") == List<String>{ "A.b", "c" }, "declared names parse");
		fs::remove(fs::u8path(Secrets::StorePath()), ec);
		Secrets::SetProjectId(savedId);
	}

	// The read layer: mounts searched before the disk, so the same loaders read packs.
	void TestShaderCook()
	{
		GAUNTLET_LOGI("Shader cook (Slang)");

		// The #pragma lines of a Slang shader, and what Build makes of a cooked one.
		const String source =
			"#pragma language slang\n#pragma property Albedo texture white\n#pragma property Tint color (1, 0.5, 0.25, 1)\n"
			"#pragma fallback color Tint\n#pragma fallback lighting none\n#pragma blend additive\n"
			"cbuffer ConstantBuffer { float4x4 ViewMtx; float4x4 ProjMtx; float4x4 ViewProjMtx; float4 FrameParams; };\n"
			"cbuffer ModelBuffer { float4x4 WorldMtx; float4x4 MeshMtx; int4 LightIndices; float4 ModelParams; float4 ModelHighlight; };\n"
			"struct V { float4 pos : SV_Position; float2 uv : TEXCOORD0; nointerpolation float4 tint : TEXCOORD1; };\n"
			"[shader(\"vertex\")] V vertexMain([[vk::location(0)]] float3 p : POSITION, [[vk::location(4)]] float2 uv : TEXCOORD0)\n"
			"{ V o; o.pos = mul(ViewProjMtx, mul(WorldMtx, mul(MeshMtx, float4(p, 1.0)))); o.uv = uv; o.tint = ModelHighlight; return o; }\n"
			"[shader(\"fragment\")] float4 pixelMain(V v) : SV_Target { return Albedo.Sample(v.uv) * Tint * v.tint; }\n";
		Check(Shader::IsSlang(source) && !Shader::IsSlang("#pragma property A float 1\n"), "a shader is Slang by its #pragma language line");
		const String prepared = Shader::PrepareSlang(source, ROOT + "/Test.shader");
		Check(prepared.find("#pragma property Tint color") != String::npos && prepared.find("#define Tint (MaterialParams[0])") != String::npos
			&& prepared.find("Sampler2D Albedo;") != String::npos, "prepared: the #pragma lines, then the properties declared");
		Check(Shader::CookCacheName(prepared, "gles") != Shader::CookCacheName(prepared, "other")
			&& Shader::CookCacheName(prepared, "gles") != Shader::CookCacheName(prepared + " ", "gles"), "the cook cache tells targets and sources apart");

		String slangc, spirvCross, error;
		if (!ShaderCook::FindTools(slangc, spirvCross, error))
		{
			GAUNTLET_LOGW("  skipped cooking: {}", error);
			return;
		}
		String gles;
		Check(ShaderCook::Cook(prepared, "gles", String(), gles, error), "cook for GL" + (error.empty() ? String() : ": " + error));
		Check(gles.find("#pragma cooked gles") != String::npos && gles.find("#pragma language") == String::npos
			&& gles.find("#pragma stage vertex") != String::npos && gles.find("#pragma stage pixel") != String::npos, "GL: cooked, with both stages");
		Check(gles.find("uniform ModelBuffer") != String::npos && gles.find("SLANG_ParameterGroup") == String::npos && gles.find("#version") == String::npos,
			"GL: blocks named as the engine binds them, no #version");
		Check(gles.find("out vec2 gauntlet_v0") != String::npos && gles.find("in highp vec2 gauntlet_v0") != String::npos, "GL: varyings named by location in both stages");

		Shader shader;
		Check(shader.Build(gles, ROOT + "/Test.shader") && !shader.IsPlaceholder()
			&& shader.GetVertex() != INVALID_GRAPHICS_HANDLE && shader.GetPixel() != INVALID_GRAPHICS_HANDLE, "a cooked shader builds");
		Check(shader.IsBlended() && shader.GetBlend() == PipelineBlend::ADDITIVE && shader.FindProperty("Tint") && shader.FindProperty("Albedo"),
			"a cooked shader keeps its #pragma lines");
		Check(shader.GetFallback().color == "Tint" && shader.GetFallback().texture == "Albedo" && !shader.GetFallback().lit, "#pragma fallback lines are read");
		Check(shader.GetInstancedVertex() != INVALID_GRAPHICS_HANDLE, "a cooked shader draws instanced");
		String other = gles;
		other.replace(other.find("#pragma cooked gles"), 19, "#pragma cooked other");
		Shader wrong;
		Check(wrong.Build(other, ROOT + "/Test.shader") ? wrong.GetVertex() == INVALID_GRAPHICS_HANDLE : true, "a shader cooked for another GPU doesn't build");
		Shader broken;
		Check(broken.Build("#pragma language slang\n#pragma property A float 1\nthis isn't Slang;\n", ROOT + "/Broken.shader") && broken.IsPlaceholder()
			&& broken.GetVertex() != INVALID_GRAPHICS_HANDLE && broken.FindProperty("A"), "a Slang shader that doesn't cook draws as the placeholder, keeping its properties");

		// The fixed-function preview: any shader builds as its fallback, instanced like the rest.
		Shader::SetFixedFunction(true);
		Shader fixedFn;
		Check(fixedFn.Build(source + "#pragma fallback opacity Fade 0.4\n#pragma property Fade float 1\n", ROOT + "/Fixed.shader")
			&& !fixedFn.IsPlaceholder() && fixedFn.GetVertex() != INVALID_GRAPHICS_HANDLE && fixedFn.GetPixel() != INVALID_GRAPHICS_HANDLE
			&& fixedFn.GetInstancedVertex() != INVALID_GRAPHICS_HANDLE, "fixed-function preview: a shader builds as its fallback, and instanced");
		Check(fixedFn.GetFallback().opacity == "Fade" && fixedFn.GetFallback().opacityScale > 0.39f && fixedFn.GetFallback().opacityScale < 0.41f,
			"#pragma fallback opacity: a property and a scale");
		Shader::SetFixedFunction(false);
		Resource<Shader>::Unload(fixedFn);

		Resource<Shader>::Unload(shader);
		Resource<Shader>::Unload(broken);
	}

	void TestMounts()
	{
		GAUNTLET_LOGI("Mounts");
		const String root = "[selftestmount]";
		auto low = std::make_shared<MemoryMount>();
		low->Add("a.txt", { 'l', 'o', 'w' });
		low->Add("dir/b.bin", { 'B', 'I', 'N' });
		auto high = std::make_shared<MemoryMount>();
		high->Add("A.txt", { 'h', 'i', '\r', '\n', 'x' });
		File::Mount(root, low, 0);
		File::Mount(root, high, 1);
		File::SetLooseFiles(root, false);

		Check(File::ReadTextFile(root + "/a.txt") == "hi\nx", "a higher priority mount wins, case ignored, and text drops \\r");
		Check(File::ReadBinaryFile(root + "/a.txt").size() == 5, "binary reads keep every byte");
		Check(File::Exists(root + "/dir/b.bin") && File::Exists(root + "/dir") && !File::Exists(root + "/nope"), "Exists sees files and folders");
		{
			InputFile file = File::Open(root + "\\dir\\.\\b.bin");
			std::istream& in = file.Stream();
			in.seekg(0, std::ios::end);
			const auto size = in.tellg();
			in.seekg(1);
			char c = 0;
			in.get(c);
			Check(file.FromMount() && size == 3 && c == 'I', "an opened file seeks like an ifstream");
		}
		{
			InputFile missing = File::Open(root + "/nope");
			Check(!missing && !missing.Stream(), "a missing file opens as a failed stream");
		}
		List<FileHandle> listed;
		File::ListFiles(root, listed);
		Check(listed.size() == 2 && listed[0].filename == "A.txt" && listed[1].filename == "dir" && listed[1].isDirectory
			&& listed[1].filepath == root + "/dir", "ListFiles lists a mount's files and folders once");
		String found;
		Check(File::Find(root, "b.bin", found) && found == root + "/dir/b.bin", "Find looks inside mounts");
		File::Unmount(high.get());
		Check(File::ReadTextFile(root + "/a.txt") == "low", "unmounting uncovers the next mount");
		File::Unmount(low.get());
		File::SetLooseFiles(root, true);
		Check(!File::HasMounts(), "nothing left mounted");

		// Every asset the game loads, read with the folder on disk turned off.
		GAUNTLET_LOGI("Every asset loads from a mount, with loose files off");
		const fs::path assets = Full("[assets]");
		auto all = std::make_shared<MemoryMount>();
		std::error_code ec;
		static const char* SHIPPED[] = { ".mesh", ".texture", ".material", ".animation", ".skeleton", ".gameobject",
			".scene", ".shader", ".glsl", ".wren", ".ogg", ".ttf", ".data", ".inputmap", ".json" };
		HashMap<String, List<String>> byExt;
		for (auto it = fs::recursive_directory_iterator(assets, ec); it != fs::recursive_directory_iterator(); it.increment(ec))
		{
			if (ec || !it->is_regular_file())
				continue;
			const String ext = it->path().extension().string();
			if (std::find_if(std::begin(SHIPPED), std::end(SHIPPED), [&](const char* e) { return ext == e; }) == std::end(SHIPPED))
				continue;
			const String relative = fs::relative(it->path(), assets).generic_u8string();
			if (relative.rfind(".asset-selftest", 0) == 0)
				continue;
			std::ifstream in(it->path(), std::ios::binary);
			List<char> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
			all->Add(relative, std::move(data));
			byExt[ext].push_back("[assets]/" + relative);
		}
		File::Mount("[assets]", all);
		File::SetLooseFiles("[assets]", false);

		const auto count = [&](const char* ext) { return byExt.count(ext) ? byExt[ext].size() : SizeType(0); };
		SizeType failed = 0;
		const auto each = [&](const char* ext, const auto& load)
		{
			if (!byExt.count(ext))
				return;
			SizeType bad = 0;
			for (const auto& path : byExt[ext])
			{
				bool ok = false;
				try { ok = load(path); } catch (const std::exception& e) { GAUNTLET_LOGE("  {}: {}", path, e.what()); }
				if (!ok)
				{
					GAUNTLET_LOGE("  could not load {} from the mount", path);
					bad++;
				}
			}
			failed += bad;
			Check(bad == 0, std::to_string(byExt[ext].size() - bad) + " of " + std::to_string(byExt[ext].size()) + " " + ext + " files load");
		};

		each(".mesh", [](const String& path) { Mesh m; const bool ok = Resource<Mesh>::Load(path, m) && !m.GetVertices().empty(); if (ok) Resource<Mesh>::Unload(m); return ok; });
		each(".texture", [](const String& path) { Texture t; const bool ok = Resource<Texture>::Load(path, t) && t.width > 0; if (ok) Resource<Texture>::Unload(t); return ok; });
		each(".skeleton", [](const String& path) { Skeleton k; return Resource<Skeleton>::Load(path, k) && !k.GetBones().empty(); });
		each(".animation", [](const String& path) { Animation a; return Resource<Animation>::Load(path, a) && a.GetDuration() > 0.0f; });
		each(".shader", [](const String& path)
		{
			Shader sh;
			const bool ok = Resource<Shader>::Load(path, sh) && sh.GetVertex() != INVALID_GRAPHICS_HANDLE && sh.GetPixel() != INVALID_GRAPHICS_HANDLE;
			Resource<Shader>::Unload(sh);
			return ok;
		});
		each(".material", [](const String& path) { Material m; const bool ok = Resource<Material>::Load(path, m); if (ok) Resource<Material>::Unload(m); return ok; });
		each(".gameobject", [](const String& path) { GameObjectData::Load(path); return true; });
		each(".scene", [](const String& path) { return JsonDocument::ParseFile(path).Root().IsObject(); });
		each(".wren", [](const String& path)
		{
			const String name = path.substr(path.find_last_of('/') + 1);
			String found;
			return !File::ReadTextFile(path).empty() && File::Find("[assets]", name, found);
		});
		each(".ogg", [](const String& path) { return File::ReadBinaryFile(path).size() > 4; });
		each(".ttf", [](const String& path) { return File::ReadBinaryFile(path).size() > 4; });
		Check(failed == 0 && count(".mesh") > 0 && count(".material") > 0, "the whole project reads without the disk");

		int scripts = 0;
		File::FindEach("[assets]", ".wren", [&](const String&, const String&) { scripts++; });
		Check(scripts == (int)count(".wren"), "FindEach finds every script in the mount");

		File::SetLooseFiles("[assets]", true);
		File::Unmount(all.get());
		ResourceCache::Collect();
	}
}

bool RunAssetSelfTest()
{
	s_failures = 0;
	s_checks = 0;
	std::error_code ec;
	fs::remove_all(Full(ROOT), ec);
	fs::create_directories(Full(ROOT), ec);

	GAUNTLET_LOGI("Resource system self-test in {}", ROOT);
	TestIds();
	TestHeaders();
	TestRegistryAndReferences();
	TestExternalFiles();
	TestInlineResources();
	TestDataAssets();
	TestFormats();
	TestAnimatorAndPlacedObjects();
	TestMounts();
	TestPacks();
	TestEncryption();
	TestShippedSettings();
	TestHardenedKey();
	TestTextureCook();
	TestMeshCook();
	TestAnimCook();
	TestShaderCook();

	ResourceCache::Collect();
	fs::remove_all(Full(ROOT), ec);
	AssetRegistry::Scan();

	if (s_failures == 0)
		GAUNTLET_LOGI("Resource system self-test: all {} checks passed", s_checks);
	else
		GAUNTLET_LOGE("Resource system self-test: {} of {} checks failed", s_failures, s_checks);
	return s_failures == 0;
}
