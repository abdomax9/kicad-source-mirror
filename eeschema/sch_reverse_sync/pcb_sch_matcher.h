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
 * @file pcb_sch_matcher.h
 *
 * @brief Pure string-normalisation and matching helpers used by the reverse-sync symbol
 *        resolver.  Kept free of GUI / frame dependencies so it can be unit tested.
 */

#pragma once

#include <wx/string.h>

namespace PCB_SCH_MATCHER
{
/**
 * Normalise an identifier for tolerant matching.
 *
 * Lower-cases the string and strips characters that vary between Altium / KiCad naming
 * conventions: '/', '-', '_', ' ', '.', ',', ':', ';', '(', ')', '[', ']', '{', '}'.
 *
 * Examples (all become "lmc6061imnopb"):
 *   - "LMC6061IM/NOPB"
 *   - "LMC6061IM_NOPB"
 *   - "LMC6061IM-NOPB"
 */
wxString Normalize( const wxString& aStr );

/**
 * Extract the leading alphabetic prefix of a reference designator.
 *
 * "R12"  -> "R"
 * "U3A"  -> "U"
 * "TP3"  -> "TP"
 * "R?"   -> "R"
 */
wxString ReferencePrefix( const wxString& aReference );

/**
 * Return only the item-name portion of a footprint identifier.
 *
 * "Resistor_SMD:R_0805" -> "R_0805"
 * "R_0805"              -> "R_0805"
 */
wxString FootprintItemName( const wxString& aFullFootprintId );

/**
 * Return only the library-nickname portion of a footprint identifier (may be empty).
 *
 * "Resistor_SMD:R_0805" -> "Resistor_SMD"
 * "R_0805"              -> ""
 */
wxString FootprintLibraryNickname( const wxString& aFullFootprintId );

/**
 * Tolerant equality of two footprint identifiers.
 *
 * Tries (in order): exact full-id match, normalised full-id match, item-name-only match
 * (normalised).  This deliberately allows a missing library nickname to still match by the
 * footprint name only, which is essential for Altium-imported boards.
 */
bool FootprintsMatch( const wxString& aPcbFootprintId, const wxString& aSymbolFootprintLink );

/**
 * Tolerant equality of two value / MPN strings using Normalize().
 */
bool ValuesMatch( const wxString& aValueA, const wxString& aValueB );

/**
 * Sanitise a raw PCB net name so it is a valid KiCad net label.
 *
 * Trims, replaces characters that would be illegal inside a label, and collapses whitespace.
 * Returns an empty string if nothing usable remains.
 */
wxString SanitizeNetLabel( const wxString& aNetName );

/**
 * @return true when @p aPrefix corresponds to a two-terminal passive whose pins may be swapped
 *         safely (R, C, L, Fuse, etc.).
 */
bool IsSwappablePassivePrefix( const wxString& aPrefix );
} // namespace PCB_SCH_MATCHER
