#include "gauntlet/engine/modules/network_script.hpp"

#include "gauntlet/engine/modules/network.hpp"
#include "gauntlet/engine/modules/script.hpp"
#include "gauntlet/engine/modules/script_debug.hpp"
#include "gauntlet/engine/network/net_value.hpp"
#include "gauntlet/engine/core/macros.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>

extern "C" {
#include <wren.h>
#include <wren_vm.h>
}

// RPC payloads (Network adds who it is from or for):
//   object: [scene hash u16][network id u32][rpc index u16][arguments]
//   static: [class name: u8 length, bytes][signature: u8 length, bytes][scene hash u16][arguments]
// GameObjects in a static RPC's arguments come through as null when it was sent from another
// scene (its network ids would name other objects here).
// The arguments are NetCodec values. Methods run through the framework module's Rpc class,
// which calls them by name from Wren (a foreign method can't call back into the VM).

namespace
{
	WrenHandle* s_rpcClass = nullptr;      // framework's Rpc
	WrenHandle* s_invokeMethod = nullptr;  // Rpc.invoke_(_,_,_,_)
	WrenHandle* s_networkClass = nullptr;  // network's Network
	WrenHandle* s_dispatchMethod = nullptr; // Network.dispatch_(_,_,_)
	WrenVM* s_handlesVm = nullptr;
	bool s_objectsHere = true;             // whether the RPC being run names this scene's objects

	void ReleaseHandles(WrenVM* vm)
	{
		for (WrenHandle** h : { &s_rpcClass, &s_invokeMethod, &s_networkClass, &s_dispatchMethod })
			if (*h)
			{
				wrenReleaseHandle(vm, *h);
				*h = nullptr;
			}
		s_handlesVm = nullptr;
	}

	bool EnsureHandles(WrenVM* vm)
	{
		if (s_handlesVm == vm && s_rpcClass && s_networkClass)
			return true;
		if (s_handlesVm != nullptr && s_handlesVm != vm)
			ReleaseHandles(s_handlesVm);
		if (!wrenHasModule(vm, "framework") || !wrenHasVariable(vm, "framework", "Rpc") || !wrenHasModule(vm, "network") || !wrenHasVariable(vm, "network", "Network"))
			return false;
		wrenEnsureSlots(vm, 1);
		wrenGetVariable(vm, "framework", "Rpc", 0);
		s_rpcClass = wrenGetSlotHandle(vm, 0);
		wrenGetVariable(vm, "network", "Network", 0);
		s_networkClass = wrenGetSlotHandle(vm, 0);
		s_invokeMethod = wrenMakeCallHandle(vm, "invoke_(_,_,_,_)");
		s_dispatchMethod = wrenMakeCallHandle(vm, "dispatch_(_,_,_)");
		s_handlesVm = vm;
		return true;
	}

	void Abort(WrenVM* vm, const String& message)
	{
		wrenSetSlotString(vm, 0, message.c_str());
		wrenAbortFiber(vm, 0);
	}

	String NameOf(ObjClass* classObj)
	{
		const String name(classObj->name->value, classObj->name->length);
		return name.substr(0, name.find(' '));
	}

	// "name(_,_)" for a name and an argument count.
	String Signature(const String& name, u32 count)
	{
		String sig = name + "(";
		for (u32 i = 0; i < count; ++i)
			sig += i == 0 ? "_" : ",_";
		return sig + ")";
	}

	bool IsIdentifier(const String& name)
	{
		if (name.empty() || !(std::isalpha(static_cast<u8>(name[0])) || name[0] == '_'))
			return false;
		for (char c : name)
			if (!(std::isalnum(static_cast<u8>(c)) || c == '_'))
				return false;
		return true;
	}

	// --- Attributes (as in script.cpp's #!property reading) ---

	Value AttrFind(Value map, const char* key)
	{
		if (!IS_MAP(map))
			return UNDEFINED_VAL;
		ObjMap* m = AS_MAP(map);
		for (uint32_t i = 0; i < m->capacity; i++)
		{
			const MapEntry& e = m->entries[i];
			if (!IS_UNDEFINED(e.key) && IS_STRING(e.key) && strcmp(AS_CSTRING(e.key), key) == 0)
				return e.value;
		}
		return UNDEFINED_VAL;
	}

	Value AttrValue(Value group, const char* key)
	{
		Value list = AttrFind(group, key);
		if (!IS_LIST(list) || AS_LIST(list)->elements.count == 0)
			return UNDEFINED_VAL;
		return AS_LIST(list)->elements.data[0];
	}

