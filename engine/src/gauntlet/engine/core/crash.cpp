#include "gauntlet/engine/core/log.hpp"

// Crash reports: on an uncaught exception, abort, invalid CRT parameter or access violation,
// writes the reason and the call stack (with function names, files and lines when the PDB is
// next to the executable) to the log file, then lets the process die as it would have.

#include <csignal>
#include <cstdlib>
#include <exception>
#include <fmt/format.h>

#if defined(GAUNTLET_PLATFORM_PC)
#include <windows.h>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")
#undef CreateDirectory

static bool s_reported = false;

static String StackTrace(CONTEXT* context)
{
	HANDLE process = GetCurrentProcess();
	SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
	SymInitialize(process, nullptr, TRUE);

	void* frames[64];
	USHORT count = 0;
	if (context)
	{
		// Walk from the faulting instruction, not from inside this handler.
		STACKFRAME64 frame{};
		frame.AddrPC.Offset = context->Rip;
		frame.AddrFrame.Offset = context->Rbp;
		frame.AddrStack.Offset = context->Rsp;
		frame.AddrPC.Mode = frame.AddrFrame.Mode = frame.AddrStack.Mode = AddrModeFlat;
		CONTEXT copy = *context;
		while (count < 64 && StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, GetCurrentThread(), &frame, &copy,
			nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr) && frame.AddrPC.Offset)
			frames[count++] = (void*)frame.AddrPC.Offset;
	}
	else
	{
		count = CaptureStackBackTrace(2, 64, frames, nullptr);
	}

	String out;
	char buffer[sizeof(SYMBOL_INFO) + 256];
	SYMBOL_INFO* symbol = (SYMBOL_INFO*)buffer;
	for (USHORT i = 0; i < count; i++)
	{
		const DWORD64 address = (DWORD64)frames[i];
		memset(buffer, 0, sizeof(buffer));
		symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
		symbol->MaxNameLen = 255;

		char module[MAX_PATH] = "?";
		HMODULE handle = nullptr;
		if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)address, &handle))
		{
			GetModuleFileNameA(handle, module, MAX_PATH);
			const char* slash = strrchr(module, '\\');
			if (slash) memmove(module, slash + 1, strlen(slash));
		}

		DWORD64 displacement = 0;
		String line = fmt::format("  {:2} {}!", i, module);
		if (SymFromAddr(process, address, &displacement, symbol))
			line += symbol->Name;
		else
			line += fmt::format("0x{:x}", address);

		IMAGEHLP_LINE64 source{};
		source.SizeOfStruct = sizeof(source);
		DWORD lineDisplacement = 0;
		if (SymGetLineFromAddr64(process, address, &lineDisplacement, &source))
			line += fmt::format("  {}:{}", source.FileName, source.LineNumber);
		out += line + "\n";
	}
	SymCleanup(process);
	return out;
}

static void Report(const String& reason, CONTEXT* context)
{
	if (s_reported)
		return;
	s_reported = true;
	Log::Print(LogLevel::LOG_ERROR, "CRASH: " + reason + "\n" + StackTrace(context));
	Log::Flush();
}

static LONG WINAPI OnUnhandledException(EXCEPTION_POINTERS* info)
{
	const DWORD code = info->ExceptionRecord->ExceptionCode;
	String reason = fmt::format("exception 0x{:08x}", code);
	if (code == 0xE06D7363)
		reason = "uncaught C++ exception";
	else if (code == EXCEPTION_ACCESS_VIOLATION && info->ExceptionRecord->NumberParameters >= 2)
		reason = fmt::format("access violation {} 0x{:x}",
			info->ExceptionRecord->ExceptionInformation[0] ? "writing" : "reading",
			info->ExceptionRecord->ExceptionInformation[1]);
	Report(reason, info->ContextRecord);
	return EXCEPTION_CONTINUE_SEARCH;
}

static void OnTerminate()
{
	String reason = "std::terminate (uncaught C++ exception)";
	if (auto e = std::current_exception())
	{
		try { std::rethrow_exception(e); }
		catch (const std::exception& ex) { reason = String("uncaught exception: ") + ex.what(); }
		catch (...) { reason = "uncaught exception of an unknown type"; }
	}
	Report(reason, nullptr);
	std::abort();
}

static void OnAbort(int)
{
	Report("abort()", nullptr);
}

static void OnInvalidParameter(const wchar_t*, const wchar_t*, const wchar_t*, unsigned int, uintptr_t)
{
	Report("invalid parameter passed to a C runtime function", nullptr);
	std::abort();
}

void Log::InstallCrashHandler()
{
	SetUnhandledExceptionFilter(OnUnhandledException);
	std::set_terminate(OnTerminate);
	std::signal(SIGABRT, OnAbort);
	_set_invalid_parameter_handler(OnInvalidParameter);
	_set_abort_behavior(0, _WRITE_ABORT_MSG); // no message box: the log has the details
}

#else

void Log::InstallCrashHandler()
{
}

#endif
