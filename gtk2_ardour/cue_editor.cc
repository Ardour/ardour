/*
 * Copyright (C) 2023 Paul Davis <paul@linuxaudiosystems.com>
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

#include "ytkmm/scrollbar.h"

#include "widgets/ardour_icon.h"
#include "widgets/tooltips.h"

#include "pbd/controllable.h"

#include "ardour/midi_region.h"
#include "ardour/smf_source.h"
#include "ardour/types.h"

#include "canvas/canvas.h"

#include "gtkmm2ext/bindings.h"
#include "gtkmm2ext/utils.h"

#include "ardour_ui.h"
#include "cue_editor.h"
#include "editor_drag.h"
#include "gui_thread.h"
#include "public_editor.h"
#include "timers.h"
#include "ui_config.h"

#include "pbd/i18n.h"

using namespace ARDOUR;
using namespace ArdourWidgets;
using namespace Temporal;

CueEditor::CueEditor (std::string const & name, bool with_transport)
	: EditingContext (name)
	, HistoryOwner (name)
	, _canvas_viewport (horizontal_adjustment, vertical_adjustment)
	, _canvas (*_canvas_viewport.canvas ())
	, overlay_text (nullptr)
	, with_transport_controls (with_transport)
	, length_label (_("Record:"))
	, solo_button (S_("Solo|S"))
	, zoom_in_allocate (false)
	, _recording_length (1, 0, 0)
	, timebar_height (std::max (13., ceil (17. * UIConfiguration::instance().get_ui_scale())))
	, n_timebars (0)
	, data_capture_duration (0)
	, _scroll_drag (false)
	, ruler_shift (0)
{
	_canvas_hscrollbar = manage (new Gtk::HScrollbar (horizontal_adjustment));
	_canvas_hscrollbar->show ();
	_canvas_hscrollbar->signal_button_press_event().connect (sigc::mem_fun (*this, &CueEditor::hscroll_press), false);
	_canvas_hscrollbar->signal_button_release_event().connect (sigc::mem_fun (*this, &CueEditor::hscroll_release), false);

	_canvas.signal_scroll_event().connect (sigc::mem_fun (*this, &CueEditor::canvas_scroll_event));

	horizontal_adjustment.signal_value_changed().connect (sigc::mem_fun (*this, &CueEditor::scrolled));

	_history.Changed.connect (history_connection, invalidator (*this), std::bind (&CueEditor::history_changed, this), gui_context());
}

CueEditor::~CueEditor ()
{
	delete own_bindings;
}

bool
CueEditor::hscroll_press (GdkEventButton* ev)
{
	_scroll_drag = true;
	return false;
}

bool
CueEditor::hscroll_release (GdkEventButton* ev)
{
	_scroll_drag = false;
	return false;
}

void
CueEditor::set_snapped_cursor_position (Temporal::timepos_t const & pos)
{
	EC_LOCAL_TEMPO_SCOPE;

}

std::vector<MidiRegionView*>
CueEditor::filter_to_unique_midi_region_views (RegionSelection const & ms) const
{
	EC_LOCAL_TEMPO_SCOPE;

	std::vector<MidiRegionView*> mrv;
	return mrv;
}

void
CueEditor::get_regionviews_by_id (PBD::ID const id, RegionSelection & regions) const
{
	EC_LOCAL_TEMPO_SCOPE;

}

StripableTimeAxisView*
CueEditor::get_stripable_time_axis_by_id (const PBD::ID& id) const
{
	EC_LOCAL_TEMPO_SCOPE;

	return nullptr;
}

TrackViewList
CueEditor::axis_views_from_routes (std::shared_ptr<ARDOUR::RouteList>) const
{
	EC_LOCAL_TEMPO_SCOPE;

	TrackViewList tvl;
	return tvl;
}

ARDOUR::Location*
CueEditor::find_location_from_marker (ArdourMarker*, bool&) const
{
	EC_LOCAL_TEMPO_SCOPE;

	return nullptr;
}

ArdourMarker*
CueEditor::find_marker_from_location_id (PBD::ID const&, bool) const
{
	EC_LOCAL_TEMPO_SCOPE;

	return nullptr;
}

TempoMarker*
CueEditor::find_marker_for_tempo (Temporal::TempoPoint const &)
{
	EC_LOCAL_TEMPO_SCOPE;

	return nullptr;
}

MeterMarker*
CueEditor::find_marker_for_meter (Temporal::MeterPoint const &)
{
	EC_LOCAL_TEMPO_SCOPE;

	return nullptr;
}

void
CueEditor::redisplay_grid (bool immediate_redraw)
{
	EC_LOCAL_TEMPO_SCOPE;

	update_grid ();
}

Temporal::timecnt_t
CueEditor::get_nudge_distance (Temporal::timepos_t const & pos, Temporal::timecnt_t& next) const
{
	EC_LOCAL_TEMPO_SCOPE;

	return Temporal::timecnt_t (Temporal::AudioTime);
}

void
CueEditor::initialize_region_ui_settings (RegionUISettings& rus)
{
	/* derived classes should set other fields first, then call parent */

	rus.follow_playhead = follow_playhead();
	rus.samples_per_pixel = samples_per_pixel;
	rus.grid_type = grid_type ();
	rus.zoom_focus = zoom_focus();
	rus.mouse_mode = current_mouse_mode();
	rus.x_origin = _leftmost_sample;
	rus.snap_mode = snap_mode ();
	rus.recording_length = _recording_length;

	/* If we're inside an ArdourWindow, get it's geometry */
	Gtk::Widget* toplevel = contents().get_toplevel ();
	ArdourWindow* aw = dynamic_cast<ArdourWindow*> (toplevel);

	if (aw) {
		Glib::RefPtr<Gdk::Window> win (aw->get_window());

		if (win) {
			gint x, y;
			gint wx, wy;
			gint width, height, depth;

			aw->get_window()->get_geometry (x, y, width, height, depth);
			aw->get_window()->get_origin (wx, wy);

			rus.height = height;
			rus.width = width;
			rus.x = wx - x;
			rus.y = wy - y;
		}
	}
}

void
CueEditor::add_region_ui_settings (PBD::ID const & id, RegionUISettings& rus)
{
	auto res (ARDOUR_UI::instance()->region_ui_settings_manager.insert (std::make_pair (id, rus)));

	if (!res.second) {
		/* region (ID) already present, set contents */
		res.first->second = rus;
	}
}

void
CueEditor::begin_selection_op_history ()
{
	EC_LOCAL_TEMPO_SCOPE;

}

void
CueEditor::begin_reversible_selection_op (std::string cmd_name)
{
	EC_LOCAL_TEMPO_SCOPE;

}

void
CueEditor::commit_reversible_selection_op ()
{
	EC_LOCAL_TEMPO_SCOPE;

}

void
CueEditor::abort_reversible_selection_op ()
{
	EC_LOCAL_TEMPO_SCOPE;

}

void
CueEditor::undo_selection_op ()
{
	EC_LOCAL_TEMPO_SCOPE;

}

void
CueEditor::redo_selection_op ()
{
	EC_LOCAL_TEMPO_SCOPE;

}

double
CueEditor::get_y_origin () const
{
	EC_LOCAL_TEMPO_SCOPE;

	return 0.;
}

void
CueEditor::set_zoom_focus (Editing::ZoomFocus zf)
{
	EC_LOCAL_TEMPO_SCOPE;

	using namespace Editing;

	/* We don't allow playhead for zoom focus here */

	if (zf == ZoomFocusPlayhead) {
		return;
	}

	zoom_focus_actions[zf]->set_active (true);
}

void
CueEditor::set_samples_per_pixel (samplecnt_t n)
{
	EC_LOCAL_TEMPO_SCOPE;

	samples_per_pixel = n;
	ZoomChanged(); /* EMIT SIGNAL */
}

