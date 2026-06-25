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

#include "dialog_reverse_sync.h"

#include <sch_edit_frame.h>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/filedlg.h>
#include <wx/sizer.h>
#include <wx/statbox.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/wfstream.h>


DIALOG_REVERSE_SYNC::DIALOG_REVERSE_SYNC( SCH_EDIT_FRAME* aParent, REVERSE_SYNC_OPTIONS& aOptions ) :
        DIALOG_SHIM( aParent, wxID_ANY, _( "Update Schematic from PCB" ), wxDefaultPosition,
                     wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER ),
        m_options( aOptions )
{
    wxBoxSizer* mainSizer = new wxBoxSizer( wxVERTICAL );

    wxStaticText* intro = new wxStaticText( this, wxID_ANY,
            _( "This will create or update schematic symbols and connectivity from the current "
               "PCB.\nIt is safe to run multiple times: existing symbols are preserved." ) );
    mainSizer->Add( intro, 0, wxALL | wxEXPAND, 10 );

    wxStaticBoxSizer* optsSizer =
            new wxStaticBoxSizer( wxVERTICAL, this, _( "Resolution options" ) );

    auto addCb = [&]( const wxString& aLabel, bool aValue ) -> wxCheckBox*
    {
        wxCheckBox* cb = new wxCheckBox( optsSizer->GetStaticBox(), wxID_ANY, aLabel );
        cb->SetValue( aValue );
        optsSizer->Add( cb, 0, wxALL, 4 );
        return cb;
    };

    m_cbUseLinks      = addCb( _( "Use explicit library links first" ),
                               m_options.useExplicitLibraryLinksFirst );
    m_cbSearchAltium  = addCb( _( "Search imported Altium libraries" ),
                               m_options.searchImportedAltiumLibraries );
    m_cbAllowFallback = addCb( _( "Allow fallback symbol guessing (only after links fail)" ),
                               m_options.allowFallbackSymbolGuessing );
    m_cbAskWeak       = addCb( _( "Ask before using weak matches" ), m_options.askBeforeWeakMatches );

    mainSizer->Add( optsSizer, 0, wxALL | wxEXPAND, 8 );

    wxStaticBoxSizer* genSizer =
            new wxStaticBoxSizer( wxVERTICAL, this, _( "Generation options" ) );

    auto addCb2 = [&]( const wxString& aLabel, bool aValue ) -> wxCheckBox*
    {
        wxCheckBox* cb = new wxCheckBox( genSizer->GetStaticBox(), wxID_ANY, aLabel );
        cb->SetValue( aValue );
        genSizer->Add( cb, 0, wxALL, 4 );
        return cb;
    };

    m_cbNetLabels        = addCb2( _( "Generate net labels" ), m_options.generateNetLabels );
    m_cbBubbleWiring     = addCb2( _( "Generate short bubble wiring" ),
                                   m_options.generateBubbleWiring );
    m_cbHideHelpers      = addCb2( _( "Hide helper fields" ), m_options.hideHelperFields );
    m_cbHideLibNames     = addCb2( _( "Hide library names" ), m_options.hideLibraryNames );
    m_cbPreserveExisting = addCb2( _( "Preserve existing schematic symbols" ),
                                   m_options.preserveExistingSymbols );
    m_cbCreateReport     = addCb2( _( "Create report after sync" ), m_options.createReport );

    mainSizer->Add( genSizer, 0, wxALL | wxEXPAND, 8 );

    wxStdDialogButtonSizer* btns = new wxStdDialogButtonSizer();
    wxButton* okBtn = new wxButton( this, wxID_OK, _( "Update Schematic" ) );
    btns->AddButton( okBtn );
    btns->AddButton( new wxButton( this, wxID_CANCEL ) );
    btns->Realize();
    okBtn->SetDefault();

    mainSizer->Add( btns, 0, wxALL | wxEXPAND, 8 );

    SetSizer( mainSizer );
    finishDialogSettings();
}


bool DIALOG_REVERSE_SYNC::TransferDataToWindow()
{
    return true;
}


