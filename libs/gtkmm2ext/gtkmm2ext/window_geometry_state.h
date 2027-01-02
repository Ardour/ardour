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

#ifndef __gtkmm2ext_window_geometry_state_h__
#define __gtkmm2ext_window_geometry_state_h__

#include <pbd/xml++.h>
#include <glibmm/ustring.h>
#include <ytkmm/window.h>
#include "gtkmm2ext/visibility.h"

namespace Gtkmm2ext {
void LIBGTKMM2EXT_API get_geometry_state (Gtk::Window &window, XMLNode& node);
void LIBGTKMM2EXT_API set_geometry_state (Gtk::Window &window, const XMLNode& node);
}

#endif // __gtkmm2ext_window_geometry_state_h__
