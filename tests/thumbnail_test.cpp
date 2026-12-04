#include "file_preview/thumbnail.hpp"
#include <glib/gstdio.h>
#include <png.h>
#include <gio/gio.h>
#include <filesystem>
#include <cassert>
#include <fstream>

int main() {
  using namespace plainroot::toolkit::file_preview;
  namespace fs = std::filesystem;
  g_autofree char *temp = g_dir_make_tmp("plainroot-tile-XXXXXX", nullptr);
  assert(temp);
  const fs::path root(temp);
  g_setenv("XDG_CACHE_HOME", temp, true);
  g_setenv("XDG_DATA_HOME", temp, true);
  g_setenv("XDG_CONFIG_HOME", temp, true);
  fs::path input = root/"image with spaces.png";
  auto save = [&](bool green) {
    png_image img{};
    img.version = PNG_IMAGE_VERSION;
    img.width = img.height = 1;
    img.format = PNG_FORMAT_RGBA;
    unsigned char rgba[4]{static_cast<unsigned char>(green ? 0 : 255), static_cast<unsigned char>(green ? 255 : 0), 0, 255};
    assert(png_image_write_to_file(&img, input.c_str(), false, rgba, 0, nullptr));
  };
  save(false);
  auto first = thumbnail(input.c_str());
  assert(!first.rgba.empty() && first.rgba[0] == 255);
  g_autoptr(GFile) file = g_file_new_for_path(input.c_str());
  g_autofree char *uri = g_file_get_uri(file);
  g_autofree char *hash = g_compute_checksum_for_string(G_CHECKSUM_MD5, uri, -1);
  auto cache = root/"thumbnails/normal"/(std::string(hash)+".png");
  assert(fs::is_regular_file(cache));
  auto before = fs::last_write_time(cache);
  auto cached = thumbnail(input.c_str());
  assert(!cached.rgba.empty() && fs::last_write_time(cache) == before);
  save(true);
  fs::last_write_time(input, fs::last_write_time(input) + std::chrono::seconds(2));
  auto changed = thumbnail(input.c_str());
  assert(!changed.rgba.empty() && changed.rgba[1] == 255);
  auto recursive = thumbnail(cache.c_str());
  assert(recursive.rgba.empty());
  fs::create_directories(root/"gtk-3.0");
  std::ofstream(root/"gtk-3.0/settings.ini") << "[Settings]\ngtk-icon-theme-name=Fixture\n";
  auto theme = root/"icons/Fixture";
  fs::create_directories(theme/"48x48/mimetypes");
  std::ofstream(theme/"index.theme") << "[Icon Theme]\nName=Fixture\nDirectories=48x48/mimetypes\n"
      "[48x48/mimetypes]\nSize=48\nType=Fixed\n";
  fs::copy(input, theme/"48x48/mimetypes/text-plain.png");
  auto icon = mime_icon("text/plain", 48);
  assert(!icon.rgba.empty() && icon.rgba[1] == 255);
  fs::remove_all(root);
}
