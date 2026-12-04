#pragma once

#include <gio/gio.h>

namespace plainroot::toolkit::file_actions {
/* Copy local files from a text/uri-list without following symlinks or
 * replacing existing entries. Publish completed copies inside destination. */
bool paste_files(const char *uris, const char *directory, GError **error);
}
