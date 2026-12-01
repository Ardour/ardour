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

#include "ardour/session.h"
#include "ardour/bus_folder.h"
#include "ardour/group_folder.h"
#include "ardour/vca_folder.h"

using namespace ARDOUR;

void
Session::add_folders (FolderList& new_folders)
{
	/* This can't be done in a folder constructor because it requires
	   shared_from_this() to work.
	*/

	for (auto const & f : new_folders) {
		f->gather ();
	}

	{
		PBD::RWLock::WriterLock wl (_folder_lock);
		_folders.insert (_folders.end(), new_folders.begin(), new_folders.end());
	}

#ifndef MIXBUS
	uint32_t initial_order = 1;
#else
	uint32_t initial_order = 0;
#endif

	StripableList sl (get_stripables());

	build_folders (initial_order, nullptr, sl);

	FolderAdded (new_folders); /* EMIT SIGNAL */
}

void
Session::build_folders (uint32_t& order, std::shared_ptr<Folder> f, StripableList& stripables)
{
	std::cerr << "build folders with starting folder: " << (f ? f->name() : std::string ("null")) << " and a list of " << stripables.size() << " stripables, to start at " << order << std::endl;

	if (f) {
		/* process folder contents */

		std::vector<std::shared_ptr<Stripable>> folder_contents;

		f->get_contents (folder_contents);
		f->set_presentation_order (order);
		std::cerr << "\tset folder " << f->name() << " to order " << order << std::endl;
		order++;

		for (auto & fc : folder_contents) {

			/* We're going to order the folder content "under" this
			 * folder no matter what, so remove it from stripables
			 * (no subsequent consideration.
			 */

			stripables.remove (fc);

			/* Check to see if it is a nested folder */

			std::shared_ptr<Folder> ff = std::dynamic_pointer_cast<Folder> (fc);

			if (ff) {
				/* recurse */
				build_folders (order, ff, stripables);
			} else {
				/* Assign this stripable a position "under" the folder */
				fc->set_presentation_order (order, true);
				std::cerr << "\tset folder stripable " << fc->name() << " to order " << order << std::endl;
				++order;
			}
		}

	} else {

		/* work on whatever remains in stripables */

		while (!stripables.empty()) {

			auto s (stripables.front());
			stripables.pop_front ();

			std::shared_ptr<Folder> f = std::dynamic_pointer_cast<Folder> (s);
			if (f) {
				build_folders (order, f, stripables);
			} else {
				(s)->set_presentation_order (order);
				std::cerr << "\tset non-folder stripable " << s->name() << " to order " << order << std::endl;
				++order;
			}
		}

	}
}

void
Session::folderize (std::shared_ptr<VCA> vca)
{
	assert (vca);
	std::shared_ptr<VCAFolder> f (new VCAFolder (vca, *this, vca->name(), PresentationInfo::Flag (0)));
	FolderList fl ({f});
	add_folders (fl);
}

void
Session::folderize (std::shared_ptr<Route> bus)
{
	assert (bus);
	std::shared_ptr<BusFolder> f (new BusFolder (bus, *this, bus->name(), PresentationInfo::Flag (0)));
	FolderList fl ({f});
	add_folders (fl);
}

void
Session::folderize (std::shared_ptr<RouteGroup> grp)
{
	assert (grp);
	std::shared_ptr<GroupFolder> f (new GroupFolder (grp, *this, grp->name(), PresentationInfo::Flag (0)));
	FolderList fl ({f});
	add_folders (fl);
}

void
Session::unfolderize (std::shared_ptr<Folder> folder)
{
}
