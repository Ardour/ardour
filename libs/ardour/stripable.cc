/*
 * Copyright (C) 2016-2017 Paul Davis <paul@linuxaudiosystems.com>
 * Copyright (C) 2017 Robin Gareus <robin@gareus.org>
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

#include <boost/algorithm/string.hpp>

#include "pbd/compose.h"
#include "pbd/convert.h"
#include "pbd/i18n.h"


#include "ardour/debug.h"
#include "ardour/folder.h"
#include "ardour/rc_configuration.h"
#include "ardour/session.h"
#include "ardour/selection.h"
#include "ardour/stripable.h"

using namespace ARDOUR;
using namespace PBD;
using std::string;

Stripable::Stripable (Session& s, string const & name, PresentationInfo const & pi)
	: SessionObject (s, name)
	, Automatable (s, s.config.get_tracks_follow_session_time() ?
	               Temporal::TimeDomainProvider (s.time_domain(), s) : 
	               Temporal::TimeDomainProvider ((pi.flags() & PresentationInfo::MidiIndicatingFlags) ? Temporal::BeatTime : Temporal::AudioTime))
	, _presentation_info (pi)
	, _active_color_picker (0)
{
}

Stripable::~Stripable ()
{
	if (!_session.deletion_in_progress ()) {
		_session.selection().remove_stripable_by_id (id());
	}
}

void
Stripable::set_folder_parent (std::shared_ptr<Folder> f)
{
	if (f) {
		_folder_parent = f;
	} else {
		_folder_parent.reset ();
	}

	propagate_folder_changed ();
}

void
Stripable::propagate_folder_changed ()
{
	FolderChanged (); /* EMIT SIGNAL */
}

std::shared_ptr<Folder>
Stripable::top_folder_parent() const
{
	std::shared_ptr<Folder> pf = _folder_parent.lock();

	while (pf) {
		std::shared_ptr<Folder> f = pf->folder_parent();
		if (!f) {
			break;
		}
		pf = f;
	}

	return pf;
}

uint32_t
Stripable::folder_level() const
{
	std::shared_ptr<Folder> pf = _folder_parent.lock();
	uint32_t l = 0;

	while (pf) {
		++l;
		std::shared_ptr<Folder> f = pf->folder_parent();
		if (!f) {
			break;
		}
		pf = f;

	}

	return l;
}

void
Stripable::set_presentation_order (PresentationInfo::order_t order, bool force)
{
	if (!force && (folder_level() > 0)) {
		return;
	}

	_presentation_info.set_order (order);
}

int
Stripable::set_state (XMLNode const& node, int version)
{
	const XMLProperty *prop;
	XMLNodeList const & nlist (node.children());
	XMLNodeConstIterator niter;
	XMLNode *child;

	if (version > 3001) {

		for (niter = nlist.begin(); niter != nlist.end(); ++niter){
			child = *niter;

			if (child->name() == PresentationInfo::state_node_name) {
				_presentation_info.set_state (*child, version);
			}
		}

	} else {

		/* Older versions of Ardour stored "_flags" as a property of the Route
		 * node, only for 3 special Routes (MasterOut, MonitorOut, Auditioner.
		 *
		 * Their presentation order was stored in a node called "RemoteControl"
		 *
		 * This information is now part of the PresentationInfo of every Stripable.
		 */

		if ((prop = node.property (X_("flags"))) != 0) {

			/* 4.x and earlier - didn't have Stripable but the
			 * relevant enums have the same names (MasterOut,
			 * MonitorOut, Auditioner), so we can use string_2_enum
			 */

			PresentationInfo::Flag flags;

			if (version < 3000) {
				string f (prop->value());
				boost::replace_all (f, "ControlOut", "MonitorOut");
				flags = PresentationInfo::Flag (string_2_enum (f, flags));
			} else {
				flags = PresentationInfo::Flag (string_2_enum (prop->value(), flags));
			}

			_presentation_info.set_flags (flags);

		}

		if (!_presentation_info.special(false)) {
			if ((prop = node.property (X_("order-key"))) != 0) {
				_presentation_info.set_order (atol (prop->value()));
			}
		}
	}

	return 0;
}

bool
Stripable::is_selected() const
{
	try {
		std::shared_ptr<const Stripable> s (shared_from_this());
	} catch (...) {
		std::cerr << "cannot shared-from-this for " << this << std::endl;
		abort ();
	}
	return _session.selection().selected (shared_from_this());
}