samplecnt_t
CueEditor::get_current_zoom () const
{
	EC_LOCAL_TEMPO_SCOPE;

	return samples_per_pixel;
}

void
CueEditor::reposition_and_zoom (samplepos_t pos, double spp)
{
	EC_LOCAL_TEMPO_SCOPE;

	pending_visual_change.add (VisualChange::ZoomLevel);
	pending_visual_change.samples_per_pixel = spp;

	pending_visual_change.add (VisualChange::TimeOrigin);
	pending_visual_change.time_origin = pos;

	ensure_visual_change_idle_handler ();
}

void
CueEditor::step_mouse_mode (bool next)
{
	EC_LOCAL_TEMPO_SCOPE;

}

Gdk::Cursor*
CueEditor::get_canvas_cursor () const
{
	EC_LOCAL_TEMPO_SCOPE;

	return nullptr;
}

void
CueEditor::do_undo (uint32_t n)
{
	EC_LOCAL_TEMPO_SCOPE;

	if (_drags->active ()) {
		_drags->abort ();
	}

	_history.undo (n);
}

void
CueEditor::do_redo (uint32_t n)
{
	EC_LOCAL_TEMPO_SCOPE;

	if (_drags->active ()) {
		_drags->abort ();
	}

	_history.redo (n);
}

void
CueEditor::history_changed ()
{
	EC_LOCAL_TEMPO_SCOPE;

	update_undo_redo_actions (_history);
}

Temporal::timepos_t
CueEditor::_get_preferred_edit_position (Editing::EditIgnoreOption ignore, bool from_context_menu, bool from_outside_canvas)
{
	EC_LOCAL_TEMPO_SCOPE;

	samplepos_t samples;
	bool in_track_canvas = false;

	if (!mouse_sample (samples, in_track_canvas)) {
		return Temporal::timepos_t (0);
	}

	timepos_t where = timepos_t (samples);
	snap_to (where);
	return where;
}

Gtk::Box*
CueEditor::pack_mouse_mode_box ()
{
	Gtk::HBox* mouse_mode_hbox = manage (new Gtk::HBox);
	mouse_mode_hbox->set_spacing (2);
	mouse_mode_hbox->pack_start (mouse_draw_button, false, false);
	mouse_mode_hbox->pack_start (mouse_content_button, false, false);
	mouse_mode_hbox->pack_start (*(manage (new ArdourVSpacer ())), false, false, 3);
	return mouse_mode_hbox;
}

void
CueEditor::build_upper_toolbar ()
{
	EC_LOCAL_TEMPO_SCOPE;

	using namespace Gtk::Menu_Helpers;

	/*
	 * +----------------
	 * | Vbox: toolbox
	 * | +----------------------------------------------------------------------------
	 * | | Hbox: toolbar_outer (border: 6px, spc: 2)
	 * | |
	 * | |                  +---------------------------------------+  +-------------
	 * | | [ PACK OUTER ]   | HBox: toolbar_inner (spc: 2)          |  | Hbox: toolbar_right (spc: 2)
	 * | | [ - play_box ]   |                                       |  | [ Zoom etc ]
	 * | | [ - rec_box  ]   |  +------------------+  [ PACK INNER ] |  |
	 * | | [ - buttons  ]   |  | Hbox: mouse mode |  [ P snap_box ] |  |
	 * | |                  |  | (pianoroll only) |  [ P grid_box ] |  |
	 * | |                  |  |                  |  [ P draw_box ] |  |
	 * | |                  |  +------------------+  [ A   -      ] |  |
	 * | |                  |                                       |  |
	 * | |                  +---------------------------------------+  +-------
	 * | |
	 */

	Gtk::HBox* toolbar_inner = manage (new Gtk::HBox);
	Gtk::HBox* toolbar_outer = manage (new Gtk::HBox);
	Gtk::HBox* toolbar_right = manage (new Gtk::HBox);

	toolbar_outer->set_border_width (6);
	toolbar_outer->set_spacing (2);
	toolbar_inner->set_spacing (2);
	toolbar_right->set_spacing (2);
	grid_box.set_spacing (2);

	Gtk::Box* mouse_mode_box = pack_mouse_mode_box ();

	pack_snap_box ();
	pack_draw_box (false);

	if (mouse_mode_box) {
		toolbar_inner->pack_start (*mouse_mode_box, false, false);
	}

	pack_inner (*toolbar_inner);

	set_tooltip (full_zoom_button, _("Zoom to full clip"));
	set_tooltip (note_mode_button, _("Toggle between drum and regular note drawing"));

	play_button.set_icon (ArdourIcon::TransportPlay);
	play_button.set_name ("transport button");
	play_button.show();

	if (with_transport_controls) {
		loop_button.set_icon (ArdourIcon::TransportLoop);
		loop_button.set_name ("transport button");

		solo_button.set_name ("solo button");

		play_box.set_spacing (2);
		play_box.pack_start (play_button, false, false);
		play_box.pack_start (loop_button, false, false);
		play_box.pack_start (solo_button, false, false, 4);
		loop_button.show();
		solo_button.show();
		play_box.set_no_show_all (true);
		play_box.show ();

		/* compare to TransportControlUI::setup */
		Glib::RefPtr<Gtk::SizeGroup> transport_button_size_group = Gtk::SizeGroup::create (Gtk::SIZE_GROUP_BOTH);
		transport_button_size_group->add_widget (play_button);
		transport_button_size_group->add_widget (loop_button);
		transport_button_size_group->add_widget (solo_button);

#define PX_SCALE(px) std::max((float)px, rintf((float)px * UIConfiguration::instance().get_ui_scale()))
		play_button.set_size_request (PX_SCALE(20), PX_SCALE(20));
#undef PX_SCALE

		set_tooltip (play_button, _("Play this clip from the top"));
		set_tooltip (loop_button, _("Loop the range of this clip"));
		set_tooltip (solo_button, _("Solo the track containing this clip"));

		play_button.signal_button_release_event().connect (sigc::mem_fun (*this, &CueEditor::play_button_press), false);
		solo_button.signal_button_release_event().connect (sigc::mem_fun (*this, &CueEditor::solo_button_press), false);
		loop_button.signal_button_release_event().connect (sigc::mem_fun (*this, &CueEditor::loop_button_press), false);
	} else {
		set_tooltip (play_button, _("Launch selected clip"));
		rec_box.pack_start (play_button, false, false);
		play_button.signal_button_release_event().connect (sigc::mem_fun (*this, &CueEditor::bang_button_press), false);
	}

	rec_enable_button.set_icon (ArdourIcon::RecButton);
	rec_enable_button.set_sensitive (false);
	rec_enable_button.signal_button_release_event().connect (sigc::mem_fun (*this, &CueEditor::rec_button_press), false);
	rec_enable_button.set_name ("record enable button");

	set_tooltip (rec_enable_button, _("Record clip"));
	set_tooltip (length_selector, _("Record length"));

	std::string label;
	std::string noun;

	length_selector.add_menu_elem (MenuElem (_("Until Stopped"), sigc::bind (sigc::mem_fun (*this, &CueEditor::set_recording_length), Temporal::BBT_Offset ())));
	const std::vector<int> b ({ 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 16, 20, 24, 32 });
	for (auto const & n : b) {
		noun = P_("Bar", "Bars", n);
		label = string_compose (X_("%1 %2"), n, noun);
		length_selector.add_menu_elem (MenuElem (label, sigc::bind (sigc::mem_fun (*this, &CueEditor::set_recording_length), Temporal::BBT_Offset (n, 0, 0))));
	}
	length_selector.set_active (_("Until Stopped"));
	Gtkmm2ext::set_size_request_to_display_given_text (length_selector, _("Until Stopped"), 30, 2);

	ArdourVSpacer* rec_spacer = manage (new ArdourVSpacer (0));
	rec_box.set_spacing (2);
	rec_box.pack_start (rec_enable_button, false, false);
	rec_box.pack_start (*rec_spacer, false, false, 6);
	rec_box.pack_start (length_label, false, false);
	rec_box.pack_start (length_selector, false, false);
	rec_enable_button.show();
	length_label.show ();
	length_selector.show ();
	rec_spacer->show ();
	rec_box.set_no_show_all (true);
	/* rec box not shown */

	pack_outer (*toolbar_outer);

	toolbar_outer->pack_start (*(manage (new ArdourScalingSpacer (16, 1))), false, false);
	toolbar_outer->pack_start (*toolbar_inner, false, false);

	build_zoom_focus_menu ();
	zoom_focus_selector.set_text (zoom_focus_strings[(int)zoom_focus()]);

	toolbar_right->pack_start (*(manage (new ArdourScalingSpacer (16, 1))), false, false);
	toolbar_right->pack_start (follow_playhead_button, false, false);
	toolbar_right->pack_start (*(manage (new ArdourVSpacer ())), false, false, 3);
	toolbar_right->pack_start (zoom_in_button, false, false);
	toolbar_right->pack_start (zoom_out_button, false, false);
	toolbar_right->pack_start (full_zoom_button, false, false);
	toolbar_right->pack_start (zoom_focus_selector, false, false);

	toolbar_outer->pack_end (*toolbar_right, false, false);
	_toolbox.pack_start (*toolbar_outer, false, false); // VBox

	_hpacker.pack_start (_toolbox, true, true);

	_contents.add (_hpacker);
	_contents.signal_unmap().connect ([this]()  { get_canvas_viewport()->unmap (); }, false);
	_contents.signal_map().connect ([this]() { get_canvas_viewport()->map (); }, false);
}

