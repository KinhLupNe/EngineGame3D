/**
 * @file Material.h
 * @brief Vật liệu: bề mặt của vật trông như thế nào. Nhiều vật dùng chung một vật liệu, sửa một
 * chỗ là đổi hết.
 */
#ifndef MATERIAL_H
#define MATERIAL_H
#include "engine/render/Color.h"
#include "engine/render/Matter.h"
#include "engine/render/Texture.h"
#include <memory>
#include <string>
#include <vector>

struct Look {
  Color color;         // nhân với màu của ảnh. Không có ảnh thì là màu của vật.
  float gloss = 0;     // 0 là lì như đất, 1 là bóng loáng như kim loại
  float glow = 0;      // tự phát sáng, 1 là sáng hết cỡ dù ở trong bóng tối
  // Lớn hơn 0 là thủy tinh, số này là mức bẻ cong ánh sáng: nước 1.33, thủy tinh 1.5, kim cương
  // 2.4. Lúc chơi chỉ thấy trong mờ, chế độ chụp ảnh (F4) mới thấy ánh sáng gãy thật.
  float refraction = 0;
  // Lá cây, vải mỏng: ngược sáng thì ánh sáng lọt qua làm nó rực lên. 0 là đặc, 1 là trong như lá non.
  float translucency = 0;
  // Gương thật: vẽ thường mà vẫn soi được cả thứ ngoài khung hình, gương cong thì hình cong theo. Để gloss gần 1.
  // Tốn sức hơn mặt bóng thường nên chỉ đặt cho vài tấm gương.
  bool mirror = false;
  Matter matter = Matter::AUTO; // chỉ để chế độ ký tự chọn chữ, không đổi hình

  bool operator==(const Look &) const = default;
};

struct Material : Look {
  std::string name;
  std::string image;   // tên file ảnh trong assets, trống là màu trơn
  float repeat = 1;    // ảnh lặp lại mấy lần trên mỗi mặt
  std::shared_ptr<const std::vector<Texture>> texture; // nạp từ image, thay cho ảnh của lưới
};
#endif
