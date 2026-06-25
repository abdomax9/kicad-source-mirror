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

#include "dialog_symbol_candidate_selector.h"

#include "../sch_reverse_sync/pcb_sch_matcher.h"

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/listctrl.h>
#include <wx/sizer.h>
#include <wx/statbox.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>


enum
{
    COL_SYMBOL = 0,
    COL_LIBRARY,
    COL_DESCRIPTION,
    COL_VALUE,
    COL_MPN,
    COL_FOOTPRINT,
    COL_PINS,
    COL_SCORE,
    COL_REASON,
    COL_COUNT
};


DIALOG_SYMBOL_CANDIDATE_SELECTOR::DIALOG_SYMBOL_CANDIDATE_SELECTOR(
        wxWindow* aParent, const PCB_FOOTPRINT_IDENTITY& aIdentity,
        const std::vector<SYMBOL_CANDIDATE>& aCandidates ) :
        DIALOG_SHIM( aParent, wxID_ANY, _( "Select Schematic Symbol for PCB Footprint" ),
                     wxDefaultPosition, wxSize( 820, 480 ),
                     wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER ),
        m_identity( aIdentity ),
        m_candidates( aCandidates )
{
    wxBoxSizer* mainSizer = new wxBoxSizer( wxVERTICAL );

    wxString header = wxString::Format(
            _( "Footprint: %s   Reference: %s   Value: %s   Pads: %d" ),
            m_identity.fullFootprintId, m_identity.reference, m_identity.value,
            m_identity.padCount );

    mainSizer->Add( new wxStaticText( this, wxID_ANY, header ), 0, wxALL | wxEXPAND, 8 );

    // Filter box
    wxBoxSizer* filterSizer = new wxBoxSizer( wxHORIZONTAL );
    filterSizer->Add( new wxStaticText( this, wxID_ANY, _( "Filter:" ) ), 0,
                      wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, 6 );
    m_filter = new wxTextCtrl( this, wxID_ANY );
    filterSizer->Add( m_filter, 1, wxALL, 4 );
    mainSizer->Add( filterSizer, 0, wxEXPAND | wxALL, 4 );

    // Candidate table
    m_list = new wxListView( this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                             wxLC_REPORT | wxLC_SINGLE_SEL );

    m_list->AppendColumn( _( "Symbol" ), wxLIST_FORMAT_LEFT, 130 );
    m_list->AppendColumn( _( "Library" ), wxLIST_FORMAT_LEFT, 110 );
    m_list->AppendColumn( _( "Description" ), wxLIST_FORMAT_LEFT, 160 );
    m_list->AppendColumn( _( "Value" ), wxLIST_FORMAT_LEFT, 70 );
    m_list->AppendColumn( _( "MPN" ), wxLIST_FORMAT_LEFT, 90 );
    m_list->AppendColumn( _( "Linked Footprint" ), wxLIST_FORMAT_LEFT, 120 );
    m_list->AppendColumn( _( "Pins" ), wxLIST_FORMAT_RIGHT, 45 );
    m_list->AppendColumn( _( "Score" ), wxLIST_FORMAT_RIGHT, 50 );
    m_list->AppendColumn( _( "Reason" ), wxLIST_FORMAT_LEFT, 160 );

    mainSizer->Add( m_list, 1, wxALL | wxEXPAND, 8 );

    m_applyToAll = new wxCheckBox( this, wxID_ANY,
            _( "Apply this choice to all identical footprint/value combinations" ) );
    m_applyToAll->SetValue( true );
    mainSizer->Add( m_applyToAll, 0, wxALL, 6 );

    m_rememberSession = new wxCheckBox( this, wxID_ANY,
            _( "Remember for this session (do not ask again)" ) );
    m_rememberSession->SetValue( true );
    mainSizer->Add( m_rememberSession, 0, wxLEFT | wxRIGHT | wxBOTTOM, 6 );

    wxStdDialogButtonSizer* btns = new wxStdDialogButtonSizer();
    wxButton* okBtn = new wxButton( this, wxID_OK, _( "Use Selected Symbol" ) );
    btns->AddButton( okBtn );
    btns->AddButton( new wxButton( this, wxID_CANCEL, _( "Skip This Footprint" ) ) );
    btns->Realize();
    okBtn->SetDefault();
    mainSizer->Add( btns, 0, wxALL | wxEXPAND, 8 );

    SetSizer( mainSizer );
    finishDialogSettings();

    populate( wxEmptyString );

    if( m_list->GetItemCount() > 0 )
        m_list->Select( 0 );

    m_filter->Bind( wxEVT_TEXT, &DIALOG_SYMBOL_CANDIDATE_SELECTOR::onFilterChanged, this );
    m_list->Bind( wxEVT_LIST_ITEM_ACTIVATED,
                  &DIALOG_SYMBOL_CANDIDATE_SELECTOR::onItemActivated, this );
}


void DIALOG_SYMBOL_CANDIDATE_SELECTOR::populate( const wxString& aFilter )
{
    m_list->DeleteAllItems();
    m_rowToCandidate.clear();

    const wxString normFilter = PCB_SCH_MATCHER::Normalize( aFilter );

    for( size_t i = 0; i < m_candidates.size(); ++i )
    {
        const SYMBOL_CANDIDATE& c = m_candidates[i];

        if( !normFilter.IsEmpty() )
        {
            wxString hay = PCB_SCH_MATCHER::Normalize(
                    c.symbolName + c.libraryName + c.description + c.value + c.mpn );

            if( !hay.Contains( normFilter ) )
                continue;
        }

        long row = m_list->InsertItem( m_list->GetItemCount(), c.symbolName );
        m_list->SetItem( row, COL_LIBRARY, c.libraryName );
        m_list->SetItem( row, COL_DESCRIPTION, c.description );
        m_list->SetItem( row, COL_VALUE, c.value );
        m_list->SetItem( row, COL_MPN, c.mpn );
        m_list->SetItem( row, COL_FOOTPRINT, c.linkedFootprint );
        m_list->SetItem( row, COL_PINS, wxString::Format( wxT( "%d" ), c.pinCount ) );
        m_list->SetItem( row, COL_SCORE, wxString::Format( wxT( "%d" ), c.score ) );
        m_list->SetItem( row, COL_REASON, c.matchReason );

        m_rowToCandidate.push_back( i );
    }
}


void DIALOG_SYMBOL_CANDIDATE_SELECTOR::onFilterChanged( wxCommandEvent& aEvent )
{
    populate( m_filter->GetValue() );

    if( m_list->GetItemCount() > 0 )
        m_list->Select( 0 );
}


void DIALOG_SYMBOL_CANDIDATE_SELECTOR::onItemActivated( wxListEvent& aEvent )
{
    if( TransferDataFromWindow() )
        EndModal( wxID_OK );
}


bool DIALOG_SYMBOL_CANDIDATE_SELECTOR::TransferDataFromWindow()
{
    long sel = m_list->GetFirstSelected();

    if( sel < 0 || sel >= (long) m_rowToCandidate.size() )
    {
        m_chosen = LIB_ID();
        return true;   // allow closing; caller treats invalid id as "skip"
    }

    m_chosen = m_candidates[m_rowToCandidate[sel]].symbolLibId;
    return true;
}


bool DIALOG_SYMBOL_CANDIDATE_SELECTOR::ApplyToAll() const
{
    return m_applyToAll->GetValue() || m_rememberSession->GetValue();
}
