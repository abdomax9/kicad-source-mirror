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

#include "symbol_resolver.h"
#include "pcb_sch_matcher.h"

#include <algorithm>
#include <set>

#include <wx/log.h>
#include <wx/translation.h>

#include <lib_symbol.h>
#include <project.h>
#include <project_sch.h>
#include <libraries/symbol_library_adapter.h>
#include <template_fieldnames.h>


namespace
{
/// Candidate MPN field names found in native KiCad and Altium-imported symbols.
const wxString MPN_FIELD_NAMES[] = { wxT( "MPN" ), wxT( "Manufacturer Part Number" ),
                                     wxT( "Mfr. Part No" ), wxT( "Part Number" ),
                                     wxT( "PartNumber" ) };

wxString fieldOrEmpty( LIB_SYMBOL* aSym, const wxString& aName )
{
    if( const SCH_FIELD* f = aSym->GetField( aName ) )
        return f->GetText();

    return wxEmptyString;
}
} // namespace


SYMBOL_RESOLVER::SYMBOL_RESOLVER( PROJECT* aProject, const REVERSE_SYNC_OPTIONS& aOptions ) :
        m_project( aProject ),
        m_options( aOptions )
{
}


size_t SYMBOL_RESOLVER::BuildIndex( const std::function<void( size_t, size_t )>& aProgress )
{
    if( m_indexed )
        return m_index.size();

    m_index.clear();

    if( !m_project )
    {
        m_indexed = true;
        return 0;
    }

    SYMBOL_LIBRARY_ADAPTER* adapter = PROJECT_SCH::SymbolLibAdapter( m_project );

    if( !adapter )
    {
        m_indexed = true;
        return 0;
    }

    std::vector<wxString> nicknames = adapter->GetLibraryNames();
    size_t                total = nicknames.size();
    size_t                done = 0;

    for( const wxString& nickname : nicknames )
    {
        std::vector<LIB_SYMBOL*> symbols;

        try
        {
            symbols = adapter->GetSymbols( nickname );
        }
        catch( ... )
        {
            // A single unreadable library must not abort the whole index.
            wxLogTrace( wxT( "REVERSE_SYNC" ), wxT( "Could not enumerate library '%s'" ),
                        nickname );
            ++done;

            if( aProgress )
                aProgress( done, total );

            continue;
        }

        for( LIB_SYMBOL* sym : symbols )
        {
            if( !sym )
                continue;

            INDEX_ENTRY entry;
            entry.symbolLibId = sym->GetLibId();
            entry.libraryName = nickname;
            entry.symbolName  = sym->GetName();
            entry.description = sym->GetDescription();
            entry.keywords    = sym->GetKeyWords();
            entry.value       = sym->GetValueField().GetText();
            entry.datasheet   = sym->GetDatasheetField().GetText();
            entry.pinCount    = sym->GetPinCount();
            entry.unitCount   = sym->GetUnitCount();

            for( const wxString& mpnField : MPN_FIELD_NAMES )
            {
                wxString v = fieldOrEmpty( sym, mpnField );

                if( !v.IsEmpty() )
                {
                    entry.mpn = v;
                    break;
                }
            }

            // Footprint link comes from the symbol's FOOTPRINT field and any FP filters.
            std::set<wxString> links;

            wxString fp = sym->GetFootprint();

            if( !fp.IsEmpty() )
                links.insert( fp );

            for( const wxString& filter : sym->GetFPFilters() )
            {
                if( !filter.IsEmpty() )
                    links.insert( filter );
            }

            entry.footprintLinks.assign( links.begin(), links.end() );

            m_index.push_back( std::move( entry ) );
        }

        ++done;

        if( aProgress )
            aProgress( done, total );
    }

    m_indexed = true;
    return m_index.size();
}


wxString SYMBOL_RESOLVER::SessionKey( const PCB_FOOTPRINT_IDENTITY& aIdentity )
{
    // NormalizedFootprintName + "|" + NormalizedValue + "|" + ReferencePrefix + "|" + PadCount
    wxString key;
    key << PCB_SCH_MATCHER::Normalize( PCB_SCH_MATCHER::FootprintItemName( aIdentity.fullFootprintId ) )
        << wxT( "|" )
        << PCB_SCH_MATCHER::Normalize( aIdentity.value )
        << wxT( "|" )
        << aIdentity.referencePrefix.Lower()
        << wxT( "|" )
        << aIdentity.padCount;

    return key;
}