	// A method's rpc attributes: #!rpc(...) is a group named rpc; a bare #!rpc is the key "rpc"
	// in the unnamed group (then every setting is its default: an empty map stands for it).
	Value RpcGroup(Value methodAttrs)
	{
		const Value group = AttrFind(methodAttrs, "rpc");
		if (IS_MAP(group))
			return group;
		if (!IS_MAP(methodAttrs))
			return UNDEFINED_VAL;
		ObjMap* m = AS_MAP(methodAttrs);
		for (uint32_t i = 0; i < m->capacity; i++)
		{
			const MapEntry& e = m->entries[i];
			if (IS_NULL(e.key) && !IS_UNDEFINED(AttrFind(e.value, "rpc")))
				return e.value; // has no mode, reliability... keys: the defaults
		}
		return UNDEFINED_VAL;
	}

	GameObjectRpcDecl ParseDecl(const String& signature, Value group)
	{
		GameObjectRpcDecl decl;
		decl.signature = signature;
		const Value mode = AttrValue(group, "mode");
		if (IS_STRING(mode) && strcmp(AS_CSTRING(mode), "any") == 0)
			decl.mode = GameObjectRpcDecl::Mode::ANY;
		const Value reliability = AttrValue(group, "reliability");
		if (IS_STRING(reliability))
		{
			if (strcmp(AS_CSTRING(reliability), "unreliable") == 0)
				decl.delivery = GameObjectRpcDecl::Delivery::UNRELIABLE;
			else if (strcmp(AS_CSTRING(reliability), "reliable_unordered") == 0)
				decl.delivery = GameObjectRpcDecl::Delivery::RELIABLE_UNORDERED;
		}
		const Value callLocal = AttrValue(group, "callLocal");
		decl.callLocal = IS_BOOL(callLocal) && AS_BOOL(callLocal);
		const Value replay = AttrValue(group, "replay");
		decl.replay = IS_BOOL(replay) && AS_BOOL(replay);
		const Value channel = AttrValue(group, "channel");
		if (IS_NUM(channel))
			decl.channel = static_cast<u8>(std::clamp(AS_NUM(channel), 0.0, 5.0));
		return decl;
	}

	Value MethodAttributes(ObjClass* classObj)
	{
		if (classObj == nullptr || !IS_INSTANCE(classObj->attributes))
			return UNDEFINED_VAL;
		return AS_INSTANCE(classObj->attributes)->fields[1];
	}

	// A static method's #!rpc: `static start(level)` is keyed "static start(_)".
	bool FindStaticDecl(ObjClass* classObj, const String& signature, GameObjectRpcDecl& out)
	{
		const String key = "static " + signature;
		const Value group = RpcGroup(AttrFind(MethodAttributes(classObj), key.c_str()));
		if (!IS_MAP(group))
			return false;
		out = ParseDecl(signature, group);
		return true;
	}

	Value FindClass(WrenVM* vm, const String& name)
	{
		ObjMap* modules = vm->modules;
		for (uint32_t i = 0; i < modules->capacity; i++)
		{
			const MapEntry& e = modules->entries[i];
			if (IS_UNDEFINED(e.key) || !IS_OBJ(e.value) || AS_OBJ(e.value)->type != OBJ_MODULE)
				continue;
			ObjModule* module = (ObjModule*)AS_OBJ(e.value);
			const int symbol = wrenSymbolTableFind(&module->variableNames, name.c_str(), name.size());
			if (symbol >= 0 && IS_CLASS(module->variables.data[symbol]))
				return module->variables.data[symbol];
		}
		return NULL_VAL;
	}

	// --- Values ---

	// The GameObjectBase behind a script GameObject (its first field), or null.
	GameObjectBase* BaseOf(Value v)
	{
		if (!IS_INSTANCE(v))
			return nullptr;
		ObjInstance* instance = AS_INSTANCE(v);
		ObjClass* c = instance->obj.classObj;
		while (c != nullptr && NameOf(c) != "GameObject")
			c = c->superclass;
		if (c == nullptr || c->numFields < 1 || !IS_FOREIGN(instance->fields[0]))
			return nullptr;
		ObjForeign* f = AS_FOREIGN(instance->fields[0]);
		if (NameOf(f->obj.classObj) != "GameObjectBase")
			return nullptr;
		return static_cast<GameObjectBase*>(reinterpret_cast<ScriptObj*>(f->data)->Ptr());
	}

