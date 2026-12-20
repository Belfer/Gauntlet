#pragma once

// The Game panel: the running game, drawn at the panel's size. The game's screen size, mouse
// position and input follow the panel; input only reaches the game while the panel is focused.
class GameView
{
public:
	static void Shutdown();

	// Draws the panel. playing/paused come from the play bar.
	static void Present(bool& show, bool playing, bool paused);

	// Maximized: the game fills the whole window and the editor is hidden (F11 toggles).
	static void PresentMaximized(bool playing, bool paused);
	static bool IsMaximized();
	static void SetMaximized(bool maximized);

	// Play started: show and focus the panel so input goes to the game straight away.
	static void OnPlay();
	// Play stopped: the game's input and screen size go back to the window.
	static void OnStop();
};
