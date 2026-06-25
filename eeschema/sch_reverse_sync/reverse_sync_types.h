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
 * @file reverse_sync_types.h
 *
 * @brief Shared data structures for the "Update Schematic from PCB" (reverse sync) feature.
 *
 * The reverse sync engine reads the populated board model (via the existing
 * MAIL_PCB_GET_NETLIST cross-frame channel), analyses every footprint, pad and net, and then
 * creates or updates schematic symbols and connectivity.
 *
 * These types are intentionally free of any GUI or KiCad-frame dependencies so they can be unit
 * tested and reused by the engine, the symbol resolver and the dialogs.
 */

#pragma once

#include <map>
#include <vector>
#include <wx/string.h>
#include <lib_id.h>

/**
 * Custom (persistent) schematic field names used to maintain a UUID-safe relationship between a
 * PCB footprint and the schematic symbol that was generated from it.
 *
 * IMPORTANT: the relationship between PCB and schematic must never be stored by copying or
 * reusing UUIDs.  These string fields are the source of truth for idempotency and for re-running
 * the sync after a save / reopen cycle.
 */
namespace REVERSE_SYNC_FIELDS
{
    inline const wxString PCB_REF              = wxT( "PCB_REF" );
    inline const wxString PCB_FOOTPRINT        = wxT( "PCB_FOOTPRINT" );
    inline const wxString PCB_REVERSE_SYNC_KEY = wxT( "PCB_REVERSE_SYNC_KEY" );
    inline const wxString PCB_SOURCE_BOARD     = wxT( "PCB_SOURCE_BOARD" );
    inline const wxString PCB_SYNC_VERSION     = wxT( "PCB_SYNC_VERSION" );

    // Optional informational fields
    inline const wxString PCB_VALUE            = wxT( "PCB_VALUE" );
    inline const wxString PCB_NETS             = wxT( "PCB_NETS" );
    inline const wxString PCB_PAD_COUNT        = wxT( "PCB_PAD_COUNT" );
    inline const wxString PCB_IMPORT_SOURCE    = wxT( "PCB_IMPORT_SOURCE" );
}


/// The schema/format version stamped into PCB_SYNC_VERSION on every generated symbol.
static constexpr int REVERSE_SYNC_VERSION = 1;


/**
 * Options controlling reverse-sync behaviour.  Defaults are deliberately "safe": prefer explicit
 * library links, only fall back to heuristics after links fail, never silently accept weak
 * matches, and never duplicate existing symbols.
 */
struct REVERSE_SYNC_OPTIONS
{
    bool useExplicitLibraryLinksFirst = true;
    bool searchImportedAltiumLibraries = true;
    bool allowFallbackSymbolGuessing  = true;
    bool askBeforeWeakMatches         = true;
    bool generateNetLabels            = true;
    bool generateBubbleWiring         = true;
    bool hideHelperFields             = true;
    bool hideLibraryNames             = true;
    bool preserveExistingSymbols      = true;
    bool createReport                 = true;
};


/**
 * A stable identity object describing one PCB footprint.  Built from the PCB netlist payload; it
 * carries as much metadata as is available so the resolver can score candidate symbols.
 */
struct PCB_FOOTPRINT_IDENTITY
{
    wxString reference;          ///< e.g. R12, C5, U3
    wxString referencePrefix;    ///< e.g. R, C, U  (alpha prefix of the reference)
    wxString value;              ///< e.g. 10k, 100nF, LMC6061IM/NOPB
    wxString footprintName;      ///< e.g. R_0805, SOIC-8 (item name part of the fpid)
    wxString footprintLibrary;   ///< e.g. Resistor_SMD (nickname part of the fpid)
    wxString fullFootprintId;    ///< e.g. Resistor_SMD:R_0805
    wxString description;
    wxString keywords;
    wxString manufacturer;
    wxString mpn;
    wxString datasheet;
    wxString path;               ///< KiCad sheet path / timestamp of the footprint (may be empty)
    int      padCount = 0;

    /// pad number -> net name (only nets with a real name are included)
    std::map<wxString, wxString> padNets;

    /// Arbitrary extra fields parsed from the footprint (canonical name -> value)
    std::map<wxString, wxString> extraFields;

    bool dnp = false;
    bool excludeFromBOM = false;
    bool excludeFromPosFiles = false;
};


/**
 * A single candidate schematic symbol that may correspond to a PCB footprint, together with the
 * score and reason that ranks it against other candidates.
 */
struct SYMBOL_CANDIDATE
{
    LIB_ID   symbolLibId;
    wxString libraryName;        ///< library nickname
    wxString symbolName;
    wxString description;
    wxString value;              ///< default Value field of the library symbol
    wxString mpn;
    wxString linkedFootprint;    ///< footprint field / FP filter that matched
    int      pinCount = 0;
    int      unitCount = 1;
    int      score = 0;
    wxString matchReason;
    bool     explicitFootprintLink = false;

    /// Stable de-duplication key: nickname + name + linked footprint.
    wxString DedupKey() const
    {
        return libraryName + wxT( "|" ) + symbolName + wxT( "|" ) + linkedFootprint;
    }
};


/// How a footprint was finally resolved to a symbol.  Used for the report counters.
enum class RESOLUTION_KIND
{
    UNRESOLVED,
    REUSED_EXISTING,    ///< symbol already present in the schematic
    EXACT_LIBRARY,      ///< single strong explicit library link
    USER_SELECTED,      ///< user picked from the candidate dialog
    SESSION_CACHE,      ///< reused a previous user choice this session
    FALLBACK            ///< heuristic prefix/value fallback mapping
};


/// Aggregate result returned to the GUI for the summary report.
struct REVERSE_SYNC_RESULT
{
    int footprintsScanned   = 0;
    int symbolsCreated      = 0;
    int symbolsReused       = 0;
    int exactLibraryMatches = 0;
    int userSelectedMatches = 0;
    int fallbackMatches     = 0;
    int unresolvedFootprints = 0;
    int netsGenerated       = 0;

    std::vector<wxString> warnings;
    std::vector<wxString> errors;
    std::vector<wxString> infos;
};
