#include "engine/editor/LogWindow.h"
#include "engine/data/Data.h"
#include "engine/editor/ToolWindow.h"
#include "engine/platform/Log.h"
#include "engine/platform/Profiler.h"
#include "third_party/imgui/imgui_internal.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <intrin.h>
#include <dxgi1_4.h>
#include <psapi.h>
#include <shellapi.h>
#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "shell32.lib")

// Các phần việc gom thành sáu nhóm để tô màu. Màu theo nhóm chứ không theo thứ tự to nhỏ, nên phần
// nào chậm lên thì nhìn màu là nhận ra. Bộ màu đã kiểm cho người mù màu, xem trên nền của cửa sổ này.
struct Group {
  const char *name;
  ImU32 color;
  std::vector<const char *> parts;
};

static const std::vector<Group> &groups() {
  static const std::vector<Group> all = {
      {"code của game", IM_COL32(0x33, 0x8c, 0xed, 255), {"game"}},
      {"vẽ bằng CPU", IM_COL32(0xe7, 0x66, 0x24, 255), {"đặt vật", "bóng nắng", "trời che khuất", "bề mặt", "đèn", "sáng hắt", "tô màu", "kính, hạt, nét", "sương, luồng sáng", "dò tia", "chữ và ảnh"}},
      {"gửi cảnh cho card", IM_COL32(0x00, 0xa8, 0x88, 255), {"gửi cảnh cho card"}},
      {"chờ card dò tia", IM_COL32(0xd2, 0x8e, 0x05, 255), {"chờ card dò tia"}},
      {"cửa sổ công cụ", IM_COL32(0xe2, 0x4d, 0x8b, 255), {"cửa sổ biên tập", "cửa sổ Log"}},
      {"đưa ra màn hình", IM_COL32(0x0a, 0xac, 0x23, 255), {"đưa ra màn hình"}},
  };
  return all;
}

// -1 là đoạn do game tự đo, vốn đã nằm trong "code của game" nên không cộng thêm
static int groupOf(const std::string &part) {
  for (size_t i = 0; i < groups().size(); i++)
    for (const char *name : groups()[i].parts)
      if (part == name)
        return static_cast<int>(i);
  return -1;
}

static const ImU32 INK = IM_COL32(230, 234, 240, 255), SOFT_INK = IM_COL32(156, 164, 176, 255);
static const ImU32 GRID = IM_COL32(58, 66, 80, 255), GOOD = IM_COL32(0x53, 0xc5, 0x56, 255);
static const ImU32 WARNING = IM_COL32(0xfb, 0xb3, 0x15, 255), CRITICAL = IM_COL32(255, 120, 110, 255);
static const float GOAL = 1000 / 60.0f; // một khung hình được phép tốn chừng này để đủ 60 hình/giây

struct LogWindow::Impl {
  Engine &engine;
  GameHold &hold;
  ToolWindow frame;
  bool laidOut = false;

  // ---- khung hình
  bool frozen = false; // dừng biểu đồ lại để xem kỹ, game vẫn chạy
  std::deque<Profiler::Frame> kept;
  std::ofstream record; // đang ghi ra file CSV
  size_t recordParts = 0;
  int recorded = 0;

  // ---- máy
  std::string processor, card;
  int cores = 0;
  double memoryTotal = 0;
  ComPtr<IDXGIAdapter3> adapter;
  ULONGLONG lastBusy = 0, lastClock = 0;
  double machineTime = -10;
  float processorUse = 0, memoryUse = 0, cardMemory = 0, cardBudget = 0;

  // ---- nhật ký
  std::vector<Log::Entry> log;
  uint64_t logVersion = ~0ull;
  bool showInfo = true, showWarn = true, showFail = true;
  std::string logFilter;

  Impl(Engine &engine, GameHold &hold, const std::wstring &title)
    : engine(engine), hold(hold), frame(L"Log - " + title, "log", VK_F3, 0.68f, 0.85f) {
  }

  void findMachine();
  void measureMachine();
  void chooseLayout(ImGuiID space);
  void drawToolbar();
  void drawFrames();
  void drawTimeline(const std::deque<Profiler::Frame> &frames);
  void drawParts();
  void drawStats();
  void drawTuning();
  void drawMachine();
  void drawLog();
  void writeRecord();
};

LogWindow::LogWindow(Engine &engine, GameHold &hold, const std::wstring &title)
  : impl(std::make_unique<Impl>(engine, hold, title)) {
  impl->findMachine();
}

