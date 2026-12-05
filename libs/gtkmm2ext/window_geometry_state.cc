/*
 * Copyright (C) 2026 xris1658 <chris1658@foxmail.com>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#include "gtkmm2ext/window_geometry_state.h"

#if defined(_WIN32)
#include <windows.h>
#include <win32/ydk/gdkwin32.h>
#elif defined(__APPLE__)
#elif defined(__linux__)
#endif

#if defined(_WIN32)
static_assert(sizeof(LONG) == sizeof(int32_t)  && std::is_signed_v<LONG>);
#endif

namespace Gtkmm2ext {
void get_geometry_state(Gtk::Window& window, XMLNode& node)
{
#if defined(_WIN32)
	Glib::RefPtr<Gdk::Window> gdk_window = window.get_window();
	HWND hwnd = gdk_win32_window_get_impl_hwnd(gdk_window->gobj());
	WINDOWPLACEMENT window_placement;
	window_placement.length = sizeof(window_placement);
	GetWindowPlacement(hwnd, &window_placement);
	node.set_property("normal-left",   static_cast<int32_t>(window_placement.rcNormalPosition.left));
	node.set_property("normal-top",    static_cast<int32_t>(window_placement.rcNormalPosition.top));
	node.set_property("normal-right",  static_cast<int32_t>(window_placement.rcNormalPosition.right));
	node.set_property("normal-bottom", static_cast<int32_t>(window_placement.rcNormalPosition.bottom));
	auto state = gdk_window->get_state();
	bool maximized;
	if (state & Gdk::WindowState::WINDOW_STATE_FULLSCREEN) {
		maximized = (state & Gdk::WindowState::WINDOW_STATE_MAXIMIZED);
	} else {
		/* `Gdk::WindowState::WINDOW_STATE_ICONIFIED` overrides other states,
		 * that is to say, `GdkWindow::get_state()` on a minimized window
		 * only returns `WINDOW_STATE_ICONIFIED`. Since we're not remembering
		 * the iconified state, we have to check if the window was maximized
		 * before it is minimized.
		 */
		maximized = window_placement.showCmd == SW_SHOWMAXIMIZED || (
			window_placement.showCmd == SW_SHOWMINIMIZED &&
			(window_placement.flags & WPF_RESTORETOMAXIMIZED)
		);
	}
	node.set_property("maximized",     maximized);
#elif defined(__APPLE__)
#elif defined(__linux__)
	// Moved from ardour_ui_ed.cc (see 346123e619dc)
	gint mx, my, mw, mh;
	window.get_position (mx, my);
	window.get_size (mw, mh);
	node.set_property ("x", mx);
	node.set_property ("y", my);
	node.set_property ("w", mw);
	node.set_property ("h", mh);
#endif
}

void set_geometry_state(Gtk::Window& window, const XMLNode& node)
{
#if defined(_WIN32)
	Glib::RefPtr<Gdk::Window> gdk_window = window.get_window();
	HWND hwnd = gdk_win32_window_get_impl_hwnd(gdk_window->gobj());
	WINDOWPLACEMENT window_placement;
	window_placement.length = sizeof(window_placement);
	node.get_property("normal-left",   reinterpret_cast<int32_t&>(window_placement.rcNormalPosition.left));
	node.get_property("normal-top",    reinterpret_cast<int32_t&>(window_placement.rcNormalPosition.top));
	node.get_property("normal-right",  reinterpret_cast<int32_t&>(window_placement.rcNormalPosition.right));
	node.get_property("normal-bottom", reinterpret_cast<int32_t&>(window_placement.rcNormalPosition.bottom));
	window_placement.ptMaxPosition.x = -1;
	window_placement.ptMaxPosition.y = -1;
	window_placement.ptMinPosition.x = -1;
	window_placement.ptMinPosition.y = -1;
	bool maximized = false;
	node.get_property("maximized",     maximized);
	if (maximized) {
		window_placement.showCmd = SW_SHOWMAXIMIZED;
	} else {
		window_placement.showCmd = SW_SHOWNORMAL;
	}
	window.show ();
	SetWindowPlacement(hwnd, &window_placement);
#elif defined(__APPLE__)
#elif defined(__linux__)
	int32_t x = -1;
	int32_t y = -1;
	int32_t w = -1;
	int32_t h = -1;
	node.get_property("x", x);
	node.get_property("y", y);
	node.get_property("w", w);
	node.get_property("h", h);
	if (x >= 0 && y >= 0 && w >= 0 && h >= 0) {
		window.set_position (Gtk::WIN_POS_NONE);
	}

	if (x >= 0 && y >= 0) {
		window.move (x, y);
	}

	if (w > 0 && h > 0) {
		window.set_default_size (w, h);
	}
	window.show ();
#endif
}
}
