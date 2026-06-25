/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version.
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
 * @file test_reverse_sync_matcher.cpp
 *
 * Unit tests for the reverse-sync (Update Schematic from PCB) normalisation / matching
 * helpers, the fallback symbol mapping, and the PCB netlist parser.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <sch_reverse_sync/pcb_sch_matcher.h>
#include <sch_reverse_sync/symbol_resolver.h>
#include <sch_reverse_sync/reverse_sync_engine.h>

#include <lib_id.h>


BOOST_AUTO_TEST_SUITE( ReverseSyncMatcher )


BOOST_AUTO_TEST_CASE( Normalize_StripsSeparatorsAndCase )
{
    BOOST_CHECK_EQUAL( PCB_SCH_MATCHER::Normalize( "LMC6061IM/NOPB" ), "lmc6061imnopb" );
    BOOST_CHECK_EQUAL( PCB_SCH_MATCHER::Normalize( "LMC6061IM_NOPB" ), "lmc6061imnopb" );
    BOOST_CHECK_EQUAL( PCB_SCH_MATCHER::Normalize( "LMC6061IM-NOPB" ), "lmc6061imnopb" );
    BOOST_CHECK_EQUAL( PCB_SCH_MATCHER::Normalize( "lmc6061imnopb" ), "lmc6061imnopb" );
    BOOST_CHECK_EQUAL( PCB_SCH_MATCHER::Normalize( "R_0805" ), "r0805" );
    BOOST_CHECK_EQUAL( PCB_SCH_MATCHER::Normalize( "SOIC-8 (3.9mm)" ), "soic839mm" );
}


BOOST_AUTO_TEST_CASE( ReferencePrefix_Basic )
{
    BOOST_CHECK_EQUAL( PCB_SCH_MATCHER::ReferencePrefix( "R12" ), "R" );
    BOOST_CHECK_EQUAL( PCB_SCH_MATCHER::ReferencePrefix( "TP3" ), "TP" );
    BOOST_CHECK_EQUAL( PCB_SCH_MATCHER::ReferencePrefix( "U3A" ), "U" );
    BOOST_CHECK_EQUAL( PCB_SCH_MATCHER::ReferencePrefix( "R?" ), "R" );
    BOOST_CHECK_EQUAL( PCB_SCH_MATCHER::ReferencePrefix( "100" ), "" );
}


BOOST_AUTO_TEST_CASE( Footprint_SplitParts )
{
    BOOST_CHECK_EQUAL( PCB_SCH_MATCHER::FootprintItemName( "Resistor_SMD:R_0805" ), "R_0805" );
    BOOST_CHECK_EQUAL( PCB_SCH_MATCHER::FootprintItemName( "R_0805" ), "R_0805" );
    BOOST_CHECK_EQUAL( PCB_SCH_MATCHER::FootprintLibraryNickname( "Resistor_SMD:R_0805" ),
                       "Resistor_SMD" );
    BOOST_CHECK_EQUAL( PCB_SCH_MATCHER::FootprintLibraryNickname( "R_0805" ), "" );
}


BOOST_AUTO_TEST_CASE( FootprintsMatch_Tolerant )
{
    // exact
    BOOST_CHECK( PCB_SCH_MATCHER::FootprintsMatch( "Resistor_SMD:R_0805",
                                                   "Resistor_SMD:R_0805" ) );
    // missing nickname on one side -> item-name match
    BOOST_CHECK( PCB_SCH_MATCHER::FootprintsMatch( "Resistor_SMD:R_0805", "R_0805" ) );
    // normalized item names (Altium style vs KiCad style)
    BOOST_CHECK( PCB_SCH_MATCHER::FootprintsMatch( "Package_SO:SOIC-8", "soic8" ) );
    // different footprints must not match
    BOOST_CHECK( !PCB_SCH_MATCHER::FootprintsMatch( "Resistor_SMD:R_0805",
                                                    "Package_SO:SOIC-8" ) );
    // empty never matches
    BOOST_CHECK( !PCB_SCH_MATCHER::FootprintsMatch( "", "R_0805" ) );
}


