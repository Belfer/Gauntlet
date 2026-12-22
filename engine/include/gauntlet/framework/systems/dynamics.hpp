#pragma once

#include <gauntlet/engine/core/ecs.hpp>
#include <gauntlet/engine/modules/physics.hpp>

class Dynamics : public System
{
public:
	// Brings the physics world up to date with every collider, body and character in the scene
	// without simulating: the editor does this while not playing, and before saving a scene.
	static void SyncWithScene();

private:
	void Initialize() override;
	void Shutdown() override;

	void Update() override;
	void Render() override;
};