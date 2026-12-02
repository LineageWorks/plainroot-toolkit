#!/usr/bin/env bash
set -euo pipefail

if [[ ${1:-} != --private-session ]]; then
  if [[ $# != 1 || ! -x "$1" ]]; then
    printf 'Usage: %s /path/to/plainroot-toolkit-showcase\n' "$0" >&2
    exit 2
  fi
  showcase=$(realpath -- "$1")
  run_dir=$(mktemp -d "${TMPDIR:-/tmp}/plainroot-atspi.XXXXXX")
  trap 'rm -rf -- "$run_dir"' EXIT
  export XDG_RUNTIME_DIR="$run_dir/run" XDG_CONFIG_HOME="$run_dir/config"
  export XDG_CACHE_HOME="$run_dir/cache" XDG_DATA_HOME="$run_dir/data"
  export XDG_STATE_HOME="$run_dir/state" GSETTINGS_BACKEND=memory
  export ATSPI_DBUS_IMPLEMENTATION=dbus-daemon NO_AT_BRIDGE=0
  export WAYLAND_DISPLAY=plainroot-atspi-test
  unset AT_SPI_BUS_ADDRESS DBUS_SESSION_BUS_ADDRESS WAYLAND_SOCKET DISPLAY
  install -dm700 "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME" "$XDG_CACHE_HOME" \
    "$XDG_DATA_HOME" "$XDG_STATE_HOME"
  if ! timeout 30s dbus-run-session -- "$BASH" "$0" --private-session "$run_dir" "$showcase"; then
    cat "$run_dir"/{weston,showcase}.log >&2
    exit 1
  fi
  exit 0
fi

run_dir=$2
showcase=$3
ulimit -c 0
"${WESTON:-weston}" --backend=headless --renderer=gl --shell=kiosk --socket="$WAYLAND_DISPLAY" \
  >"$run_dir/weston.log" 2>&1 &
compositor=$!
client=
trap 'if [[ -n "$client" ]]; then kill "$client" 2>/dev/null || true; fi
      kill "$compositor" 2>/dev/null || true' EXIT
for ((attempt=0; attempt<60; attempt++)); do
  [[ -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ]] && break
  kill -0 "$compositor"
  sleep 0.05
done
[[ -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ]]

set_enabled() {
  gdbus call --timeout 2 --session --dest org.a11y.Bus --object-path /org/a11y/bus \
    --method org.freedesktop.DBus.Properties.Set org.a11y.Status IsEnabled "<$1>" >/dev/null
}

get_bus_address() {
  address=$(gdbus call --timeout 2 --session --dest org.a11y.Bus --object-path /org/a11y/bus \
    --method org.a11y.Bus.GetAddress | cut -d"'" -f2)
  [[ "$address" == "unix:path=$XDG_RUNTIME_DIR/"* ]]
}

children() {
  gdbus call --timeout 1 --address "$address" --dest "$1" --object-path /org/a11y/atspi/accessible/root \
    --method org.a11y.atspi.Accessible.GetChildren
}

expect_window() {
  local expected=$1 tree registry_children
  for ((attempt=0; attempt<60; attempt++)); do
    kill -0 "$client"
    registry_children=$(children org.a11y.atspi.Registry 2>/dev/null || true)
    client_name=$(cut -d"'" -f2 <<<"$registry_children")
    if [[ "$client_name" == :* ]]; then
      tree=$(children "$client_name" 2>/dev/null || true)
      if [[ "$expected" == visible && "$tree" == *"'/org/a11y/atspi/accessible/"* ]] ||
        [[ "$expected" == hidden && "$tree" == '(@a(so) [],)' ]]; then
        return
      fi
    fi
    sleep 0.05
  done
  printf 'Expected a %s accessible window, got %s\n' "$expected" "${tree:-no reply}" >&2
  return 1
}

set_enabled true
get_bus_address
"$showcase" >"$run_dir/showcase.log" 2>&1 &
client=$!
expect_window visible
set_enabled false
expect_window hidden
set_enabled true
expect_window visible
set_enabled false
expect_window hidden

owner=$(gdbus call --timeout 2 --session --dest org.freedesktop.DBus \
  --object-path /org/freedesktop/DBus --method org.freedesktop.DBus.GetConnectionUnixProcessID \
  org.a11y.Bus | cut -d' ' -f2 | tr -dc 0-9)
[[ "$(readlink /proc/"$owner"/exe)" == */at-spi-bus-launcher ]]
tr '\0' '\n' </proc/"$owner"/environ | grep -Fxq "DBUS_SESSION_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS"
kill "$owner"
for ((attempt=0; attempt<60; attempt++)); do
  owned=$(gdbus call --timeout 2 --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus \
    --method org.freedesktop.DBus.NameHasOwner org.a11y.Bus)
  [[ "$owned" == '(false,)' ]] && break
  sleep 0.05
done
[[ "$owned" == '(false,)' ]]
kill -0 "$client"
set_enabled true
get_bus_address
expect_window visible
printf 'The same Showcase process republished its window after the AT-SPI service restarted.\n'