	bool ToNet(Value v, NetValue& out, String& error, int depth)
	{
		if (depth > NetCodec::MaxDepth)
		{
			error = "the arguments nest too deep";
			return false;
		}
		out = NetValue{};
		if (IS_NULL(v))
			return true;
		if (IS_BOOL(v))
		{
			out = NetValue::Bool(AS_BOOL(v));
			return true;
		}
		if (IS_NUM(v))
		{
			out = NetValue::Number(AS_NUM(v));
			return true;
		}
		if (IS_STRING(v))
		{
			out = NetValue::Text(String(AS_STRING(v)->value, AS_STRING(v)->length));
			return true;
		}
		if (IS_LIST(v))
		{
			out.type = NetValue::Type::List;
			ObjList* list = AS_LIST(v);
			out.items.resize(list->elements.count);
			for (int i = 0; i < list->elements.count; ++i)
				if (!ToNet(list->elements.data[i], out.items[i], error, depth + 1))
					return false;
			return true;
		}
		if (IS_MAP(v))
		{
			out.type = NetValue::Type::Map;
			ObjMap* map = AS_MAP(v);
			for (uint32_t i = 0; i < map->capacity; ++i)
			{
				const MapEntry& e = map->entries[i];
				if (IS_UNDEFINED(e.key))
					continue;
				out.items.emplace_back();
				if (!ToNet(e.key, out.items.back(), error, depth + 1))
					return false;
				out.items.emplace_back();
				if (!ToNet(e.value, out.items.back(), error, depth + 1))
					return false;
			}
			return true;
		}
		if (IS_FOREIGN(v))
		{
			ObjForeign* f = AS_FOREIGN(v);
			const String name = NameOf(f->obj.classObj);
			void* p = reinterpret_cast<ScriptObj*>(f->data)->Ptr();
			if (name == "Vec2") { out.type = NetValue::Type::Vec2; std::memcpy(out.v, p, 8); return true; }
			if (name == "Vec3") { out.type = NetValue::Type::Vec3; std::memcpy(out.v, p, 12); return true; }
			if (name == "Vec4") { out.type = NetValue::Type::Vec4; std::memcpy(out.v, p, 16); return true; }
			if (name == "Quat") { out.type = NetValue::Type::Quat; std::memcpy(out.v, p, 16); return true; }
			error = "a " + name + " can't be sent";
			return false;
		}
		if (GameObjectBase* obj = BaseOf(v))
		{
			if (obj->GetNetId() == 0)
			{
				error = "\"" + obj->GetName() + "\" has no network id (objects made during play need one: Network.reserveId on the host)";
				return false;
			}
			out = NetValue::Object(obj->GetNetId());
			return true;
		}
		if (IS_INSTANCE(v))
			error = "a " + NameOf(AS_INSTANCE(v)->obj.classObj) + " can't be sent (only null, bools, numbers, strings, lists, maps, vectors, quaternions and GameObjects)";
		else
			error = "that kind of value can't be sent";
		return false;
	}

	// Writes a value into a slot. Lists and maps put their items together in two scratch
	// slots per level, from scratch upwards.
	void FromNet(WrenVM* vm, const NetValue& v, int slot, int scratch, int depth)
	{
		const int a = scratch + 2 * depth, b = a + 1;
		switch (v.type)
		{
		case NetValue::Type::Null: wrenSetSlotNull(vm, slot); break;
		case NetValue::Type::Bool: wrenSetSlotBool(vm, slot, v.boolean); break;
		case NetValue::Type::Number: wrenSetSlotDouble(vm, slot, v.number); break;
		case NetValue::Type::String: wrenSetSlotBytes(vm, slot, v.text.data(), v.text.size()); break;
		case NetValue::Type::List:
			wrenSetSlotNewList(vm, slot);
			for (const auto& item : v.items)
			{
				FromNet(vm, item, a, scratch, depth + 1);
				wrenInsertInList(vm, slot, -1, a);
			}
			break;
		case NetValue::Type::Map:
			wrenSetSlotNewMap(vm, slot);
			for (size_t i = 0; i + 1 < v.items.size(); i += 2)
			{
				FromNet(vm, v.items[i], a, scratch, depth + 1);
				const Value key = vm->apiStack[a];
				if (!(IS_NUM(key) || IS_STRING(key) || IS_BOOL(key) || IS_NULL(key)))
					continue; // Wren maps only take value-type keys
				FromNet(vm, v.items[i + 1], b, scratch, depth + 1);
				wrenSetMapValue(vm, slot, a, b);
			}
			break;
		case NetValue::Type::Vec2: ScriptArg<Vec2>::Set(vm, slot, Vec2(v.v[0], v.v[1])); break;
		case NetValue::Type::Vec3: ScriptArg<Vec3>::Set(vm, slot, Vec3(v.v[0], v.v[1], v.v[2])); break;
		case NetValue::Type::Vec4: ScriptArg<Vec4>::Set(vm, slot, Vec4(v.v[0], v.v[1], v.v[2], v.v[3])); break;
		case NetValue::Type::Quat: ScriptArg<Quat>::Set(vm, slot, Quat(v.v[0], v.v[1], v.v[2], v.v[3])); break;
		case NetValue::Type::Object:
		{
			GameObjectBase* obj = s_objectsHere ? Scene::GetCurrent().FindByNetId(v.object) : nullptr;
			if (obj == nullptr)
			{
				wrenSetSlotNull(vm, slot); // gone here, or not made yet
				break;
			}
			obj->Bind(); // into slot 0
			vm->apiStack[slot] = vm->apiStack[0];
			break;
		}
		}
	}