bool DIALOG_REVERSE_SYNC::TransferDataFromWindow()
{
    m_options.useExplicitLibraryLinksFirst = m_cbUseLinks->GetValue();
    m_options.searchImportedAltiumLibraries = m_cbSearchAltium->GetValue();
    m_options.allowFallbackSymbolGuessing  = m_cbAllowFallback->GetValue();
    m_options.askBeforeWeakMatches         = m_cbAskWeak->GetValue();
    m_options.generateNetLabels            = m_cbNetLabels->GetValue();
    m_options.generateBubbleWiring         = m_cbBubbleWiring->GetValue();
    m_options.hideHelperFields             = m_cbHideHelpers->GetValue();
    m_options.hideLibraryNames             = m_cbHideLibNames->GetValue();
    m_options.preserveExistingSymbols      = m_cbPreserveExisting->GetValue();
    m_options.createReport                 = m_cbCreateReport->GetValue();
    return true;
}


// ------------------------------------------------------------------------------------------------
// Report dialog
// ------------------------------------------------------------------------------------------------

DIALOG_REVERSE_SYNC_REPORT::DIALOG_REVERSE_SYNC_REPORT( SCH_EDIT_FRAME* aParent,
                                                        const wxString& aTextReport,
                                                        const wxString& aHtmlReport ) :
        DIALOG_SHIM( aParent, wxID_ANY, _( "Reverse Sync Report" ), wxDefaultPosition,
                     wxSize( 560, 460 ), wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER ),
        m_textReport( aTextReport ),
        m_htmlReport( aHtmlReport )
{
    wxBoxSizer* mainSizer = new wxBoxSizer( wxVERTICAL );

    wxTextCtrl* report = new wxTextCtrl( this, wxID_ANY, m_textReport, wxDefaultPosition,
                                         wxDefaultSize,
                                         wxTE_MULTILINE | wxTE_READONLY | wxTE_DONTWRAP );
    mainSizer->Add( report, 1, wxALL | wxEXPAND, 8 );

    wxBoxSizer* btnSizer = new wxBoxSizer( wxHORIZONTAL );

    wxButton* saveTxt = new wxButton( this, wxID_ANY, _( "Save as Text..." ) );
    wxButton* saveHtml = new wxButton( this, wxID_ANY, _( "Save as HTML..." ) );

    btnSizer->Add( saveTxt, 0, wxALL, 4 );
    btnSizer->Add( saveHtml, 0, wxALL, 4 );
    btnSizer->AddStretchSpacer();
    btnSizer->Add( new wxButton( this, wxID_OK, _( "Close" ) ), 0, wxALL, 4 );

    mainSizer->Add( btnSizer, 0, wxALL | wxEXPAND, 4 );

    SetSizer( mainSizer );
    finishDialogSettings();

    saveTxt->Bind( wxEVT_BUTTON, &DIALOG_REVERSE_SYNC_REPORT::onSaveTxt, this );
    saveHtml->Bind( wxEVT_BUTTON, &DIALOG_REVERSE_SYNC_REPORT::onSaveHtml, this );
}


void DIALOG_REVERSE_SYNC_REPORT::onSaveTxt( wxCommandEvent& aEvent )
{
    wxFileDialog dlg( this, _( "Save Report" ), wxEmptyString, wxT( "reverse_sync_report.txt" ),
                      _( "Text files (*.txt)|*.txt" ),
                      wxFD_SAVE | wxFD_OVERWRITE_PROMPT );

    if( dlg.ShowModal() != wxID_OK )
        return;

    wxFileOutputStream out( dlg.GetPath() );

    if( out.IsOk() )
    {
        const wxScopedCharBuffer buf = m_textReport.ToUTF8();
        out.Write( buf.data(), buf.length() );
    }
}


void DIALOG_REVERSE_SYNC_REPORT::onSaveHtml( wxCommandEvent& aEvent )
{
    wxFileDialog dlg( this, _( "Save Report" ), wxEmptyString, wxT( "reverse_sync_report.html" ),
                      _( "HTML files (*.html)|*.html" ),
                      wxFD_SAVE | wxFD_OVERWRITE_PROMPT );

    if( dlg.ShowModal() != wxID_OK )
        return;

    wxFileOutputStream out( dlg.GetPath() );

    if( out.IsOk() )
    {
        const wxScopedCharBuffer buf = m_htmlReport.ToUTF8();
        out.Write( buf.data(), buf.length() );
    }
}
