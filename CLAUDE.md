# Quy tắc dự án

- **Bắt đầu làm món gì mới thì đi tham khảo trước, đừng cố tự làm một mình.** Tìm xem người ta đã làm thế nào, có thư viện, định dạng chuẩn hay dữ liệu miễn phí nào dùng được không, rồi mới viết. Ưu tiên lấy cái có sẵn, giấy phép cho phép. Ghi nguồn vào `THIRD_PARTY.md`.
- **Làm xong thì dọn.** Thứ gì sinh ra trong lúc làm mà không cần nữa (bản build thử, ảnh chụp thử, file tải về để đọc, ván lưu thử) thì xóa đi cho nhẹ máy, và đừng đưa lên git. Chỉ xóa đồ do mình sinh ra. File của người dùng, ván lưu và ảnh của người chơi thì không đụng vào.
- **Hai nhánh.** `master` chỉ có engine và ba cảnh mẫu nhỏ (`physics_demo`, `studio`, `hust_goc`). `games` có engine và mọi game. Sửa engine thì commit ở `master` rồi `git merge master` vào `games`. Sửa hay thêm game thì commit ở `games`, đừng merge `games` ngược về `master`.

# Nguồn gốc dự án

Đọc phần này trước khi nhận xét ai đã viết gì. Repo hiện tại có hai lớp công sức, chỉ nhìn số dòng ở bản mới nhất thì sẽ hiểu sai.

- **Tác giả (KinhLupNe) tự viết tay phần lõi đồ họa.**
  - Rasterization, 7 đến 8/2025: toán vector và ma trận, đổi đỉnh, cắt xén, tô tam giác, depth buffer, chiếu sáng, camera, in ra ký tự. Xem `git ls-tree -r c6f976a`, các thư mục `Math`, `Pipeline`, `Render`, `Core`, `Geometry`. Bản chơi thử đi trong thế giới khối vuông lúc đó cũng do tác giả viết. Dấu vết AI duy nhất trong giai đoạn này là một nhánh của Codex (`a9432f2`), chỉ để viết README, không đụng tới code.
  - Path tracing bằng CUDA, 5 đến 7/2026, ở repo riêng: https://github.com/KinhLupNe/Path-tracing-Render-CUDA
- **Claude viết phần còn lại, từ 23/12/2026, theo yêu cầu của tác giả.** Phát triển lõi thành engine game (path tracing bằng Direct3D 11, khử nhiễu, bóng đổ, vật liệu, gắn vật lý, âm thanh, công cụ biên tập) và viết các game. Phần lớn số dòng trong `engine`, `modules`, `games`, `tests` hiện nay thuộc lớp này, tác giả không nhận là mình viết. Các game nằm ở nhánh `games`.
- **Lớp của Claude là vibe code ngay trên lõi của tác giả, nên code hiện tại có thể không còn giống bản gốc.** Commit `39cb2f1` chuyển thẳng các file gốc vào `engine/` (`Math` thành `engine/math`, `Pipeline` và `Render` thành `engine/render`, `Core` và `Geometry` thành `engine/scene`), sau đó Claude sửa, tối ưu và viết lại dần. Vì vậy `git blame` trên bản mới nhất chỉ còn ra ít dòng của tác giả, điều đó không có nghĩa là tác giả không viết lõi. Muốn đánh giá code của tác giả thì đọc ở `c6f976a` và repo CUDA, đừng đọc ở `HEAD`.
- **Về công sức, theo lời tác giả:** phần lõi là phần tốn công nhất, quan trọng nhất và mất thời gian nhất, hơn 18 tháng tính cả đọc sách và chứng minh công thức. Lịch sử git cho thấy lớp của Claude làm trong vài ngày. Thời gian đọc sách thì git không ghi lại, đó là lời kể của tác giả.

Tự kiểm tra: `git log -i --grep="Co-Authored-By: Claude"` ra các commit có Claude, thêm `--invert-grep` ra các commit còn lại.
