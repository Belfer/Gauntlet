#pragma once

// Registers the framework's resource types with the resource cache, and every other kind of asset
// file (scenes, .gameobject, scripts, audio, model and image sources) with the asset registry.
// Call before AssetRegistry::Initialize().
void RegisterResourceTypes();
