/*
 * This file is part of the swblocks-baselib library.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef __UTEST_TESTSESSIONPROFILEREGISTRY_H_
#define __UTEST_TESTSESSIONPROFILEREGISTRY_H_

#include <baselib/httpclient/impersonation/TlsClientProfile.h>
#include <baselib/httpclient/ClientSession.h>
#include <baselib/httpclient/ClientConnection.h>

#include <baselib/http2/Http2Profile.h>

#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <set>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <utests/baselib/Utf.h>

/************************************************************************
 * The session's profile registry - the L7-F note (notes/plans/issues/l7-f-wiring-design.md), 3.0
 * and 3.1
 *
 * Pure: the registry is driven directly, with entries that carry no context, so nothing here needs
 * OpenSSL or a socket. What is asserted is what a connection key resolves to - an entry per layer
 * CONTENT, named "<id>#<n>", bounded, and never removed.
 *
 * THE CANONICAL TEXT IS WHAT KEEPS TWO LAYERS APART, so every field of each layer is changed in turn
 * and must make a new entry. And because a field added to either struct later would be left out of
 * the text silently, each struct's field count is asserted here as well, by brace initialization:
 * a new field fails that assertion until the text and the case both cover it.
 */

namespace utest
{
    namespace sessionregistry
    {
        typedef bl::httpclient::SessionProfileRegistry                          registry_t;
        typedef bl::httpclient::impersonation::TlsClientProfile                 tls_profile_t;
        typedef bl::http2::Http2Profile                                         http2_profile_t;

        /**
         * @brief Converts to the type of any field - see hasExactlyFields( )
         *
         * Declared only: it is used in unevaluated operands
         */

        struct AnyField
        {
            template
            <
                typename T
            >
            operator T() const;
        };

        template
        <
            typename T,
            typename... FIELDS
        >
        class IsBraceInitializable
        {
            template
            <
                typename U
            >
            static auto test( int ) -> decltype( U{ std::declval< FIELDS >()... }, std::true_type() );

            template
            <
                typename U
            >
            static auto test( ... ) -> std::false_type;

        public:

            static const bool value = decltype( test< T >( 0 ) )::value;
        };

        /**
         * @brief Whether an aggregate's braces take N initializers - the first N of its fields
         */

        template
        <
            std::size_t N,
            typename T,
            typename... FIELDS
        >
        struct IsInitializableWithT
        {
            static const bool value = IsInitializableWithT< N - 1U, T, FIELDS..., AnyField >::value;
        };

        template
        <
            typename T,
            typename... FIELDS
        >
        struct IsInitializableWithT< 0U, T, FIELDS... >
        {
            static const bool value = IsBraceInitializable< T, FIELDS... >::value;
        };

        /**
         * @brief Whether an aggregate has exactly N fields: its braces take N initializers and
         * refuse N + 1
         *
         * Every field of the structs asked about converts from AnyField. A field added later is
         * caught either way: clang warns about the field the N initializers leave out, which this
         * build makes an error, and gcc, which does not warn in this unevaluated operand (gcc
         * 15.2, measured), takes N + 1, so the case fails
         */

        template
        <
            typename T,
            std::size_t N
        >
        bool hasExactlyFields()
        {
            return IsInitializableWithT< N, T >::value && ! IsInitializableWithT< N + 1U, T >::value;
        }

        inline auto emptyEntry() -> registry_t::TlsEntry
        {
            return registry_t::TlsEntry();
        }

        inline auto tlsWithSuite( SAA_in const std::string& suite ) -> tls_profile_t
        {
            tls_profile_t profile;

            profile.cipherSuitesTls13.push_back( suite );

            return profile;
        }

        inline auto http2WithIncrement( SAA_in const std::uint32_t increment ) -> http2_profile_t
        {
            http2_profile_t profile;

            profile.connectionWindowUpdateIncrement = increment;

            return profile;
        }

        inline auto priorityFrame(
            SAA_in          const std::uint32_t                                 streamId,
            SAA_in          const std::uint32_t                                 dependency,
            SAA_in          const std::uint8_t                                  weight,
            SAA_in          const bool                                          isExclusive
            )
            -> bl::http2::Http2PriorityFrame
        {
            bl::http2::Http2PriorityFrame frame;

            frame.streamId = streamId;
            frame.streamDependency = dependency;
            frame.weight = weight;
            frame.exclusive = isExclusive;

            return frame;
        }

    } // sessionregistry

} // utest

