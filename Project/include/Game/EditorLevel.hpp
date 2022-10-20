#pragma once

#include "Engine/Level.hpp"

using namespace Gaun;

class EditorLevel final : public Level
{
public:

private:
	void Start() override;
	void Clean() override;
	void Update(f32 dt) override;
	void Render() override;
};