#include "file_preview/preview_data.hpp"
#include <cstdlib>
#include <glib.h>
#include <iostream>
#include <cstdio>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
using namespace plainroot::toolkit::file_preview;

#define CHECK(expression) do { \
  if (!(expression)) { \
    std::cerr << "Check failed at line " << __LINE__ << ": " #expression << "\n"; \
    std::abort(); \
  } \
} while (false)

int main(int argc, char **argv) {
  char dir[] = "/tmp/plainroot-preview-XXXXXX";
  CHECK(mkdtemp(dir));
  const std::string base(dir);
  auto put = [&](const char* name, const std::string& content) {
    std::string path = base + "/" + name;
    FILE* f = fopen(path.c_str(), "wb");
    CHECK(f && fwrite(content.data(), 1, content.size(), f) == content.size());
    CHECK(fclose(f) == 0);
    return path;
  };
  auto text = put("note.txt", "\xef\xbb\xbfhello\n");
  auto p = load_preview(text.c_str());
  CHECK(p.kind == Kind::text && p.text == "hello\n" && !p.truncated);
  auto code = put("sample.cpp", "int main(int argc, char **argv) {}\n");
  CHECK(load_preview(code.c_str()).kind == Kind::code);
  auto md = put("sample.md", "# heading\n");
  CHECK(load_preview(md.c_str()).kind == Kind::markdown);
  auto binary = put("misleading.cpp", std::string("hello\0world", 11));
  p = load_preview(binary.c_str());
  CHECK(p.kind == Kind::binary && !p.type_description.empty());
  auto invalid = put("invalid.txt", "\xff");
  CHECK(load_preview(invalid.c_str()).kind == Kind::binary);
  auto partial = put("partial.txt", std::string(16383, 'a') + "\xe2\x82\xac");
  p = load_preview(partial.c_str());
  CHECK(p.kind == Kind::text && p.truncated && p.text.size() == 16383);
  std::string many;
  for (int i = 0; i < 161; ++i) many += "line\n";
  auto lines = put("lines.txt", many);
  p = load_preview(lines.c_str());
  CHECK(p.kind == Kind::text && p.truncated && p.text.size() == 160 * 5);
  auto image = put("extensionless", std::string("P6\n1 1\n255\n") + std::string("\xff\0\0", 3));
  p = load_preview(image.c_str());
  CHECK(p.kind == Kind::image && p.image.width == 1 && p.image.height == 1);
  auto svg = put("image.svg", "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"2\" height=\"2\"><rect width=\"2\" height=\"2\"/></svg>");
  CHECK(load_preview(svg.c_str()).kind == Kind::image);
  auto svg_no_ext = put("vector", "<?xml version=\"1.0\"?><svg xmlns=\"http://www.w3.org/2000/svg\" width=\"2\" height=\"2\"/>");
  CHECK(load_preview(svg_no_ext.c_str()).kind == Kind::image);
  auto pdf = put("misleading.txt", "%PDF-1.7\n1 0 obj\n");
  CHECK(load_preview(pdf.c_str()).kind == Kind::binary);
  auto controls = put("controls.txt", "ABC\x01\x02");
  CHECK(load_preview(controls.c_str()).kind == Kind::binary);
  auto fifo = base + "/fifo";
  CHECK(mkfifo(fifo.c_str(), 0600) == 0);
  CHECK(load_preview(fifo.c_str()).kind == Kind::unavailable);
  CHECK(load_preview(base.c_str()).kind == Kind::unavailable);
  CHECK(load_preview((base + "/missing").c_str()).kind == Kind::unavailable);
  if (argc > 1) {
    const auto video = base + "/clip.mp4";
    const char *args[] = {argv[1], "-v", "error", "-f", "lavfi", "-i",
                         "color=c=red:s=320x180:r=4:d=1", "-c:v", "mpeg4",
                         video.c_str(), nullptr};
    int status = 0;
    CHECK(g_spawn_sync(nullptr, const_cast<char **>(args), nullptr, G_SPAWN_DEFAULT,
                       nullptr, nullptr, nullptr, nullptr, &status, nullptr));
    CHECK(g_spawn_check_wait_status(status, nullptr));
    p = load_preview(video.c_str());
    CHECK(p.kind == Kind::image && p.image.width == 256 && p.image.height == 144);
    CHECK(p.image.rgba[0] > 200 && p.image.rgba[1] < 40 && p.image.rgba[2] < 40);
    CHECK(unlink(video.c_str()) == 0);
  }
  for (const auto& path : {text, code, md, binary, invalid, partial, lines, image, svg, svg_no_ext, pdf, controls, fifo}) CHECK(unlink(path.c_str()) == 0);
  CHECK(rmdir(base.c_str()) == 0);
}