LogWindow::~LogWindow() = default;

bool LogWindow::isOpen() const { return impl->frame.isOpen(); }

void LogWindow::poll() { impl->frame.poll(); }

// ---------------------------- máy ----------------------------

void LogWindow::Impl::findMachine() {
  int words[4];
  char name[49] = {};
  for (int i = 0; i < 3; i++) {
    __cpuid(words, 0x80000002 + i);
    memcpy(name + i * 16, words, 16);
  }
  processor = name;
  while (!processor.empty() && processor.back() == ' ')
    processor.pop_back();
  cores = static_cast<int>(GetActiveProcessorCount(ALL_PROCESSOR_GROUPS));
  MEMORYSTATUSEX memory{sizeof(memory)};
  if (GlobalMemoryStatusEx(&memory))
    memoryTotal = memory.ullTotalPhys / 1073741824.0;

  ComPtr<IDXGIFactory1> factory;
  if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))))
    return;
  // card nhiều bộ nhớ riêng nhất, cũng là card mà bộ dò tia chọn
  SIZE_T most = 0;
  ComPtr<IDXGIAdapter1> each;
  for (UINT i = 0; factory->EnumAdapters1(i, each.ReleaseAndGetAddressOf()) == S_OK; i++) {
    DXGI_ADAPTER_DESC1 desc{};
    each->GetDesc1(&desc);
    if ((desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) || desc.DedicatedVideoMemory < most)
      continue;
    most = desc.DedicatedVideoMemory;
    char text[256] = {};
    WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, text, sizeof(text) - 1, nullptr, nullptr);
    card = text;
    each.As(&adapter);
  }
}

// hỏi Windows mỗi nửa giây một lần là đủ
void LogWindow::Impl::measureMachine() {
  if (ImGui::GetTime() - machineTime < 0.5)
    return;
  machineTime = ImGui::GetTime();
  FILETIME created, ended, kernel, user;
  if (GetProcessTimes(GetCurrentProcess(), &created, &ended, &kernel, &user)) {
    const auto number = [](const FILETIME &t) { return static_cast<ULONGLONG>(t.dwHighDateTime) << 32 | t.dwLowDateTime; };
    const ULONGLONG busy = number(kernel) + number(user), now = GetTickCount64() * 10000;
    if (lastClock > 0 && now > lastClock)
      processorUse = 100.0f * (busy - lastBusy) / (now - lastClock) / (std::max)(1, cores);
    lastBusy = busy;
    lastClock = now;
  }
  PROCESS_MEMORY_COUNTERS memory{};
  if (GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory)))
    memoryUse = memory.WorkingSetSize / 1048576.0f;
  DXGI_QUERY_VIDEO_MEMORY_INFO video{};
  if (adapter && SUCCEEDED(adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &video))) {
    cardMemory = video.CurrentUsage / 1048576.0f;
    cardBudget = video.Budget / 1048576.0f;
  }
}

// ---------------------------- khung ----------------------------

void LogWindow::Impl::chooseLayout(ImGuiID space) {
  laidOut = true;
  if (ImGui::DockBuilderGetNode(space) && ImGui::DockBuilderGetNode(space)->IsSplitNode())
    return; // đã có bố cục từ lần trước
  ImGui::DockBuilderRemoveNode(space);
  ImGui::DockBuilderAddNode(space, ImGuiDockNodeFlags_DockSpace);
  ImGui::DockBuilderSetNodeSize(space, ImGui::GetMainViewport()->WorkSize);
  ImGuiID left = space, right, low, rightLow, rightLowest;
  ImGui::DockBuilderSplitNode(left, ImGuiDir_Right, 0.38f, &right, &left);
  ImGui::DockBuilderSplitNode(left, ImGuiDir_Down, 0.44f, &low, &left);
  ImGui::DockBuilderSplitNode(right, ImGuiDir_Down, 0.55f, &rightLow, &right);
  ImGui::DockBuilderSplitNode(rightLow, ImGuiDir_Down, 0.5f, &rightLowest, &rightLow);
  ImGui::DockBuilderDockWindow("Khung hình", left);
  ImGui::DockBuilderDockWindow("Nhật ký###log", low);
  ImGui::DockBuilderDockWindow("Phần việc", right);
  ImGui::DockBuilderDockWindow("Của game", rightLow);
  ImGui::DockBuilderDockWindow("Chỉnh số", rightLow);
  ImGui::DockBuilderDockWindow("Cảnh và máy", rightLowest);
  ImGui::DockBuilderFinish(space);
}