/**
 * @brief An entry per layer content: two profiles under one id with different TLS content get two
 * entries and two names, and two equal layers share one (the L7-F note, 3.1)
 */

UTF_AUTO_TEST_CASE( SessionProfileRegistry_EntriesAreKeyedOnLayerContentTests )
{
    using namespace bl;
    using namespace utest::sessionregistry;

    registry_t registry;

    const auto http2 = http2WithIncrement( 1000U );

    const auto first = registry.add( "chrome", tlsWithSuite( "TLS_AES_128_GCM_SHA256" ), emptyEntry(), http2 );

    UTF_REQUIRE_EQUAL( first.first, std::string( "chrome#1" ) );
    UTF_REQUIRE_EQUAL( first.second, std::string( "chrome#1" ) );

    /*
     * The same id with other TLS content: a second TLS entry, and the HTTP/2 layer, which is
     * equal, still names the first one's entry
     */

    const auto second = registry.add( "chrome", tlsWithSuite( "TLS_CHACHA20_POLY1305_SHA256" ), emptyEntry(), http2 );

    UTF_REQUIRE_EQUAL( second.first, std::string( "chrome#2" ) );
    UTF_REQUIRE_EQUAL( second.second, std::string( "chrome#1" ) );

    UTF_REQUIRE_EQUAL( registry.tlsEntries(), 2U );
    UTF_REQUIRE_EQUAL( registry.http2Entries(), 1U );

    /*
     * Another id with the first one's layers: no entry is added, and the names are the ones the
     * layers were first held under - a name reads as the profile which brought the content
     */

    const auto third = registry.add( "edge", tlsWithSuite( "TLS_AES_128_GCM_SHA256" ), emptyEntry(), http2 );

    UTF_REQUIRE_EQUAL( third.first, std::string( "chrome#1" ) );
    UTF_REQUIRE_EQUAL( third.second, std::string( "chrome#1" ) );

    UTF_REQUIRE_EQUAL( registry.tlsEntries(), 2U );
    UTF_REQUIRE_EQUAL( registry.http2Entries(), 1U );

    /*
     * And an entry already held keeps the context it was first made with: the entry handed in
     * for content the registry holds is not taken
     */

    registry_t::TlsEntry held;

    held.alpnOffer.push_back( "h2" );

    const auto fourth = registry.add( "edge2", tlsWithSuite( "TLS_AES_256_GCM_SHA384" ), held, http2 );

    UTF_REQUIRE_EQUAL( fourth.first, std::string( "edge2#3" ) );

    registry_t::TlsEntry other;

    other.alpnOffer.push_back( "http/1.1" );

    const auto fifth = registry.add( "edge3", tlsWithSuite( "TLS_AES_256_GCM_SHA384" ), other, http2 );

    UTF_REQUIRE_EQUAL( fifth.first, std::string( "edge2#3" ) );

    const auto entry = registry.tlsEntry( "edge2#3" );

    UTF_REQUIRE( entry );
    UTF_REQUIRE( entry -> alpnOffer == std::vector< std::string >( 1U, "h2" ) );
}

/**
 * @brief Every field of each layer, changed in turn, makes a new entry - and each layer's field
 * count is pinned, so a field added later cannot be left out of the canonical text unnoticed
 */