BOOST_AUTO_TEST_CASE( SanitizeNetLabel )
{
    BOOST_CHECK_EQUAL( PCB_SCH_MATCHER::SanitizeNetLabel( "  GND  " ), "GND" );
    BOOST_CHECK_EQUAL( PCB_SCH_MATCHER::SanitizeNetLabel( "Net A" ), "Net_A" );
    BOOST_CHECK_EQUAL( PCB_SCH_MATCHER::SanitizeNetLabel( "" ), "" );
}


BOOST_AUTO_TEST_CASE( SwappablePassives )
{
    BOOST_CHECK( PCB_SCH_MATCHER::IsSwappablePassivePrefix( "R" ) );
    BOOST_CHECK( PCB_SCH_MATCHER::IsSwappablePassivePrefix( "c" ) );
    BOOST_CHECK( !PCB_SCH_MATCHER::IsSwappablePassivePrefix( "U" ) );
}


BOOST_AUTO_TEST_CASE( FallbackMapping )
{
    BOOST_CHECK( SYMBOL_RESOLVER::FallbackLibIdForPrefix( "R", 2, "10k" )
                         .GetLibItemName() == "R" );
    BOOST_CHECK( SYMBOL_RESOLVER::FallbackLibIdForPrefix( "C", 2, "100nF" )
                         .GetLibItemName() == "C" );
    BOOST_CHECK( SYMBOL_RESOLVER::FallbackLibIdForPrefix( "TP", 1, "TestPoint" )
                         .GetLibNickname() == "TestPoint" );

    // Connector with pad count -> Conn_01x04
    LIB_ID conn = SYMBOL_RESOLVER::FallbackLibIdForPrefix( "J", 4, "" );
    BOOST_CHECK_EQUAL( conn.GetLibNickname().wx_str(), "Connector_Generic" );
    BOOST_CHECK_EQUAL( conn.GetLibItemName().wx_str(), "Conn_01x04" );

    // Unknown prefix -> invalid
    BOOST_CHECK( !SYMBOL_RESOLVER::FallbackLibIdForPrefix( "ZZ", 1, "" ).IsValid() );
}


BOOST_AUTO_TEST_CASE( SessionKey_Stable )
{
    PCB_FOOTPRINT_IDENTITY id;
    id.fullFootprintId = "Package_SO:SOIC-8";
    id.value = "LMC6061IM/NOPB";
    id.referencePrefix = "U";
    id.padCount = 8;

    BOOST_CHECK_EQUAL( SYMBOL_RESOLVER::SessionKey( id ),
                       "soic8|lmc6061imnopb|u|8" );
}


BOOST_AUTO_TEST_CASE( ParsePcbNetlist_Basic )
{
    // Minimal pcb_netlist s-expression with two footprints and per-pad nets.
    const std::string payload =
            "(pcb_netlist (export (version D)"
            "  (ref R1 (fpid Resistor_SMD:R_0805) (value 10k)"
            "     (fields (field (name MPN) \"RC0805\"))"
            "     (nets (pin_net 1 VCC) (pin_net 2 Net-(R1-Pad2))))"
            "  (ref C1 (fpid Capacitor_SMD:C_0603) (value 100nF)"
            "     (nets (pin_net 1 Net-(R1-Pad2)) (pin_net 2 GND)))"
            "))";

    std::vector<wxString>               warnings;
    std::vector<PCB_FOOTPRINT_IDENTITY> fps =
            REVERSE_SYNC_ENGINE::ParsePcbNetlist( payload, warnings );

    BOOST_REQUIRE_EQUAL( fps.size(), 2u );

    BOOST_CHECK_EQUAL( fps[0].reference.wx_str(), "R1" );
    BOOST_CHECK_EQUAL( fps[0].fullFootprintId.wx_str(), "Resistor_SMD:R_0805" );
    BOOST_CHECK_EQUAL( fps[0].value.wx_str(), "10k" );
    BOOST_CHECK_EQUAL( fps[0].referencePrefix.wx_str(), "R" );
    BOOST_CHECK_EQUAL( fps[0].padCount, 2 );
    BOOST_CHECK_EQUAL( fps[0].mpn.wx_str(), "RC0805" );
    BOOST_CHECK_EQUAL( fps[0].padNets["1"].wx_str(), "VCC" );

    BOOST_CHECK_EQUAL( fps[1].reference.wx_str(), "C1" );
    BOOST_CHECK_EQUAL( fps[1].padNets["2"].wx_str(), "GND" );
}


BOOST_AUTO_TEST_SUITE_END()
