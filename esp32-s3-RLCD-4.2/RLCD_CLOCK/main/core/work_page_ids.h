// 统一定义跨 UI、输入、网络和存储使用的稳定工作页编号。
// 注意：kWorkPageCount 是参与设置掩码/排序的常规工作页数量，受 uint8_t 限制；
// 电子书是第 9 个可显示页面，通过独立的设置入口进入，不占用页面掩码。
#pragma once

inline constexpr int kWorkPageWeatherClock = 0;
inline constexpr int kWorkPageGallery = 1;
inline constexpr int kWorkPageWeatherBoard = 2;
inline constexpr int kWorkPageFlipClock = 3;
inline constexpr int kWorkPageCalendar = 4;
inline constexpr int kWorkPageHistory = 5;
inline constexpr int kWorkPageXiaozhiAI = 6;
inline constexpr int kWorkPageAggregateClock = 7;
inline constexpr int kWorkPageCount = 8;

// 电子书是独立的阅读页，不参与 BOOT 页面循环和 8 位启用掩码。
inline constexpr int kWorkPageEbook = kWorkPageCount;
inline constexpr int kWorkPageSlotCount = kWorkPageEbook + 1;

// 显示设置中的页面开关与常规工作页编号保持一一对应。
inline constexpr int kDisplaySettingsPageItemCount = kWorkPageCount;

constexpr bool is_valid_work_page_id(int page)
{
    return page >= kWorkPageWeatherClock && page < kWorkPageSlotCount;
}

static_assert(kWorkPageWeatherClock == 0,
              "work page ids must start at weather clock zero");
static_assert(kWorkPageCount == kWorkPageAggregateClock + 1,
              "work page count must match the last regular work page id");
static_assert(kWorkPageSlotCount == kWorkPageEbook + 1,
              "work page slot count must include the e-book page");
static_assert(kDisplaySettingsPageItemCount == kWorkPageCount,
              "display page setting count must match regular work page count");
static_assert(is_valid_work_page_id(kWorkPageWeatherClock),
              "first work page id must be valid");
static_assert(is_valid_work_page_id(kWorkPageEbook),
              "e-book page id must be valid");
static_assert(!is_valid_work_page_id(-1),
              "negative work page ids must be rejected");
static_assert(!is_valid_work_page_id(kWorkPageSlotCount),
              "page slot count is outside the valid id range");
