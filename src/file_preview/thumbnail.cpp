#include "thumbnail.hpp"
#include "preview_data.hpp"

#include <gio/gio.h>
#include <png.h>
#include <cstring>
#include <climits>
#include <glib/gstdio.h>
#include <algorithm>
#include <filesystem>
#include <set>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace plainroot::toolkit::file_preview {
namespace fs = std::filesystem;
namespace {
std::string selected_theme() {
  // Settingsd exports the selected theme to the application's XDG configuration.
  g_autoptr(GKeyFile) key = g_key_file_new();
  const auto settings_file = fs::path(g_get_user_config_dir())/"gtk-3.0/settings.ini";
  if (g_key_file_load_from_file(key, settings_file.c_str(), G_KEY_FILE_NONE, nullptr)) {
    g_autofree char *name = g_key_file_get_string(key, "Settings", "gtk-icon-theme-name", nullptr);
    if (name && *name) return name;
  }
  auto *schemas = g_settings_schema_source_get_default();
  g_autoptr(GSettingsSchema) schema = schemas ? g_settings_schema_source_lookup(schemas,
      "org.gnome.desktop.interface", true) : nullptr;
  if (!schema || !g_settings_schema_has_key(schema, "icon-theme")) return "Adwaita";
  g_autoptr(GSettings) settings = g_settings_new_full(schema, nullptr, nullptr);
  g_autofree char *name = g_settings_get_string(settings, "icon-theme");
  return name && *name ? name : "Adwaita";
}

bool component(const char *name) {
  return name && *name && strcmp(name, ".") && strcmp(name, "..") && !strchr(name, '/');
}

fs::path lookup(const std::vector<fs::path> &roots, const std::string &theme, const char *name,
                int size, std::set<std::string> &visited) {
  if (!component(theme.c_str()) || !visited.insert(theme).second || visited.size() > 32) return {};
  std::vector<std::string> parents;
  fs::path best;
  long best_distance = LONG_MAX;
  for (const auto &root : roots) {
    g_autoptr(GKeyFile) key = g_key_file_new();
    g_key_file_set_list_separator(key, ',');
    if (!g_key_file_load_from_file(key, (root/theme/"index.theme").c_str(), G_KEY_FILE_NONE, nullptr)) continue;
    g_auto(GStrv) dirs = g_key_file_get_string_list(key, "Icon Theme", "Directories", nullptr, nullptr);
    for (char **d = dirs; d && *d; ++d) {
      fs::path sub(*d);
      if (sub.is_absolute() || std::find(sub.begin(), sub.end(), "..") != sub.end()) continue;
      int nominal = g_key_file_get_integer(key, *d, "Size", nullptr);
      const int scale = std::max(1, g_key_file_get_integer(key, *d, "Scale", nullptr));
      int low = nominal, high = nominal;
      g_autofree char *kind = g_key_file_get_string(key, *d, "Type", nullptr);
      if (!g_strcmp0(kind, "Scalable")) {
        low = g_key_file_get_integer(key, *d, "MinSize", nullptr);
        high = g_key_file_get_integer(key, *d, "MaxSize", nullptr);
        if (!low) low = nominal;
        if (!high) high = nominal;
      } else if (g_strcmp0(kind, "Fixed")) {
        int threshold = g_key_file_has_key(key, *d, "Threshold", nullptr)
            ? g_key_file_get_integer(key, *d, "Threshold", nullptr) : 2;
        low -= threshold;
        high += threshold;
      }
      const long distance = std::max({0L, long(low)*scale-size, size-long(high)*scale});
      if (distance >= best_distance) continue;
      for (auto &base : roots) for (const char *extension : {".png", ".svg", ".xpm"}) {
        const auto path = base/theme/sub/(std::string(name)+extension);
        if (!g_file_test(path.c_str(), G_FILE_TEST_IS_REGULAR)) continue;
        best = path;
        best_distance = distance;
        if (!distance) return best;
        break;
      }
    }
    g_auto(GStrv) inherited = g_key_file_get_string_list(key, "Icon Theme", "Inherits", nullptr, nullptr);
    for (auto **p = inherited; p && *p; ++p) parents.emplace_back(*p);
    break;
  }
  if (!best.empty()) return best;
  for (const auto &parent : parents) {
    auto found = lookup(roots, parent, name, size, visited);
    if (!found.empty()) return found;
  }
  return {};
}
}

ImagePreview mime_icon(const char *type, int size) {
  if (!type || !*type) return {};
  g_autoptr(GIcon) icon = g_content_type_get_icon(type);
  if (!G_IS_THEMED_ICON(icon)) return {};
  std::vector<fs::path> roots{fs::path(g_get_home_dir())/".icons", fs::path(g_get_user_data_dir())/"icons"};
  for (auto d = g_get_system_data_dirs(); *d; ++d) roots.push_back(fs::path(*d)/"icons");
  const auto theme = selected_theme();
  for (auto n = g_themed_icon_get_names(G_THEMED_ICON(icon)); *n; ++n) {
    if (!component(*n)) continue;
    std::set<std::string> visited;
    auto path = lookup(roots, theme, *n, size, visited);
    if (path.empty()) path = lookup(roots, "hicolor", *n, size, visited);
    if (!path.empty()) {
      auto preview = load_preview(path.c_str());
      ImagePreview image;
      if (preview.kind == Kind::image && make_image_preview(preview.image.width, preview.image.height,
          preview.image.rgba, size, size, &image)) return image;
    }
  }
  return {};
}

