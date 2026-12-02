// 验证电子书分页的 UTF-8 解码、按宽度折行和页数推进规则。
#include "ebook_text.h"

#include <cassert>
#include <string>

int main()
{
    using namespace ebook_text;

    assert(glyph_width_px('A') == 8);
    assert(glyph_width_px(0x4E00) == 16);
    assert(glyph_width_px('\n') == 0);

    const char bom[] = "\xEF\xBB\xBF你好";
    assert(has_utf8_bom(bom, sizeof(bom) - 1));
    assert(!has_utf8_bom("你好", 6));

    const std::string text = "你好世界abc";
    size_t cursor = 0;
    std::string page;
    assert(take_page(text.data(), text.size(), cursor, 32, 2, page));
    assert(page == "你好\n世界");
    assert(cursor == 12); // 4 个汉字（每个 3 字节）之后，'a' 属于下一页

    assert(take_page(text.data(), text.size(), cursor, 32, 2, page));
    assert(page == "abc");
    assert(cursor == text.size());
    assert(!take_page(text.data(), text.size(), cursor, 32, 2, page));

    const std::string lined = "第一行\n第二行\n第三行";
    cursor = 0;
    assert(take_page(lined.data(), lined.size(), cursor, 64, 2, page));
    assert(page == "第一行\n第二行");
    assert(take_page(lined.data(), lined.size(), cursor, 64, 2, page));
    assert(page == "第三行");

    const std::string invalid("\xFF" "abc");
    cursor = 0;
    assert(take_page(invalid.data(), invalid.size(), cursor, 64, 2, page));
    assert(page.find("\xEF\xBF\xBD") != std::string::npos);

    return 0;
}