	bool EncodeArgs(Value argsValue, List<u8>& out, String& error)
	{
		ObjList* list = AS_LIST(argsValue);
		List<NetValue> values(list->elements.count);
		for (int i = 0; i < list->elements.count; ++i)
			if (!ToNet(list->elements.data[i], values[i], error, 1))
				return false;
		if (!NetCodec::WriteValues(out, values))
		{
			error = "too many arguments, or a string or list too long";
			return false;
		}
		return true;
	}

	void PutStr8(List<u8>& out, const String& s)
	{
		out.push_back(static_cast<u8>(s.size()));
		out.insert(out.end(), s.begin(), s.end());
	}

	bool GetStr8(const u8* data, u32 size, u32& pos, String& out)
	{
		if (pos >= size || data[pos] > size - pos - 1)
			return false;
		const u8 n = data[pos++];
		out.assign(reinterpret_cast<const char*>(data + pos), n);
		pos += n;
		return true;
	}

	// Runs target.name(args...) as an RPC from sender, through Rpc.invoke_. target goes in slot 1.
	void Invoke(WrenVM* vm, const String& name, const List<NetValue>& args, NetPeer sender, const std::function<void()>& setTarget)
	{
		if (!EnsureHandles(vm) || ScriptDebug::IsPaused())
			return;
		const int scratch = 5;
		wrenEnsureSlots(vm, scratch + 2 * (NetCodec::MaxDepth + 3));
		setTarget();
		wrenSetSlotString(vm, 2, name.c_str());
		wrenSetSlotNewList(vm, 3);
		for (const auto& arg : args)
		{
			FromNet(vm, arg, 4, scratch, 0);
			wrenInsertInList(vm, 3, -1, 4);
		}
		wrenSetSlotDouble(vm, 4, sender);
		wrenSetSlotHandle(vm, 0, s_rpcClass);
		ScriptDebug::Call(vm, s_invokeMethod, true);
	}