void
CueEditor::build_zoom_focus_menu ()
{
	EC_LOCAL_TEMPO_SCOPE;

	using namespace Gtk::Menu_Helpers;
	using namespace Editing;

	zoom_focus_selector.append (zoom_focus_actions[ZoomFocusLeft]);
	zoom_focus_selector.append (zoom_focus_actions[ZoomFocusRight]);
	zoom_focus_selector.append (zoom_focus_actions[ZoomFocusCenter]);
	zoom_focus_selector.append (zoom_focus_actions[ZoomFocusMouse]);
	zoom_focus_selector.set_sizing_texts (zoom_focus_strings);
}

bool
CueEditor::bang_button_press (GdkEventButton* ev)
{
	EC_LOCAL_TEMPO_SCOPE;

	if (!ref.trigger()) {
		return true;
	}

	ref.trigger()->bang ();

	return true;
}

bool
CueEditor::play_button_press (GdkEventButton* ev)
{
	// EC_LOCAL_TEMPO_SCOPE;

	if (_session && _region) {
		_session->request_locate (_region->position().samples(), true, MustRoll);
	}

	return true;
}

bool
CueEditor::loop_button_press (GdkEventButton* ev)
{
	EC_LOCAL_TEMPO_SCOPE;

	if (!_region) {
		return true;
	}

	if (_session->get_play_loop()) {
		_session->request_play_loop (false);
	} else {
		PublicEditor::instance().set_loop_range (_region->position(), _region->end_position(), _("loop region"));
		_session->request_play_loop (true);
	}

	return true;
}

bool
CueEditor::solo_button_press (GdkEventButton* ev)
{
	EC_LOCAL_TEMPO_SCOPE;

	if (!_track) {
		return true;
	}

	_session->set_control (_track->solo_control(), _track->solo_control()->get_value () ? 0 : 1, PBD::Controllable::NoGroup);

	return true;
}

bool
CueEditor::rec_button_press (GdkEventButton* ev)
{
	EC_LOCAL_TEMPO_SCOPE;

	if (ev->button != 1) {
		return false;
	}

	TriggerPtr trigger (ref.trigger());

	if (!trigger) {
		return true;
	}

	if (trigger->armed()) {
		trigger->disarm ();
	} else {
		trigger->arm ();
	}

	return true;
}

void
CueEditor::blink_rec_enable (bool onoff)
{
	EC_LOCAL_TEMPO_SCOPE;

	if (onoff) {
		rec_enable_button.set_active_state (Gtkmm2ext::ExplicitActive);
	} else {
		rec_enable_button.set_active_state (Gtkmm2ext::Off);
	}
}

void
CueEditor::count_in_change (Trigger const * t)
{
	EC_LOCAL_TEMPO_SCOPE;

	/* This is only called if we locate after rec-arming a trigger. The
	 * machinery for the count-in was established when it was armed, here
	 * we are just updating the count.
	 */

	if (!t) {
		return;
	}

	if (t != ref.trigger().get()) {
		return;
	}

	if (!t->armed()) {
		return;
	}

	bool valid;
	Temporal::Beats b = ref.box()->start_time (valid);

	if (valid) {
		count_in_to = b;
	}
}

void
CueEditor::trigger_arm_change ()
{
	EC_LOCAL_TEMPO_SCOPE;

	if (!ref.trigger()) {
		play_button.set_sensitive (false);
		length_selector.set_sensitive (false);
		return;
	}

	if (!ref.trigger()->armed()) {
		end_write ();
		play_button.set_sensitive (true);
		length_selector.set_sensitive (true);
	} else {
		maybe_set_count_in ();
		play_button.set_sensitive (false);
		length_selector.set_sensitive (false);
	}

	setup_record_blink ();
}

void
CueEditor::setup_record_blink ()
{
	rec_blink_connection.disconnect ();

	switch (ref.box()->record_enabled()) {
	case Recording:
		rec_enable_button.set_active_state (Gtkmm2ext::ExplicitActive);
		rec_blink_connection.disconnect ();
		break;
	case Enabled:
		if (!UIConfiguration::instance().get_no_strobe() && ref.trigger()->armed()) {
			rec_blink_connection = Timers::blink_connect (sigc::mem_fun (*this, &CueEditor::blink_rec_enable));
		} else {
			rec_enable_button.set_active_state (Gtkmm2ext::Off);
		}
		break;
	case Disabled:
		rec_enable_button.set_active_state (Gtkmm2ext::Off);
		break;
	}

}

void
CueEditor::rec_enable_change ()
{
	EC_LOCAL_TEMPO_SCOPE;

	if (!ref.box()) {
		return;
	}

	setup_record_blink ();

	switch (ref.box()->record_enabled()) {
	case Recording:
		begin_write ();
		break;
	case Enabled:
		maybe_set_count_in ();
		break;
	case Disabled:
		hide_count_in ();
		break;
	}

}

void
CueEditor::set_recording_length (Temporal::BBT_Offset dur)
{
	EC_LOCAL_TEMPO_SCOPE;

	std::string label;
	std::string noun;
	switch (dur.bars) {
	case 0:
		label = _("Until Stopped");
		break;
	default:
		noun = P_("Bar", "Bars", dur.bars);
		label = string_compose (X_("%1 %2"), dur.bars, noun);
	}

	length_selector.set_active (label);

	if (ref.trigger()) {
		ref.trigger()->set_capture_duration (dur);
	}

	_recording_length = dur;
}

void
CueEditor::scrolled ()
{
	EC_LOCAL_TEMPO_SCOPE;

	pending_visual_change.add (VisualChange::TimeOrigin);
	pending_visual_change.time_origin = horizontal_adjustment.get_value() * samples_per_pixel;
	ensure_visual_change_idle_handler ();
}

bool
CueEditor::canvas_pre_event (GdkEvent* ev)
{
	EC_LOCAL_TEMPO_SCOPE;

	switch (ev->type) {
	case GDK_ENTER_NOTIFY:
	case GDK_LEAVE_NOTIFY:
		if (canvas_enter_leave (&ev->crossing)) {
			return true;
		}
		break;
	default:
		break;
	}

	return false;
}