void LogWindow::draw() {
  Impl &d = *impl;
  d.writeRecord(); // ghi cả khi cửa sổ đang thu nhỏ
  if (!d.frame.begin())
    return;
  d.measureMachine();
  d.drawToolbar();
  const ImGuiID space = ImGui::GetID("bố cục");
  if (!d.laidOut)
    d.chooseLayout(space);
  ImGui::DockSpaceOverViewport(space);
  d.drawFrames();
  d.drawParts();
  d.drawStats();
  d.drawTuning();
  d.drawMachine();
  d.drawLog();
  d.frame.end();
}

void LogWindow::Impl::drawToolbar() {
  if (!ImGui::BeginMainMenuBar())
    return;
  if (!hold.error.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(44, 122, 72, 255));
    if (ImGui::Button("Chạy tiếp")) {
      hold.error.clear();
      hold.held = false;
    }
    ImGui::PopStyleColor();
    ImGui::PushStyleColor(ImGuiCol_Text, CRITICAL);
    ImGui::TextUnformatted(("Game dừng vì lỗi: " + hold.error).c_str());
    ImGui::PopStyleColor();
    ImGui::EndMainMenuBar();
    return;
  }
  ImGui::Checkbox("khung va chạm", &engine.debug);
  ImGui::SetItemTooltip("vẽ khung va chạm của mọi vật lên game");
  if (!engine.debug)
    engine.render.setDebugLines({});
  if (!record.is_open()) {
    if (ImGui::Button("Ghi ra file")) {
      try {
        const auto path = savePath("toc-do.csv");
        record.open(path, std::ios::binary | std::ios::trunc);
        record << "\xEF\xBB\xBFkhung"; // ba byte đầu để Excel đọc đúng tiếng Việt
        record << ",cách khung trước (ms)";
        recordParts = Profiler::get().getEntries().size();
        for (const Profiler::Entry &entry : Profiler::get().getEntries())
          record << ",\"" << entry.name << "\"";
        record << "\n";
        recorded = 0;
      } catch (const std::exception &error) {
        Log::warn(std::string("Không ghi được file đo tốc độ: ") + error.what());
      }
    }
    ImGui::SetItemTooltip("ghi số đo từng khung hình ra file CSV, mở bằng Excel");
  } else if (ImGui::Button(("Thôi ghi (" + std::to_string(recorded) + " khung)###ghi").c_str())) {
    record.close();
    Log::info("Đã ghi " + std::to_string(recorded) + " khung hình vào toc-do.csv, bấm Mở thư mục để xem");
  }
  if (ImGui::Button("Mở thư mục"))
    try {
      ShellExecuteW(nullptr, L"open", savePath("").c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    } catch (const std::exception &) {
    }
  ImGui::SetItemTooltip("chỗ có log.txt, log lần chạy trước, file đo tốc độ và file ghi lúc sập");
  ImGui::TextDisabled(hold.held ? "game đang đứng" : engine.paused ? "game đang tạm dừng" : "game đang chạy");
  ImGui::EndMainMenuBar();
}

void LogWindow::Impl::writeRecord() {
  const auto &history = Profiler::get().getHistory();
  if (!record.is_open() || history.empty())
    return;
  const Profiler::Frame &last = history.back();
  record << ++recorded << ',' << last.interval;
  for (size_t i = 0; i < recordParts; i++) // mục nào xuất hiện sau khi bắt đầu ghi thì không có cột
    record << ',' << (i < last.parts.size() ? last.parts[i] : 0.0f);
  record << '\n';
}

// một con số to kèm nhãn nhỏ
static void tile(const char *label, const std::string &value, const std::string &note, ImU32 color = INK) {
  ImGui::BeginGroup();
  ImGui::PushStyleColor(ImGuiCol_Text, SOFT_INK);
  ImGui::TextUnformatted(label);
  ImGui::PopStyleColor();
  ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.7f);
  ImGui::PushStyleColor(ImGuiCol_Text, color);
  ImGui::TextUnformatted(value.c_str());
  ImGui::PopStyleColor();
  ImGui::PopFont();
  ImGui::PushStyleColor(ImGuiCol_Text, SOFT_INK);
  ImGui::TextUnformatted(note.c_str());
  ImGui::PopStyleColor();
  ImGui::EndGroup();
}