UTF_AUTO_TEST_CASE( SessionProfileRegistry_EveryLayerFieldMakesANewEntryTests )
{
    using namespace bl;
    using namespace utest::sessionregistry;

    /*
     * THE PINS. A field added to any of these structs changes its count and fails here; the
     * answer is to add it to SessionProfileRegistryT::canonicalTextOf( ) and to the variations
     * below, then to move the count
     */

    UTF_REQUIRE( ( hasExactlyFields< tls_profile_t, 10U >() ) );
    UTF_REQUIRE( ( hasExactlyFields< httpclient::impersonation::TlsGroup, 2U >() ) );
    UTF_REQUIRE( ( hasExactlyFields< http2_profile_t, 12U >() ) );
    UTF_REQUIRE( ( hasExactlyFields< http2::Http2Setting, 2U >() ) );
    UTF_REQUIRE( ( hasExactlyFields< http2::Http2PriorityFrame, 4U >() ) );
    UTF_REQUIRE( ( hasExactlyFields< http2::Http2HeadersPriority, 4U >() ) );

    /*
     * The TLS layer: every field and sub-field of TlsClientProfile, each variation on its own
     */

    std::vector< tls_profile_t > tlsVariations;

    tls_profile_t tls;

    tlsVariations.push_back( tls );

    tls = tls_profile_t(); tls.cipherSuitesTls12.push_back( "A" ); tlsVariations.push_back( tls );
    tls = tls_profile_t(); tls.cipherSuitesTls13.push_back( "A" ); tlsVariations.push_back( tls );

    tls = tls_profile_t();
    tls.cipherSuitesTls12.push_back( "A" );
    tls.cipherSuitesTls12.push_back( "B" );
    tlsVariations.push_back( tls );

    tls = tls_profile_t(); tls.cipherSuitesTls12.push_back( "AB" ); tlsVariations.push_back( tls );

    {
        httpclient::impersonation::TlsGroup group;

        group.name = "x25519";

        tls = tls_profile_t(); tls.groups.push_back( group ); tlsVariations.push_back( tls );

        group.keyShare = true;

        tls = tls_profile_t(); tls.groups.push_back( group ); tlsVariations.push_back( tls );
    }

    tls = tls_profile_t(); tls.signatureAlgorithms.push_back( "A" ); tlsVariations.push_back( tls );
    tls = tls_profile_t(); tls.alpnProtocols.push_back( "A" ); tlsVariations.push_back( tls );
    tls = tls_profile_t(); tls.sessionTicket = true; tlsVariations.push_back( tls );
    tls = tls_profile_t(); tls.statusRequest = true; tlsVariations.push_back( tls );
    tls = tls_profile_t(); tls.signedCertificateTimestamp = true; tlsVariations.push_back( tls );
    tls = tls_profile_t(); tls.padding = true; tlsVariations.push_back( tls );
    tls = tls_profile_t(); tls.encryptThenMac = true; tlsVariations.push_back( tls );

    /*
     * The HTTP/2 layer: every field and sub-field of Http2Profile
     */

    std::vector< http2_profile_t > http2Variations;

    http2_profile_t h2;

    http2Variations.push_back( h2 );

    {
        http2::Http2Setting setting;

        setting.id = 1U;
        setting.value = 1U;

        h2 = http2_profile_t(); h2.settings.push_back( setting ); http2Variations.push_back( h2 );

        setting.value = 2U;

        h2 = http2_profile_t(); h2.settings.push_back( setting ); http2Variations.push_back( h2 );

        setting.id = 3U;

        h2 = http2_profile_t(); h2.settings.push_back( setting ); http2Variations.push_back( h2 );
    }

    h2 = http2_profile_t(); h2.connectionWindowUpdateIncrement = 1U; http2Variations.push_back( h2 );
    h2 = http2_profile_t(); h2.windowUpdateThreshold = 1U; http2Variations.push_back( h2 );

    h2 = http2_profile_t(); h2.idleStreamPriorities.push_back( priorityFrame( 3U, 0U, 200U, false ) ); http2Variations.push_back( h2 );
    h2 = http2_profile_t(); h2.idleStreamPriorities.push_back( priorityFrame( 5U, 0U, 200U, false ) ); http2Variations.push_back( h2 );
    h2 = http2_profile_t(); h2.idleStreamPriorities.push_back( priorityFrame( 3U, 1U, 200U, false ) ); http2Variations.push_back( h2 );
    h2 = http2_profile_t(); h2.idleStreamPriorities.push_back( priorityFrame( 3U, 0U, 100U, false ) ); http2Variations.push_back( h2 );
    h2 = http2_profile_t(); h2.idleStreamPriorities.push_back( priorityFrame( 3U, 0U, 200U, true ) ); http2Variations.push_back( h2 );

    h2 = http2_profile_t(); h2.headersPriority.isSet = true; http2Variations.push_back( h2 );
    h2 = http2_profile_t(); h2.headersPriority.streamDependency = 3U; http2Variations.push_back( h2 );
    h2 = http2_profile_t(); h2.headersPriority.weight = 41U; http2Variations.push_back( h2 );
    h2 = http2_profile_t(); h2.headersPriority.exclusive = true; http2Variations.push_back( h2 );

    h2 = http2_profile_t(); h2.pseudoHeaderOrder.push_back( http2::Http2PseudoHeader::Method ); http2Variations.push_back( h2 );
    h2 = http2_profile_t(); h2.pseudoHeaderOrder.push_back( http2::Http2PseudoHeader::Path ); http2Variations.push_back( h2 );

    h2 = http2_profile_t(); h2.hpackEncoderTableSize = 1U; http2Variations.push_back( h2 );
    h2 = http2_profile_t(); h2.hpackIndexingPolicy = http2::HpackIndexingPolicy::NeverIndexed; http2Variations.push_back( h2 );
    h2 = http2_profile_t(); h2.hpackSensitiveFields = http2::HpackSensitiveFields::IndexAsAnyOther; http2Variations.push_back( h2 );
    h2 = http2_profile_t(); h2.hpackPseudoHeaders = http2::HpackPseudoHeaders::OnlyAuthority; http2Variations.push_back( h2 );
    h2 = http2_profile_t(); h2.hpackPseudoHeaders = http2::HpackPseudoHeaders::PathIsLiteral; http2Variations.push_back( h2 );
    h2 = http2_profile_t(); h2.cookieCrumbling = true; http2Variations.push_back( h2 );
    h2 = http2_profile_t(); h2.livenessCheck = http2::LivenessCheck::NoPing; http2Variations.push_back( h2 );

    /*
     * Each variation is a text of its own, and a registry given them all holds one entry per
     * variation - for both layers, through the same add( ) a session's profile( ) calls
     */

    std::set< std::string > tlsTexts;

    for( std::size_t i = 0U; i < tlsVariations.size(); ++i )
    {
        tlsTexts.insert( registry_t::canonicalTextOf( tlsVariations[ i ] ) );
    }

    UTF_REQUIRE_EQUAL( tlsTexts.size(), tlsVariations.size() );

    std::set< std::string > http2Texts;

    for( std::size_t i = 0U; i < http2Variations.size(); ++i )
    {
        http2Texts.insert( registry_t::canonicalTextOf( http2Variations[ i ] ) );
    }

    UTF_REQUIRE_EQUAL( http2Texts.size(), http2Variations.size() );

    registry_t registry;

    for( std::size_t i = 0U; i < tlsVariations.size(); ++i )
    {
        ( void ) registry.add( "tls", tlsVariations[ i ], emptyEntry(), http2Variations[ 0 ] );

        UTF_REQUIRE_EQUAL( registry.tlsEntries(), i + 1U );
    }

    for( std::size_t i = 1U; i < http2Variations.size(); ++i )
    {
        ( void ) registry.add( "h2", tlsVariations[ 0 ], emptyEntry(), http2Variations[ i ] );

        UTF_REQUIRE_EQUAL( registry.http2Entries(), i + 1U );
    }

    UTF_REQUIRE_EQUAL( registry.tlsEntries(), tlsVariations.size() );
}