bool
CueEditor::autoscroll_active () const
{
	EC_LOCAL_TEMPO_SCOPE;

	return autoscroll_connection.connected ();
}

/** @param allow_horiz true to allow horizontal autoscroll, otherwise false.
 *
 *  @param allow_vert true to allow vertical autoscroll, otherwise false.
 *
 */
void
CueEditor::maybe_autoscroll (bool allow_horiz, bool allow_vert, bool from_headers)
{
	EC_LOCAL_TEMPO_SCOPE;

	if (!UIConfiguration::instance().get_autoscroll_editor () || autoscroll_active ()) {
		return;
	}

	allow_vert = autoscroll_vertical_allowed && allow_vert;
	allow_horiz = autoscroll_horizontal_allowed && allow_horiz;

	/* define a rectangular boundary for scrolling. If the mouse moves
	 * outside of this area and/or continue to be outside of this area,
	 * then we will continuously auto-scroll the canvas in the appropriate
	 * direction(s)
	 *
	 * the boundary is defined in coordinates relative to canvas' own
	 * window since that is what we're going to call ::get_pointer() on
	 * during autoscrolling to determine if we're still outside the
	 * boundary or not.
	 */

	ArdourCanvas::Rect scrolling_boundary;
	Gtk::Allocation alloc;

	alloc = get_canvas()->get_allocation ();

	alloc.set_x (0);
	alloc.set_y (0);

	if (allow_vert) {
		/* reduce height by the height of the timebars, which happens
		   to correspond to the position of the data_group.
		*/

		alloc.set_height (alloc.get_height() - data_group->position().y);
		alloc.set_y (alloc.get_y() + data_group->position().y);

		/* now reduce it again so that we start autoscrolling before we
		 * move off the top or bottom of the canvas
		 */

		alloc.set_height (alloc.get_height() - 20);
		alloc.set_y (alloc.get_y() + 10);
	}

	if (allow_horiz && (alloc.get_width() > 20)) {

		manage_possible_header (alloc);

		/* the effective width of the autoscroll boundary so
		   that we start scrolling before we hit the edge.

		   this helps when the window is slammed up against the
		   right edge of the screen, making it hard to scroll
		   effectively.
		*/

		alloc.set_width (alloc.get_width() - 20);
		alloc.set_x (alloc.get_x() + 10);
	}

	scrolling_boundary = ArdourCanvas::Rect (alloc.get_x(), alloc.get_y(), alloc.get_x() + alloc.get_width(), alloc.get_y() + alloc.get_height());

	int x, y;
	Gdk::ModifierType mask;

	get_canvas()->get_window()->get_pointer (x, y, mask);

	if ((allow_horiz && ((x < scrolling_boundary.x0 && _leftmost_sample > 0) || x >= scrolling_boundary.x1)) ||
	    (allow_vert && ((y < scrolling_boundary.y0 && vertical_adjustment.get_value() > 0)|| y >= scrolling_boundary.y1))) {
		start_canvas_autoscroll (allow_horiz, allow_vert, scrolling_boundary);
	}
}

bool
CueEditor::autoscroll_canvas ()
{
	EC_LOCAL_TEMPO_SCOPE;

	using std::max;
	using std::min;
	int x, y;
	Gdk::ModifierType mask;
	sampleoffset_t dx = 0;
	bool no_stop = false;
	Gtk::Window* toplevel = dynamic_cast<Gtk::Window*> (_canvas_viewport.get_toplevel());

	if (!toplevel) {
		return false;
	}

	get_canvas()->get_window()->get_pointer (x, y, mask);

	VisualChange vc;
	bool vertical_motion = false;

	if (autoscroll_horizontal_active) {

		samplepos_t new_sample = _leftmost_sample;

		/* horizontal */

		if (x > autoscroll_boundary.x1) {

			/* bring it back into view */
			dx = x - autoscroll_boundary.x1;
			dx += 10 + (2 * (autoscroll_cnt/2));

			dx = pixel_to_sample (dx);

			dx *= UIConfiguration::instance().get_draggable_playhead_speed();

			if (_leftmost_sample < max_samplepos - dx) {
				new_sample = _leftmost_sample + dx;
			} else {
				new_sample = max_samplepos;
			}

			no_stop = true;

		} else if (x < autoscroll_boundary.x0) {

			dx = autoscroll_boundary.x0 - x;
			dx += 10 + (2 * (autoscroll_cnt/2));

			dx = pixel_to_sample (dx);

			dx *= UIConfiguration::instance().get_draggable_playhead_speed();

			if (_leftmost_sample >= dx) {
				new_sample = _leftmost_sample - dx;
			} else {
				new_sample = 0;
			}

			no_stop = true;
		}

		if (new_sample != _leftmost_sample) {
			vc.time_origin = new_sample;
			vc.add (VisualChange::TimeOrigin);
		}
	}

	if (autoscroll_vertical_active) {

		// const double vertical_pos = vertical_adjustment.get_value();
		const int speed_factor = 10;

		/* vertical */

		if (y < autoscroll_boundary.y0) {

			/* scroll to make higher tracks visible */

			if (autoscroll_cnt && (autoscroll_cnt % speed_factor == 0)) {
				// XXX SCROLL UP
				vertical_motion = true;
			}
			no_stop = true;

		} else if (y > autoscroll_boundary.y1) {

			if (autoscroll_cnt && (autoscroll_cnt % speed_factor == 0)) {
				// XXX SCROLL DOWN
				vertical_motion = true;
			}
			no_stop = true;
		}

	}

	if (vc.pending || vertical_motion) {

		/* change horizontal first */

		if (vc.pending) {
			visual_changer (vc);
		}

		/* now send a motion event to notify anyone who cares
		   that we have moved to a new location (because we scrolled)
		*/

		GdkEventMotion ev;

		ev.type = GDK_MOTION_NOTIFY;
		ev.state = Gdk::BUTTON1_MASK;

		/* the motion handler expects events in canvas coordinate space */

		/* we asked for the mouse position above (::get_pointer()) via
		 * our own top level window (we being the Editor). Convert into
		 * coordinates within the canvas window.
		 */

		int cx;
		int cy;

		//toplevel->translate_coordinates (*get_canvas(), x, y, cx,
		//cy);
		cx = x;
		cy = y;

		/* clamp x and y to remain within the autoscroll boundary,
		 * which is defined in window coordinates
		 */

		x = min (max ((ArdourCanvas::Coord) cx, autoscroll_boundary.x0), autoscroll_boundary.x1);
		y = min (max ((ArdourCanvas::Coord) cy, autoscroll_boundary.y0), autoscroll_boundary.y1);

		/* now convert from Editor window coordinates to canvas
		 * window coordinates
		 */

		ArdourCanvas::Duple d = get_canvas()->window_to_canvas (ArdourCanvas::Duple (cx, cy));
		ev.x = d.x;
		ev.y = d.y;
		ev.state = mask;

		motion_handler (0, (GdkEvent*) &ev, true);

	} else if (no_stop) {

		/* not changing visual state but pointer is outside the scrolling boundary
		 * so we still need to deliver a fake motion event
		 */

		GdkEventMotion ev;

		ev.type = GDK_MOTION_NOTIFY;
		ev.state = Gdk::BUTTON1_MASK;

		/* the motion handler expects events in canvas coordinate space */

		/* first convert from Editor window coordinates to canvas
		 * window coordinates
		 */

		int cx;
		int cy;

		/* clamp x and y to remain within the visible area. except
		 * .. if horizontal scrolling is allowed, always allow us to
		 * move back to zero
		 */

		if (autoscroll_horizontal_active) {
			x = min (max ((ArdourCanvas::Coord) x, 0.0), autoscroll_boundary.x1);
		} else {
			x = min (max ((ArdourCanvas::Coord) x, autoscroll_boundary.x0), autoscroll_boundary.x1);
		}
		y = min (max ((ArdourCanvas::Coord) y, autoscroll_boundary.y0), autoscroll_boundary.y1);

		// toplevel->translate_coordinates (*get_canvas_viewport(), x,
		// y, cx, cy);
		cx = x;
		cy = y;

		ArdourCanvas::Duple d = get_canvas()->window_to_canvas (ArdourCanvas::Duple (cx, cy));
		ev.x = d.x;
		ev.y = d.y;
		ev.state = mask;

		motion_handler (0, (GdkEvent*) &ev, true);

	} else {
		stop_canvas_autoscroll ();
		return false;
	}

	autoscroll_cnt++;

	return true; /* call me again */
}

