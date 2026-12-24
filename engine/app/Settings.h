/**
 * @file Settings.h
 * @brief Cài đặt của người chơi, chỉnh trong bảng Cài đặt của cửa sổ F12, tự lưu
 */
#ifndef SETTINGS_H
#define SETTINGS_H
#include "engine/data/Data.h"
#include <algorithm>
#include <map>
#include <string>
#include <string>

struct Settings {
  float volume = 1;           // âm lượng chung, 0 là im
  std::map<std::string, float> volumes; // riêng từng nhóm tiếng, nhóm nào không có ở đây thì là 1
  // Hai thứ này không lưu: mở game lên lúc nào cũng từ mức nhẹ nhất, muốn đẹp hơn thì bấm F2, F6
  int width = 0, height = 0;  // độ phân giải, 0 là để game tự chọn
  bool rayTraced = false;     // vừa chơi vừa dò tia bằng card màn hình (F6)

  bool showStatus = true;     // góc trên bên trái: số hình/giây, F1, F2, F6 đang ở chế độ nào, vẽ bằng CPU hay GPU
  bool logWindow = false;     // cửa sổ Log đang mở (F3), lần sau vào game mở lại

  // chế độ chụp ảnh (F4)
  bool photoGpu = true;       // tính bằng card màn hình, không thì CPU
  bool photoSmooth = true;    // khử nhiễu, cho cả lúc chơi
  bool lens = false;          // độ sâu trường ảnh: chỗ ngoài điểm nét thì nhòe. Không lưu.
  float aperture = 0.16f;     // ống kính mở rộng cỡ nào, càng to càng nhòe
  bool autoFocus = true;      // lấy nét vào vật ở giữa màn hình
  float focus = 5;            // autoFocus tắt thì lấy nét ở khoảng cách này
  float vignette = 1;         // tối bốn góc

  Data toData() const {
    Data data;
    data["volume"] = volume;
    for (const auto &[group, own] : volumes)
      data["volumes"][group] = own;
    data["showStatus"] = showStatus;
    data["logWindow"] = logWindow;
    data["photoGpu"] = photoGpu;
    data["photoSmooth"] = photoSmooth;
    data["aperture"] = aperture;
    data["autoFocus"] = autoFocus;
    data["focus"] = focus;
    data["vignette"] = vignette;
    return data;
  }

  // file sửa tay có thể sai, nên số nào cũng kẹp lại trong khoảng dùng được
  static Settings fromData(const Data &data) {
    Settings s;
    s.volume = std::clamp(data["volume"].number(s.volume), 0.0f, 1.0f);
    for (const auto &[group, own] : data["volumes"].entries())
      s.volumes[group] = std::clamp(own.number(1), 0.0f, 1.0f);
    s.showStatus = data["showStatus"].flag(s.showStatus);
    s.logWindow = data["logWindow"].flag(s.logWindow);
    s.photoGpu = data["photoGpu"].flag(s.photoGpu);
    s.photoSmooth = data["photoSmooth"].flag(s.photoSmooth);
    s.aperture = std::clamp(data["aperture"].number(s.aperture), 0.0f, 2.0f);
    s.autoFocus = data["autoFocus"].flag(s.autoFocus);
    s.focus = std::clamp(data["focus"].number(s.focus), 0.1f, 200.0f);
    s.vignette = std::clamp(data["vignette"].number(s.vignette), 0.0f, 2.0f);
    return s;
  }
};

// một dòng trong bảng Phím tắt
struct Shortcut {
  std::string key, what;
};
#endif
