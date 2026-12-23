#pragma once

#include "gauntlet/framework/gameobject.hpp"

struct WrenVM;
struct sObjClass;

// The scripts' side of networking (see modules/network.hpp and MULTIPLAYER_PLAN.md): #!rpc
// attributes, RPC arguments to and from Wren values, running RPCs that arrive, the `network`
// module's Network class, and the GameObject methods netId, authority, syncTransform and rpc.
class NetworkScript
{
public:
	// The class's #!rpc methods (and its superclasses'), sorted by signature.
	static void ReadRpcDecls(WrenVM* vm, sObjClass* classObj, List<GameObjectRpcDecl>& out);

	// Binds the `network` module and installs the handlers in Network. With the other bindings.
	static void BindApi();

	// GameObjectBase foreign methods (framework module).
	static void GameObjectRpc(WrenVM* vm);        // rpc_(obj, target, name, args)
	static void GameObjectNetId(WrenVM* vm);
	static void GameObjectSetNetId(WrenVM* vm);
	static void GameObjectAuthority(WrenVM* vm);
	static void GameObjectSetAuthority(WrenVM* vm);
	static void GameObjectIsAuthority(WrenVM* vm);
	static void GameObjectSyncTransform(WrenVM* vm);
	static void GameObjectSetSyncTransform(WrenVM* vm);
};
