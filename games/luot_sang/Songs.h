/**
 * @file Songs.h
 * @brief Nhạc nền của từng thế giới, soạn bằng công thức
 */
#ifndef LUOT_SANG_SONGS_H
#define LUOT_SANG_SONGS_H
#include "modules/craft/Synth.h"

// 0 tới 3 là bốn thế giới, 4 là nhạc menu. Bài nào cũng lặp được.
std::shared_ptr<const Sound> composeSong(int number);
#endif