void SYMBOL_RESOLVER::RememberChoice( const PCB_FOOTPRINT_IDENTITY& aIdentity, const LIB_ID& aLibId )
{
    m_sessionChoiceCache[SessionKey( aIdentity )] = aLibId;
}


bool SYMBOL_RESOLVER::HasRememberedChoice( const PCB_FOOTPRINT_IDENTITY& aIdentity,
                                           LIB_ID& aOut ) const
{
    auto it = m_sessionChoiceCache.find( SessionKey( aIdentity ) );

    if( it == m_sessionChoiceCache.end() )
        return false;

    aOut = it->second;
    return true;
}


LIB_ID SYMBOL_RESOLVER::FallbackLibIdForPrefix( const wxString& aPrefix, int aPadCount,
                                                const wxString& aValue )
{
    const wxString prefix = aPrefix.Upper();

    auto make = []( const wxString& aLib, const wxString& aName )
    {
        LIB_ID id;
        id.SetLibNickname( aLib );
        id.SetLibItemName( aName );
        return id;
    };

    if( prefix == wxT( "R" ) )       return make( wxT( "Device" ), wxT( "R" ) );
    if( prefix == wxT( "C" ) )       return make( wxT( "Device" ), wxT( "C" ) );
    if( prefix == wxT( "L" ) )       return make( wxT( "Device" ), wxT( "L" ) );
    if( prefix == wxT( "FB" ) )      return make( wxT( "Device" ), wxT( "L" ) );
    if( prefix == wxT( "D" ) )       return make( wxT( "Device" ), wxT( "D" ) );
    if( prefix == wxT( "LED" ) )     return make( wxT( "Device" ), wxT( "LED" ) );
    if( prefix == wxT( "Q" ) )       return make( wxT( "Device" ), wxT( "Q_NPN_BCE" ) );
    if( prefix == wxT( "F" ) )       return make( wxT( "Device" ), wxT( "Fuse" ) );
    if( prefix == wxT( "Y" ) )       return make( wxT( "Device" ), wxT( "Crystal" ) );
    if( prefix == wxT( "X" ) )       return make( wxT( "Device" ), wxT( "Crystal" ) );
    if( prefix == wxT( "TP" ) )      return make( wxT( "TestPoint" ), wxT( "TestPoint" ) );
    if( prefix == wxT( "SW" ) )      return make( wxT( "Switch" ), wxT( "SW_Push" ) );
    if( prefix == wxT( "K" ) )       return make( wxT( "Relay" ), wxT( "RELAY_SPDT" ) );

    if( prefix == wxT( "J" ) || prefix == wxT( "P" ) || prefix == wxT( "CN" ) )
    {
        // Pick a Conn_01xNN if we can guess the pad count.
        if( aPadCount >= 1 && aPadCount <= 40 )
        {
            wxString name;
            name.Printf( wxT( "Conn_01x%02d" ), aPadCount );
            return make( wxT( "Connector_Generic" ), name );
        }

        return make( wxT( "Connector_Generic" ), wxT( "Conn_01x02" ) );
    }

    // Unknown prefix - no safe generic fallback.
    return LIB_ID();
}