bool
Stripable::Sorter::operator() (std::shared_ptr<ARDOUR::Stripable> a, std::shared_ptr<ARDOUR::Stripable> b) const
{
	const PresentationInfo::Flag a_flag = a->presentation_info().flags ();
	const PresentationInfo::Flag b_flag = b->presentation_info().flags ();

	if (a_flag == b_flag) {
		return a->presentation_info().order() < b->presentation_info().order();
	}

	int cmp_a = 0;
	int cmp_b = 0;

	if (a->is_auditioner ())      { cmp_a = -3; }
	if (b->is_auditioner ())      { cmp_b = -3; }
	if (a->is_monitor ())         { cmp_a = -2; }
	if (b->is_monitor ())         { cmp_b = -2; }
	if (a->is_surround_master ()) { cmp_a = -1; }
	if (b->is_surround_master ()) { cmp_b = -1; }

	/* ARDOUR-Editor: [Track|Bus|Master] (0) < VCA (3)
	 * ARDOUR-Mixer : [Track|Bus] (0) < VCA (3) < Master (4)
	 *
	 * Mixbus-Editor: [Track|Bus] (0) < Mixbus (1) < VCA (3) < Master (4)
	 * Mixbus-Mixer : [Track|Bus] (0) < Mixbus (1) < Master (2) < VCA (3)
	 */

	if (a_flag & ARDOUR::PresentationInfo::VCA) {
		cmp_a = 3;
	}
#ifdef MIXBUS
	else if (a_flag & ARDOUR::PresentationInfo::MasterOut) {
		cmp_a = _mixer_order ? 2 : 4;
	}
	else if (a_flag & ARDOUR::PresentationInfo::Mixbus) {
		cmp_a = 1;
	}
#else
	else if (!_mixer_order && (a_flag & ARDOUR::PresentationInfo::MasterOut)) {
		/* master before all in the editor */
		cmp_a = -4;
	}
#endif
	else if (_mixer_order && (a_flag & ARDOUR::PresentationInfo::MasterOut)) {
		cmp_a = 4;
	}


	if (b_flag & ARDOUR::PresentationInfo::VCA) {
		cmp_b = 3;
	}
#ifdef MIXBUS
	else if (b_flag & ARDOUR::PresentationInfo::MasterOut) {
		cmp_b = _mixer_order ? 2 : 4;
	}
	else if (b_flag & ARDOUR::PresentationInfo::Mixbus) {
		cmp_b = 1;
	}
#else
	else if (!_mixer_order && (b_flag & ARDOUR::PresentationInfo::MasterOut)) {
		/* master before all in the editor */
		cmp_b = -4;
	}
#endif
	else if (_mixer_order && (b_flag & ARDOUR::PresentationInfo::MasterOut)) {
		cmp_b = 4;
	}

	if (cmp_a == cmp_b) {

		/* either both ordinary stripables or both the same kind of
		 * non-ordinary stripables (which is not possible for
		 * singletons).
		 */

		std::shared_ptr<Folder> af (std::dynamic_pointer_cast<Folder> (a));
		std::shared_ptr<Folder> bf (std::dynamic_pointer_cast<Folder> (b));

		if (af) {
			if (af->contains (b)) {
				/* a is a folder and contains b */
				return true;
			}
		}

		if (bf) {
			if (bf->contains (a)) {
				/* b is a folder and contains a */
				return false;
			}
		}

		std::shared_ptr<Folder> apf (a->folder_parent());
		std::shared_ptr<Folder> bpf (b->folder_parent());

		if (apf == bpf) {
			/* Neither a nor b is in a folder OR a and b are in the
			   same folder. Just compare their presentation orders directly.
			*/
			return a->presentation_info().order() < b->presentation_info().order();
		}

		if (apf) {
			if (bpf) {
				/* both a and b are in different folders, so
				   compare their top level folder's orders
				*/
				return a->top_folder_parent()->presentation_info().order() < b->top_folder_parent()->presentation_info().order();
			} else {
				/* a in folder, b is not, so compare a's top
				 * level folder order with b's own order
				 */
				return a->top_folder_parent()->presentation_info().order() < b->presentation_info().order();
			}
		} else {
			if (bpf) {
				/* b in folder, a is not, so compare b's top
				 * level folder order with a's own order
				 */
				return a->presentation_info().order() < b->top_folder_parent()->presentation_info().order();
			} else {
				/* neither in folder, should be handled above */
				/*NOTREACHED*/
				abort ();
			}
		}

		/*NOTREACHED*/
		abort ();
	}

	return cmp_a < cmp_b;
}
