#pragma once

// Wren syntax for the script editor (ImGuiColorTextEdit), from the Kaleido studio. Keywords,
// declarations, the core library and the engine script API are coloured; `//` and nested `/* */`
// comments, strings with `\` escapes and `%(...)` interpolation, and fields (`_x`, `__x`).

#include <TextEditor.h>
#include <languages/TextEditorC.h>

struct WrenLanguage
{
	static TextEditor::Iterator GetIdentifier(TextEditor::Iterator start, TextEditor::Iterator end)
	{
		if (start < end && (*start == '_' || TextEditor::CodePoint::isXidStart(*start)))
		{
			start++;
			while (start < end && (*start == '_' || TextEditor::CodePoint::isXidContinue(*start)))
				start++;
		}
		return start;
	}

	static const TextEditor::Language* Get()
	{
		static bool initialized = false;
		static TextEditor::Language language;
		if (!initialized)
		{
			language.name = "Wren";
			language.singleLineComment = "//";
			language.commentStart = "/*";
			language.commentEnd = "*/";
			language.nestedComments = true;
			language.hasDoubleQuotedStrings = true;
			language.otherStringStart = "\"\"\"";
			language.otherStringEnd = "\"\"\"";
			language.stringEscape = '\\';

			static const char* const keywords[] = {
				"as", "break", "continue", "else", "false", "for", "if", "in", "is", "null", "return",
				"super", "this", "true", "while", "Fn", "Fiber"
			};
			static const char* const declarations[] = {
				"var", "class", "construct", "static", "foreign", "import"
			};
			static const char* const identifiers[] = {
				// Core
				"Bool", "Class", "List", "Map", "MapEntry", "Null", "Num", "Object", "Range", "Sequence",
				"String", "System", "Random", "Meta",
				// Gauntlet
				"Time", "Log", "Data", "Input", "Key", "MouseButton", "Screen", "Math", "Vec2", "Vec3", "Vec4",
				"Quat", "Mat4", "Color", "Physics", "CollisionFlags", "Audio", "Graphics", "UI", "Particles",
				"Entity", "Scene", "GameObject", "Transform", "MeshFilter", "MeshRenderer", "Animator",
				"Camera", "Light", "LightSource", "Collider", "Rigidbody", "CharacterController", "Attributes",
				"AudioSource", "AudioListener", "Spline", "Game"
			};
			for (auto& k : keywords) language.keywords.insert(k);
			for (auto& d : declarations) language.declarations.insert(d);
			for (auto& i : identifiers) language.identifiers.insert(i);

			language.isPunctuation = TextEditorC::isPunctuation;
			language.getIdentifier = GetIdentifier;
			language.getNumber = TextEditorC::getNumber;
			initialized = true;
		}
		return &language;
	}
};
