#pragma once

// GauntletEditor <project> --asset-selftest: checks the resource system against the open project
// in a scratch folder ([assets]/.asset-selftest, removed afterwards): ids, headers, the registry
// (moves, duplicates, files found by their path), references by id and by old path, missing assets,
// and deferred unloading. Logs each check; false if any failed.
bool RunAssetSelfTest();