/**
 * @brief The registry holds at most MAX_ENTRIES_PER_LAYER distinct layers of each kind, and a
 * refusal adds neither layer (the L7-F note, 3.0, its Q7)
 */

UTF_AUTO_TEST_CASE( SessionProfileRegistry_HoldsAtMostItsBoundTests )
{
    using namespace bl;
    using namespace utest::sessionregistry;

    const std::size_t bound = registry_t::MAX_ENTRIES_PER_LAYER;

    UTF_REQUIRE_EQUAL( bound, 64U );

    registry_t registry;

    const auto http2 = http2WithIncrement( 1U );

    for( std::size_t i = 0U; i < bound; ++i )
    {
        ( void ) registry.add(
            "p",
            tlsWithSuite( "S" + utils::lexical_cast< std::string >( i ) ),
            emptyEntry(),
            http2
            );
    }

    UTF_REQUIRE_EQUAL( registry.tlsEntries(), bound );
    UTF_REQUIRE_EQUAL( registry.http2Entries(), 1U );

    /*
     * One TLS layer more is refused, naming the bound - and the HTTP/2 layer that came with it,
     * which would have been new, is not added either
     */

    UTF_REQUIRE_THROW_MESSAGE(
        registry.add( "p", tlsWithSuite( "one more" ), emptyEntry(), http2WithIncrement( 2U ) ),
        NotSupportedException,
        "A session holds at most 64 distinct TLS layers of browser profiles"
        );

    UTF_REQUIRE_EQUAL( registry.tlsEntries(), bound );
    UTF_REQUIRE_EQUAL( registry.http2Entries(), 1U );

    /*
     * At the bound, content already held still names its entry: nothing new is added
     */

    const auto held = registry.add( "q", tlsWithSuite( "S0" ), emptyEntry(), http2 );

    UTF_REQUIRE_EQUAL( held.first, std::string( "p#1" ) );
    UTF_REQUIRE_EQUAL( held.second, std::string( "p#1" ) );

    /*
     * And the HTTP/2 layer has a bound of its own, on the same terms
     */

    registry_t other;

    for( std::size_t i = 0U; i < bound; ++i )
    {
        ( void ) other.add(
            "p",
            tlsWithSuite( "S" ),
            emptyEntry(),
            http2WithIncrement( static_cast< std::uint32_t >( i + 1U ) )
            );
    }

    UTF_REQUIRE_THROW_MESSAGE(
        other.add( "p", tlsWithSuite( "new" ), emptyEntry(), http2WithIncrement( 1000U ) ),
        NotSupportedException,
        "A session holds at most 64 distinct HTTP/2 layers of browser profiles"
        );

    UTF_REQUIRE_EQUAL( other.tlsEntries(), 1U );
    UTF_REQUIRE_EQUAL( other.http2Entries(), bound );
}

