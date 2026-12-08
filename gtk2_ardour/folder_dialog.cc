/*
 * Copyright (C) 2026 Paul Davis <paul@linuxaudiosystems.com>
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

#include <iostream>

#include <ytkmm/stock.h>

#include "ardour/folder.h"
#include "ardour/session.h"

#include "folder_dialog.h"
#include "ardour_message.h"
#include "ui_config.h"

#include "pbd/i18n.h"

using namespace Gtk;
using namespace ARDOUR;
using namespace std;
using namespace PBD;

FolderSetupDialog::FolderSetupDialog (Session& s)
	: ArdourDialog (_("New Folder"))
	, _session (s)
{
	set_skip_taskbar_hint (true);
	set_resizable (true);
	set_name (N_("FolderSetupDialog"));

	VBox* main_vbox = manage (new VBox);
	Gtk::Label* l;

	get_vbox()->set_spacing (4);

	main_vbox->set_spacing (18);
	main_vbox->set_border_width (5);

	HBox* hbox = manage (new HBox);
	hbox->set_spacing (6);
	l = manage (new Label (_("Name:"), Gtk::ALIGN_START, Gtk::ALIGN_CENTER, false ));

	hbox->pack_start (*l, false, true);
	hbox->pack_start (_name, true, true);

	VBox* top_vbox = manage (new VBox);
	top_vbox->set_spacing (4);

	top_vbox->pack_start (*hbox, false, true);

	_initial_name = string_compose (_("Folder %1"), _session.get_folders().size() + 1);
	std::cerr << "name is " << _initial_name << std::endl;
	_name.set_text (_initial_name);

	main_vbox->pack_start (*top_vbox, false, false);
	get_vbox()->pack_start (*main_vbox, false, false);

	add_button (Stock::CANCEL, RESPONSE_CANCEL);
	add_button (Stock::NEW, RESPONSE_OK);
	set_default_response (RESPONSE_OK);

	show_all_children ();
}

std::string
FolderSetupDialog::name() const
{
	return _name.get_text();
}

void
FolderSetupDialog::on_show ()
{
	ArdourDialog::on_show ();
	present ();
	set_focus (_name);
	_name.grab_focus ();
}

bool
FolderSetupDialog::name_check () const
{
	if (unique_name (_name.get_text())) {
		/* not cancelled and the name is ok, so all is well */
		return true;
	}

	ArdourMessageDialog msg (
		_("That folder name is not unique. Please use a different name."),
		false,
		Gtk::MESSAGE_ERROR,
		Gtk::BUTTONS_OK,
		true
		);

	msg.set_position (UIConfiguration::instance().get_default_window_position());
	msg.run ();

	return false;
}

/** @return true if the current group's name is unique across the session */
bool
FolderSetupDialog::unique_name (std::string const name) const
{
	if (name.empty()) return false; // do not allow empty name, empty means unset.

	FolderList fl = _session.get_folders ();

	for (auto & f : fl) {
		if (f->name() == name) {
			return false;
		}
	}

	return true;
}