	bool HandleRpc(NetPeer sender, u8 kind, const u8* data, u32 size, bool run)
	{
		WrenVM* vm = Script::GetVM();
		if (vm == nullptr)
			return false;
		u32 pos = 0;
		if (kind == Network::RPC_OBJECT_KIND)
		{
			if (size < 8)
				return false;
			u16 hash, index;
			u32 netId;
			std::memcpy(&hash, data, 2);
			std::memcpy(&netId, data + 2, 4);
			std::memcpy(&index, data + 6, 2);
			pos = 8;
			Scene& scene = Scene::GetCurrent();
			if (hash != scene.GetNetHash())
			{
				Network::NoteRejected(sender, "for object " + std::to_string(netId) + " in another scene");
				return false;
			}
			GameObjectBase* obj = scene.FindByNetId(netId);
			if (obj == nullptr)
			{
				Network::NoteRejected(sender, "for object " + std::to_string(netId) + ", which isn't here");
				return false;
			}
			const auto& rpcs = GameObject::GetClassMetaData(obj->GetClassName()).rpcs;
			if (index >= rpcs.size())
			{
				Network::NoteRejected(sender, "with no method " + std::to_string(index) + " on " + obj->GetClassName());
				return false;
			}
			const GameObjectRpcDecl& decl = rpcs[index];
			if (decl.mode == GameObjectRpcDecl::Mode::AUTHORITY && obj->GetAuthority() != sender)
			{
				Network::NoteRejected(sender, obj->GetClassName() + "." + decl.signature + ": only its authority (peer " + std::to_string(obj->GetAuthority()) + ") may call it");
				return false;
			}
			List<NetValue> args;
			if (!NetCodec::ReadValues(data, size, pos, args))
			{
				Network::NoteRejected(sender, obj->GetClassName() + "." + decl.signature + ": broken arguments");
				return false;
			}
			if (run)
				Invoke(vm, decl.signature.substr(0, decl.signature.find('(')), args, sender, [vm, obj]()
				{
					obj->Bind();
					vm->apiStack[1] = vm->apiStack[0];
				});
			return true;
		}
		if (kind == Network::RPC_STATIC_KIND)
		{
			String className, signature;
			u16 hash;
			if (!GetStr8(data, size, pos, className) || !GetStr8(data, size, pos, signature) || size - pos < 2)
				return false;
			std::memcpy(&hash, data + pos, 2);
			pos += 2;
			const Value classValue = FindClass(vm, className);
			GameObjectRpcDecl decl;
			if (!IS_CLASS(classValue) || !FindStaticDecl(AS_CLASS(classValue), signature, decl))
			{
				Network::NoteRejected(sender, className + "." + signature + " isn't an #!rpc method here");
				return false;
			}
			if (decl.mode == GameObjectRpcDecl::Mode::AUTHORITY && sender != HOST_PEER)
			{
				Network::NoteRejected(sender, className + "." + signature + ": only the host may call it");
				return false;
			}
			List<NetValue> args;
			if (!NetCodec::ReadValues(data, size, pos, args))
			{
				Network::NoteRejected(sender, className + "." + signature + ": broken arguments");
				return false;
			}
			if (run)
			{
				s_objectsHere = hash == Scene::GetCurrent().GetNetHash();
				Invoke(vm, signature.substr(0, signature.find('(')), args, sender, [vm, classValue]() { vm->apiStack[1] = classValue; });
				s_objectsHere = true;
			}
			return true;
		}
		return false;
	}

	void DispatchEvent(const SessionEvent& e)
	{
		WrenVM* vm = Script::GetVM();
		if (vm == nullptr || !EnsureHandles(vm) || ScriptDebug::IsPaused())
			return;
		wrenEnsureSlots(vm, 4);
		wrenSetSlotHandle(vm, 0, s_networkClass);
		wrenSetSlotDouble(vm, 1, static_cast<double>(e.type));
		wrenSetSlotDouble(vm, 2, e.peer);
		wrenSetSlotString(vm, 3, e.reason.c_str());
		ScriptDebug::Call(vm, s_dispatchMethod, true);
	}

	// What rpc() does with a decl: sends it when online and returns whether to run it here.
	NetPeer SendOrRunLocally(const GameObjectRpcDecl& decl, NetPeer target, u8 kind, const List<u8>& payload)
	{
		const NetPeer local = Network::GetLocalPeer();
		if (Network::IsActive() && target != local)
			Network::SendRpc(target, kind, decl.channel, static_cast<u8>(decl.delivery), payload);
		const bool here = target == local || (decl.callLocal && target == NO_PEER);
		return here ? local : NO_PEER;
	}
}

void NetworkScript::ReadRpcDecls(WrenVM* vm, sObjClass* classObj, List<GameObjectRpcDecl>& out)
{
	if (classObj == nullptr)
		return;
	ReadRpcDecls(vm, classObj->superclass, out);
	const Value methods = MethodAttributes(classObj);
	if (IS_MAP(methods))
	{
		ObjMap* m = AS_MAP(methods);
		for (uint32_t i = 0; i < m->capacity; i++)
		{
			const MapEntry& e = m->entries[i];
			if (IS_UNDEFINED(e.key) || !IS_STRING(e.key))
				continue;
			const String signature = AS_CSTRING(e.key);
			if (signature.rfind("static ", 0) == 0)
				continue; // static RPCs are found by name when called
			const Value group = RpcGroup(e.value);
			if (!IS_MAP(group))
				continue;
			GameObjectRpcDecl decl = ParseDecl(signature, group);
			auto it = std::find_if(out.begin(), out.end(), [&](const GameObjectRpcDecl& d) { return d.signature == signature; });
			if (it != out.end())
				*it = decl;
			else
				out.push_back(decl);
		}
	}
	std::sort(out.begin(), out.end(), [](const GameObjectRpcDecl& a, const GameObjectRpcDecl& b) { return a.signature < b.signature; });
}

