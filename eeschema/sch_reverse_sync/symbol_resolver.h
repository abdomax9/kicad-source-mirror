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
 * @file symbol_resolver.h
 *
 * @brief Resolves a PCB footprint to a schematic symbol following the strict priority order
 *        defined by the reverse-sync feature:
 *
 *        1. Explicit library-defined Symbol->Footprint link (highest confidence)
 *        2. Imported Altium / converted library footprint-model links (same mechanism)
 *        3. Session memory of a previous user choice
 *        4. Value / MPN / name refinement of the linked candidates
 *        5. Heuristic prefix/value fallback (ONLY when no link exists)
 *        6. Manual selection (driven by the caller when several strong candidates exist)
 */

#pragma once

#include <functional>
#include <map>
#include <vector>

#include <wx/string.h>

#include "reverse_sync_types.h"

class PROJECT;
class LIB_SYMBOL;


/// Score thresholds used to decide whether a candidate is "strong enough" to place automatically.
namespace REVERSE_SYNC_SCORE
{
    static constexpr int EXPLICIT_LINK    = 100;
    static constexpr int EXACT_VALUE      = 80;
    static constexpr int NORMALIZED_VALUE = 70;
    static constexpr int MPN_MATCH        = 70;
    static constexpr int SYMBOL_NAME      = 50;
    static constexpr int PREFIX_COMPAT    = 40;
    static constexpr int DESC_KEYWORD     = 30;
    static constexpr int PIN_COUNT_OK     = 20;
    static constexpr int PIN_COUNT_BAD    = -100;

    /// A candidate must score at least this much to be auto-placed without asking the user.
    static constexpr int STRONG_THRESHOLD = EXPLICIT_LINK;

    /// Below this a candidate is considered a "weak" match and will prompt if so configured.
    static constexpr int WEAK_THRESHOLD   = EXPLICIT_LINK;
}


/**
 * The outcome of resolving one footprint.
 */
struct RESOLUTION_RESULT
{
    RESOLUTION_KIND kind = RESOLUTION_KIND::UNRESOLVED;
    LIB_ID          chosenLibId;          ///< valid only when resolved to a real library symbol
    bool            isFallbackDevice = false;  ///< chosen via heuristic fallback mapping
    bool            needsUserChoice = false;   ///< caller should pop the candidate dialog
    std::vector<SYMBOL_CANDIDATE> candidates;  ///< ranked candidates (for the dialog / report)
    wxString        message;
};


/**
 * SYMBOL_RESOLVER caches every loadable library symbol's footprint links once, then answers
 * resolution queries for each footprint.  It does not create any schematic objects.
 */
class SYMBOL_RESOLVER
{
public:
    SYMBOL_RESOLVER( PROJECT* aProject, const REVERSE_SYNC_OPTIONS& aOptions );

    /**
     * Build the internal index of library symbols and the footprints they reference.  This is
     * potentially slow (it enumerates the symbol library table) so it is done once up front.
     *
     * @param aProgress optional callback invoked as (done, total) while indexing.
     * @return number of library symbols indexed.
     */
    size_t BuildIndex( const std::function<void( size_t, size_t )>& aProgress = nullptr );

    /**
     * Resolve a single footprint to a symbol following the documented priority order.
     *
     * Existing-schematic detection is handled by the engine (it owns the schematic), so this
     * method only covers: session cache -> explicit library link -> fallback.
     */
    RESOLUTION_RESULT Resolve( const PCB_FOOTPRINT_IDENTITY& aIdentity );

    /// Compute the stable session-choice key for a footprint identity.
    static wxString SessionKey( const PCB_FOOTPRINT_IDENTITY& aIdentity );

    /// Record a user's manual choice so the same footprint/value combination is not re-asked.
    void RememberChoice( const PCB_FOOTPRINT_IDENTITY& aIdentity, const LIB_ID& aLibId );

    /// Look up a previously remembered choice (returns invalid LIB_ID if none).
    bool HasRememberedChoice( const PCB_FOOTPRINT_IDENTITY& aIdentity, LIB_ID& aOut ) const;

    /**
     * Heuristic fallback mapping from a reference prefix to a generic Device:* library id.
     * Returns an invalid LIB_ID if no sensible fallback exists.
     */
    static LIB_ID FallbackLibIdForPrefix( const wxString& aPrefix, int aPadCount,
                                          const wxString& aValue );

    /// Ranked candidates with an explicit footprint link to the given footprint id.
    std::vector<SYMBOL_CANDIDATE> FindLinkedCandidates( const PCB_FOOTPRINT_IDENTITY& aIdentity );

private:
    /// One indexed library symbol with its footprint links pre-extracted.
    struct INDEX_ENTRY
    {
        LIB_ID                symbolLibId;
        wxString              libraryName;
        wxString              symbolName;
        wxString              description;
        wxString              keywords;
        wxString              value;
        wxString              mpn;
        wxString              datasheet;
        int                   pinCount = 0;
        int                   unitCount = 1;
        std::vector<wxString> footprintLinks;   ///< footprint field + FP filters
    };

    /// Score an indexed entry against a footprint identity, filling reason text.
    int scoreCandidate( const INDEX_ENTRY& aEntry, const PCB_FOOTPRINT_IDENTITY& aIdentity,
                        const wxString& aMatchedFootprint, wxString& aReason ) const;

private:
    PROJECT*                  m_project;
    REVERSE_SYNC_OPTIONS      m_options;
    std::vector<INDEX_ENTRY>  m_index;
    bool                      m_indexed = false;

    // Session memory: normalized key -> chosen library id.  Owned by the resolver, which the
    // engine keeps alive across the whole sync run.  A long-lived (application level) resolver
    // would persist this across multiple runs in the same KiCad session.
    std::map<wxString, LIB_ID> m_sessionChoiceCache;
};
