/*
 * Copyright (C) 2009-2011 Carl Hetherington <carl@carlh.net>
 * Copyright (C) 2009-2011 David Robillard <d@drobilla.net>
 * Copyright (C) 2011-2016 Paul Davis <paul@linuxaudiosystems.com>
 * Copyright (C) 2014-2017 Robin Gareus <robin@gareus.org>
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

#include "ardour/route_group.h"

#include "gtkmm2ext/colors.h"
#include "gtkmm2ext/rgb_macros.h"

#include "editor.h"
#include "editor_group_tabs.h"
#include "editor_route_groups.h"
#include "editor_routes.h"
#include "route_time_axis.h"
#include "ui_config.h"
#include "utils.h"

#include "pbd/i18n.h"

using namespace std;
using namespace ARDOUR;
using namespace ARDOUR_UI_UTILS;

EditorGroupTabs::EditorGroupTabs (Editor& e)
	: EditorComponent (e)
{

}

list<GroupTabs::Tab>
EditorGroupTabs::compute_tabs () const
{
	list<Tab> tabs;

	Tab tab;
	tab.from = 0;

	int32_t y = 0;

	for (auto & tv : _editor.track_views) {

		if (tv->marked_for_display() == false) {
			continue;
		}

		std::shared_ptr<RouteGroup> g (tv->route_group ());
		std::shared_ptr<RouteGroup> tab_group (tab.group.lock());
		std::shared_ptr<Route> group_bus;

		if (tab_group) {
			group_bus = tab_group->subgroup_bus().lock();
		}

		if (tab_group && group_bus && (group_bus == tv->stripable())) {
			/* include group bus even though it is not in the group */
		} else {

			if (g != tab_group) {
				/* new group, maybe */
				if (tab_group) {
					/* yes, add a new Tab to the list */
					tab.to = y;
					tabs.push_back (tab);
				}

				tab.from = y;
				tab.group = g;
				if (g) {
					tab.color = group_color (g);
				}
			}
		}

		y += tv->effective_height ();
	}

	if (tab.group.lock()) {
		tab.to = y;
		tabs.push_back (tab);
	}

	return tabs;
}

void
EditorGroupTabs::draw_tab (cairo_t* cr, Tab const & tab)
{
	const double from = tab.from - offset ();
	const double to   = tab.to   - offset ();

	if (from > visible_extent () || to < 0) {
		return;
	}

	double const arc_radius = get_width();
	double r, g, b, a;

	std::shared_ptr<RouteGroup> tab_group (tab.group.lock());

	if (tab_group && tab_group->is_active()) {
		Gtkmm2ext::color_to_rgba (tab.color, r, g, b, a);
	} else if (!tab_group && _dragging_new_tab) {
		Gdk::Color col = ARDOUR_UI_UTILS::round_robin_palette_color (true);
		color_t ct = Gtkmm2ext::gdk_color_to_rgba (col);
		Gtkmm2ext::color_to_rgba (ct, r, g, b, a);
	} else {
		Gtkmm2ext::color_to_rgba (UIConfiguration::instance().color ("inactive group tab"), r, g, b, a);
	}

	a = 1.0;

	cairo_set_source_rgba (cr, r, g, b, a);
	cairo_move_to (cr, 0, from + arc_radius);
	cairo_arc (cr, get_width(), from + arc_radius, arc_radius, M_PI, 3 * M_PI / 2);
	cairo_line_to (cr, get_width(), to);
	cairo_arc (cr, get_width(), to - arc_radius, arc_radius, M_PI / 2, M_PI);
	cairo_line_to (cr, 0, from + arc_radius);
	cairo_fill (cr);

	if (tab_group && (to - from) > arc_radius) {
		int text_width, text_height;

		Glib::RefPtr<Pango::Layout> layout;
		layout = Pango::Layout::create (get_pango_context ());
		layout->set_ellipsize (Pango::ELLIPSIZE_MIDDLE);

		layout->set_text (tab_group->name ());
		layout->set_width ((to - from - arc_radius) * PANGO_SCALE);
		layout->get_pixel_size (text_width, text_height);

		cairo_move_to (cr, (get_width() - text_height) * .5, (text_width + to + from) * .5);

		Gtkmm2ext::Color c = Gtkmm2ext::contrasting_text_color (Gtkmm2ext::rgba_to_color (r, g, b, a));
		Gtkmm2ext::color_to_rgba (c, r, g, b, a);
		cairo_set_source_rgb (cr, r, g, b);

		cairo_save (cr);
		cairo_rotate (cr, M_PI * -.5);
		pango_cairo_show_layout (cr, layout->gobj ());
		cairo_restore (cr);
	}
}

double
EditorGroupTabs::primary_coordinate (double, double y) const
{
	return y + offset ();
}

RouteList
EditorGroupTabs::routes_for_tab (Tab const * t) const
{
	RouteList routes;
	int32_t y = 0;

	for (auto & tv : _editor.track_views) {

		if (tv->marked_for_display() == false) {
			continue;
		}

		RouteTimeAxisView* rtv = dynamic_cast<RouteTimeAxisView*> (tv);
		if (rtv) {

			if (y >= t->to) {
				/* tab finishes before this track starts */
				break;
			}

			double const h = y + tv->effective_height() / 2;

			if (t->from < h && t->to > h) {
				routes.push_back (rtv->route ());
			}
		}

		y += tv->effective_height ();
	}

	return routes;
}


void
EditorGroupTabs::add_menu_items (Gtk::Menu* m, std::shared_ptr<RouteGroup> g)
{
	using namespace Gtk::Menu_Helpers;

	if (g) {
		MenuList& items = m->items ();
		std::weak_ptr<RouteGroup> wg (g);

		items.push_back (MenuElem (_("Fit to Window"), [wg,this]() { std::shared_ptr<RouteGroup> g (wg.lock()); if (g) { _editor.fit_route_group (g); }}));
	}
}

RouteList
EditorGroupTabs::selected_routes () const
{
	RouteList rl;

	for (auto & tv : _editor.get_selection().tracks) {
		RouteTimeAxisView* rtv = dynamic_cast<RouteTimeAxisView*> (tv);
		if (rtv) {
			rl.push_back (rtv->route());
		}
	}

	return rl;
}

StripableList
EditorGroupTabs::selected_stripables () const
{
	StripableList sl;

	for (auto const & tav : _editor.get_selection().tracks) {
		StripableTimeAxisView* rtv = dynamic_cast<StripableTimeAxisView*> (tav);
		if (rtv) {
			sl.push_back (rtv->stripable());
		}
	}

	return sl;
}