void
CueEditor::start_canvas_autoscroll (bool allow_horiz, bool allow_vert, const ArdourCanvas::Rect& boundary)
{
	EC_LOCAL_TEMPO_SCOPE;

	if (!_session) {
		return;
	}

	stop_canvas_autoscroll ();

	autoscroll_horizontal_active = allow_horiz;
	autoscroll_vertical_active = allow_vert;
	autoscroll_boundary = boundary;

	/* do the first scroll right now
	*/

	autoscroll_canvas ();

	/* scroll again at very very roughly 30FPS */

	autoscroll_connection = Glib::signal_timeout().connect (sigc::mem_fun (*this, &CueEditor::autoscroll_canvas), 30);
}

void
CueEditor::stop_canvas_autoscroll ()
{
	EC_LOCAL_TEMPO_SCOPE;

	autoscroll_connection.disconnect ();
	autoscroll_cnt = 0;
}

void
CueEditor::visual_changer (const VisualChange& vc)
{
	EC_LOCAL_TEMPO_SCOPE;

	/**
	 * Changed first so the correct horizontal canvas position is calculated in
	 * EditingContext::set_horizontal_position
	 */
	if (vc.pending & VisualChange::ZoomLevel) {
		set_samples_per_pixel (vc.samples_per_pixel);
	}

	if (vc.pending & VisualChange::TimeOrigin) {
		double new_time_origin = sample_to_pixel_unrounded (vc.time_origin);
		set_horizontal_position (new_time_origin);
		update_rulers ();
	}

	if (vc.pending & VisualChange::YOrigin) {
		vertical_adjustment.set_value (vc.y_origin);
	}

	if (vc.pending & VisualChange::ZoomLevel) {
		if (!(vc.pending & VisualChange::TimeOrigin)) {
			update_rulers ();
		}
	} else {
		/* If the canvas is not being zoomed then the canvas items will not change
		 * and cause Item::prepare_for_render to be called so do it here manually.
		 * Not ideal, but I can't think of a better solution atm.
		 */
		get_canvas()->prepare_for_render();
	}

	/* If we are only scrolling vertically there is no need to update these */
	if (vc.pending != VisualChange::YOrigin) {
		// XXX update_fixed_rulers ();
		redisplay_grid (true);
	}
}

void
CueEditor::catch_pending_show_region ()
{
	EC_LOCAL_TEMPO_SCOPE;

	if (_visible_pending_region) {
		std::shared_ptr<Region> r (_visible_pending_region);
		_visible_pending_region.reset ();
		set_region (r);
	}
}

RegionSelection
CueEditor::region_selection()
{
	EC_LOCAL_TEMPO_SCOPE;

	RegionSelection rs;
	/* there is never any region-level selection in a pianoroll */
	return rs;
}

void
CueEditor::mouse_mode_chosen (Editing::MouseMode m)
{
	EC_LOCAL_TEMPO_SCOPE;

	if (!mouse_mode_actions[m]->get_active()) {
		/* this was just the notification that the old mode has been
		 * left. we'll get called again with the new mode active in a
		 * jiffy.
		 */
		old_mouse_mode = m;
		return;
	}

	if (m != Editing::MouseDraw && m != Editing::MouseContent) {
		/* restrict possible mouse modes
		 * XXX: maybe not register all mouse mode radio actions in EditingContext instead ?
		 */
		set_mouse_mode (old_mouse_mode);
		return;
	}

	/* this should generate a new enter event which will
	   trigger the appropriate cursor.
	*/

	if (get_canvas()) {
		get_canvas()->re_enter ();
	}
}

std::pair<Temporal::timepos_t,Temporal::timepos_t>
CueEditor::max_zoom_extent() const
{
	EC_LOCAL_TEMPO_SCOPE;

	if (_region) {
		int ZOOM_LEVEL = 2; /* zoom out to 2x the length of the region, so that we can see the whole region and some context around it */

		Temporal::Beats len;

		if (show_source) {
			len = _region->source()->length().beats() * ZOOM_LEVEL;
			if (len != Temporal::Beats()) {
				return std::make_pair (timepos_t (Temporal::Beats()), timepos_t (len));
			}
		} else {
			len = _region->length().beats() * ZOOM_LEVEL;
			if (len != Temporal::Beats()) {
				return std::make_pair (timepos_t (_region->start().beats()), timepos_t (_region->start().beats() + len));
			}
		}
	}

	// default
	return std::make_pair (Temporal::timepos_t (Temporal::Beats()), Temporal::timepos_t (Temporal::Beats (32, 0)));
}

std::pair<Temporal::timepos_t,Temporal::timepos_t>
CueEditor::get_context_extent() const
{
	EC_LOCAL_TEMPO_SCOPE;

	if (_region) {

		Temporal::Beats len;

		if (show_source) {
			len = _region->source()->length().beats();
			if (len != Temporal::Beats()) {
				return std::make_pair (timepos_t (Temporal::Beats()), timepos_t (len));
			}
		} else {
			len = _region->length().beats();
			if (len != Temporal::Beats()) {
				return std::make_pair (timepos_t (_region->start().beats()), timepos_t (_region->start().beats() + len));
			}
		}
	}

	return std::make_pair (Temporal::timepos_t (Temporal::Beats()), Temporal::timepos_t (Temporal::Beats (32, 0)));
}

void
CueEditor::zoom_to_show (std::pair<Temporal::timepos_t,Temporal::timepos_t> const & z)
{
	EC_LOCAL_TEMPO_SCOPE;

	if (!_track_canvas_width) {
		zoom_in_allocate = true;
		return;
	}

	reposition_and_zoom (z.first.samples(), (samplecnt_t) floor ((max_extents_scale() * ((z.second.samples() - z.first.samples())) / (double) _track_canvas_width)));
}

void
CueEditor::full_zoom_clicked()
{
	EC_LOCAL_TEMPO_SCOPE;

	/* XXXX NEED LOCAL TEMPO MAP */

	std::pair<Temporal::timepos_t,Temporal::timepos_t> dur (get_context_extent());
	samplecnt_t s = dur.second.samples() - dur.first.samples();
	reposition_and_zoom (0,  (s / (double) _visible_canvas_width));
}

void
CueEditor::set_show_source (bool yn)
{
	EC_LOCAL_TEMPO_SCOPE;

	show_source = yn;
}

void
CueEditor::update_solo_display ()
{
	EC_LOCAL_TEMPO_SCOPE;

	std::shared_ptr<SoloControl> sc = _track->solo_control();
	Gtkmm2ext::ActiveState state;

	if (!sc || !sc->can_solo()) {
		state = Gtkmm2ext::Off;
	} else if (sc->self_soloed()) {
		state = Gtkmm2ext::ExplicitActive;
	} else if (sc->soloed_by_others()) {
		state = Gtkmm2ext::ImplicitActive;
	} else {
		state = Gtkmm2ext::Off;
	}
	solo_button.set_active_state (state);
}

