#pragma once

#include "gauntlet/engine/containers/list.hpp"
#include "gauntlet/engine/containers/string.hpp"

// Values a game needs but that must not be in its repository: online service credentials (an EOS
// client id and secret), and the key its packs are encrypted with.
//
// A project declares the names of the secrets its game needs in the "Secrets" project setting
// (names only, separated by ';'). Their values are never in the project:
//   1. environment variables, GAUNTLET_SECRET_<NAME> (upper case, other characters as '_'), for
//      build servers (CI secrets);
//   2. the per-user store, outside the project: %APPDATA%/Gauntlet Editor/secrets/<Project Id>.json
//      (Linux: ~/.local/share/Gauntlet Editor/secrets/, readable by the user only). On Windows the
//      contents are encrypted with the user's account (DPAPI), so a copied file is useless elsewhere.
// The project's "Project Id" setting (made the first time a secret is set) names the store file.
//
// Packaging puts the declared secrets in the encrypted pack, as a hidden entry no script or file
// read can open. A packaged game reads them only from there.
//
// Secrets::Get is C++ only. It isn't bound to Wren, so scripts and mods can't read secrets.
class Secrets
{
public:
	// The pack encryption key's name: built in, never declared, never shipped as a secret (it's
	// in the player's key slot).
	static constexpr const char* PACK_KEY = "Pack.Key";

	// The project whose store is used. Reads its "Project Id" from the .project file.
	static void SetProject(const String& projectFile);
	static const String& GetProjectId();
	// Sets the Project Id this session uses (the editor, after writing a new one to the project).
	static void SetProjectId(const String& id);

	// A secret's value: in a packaged game from its pack; otherwise from the environment, then the
	// per-user store. False if it has none.
	static bool Get(const String& name, String& value);

	// Where a secret's value comes from: "environment", "this user", "package", or "" for none.
	static String Source(const String& name);

	// The names in a "Secrets" setting value ("EOS.ClientId; EOS.ClientSecret").
	static List<String> ParseNames(const String& setting);
	// The environment variable for a secret: GAUNTLET_SECRET_EOS_CLIENTID.
	static String EnvironmentName(const String& name);
	// The per-user store file for the current project ("" without a Project Id).
	static String StorePath();

	// Editor: writes and removes values in the per-user store.
	static bool Set(const String& name, const String& value);
	static bool Remove(const String& name);

	// A packaged game: the secrets from its pack (JSON object of name -> value), set at start.
	static void SetShipped(const String& json);
	static bool HasShipped();
	// For the packager: the shipped secrets as JSON.
	static String ToJson(const List<std::pair<String, String>>& values);

	// Forgets the cached store (the self-test, after pointing at another project id).
	static void Reload();
};