namespace {
struct Metadata { const char *uri, *mtime, *size, *nsec; };

bool valid_header(FILE *file, const Metadata &expected) {
  png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
  if (!png) return false;
  png_infop info = png_create_info_struct(png);
  if (!info || setjmp(png_jmpbuf(png))) {
    png_destroy_read_struct(&png, &info, nullptr);
    return false;
  }
  png_set_user_limits(png, 128, 128);
  png_set_chunk_malloc_max(png, 262144);
  png_init_io(png, file);
  png_read_info(png, info);
  // Other producers may place text chunks after the image data.
  const int passes = png_set_interlace_handling(png);
  png_read_update_info(png, info);
  const auto height = png_get_image_height(png, info);
  for (int pass = 0; pass < passes; ++pass)
    for (png_uint_32 row = 0; row < height; ++row) png_read_row(png, nullptr, nullptr);
  png_read_end(png, info);
  png_textp fields = nullptr;
  const int count = png_get_text(png, info, &fields, nullptr);
  const char *uri = nullptr, *mtime = nullptr, *size = nullptr, *nsec = nullptr;
  for (int i = 0; i < count; ++i) {
    if (!strcmp(fields[i].key, "Thumb::URI")) uri = fields[i].text;
    if (!strcmp(fields[i].key, "Thumb::MTime")) mtime = fields[i].text;
    if (!strcmp(fields[i].key, "Thumb::Size")) size = fields[i].text;
    if (!strcmp(fields[i].key, "Plainroot::MTimeNS")) nsec = fields[i].text;
  }
  const bool valid = !g_strcmp0(uri, expected.uri) && !g_strcmp0(mtime, expected.mtime) &&
      (!size || !strcmp(size, expected.size)) && (!nsec || !strcmp(nsec, expected.nsec));
  png_destroy_read_struct(&png, &info, nullptr);
  return valid;
}

bool write_png(FILE *file, const ImagePreview &image, const Metadata &meta) {
  png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
  if (!png) return false;
  png_infop info = png_create_info_struct(png);
  if (!info || setjmp(png_jmpbuf(png))) {
    png_destroy_write_struct(&png, &info);
    return false;
  }
  png_init_io(png, file);
  png_set_IHDR(png, info, image.width, image.height, 8, PNG_COLOR_TYPE_RGBA, PNG_INTERLACE_NONE,
               PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
  png_text fields[4]{};
  const char *keys[] = {"Thumb::URI", "Thumb::MTime", "Thumb::Size", "Plainroot::MTimeNS"};
  const char *values[] = {meta.uri, meta.mtime, meta.size, meta.nsec};
  for (unsigned i = 0; i < 4; ++i) {
    fields[i].compression = PNG_TEXT_COMPRESSION_NONE;
    fields[i].key = const_cast<char *>(keys[i]);
    fields[i].text = const_cast<char *>(values[i]);
  }
  png_set_text(png, info, fields, 4);
  png_write_info(png, info);
  for (unsigned y = 0; y < image.height; ++y)
    png_write_row(png, image.rgba.data() + size_t(y) * image.width * 4);
  png_write_end(png, info);
  png_destroy_write_struct(&png, &info);
  return true;
}
}

ImagePreview thumbnail(const char *path) {
  struct stat before{};
  if (lstat(path, &before) || !S_ISREG(before.st_mode) || before.st_size > 16*1024*1024 ||
      access(path, R_OK)) return {};
  const fs::path root = fs::path(g_get_user_cache_dir())/"thumbnails";
  auto relative = fs::path(path).lexically_normal().lexically_relative(root);
  if (!relative.empty() && *relative.begin() != "..") return {};
  g_autoptr(GFile) file = g_file_new_for_path(path);
  g_autofree char *uri = g_file_get_uri(file);
  g_autofree char *hash = g_compute_checksum_for_string(G_CHECKSUM_MD5, uri, -1);
  auto dir = root/"normal";
  auto cache = dir/(std::string(hash)+".png");
  auto mtime = std::to_string(before.st_mtime), size = std::to_string(before.st_size);
  auto nsec = std::to_string(before.st_mtim.tv_nsec);
  struct stat cached{};
  if (!lstat(cache.c_str(), &cached) && S_ISREG(cached.st_mode) && cached.st_size < 256*1024) {
    FILE *file = fopen(cache.c_str(), "rb");
    if (file) {
      const bool valid = valid_header(file, {uri, mtime.c_str(), size.c_str(), nsec.c_str()});
      fclose(file);
      if (valid) {
        auto cached_image = load_preview(cache.c_str());
        if (cached_image.kind == Kind::image) return std::move(cached_image.image);
      }
    }
  }
  auto preview = load_preview(path);
  if (preview.kind != Kind::image) return {};
  ImagePreview scaled;
  if (!make_image_preview(preview.image.width, preview.image.height, preview.image.rgba, 128, 128, &scaled))
    return {};
  struct stat after{};
  if (stat(path, &after) || before.st_ino != after.st_ino || before.st_dev != after.st_dev ||
      before.st_size != after.st_size || before.st_mtime != after.st_mtime ||
      before.st_mtim.tv_nsec != after.st_mtim.tv_nsec) return {};
  if (g_mkdir_with_parents(dir.c_str(), 0700) == 0) {
    auto temp = (dir/".plainroot-XXXXXX").string();
    const int fd = g_mkstemp(temp.data());
    if (fd >= 0) {
      FILE *out = fdopen(fd, "wb");
      if (out) {
        bool ok = write_png(out, scaled, {uri, mtime.c_str(), size.c_str(), nsec.c_str()});
        if (!fclose(out) && ok) g_rename(temp.c_str(), cache.c_str());
      } else close(fd);
      g_unlink(temp.c_str());
    }
  }
  return scaled;
}
}