void
CueEditor::set_track (std::shared_ptr<Track> t)
{
	EC_LOCAL_TEMPO_SCOPE;

	track_connections.drop_connections ();

	_track = t;
	_track->solo_control()->Changed.connect (track_connections, invalidator (*this), std::bind (&CueEditor::update_solo_display, this), gui_context());
	solo_button.set_sensitive (true);
	update_solo_display ();
}

void
CueEditor::set_trigger (TriggerReference& tref)
{
	EC_LOCAL_TEMPO_SCOPE;

	unset_trigger ();

	ref = tref;

	TriggerPtr trigger (ref.trigger());

	if (!trigger) {
		set_region (nullptr);
		_update_connection = Timers::super_rapid_connect (sigc::mem_fun (*this, &CueEditor::maybe_update));
		play_button.set_sensitive (false);
		return;
	}

	rec_box.show ();
	rec_enable_button.set_sensitive (true);

	idle_update_queued.store (0);

	ref.box()->Captured.connect (trigger_connections, invalidator (*this), std::bind (&CueEditor::data_captured, this, _1), gui_context());
	ref.box()->RecEnableChanged.connect (trigger_connections, invalidator (*this), std::bind (&CueEditor::rec_enable_change, this), gui_context());
	ref.box()->ReCountIn.connect (trigger_connections, invalidator (*this), std::bind (&CueEditor::count_in_change, this, _1), gui_context());
	maybe_set_count_in ();

	Stripable* st = dynamic_cast<Stripable*> (ref.box()->owner());
	assert (st);

	set_track (std::dynamic_pointer_cast<Track> (st->shared_from_this()));

	if (_track) {
		_track->DropReferences.connect (track_connections, invalidator (*this), std::bind (&CueEditor::unset_trigger, this), gui_context());
	}

	trigger->PropertyChanged.connect (trigger_connections, invalidator (*this), std::bind (&CueEditor::trigger_prop_change, this, _1), gui_context());
	trigger->ArmChanged.connect (trigger_connections, invalidator (*this), std::bind (&CueEditor::trigger_arm_change, this), gui_context());
	BBT_Offset dur (trigger->capture_duration());
	_recording_length = dur;
	if (dur != Temporal::BBT_Offset()) {
		const std::vector<int> b ({ 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 16, 20, 24, 32 });
		int n = 1;
		for (auto const & bars : b) {
			if (dur.bars == bars) {
				length_selector.set_active (n);
				break;
			}
			++n;
		}
		/* hmm, what do if not set ? */
	} else {
		length_selector.set_active (0); /* "until stopped" */
	}

	remove_regions ();
	add_region (trigger->the_region (), _track);
	set_region (trigger->the_region ());

	if (trigger->armed()) {
		play_button.set_sensitive (false);
	} else {
		play_button.set_sensitive (true);
	}

	setup_record_blink ();
}

void
CueEditor::unset_trigger ()
{
	ref = TriggerReference ();
	solo_button.set_active_state (Gtkmm2ext::Off);
	solo_button.set_sensitive (false);
	trigger_connections.drop_connections ();
	track_connections.drop_connections ();
	_track.reset ();

	/* Since set_trigger() calls set_region(), we need the symmetry here
	 * that calling unset_trigger() also calls unset_region().
	 */

	unset_region ();
}

void
CueEditor::set_region (std::shared_ptr<Region> r)
{
	unset_region ();

	_region = r;

	if (!_region) {
		_visible_pending_region.reset ();
		return;
	}


	std::shared_ptr<TempoMap> tmap = _region->tempo_map();

	if (tmap) {
		start_local_tempo_map (tmap);
	}

	if (!get_canvas()->is_visible()) {
		/* We can't really handle a region until we have a size, so
		   defer the rest of this until we do.

		   XXX visibility is not a very good proxy for size (though
		   it's not terrible either.
		*/
		_visible_pending_region = r;
		return;
	}

	_visible_pending_region.reset ();

	r->DropReferences.connect (region_connections, invalidator (*this), std::bind (&CueEditor::unset_region, this), gui_context());
	r->PropertyChanged.connect (region_connections, invalidator (*this), std::bind (&CueEditor::region_prop_change, this, _1), gui_context());

	_update_connection = Timers::super_rapid_connect (sigc::mem_fun (*this, &CueEditor::maybe_update));
}

void
CueEditor::unset_region ()
{
	if (_local_tempo_map) {
		end_local_tempo_map ();
	}

	_history.clear ();
	_update_connection.disconnect();
	region_connections.drop_connections ();
	rec_blink_connection.disconnect ();
	capture_connections.drop_connections ();
	_region.reset ();
}

bool
CueEditor::maybe_set_from_rsu (PBD::ID const & id)
{
	EC_LOCAL_TEMPO_SCOPE;

	RegionUISettingsManager::iterator rsu = ARDOUR_UI::instance()->region_ui_settings_manager.find (id);
	if (rsu != ARDOUR_UI::instance()->region_ui_settings_manager.end()) {
		set_from_rsu (rsu->second);
		return true;
	}

	return false;
}

void
CueEditor::set_from_rsu (RegionUISettings& rsu)
{
	EC_LOCAL_TEMPO_SCOPE;

	follow_playhead_action->set_active (rsu.follow_playhead);

	/* XXXX play selection */

	set_grid_type (rsu.grid_type);
	set_recording_length (rsu.recording_length);
	set_snap_mode (rsu.snap_mode);
	set_zoom_focus (rsu.zoom_focus);
	reposition_and_zoom (rsu.x_origin.samples(), rsu.samples_per_pixel);
	set_recording_length (rsu.recording_length);
	set_draw_length (rsu.draw_length);
	set_draw_velocity (rsu.draw_velocity);
	set_draw_channel (rsu.channel);
	set_inspector_visibility (rsu.inspector_visible);

	if (rsu.width > 0) {
		/* If we're inside an ArdourWindow, set it's geometry */
		Gtk::Widget* toplevel = contents().get_toplevel ();
		ArdourWindow* aw = dynamic_cast<ArdourWindow*> (toplevel);
		if (aw) {
			aw->move (rsu.x, rsu.y);
			aw->set_default_size (rsu.width, rsu.height);
		}
	}
}

void
CueEditor::ruler_locate (GdkEventButton* ev)
{
	EC_LOCAL_TEMPO_SCOPE;

	if (!_session) {
		return;
	}

	if (ref.box()) {
		/* we don't locate when working with triggers */
		return;
	}

	if (!_region) {
		return;
	}

	samplepos_t sample = pixel_to_sample_from_event (ev->x);
	sample += _region->source_position().samples();
	_session->request_locate (sample);
}

void
CueEditor::maybe_set_count_in ()
{
	EC_LOCAL_TEMPO_SCOPE;

	if (!ref.box()) {
		return;
	}

	if (ref.box()->record_enabled() == Disabled) {
		hide_count_in ();
		return;
	}

	count_in_connection.disconnect ();

	TriggerBox::CountIn.connect (count_in_connection, invalidator (*this), [this](Temporal::Beats b) { count_in (b); }, gui_context());
}

void
CueEditor::count_in (Temporal::Beats count_in)
{
	EC_LOCAL_TEMPO_SCOPE;

	if (!_session) {
		return;
	}

	if (!_session->transport_rolling()) {
		return;
	}

	if (count_in <= Temporal::Beats()) {
		hide_overlay_text ();
		count_in_connection.disconnect ();
		return;
	}

	char buf[8];
	snprintf (buf, sizeof (buf), "%" PRId64, count_in.get_beats());
	set_overlay_text (buf);
}

bool
CueEditor::ruler_event (GdkEvent* ev)
{
	EC_LOCAL_TEMPO_SCOPE;

	switch (ev->type) {
	case GDK_BUTTON_RELEASE:
		if (ev->button.button == 1) {
			ruler_locate (&ev->button);
		}
		return true;
	default:
		break;
	}

	return false;
}

