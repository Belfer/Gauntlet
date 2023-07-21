#include "Editor/Widgets.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>

//using namespace Engine;

static inline float saturate(float f) { return (f < 0.0f) ? 0.0f : (f > 1.0f) ? 1.0f : f; }
static inline uint32_t f32_to_uint8(float val) { return (uint32_t)(saturate(val) * 255.0f + 0.5f); }

static uint32_t EncodeColor(ImVec4 color)
{
	ImU32 out;
	out = (f32_to_uint8(color.x)) << 24;
	out |= (f32_to_uint8(color.y)) << 16;
	out |= (f32_to_uint8(color.z)) << 8;
	out |= (f32_to_uint8(color.w)) << 0;
	return out;
}

static ImVec4 DecodeColor(uint32_t color)
{
	float s = 1.0f / 255.0f;
	return ImVec4(
		((color >> 24) & 0xFF) * s,
		((color >> 16) & 0xFF) * s,
		((color >> 8) & 0xFF) * s,
		((color >> 0) & 0xFF) * s);
}

namespace Editor
{
	namespace Widget
	{
		bool Edit(const char* label, bool& val)
		{
			bool edited = ImGui::Checkbox(label, &val);
			return edited;
		}

		bool Edit(const char* label, int& val)
		{
			bool edited = ImGui::DragInt(label, &val);
			return edited;
			return false;
		}

		bool Edit(const char* label, unsigned& val)
		{
			ImVec4 vec = DecodeColor(val);
			bool edited = ImGui::ColorEdit4(label, &vec.x);
			val = EncodeColor(vec);
			return edited;
		}

		bool Edit(const char* label, float& val)
		{
			bool edited = ImGui::DragFloat(label, &val, 0.01f);
			return edited;
		}

		bool Edit(const char* label, double& val)
		{
			float flt = (float)val;
			bool edited = ImGui::DragFloat(label, &flt, 0.01f);
			val = flt;
			return edited;
		}

		struct InputTextCallback_UserData
		{
			std::string* Str;
			ImGuiInputTextCallback  ChainCallback;
			void* ChainCallbackUserData;
		};

		bool Edit(const char* label, std::string& val)
		{
			ImGui::PushItemWidth(0);
			bool changed = ImGui::InputText(label, &val);
			ImGui::PopItemWidth();
			return changed;
		}
	}
}