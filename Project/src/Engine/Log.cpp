#include "Engine/Log.hpp"

namespace Gaun
{
	void Log::PrintImpl(const std::string& message)
	{
		fmt::print(message);
	}
}