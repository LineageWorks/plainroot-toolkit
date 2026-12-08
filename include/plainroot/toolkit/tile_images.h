/**
 * @file
 * @brief Asynchronous image thumbnails and previews for file-browser tiles.
 */

#ifndef PLAINROOT_TOOLKIT_TILE_IMAGES_H
#define PLAINROOT_TOOLKIT_TILE_IMAGES_H
#include <plainroot/toolkit/toolkit.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct plainroot_toolkit_tile_images plainroot_toolkit_tile_images;
/** Register tiles in visual row order. All widgets and the window are borrowed.
 * Destroy the collection before removing its tiles or destroying the window. */
PLAINROOT_TOOLKIT_API plainroot_toolkit_tile_images *plainroot_toolkit_tile_images_create_v1(
    plainroot_toolkit_window *window, plainroot_ui_widget *scroll);
PLAINROOT_TOOLKIT_API void plainroot_toolkit_tile_images_add_v1(plainroot_toolkit_tile_images *images,
    plainroot_ui_widget *tile, const char *native_path, const char *content_type, int thumbnails);
/** Reload visible tile content after a change hint with identical listing metadata. */
PLAINROOT_TOOLKIT_API void plainroot_toolkit_tile_images_invalidate_v1(plainroot_toolkit_tile_images *images);
/** Clear borrowed tiles before rebuilding a listing. GPU slots are reused. */
PLAINROOT_TOOLKIT_API void plainroot_toolkit_tile_images_clear_v1(plainroot_toolkit_tile_images *images);
PLAINROOT_TOOLKIT_API void plainroot_toolkit_tile_images_destroy_v1(plainroot_toolkit_tile_images *images);
#ifdef __cplusplus
}
#endif
#endif
