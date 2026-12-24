#include "engine/platform/CrashHandler.h"
#include "engine/platform/Log.h"
#include <atomic>
#include <csignal>
#include <cstdlib>
#include <exception>
#include <string>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")

static wchar_t dumpPath[MAX_PATH];
static bool wantBox = false;
static std::atomic<bool> reporting = false;
static void (*lastWork)() = nullptr;

void beforeDying(void (*work)()) { lastWork = work; }

static const DWORD CPP_EXCEPTION = 0xE06D7363, HEAP_CORRUPTION = 0xC0000374;

// Moi lời nhắn trong std::exception vừa bị ném mà không ai bắt. Trình biên dịch để lại danh sách
// kiểu của nó, trong đó có std::exception thì đọc được.
static std::string thrownMessage(const EXCEPTION_RECORD &record) {
  if (record.NumberParameters < 4 || !record.ExceptionInformation[1] || !record.ExceptionInformation[2])
    return "";
  const auto base = static_cast<uintptr_t>(record.ExceptionInformation[3]);
  const auto *info = reinterpret_cast<const int *>(record.ExceptionInformation[2]);
  const auto *types = reinterpret_cast<const int *>(base + info[3]);
  for (int i = 0; i < types[0]; i++) {
    const auto *type = reinterpret_cast<const int *>(base + types[1 + i]);
    const char *name = reinterpret_cast<const char *>(base + type[1]) + 2 * sizeof(void *);
    if (std::string(name) == ".?AVexception@std@@")
      return reinterpret_cast<const std::exception *>(record.ExceptionInformation[1] + type[2])->what();
  }
  return "";
}

static std::string reasonOf(const EXCEPTION_RECORD &record) {
  char text[128];
  switch (record.ExceptionCode) {
  case EXCEPTION_ACCESS_VIOLATION:
    std::snprintf(text, sizeof(text), "%s vùng nhớ không được phép, địa chỉ 0x%llx",
                  record.ExceptionInformation[0] == 1 ? "ghi vào" : "đọc",
                  static_cast<unsigned long long>(record.ExceptionInformation[1]));
    return text;
  case EXCEPTION_STACK_OVERFLOW: return "tràn ngăn xếp, thường do hàm tự gọi mình mãi";
  case EXCEPTION_INT_DIVIDE_BY_ZERO: return "chia số nguyên cho 0";
  case EXCEPTION_ILLEGAL_INSTRUCTION: return "lệnh máy không hợp lệ";
  case CPP_EXCEPTION: return "lỗi được ném ra mà không ai bắt: " + thrownMessage(record);
  case HEAP_CORRUPTION: return "bộ nhớ bị ghi đè lung tung hoặc bị xóa hai lần. Chỗ gây lỗi thường nằm trước đó";
  case STATUS_FATAL_APP_EXIT: return "chương trình tự dừng (abort)";
  default:
    std::snprintf(text, sizeof(text), "mã 0x%08lx", record.ExceptionCode);
    return text;
  }
}

static void loadNames() {
  static const bool once = [] {
    SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
    return SymInitialize(GetCurrentProcess(), nullptr, TRUE) != FALSE;
  }();
  (void)once;
}

// tên hàm và dòng code tại một địa chỉ. ours: có nằm trong mã nguồn đọc được không
static std::string nameAt(DWORD64 address, bool &ours) {
  const HANDLE process = GetCurrentProcess();
  alignas(SYMBOL_INFO) char buffer[sizeof(SYMBOL_INFO) + 512] = {};
  auto *symbol = reinterpret_cast<SYMBOL_INFO *>(buffer);
  symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
  symbol->MaxNameLen = 511;
  std::string text = SymFromAddr(process, address, nullptr, symbol) ? symbol->Name : "?";
  IMAGEHLP_LINE64 place{};
  place.SizeOfStruct = sizeof(place);
  DWORD offset = 0;
  ours = SymGetLineFromAddr64(process, address, &offset, &place) != FALSE;
  if (ours) {
    const std::string file = place.FileName;
    text += "  " + file.substr(file.find_last_of("/\\") + 1) + ":" + std::to_string(place.LineNumber);
    // mã của chính trình biên dịch và thư viện chuẩn thì không giúp ích gì
    ours = file.find("\\vctools\\") == std::string::npos && file.find("\\VC\\") == std::string::npos &&
           file.find("Windows Kits") == std::string::npos;
  }
  return text;
}

static void logStack(const CONTEXT &start) {
  const HANDLE process = GetCurrentProcess();
  loadNames();
  CONTEXT context = start;
  STACKFRAME64 frame{};
  frame.AddrPC.Offset = context.Rip;
  frame.AddrFrame.Offset = context.Rbp;
  frame.AddrStack.Offset = context.Rsp;
  frame.AddrPC.Mode = frame.AddrFrame.Mode = frame.AddrStack.Mode = AddrModeFlat;
  for (int depth = 0; depth < 40; depth++) {
    if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, GetCurrentThread(), &frame, &context, nullptr,
                     SymFunctionTableAccess64, SymGetModuleBase64, nullptr) ||
        frame.AddrPC.Offset == 0)
      break;
    // địa chỉ trả về nằm ngay sau lời gọi, lùi một byte mới đúng dòng đã gọi
    const DWORD64 address = frame.AddrPC.Offset - (depth > 0 ? 1 : 0);
    bool ours;
    const std::string line = "   " + std::to_string(depth) + ". " + nameAt(address, ours);
    Log::error(line);
  }
}

