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

#include "ardour/folder.h"
#include "ardour/track.h"

#include "pbd/i18n.h"

using namespace ARDOUR;

Folder::Folder (Session & s, std::string const & name, PresentationInfo const & pi)
	: Stripable (s, name, pi)
{
	_presentation_info.set_flags (PresentationInfo::Flag (_presentation_info.flags() | PresentationInfo::Folder));
}

int
Folder::set_state (XMLNode const&, int)
{
	return 0;
}

XMLNode&
Folder::get_state () const
{
	XMLNode* root = new XMLNode (X_("Folder"));
	return *root;
}

void
Folder::get_contents (std::vector<std::shared_ptr<Stripable>> & ret) const
{
	PBD::RWLock::ReaderLock lm (contents_lock);
	ret.insert (ret.begin(), _contents.begin(), _contents.end());
}

void
Folder::get_content_tracks (std::vector<std::shared_ptr<Track>> & ret) const
{
	PBD::RWLock::ReaderLock lm (contents_lock);
	for (auto & s : _contents) {
		std::shared_ptr<Track> t = std::dynamic_pointer_cast<Track> (s);
		if (t) {
			ret.push_back (t);
		}
	}
}

void
Folder::add (std::shared_ptr<Stripable> s)
{
	std::vector<std::shared_ptr<Stripable>> vs ({s});
	add (vs);
}

void
Folder::add (std::vector<std::shared_ptr<Stripable>> adds)
{
	PBD::RWLock::WriterLock lm (contents_lock);
	for (auto & s : adds) {
		if (s->is_singleton()) {
			continue;
		}
		_contents.push_back (s);
		s->DropReferences.connect_same_thread (content_connections, std::bind (&Folder::content_going_away, this, std::weak_ptr<Stripable> (s)));
	}
}

void
Folder::remove (std::shared_ptr<Stripable> s)
{
	PBD::RWLock::WriterLock lm (contents_lock);
	for (auto iter = _contents.begin(); iter != _contents.end(); ++iter) {
		if (*iter == s) {
			_contents.erase (iter);
			break;
		}
	}
}

void
Folder::remove (std::vector<std::shared_ptr<Stripable>> ls)
{
	PBD::RWLock::WriterLock lm (contents_lock);
	for (auto const & s : ls) {
		for (auto iter = _contents.begin(); iter != _contents.end(); ++iter) {
			if (*iter == s) {
				_contents.erase (iter);
				break;
			}
		}
	}
}

void
Folder::content_going_away (std::weak_ptr<Stripable> ws)
{
	std::shared_ptr<Stripable> s = ws.lock();
	if (!s) {
		return;
	}

	remove (s);
}

void
Folder::clear ()
{
	PBD::RWLock::WriterLock lm (contents_lock);
	_contents.clear ();
	content_connections.drop_connections ();
}

void
Folder::gather ()
{
	PresentationInfo::ChangeSuspender cs;
	uint32_t lowest_order = std::numeric_limits<uint32_t>::max();

	{
		PBD::RWLock::WriterLock lm (contents_lock);

		assert (!_contents.empty());

		std::shared_ptr<Stripable> sthis (shared_from_this());
		std::shared_ptr<Folder> fthis (std::dynamic_pointer_cast<Folder> (sthis));

		for (auto const & s : _contents) {
			s->set_folder_parent (fthis);
			if (s->presentation_info().order() < lowest_order) {
				lowest_order = s->presentation_info().order();
			}
		}
	}

	set_presentation_order (lowest_order);
}

bool
Folder::contains (std::shared_ptr<Stripable> s) const
{
	std::vector<std::shared_ptr<Folder>> subfolders;

	for (auto const & c : _contents) {
		if (c == s) {
			return true;
		}
		std::shared_ptr<Folder> cf (std::dynamic_pointer_cast<Folder> (c));
		if (cf) {
			subfolders.push_back (cf);
		}
	}

	for (auto const & sf : subfolders) {
		bool yn = sf->contains (s);
		if (yn) {
			return true;
		}
	}

	return false;
}

void
Folder::propagate_folder_changed ()
{
	{
		PBD::RWLock::ReaderLock lm (contents_lock);

		for (auto & s : _contents) {
			s->propagate_folder_changed ();
		}
	}

	Stripable::propagate_folder_changed ();
}