static std::string number(float value, int digits) {
  char text[32];
  snprintf(text, sizeof(text), "%.*f", digits, value);
  return text;
}

void LogWindow::Impl::drawFrames() {
  if (ImGui::Begin("Khung hình")) {
    const auto &live = Profiler::get().getHistory();
    if (!frozen)
      kept = live;
    // trung bình một giây gần nhất
    float sum = 0, slowest = 0;
    int count = 0;
    for (auto it = live.rbegin(); it != live.rend() && sum < 1000; ++it, count++)
      sum += it->interval;
    for (const Profiler::Frame &one : live)
      slowest = (std::max)(slowest, one.interval);
    const float fps = sum > 0 ? 1000 * count / sum : 0, low = Profiler::slowestPercent(live);
    const auto grade = [](float value) { return value >= 55 ? GOOD : value >= 30 ? WARNING : CRITICAL; };
    if (ImGui::BeginTable("số", 5, ImGuiTableFlags_SizingStretchSame)) {
      ImGui::TableNextColumn();
      tile("hình/giây", number(fps, 0), fps >= 55 ? "đủ mượt" : fps >= 30 ? "hơi chậm" : "chậm", grade(fps));
      ImGui::TableNextColumn();
      tile("mỗi khung", number(count ? sum / count : 0, 1) + " ms", "trung bình 1 giây");
      ImGui::TableNextColumn();
      tile("1% chậm nhất", number(low, 0), low < fps * 0.6f ? "hay giật" : "hình/giây, đều", grade(low));
      ImGui::SetItemTooltip("tốc độ của 1%% số khung chậm nhất trong 10 giây. Thấp hơn nhiều so với bình thường nghĩa là hay khựng.");
      ImGui::TableNextColumn();
      tile("khung chậm nhất", number(slowest, 0) + " ms", "trong 10 giây", slowest > 50 ? WARNING : INK);
      ImGui::TableNextColumn();
      const GpuTracer *tracer = engine.render.getLiveTracer();
      tile("card dò tia", tracer ? number(tracer->getMilliseconds(), 1) + " ms" : "tắt",
           tracer ? std::to_string(tracer->getSamples()) + " tia mỗi điểm" : "F6 để bật");
      ImGui::EndTable();
    }
    ImGui::Spacing();
    ImGui::Checkbox("dừng biểu đồ để xem kỹ", &frozen);
    ImGui::SameLine();
    ImGui::TextDisabled("rê chuột vào một cột để xem khung đó tốn vào đâu");
    drawTimeline(kept);
  }
  ImGui::End();
}

