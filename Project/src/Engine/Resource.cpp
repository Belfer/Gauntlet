#include "Engine/Resource.hpp"

using namespace Engine;

static ResourceLoadingStatus status;

void ResourceManager::Load()
{
}

void ResourceManager::AsyncLoad()
{
}

bool ResourceManager::IsLoadComplete()
{
	return false;
}

ResourceLoadingStatus ResourceManager::GetLoadingStatus()
{
	ResourceLoadingStatus status;
	return status;
}