void NetworkScript::GameObjectRpc(WrenVM* vm)
{
	GameObjectBase& base = ScriptArg<GameObjectBase&>::Get(vm, 0);
	if (wrenGetSlotType(vm, 2) != WREN_TYPE_NUM || wrenGetSlotType(vm, 3) != WREN_TYPE_STRING || wrenGetSlotType(vm, 4) != WREN_TYPE_LIST)
		return Abort(vm, "rpc(name, arguments) and rpcId(peer, name, arguments) take a method name and a list");
	const NetPeer target = static_cast<NetPeer>(wrenGetSlotDouble(vm, 2));
	const String name = wrenGetSlotString(vm, 3);
	const Value args = vm->apiStack[4];
	const String signature = Signature(name, AS_LIST(args)->elements.count);

	const auto& rpcs = GameObject::GetClassMetaData(base.GetClassName()).rpcs;
	auto it = std::find_if(rpcs.begin(), rpcs.end(), [&](const GameObjectRpcDecl& d) { return d.signature == signature; });
	if (!IsIdentifier(name) || it == rpcs.end())
		return Abort(vm, base.GetClassName() + "." + signature + " isn't marked #!rpc");
	const GameObjectRpcDecl& decl = *it;
	const NetPeer local = Network::GetLocalPeer();
	if (decl.mode == GameObjectRpcDecl::Mode::AUTHORITY && base.GetAuthority() != local)
	{
		GAUNTLET_LOGW("{}.{}: only its authority (peer {}) may call it, not peer {}", base.GetClassName(), signature, base.GetAuthority(), local);
		wrenSetSlotDouble(vm, 0, 0);
		return;
	}

	List<u8> payload;
	if (Network::IsActive() && target != local)
	{
		if (base.GetNetId() == 0)
			return Abort(vm, base.GetClassName() + "." + signature + ": \"" + base.GetName() + "\" has no network id (objects made during play need one: Network.reserveId on the host)");
		const u16 hash = Scene::GetCurrent().GetNetHash();
		const u32 netId = base.GetNetId();
		const u16 index = static_cast<u16>(it - rpcs.begin());
		payload.resize(8);
		std::memcpy(payload.data(), &hash, 2);
		std::memcpy(payload.data() + 2, &netId, 4);
		std::memcpy(payload.data() + 6, &index, 2);
		String error;
		if (!EncodeArgs(args, payload, error))
			return Abort(vm, base.GetClassName() + "." + signature + ": " + error);
	}
	if (decl.replay && target == NO_PEER && Network::IsServer())
		Network::KeepForReplay(Network::RPC_OBJECT_KIND, decl.channel, static_cast<u8>(decl.delivery), base.GetNetId(), payload);
	wrenSetSlotDouble(vm, 0, SendOrRunLocally(decl, target, Network::RPC_OBJECT_KIND, payload));
}

void NetworkScript::GameObjectNetId(WrenVM* vm)
{
	wrenSetSlotDouble(vm, 0, ScriptArg<GameObjectBase&>::Get(vm, 0).GetNetId());
}

void NetworkScript::GameObjectSetNetId(WrenVM* vm)
{
	GameObjectBase& base = ScriptArg<GameObjectBase&>::Get(vm, 0);
	const u32 id = static_cast<u32>(wrenGetSlotDouble(vm, 1));
	GameObjectBase* other = id != 0 ? Scene::GetCurrent().FindByNetId(id) : nullptr;
	if (other != nullptr && other != &base)
		GAUNTLET_LOGW("Network id {} was \"{}\"'s; now \"{}\"'s", id, other->GetName(), base.GetName());
	base.SetNetId(id);
}

void NetworkScript::GameObjectAuthority(WrenVM* vm)
{
	wrenSetSlotDouble(vm, 0, ScriptArg<GameObjectBase&>::Get(vm, 0).GetAuthority());
}

void NetworkScript::GameObjectSetAuthority(WrenVM* vm)
{
	ScriptArg<GameObjectBase&>::Get(vm, 0).SetAuthority(static_cast<u32>(wrenGetSlotDouble(vm, 1)));
}

void NetworkScript::GameObjectIsAuthority(WrenVM* vm)
{
	wrenSetSlotBool(vm, 0, ScriptArg<GameObjectBase&>::Get(vm, 0).GetAuthority() == Network::GetLocalPeer());
}

void NetworkScript::GameObjectSyncTransform(WrenVM* vm)
{
	wrenSetSlotBool(vm, 0, ScriptArg<GameObjectBase&>::Get(vm, 0).GetSyncTransform());
}

void NetworkScript::GameObjectSetSyncTransform(WrenVM* vm)
{
	ScriptArg<GameObjectBase&>::Get(vm, 0).SetSyncTransform(wrenGetSlotBool(vm, 1));
}

