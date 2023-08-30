#include "Engine/Data.hpp"
#include "Engine/Log.hpp"
#include "Engine/Math.hpp"
#include "Engine/File.hpp"
#include <cereal/cereal.hpp>
#include <cereal/archives/json.hpp>
#include <cereal/types/vector.hpp>
#include <cereal/types/unordered_map.hpp>
#include <fstream>

#define RESET_SAVES

using namespace Engine;

void Data::Initialize()
{
	Load(DataTarget::GAME);
	Load(DataTarget::SYSTEM);
	Load(DataTarget::PLAYER);
	Load(DataTarget::DEBUG);
}

void Data::Shutdown()
{
	Save(DataTarget::GAME);
	Save(DataTarget::SYSTEM);
	Save(DataTarget::PLAYER);
	Save(DataTarget::DEBUG);
}

void Data::Save(DataTarget target)
{
	auto filepath = File::GetPath(GetFilepath(target));
	std::ofstream ofs(filepath);
	if (!ofs.is_open())
		return;

	cereal::JSONOutputArchive archive(ofs);
	archive(GetDatabase(target));
}

void Data::Load(DataTarget target)
{
#ifdef RESET_SAVES
	Data::Save(target);
#endif

	auto filepath = File::GetPath(GetFilepath(target));
	std::ifstream ifs(filepath);
	if (!ifs.is_open())
		return;

	cereal::JSONInputArchive archive(ifs);
	archive(GetDatabase(target));
}

const std::string& Data::GetFilepath(DataTarget target)
{
	static const std::string no_path = "";
	static const std::string system_path = "[settings]/system.json";
	static const std::string debug_path = "[save]/debug.json";
	static const std::string game_path = "[settings]/game.json";
	static const std::string player_path = "[save]/player.json";
	
	switch (target)
	{
	case DataTarget::SYSTEM:
		return system_path;
	case DataTarget::DEBUG:
		return debug_path;
	case DataTarget::GAME:
		return game_path;
	case DataTarget::PLAYER:
		return player_path;

	case DataTarget::NONE:
	default: return no_path;
	}
}