// Mỗi cột một khung hình, xếp chồng thời gian của từng nhóm việc. Đường sáng là khoảng cách thật
// giữa hai khung: cao hơn cột nhiều nghĩa là máy phải chờ chứ không phải tính nhiều.
void LogWindow::Impl::drawTimeline(const std::deque<Profiler::Frame> &frames) {
  const float em = ImGui::GetFontSize();
  const float legend = em * 2.9f;
  const ImVec2 room = ImGui::GetContentRegionAvail();
  const float height = (std::max)(em * 5, room.y - legend);
  const float axis = em * 2.6f;
  const ImVec2 corner = ImGui::GetCursorScreenPos() + ImVec2(axis, em * 0.5f);
  const ImVec2 size((std::max)(em * 5, room.x - axis - 4), height - em);
  ImDrawList *paint = ImGui::GetWindowDrawList();
  const float column = 4 * ImGui::GetStyle().FontScaleMain;
  const int shown = (std::min)(static_cast<int>(frames.size()), static_cast<int>(size.x / column));

  float top = 20;
  for (int i = 0; i < shown; i++)
    top = (std::max)(top, frames[frames.size() - shown + i].interval);
  top = top <= 20 ? 20.0f : top <= 40 ? 40.0f : top <= 100 ? 100.0f : std::ceil(top / 100) * 100;
  const auto yOf = [&](float ms) { return corner.y + size.y * (1 - (std::min)(ms, top) / top); };
  for (int i = 0; i <= 4; i++) {
    const float ms = top * i / 4, y = std::floor(yOf(ms)) + 0.5f;
    paint->AddLine({corner.x, y}, {corner.x + size.x, y}, GRID);
    const std::string text = number(ms, 0);
    paint->AddText({corner.x - ImGui::CalcTextSize(text.c_str()).x - em * 0.4f, y - em * 0.55f}, SOFT_INK, text.c_str());
  }

  const auto &entries = Profiler::get().getEntries();
  std::vector<int> which(entries.size());
  for (size_t i = 0; i < entries.size(); i++)
    which[i] = groupOf(entries[i].name);
  const auto totals = [&](const Profiler::Frame &one) {
    std::vector<float> sums(groups().size());
    for (size_t i = 0; i < one.parts.size(); i++)
      if (which[i] >= 0)
        sums[which[i]] += one.parts[i];
    return sums;
  };
  const float start = corner.x + size.x - shown * column; // khung mới nhất luôn ở mép phải
  std::vector<ImVec2> line;
  for (int i = 0; i < shown; i++) {
    const Profiler::Frame &one = frames[frames.size() - shown + i];
    const float x = start + i * column;
    float at = 0;
    const std::vector<float> sums = totals(one);
    for (size_t g = 0; g < sums.size(); g++) {
      if (sums[g] <= 0)
        continue;
      const float low = yOf(at), high = yOf(at + sums[g]);
      if (low - high > 1.5f) // chừa một điểm ảnh giữa hai màu
        paint->AddRectFilled({x, high + 1}, {x + column - 1, low}, groups()[g].color);
      else if (low > high)
        paint->AddRectFilled({x, high}, {x + column - 1, low}, groups()[g].color);
      at += sums[g];
    }
    line.push_back({x + column / 2, yOf(one.interval)});
  }
  if (line.size() > 1)
    paint->AddPolyline(line.data(), static_cast<int>(line.size()), IM_COL32(230, 234, 240, 190), 0, 1.5f);

  const float goalY = yOf(GOAL);
  for (int i = 0; i * 10 < size.x; i++) {
    const float x = corner.x + i * 10;
    paint->AddLine({x, goalY}, {(std::min)(x + 6, corner.x + size.x), goalY}, SOFT_INK, 1.5f);
  }

  ImGui::SetCursorScreenPos(corner);
  ImGui::InvisibleButton("biểu đồ", size);
  if (ImGui::IsItemHovered() && shown > 0) {
    const int i = static_cast<int>((ImGui::GetIO().MousePos.x - start) / column);
    if (i >= 0 && i < shown) {
      const Profiler::Frame &one = frames[frames.size() - shown + i];
      const float x = start + i * column + column / 2;
      paint->AddLine({x, corner.y}, {x, corner.y + size.y}, INK);
      ImGui::BeginTooltip();
      ImGui::Text("cách khung trước %.1f ms", one.interval);
      ImGui::Separator();
      const std::vector<float> sums = totals(one);
      float work = 0;
      for (size_t g = 0; g < sums.size(); g++) {
        work += sums[g];
        if (sums[g] < 0.005f)
          continue;
        const ImVec2 spot = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddRectFilled(spot + ImVec2(0, em * 0.25f), spot + ImVec2(em * 0.6f, em * 0.85f), groups()[g].color, 2);
        ImGui::Dummy({em * 0.6f, em});
        ImGui::SameLine();
        ImGui::Text("%s", groups()[g].name);
        ImGui::SameLine(em * 11);
        ImGui::Text("%.2f ms", sums[g]);
      }
      ImGui::Separator();
      ImGui::Text("làm việc %.1f ms, còn lại là chờ", work);
      ImGui::EndTooltip();
    }
  }

  // chú thích: màu nào là việc gì
  ImGui::SetCursorScreenPos({corner.x - axis, corner.y + size.y + em * 0.5f});
  const float right = ImGui::GetCursorScreenPos().x + room.x;
  enum class Mark { BOX, LINE, DASHES };
  bool first = true;
  const auto key = [&](const char *name, ImU32 color, Mark mark) {
    if (!first) {
      ImGui::SameLine(0, em);
      if (ImGui::GetCursorScreenPos().x + em * 1.1f + ImGui::CalcTextSize(name).x > right)
        ImGui::NewLine();
    }
    first = false;
    const ImVec2 spot = ImGui::GetCursorScreenPos();
    if (mark == Mark::BOX)
      paint->AddRectFilled(spot + ImVec2(0, em * 0.3f), spot + ImVec2(em * 0.6f, em * 0.9f), color, 2);
    else if (mark == Mark::LINE)
      paint->AddLine(spot + ImVec2(0, em * 0.6f), spot + ImVec2(em * 0.7f, em * 0.6f), color, 2);
    else
      for (const float x : {0.0f, 0.42f})
        paint->AddLine(spot + ImVec2(em * x, em * 0.6f), spot + ImVec2(em * (x + 0.28f), em * 0.6f), color, 2);
    ImGui::Dummy({em * 0.7f, em});
    ImGui::SameLine(0, em * 0.35f);
    ImGui::PushStyleColor(ImGuiCol_Text, SOFT_INK);
    ImGui::TextUnformatted(name);
    ImGui::PopStyleColor();
  };
  for (const Group &group : groups())
    key(group.name, group.color, Mark::BOX);
  key("cách khung trước", IM_COL32(230, 234, 240, 190), Mark::LINE);
  key("16,7 ms, mức của 60 hình/giây", SOFT_INK, Mark::DASHES);
}

