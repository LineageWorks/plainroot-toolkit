/* SPDX-License-Identifier: LGPL-3.0-or-later */
#pragma once
struct plainroot_toolkit_window;
namespace plainroot::toolkit {
void sync_accessible_window(plainroot_toolkit_window *window);
void forget_accessible_window(plainroot_toolkit_window *window);
}
