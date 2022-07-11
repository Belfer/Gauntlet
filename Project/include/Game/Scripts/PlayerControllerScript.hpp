#pragma once

#include "Framework/Script.hpp"
#include "Core/Math.hpp"

class PlayerControllerScript final : public Metro::Script
{
public:
	void Start() override;
	void Update(Metro::f32 dt) override;

	bool HasKey() { return m_HasKey; }
	bool HasTreasure() { return m_HasTreasure; }
	void AddScore(Metro::f32 score) { m_Score += score; }

private:
	void OnCollision(Metro::GameObject other);

	Metro::f32 m_MoveSpeed = 10.f;
	bool m_HasKey = false;
	bool m_HasTreasure = false;
	Metro::f32 m_Score = 0.f;
};