// 声明电子书工作页的构建、刷新与跨任务按键命令接口。
#pragma once

#include <time.h>

void build_ebook_page();
bool update_ebook_page(const struct tm &local);
void clear_ebook_object_refs();

// UI 任务在页面进入/离开时调用，离开时保存当前书签。
void ebook_page_set_active(bool active);

// 输入任务只需投递命令，真正的 LVGL 更新在 UI 任务中完成。
void ebook_page_request_next();
void ebook_page_request_previous();
void ebook_page_request_next_book();