void LogWindow::Impl::drawParts() {
  if (ImGui::Begin("Phần việc")) {
    ImGui::TextDisabled("mỗi khung hình tốn bao nhiêu ms, trung bình nửa giây");
    if (ImGui::BeginTable("phần", 4, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
      const float em = ImGui::GetFontSize();
      ImGui::TableSetupScrollFreeze(0, 1);
      ImGui::TableSetupColumn("việc", ImGuiTableColumnFlags_WidthFixed, em * 8.0f);
      ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch);
      ImGui::TableSetupColumn("ms", ImGuiTableColumnFlags_WidthFixed, em * 2.2f);
      ImGui::TableSetupColumn("nặng nhất", ImGuiTableColumnFlags_WidthFixed, em * 4.2f);
      ImGui::TableHeadersRow();
      float total = 0, longest = 1;
      for (const Profiler::Entry &entry : Profiler::get().getEntries())
        longest = (std::max)(longest, entry.shown);
      for (const Profiler::Entry &entry : Profiler::get().getEntries()) {
        if (entry.shown < 0.005f && entry.shownPeak < 0.005f)
          continue; // phần này đang không chạy
        const int group = groupOf(entry.name);
        const ImU32 color = group >= 0 ? groups()[group].color : IM_COL32(120, 128, 140, 255);
        if (group >= 0)
          total += entry.shown;
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        const ImVec2 spot = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddRectFilled(spot + ImVec2(0, em * 0.3f), spot + ImVec2(em * 0.6f, em * 0.9f), color, 2);
        ImGui::Dummy({em * 0.7f, em});
        ImGui::SameLine(0, em * 0.3f);
        ImGui::TextUnformatted(entry.name.c_str());
        if (group < 0)
          ImGui::SetItemTooltip("đoạn do game tự đo bằng ProfileScope, đã nằm trong \"game\"");
        ImGui::TableNextColumn();
        const ImVec2 bar = ImGui::GetCursorScreenPos();
        const float width = ImGui::GetContentRegionAvail().x * entry.shown / longest;
        if (width >= 1)
          ImGui::GetWindowDrawList()->AddRectFilled(bar + ImVec2(0, em * 0.35f), bar + ImVec2(width, em * 0.85f), color, 4,
                                                    ImDrawFlags_RoundCornersRight);
        ImGui::TableNextColumn();
        ImGui::Text("%.2f", entry.shown);
        ImGui::TableNextColumn();
        ImGui::TextDisabled("%.2f", entry.shownPeak);
      }
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::TextUnformatted("tất cả");
      ImGui::TableNextColumn();
      ImGui::TableNextColumn();
      ImGui::Text("%.2f", total);
      ImGui::EndTable();
    }
  }
  ImGui::End();
}

