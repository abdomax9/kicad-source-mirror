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

#include "reverse_sync_engine.h"
#include "symbol_resolver.h"
#include "pcb_sch_matcher.h"

#include <algorithm>

#include <boost/property_tree/ptree.hpp>

#include <confirm.h>
#include <dsnlexer.h>
#include <ptree.h>
#include <kiface_base.h>
#include <kiway.h>
#include <kiway_player.h>
#include <mail_type.h>
#include <wildcards_and_files_ext.h>
#include <wx/filename.h>
#include <wx/log.h>
#include <wx/translation.h>

#include <base_units.h>
#include <lib_id.h>
#include <lib_symbol.h>
#include <project.h>
#include <sch_commit.h>
#include <sch_edit_frame.h>
#include <sch_field.h>
#include <sch_label.h>
#include <sch_line.h>
#include <sch_pin.h>
#include <sch_screen.h>
#include <sch_sheet_path.h>
#include <sch_symbol.h>
#include <schematic.h>
#include <string_utils.h>
#include <template_fieldnames.h>


// Grid spacing for deterministic placement (internal units; 1 mil = 25400 IU in eeschema-mm,
// but eeschema uses 100 mil grid = 2540000?  Use the schematic IU constant via mils.)
static const int GRID_X = schIUScale.MilsToIU( 1500 );   // column spacing
static const int GRID_Y = schIUScale.MilsToIU( 1200 );   // row spacing
static const int BAND_BASE_Y = schIUScale.MilsToIU( 1000 );


REVERSE_SYNC_ENGINE::REVERSE_SYNC_ENGINE( SCH_EDIT_FRAME* aFrame,
                                          const REVERSE_SYNC_OPTIONS& aOptions ) :
        m_frame( aFrame ),
        m_options( aOptions )
{
    m_resolver = std::make_unique<SYMBOL_RESOLVER>( &m_frame->Prj(), m_options );
}


REVERSE_SYNC_ENGINE::~REVERSE_SYNC_ENGINE() = default;


std::vector<PCB_FOOTPRINT_IDENTITY>
REVERSE_SYNC_ENGINE::ParsePcbNetlist( const std::string& aPayload, std::vector<wxString>& aWarnings )
{
    std::vector<PCB_FOOTPRINT_IDENTITY> result;

    if( aPayload.empty() )
        return result;

    auto getStr = []( const PTREE& pt ) -> wxString
    {
        return UTF8( pt.front().first );
    };

    DSNLEXER lexer( aPayload, From_UTF8( __func__ ) );
    PTREE    doc;

    try
    {
        Scan( &doc, &lexer );
    }
    catch( ... )
    {
        aWarnings.push_back( _( "Could not parse the PCB netlist payload." ) );
        return result;
    }

    boost::optional<PTREE&> tree = doc.get_child_optional( "pcb_netlist" );

    if( !tree )
    {
        aWarnings.push_back( _( "PCB netlist payload has no 'pcb_netlist' root." ) );
        return result;
    }

    for( const std::pair<const std::string, PTREE>& item : tree.get() )
    {
        if( item.first != "ref" )
            continue;

        PCB_FOOTPRINT_IDENTITY id;

        try
        {
            id.reference = getStr( item.second );

            if( boost::optional<const PTREE&> ts = item.second.get_child_optional( "timestamp" ) )
                id.path = getStr( ts.get() );

            if( boost::optional<const PTREE&> fp = item.second.get_child_optional( "fpid" ) )
                id.fullFootprintId = getStr( fp.get() );

            if( boost::optional<const PTREE&> v = item.second.get_child_optional( "value" ) )
                id.value = getStr( v.get() );

            // Custom fields
            if( boost::optional<const PTREE&> fields = item.second.get_child_optional( "fields" ) )
            {
                for( const std::pair<const std::string, PTREE>& field : fields.get() )
                {
                    if( field.first != "field" )
                        continue;

                    const auto& fieldName = field.second.get_child_optional( "name" );

                    if( !fieldName )
                        continue;

                    const std::string& fieldValue = field.second.back().first;
                    wxString name = getStr( fieldName.get() );
                    wxString val = wxString::FromUTF8( fieldValue );

                    id.extraFields[name] = val;

                    wxString nlow = name.Lower();

                    if( nlow == wxT( "datasheet" ) )
                        id.datasheet = val;
                    else if( nlow == wxT( "description" ) )
                        id.description = val;
                    else if( nlow.Contains( wxT( "manufacturer" ) ) && !nlow.Contains( wxT( "part" ) ) )
                        id.manufacturer = val;
                    else if( nlow == wxT( "mpn" ) || nlow.Contains( wxT( "part number" ) ) )
                        id.mpn = val;
                }
            }

            // DNP / BOM / pos-file properties
            for( const auto& child : item.second )
            {
                if( child.first != "property" )
                    continue;

                auto name = child.second.get_child_optional( "name" );

                if( !name )
                    continue;

                const std::string& pname = name.get().front().first;

                if( pname == "dnp" )
                    id.dnp = true;
                else if( pname == "exclude_from_bom" )
                    id.excludeFromBOM = true;
                else if( pname == "exclude_from_pos_files" )
                    id.excludeFromPosFiles = true;
            }

            // pin -> net map
            if( boost::optional<const PTREE&> nets = item.second.get_child_optional( "nets" ) )
            {
                for( const std::pair<const std::string, PTREE>& pin_net : nets.get() )
                {
                    if( pin_net.first != "pin_net" )
                        continue;

                    wxString pinNumber = UTF8( pin_net.second.front().first );
                    wxString netName   = UTF8( pin_net.second.back().first );
                    id.padNets[pinNumber] = netName;
                }
            }
        }
        catch( ... )
        {
            aWarnings.push_back( wxString::Format( _( "Could not fully parse footprint '%s'." ),
                                                   id.reference ) );
        }

        // Derived fields
        id.referencePrefix  = PCB_SCH_MATCHER::ReferencePrefix( id.reference );
        id.footprintName    = PCB_SCH_MATCHER::FootprintItemName( id.fullFootprintId );
        id.footprintLibrary = PCB_SCH_MATCHER::FootprintLibraryNickname( id.fullFootprintId );
        id.padCount         = static_cast<int>( id.padNets.size() );

        result.push_back( std::move( id ) );
    }

    return result;
}


