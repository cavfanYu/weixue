// 电子书纯文本分页算法：按 UTF-8 码点宽度折行，不依赖 LVGL 或文件系统。
#pragma once

#include <stddef.h>
#include <stdint.h>

#include <string>

namespace ebook_text {

// 判断一个字节序列是否是 UTF-8 BOM。
bool has_utf8_bom(const char *data, size_t len);

// 从 data[cursor] 开始取出一页文本，追加到 out，并把 cursor 移动到下一页起点。
// max_width_px / max_lines 由屏幕正文区域决定；换行符会被保留或按宽度自动插入。
bool take_page(const char *data,
               size_t len,
               size_t &cursor,
               int max_width_px,
               int max_lines,
               std::string &out);

// 按显示字体估算单个码点宽度，供分页和单元测试共用。
int glyph_width_px(uint32_t codepoint);

} // namespace ebook_text