void
CueEditor::data_captured (samplecnt_t total_duration)
{
	EC_LOCAL_TEMPO_SCOPE;

	data_capture_duration = total_duration;

	if (!idle_update_queued.exchange (1)) {
		Glib::signal_idle().connect (sigc::mem_fun (*this, &CueEditor::idle_data_captured));
	}
}

bool
CueEditor::idle_data_captured ()
{
	EC_LOCAL_TEMPO_SCOPE;

	if (!ref.box()) {
		return false;
	}

	switch (ref.box()->record_enabled()) {
	case Recording:
		break;
	default:
		return false;
	}

	double where = sample_to_pixel_unrounded (data_capture_duration);

	if (where > _visible_canvas_width * 0.80) {
		set_samples_per_pixel (samples_per_pixel * 1.5);
	}

	idle_update_queued.store (0);
	return false;
}

void
CueEditor::session_going_away ()
{
	EditingContext::session_going_away ();
	unset_region ();
	unset_trigger ();
}

void
CueEditor::load_bindings ()
{
	EC_LOCAL_TEMPO_SCOPE;

	load_shared_bindings ();
	for (auto & b : bindings) {
		b->associate ();
	}
	set_widget_bindings (*get_canvas(), bindings, Gtkmm2ext::ARDOUR_BINDING_KEY);
}

void
CueEditor::register_actions ()
{
	EC_LOCAL_TEMPO_SCOPE;

	editor_actions = ActionManager::create_action_group (own_bindings, editor_name());
	bind_mouse_mode_buttons ();
}

ArdourCanvas::GtkCanvasViewport*
CueEditor::get_canvas_viewport() const
{
	EC_LOCAL_TEMPO_SCOPE;

	return const_cast<ArdourCanvas::GtkCanvasViewport*>(&_canvas_viewport);
}

ArdourCanvas::GtkCanvas*
CueEditor::get_canvas() const
{
	EC_LOCAL_TEMPO_SCOPE;

	return &_canvas;
}


int
CueEditor::set_state (XMLNode const & node, int version)
{
	EC_LOCAL_TEMPO_SCOPE;

	set_common_editing_state (node);
	return 0;
}

XMLNode&
CueEditor::get_state () const
{
	EC_LOCAL_TEMPO_SCOPE;

	XMLNode* node (new XMLNode (editor_name()));
	get_common_editing_state (*node);
	return *node;
}

static void
edit_last_mark_label (std::vector<ArdourCanvas::Ruler::Mark>& marks, const std::string& newlabel)
{
	ArdourCanvas::Ruler::Mark copy = marks.back();
	copy.label = newlabel;
	marks.pop_back ();
	marks.push_back (copy);
}

void
CueEditor::metric_get_bbt (std::vector<ArdourCanvas::Ruler::Mark>& marks, samplepos_t leftmost, samplepos_t rightmost, gint /*maxchars*/)
{
	// no EC_LOCAL_TEMPO_SCOPE here since we use an explicit TempoMap for
	// all calculations

	if (!_session || !_region) {
		return;
	}

	std::shared_ptr<Temporal::TempoMap const> tmap (_region->tempo_map());

	if (!tmap) {
		tmap.reset (new Temporal::TempoMap (Temporal::Tempo (120, 4), Temporal::Meter (4, 4)));
	}

	Temporal::TempoMapPoints::const_iterator i;

	char buf[64];
	Temporal::BBT_Time next_beat;
	double bbt_position_of_helper;
	bool helper_active = false;
	ArdourCanvas::Ruler::Mark mark;
	const samplecnt_t sr (_session->sample_rate());

	Temporal::TempoMapPoints grid;
	grid.reserve (4096);

	/* prevent negative values of leftmost from creeping into tempomap
	 */

	leftmost -= ruler_shift;

	const Beats left = tmap->quarters_at_sample (leftmost).round_down_to_beat();
	const Beats lower_beat = (left < Beats() ? Beats() : left);

	using std::max;

	switch (bbt_ruler_scale) {

	case bbt_show_quarters:
		tmap->get_grid (grid, max (tmap->superclock_at (lower_beat), (superclock_t) 0), samples_to_superclock (rightmost, sr), 0, 1);
		break;
	case bbt_show_eighths:
		tmap->get_grid (grid, max (tmap->superclock_at (lower_beat), (superclock_t) 0), samples_to_superclock (rightmost, sr), 0, 2);
		break;
	case bbt_show_sixteenths:
		tmap->get_grid (grid, max (tmap->superclock_at (lower_beat), (superclock_t) 0), samples_to_superclock (rightmost, sr), 0, 4);
		break;
	case bbt_show_thirtyseconds:
		tmap->get_grid (grid, max (tmap->superclock_at (lower_beat), (superclock_t) 0), samples_to_superclock (rightmost, sr), 0, 8);
		break;
	case bbt_show_sixtyfourths:
		tmap->get_grid (grid, max (tmap->superclock_at (lower_beat), (superclock_t) 0), samples_to_superclock (rightmost, sr), 0, 16);
		break;
	case bbt_show_onetwentyeighths:
		tmap->get_grid (grid, max (tmap->superclock_at (lower_beat), (superclock_t) 0), samples_to_superclock (rightmost, sr), 0, 32);
		break;

	case bbt_show_1:
		tmap->get_grid (grid, max (tmap->superclock_at (lower_beat), (superclock_t) 0), samples_to_superclock (rightmost, sr), 1);
		break;

	case bbt_show_4:
		tmap->get_grid (grid, max (tmap->superclock_at (lower_beat), (superclock_t) 0), samples_to_superclock (rightmost, sr), 4);
		break;

	case bbt_show_16:
		tmap->get_grid (grid, max (tmap->superclock_at (lower_beat), (superclock_t) 0), samples_to_superclock (rightmost, sr), 16);
		break;

	case bbt_show_64:
		tmap->get_grid (grid, max (tmap->superclock_at (lower_beat), (superclock_t) 0), samples_to_superclock (rightmost, sr), 64);
		break;

	default:
		/* bbt_show_many */
		tmap->get_grid (grid, max (tmap->superclock_at (lower_beat), (superclock_t) 0), samples_to_superclock (rightmost, sr), 128);
		break;
	}

#if 0 // DEBUG GRID
	for (auto const& g : grid) {
		std::cout << "Grid " << g.time() <<  " Beats: " << g.beats() << " BBT: " << g.bbt() << " sample: " << g.sample_is_dangerous(_session->nominal_sample_rate ()) << "\n";
	}
#endif

	if (grid.empty()) {
		return;
	}

	switch (bbt_ruler_scale) {

	case bbt_show_many:
		snprintf (buf, sizeof(buf), "cannot handle %" PRIu32 " bars", bbt_bars);
		mark.style = ArdourCanvas::Ruler::Mark::Major;
		mark.label = buf;
		mark.position = leftmost;
		marks.push_back (mark);
		break;

	case bbt_show_64:
			for (i = grid.begin(); i != grid.end(); i++) {
				BBT_Time bbt ((*i).bbt());
				if (bbt.is_bar()) {
					if (bbt.bars % 64 == 1) {
						if (bbt.bars % 256 == 1) {
							snprintf (buf, sizeof(buf), "%" PRIu32, bbt.bars);
							mark.style = ArdourCanvas::Ruler::Mark::Major;
						} else {
							buf[0] = '\0';
							if (bbt.bars % 256 == 129)  {
								mark.style = ArdourCanvas::Ruler::Mark::Minor;
							} else {
								mark.style = ArdourCanvas::Ruler::Mark::Micro;
							}
						}
						mark.label = buf;
						mark.position = (*i).sample_is_dangerous (sr);
						marks.push_back (mark);
					}
				}
			}
			break;

	case bbt_show_16:
		for (i = grid.begin(); i != grid.end(); i++) {
			BBT_Time bbt ((*i).bbt());
			if (bbt.is_bar()) {
			  if (bbt.bars % 16 == 1) {
				if (bbt.bars % 64 == 1) {
					snprintf (buf, sizeof(buf), "%" PRIu32, bbt.bars);
					mark.style = ArdourCanvas::Ruler::Mark::Major;
				} else {
					buf[0] = '\0';
					if (bbt.bars % 64 == 33)  {
						mark.style = ArdourCanvas::Ruler::Mark::Minor;
					} else {
						mark.style = ArdourCanvas::Ruler::Mark::Micro;
					}
				}
				mark.label = buf;
				mark.position = (*i).sample_is_dangerous (sr);
				marks.push_back (mark);
			  }
			}
		}
	  break;

	case bbt_show_4:
		for (i = grid.begin(); i != grid.end(); ++i) {
			BBT_Time bbt ((*i).bbt());
			if (bbt.is_bar()) {
				if (bbt.bars % 4 == 1) {
					if (bbt.bars % 16 == 1) {
						snprintf (buf, sizeof(buf), "%" PRIu32, bbt.bars);
						mark.style = ArdourCanvas::Ruler::Mark::Major;
				} else {
						buf[0] = '\0';
						mark.style = ArdourCanvas::Ruler::Mark::Minor;
					}
					mark.label = buf;
					mark.position = (*i).sample_is_dangerous (sr);
					marks.push_back (mark);
				}
			}
		}
	  break;

	case bbt_show_1:
		for (i = grid.begin(); i != grid.end(); ++i) {
			BBT_Time bbt ((*i).bbt());
			if (bbt.is_bar()) {
				snprintf (buf, sizeof(buf), "%" PRIu32, bbt.bars);
				mark.style = ArdourCanvas::Ruler::Mark::Major;
				mark.label = buf;
				mark.position = (*i).sample_is_dangerous (sr);
				marks.push_back (mark);
			}
		}
	break;

	case bbt_show_quarters:

		mark.label = "";
		mark.position = leftmost;
		mark.style = ArdourCanvas::Ruler::Mark::Micro;
		marks.push_back (mark);

		for (i = grid.begin(); i != grid.end(); ++i) {

			BBT_Time bbt ((*i).bbt());

			if ((*i).sample_is_dangerous (sr) < leftmost && (bbt_bar_helper_on)) {
				snprintf (buf, sizeof(buf), "<%" PRIu32 "|%" PRIu32, bbt.bars, bbt.beats);
				edit_last_mark_label (marks, buf);
			} else {

				if (bbt.is_bar()) {
					mark.style = ArdourCanvas::Ruler::Mark::Major;
					snprintf (buf, sizeof(buf), "%" PRIu32, bbt.bars);
				} else if ((bbt.beats % 2) == 1) {
					mark.style = ArdourCanvas::Ruler::Mark::Minor;
					buf[0] = '\0';
				} else {
					mark.style = ArdourCanvas::Ruler::Mark::Micro;
					buf[0] = '\0';
				}
				mark.label = buf;
				mark.position = (*i).sample_is_dangerous (sr);
				marks.push_back (mark);
			}
		}
		break;

	case bbt_show_eighths:
	case bbt_show_sixteenths:
	case bbt_show_thirtyseconds:
	case bbt_show_sixtyfourths:
	case bbt_show_onetwentyeighths:

		bbt_position_of_helper = leftmost + (3 * get_current_zoom ());

		mark.label = "";
		mark.position = leftmost;
		mark.style = ArdourCanvas::Ruler::Mark::Micro;
		marks.push_back (mark);

		for (i = grid.begin(); i != grid.end(); ++i) {

			BBT_Time bbt ((*i).bbt());

			if ((*i).sample_is_dangerous (sr) < leftmost && (bbt_bar_helper_on)) {
				snprintf (buf, sizeof(buf), "<%" PRIu32 "|%" PRIu32, bbt.bars, bbt.beats);
				edit_last_mark_label (marks, buf);
				helper_active = true;
			} else {

				if (bbt.is_bar()) {
					mark.style = ArdourCanvas::Ruler::Mark::Major;
					snprintf (buf, sizeof(buf), "%" PRIu32, bbt.bars);
				} else if (bbt.ticks == 0) {
					mark.style = ArdourCanvas::Ruler::Mark::Minor;
					snprintf (buf, sizeof(buf), "%" PRIu32, bbt.beats);
				} else {
					mark.style = ArdourCanvas::Ruler::Mark::Micro;
					buf[0] = '\0';
				}

				if (((*i).sample_is_dangerous (sr) < bbt_position_of_helper) && helper_active) {
					buf[0] = '\0';
				}
				mark.label =  buf;
				mark.position = (*i).sample_is_dangerous (sr);
				marks.push_back (mark);
			}
		}

		break;
	}

	if (ruler_shift) {
		for (auto & m : marks) {
			m.position += ruler_shift;
		}
	}

}

