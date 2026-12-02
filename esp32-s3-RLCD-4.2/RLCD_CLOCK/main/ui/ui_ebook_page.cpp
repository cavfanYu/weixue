// 构建并刷新电子书工作页；按键命令由输入任务投递，UI 任务集中消费。
#include "ui_ebook_page.h"

#include "app_metadata.h"
#include "battery_runtime_state.h"
#include "ebook_storage.h"
#include "ui_battery.h"
#include "ui_fonts.h"
#include "ui_page_state.h"
#include "ui_progress.h"
#include "ui_widgets.h"
#include "ui_work_page_layout.h"
#include "ui_work_status.h"
#include "work_page_ids.h"

#include <esp_attr.h>
#include <esp_log.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <string>
#include <vector>

namespace {
constexpr int kEbookBodyX = 18;
constexpr int kEbookBodyY = 68;
constexpr int kEbookBodyW = 364;
constexpr int kEbookBodyH = 204;
constexpr int kEbookMaxLineWidthPx = 352;
constexpr int kEbookMaxLines = 12;
constexpr size_t kEbookMaxPages = 20000;

// 书名放在状态栏第二行左侧的空白区（时间标签在 x>=318，日期在 y<41），
// 避免与 y=54 的分隔黑条、y=59 的每日进度条重叠。
constexpr int kEbookTitleX = 18;
constexpr int kEbookTitleY = 36;
constexpr int kEbookTitleW = 180;
constexpr int kEbookTitleH = 18;

lv_obj_t *s_root = nullptr;
lv_obj_t *s_title_label = nullptr;
lv_obj_t *s_body_label = nullptr;
lv_obj_t *s_footer_label = nullptr;

struct ReaderState {
    bool initialized = false;
    bool bookmark_dirty = false;
    std::vector<ebook_storage::BookInfo> books;
    size_t book_index = 0;
    std::vector<size_t> page_starts;
    size_t page_index = 0;
    std::string title;
    std::string body;
    std::string footer;
};

ReaderState s_reader;
std::atomic<int> s_page_delta{0};
std::atomic<bool> s_next_book{false};

#define EBOOK_SAVE_BOOKMARK_FAILED_LOG "ebook bookmark save failed"

void set_texts(const char *title, const char *body, const char *footer)
{
    s_reader.title = title ? title : "";
    s_reader.body = body ? body : "";
    s_reader.footer = footer ? footer : "";
}

void show_message(const char *body, const char *footer)
{
    set_texts("电子书", body, footer);
}

void render_current_page()
{
    if (s_reader.books.empty() || s_reader.page_starts.empty()) {
        show_message("未找到可阅读的文本文件\n请将 UTF-8 编码的 TXT 放入\n/sdcard/books 或 MicroSD 卡根目录",
                     "BOOT 返回   KEY 进入设置");
        return;
    }

    const ebook_storage::BookInfo &book = s_reader.books[s_reader.book_index];
    std::string page_text;
    if (!ebook_storage::read_page(book,
                                  s_reader.page_starts,
                                  s_reader.page_index,
                                  kEbookMaxLineWidthPx,
                                  kEbookMaxLines,
                                  page_text)) {
        show_message("读取文本失败\n请检查 MicroSD 卡或文件编码", "BOOT 重试   KEY 换书");
        return;
    }

    char footer[128] = {};
    const size_t total = s_reader.page_starts.size();
    const int percent = static_cast<int>((s_reader.page_index + 1) * 100 / total);
    snprintf(footer,
             sizeof(footer),
             "第 %d/%d 页  %d%%   BOOT翻页 KEY换书",
             static_cast<int>(s_reader.page_index + 1),
             static_cast<int>(total),
             percent);
    set_texts(book.name.c_str(), page_text.c_str(), footer);
}

void open_current_book()
{
    if (s_reader.books.empty()) {
        show_message("未找到可阅读的文本文件", "BOOT 返回   KEY 进入设置");
        return;
    }
    const ebook_storage::BookInfo &book = s_reader.books[s_reader.book_index];
    s_reader.page_starts.clear();
    s_reader.page_index = 0;
    const size_t pages = ebook_storage::build_page_index(book,
                                                           kEbookMaxLineWidthPx,
                                                           kEbookMaxLines,
                                                           kEbookMaxPages,
                                                           s_reader.page_starts);
    if (pages == 0) {
        show_message("文件为空或过大\n请使用 UTF-8 编码的 TXT", "KEY 换书");
        return;
    }
    const uint32_t saved = ebook_storage::bookmark_load(book.hash);
    s_reader.page_index = saved < pages ? saved : 0;
    (void)ebook_storage::last_book_hash_save(book.hash);
    render_current_page();
}

void ensure_loaded()
{
    if (s_reader.initialized) {
        return;
    }
    s_reader.initialized = true;
    if (!ebook_storage::scan_books(s_reader.books)) {
        show_message("未检测到 MicroSD 卡或文本文件\n请将 UTF-8 编码的 TXT 放入\n/sdcard/books 或 MicroSD 卡根目录",
                     "BOOT 返回   KEY 进入设置");
        return;
    }
    const uint32_t last_hash = ebook_storage::last_book_hash_load();
    s_reader.book_index = 0;
    for (size_t i = 0; i < s_reader.books.size(); ++i) {
        if (s_reader.books[i].hash == last_hash) {
            s_reader.book_index = i;
            break;
        }
    }
    open_current_book();
}

void save_bookmark()
{
    if (!s_reader.bookmark_dirty || s_reader.books.empty() ||
        s_reader.page_starts.empty()) {
        return;
    }
    const ebook_storage::BookInfo &book = s_reader.books[s_reader.book_index];
    if (!ebook_storage::bookmark_save(book.hash,
                                      static_cast<uint32_t>(s_reader.page_index))) {
        ESP_LOGW(TAG, "%s", EBOOK_SAVE_BOOKMARK_FAILED_LOG);
        return;
    }
    s_reader.bookmark_dirty = false;
}

void move_page(int delta)
{
    ensure_loaded();
    if (s_reader.page_starts.empty()) {
        return;
    }
    const size_t total = s_reader.page_starts.size();
    long next = static_cast<long>(s_reader.page_index) + delta;
    if (next < 0) {
        next = 0;
    } else if (static_cast<size_t>(next) >= total) {
        next = static_cast<long>(total) - 1;
    }
    const size_t target = static_cast<size_t>(next);
    if (target == s_reader.page_index) {
        return;
    }
    s_reader.page_index = target;
    s_reader.bookmark_dirty = true;
    render_current_page();
}

void switch_book()
{
    ensure_loaded();
    if (s_reader.books.empty()) {
        return;
    }
    save_bookmark();
    s_reader.book_index = (s_reader.book_index + 1) % s_reader.books.size();
    s_reader.bookmark_dirty = true;
    open_current_book();
}

} // namespace