// Lúc bắt được lỗi thì các hàm bên trong đã thoát hết, nên phải ghi lại ngay lúc nó được ném
struct Thrown {
  void *addresses[32];
  USHORT count = 0;
};
static thread_local Thrown lastThrown;

static LONG WINAPI report(EXCEPTION_POINTERS *pointers);

static LONG CALLBACK noteThrow(EXCEPTION_POINTERS *pointers) {
  if (pointers->ExceptionRecord->ExceptionCode == HEAP_CORRUPTION)
    report(pointers); // Windows tắt chương trình luôn, không hỏi tới bộ lọc bên dưới
  // throw; để ném tiếp lỗi cũ thì không có kiểu đi kèm, giữ nguyên chỗ ném ban đầu
  if (pointers->ExceptionRecord->ExceptionCode == CPP_EXCEPTION &&
      pointers->ExceptionRecord->ExceptionInformation[2])
    lastThrown.count = CaptureStackBackTrace(0, 32, lastThrown.addresses, nullptr);
  return EXCEPTION_CONTINUE_SEARCH;
}

std::string describeLastThrow() {
  loadNames();
  std::string text;
  int lines = 0;
  bool passedThrow = false;
  for (USHORT i = 0; i < lastThrown.count && lines < 6; i++) {
    bool ours;
    const std::string name = nameAt(reinterpret_cast<DWORD64>(lastThrown.addresses[i]) - 1, ours);
    if (!passedThrow) { // mấy hàm đầu là của Windows, dùng để ném lỗi
      passedThrow = name.find("CxxThrowException") != std::string::npos;
      continue;
    }
    if (!ours)
      continue;
    text += (lines++ ? "\n" : "") + name;
  }
  return text;
}

static LONG WINAPI report(EXCEPTION_POINTERS *pointers) {
  if (reporting.exchange(true)) {
    Sleep(10000); // luồng khác đang ghi rồi, nó sẽ kết thúc cả chương trình
    return EXCEPTION_EXECUTE_HANDLER;
  }
  // ghi file sap.dmp trước, vì mấy việc sau còn xin thêm bộ nhớ mà bộ nhớ có thể đang hỏng
  const HANDLE file = CreateFileW(dumpPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
  if (file != INVALID_HANDLE_VALUE) {
    MINIDUMP_EXCEPTION_INFORMATION info{GetCurrentThreadId(), pointers, FALSE};
    MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, MiniDumpNormal, &info,
                      nullptr, nullptr);
    CloseHandle(file);
  }
  std::string reason = reasonOf(*pointers->ExceptionRecord);
  // ném lỗi ra khỏi một luồng phụ thì C++ gọi abort, nhưng lỗi vẫn còn hỏi lại được
  if (pointers->ExceptionRecord->ExceptionCode == static_cast<DWORD>(STATUS_FATAL_APP_EXIT))
    if (const std::exception_ptr thrown = std::current_exception())
      try {
        std::rethrow_exception(thrown);
      } catch (const std::exception &error) {
        reason = std::string("lỗi được ném ra mà không ai bắt: ") + error.what();
      } catch (...) {
      }
  if (lastWork)
    lastWork();
  Log::error("GAME SẬP: " + reason);
  logStack(*pointers->ContextRecord);

  if (wantBox) {
    const std::string text = "Game bị sập: " + reason + "\n\nChi tiết nằm trong file:\n";
    wchar_t wide[1024] = {};
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, wide, 1023);
    const std::wstring all = wide + Log::getFile().wstring();
    MessageBoxW(nullptr, all.c_str(), L"EngineGame3D", MB_OK | MB_ICONERROR | MB_TASKMODAL);
  }
  TerminateProcess(GetCurrentProcess(), 3);
  return EXCEPTION_EXECUTE_HANDLER;
}

// std::terminate, abort và hàm ảo rỗng đều đổ về đây
static void onAbort(int) {
  EXCEPTION_RECORD record{};
  record.ExceptionCode = static_cast<DWORD>(STATUS_FATAL_APP_EXIT);
  CONTEXT context;
  RtlCaptureContext(&context);
  EXCEPTION_POINTERS pointers{&record, &context};
  report(&pointers);
}

void installCrashHandler(const std::filesystem::path &folder, bool showBox) {
  wantBox = showBox;
  wcsncpy_s(dumpPath, (folder / "sap.dmp").c_str(), _TRUNCATE);
  ULONG spare = 64 * 1024; // chừa chỗ để còn chạy được khi tràn ngăn xếp
  SetThreadStackGuarantee(&spare);
  SetUnhandledExceptionFilter(report);
  AddVectoredExceptionHandler(0, noteThrow);
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
  std::signal(SIGABRT, onAbort);
  // gọi sai một hàm của thư viện C thì mặc định chương trình biến mất không một lời
  _set_invalid_parameter_handler([](const wchar_t *, const wchar_t *, const wchar_t *, unsigned, uintptr_t) { std::abort(); });
}
