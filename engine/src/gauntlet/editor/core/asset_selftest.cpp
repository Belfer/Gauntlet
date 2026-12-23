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
#include <gauntlet/framework/components/animator.hpp>
#include "gauntlet/editor/core/placed_objects.hpp"
#include "gauntlet/editor/core/asset_importer.hpp"
#include <gauntlet/engine/modules/script.hpp>
#include <gauntlet/runtime/runtime.hpp>

#include <cereal/archives/json.hpp>
#include <filesystem>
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

	// The Asset Editor's runtime side: sockets and events reach an Animator, and saving a
	// .gameobject updates placed objects field by field.
	void TestAnimatorAndPlacedObjects()
	{
		GAUNTLET_LOGI("Animator sockets and events, placed-object updates");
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
			return String("{\"polymorphic_id\":") + id + (named ? ",\"polymorphic_name\":\"Light\"" : "") + ",\"ptr_wrapper\":{\"id\":" + id
				+ ",\"data\":{\"intensity\":" + intensity + ",\"color\":" + color + ",\"range\":5.0}}}";
		};
		const String white = "{\"x\":1.0,\"y\":1.0,\"z\":1.0}", red = "{\"x\":1.0,\"y\":0.0,\"z\":0.0}", green = "{\"x\":0.0,\"y\":1.0,\"z\":0.0}";
		const String transform = "{\"polymorphic_id\":2147483649,\"polymorphic_name\":\"Transform\",\"ptr_wrapper\":{\"id\":2147483649,\"data\":{\"position\":{\"x\":4.0,\"y\":0.0,\"z\":0.0}}}}";
		const String base = "{\"gameobject\":{\"name\":\"L\",\"className\":\"L\",\"components\":[" + light("2147483649", true, "1.0", white) + "]}}";
		const String updated = "{\"gameobject\":{\"name\":\"L\",\"className\":\"L\",\"components\":[" + light("2147483649", true, "2.0", red) + "]}}";
		String scene = "{\"scene\":{\"gameObjects\":["
			"{\"name\":\"a\",\"className\":\"L\",\"asset\":\"[assets]/L.gameobject\",\"components\":[" + transform + "," + light("2147483650", true, "1.0", green) + "]},"
			"{\"name\":\"b\",\"className\":\"L\",\"asset\":\"[assets]/L.gameobject\",\"components\":[" + light("2147483650", false, "3.0", white) + "]},"
			"{\"name\":\"c\",\"className\":\"L\",\"asset\":\"[assets]/Other.gameobject\",\"components\":[" + light("2147483650", false, "1.0", white) + "]}]}}";
		const PlacedObjects::Result result = PlacedObjects::UpdateText(scene, "[assets]/L.gameobject", base, updated);
		const JsonDocument doc = JsonDocument::Parse(scene);
		const JsonValue objs = doc.Root()["scene"]["gameObjects"];
		auto data = [&](SizeType o, SizeType c) { return objs.At(o)["components"].At(c)["ptr_wrapper"]["data"]; };
		Check(result.objects == 2 && result.fields == 2, "two placed objects get one field each");
		Check(data(0, 1)["intensity"].GetNumber() == 2.0 && data(0, 1)["color"]["y"].GetNumber() == 1.0, "a value the object kept takes the asset's new one; its own colour stays");
		Check(data(1, 0)["intensity"].GetNumber() == 3.0 && data(1, 0)["color"]["y"].GetNumber() == 0.0, "its own intensity stays; the colour it kept follows the asset");
		Check(data(2, 0)["intensity"].GetNumber() == 1.0 && data(0, 0)["position"]["x"].GetNumber() == 4.0, "objects from other assets and other components are left alone");
		String unchanged = scene;
		Check(PlacedObjects::UpdateText(unchanged, "[assets]/L.gameobject", updated, updated).fields == 0 && unchanged == scene, "no change to the asset changes nothing");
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
		Check(code && code->IsExternal(), "a script is plain text, found by its path");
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

	ResourceCache::Collect();
	fs::remove_all(Full(ROOT), ec);
	AssetRegistry::Scan();

	if (s_failures == 0)
		GAUNTLET_LOGI("Resource system self-test: all {} checks passed", s_checks);
	else
		GAUNTLET_LOGE("Resource system self-test: {} of {} checks failed", s_failures, s_checks);
	return s_failures == 0;
}
