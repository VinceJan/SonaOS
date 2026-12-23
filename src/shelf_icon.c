#include "shelf_icon.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void icon_file_path(const char * name, char * path, size_t size)
{
    char rel[192];
    snprintf(rel, sizeof(rel), "/assets/icons/%s.png", name ? name : "");
    shelf_path(path, size, rel);
}

static void icon_source(const char * name, char * path, size_t path_size,
                        char * source, size_t source_size)
{
    icon_file_path(name, path, path_size);
    snprintf(source, source_size, "S:%s", path);
}

lv_obj_t * shelf_icon_create(lv_obj_t * parent, const char * name, int x, int y,
                             int size)
{
    char path[640];
    char source[672];
    icon_source(name, path, sizeof(path), source, sizeof(source));

    lv_obj_t * image = lv_image_create(parent);
    lv_image_set_src(image, source);
    lv_image_set_inner_align(image, LV_IMAGE_ALIGN_CONTAIN);
    lv_obj_set_pos(image, x, y);
    lv_obj_set_size(image, size, size);
    lv_obj_clear_flag(image, LV_OBJ_FLAG_CLICKABLE);
    return image;
}

void shelf_icon_set(lv_obj_t * image, const char * name)
{
    if (!image) return;
    char path[640];
    char source[672];
    icon_source(name, path, sizeof(path), source, sizeof(source));
    const void * cur = lv_image_get_src(image);
    if (cur && lv_image_src_get_type(cur) == LV_IMAGE_SRC_FILE &&
        strcmp((const char *) cur, source) == 0) {
        return;
    }
    lv_image_set_src(image, source);
}
