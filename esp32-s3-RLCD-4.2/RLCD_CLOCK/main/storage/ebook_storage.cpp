// 实现 MicroSD 卡挂载、书目扫描、文本分页与书签存储。
#include "ebook_storage.h"

#include "ebook_text.h"

#include <esp_err.h>
#include <esp_log.h>
#include <esp_vfs_fat.h>
#include <nvs.h>
#include <sdmmc_cmd.h>
#include <driver/gpio.h>
#include <driver/sdmmc_host.h>

#include <dirent.h>
#include <sys/stat.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <strings.h>

namespace ebook_storage {
namespace {

constexpr const char *kMountPoint = "/sdcard";
constexpr const char *kBooksDir = "/sdcard/books";
constexpr const char *kNvsNamespace = "ebook";
constexpr const char *kLastBookKey = "eblast";
constexpr size_t kMaxBooks = 256;
// 8 MB PSRAM 还要留给 LVGL 和音频缓冲，单本上限保守取 4 MB。
constexpr size_t kMaxFileBytes = 4U * 1024U * 1024U;
constexpr size_t kMaxPageReadBytes = 16U * 1024U;
constexpr gpio_num_t kSdCmdGpio = GPIO_NUM_21;
constexpr gpio_num_t kSdClkGpio = GPIO_NUM_38;
constexpr gpio_num_t kSdD0Gpio = GPIO_NUM_39;
constexpr int kSdMaxFreqKhz = 20000;

sdmmc_card_t *s_card = nullptr;
bool s_mounted = false;

uint32_t hash_path(const char *path)
{
    // FNV-1a：同一文件名在不同扫描顺序下仍能得到稳定书签键。
    uint32_t hash = 2166136261U;
    for (const char *p = path; *p != '\0'; ++p) {
        hash ^= static_cast<uint8_t>(*p);
        hash *= 16777619U;
    }
    return hash;
}

bool has_text_extension(const char *name)
{
    const char *dot = strrchr(name, '.');
    return dot && (strcasecmp(dot, ".txt") == 0 || strcasecmp(dot, ".md") == 0);
}

void scan_directory(const char *dir, std::vector<BookInfo> &books)
{
    DIR *handle = opendir(dir);
    if (!handle) {
        return;
    }
    while (books.size() < kMaxBooks) {
        struct dirent *entry = readdir(handle);
        if (!entry) {
            break;
        }
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0 ||
            !has_text_extension(entry->d_name)) {
            continue;
        }
        char path[256];
        const int written = snprintf(path,
                                     sizeof(path),
                                     "%s/%s",
                                     dir,
                                     entry->d_name);
        if (written <= 0 || static_cast<size_t>(written) >= sizeof(path)) {
            continue;
        }
        struct stat info = {};
        if (stat(path, &info) != 0 || !S_ISREG(info.st_mode)) {
            continue;
        }
        BookInfo book;
        book.name = entry->d_name;
        book.path = path;
        book.hash = hash_path(path);
        books.push_back(book);
    }
    closedir(handle);
}

bool book_less(const BookInfo &a, const BookInfo &b)
{
    return strcasecmp(a.name.c_str(), b.name.c_str()) < 0;
}

} // namespace

bool ensure_mounted()
{
    if (s_mounted) {
        return true;
    }
    esp_vfs_fat_sdmmc_mount_config_t mount_config = {};
    mount_config.format_if_mount_failed = false;
    mount_config.max_files = 4;

    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.slot = SDMMC_HOST_SLOT_1;
    host.max_freq_khz = kSdMaxFreqKhz;

    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.width = 1;
    // IDF 5.5.1 的 sdmmc_slot_config_t 引脚字段为 gpio_num_t 枚举；
    // 直接赋枚举值，同时兼容 5.5.3 起改为 int 的版本。
    slot.clk = kSdClkGpio;
    slot.cmd = kSdCmdGpio;
    slot.d0 = kSdD0Gpio;
    slot.d1 = GPIO_NUM_NC;
    slot.d2 = GPIO_NUM_NC;
    slot.d3 = GPIO_NUM_NC;
    slot.cd = GPIO_NUM_NC;
    slot.wp = GPIO_NUM_NC;
    slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;

    const esp_err_t err = esp_vfs_fat_sdmmc_mount(kMountPoint,
                                                  &host,
                                                  &slot,
                                                  &mount_config,
                                                  &s_card);
    if (err != ESP_OK) {
        ESP_LOGW("EBOOK", "sdcard mount failed: %s", esp_err_to_name(err));
        s_card = nullptr;
        return false;
    }
    s_mounted = true;
    ESP_LOGI("EBOOK", "sdcard mounted");
    return true;
}

