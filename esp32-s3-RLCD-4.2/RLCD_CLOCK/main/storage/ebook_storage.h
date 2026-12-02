// 声明电子书所需的 MicroSD 卡挂载、书目扫描、分页读取和书签存储接口。
#pragma once

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

namespace ebook_storage {

struct BookInfo {
    std::string name;
    std::string path;
    uint32_t hash = 0;
};

// 按板上 SDMMC 1-bit 引脚挂载 MicroSD 卡；失败时只记录日志，不影响其他功能。
bool ensure_mounted();

// 扫描 /sdcard/books 与 /sdcard 根目录下的 UTF-8 文本文件，按名称排序。
bool scan_books(std::vector<BookInfo> &books);

// 预扫描整本书，记录每页的起始字节偏移；返回页数。
size_t build_page_index(const BookInfo &book,
                        int max_width_px,
                        int max_lines,
                        size_t max_pages,
                        std::vector<size_t> &page_starts);

// 读取指定页的正文（已折行，UTF-8）。
bool read_page(const BookInfo &book,
               const std::vector<size_t> &page_starts,
               size_t page_index,
               int max_width_px,
               int max_lines,
               std::string &out);

// 书签按文件名哈希存入 NVS，避免换书时相互覆盖。
uint32_t bookmark_load(uint32_t book_hash);
bool bookmark_save(uint32_t book_hash, uint32_t page_index);
uint32_t last_book_hash_load();
bool last_book_hash_save(uint32_t book_hash);

} // namespace ebook_storage
