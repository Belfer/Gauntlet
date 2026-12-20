#pragma once

// Types: a debug view of what the engine has registered. The script classes that extend each
// native base (GameObject, RenderPipeline), with the properties GameObject classes declare,
// and the component classes scripts can use.
class GameObjectView
{
public:
	static void Present(bool& show);
};