int SYMBOL_RESOLVER::scoreCandidate( const INDEX_ENTRY& aEntry,
                                     const PCB_FOOTPRINT_IDENTITY& aIdentity,
                                     const wxString& aMatchedFootprint, wxString& aReason ) const
{
    int      score = 0;
    wxString reasons;

    // Explicit link is the baseline that gets it into the candidate list at all.
    score += REVERSE_SYNC_SCORE::EXPLICIT_LINK;
    reasons << wxT( "linked footprint" );

    // Value scoring
    if( !aIdentity.value.IsEmpty() )
    {
        if( aEntry.value == aIdentity.value )
        {
            score += REVERSE_SYNC_SCORE::EXACT_VALUE;
            reasons << wxT( ", exact value" );
        }
        else if( PCB_SCH_MATCHER::ValuesMatch( aEntry.value, aIdentity.value ) )
        {
            score += REVERSE_SYNC_SCORE::NORMALIZED_VALUE;
            reasons << wxT( ", value match" );
        }
        else if( PCB_SCH_MATCHER::ValuesMatch( aEntry.symbolName, aIdentity.value ) )
        {
            score += REVERSE_SYNC_SCORE::SYMBOL_NAME;
            reasons << wxT( ", symbol name == value" );
        }
    }

    // MPN scoring
    if( !aIdentity.mpn.IsEmpty()
        && ( PCB_SCH_MATCHER::ValuesMatch( aEntry.mpn, aIdentity.mpn )
             || PCB_SCH_MATCHER::ValuesMatch( aEntry.symbolName, aIdentity.mpn ) ) )
    {
        score += REVERSE_SYNC_SCORE::MPN_MATCH;
        reasons << wxT( ", MPN match" );
    }

    // Reference prefix compatibility (e.g. symbol named like the value/prefix).  We approximate
    // by checking that the symbol's default reference prefix matches; LIB_SYMBOL stores it in
    // the reference field, but to stay dependency-light we accept this softer heuristic.
    if( !aIdentity.referencePrefix.IsEmpty()
        && aEntry.symbolName.Upper().StartsWith( aIdentity.referencePrefix.Upper() ) )
    {
        score += REVERSE_SYNC_SCORE::PREFIX_COMPAT;
        reasons << wxT( ", prefix compatible" );
    }

    // Description / keyword match against value or MPN.
    if( ( !aIdentity.value.IsEmpty()
          && ( aEntry.description.Lower().Contains( aIdentity.value.Lower() )
               || aEntry.keywords.Lower().Contains( aIdentity.value.Lower() ) ) ) )
    {
        score += REVERSE_SYNC_SCORE::DESC_KEYWORD;
        reasons << wxT( ", description match" );
    }

    // Pin count vs pad count.
    if( aIdentity.padCount > 0 && aEntry.pinCount > 0 )
    {
        if( aEntry.pinCount == aIdentity.padCount )
        {
            score += REVERSE_SYNC_SCORE::PIN_COUNT_OK;
            reasons << wxT( ", pin count OK" );
        }
        else if( aEntry.unitCount <= 1
                 && std::abs( aEntry.pinCount - aIdentity.padCount ) > 2 )
        {
            // Only penalise single-unit symbols; multi-unit parts legitimately have fewer pins
            // per the whole-symbol pin count than the footprint has pads.
            score += REVERSE_SYNC_SCORE::PIN_COUNT_BAD;
            reasons << wxT( ", pin count mismatch" );
        }
    }

    aReason = reasons;
    (void) aMatchedFootprint;
    return score;
}


std::vector<SYMBOL_CANDIDATE>
SYMBOL_RESOLVER::FindLinkedCandidates( const PCB_FOOTPRINT_IDENTITY& aIdentity )
{
    std::vector<SYMBOL_CANDIDATE> candidates;
    std::set<wxString>            seen;   // dedup keys

    if( aIdentity.fullFootprintId.IsEmpty() )
        return candidates;

    for( const INDEX_ENTRY& entry : m_index )
    {
        wxString matchedFp;

        for( const wxString& link : entry.footprintLinks )
        {
            if( PCB_SCH_MATCHER::FootprintsMatch( aIdentity.fullFootprintId, link ) )
            {
                matchedFp = link;
                break;
            }
        }

        if( matchedFp.IsEmpty() )
            continue;

        SYMBOL_CANDIDATE cand;
        cand.symbolLibId          = entry.symbolLibId;
        cand.libraryName          = entry.libraryName;
        cand.symbolName           = entry.symbolName;
        cand.description          = entry.description;
        cand.value                = entry.value;
        cand.mpn                  = entry.mpn;
        cand.linkedFootprint      = matchedFp;
        cand.pinCount             = entry.pinCount;
        cand.unitCount            = entry.unitCount;
        cand.explicitFootprintLink = true;
        cand.score                = scoreCandidate( entry, aIdentity, matchedFp, cand.matchReason );

        // Deduplicate identical candidates (same library + symbol + linked footprint).
        if( !seen.insert( cand.DedupKey() ).second )
            continue;

        candidates.push_back( std::move( cand ) );
    }

    // Deterministic ranking: score desc, then library + symbol name asc for stability.
    std::stable_sort( candidates.begin(), candidates.end(),
                      []( const SYMBOL_CANDIDATE& a, const SYMBOL_CANDIDATE& b )
                      {
                          if( a.score != b.score )
                              return a.score > b.score;

                          if( a.libraryName != b.libraryName )
                              return a.libraryName < b.libraryName;

                          return a.symbolName < b.symbolName;
                      } );

    return candidates;
}