void
CueEditor::set_ruler_shift (samplepos_t s)
{
	ruler_shift = s;
}

void
CueEditor::set_start (Temporal::timepos_t const & p)
{
	EC_LOCAL_TEMPO_SCOPE;

	std::shared_ptr<Region> r (_region);

	if (ref.trigger()) {
		r = ref.trigger()->the_region();
	}

	if (!r) {
		return;
	}

	begin_reversible_command (_("trim region front"));
	r->clear_changes ();
	r->trim_front (_region->source_position() + p);
	add_command (new PBD::StatefulDiffCommand (r));
	commit_reversible_command ();
}

void
CueEditor::set_end (Temporal::timepos_t const & p)
{
	EC_LOCAL_TEMPO_SCOPE;

	std::shared_ptr<Region> r (_region);

	if (ref.trigger()) {
		r = ref.trigger()->the_region();
	}

	if (!r) {
		return;
	}

	begin_reversible_command (_("trim region end"));
	r->clear_changes ();
	r->trim_end (_region->source_position() + p);
	add_command (new PBD::StatefulDiffCommand (r));
	commit_reversible_command ();
}

void
CueEditor::set_horizontal_position (double pos)
{
	EC_LOCAL_TEMPO_SCOPE;

	EditingContext::set_horizontal_position (pos);
	instant_save ();
}

void
CueEditor::set_overlay_text (std::string const & str)
{
	EC_LOCAL_TEMPO_SCOPE;

	if (!overlay_text) {
		overlay_text = new ArdourCanvas::Text (no_scroll_group);
		Pango::FontDescription font ("Sans 200");
		overlay_text->set_font_description (font);
		overlay_text->set_color (0xff000088);
		overlay_text->set ("0"); /* not shown, used for positioning math */
		overlay_text->set_position (ArdourCanvas::Duple ((_visible_canvas_width / 2.0) - (overlay_text->text_width()/2.), (_visible_canvas_height / 2.0) - (overlay_text->text_height() / 2.)));
	}

	overlay_text->set (str);
	show_overlay_text ();
}

void
CueEditor::show_overlay_text ()
{
	if (overlay_text) {
		overlay_text->show ();
	}
}

void
CueEditor::hide_overlay_text ()
{
	if (overlay_text) {
		overlay_text->hide ();
	}
}

void
CueEditor::show_count_in (std::string const & str)
{
	EC_LOCAL_TEMPO_SCOPE;
}

void
CueEditor::hide_count_in ()
{
	EC_LOCAL_TEMPO_SCOPE;
}

bool
CueEditor::canvas_scroll_event (GdkEventScroll *ev)
{
	switch (ev->direction) {
	case GDK_SCROLL_LEFT:
		scroll_left_step ();
		break;
	case GDK_SCROLL_RIGHT:
		scroll_right_step ();
		break;
	default:
		return false;
	}

	return true;
}