bool REVERSE_SYNC_ENGINE::LoadFromPCB()
{
    m_footprints.clear();
    m_result = REVERSE_SYNC_RESULT();

    if( Kiface().IsSingle() )
    {
        m_result.errors.push_back( _( "Cannot fetch the PCB because the Schematic Editor is "
                                      "running in stand-alone mode.  Launch the project from the "
                                      "KiCad project manager instead." ) );
        return false;
    }

    KIWAY_PLAYER* frame = m_frame->Kiway().Player( FRAME_PCB_EDITOR, false );

    if( !frame )
    {
        wxFileName fn( m_frame->Prj().GetProjectFullName() );
        fn.SetExt( FILEEXT::PcbFileExtension );

        frame = m_frame->Kiway().Player( FRAME_PCB_EDITOR, true );

        if( frame )
            frame->OpenProjectFiles( std::vector<wxString>( 1, fn.GetFullPath() ) );
    }

    if( !frame )
    {
        m_result.errors.push_back( _( "Could not open the board editor to read the PCB." ) );
        return false;
    }

    std::string netlist;
    m_frame->Kiway().ExpressMail( FRAME_PCB_EDITOR, MAIL_PCB_GET_NETLIST, netlist );

    std::vector<wxString> warnings;
    m_footprints = ParsePcbNetlist( netlist, warnings );

    for( const wxString& w : warnings )
        m_result.warnings.push_back( w );

    wxFileName boardFn( m_frame->Prj().GetProjectFullName() );
    boardFn.SetExt( FILEEXT::PcbFileExtension );
    m_sourceBoardName = boardFn.GetFullName();

    return !m_footprints.empty();
}


