// 电子书文本分页：UTF-8 解码 + 按像素宽度折行。
#include "ebook_text.h"

#include <stdint.h>

namespace ebook_text {
namespace {

constexpr uint32_t kReplacementCodepoint = 0xFFFD;
constexpr int kAsciiWidthPx = 8;
constexpr int kWideWidthPx = 16;

// 解码 data[pos] 处的 UTF-8 码点；非法序列按一个替换字符处理。
uint32_t decode_utf8(const char *data,
                     size_t len,
                     size_t pos,
                     size_t &bytes)
{
    const uint8_t *p = reinterpret_cast<const uint8_t *>(data);
    const uint8_t first = p[pos];
    if (first < 0x80) {
        bytes = 1;
        return first;
    }

    auto continuation = [&](size_t index) {
        return index < len && (p[index] & 0xC0) == 0x80;
    };
    if (first >= 0xC2 && first <= 0xDF && continuation(pos + 1)) {
        bytes = 2;
        return static_cast<uint32_t>(first & 0x1F) << 6 |
               static_cast<uint32_t>(p[pos + 1] & 0x3F);
    }
    if (first >= 0xE0 && first <= 0xEF &&
        continuation(pos + 1) && continuation(pos + 2)) {
        bytes = 3;
        return static_cast<uint32_t>(first & 0x0F) << 12 |
               static_cast<uint32_t>(p[pos + 1] & 0x3F) << 6 |
               static_cast<uint32_t>(p[pos + 2] & 0x3F);
    }
    if (first >= 0xF0 && first <= 0xF4 &&
        continuation(pos + 1) && continuation(pos + 2) &&
        continuation(pos + 3)) {
        bytes = 4;
        return static_cast<uint32_t>(first & 0x07) << 18 |
               static_cast<uint32_t>(p[pos + 1] & 0x3F) << 12 |
               static_cast<uint32_t>(p[pos + 2] & 0x3F) << 6 |
               static_cast<uint32_t>(p[pos + 3] & 0x3F);
    }
    bytes = 1;
    return kReplacementCodepoint;
}

void append_codepoint(std::string &out, uint32_t cp, size_t bytes, const char *data, size_t pos)
{
    if (cp == kReplacementCodepoint && bytes == 1) {
        out.append("\xEF\xBF\xBD");
        return;
    }
    if (bytes == 1 && cp < 0x80) {
        out.push_back(static_cast<char>(cp));
        return;
    }
    // 直接复制原始 UTF-8 字节，保持文件编码不变。
    out.append(data + pos, bytes);
}

} // namespace

bool has_utf8_bom(const char *data, size_t len)
{
    return data && len >= 3 &&
           static_cast<uint8_t>(data[0]) == 0xEF &&
           static_cast<uint8_t>(data[1]) == 0xBB &&
           static_cast<uint8_t>(data[2]) == 0xBF;
}

int glyph_width_px(uint32_t codepoint)
{
    if (codepoint == '\n' || codepoint == '\r') {
        return 0;
    }
    return codepoint < 0x80 ? kAsciiWidthPx : kWideWidthPx;
}

bool take_page(const char *data,
               size_t len,
               size_t &cursor,
               int max_width_px,
               int max_lines,
               std::string &out)
{
    if (!data || max_width_px <= 0 || max_lines <= 0) {
        return false;
    }
    out.clear();
    if (cursor >= len) {
        return false;
    }

    int line = 1;
    int line_width = 0;
    while (cursor < len) {
        size_t bytes = 0;
        const uint32_t cp = decode_utf8(data, len, cursor, bytes);
        const size_t pos = cursor;
        cursor += bytes;

        if (cp == '\r') {
            continue;
        }
        if (cp == '\n') {
            if (line >= max_lines) {
                // 本页已满，消费掉换行符，下一页从新的一行开始。
                break;
            }
            out.push_back('\n');
            ++line;
            line_width = 0;
            continue;
        }

        const int width = glyph_width_px(cp);
        if (line_width > 0 && line_width + width > max_width_px) {
            if (line >= max_lines) {
                cursor = pos;
                break;
            }
            out.push_back('\n');
            ++line;
            line_width = 0;
        }
        // 单字符超宽时仍须消费，避免死循环。
        line_width += width;
        append_codepoint(out, cp, bytes, data, pos);
    }

    while (!out.empty() && out.back() == '\n') {
        out.pop_back();
    }
    return !out.empty();
}

} // namespace ebook_text
