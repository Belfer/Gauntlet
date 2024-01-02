#include "Engine/Data.hpp"

#include "Engine/Log.hpp"
#include "Engine/Math.hpp"
#include "Engine/File.hpp"
#include "Engine/Containers/HashMap.serial.hpp"

#include <cereal/cereal.hpp>
#include <cereal/archives/json.hpp>

#include <fstream>

//#define RESET_SAVES

void Data::Initialize()
{
	Load(DataTarget::SYSTEM);
	Load(DataTarget::GAME);
	Load(DataTarget::EDITOR);
	Load(DataTarget::PLAYER);
	Load(DataTarget::DEBUG);
}

void Data::Shutdown()
{
	Save(DataTarget::SYSTEM);
	Save(DataTarget::GAME);
	Save(DataTarget::EDITOR);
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

const String& Data::GetFilepath(DataTarget target)
{
	static const String no_path = "";
	static const String system_path = "[settings]/system.json";
	static const String game_path = "[settings]/game.json";
	static const String editor_path = "[settings]/editor.json";
	static const String player_path = "[save]/player.json";
	static const String debug_path = "[save]/debug.json";
	
	switch (target)
	{
	case DataTarget::SYSTEM:
		return system_path;
	case DataTarget::GAME:
		return game_path;
	case DataTarget::EDITOR:
		return editor_path;

	case DataTarget::PLAYER:
		return player_path;
	case DataTarget::DEBUG:
		return debug_path;

	case DataTarget::NONE:
	default: return no_path;
	}
}