#pragma once

#include "imgui.h"
#include "Framework/Entity.h"
#include <glm/glm.hpp>

namespace Editor
{
	class Spline;
	class Transform;

	class SplineHandle
	{
	public:
		SplineHandle();
		~SplineHandle();

		//Render
		bool DrawGizmo(int curID, const glm::vec3& point, const glm::mat4& view, const glm::mat4& projection);

		inline void SetCurrentEntity(Entity entity) { m_currentEntity = entity; }

		//Selection / Manipulation
		bool IsClicked(ImGuiMouseButton mouseID);
		bool IsHoldingDown(int pointID, ImGuiMouseButton mouseID);
		bool IsDoubleClicked(ImGuiMouseButton mouseID);
		void ManipulateSpline(Spline& splineComp, const glm::mat4& view, const glm::mat4& projection, Transform& transComp);

		//Render Configure Setup
		void SetRect(float x, float y, float width, float height);
		inline void SetDrawList(ImDrawList* drawlist) { m_drawList = drawlist; }

		//World to Screen Untility
		glm::vec4 TransformPoint(const glm::vec4& point, const glm::mat4& matrix);
		glm::vec2 WorldToScreen(const glm::vec3& worldPos, const glm::mat4& matV, const glm::mat4& matP);

		//Screen to World
		glm::vec3 ScreenToWorld(const glm::vec2& pos, const glm::mat4& view, const glm::mat4& projection, float depth);
		glm::vec3 ScreenWorldRay(const glm::vec2& pos, const glm::mat4& view, const glm::mat4& projection);

		//Distances to point or line functions
		glm::vec2 GetMouseDeltaFromPoint(glm::vec2 point);
		float SDFLine(glm::vec2 a, glm::vec2 b, glm::vec2 p);

	private:
		//Point Drawing
		ImDrawList* m_drawList;

		//Point Selection
		int m_selectedID;

		//Rect Data
		float m_winPosX;
		float m_winPosY;
		float m_winWidth;
		float m_winHeight;

		//MouseData
		glm::vec2 m_mousePos;

		Entity m_currentEntity;
	};
}