void LogWindow::Impl::drawStats() {
  if (ImGui::Begin("Của game")) {
    const auto &items = engine.stats.getItems();
    if (items.empty())
      ImGui::TextWrapped("Game này chưa khai thông số nào. Trong code gọi engine.stats.set(\"tên\", giá trị).");
    if (!items.empty() && ImGui::BeginTable("thông số", 3, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg)) {
      const float em = ImGui::GetFontSize();
      ImGui::TableSetupColumn("tên", ImGuiTableColumnFlags_WidthStretch, 1.3f);
      ImGui::TableSetupColumn("số", ImGuiTableColumnFlags_WidthStretch, 1.1f);
      ImGui::TableSetupColumn("gần đây", ImGuiTableColumnFlags_WidthFixed, em * 7);
      for (const Stats::Item &item : items) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(item.name.c_str());
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(item.text.c_str());
        ImGui::TableNextColumn();
        if (!item.numeric || item.history.size() < 2)
          continue;
        const auto [low, high] = std::minmax_element(item.history.begin(), item.history.end());
        const ImVec2 spot = ImGui::GetCursorScreenPos(), size(em * 6.8f, em);
        const float range = *high - *low;
        std::vector<ImVec2> line;
        for (size_t i = 0; i < item.history.size(); i++)
          line.push_back(spot + ImVec2(size.x * i / (item.history.size() - 1),
                                       range > 0 ? 1 + (size.y - 2) * (1 - (item.history[i] - *low) / range) : size.y / 2));
        ImGui::GetWindowDrawList()->AddPolyline(line.data(), static_cast<int>(line.size()), groups()[0].color, 0, 1.5f);
        ImGui::Dummy(size);
        ImGui::SetItemTooltip("5 giây gần đây: thấp nhất %.2f, cao nhất %.2f", *low, *high);
      }
      ImGui::EndTable();
    }
  }
  ImGui::End();
}

void LogWindow::Impl::drawTuning() {
  // bố cục lưu từ trước khi có bảng này thì đặt nó thành thẻ cạnh bảng kia
  if (const ImGuiWindow *window = ImGui::FindWindowByName("Của game");
      window && window->DockId != 0 && !ImGui::FindWindowSettingsByID(ImHashStr("Chỉnh số")))
    ImGui::SetNextWindowDockID(window->DockId, ImGuiCond_FirstUseEver);
  if (ImGui::Begin("Chỉnh số")) {
    const auto items = engine.tuning.getItems();
    if (items.empty())
      ImGui::TextWrapped("Game này chưa có số nào để chỉnh. Trong code thay số viết chết bằng engine.tune(\"lực nhảy\", 5, 0, 15).");
    for (const Tuning::Item &item : items) {
      ImGui::PushID(item.name.c_str());
      float value = item.value;
      ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.45f);
      if (ImGui::SliderFloat(item.name.c_str(), &value, item.low, item.high, "%.2f"))
        engine.tuning.set(item.name, value);
      ImGui::SetItemTooltip("trong code là %g. Giữ Ctrl rồi bấm vào để gõ số", item.normal);
      if (item.value != item.normal) {
        ImGui::SameLine();
        if (ImGui::SmallButton("về gốc"))
          engine.tuning.set(item.name, item.normal);
      }
      ImGui::PopID();
    }
    if (!items.empty())
      ImGui::TextDisabled("tự lưu vào assets/chinh-so.json");
  }
  ImGui::End();
}

void LogWindow::Impl::drawMachine() {
  if (ImGui::Begin("Cảnh và máy")) {
    const Scene &scene = engine.render.getScene();
    size_t triangles = 0, visible = 0, particles = 0;
    for (const Model *model : scene.get_models()) {
      triangles += model->mesh ? model->mesh->indices.size() / 3 : 0;
      visible += model->mesh && model->visible;
    }
    for (const Particles *cloud : scene.get_particles())
      particles += cloud->getParticles().size();
    const FrameBuffer &picture = engine.render.getFrameBuffer();
    if (ImGui::BeginTable("cảnh", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY)) {
      ImGui::TableSetupColumn("tên", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 7);
      ImGui::TableSetupColumn("số", ImGuiTableColumnFlags_WidthStretch);
      const auto row = [](const char *name, const std::string &value) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::PushStyleColor(ImGuiCol_Text, SOFT_INK);
        ImGui::TextUnformatted(name);
        ImGui::PopStyleColor();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(value.c_str());
        if (ImGui::IsItemHovered() && ImGui::CalcTextSize(value.c_str()).x > ImGui::GetContentRegionAvail().x)
          ImGui::SetTooltip("%s", value.c_str());
      };
      row("độ phân giải", std::to_string(picture.getWidth()) + " x " + std::to_string(picture.getHeight()));
      row("cách vẽ", engine.render.getPhoto()  ? "chụp ảnh bằng path tracing"
                     : engine.render.isLive() ? "path tracing bằng card" : "thường, bằng CPU");
      row("vật", std::to_string(scene.get_models().size()) + ", đang hiện " + std::to_string(visible));
      row("tam giác", std::to_string(triangles));
      row("đèn", std::to_string(scene.get_lights().size()));
      row("hạt", std::to_string(particles));
      row("tiếng đang phát", std::to_string(engine.audio.getVoiceCount()) + (engine.audio.isSilent() ? " (không ra loa)" : ""));
      row("hẹn giờ", std::to_string(engine.timers.getCount()));
      row("CPU đang dùng", number(processorUse, 0) + "%");
      row("bộ nhớ", number(memoryUse, 0) + " MB trên " + number(static_cast<float>(memoryTotal), 1) + " GB");
      if (cardBudget > 0)
        row("bộ nhớ card", number(cardMemory, 0) + " MB trên " + number(cardBudget, 0) + " MB");
      row("CPU", processor + ", " + std::to_string(cores) + " luồng");
      row("card", card.empty() ? "không có" : card);
      ImGui::EndTable();
    }
  }
  ImGui::End();
}

