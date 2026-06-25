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

#include "pcb_sch_matcher.h"

#include <set>
#include <wx/tokenzr.h>

namespace PCB_SCH_MATCHER
{

wxString Normalize( const wxString& aStr )
{
    static const wxString stripChars = wxT( "/-_ .,:;()[]{}" );

    wxString out;
    out.reserve( aStr.length() );

    for( const wxUniChar& ch : aStr )
    {
        if( stripChars.Find( ch ) != wxNOT_FOUND )
            continue;

        out += wxString( ch ).Lower();
    }

    return out;
}


wxString ReferencePrefix( const wxString& aReference )
{
    wxString prefix;

    for( const wxUniChar& ch : aReference )
    {
        if( wxIsalpha( ch ) )
            prefix += ch;
        else
            break;
    }

    return prefix;
}


wxString FootprintItemName( const wxString& aFullFootprintId )
{
    int colon = aFullFootprintId.Find( ':', /* fromEnd */ true );

    if( colon == wxNOT_FOUND )
        return aFullFootprintId;

    return aFullFootprintId.Mid( colon + 1 );
}


wxString FootprintLibraryNickname( const wxString& aFullFootprintId )
{
    int colon = aFullFootprintId.Find( ':', /* fromEnd */ true );

    if( colon == wxNOT_FOUND )
        return wxEmptyString;

    return aFullFootprintId.Left( colon );
}


bool FootprintsMatch( const wxString& aPcbFootprintId, const wxString& aSymbolFootprintLink )
{
    if( aPcbFootprintId.IsEmpty() || aSymbolFootprintLink.IsEmpty() )
        return false;

    // 1) exact full-id match (case sensitive fast path)
    if( aPcbFootprintId == aSymbolFootprintLink )
        return true;

    // 2) normalised full-id match
    if( Normalize( aPcbFootprintId ) == Normalize( aSymbolFootprintLink ) )
        return true;

    // 3) item-name-only match (normalised) - tolerates a missing / different library nickname,
    //    which is the common case for Altium-imported footprints.
    const wxString pcbItem = Normalize( FootprintItemName( aPcbFootprintId ) );
    const wxString symItem = Normalize( FootprintItemName( aSymbolFootprintLink ) );

    if( !pcbItem.IsEmpty() && pcbItem == symItem )
        return true;

    return false;
}


bool ValuesMatch( const wxString& aValueA, const wxString& aValueB )
{
    if( aValueA.IsEmpty() || aValueB.IsEmpty() )
        return false;

    return Normalize( aValueA ) == Normalize( aValueB );
}


wxString SanitizeNetLabel( const wxString& aNetName )
{
    wxString trimmed = aNetName;
    trimmed.Trim( true ).Trim( false );

    if( trimmed.IsEmpty() )
        return wxEmptyString;

    wxString out;
    out.reserve( trimmed.length() );

    for( const wxUniChar& ch : trimmed )
    {
        // KiCad labels cannot contain whitespace or a handful of structural characters.
        if( ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' )
            out += '_';
        else if( ch == '{' || ch == '}' || ch == '~' )
            out += '_';
        else
            out += ch;
    }

    return out;
}


bool IsSwappablePassivePrefix( const wxString& aPrefix )
{
    static const std::set<wxString> passives = { wxT( "R" ), wxT( "C" ), wxT( "L" ),
                                                 wxT( "FB" ), wxT( "F" ) };

    return passives.count( aPrefix.Upper() ) > 0;
}

} // namespace PCB_SCH_MATCHER
