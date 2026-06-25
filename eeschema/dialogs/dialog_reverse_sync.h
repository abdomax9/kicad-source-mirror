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
 * @file dialog_reverse_sync.h
 *
 * @brief Options / launcher dialog and summary-report dialog for the "Update Schematic from
 *        PCB" (reverse sync) feature.  Hand-coded (no wxFormBuilder) to stay self-contained.
 */

#pragma once

#include <dialog_shim.h>
#include "../sch_reverse_sync/reverse_sync_types.h"

class SCH_EDIT_FRAME;
class wxCheckBox;
class wxStaticText;


/**
 * Options dialog presented before running the reverse sync.  Reads / writes a
 * REVERSE_SYNC_OPTIONS struct.
 */
class DIALOG_REVERSE_SYNC : public DIALOG_SHIM
{
public:
    DIALOG_REVERSE_SYNC( SCH_EDIT_FRAME* aParent, REVERSE_SYNC_OPTIONS& aOptions );
    ~DIALOG_REVERSE_SYNC() override = default;

protected:
    bool TransferDataFromWindow() override;
    bool TransferDataToWindow() override;

private:
    REVERSE_SYNC_OPTIONS& m_options;

    wxCheckBox* m_cbUseLinks;
    wxCheckBox* m_cbSearchAltium;
    wxCheckBox* m_cbAllowFallback;
    wxCheckBox* m_cbAskWeak;
    wxCheckBox* m_cbNetLabels;
    wxCheckBox* m_cbBubbleWiring;
    wxCheckBox* m_cbHideHelpers;
    wxCheckBox* m_cbHideLibNames;
    wxCheckBox* m_cbPreserveExisting;
    wxCheckBox* m_cbCreateReport;
};


/**
 * Summary-report dialog shown after the run.  Displays the textual report and lets the user
 * save it as .txt or .html.
 */
class DIALOG_REVERSE_SYNC_REPORT : public DIALOG_SHIM
{
public:
    DIALOG_REVERSE_SYNC_REPORT( SCH_EDIT_FRAME* aParent, const wxString& aTextReport,
                                const wxString& aHtmlReport );
    ~DIALOG_REVERSE_SYNC_REPORT() override = default;

private:
    void onSaveTxt( wxCommandEvent& aEvent );
    void onSaveHtml( wxCommandEvent& aEvent );

    wxString m_textReport;
    wxString m_htmlReport;
};