void REVERSE_SYNC_ENGINE::indexExistingSymbols()
{
    m_existingByRef.clear();

    SCH_SCREEN* screen = m_frame->GetScreen();

    if( !screen )
        return;

    SCH_SHEET_PATH& sheet = m_frame->GetCurrentSheet();

    for( SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
    {
        SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

        // Persistent PCB_REF takes priority as the stable key.
        wxString key;

        if( const SCH_FIELD* f = symbol->GetField( REVERSE_SYNC_FIELDS::PCB_REF ) )
        {
            if( !f->GetText().IsEmpty() )
                key = f->GetText();
        }

        if( key.IsEmpty() )
            key = symbol->GetRef( &sheet, false );

        if( key.IsEmpty() )
            continue;

        m_existingByRef[key.Upper()] = symbol;
    }
}


SCH_SYMBOL* REVERSE_SYNC_ENGINE::findExistingSymbol( const PCB_FOOTPRINT_IDENTITY& aIdentity ) const
{
    if( aIdentity.reference.IsEmpty() )
        return nullptr;

    auto it = m_existingByRef.find( aIdentity.reference.Upper() );

    if( it != m_existingByRef.end() )
        return it->second;

    return nullptr;
}


VECTOR2I REVERSE_SYNC_ENGINE::gridPosition( RESOLUTION_KIND aKind, const wxString& aPrefix )
{
    // Decide a column band by functional clue.  Deterministic for a given input set.
    // band 0: ICs/connectors (U, J, P, CN)      -> left/middle
    // band 1: passives (R, C, L, D, ...)         -> right
    // band 2: test points (TP)                   -> far right
    int band = 1;

    const wxString p = aPrefix.Upper();

    if( p == wxT( "U" ) || p == wxT( "J" ) || p == wxT( "P" ) || p == wxT( "CN" )
        || p == wxT( "IC" ) )
        band = 0;
    else if( p == wxT( "TP" ) )
        band = 2;

    wxString bandKey = wxString::Format( wxT( "%d" ), band );
    int      n = m_bandCounters[bandKey]++;

    // Lay out in a column-major grid: up to 8 rows per column then advance the column.
    const int ROWS_PER_COL = 8;
    int       col = n / ROWS_PER_COL;
    int       row = n % ROWS_PER_COL;

    int x = ( band * 6 + col * 2 ) * GRID_X;
    int y = BAND_BASE_Y + row * GRID_Y;

    return VECTOR2I( x, y );
}


void REVERSE_SYNC_ENGINE::applyVisibility( SCH_SYMBOL* aSymbol )
{
    if( m_options.hideHelperFields )
    {
        for( const wxString& fname : { REVERSE_SYNC_FIELDS::PCB_REF,
                                       REVERSE_SYNC_FIELDS::PCB_FOOTPRINT,
                                       REVERSE_SYNC_FIELDS::PCB_REVERSE_SYNC_KEY,
                                       REVERSE_SYNC_FIELDS::PCB_SOURCE_BOARD,
                                       REVERSE_SYNC_FIELDS::PCB_SYNC_VERSION,
                                       REVERSE_SYNC_FIELDS::PCB_VALUE,
                                       REVERSE_SYNC_FIELDS::PCB_NETS,
                                       REVERSE_SYNC_FIELDS::PCB_PAD_COUNT,
                                       REVERSE_SYNC_FIELDS::PCB_IMPORT_SOURCE } )
        {
            if( SCH_FIELD* f = aSymbol->GetField( fname ) )
                f->SetVisible( false );
        }
    }

    // The library nickname is never shown on canvas in KiCad by default (it is not a field),
    // but the Footprint field can carry the library nickname.  Honour hideLibraryNames by
    // hiding the footprint field text on the canvas (the data is preserved).
    if( m_options.hideLibraryNames )
    {
        if( SCH_FIELD* f = aSymbol->GetField( FIELD_T::FOOTPRINT ) )
            f->SetVisible( false );
    }
}


static void setOrAddField( SCH_SYMBOL* aSymbol, const wxString& aName, const wxString& aValue )
{
    if( SCH_FIELD* existing = aSymbol->GetField( aName ) )
    {
        existing->SetText( aValue );
        return;
    }

    SCH_FIELD newField( aSymbol, FIELD_T::USER, aName );
    newField.SetText( aValue );
    aSymbol->AddField( newField );
}


void REVERSE_SYNC_ENGINE::applyFields( SCH_SYMBOL* aSymbol, const PCB_FOOTPRINT_IDENTITY& aIdentity,
                                       RESOLUTION_KIND aKind )
{
    SCH_SHEET_PATH& sheet = m_frame->GetCurrentSheet();

    // Reference: use the PCB reference, or a "<prefix>?" unassigned designator.
    wxString ref = aIdentity.reference;

    if( ref.IsEmpty() || ref.EndsWith( wxT( "?" ) ) )
    {
        wxString prefix = aIdentity.referencePrefix.IsEmpty() ? wxT( "U" )
                                                              : aIdentity.referencePrefix;
        ref = prefix + wxT( "?" );
    }

    aSymbol->SetRef( &sheet, ref );

    if( !aIdentity.value.IsEmpty() )
        aSymbol->SetValueFieldText( aIdentity.value );

    if( !aIdentity.fullFootprintId.IsEmpty() )
        aSymbol->SetFootprintFieldText( aIdentity.fullFootprintId );

    if( !aIdentity.datasheet.IsEmpty() )
    {
        if( SCH_FIELD* f = aSymbol->GetField( FIELD_T::DATASHEET ) )
            f->SetText( aIdentity.datasheet );
    }

    if( !aIdentity.description.IsEmpty() )
    {
        if( SCH_FIELD* f = aSymbol->GetField( FIELD_T::DESCRIPTION ) )
            f->SetText( aIdentity.description );
    }

    if( !aIdentity.mpn.IsEmpty() )
        setOrAddField( aSymbol, wxT( "MPN" ), aIdentity.mpn );

    if( !aIdentity.manufacturer.IsEmpty() )
        setOrAddField( aSymbol, wxT( "Manufacturer" ), aIdentity.manufacturer );

    // Persistent reverse-sync metadata (UUID-safe linking).
    setOrAddField( aSymbol, REVERSE_SYNC_FIELDS::PCB_REF, aIdentity.reference );
    setOrAddField( aSymbol, REVERSE_SYNC_FIELDS::PCB_FOOTPRINT, aIdentity.fullFootprintId );
    setOrAddField( aSymbol, REVERSE_SYNC_FIELDS::PCB_REVERSE_SYNC_KEY,
                   SYMBOL_RESOLVER::SessionKey( aIdentity ) );
    setOrAddField( aSymbol, REVERSE_SYNC_FIELDS::PCB_SOURCE_BOARD, m_sourceBoardName );
    setOrAddField( aSymbol, REVERSE_SYNC_FIELDS::PCB_SYNC_VERSION,
                   wxString::Format( wxT( "%d" ), REVERSE_SYNC_VERSION ) );

    (void) aKind;

    applyVisibility( aSymbol );
}


SCH_SYMBOL* REVERSE_SYNC_ENGINE::createSymbol( const PCB_FOOTPRINT_IDENTITY& aIdentity,
                                               const LIB_ID& aLibId, const VECTOR2I& aPos,
                                               RESOLUTION_KIND aKind )
{
    LIB_SYMBOL* libSymbol = m_frame->GetLibSymbol( aLibId );

    if( !libSymbol )
    {
        m_result.warnings.push_back(
                wxString::Format( _( "Symbol '%s' for footprint '%s' could not be loaded." ),
                                  aLibId.Format().wx_str(), aIdentity.reference ) );
        return nullptr;
    }

    SCH_SHEET_PATH& sheet = m_frame->GetCurrentSheet();

    // KiCad generates a fresh, valid KIID for the new symbol; we never copy a PCB UUID.
    SCH_SYMBOL* symbol = new SCH_SYMBOL( *libSymbol, aLibId, &sheet, /*unit*/ 1, /*bodyStyle*/ 0,
                                         aPos, &m_frame->Schematic() );

    applyFields( symbol, aIdentity, aKind );

    return symbol;
}


REVERSE_SYNC_RESULT REVERSE_SYNC_ENGINE::Run()
{
    m_placedByRef.clear();
    m_bandCounters.clear();

    m_result.footprintsScanned = static_cast<int>( m_footprints.size() );

    if( m_footprints.empty() )
    {
        m_result.errors.push_back( _( "No footprints were found on the board." ) );
        return m_result;
    }

    // Build the library index up front (this can be slow).
    m_resolver->BuildIndex();

    // Detect existing symbols for idempotency.
    indexExistingSymbols();

    SCH_COMMIT  commit( m_frame );
    SCH_SCREEN* screen = m_frame->GetScreen();
    SCH_SHEET_PATH& sheet = m_frame->GetCurrentSheet();

    for( const PCB_FOOTPRINT_IDENTITY& identity : m_footprints )
    {
        // 1) Existing-symbol reuse (idempotency).
        if( m_options.preserveExistingSymbols )
        {
            if( SCH_SYMBOL* existing = findExistingSymbol( identity ) )
            {
                m_result.symbolsReused++;
                m_placedByRef[existing->GetRef( &sheet, false ).Upper()] = existing;

                // Refresh persistent metadata in case fields drifted; modify under the commit.
                commit.Modify( existing, screen );
                applyFields( existing, identity, RESOLUTION_KIND::REUSED_EXISTING );
                continue;
            }
        }

        // 2) Resolve via the resolver (session cache -> explicit links -> fallback).
        RESOLUTION_RESULT res = m_resolver->Resolve( identity );

        // 3) If the resolver wants the user to choose, prompt (if a callback is set).
        if( res.needsUserChoice && m_candidatePrompt && !res.candidates.empty() )
        {
            LIB_ID chosen;
            bool   applyToAll = false;

            if( m_candidatePrompt( identity, res.candidates, chosen, applyToAll )
                && chosen.IsValid() )
            {
                res.kind        = RESOLUTION_KIND::USER_SELECTED;
                res.chosenLibId = chosen;
                res.needsUserChoice = false;

                if( applyToAll )
                    m_resolver->RememberChoice( identity, chosen );
            }
        }

        if( !res.chosenLibId.IsValid() )
        {
            m_result.unresolvedFootprints++;
            m_result.warnings.push_back(
                    wxString::Format( _( "Unresolved footprint '%s' (%s): %s" ),
                                      identity.reference, identity.fullFootprintId,
                                      res.message ) );
            continue;
        }

        VECTOR2I    pos = gridPosition( res.kind, identity.referencePrefix );
        SCH_SYMBOL* symbol = createSymbol( identity, res.chosenLibId, pos, res.kind );

        if( !symbol )
        {
            m_result.unresolvedFootprints++;
            continue;
        }

        m_frame->AddToScreen( symbol, screen );
        symbol->AutoplaceFields( screen, AUTOPLACE_AUTO );
        commit.Added( symbol, screen );

        m_result.symbolsCreated++;
        m_placedByRef[symbol->GetRef( &sheet, false ).Upper()] = symbol;

        switch( res.kind )
        {
        case RESOLUTION_KIND::EXACT_LIBRARY: m_result.exactLibraryMatches++; break;
        case RESOLUTION_KIND::SESSION_CACHE: m_result.exactLibraryMatches++; break;
        case RESOLUTION_KIND::USER_SELECTED: m_result.userSelectedMatches++; break;
        case RESOLUTION_KIND::FALLBACK:      m_result.fallbackMatches++;     break;
        default: break;
        }
    }

    // 4) Connectivity reconstruction (net labels).
    if( m_options.generateNetLabels )
        generateNetLabels( commit );

    commit.Push( _( "Update Schematic from PCB" ) );

    m_frame->GetCanvas()->Refresh();

    return m_result;
}


void REVERSE_SYNC_ENGINE::generateNetLabels( SCH_COMMIT& aCommit )
{
    SCH_SCREEN* screen = m_frame->GetScreen();
    SCH_SHEET_PATH& sheet = m_frame->GetCurrentSheet();

    std::set<wxString> netsSeen;

    for( const PCB_FOOTPRINT_IDENTITY& identity : m_footprints )
    {
        auto it = m_placedByRef.find( identity.reference.Upper() );

        if( it == m_placedByRef.end() )
            continue;

        SCH_SYMBOL* symbol = it->second;

        for( const auto& [padNumber, rawNet] : identity.padNets )
        {
            wxString label = PCB_SCH_MATCHER::SanitizeNetLabel( rawNet );

            if( label.IsEmpty() )
                continue;

            // Map pad number -> schematic pin.
            SCH_PIN* pin = symbol->GetPin( padNumber );

            if( !pin )
            {
                // Passive two-pin swap tolerance.
                if( PCB_SCH_MATCHER::IsSwappablePassivePrefix( identity.referencePrefix ) )
                {
                    std::vector<SCH_PIN*> pins = symbol->GetPins( &sheet );

                    if( !pins.empty() )
                    {
                        // pick pin by index if pad is "1"/"2"
                        long idx = 0;

                        if( padNumber.ToLong( &idx ) && idx >= 1
                            && idx <= (long) pins.size() )
                            pin = pins[idx - 1];
                    }
                }
            }

            if( !pin )
            {
                m_result.warnings.push_back(
                        wxString::Format( _( "Could not map pad '%s' of '%s' to a symbol pin." ),
                                          padNumber, identity.reference ) );
                continue;
            }

            VECTOR2I pos = pin->GetPosition();

            SCH_LABEL* netLabel = new SCH_LABEL( pos, label );
            m_frame->AddToScreen( netLabel, screen );
            aCommit.Added( netLabel, screen );

            netsSeen.insert( label );
        }
    }

    m_result.netsGenerated = static_cast<int>( netsSeen.size() );
}


wxString REVERSE_SYNC_ENGINE::BuildTextReport() const
{
    wxString r;
    r << _( "Reverse Sync Complete" ) << wxT( "\n\n" );
    r << wxString::Format( _( "Footprints scanned: %d\n" ), m_result.footprintsScanned );
    r << wxString::Format( _( "Symbols created: %d\n" ), m_result.symbolsCreated );
    r << wxString::Format( _( "Existing symbols reused: %d\n" ), m_result.symbolsReused );
    r << wxString::Format( _( "Exact library matches: %d\n" ), m_result.exactLibraryMatches );
    r << wxString::Format( _( "User-selected matches: %d\n" ), m_result.userSelectedMatches );
    r << wxString::Format( _( "Fallback matches: %d\n" ), m_result.fallbackMatches );
    r << wxString::Format( _( "Unresolved footprints: %d\n" ), m_result.unresolvedFootprints );
    r << wxString::Format( _( "Nets generated: %d\n" ), m_result.netsGenerated );
    r << wxString::Format( _( "Warnings: %d\n" ),
                           static_cast<int>( m_result.warnings.size() ) );

    if( !m_result.errors.empty() )
    {
        r << wxT( "\n" ) << _( "Errors:" ) << wxT( "\n" );

        for( const wxString& e : m_result.errors )
            r << wxT( "  - " ) << e << wxT( "\n" );
    }

    if( !m_result.warnings.empty() )
    {
        r << wxT( "\n" ) << _( "Warnings:" ) << wxT( "\n" );

        for( const wxString& w : m_result.warnings )
            r << wxT( "  - " ) << w << wxT( "\n" );
    }

    return r;
}


wxString REVERSE_SYNC_ENGINE::BuildHtmlReport() const
{
    wxString r;
    r << wxT( "<html><body>" );
    r << wxT( "<h2>" ) << _( "Reverse Sync Complete" ) << wxT( "</h2>" );
    r << wxT( "<ul>" );
    r << wxString::Format( wxT( "<li>%s: %d</li>" ), _( "Footprints scanned" ),
                           m_result.footprintsScanned );
    r << wxString::Format( wxT( "<li>%s: %d</li>" ), _( "Symbols created" ),
                           m_result.symbolsCreated );
    r << wxString::Format( wxT( "<li>%s: %d</li>" ), _( "Existing symbols reused" ),
                           m_result.symbolsReused );
    r << wxString::Format( wxT( "<li>%s: %d</li>" ), _( "Exact library matches" ),
                           m_result.exactLibraryMatches );
    r << wxString::Format( wxT( "<li>%s: %d</li>" ), _( "User-selected matches" ),
                           m_result.userSelectedMatches );
    r << wxString::Format( wxT( "<li>%s: %d</li>" ), _( "Fallback matches" ),
                           m_result.fallbackMatches );
    r << wxString::Format( wxT( "<li>%s: %d</li>" ), _( "Unresolved footprints" ),
                           m_result.unresolvedFootprints );
    r << wxString::Format( wxT( "<li>%s: %d</li>" ), _( "Nets generated" ),
                           m_result.netsGenerated );
    r << wxT( "</ul>" );

    if( !m_result.errors.empty() )
    {
        r << wxT( "<h3>" ) << _( "Errors" ) << wxT( "</h3><ul>" );

        for( const wxString& e : m_result.errors )
            r << wxT( "<li>" ) << e << wxT( "</li>" );

        r << wxT( "</ul>" );
    }

    if( !m_result.warnings.empty() )
    {
        r << wxT( "<h3>" ) << _( "Warnings" ) << wxT( "</h3><ul>" );

        for( const wxString& w : m_result.warnings )
            r << wxT( "<li>" ) << w << wxT( "</li>" );

        r << wxT( "</ul>" );
    }

    r << wxT( "</body></html>" );
    return r;
}