void NetworkScript::BindApi()
{
	static bool s_installed = false;
	if (!s_installed)
	{
		s_installed = true;
		Script::AddVmShutdownHook([](WrenVM* vm) { if (s_handlesVm == vm) ReleaseHandles(vm); });
		Network::SetRpcHandler(HandleRpc);
		Network::SetEventHandler(DispatchEvent);
	}

	Script::BeginModule("network");
	{
		Script::BeginClass("Network");
		{
			Script::BindCFunction(true, "host_(_)", [](WrenVM* vm) { wrenSetSlotBool(vm, 0, Network::Host(static_cast<u16>(wrenGetSlotDouble(vm, 1)))); });
			Script::BindCFunction(true, "join(_)", [](WrenVM* vm) { wrenSetSlotBool(vm, 0, Network::Join(wrenGetSlotString(vm, 1))); });
			Script::BindCFunction(true, "leave()", [](WrenVM* vm) { Network::Leave(); });
			Script::BindCFunction(true, "isActive", [](WrenVM* vm) { wrenSetSlotBool(vm, 0, Network::IsActive()); });
			Script::BindCFunction(true, "isServer", [](WrenVM* vm) { wrenSetSlotBool(vm, 0, Network::IsServer()); });
			Script::BindCFunction(true, "isJoining", [](WrenVM* vm) { wrenSetSlotBool(vm, 0, Network::IsJoining()); });
			Script::BindCFunction(true, "localPeer", [](WrenVM* vm) { wrenSetSlotDouble(vm, 0, Network::GetLocalPeer()); });
			Script::BindCFunction(true, "peers", [](WrenVM* vm)
			{
				const List<NetPeer> peers = Network::GetPeers();
				wrenEnsureSlots(vm, 2);
				wrenSetSlotNewList(vm, 0);
				for (NetPeer p : peers)
				{
					wrenSetSlotDouble(vm, 1, p);
					wrenInsertInList(vm, 0, -1, 1);
				}
			});
			Script::BindCFunction(true, "ping(_)", [](WrenVM* vm) { wrenSetSlotDouble(vm, 0, Network::GetPing(static_cast<NetPeer>(wrenGetSlotDouble(vm, 1)))); });
			Script::BindCFunction(true, "address(_)", [](WrenVM* vm) { wrenSetSlotString(vm, 0, Network::GetAddress(static_cast<NetPeer>(wrenGetSlotDouble(vm, 1))).c_str()); });
			Script::BindCFunction(true, "lastError", [](WrenVM* vm) { wrenSetSlotString(vm, 0, Network::GetLastError().c_str()); });
			Script::BindCFunction(true, "transports", [](WrenVM* vm)
			{
				wrenEnsureSlots(vm, 2);
				wrenSetSlotNewList(vm, 0);
				for (const String& name : Network::GetTransports())
				{
					wrenSetSlotString(vm, 1, name.c_str());
					wrenInsertInList(vm, 0, -1, 1);
				}
			});
			Script::BindCFunction(true, "transport", [](WrenVM* vm) { wrenSetSlotString(vm, 0, Network::GetTransport().c_str()); });
			Script::BindCFunction(true, "transport=(_)", [](WrenVM* vm) { Network::SetTransport(wrenGetSlotString(vm, 1)); });
			Script::BindCFunction(true, "advertise(_)", [](WrenVM* vm) { Network::SetAdvertDetail(wrenGetSlotString(vm, 1)); });
			Script::BindCFunction(true, "searching", [](WrenVM* vm) { wrenSetSlotBool(vm, 0, Network::IsSearching()); });
			Script::BindCFunction(true, "searching=(_)", [](WrenVM* vm)
			{
				if (wrenGetSlotBool(vm, 1))
					Network::StartSearch();
				else
					Network::StopSearch();
			});
			Script::BindCFunction(true, "games_", [](WrenVM* vm)
			{
				// [[address, name, players, maxPlayers, version, detail], ...]: network.wren makes maps.
				const List<FoundGame> games = Network::GetFoundGames();
				wrenEnsureSlots(vm, 3);
				wrenSetSlotNewList(vm, 0);
				for (const FoundGame& g : games)
				{
					wrenSetSlotNewList(vm, 1);
					auto add = [vm](auto set) { set(); wrenInsertInList(vm, 1, -1, 2); };
					add([&] { wrenSetSlotString(vm, 2, g.address.c_str()); });
					add([&] { wrenSetSlotString(vm, 2, g.advert.name.c_str()); });
					add([&] { wrenSetSlotDouble(vm, 2, g.advert.players); });
					add([&] { wrenSetSlotDouble(vm, 2, g.advert.maxPlayers); });
					add([&] { wrenSetSlotString(vm, 2, g.advert.version.c_str()); });
					add([&] { wrenSetSlotString(vm, 2, g.advert.detail.c_str()); });
					wrenInsertInList(vm, 0, -1, 1);
				}
			});
			Script::BindCFunction(true, "find(_)", [](WrenVM* vm)
			{
				GameObjectBase* obj = Scene::GetCurrent().FindByNetId(static_cast<u32>(wrenGetSlotDouble(vm, 1)));
				if (obj == nullptr)
					wrenSetSlotNull(vm, 0);
				else
					obj->Bind(); // into slot 0
			});
			Script::BindCFunction(true, "replay(_)", [](WrenVM* vm) { Network::Replay(static_cast<NetPeer>(wrenGetSlotDouble(vm, 1))); });
			Script::BindCFunction(true, "forget(_)", [](WrenVM* vm) { Network::Forget(static_cast<u32>(wrenGetSlotDouble(vm, 1))); });
			Script::BindCFunction(true, "reserveId()", [](WrenVM* vm) { wrenSetSlotDouble(vm, 0, Network::ReserveId()); });
			Script::BindCFunction(true, "overlay", [](WrenVM* vm) { wrenSetSlotBool(vm, 0, Network::IsOverlayVisible()); });
			Script::BindCFunction(true, "overlay=(_)", [](WrenVM* vm) { Network::SetOverlayVisible(wrenGetSlotBool(vm, 1)); });
			Script::BindCFunction(true, "simulate(_,_,_)", [](WrenVM* vm)
			{
				Network::SetSimulation(static_cast<f32>(wrenGetSlotDouble(vm, 1)), static_cast<f32>(wrenGetSlotDouble(vm, 2)), static_cast<f32>(wrenGetSlotDouble(vm, 3)));
			});
			Script::BindCFunction(true, "rpc_(_,_,_,_)", [](WrenVM* vm)
			{
				// rpc_(target, class, name, arguments)
				if (wrenGetSlotType(vm, 1) != WREN_TYPE_NUM || !IS_CLASS(vm->apiStack[2]) || wrenGetSlotType(vm, 3) != WREN_TYPE_STRING || wrenGetSlotType(vm, 4) != WREN_TYPE_LIST)
					return Abort(vm, "Network.rpc(class, name, arguments) and rpcId(peer, class, name, arguments) take a class, a method name and a list");
				const NetPeer target = static_cast<NetPeer>(wrenGetSlotDouble(vm, 1));
				ObjClass* classObj = AS_CLASS(vm->apiStack[2]);
				const String className = NameOf(classObj);
				const String name = wrenGetSlotString(vm, 3);
				const Value args = vm->apiStack[4];
				const String signature = Signature(name, AS_LIST(args)->elements.count);
				GameObjectRpcDecl decl;
				if (!IsIdentifier(name) || !FindStaticDecl(classObj, signature, decl))
					return Abort(vm, className + ".static " + signature + " isn't marked #!rpc");
				const NetPeer local = Network::GetLocalPeer();
				if (decl.mode == GameObjectRpcDecl::Mode::AUTHORITY && local != HOST_PEER)
				{
					GAUNTLET_LOGW("{}.{}: only the host may call it", className, signature);
					wrenSetSlotDouble(vm, 0, 0);
					return;
				}
				List<u8> payload;
				if (Network::IsActive() && target != local)
				{
					if (className.size() > 255 || signature.size() > 255)
						return Abort(vm, "the class or method name is too long");
					PutStr8(payload, className);
					PutStr8(payload, signature);
					const u16 hash = Scene::GetCurrent().GetNetHash();
					payload.push_back(static_cast<u8>(hash & 0xff));
					payload.push_back(static_cast<u8>(hash >> 8));
					String error;
					if (!EncodeArgs(args, payload, error))
						return Abort(vm, className + "." + signature + ": " + error);
				}
				if (decl.replay && target == NO_PEER && Network::IsServer())
					Network::KeepForReplay(Network::RPC_STATIC_KIND, decl.channel, static_cast<u8>(decl.delivery), 0, payload);
				wrenSetSlotDouble(vm, 0, SendOrRunLocally(decl, target, Network::RPC_STATIC_KIND, payload));
			});
		}
		Script::EndClass();
	}
	Script::EndModule();
}