// ---------------------------- nhật ký ----------------------------

void LogWindow::Impl::drawLog() {
  const int fails = Log::count(LogLevel::FAIL), warns = Log::count(LogLevel::WARN), infos = Log::count(LogLevel::INFO);
  const std::string title = (fails ? "Nhật ký (" + std::to_string(fails) + " lỗi)" : std::string("Nhật ký")) + "###log";
  if (!ImGui::Begin(title.c_str())) {
    ImGui::End();
    return;
  }
  ImGui::Checkbox(("lỗi " + std::to_string(fails) + "###lỗi").c_str(), &showFail);
  ImGui::SameLine();
  ImGui::Checkbox(("nhắc " + std::to_string(warns) + "###nhắc").c_str(), &showWarn);
  ImGui::SameLine();
  ImGui::Checkbox(("tin " + std::to_string(infos) + "###tin").c_str(), &showInfo);
  ImGui::SameLine();
  if (ImGui::Button("Xóa hết"))
    Log::clear();
  ImGui::SameLine();
  const bool copy = ImGui::Button("Chép");
  ImGui::SetItemTooltip("chép những dòng đang hiện, để dán cho người khác xem");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(-1);
  textBox("##lọc nhật ký", logFilter, "tìm trong nhật ký");

  const bool fresh = logVersion != Log::getVersion();
  if (fresh) {
    logVersion = Log::getVersion();
    log = Log::getEntries();
  }
  std::vector<const Log::Entry *> shown;
  for (const Log::Entry &entry : log)
    if ((entry.level == LogLevel::FAIL ? showFail : entry.level == LogLevel::WARN ? showWarn : showInfo) &&
        (contains(entry.text, logFilter) || contains(entry.file, logFilter)))
      shown.push_back(&entry);
  if (copy) {
    std::string all;
    for (const Log::Entry *entry : shown)
      all += entry->time + "  " + entry->text + "  (" + entry->file + ":" + std::to_string(entry->line) + ")\n";
    ImGui::SetClipboardText(all.c_str());
  }
  if (ImGui::BeginTable("dòng", 4, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                                       ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupColumn("lúc", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("00:00:00").x);
    ImGui::TableSetupColumn("chuyện gì", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("lần", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("x999").x);
    ImGui::TableSetupColumn("ở đâu", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 8.5f);
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(shown.size()));
    while (clipper.Step())
      for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++) {
        const Log::Entry &entry = *shown[i];
        const ImU32 color = entry.level == LogLevel::FAIL   ? IM_COL32(255, 120, 110, 255)
                            : entry.level == LogLevel::WARN ? IM_COL32(255, 206, 100, 255)
                                                            : IM_COL32(205, 212, 222, 255);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextDisabled("%s", entry.time.c_str());
        ImGui::TableNextColumn();
        ImGui::PushStyleColor(ImGuiCol_Text, color);
        ImGui::TextUnformatted(entry.text.substr(0, entry.text.find('\n')).c_str()); // rê chuột để xem hết
        ImGui::PopStyleColor();
        if (ImGui::IsItemHovered())
          ImGui::SetTooltip("%s", entry.text.c_str());
        ImGui::TableNextColumn();
        if (entry.count > 1)
          ImGui::Text("x%d", entry.count);
        ImGui::TableNextColumn();
        ImGui::TextDisabled("%s:%d", entry.file.c_str(), entry.line);
      }
    // đang xem dòng cuối thì tự cuộn theo, đang đọc dòng cũ thì để yên
    if (fresh && ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - ImGui::GetFontSize())
      ImGui::SetScrollHereY(1);
    ImGui::EndTable();
  }
  ImGui::End();
}