bool scan_books(std::vector<BookInfo> &books)
{
    books.clear();
    if (!ensure_mounted()) {
        return false;
    }
    scan_directory(kBooksDir, books);
    scan_directory(kMountPoint, books);
    if (books.empty()) {
        return false;
    }
    std::sort(books.begin(), books.end(), book_less);
    return true;
}

size_t build_page_index(const BookInfo &book,
                        int max_width_px,
                        int max_lines,
                        size_t max_pages,
                        std::vector<size_t> &page_starts)
{
    page_starts.clear();
    FILE *file = fopen(book.path.c_str(), "rb");
    if (!file) {
        return 0;
    }
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return 0;
    }
    const long file_size = ftell(file);
    if (file_size <= 0 || static_cast<size_t>(file_size) > kMaxFileBytes) {
        fclose(file);
        return 0;
    }
    rewind(file);
    std::string content(static_cast<size_t>(file_size), '\0');
    const size_t read_bytes = fread(&content[0], 1, content.size(), file);
    fclose(file);
    if (read_bytes != content.size()) {
        return 0;
    }

    size_t cursor = ebook_text::has_utf8_bom(content.data(), content.size()) ? 3 : 0;
    while (cursor < content.size() && page_starts.size() < max_pages) {
        page_starts.push_back(cursor);
        const size_t previous = cursor;
        std::string page;
        ebook_text::take_page(content.data(),
                              content.size(),
                              cursor,
                              max_width_px,
                              max_lines,
                              page);
        if (cursor <= previous) {
            cursor = previous + 1;
        }
    }
    return page_starts.size();
}

bool read_page(const BookInfo &book,
               const std::vector<size_t> &page_starts,
               size_t page_index,
               int max_width_px,
               int max_lines,
               std::string &out)
{
    out.clear();
    if (page_index >= page_starts.size()) {
        return false;
    }
    FILE *file = fopen(book.path.c_str(), "rb");
    if (!file) {
        return false;
    }
    const size_t start = page_starts[page_index];
    const size_t end = page_index + 1 < page_starts.size()
                           ? page_starts[page_index + 1]
                           : start + kMaxPageReadBytes;
    const size_t wanted = std::min(end - start, kMaxPageReadBytes);
    if (fseek(file, static_cast<long>(start), SEEK_SET) != 0) {
        fclose(file);
        return false;
    }
    std::string raw(wanted, '\0');
    const size_t read_bytes = fread(&raw[0], 1, raw.size(), file);
    fclose(file);
    if (read_bytes == 0) {
        return false;
    }
    raw.resize(read_bytes);
    size_t cursor = 0;
    return ebook_text::take_page(raw.data(),
                                 raw.size(),
                                 cursor,
                                 max_width_px,
                                 max_lines,
                                 out);
}

uint32_t bookmark_load(uint32_t book_hash)
{
    nvs_handle_t handle = 0;
    char key[16] = {};
    snprintf(key, sizeof(key), "ebk%08lx", static_cast<unsigned long>(book_hash));
    if (nvs_open(kNvsNamespace, NVS_READONLY, &handle) != ESP_OK) {
        return 0;
    }
    uint32_t page = 0;
    (void)nvs_get_u32(handle, key, &page);
    nvs_close(handle);
    return page;
}

bool bookmark_save(uint32_t book_hash, uint32_t page_index)
{
    nvs_handle_t handle = 0;
    if (nvs_open(kNvsNamespace, NVS_READWRITE, &handle) != ESP_OK) {
        return false;
    }
    char key[16] = {};
    snprintf(key, sizeof(key), "ebk%08lx", static_cast<unsigned long>(book_hash));
    esp_err_t err = nvs_set_u32(handle, key, page_index);
    if (err == ESP_OK) {
        err = nvs_set_u32(handle, kLastBookKey, book_hash);
    }
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return err == ESP_OK;
}

uint32_t last_book_hash_load()
{
    nvs_handle_t handle = 0;
    if (nvs_open(kNvsNamespace, NVS_READONLY, &handle) != ESP_OK) {
        return 0;
    }
    uint32_t hash = 0;
    (void)nvs_get_u32(handle, kLastBookKey, &hash);
    nvs_close(handle);
    return hash;
}

bool last_book_hash_save(uint32_t book_hash)
{
    nvs_handle_t handle = 0;
    if (nvs_open(kNvsNamespace, NVS_READWRITE, &handle) != ESP_OK) {
        return false;
    }
    esp_err_t err = nvs_set_u32(handle, kLastBookKey, book_hash);
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return err == ESP_OK;
}

} // namespace ebook_storage
