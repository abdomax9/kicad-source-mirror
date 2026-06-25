/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

/**
 * @file dialog_symbol_candidate_selector.h
 *
 * @brief Manual symbol-selection dialog shown when several library symbols link to the same
 *        PCB footprint and the engine cannot pick one with high confidence.
 */

#pragma once

#include <vector>

#include <dialog_shim.h>
#include <lib_id.h>

#include "../sch_reverse_sync/reverse_sync_types.h"

class wxListView;
class wxCheckBox;
class wxTextCtrl;
class wxListEvent;


class DIALOG_SYMBOL_CANDIDATE_SELECTOR : public DIALOG_SHIM
{
public:
    DIALOG_SYMBOL_CANDIDATE_SELECTOR( wxWindow* aParent,
                                      const PCB_FOOTPRINT_IDENTITY& aIdentity,
                                      const std::vector<SYMBOL_CANDIDATE>& aCandidates );

    ~DIALOG_SYMBOL_CANDIDATE_SELECTOR() override = default;

    /// @return the chosen library id (invalid if the user skipped).
    const LIB_ID& GetChosenLibId() const { return m_chosen; }

    /// @return true if the choice should be applied to all identical footprint/value combos.
    bool ApplyToAll() const;

private:
    void populate( const wxString& aFilter );
    void onFilterChanged( wxCommandEvent& aEvent );
    void onItemActivated( wxListEvent& aEvent );
    bool TransferDataFromWindow() override;

private:
    PCB_FOOTPRINT_IDENTITY        m_identity;
    std::vector<SYMBOL_CANDIDATE> m_candidates;

    // Maps a row index in the (possibly filtered) list to an index in m_candidates.
    std::vector<size_t> m_rowToCandidate;

    LIB_ID m_chosen;

    wxTextCtrl* m_filter;
    wxListView* m_list;
    wxCheckBox* m_applyToAll;
    wxCheckBox* m_rememberSession;
};