RESOLUTION_RESULT SYMBOL_RESOLVER::Resolve( const PCB_FOOTPRINT_IDENTITY& aIdentity )
{
    RESOLUTION_RESULT result;

    // --- Priority 1: session memory of a previous user choice this run --------------------
    LIB_ID remembered;

    if( HasRememberedChoice( aIdentity, remembered ) && remembered.IsValid() )
    {
        result.kind        = RESOLUTION_KIND::SESSION_CACHE;
        result.chosenLibId = remembered;
        result.message     = _( "Reused a previous selection for this footprint/value." );
        return result;
    }

    // --- Priority 2: explicit library-defined Symbol->Footprint links ---------------------
    if( m_options.useExplicitLibraryLinksFirst )
    {
        std::vector<SYMBOL_CANDIDATE> linked = FindLinkedCandidates( aIdentity );
        result.candidates = linked;

        if( linked.size() == 1
            && linked.front().score >= REVERSE_SYNC_SCORE::STRONG_THRESHOLD )
        {
            // Exactly one strong linked symbol -> place automatically.
            result.kind        = RESOLUTION_KIND::EXACT_LIBRARY;
            result.chosenLibId = linked.front().symbolLibId;
            result.message     = linked.front().matchReason;
            return result;
        }
        else if( linked.size() > 1 )
        {
            // Several candidates.  If the top candidate is uniquely much stronger than the
            // runner-up we may auto-pick; otherwise we ask the user.
            const SYMBOL_CANDIDATE& top = linked[0];
            const SYMBOL_CANDIDATE& next = linked[1];

            bool clearlyUnique = ( top.score - next.score ) >= REVERSE_SYNC_SCORE::EXACT_VALUE;

            if( clearlyUnique && !m_options.askBeforeWeakMatches )
            {
                result.kind        = RESOLUTION_KIND::EXACT_LIBRARY;
                result.chosenLibId = top.symbolLibId;
                result.message     = top.matchReason;
                return result;
            }

            // Defer to the user.
            result.kind            = RESOLUTION_KIND::UNRESOLVED;
            result.needsUserChoice = true;
            result.message         = _( "Multiple library symbols link to this footprint." );
            return result;
        }
        else if( linked.size() == 1 )
        {
            // Single but weak candidate.
            if( m_options.askBeforeWeakMatches )
            {
                result.needsUserChoice = true;
                result.message = _( "Only a weak library match was found for this footprint." );
                return result;
            }
            else
            {
                result.kind        = RESOLUTION_KIND::EXACT_LIBRARY;
                result.chosenLibId = linked.front().symbolLibId;
                result.message     = linked.front().matchReason;
                return result;
            }
        }
    }

    // --- Priority 3: heuristic fallback (ONLY after explicit links failed) ----------------
    if( m_options.allowFallbackSymbolGuessing )
    {
        LIB_ID fb = FallbackLibIdForPrefix( aIdentity.referencePrefix, aIdentity.padCount,
                                            aIdentity.value );

        if( fb.IsValid() )
        {
            result.kind             = RESOLUTION_KIND::FALLBACK;
            result.chosenLibId      = fb;
            result.isFallbackDevice = true;
            result.message.Printf( _( "Fallback mapping for prefix '%s'." ),
                                   aIdentity.referencePrefix );
            return result;
        }
    }

    // Nothing matched - the caller may offer manual selection.
    result.kind            = RESOLUTION_KIND::UNRESOLVED;
    result.needsUserChoice = true;
    result.message         = _( "No library symbol could be resolved for this footprint." );
    return result;
}