void build_ebook_page()
{
    if (work_page_root(kWorkPageEbook)) {
        return;
    }
    lv_obj_t *screen = create_page_root();
    if (!screen) {
        return;
    }
    set_work_page_root(kWorkPageEbook, screen);
    s_root = screen;

    build_work_page_battery_icon(screen, kWorkPageEbook);
    build_work_page_status_bar(screen, kWorkPageEbook, false, true);
    make_black_bar(screen,
                   ui_work_page_layout::kTopSeparatorX,
                   ui_work_page_layout::kTopSeparatorY,
                   ui_work_page_layout::kTopSeparatorWidth,
                   ui_work_page_layout::kTopSeparatorHeight);
    build_work_page_day_progress(screen, kWorkPageEbook);

    s_title_label = make_label(screen,
                               kEbookTitleX,
                               kEbookTitleY,
                               kEbookTitleW,
                               kEbookTitleH,
                               "电子书");
    if (s_title_label) {
        lv_label_set_long_mode(s_title_label, LV_LABEL_LONG_DOT);
    }
    s_body_label = make_label(screen,
                              kEbookBodyX,
                              kEbookBodyY,
                              kEbookBodyW,
                              kEbookBodyH,
                              "");
    if (s_body_label) {
        lv_label_set_long_mode(s_body_label, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_align(s_body_label, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
    }
    s_footer_label = make_label(screen,
                                kEbookBodyX,
                                kEbookBodyY + kEbookBodyH + 4,
                                kEbookBodyW,
                                18,
                                "BOOT翻页 KEY换书");
    if (s_footer_label) {
        lv_obj_set_style_text_align(s_footer_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    }

    set_texts("电子书",
              "正在读取 MicroSD 卡...",
              "BOOT翻页 KEY换书");
    lv_obj_add_flag(screen, LV_OBJ_FLAG_HIDDEN);
    update_work_page_battery_icon(kWorkPageEbook, battery_percent_load());
}

bool update_ebook_page(const struct tm &local)
{
    (void)local;
    if (!work_page_root(kWorkPageEbook)) {
        build_ebook_page();
    }
    if (!s_body_label) {
        return false;
    }

    const bool next_book = s_next_book.exchange(false);
    const int delta = s_page_delta.exchange(0);
    if (next_book) {
        switch_book();
    } else if (delta != 0) {
        move_page(delta);
    }
    ensure_loaded();

    bool changed = set_label_text_if_changed(s_title_label, s_reader.title.c_str());
    changed |= set_label_text_if_changed(s_body_label, s_reader.body.c_str());
    changed |= set_label_text_if_changed(s_footer_label, s_reader.footer.c_str());
    return changed;
}

void clear_ebook_object_refs()
{
    s_root = nullptr;
    s_title_label = nullptr;
    s_body_label = nullptr;
    s_footer_label = nullptr;
}

void ebook_page_set_active(bool active)
{
    if (active) {
        s_page_delta.store(0);
        s_next_book.store(false);
        return;
    }
    save_bookmark();
    s_page_delta.store(0);
    s_next_book.store(false);
}

void ebook_page_request_next()
{
    s_page_delta.fetch_add(1);
}

void ebook_page_request_previous()
{
    s_page_delta.fetch_sub(1);
}

void ebook_page_request_next_book()
{
    s_next_book.store(true);
}
