#include "Editor/Command.hpp"

#include "Engine/Containers/List.hpp"

using namespace Engine;

static List<ICommand*> g_commands;
static std::size_t g_current = 0;

ICommand& CommandHistory::Add(ICommand* pCmd)
{
	if (CanRedo())
	{
		for (std::size_t i = g_current; i < g_commands.Count(); i++)
			delete g_commands[i];

		g_commands.Remove(g_current, g_commands.Count() - g_current);
	}

	g_commands.Add(pCmd);
	g_current++;

	return *pCmd;
}

bool CommandHistory::CanRedo()
{
	return g_current < g_commands.Count();
}

bool CommandHistory::CanUndo()
{
	return g_current > 0;
}

void CommandHistory::Redo()
{
	if (!CanRedo()) return;

	auto pCmd = g_commands[g_current];
	pCmd->Do();
	g_current++;
}

void CommandHistory::Undo()
{
	if (!CanUndo()) return;

	auto pCmd = g_commands[g_current - 1];
	pCmd->Undo();
	g_current--;
}