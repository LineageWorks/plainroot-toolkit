#include "internal.hpp"

#include <plainroot/settings/client.h>

#include <utility>
#include <cstdio>
#include <functional>

namespace {

struct Context {
  unsigned updates = 0;
  bool reject = false;
  plainroot_ui_context *handle() {
    return reinterpret_cast<plainroot_ui_context *>(this);
  }
};

bool fail_id = false;
bool fail_scheme = false;
std::function<void()> on_update;
bool check(bool ok, const char *message) {
  if (!ok) std::fprintf(stderr, "%s\n", message);
  return ok;
}

} // namespace

plainroot_toolkit_application::~plainroot_toolkit_application() = default;
plainroot_toolkit_window::~plainroot_toolkit_window() = default;

namespace plainroot::toolkit {
bool on_owner_thread(const plainroot_toolkit_application *application) {
  return application != nullptr && application->owner_thread == std::this_thread::get_id();
}
void set_error(char *buffer, size_t size, const char *message) {
  if (buffer && size) std::snprintf(buffer, size, "%s", message);
}
} // namespace plainroot::toolkit

extern "C" plainroot_ui_result_v1 plainroot_ui_context_set_theme_v5(
    plainroot_ui_context *context, const plainroot_ui_theme_v5 *) {
  const auto callback = std::exchange(on_update, {});
  if (callback) callback();
  auto *test = reinterpret_cast<Context *>(context);
  ++test->updates;
  return test->reject ? PLAINROOT_UI_RESULT_INVALID_ARGUMENT : PLAINROOT_UI_RESULT_OK;
}

extern "C" plainroot_settings_result_v1 plainroot_settings_client_get_active_theme_v1(
    plainroot_settings_client *, char *value, size_t size, char *, size_t) {
  if (fail_id || !size) return PLAINROOT_SETTINGS_RESULT_BUS_ERROR;
  value[0] = '\0';
  return PLAINROOT_SETTINGS_RESULT_OK;
}

extern "C" plainroot_settings_result_v1 plainroot_settings_client_get_color_scheme_v1(
    plainroot_settings_client *, char *value, size_t size, char *, size_t) {
  if (fail_scheme || !size) return PLAINROOT_SETTINGS_RESULT_BUS_ERROR;
  value[0] = '\0';
  return PLAINROOT_SETTINGS_RESULT_OK;
}

int main() {
  plainroot_toolkit_application app{};
  app.owner_thread = std::this_thread::get_id();
  app.settings_client = reinterpret_cast<plainroot_settings_client *>(&app);
  const auto select = [&] {
    return plainroot_toolkit_application_set_theme_selection_v1(
        &app, "", PLAINROOT_TOOLKIT_THEME_VARIANT_LIGHT, nullptr, 0) ==
        PLAINROOT_TOOLKIT_RESULT_OK;
  };
  const auto follow = [&](Context &ctx) {
    return plainroot_toolkit_application_follow_active_theme_v1(
        &app, ctx.handle(), nullptr, 0);
  };
  const auto unfollow = [&](Context &ctx) {
    return plainroot_toolkit_application_unfollow_active_theme_v1(&app, ctx.handle());
  };
  const auto attach = [&](Context &ctx) {
    auto window = std::make_unique<plainroot_toolkit_window>();
    window->application = &app;
    window->ui_context = ctx.handle();
    app.windows.push_back(std::move(window));
    plainroot::toolkit::sync_window_theme(*app.windows.back());
  };

  Context retired;
  fail_id = true;
  if (!check(follow(retired) == PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR,
             "propagates a failed active-theme lookup")) return 1;
  fail_id = false;
  fail_scheme = true;
  if (!check(follow(retired) == PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR,
             "propagates a failed color-scheme lookup")) return 1;
  fail_scheme = false;
  Context shared;
  attach(shared);
  attach(shared);
  shared.updates = 0;
  if (!check(select() && !retired.updates && shared.updates == 1,
             "updates a shared borrowed context once and discards failed follows")) return 1;
  app.windows.erase(app.windows.begin());
  if (!check(select() && shared.updates == 2,
             "another live window retains automatic tracking")) return 1;
  app.windows.front()->closed = true;
  if (!check(select() && shared.updates == 2,
             "deferred window destruction releases automatic tracking immediately")) return 1;
  app.windows.clear();

  attach(shared);
  if (!check(follow(shared) == PLAINROOT_TOOLKIT_RESULT_OK &&
             follow(shared) == PLAINROOT_TOOLKIT_RESULT_OK &&
             unfollow(shared) == PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT,
             "explicit follow is idempotent and attached windows guard unfollow")) return 1;
  app.windows.clear();
  Context other;
  if (!check(follow(other) == PLAINROOT_TOOLKIT_RESULT_OK,
             "registers a second explicit follower")) return 1;
  const auto before_shared = shared.updates;
  const auto before_other = other.updates;
  on_update = [&] { unfollow(other); };
  if (!check(select() && shared.updates == before_shared + 1 &&
             other.updates == before_other,
             "a window-independent registration survives teardown and reentrant unfollow")) return 1;
  if (!check(unfollow(shared) == PLAINROOT_TOOLKIT_RESULT_OK && select() &&
             shared.updates == before_shared + 1, "explicit unfollow releases the final borrow")) return 1;

  app.follows_active_theme = false;
  attach(shared);
  if (!check(select() && shared.updates == before_shared + 1,
             "manual-theme windows are not automatic followers")) return 1;
  Context rejected;
  rejected.reject = true;
  if (!check(follow(rejected) == PLAINROOT_TOOLKIT_RESULT_UI_ERROR &&
             select() && rejected.updates == 1,
             "a rejected snapshot does not retain the candidate")) return 1;
  const auto follow_target = [&](Context &context, const char *id) {
    return plainroot_toolkit_application_follow_theme_target_v1(
        &app, context.handle(), id, nullptr, 0);
  };
  if (!check(follow_target(shared, "org.plainroot.clock") == PLAINROOT_TOOLKIT_RESULT_OK &&
             follow_target(other, "../invalid") == PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT &&
             follow_target(rejected, "org.plainroot.clock") == PLAINROOT_TOOLKIT_RESULT_UI_ERROR &&
             app.theme_targets.size() == 1 && app.theme_targets.at(shared.handle()) == "org.plainroot.clock",
             "a target belongs to one context and failed registrations are discarded")) return 1;
  app.windows.clear();
  if (!check(unfollow(shared) == PLAINROOT_TOOLKIT_RESULT_OK && app.theme_targets.empty(),
             "unfollowing a context releases its theme target")) return 1;
  app.shutting_down = true;
  if (!check(follow(retired) == PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT &&
             unfollow(retired) == PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT && !select(),
             "teardown callbacks cannot acquire a new theme subscription")) return 1;
  return 0;
}