/**
 * @brief A key resolves only the names the registry holds, and the h2-only marker never hides
 * one (the L7-F note, 3.0 and 3.2)
 */

UTF_AUTO_TEST_CASE( SessionProfileRegistry_KeysResolveOnlyTheirOwnNamesTests )
{
    using namespace bl;
    using namespace utest::sessionregistry;

    registry_t registry;

    const auto names = registry.add( "p", tlsWithSuite( "S" ), emptyEntry(), http2WithIncrement( 7U ) );

    /*
     * A name the registry does not hold, empty or not, resolves to nothing - the session's own
     * configuration then applies, as for every id before a profile
     */

    UTF_REQUIRE( ! registry.tlsEntry( std::string() ) );
    UTF_REQUIRE( ! registry.http2Entry( std::string() ) );
    UTF_REQUIRE( ! registry.tlsEntry( "p" ) );
    UTF_REQUIRE( ! registry.http2Entry( "p#2" ) );

    UTF_REQUIRE( registry.tlsEntry( names.first ) );

    const auto http2 = registry.http2Entry( names.second );

    UTF_REQUIRE( http2 );
    UTF_REQUIRE_EQUAL( http2 -> connectionWindowUpdateIncrement.value(), 7U );

    /*
     * The h2-only key appends its marker to the HTTP/2 name; the factory strips it before it asks.
     * A name ends in digits, so it never ends in the marker itself
     */

    httpclient::ConnectionKey key;

    key.http2ProfileId = names.second + httpclient::SessionHeaders::h2OnlyKeyMarker();

    UTF_REQUIRE( httpclient::SessionHeaders::isH2OnlyKey( key ) );
    UTF_REQUIRE_EQUAL( httpclient::SessionHeaders::http2ProfileIdOf( key ), names.second );

    key.http2ProfileId = names.second;

    UTF_REQUIRE( ! httpclient::SessionHeaders::isH2OnlyKey( key ) );
    UTF_REQUIRE_EQUAL( httpclient::SessionHeaders::http2ProfileIdOf( key ), names.second );

    /*
     * The session's own id with no profile is the marker alone, and strips to empty
     */

    key.http2ProfileId = httpclient::SessionHeaders::h2OnlyKeyMarker();

    UTF_REQUIRE_EQUAL( httpclient::SessionHeaders::http2ProfileIdOf( key ), std::string() );
}

#endif /* __UTEST_TESTSESSIONPROFILEREGISTRY_H_ */
