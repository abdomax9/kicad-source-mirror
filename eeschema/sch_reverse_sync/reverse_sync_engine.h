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
 * @file reverse_sync_engine.h
 *
 * @brief Top-level engine implementing "Update Schematic from PCB" (reverse sync).
 *
 * Responsibilities:
 *   - Fetch the board model through the existing MAIL_PCB_GET_NETLIST cross-frame channel.
 *   - Parse footprints into stable PCB_FOOTPRINT_IDENTITY objects.
 *   - Detect symbols that already exist (idempotency) using persistent fields, never UUIDs.
 *   - Resolve missing symbols through SYMBOL_RESOLVER (library links first, fallback last).
 *   - Create / update schematic symbols with UUID-safe persistent metadata fields.
 *   - Reconstruct connectivity as net labels.
 *   - Place everything deterministically and commit as a single undoable action.
 */

#pragma once

#include <functional>
#include <map>
#include <memory>
#include <vector>

#include <wx/string.h>

#include "reverse_sync_types.h"

class SCH_EDIT_FRAME;
class SCH_SYMBOL;
class SCH_SCREEN;
class SCH_SHEET_PATH;
class SCH_COMMIT;
class SYMBOL_RESOLVER;
class LIB_SYMBOL;


/**
 * Callback used by the engine to let the GUI resolve an ambiguous footprint by popping the
 * candidate-selection dialog.  Returns true if the user picked a symbol (filling @p aChosen),
 * false if the user skipped this footprint.  @p aApplyToAll is set when the choice should be
 * remembered for all identical footprint/value combinations.
 */
using CANDIDATE_PROMPT_FN =
        std::function<bool( const PCB_FOOTPRINT_IDENTITY& aIdentity,
                            const std::vector<SYMBOL_CANDIDATE>& aCandidates, LIB_ID& aChosen,
                            bool& aApplyToAll )>;


class REVERSE_SYNC_ENGINE
{
public:
    REVERSE_SYNC_ENGINE( SCH_EDIT_FRAME* aFrame, const REVERSE_SYNC_OPTIONS& aOptions );
    ~REVERSE_SYNC_ENGINE();

    /// Set the callback used to prompt the user for ambiguous symbols.
    void SetCandidatePrompt( CANDIDATE_PROMPT_FN aFn ) { m_candidatePrompt = std::move( aFn ); }

    /**
     * Fetch the PCB netlist payload from the board editor and parse it into footprint
     * identities.  Returns false (with a populated error) if the board is unavailable.
     */
    bool LoadFromPCB();

    /// Number of footprints discovered after LoadFromPCB().
    size_t FootprintCount() const { return m_footprints.size(); }

    /// Read-only access to the parsed footprints (for the preview / report).
    const std::vector<PCB_FOOTPRINT_IDENTITY>& Footprints() const { return m_footprints; }

    /**
     * Run the full reverse-sync operation: detect existing symbols, resolve and create the
     * missing ones, reconstruct net labels, and push a single commit.
     *
     * Must be called after LoadFromPCB().  Safe to run multiple times (idempotent).
     */
    REVERSE_SYNC_RESULT Run();

    const REVERSE_SYNC_RESULT& GetResult() const { return m_result; }

    /// Build a human-readable report (plain text) from the last Run().
    wxString BuildTextReport() const;

    /// Build an HTML report from the last Run().
    wxString BuildHtmlReport() const;

    /// Expose the parser so it can be unit tested independently of a board editor.
    static std::vector<PCB_FOOTPRINT_IDENTITY> ParsePcbNetlist( const std::string& aPayload,
                                                                std::vector<wxString>& aWarnings );

private:
    /// Index existing schematic symbols by their persistent PCB_REF / reference designator.
    void indexExistingSymbols();

    /// @return the existing symbol that already represents @p aIdentity, or nullptr.
    SCH_SYMBOL* findExistingSymbol( const PCB_FOOTPRINT_IDENTITY& aIdentity ) const;

    /// Create a schematic symbol from a resolved LIB_ID, set its fields and place it.
    SCH_SYMBOL* createSymbol( const PCB_FOOTPRINT_IDENTITY& aIdentity, const LIB_ID& aLibId,
                              const VECTOR2I& aPos, RESOLUTION_KIND aKind );

    /// Fill / refresh the persistent + visible fields of a generated symbol.
    void applyFields( SCH_SYMBOL* aSymbol, const PCB_FOOTPRINT_IDENTITY& aIdentity,
                      RESOLUTION_KIND aKind );

    /// Apply visibility preferences (hide helper fields / library names).
    void applyVisibility( SCH_SYMBOL* aSymbol );

    /// Reconstruct connectivity for all placed symbols as net labels next to their pins.
    void generateNetLabels( SCH_COMMIT& aCommit );

    /// Deterministic grid position for the Nth placed symbol in a given column band.
    VECTOR2I gridPosition( RESOLUTION_KIND aKind, const wxString& aPrefix );

private:
    SCH_EDIT_FRAME*                  m_frame;
    REVERSE_SYNC_OPTIONS             m_options;
    std::unique_ptr<SYMBOL_RESOLVER> m_resolver;

    std::vector<PCB_FOOTPRINT_IDENTITY> m_footprints;

    // ref (uppercased) -> existing symbol pointer
    std::map<wxString, SCH_SYMBOL*> m_existingByRef;

    // ref -> symbol pointer placed/used this run (for net-label generation)
    std::map<wxString, SCH_SYMBOL*> m_placedByRef;

    // Deterministic per-band placement counters.
    std::map<wxString, int> m_bandCounters;

    REVERSE_SYNC_RESULT m_result;
    wxString            m_sourceBoardName;

    CANDIDATE_PROMPT_FN m_candidatePrompt;
};
