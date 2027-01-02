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

#ifndef __UTEST_TESTSESSIONBROWSERPROFILE_H_
#define __UTEST_TESTSESSIONBROWSERPROFILE_H_

#include <baselib/httpclient/impersonation/TlsProfileContext.h>
#include <baselib/httpclient/impersonation/BrowserProfile.h>
#include <baselib/httpclient/ClientSession.h>

#include <baselib/tasks/TcpSslStrandedStreams.h>
#include <baselib/tasks/TcpBaseTasks.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <utests/baselib/HttpClientSessionTlsTestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * ClientSession::profile( BrowserProfile ) on the TLS session - the L7-F note
 * (notes/plans/issues/l7-f-wiring-design.md), 3.0, 3.2, 3.4 and 3.6
 *
 * No socket: what is asserted is what the session holds afterwards - its ids, its header layer,
 * the registry's entries - and that every refusal leaves all of it as it was. That a connection
 * then carries those layers is TestSessionProfileWire.h's.
 *
 * THE CLEARTEXT SESSION'S REFUSAL IS ASSERTED WITHOUT A CLEARTEXT SESSION. A module which names
 * both sessions instantiates every policy-parameterized layer twice - the note's 6 measured that at
 * +6.41 MB clang debug and +9.51 MB gcc debug for a translation unit - and the modules which do name
 * the cleartext session are all over the 40 MB target already (utf_baselib_httpclient9 closed to
 * new cases by its own note). The refusal is two things, and each is asserted on its own: the
 * overload profile( ) dispatches to is chosen by the stream policy's isProtocolHandshakeNeeded,
 * which is false for the cleartext policies, and that overload throws without touching anything.
 * The second is reached through a probe over the TLS session, since the overload's body does not
 * depend on the policy.
 */

namespace utest
{
    namespace sessionbrowserprofile
    {
        typedef bl::httpclient::impersonation::BrowserProfile                   browser_profile_t;

        /**
         * @brief The TLS session with the cleartext session's overload of profile( BrowserProfile )
         * made callable - see the header comment
         */

        class CleartextRefusalProbe :
            public bl::httpclient::ClientSessionT< sessiontls::tls_stream_t >
        {
            BL_DECLARE_OBJECT_IMPL( CleartextRefusalProbe )

        public:

            typedef bl::httpclient::ClientSessionT< sessiontls::tls_stream_t >  base_type;

            void applyAsCleartext( SAA_in browser_profile_t profile )
            {
                base_type::applyBrowserProfile( std::false_type(), BL_PARAM_FWD( profile ) );
            }

        protected:

            CleartextRefusalProbe( SAA_in_opt bl::httpclient::ClientSessionConfig config =
                bl::httpclient::ClientSessionConfig() )
                :
                base_type( BL_PARAM_FWD( config ) )
            {
            }
        };

        typedef bl::om::ObjectImpl< CleartextRefusalProbe >                     CleartextRefusalProbeImpl;

        /**
         * @brief What a session holds of its profiles, for a case to compare before and after
         */

        struct SessionProfileState
        {
            std::string                                                         tlsProfileId;
            std::string                                                         http2ProfileId;
            std::string                                                         browserProfileId;
            std::string                                                         firstFetchHeader;

            std::size_t                                                         tlsEntries;
            std::size_t                                                         http2Entries;

            bool operator ==( SAA_in const SessionProfileState& other ) const
            {
                return
                    tlsProfileId == other.tlsProfileId &&
                    http2ProfileId == other.http2ProfileId &&
                    browserProfileId == other.browserProfileId &&
                    firstFetchHeader == other.firstFetchHeader &&
                    tlsEntries == other.tlsEntries &&
                    http2Entries == other.http2Entries;
            }
        };

        template
        <
            typename SESSION
        >
        inline auto stateOf( SAA_in const bl::om::ObjPtr< SESSION >& session ) -> SessionProfileState
        {
            SessionProfileState state;

            state.tlsProfileId = session -> config().tlsProfileId;
            state.http2ProfileId = session -> config().http2ProfileId;

            const auto browser = session -> browserProfile();

            state.browserProfileId = browser ? browser -> id : std::string( "<none>" );

            const auto pos = session -> profile().byRequestKind.find( bl::httpclient::HttpRequestKind::Fetch );

            state.firstFetchHeader =
                pos == session -> profile().byRequestKind.end() || pos -> second.defaultHeaders.empty() ?
                    std::string( "<none>" ) :
                    pos -> second.defaultHeaders[ 0 ].name + ": " + pos -> second.defaultHeaders[ 0 ].value;

            state.tlsEntries = session -> profileRegistry().tlsEntries();
            state.http2Entries = session -> profileRegistry().http2Entries();

            return state;
        }

        inline auto describe( SAA_in const SessionProfileState& state ) -> std::string
        {
            return
                "tls=" + state.tlsProfileId +
                " http2=" + state.http2ProfileId +
                " browser=" + state.browserProfileId +
                " header=" + state.firstFetchHeader +
                " entries=" + bl::utils::lexical_cast< std::string >( state.tlsEntries ) +
                "/" + bl::utils::lexical_cast< std::string >( state.http2Entries );
        }

        /**
         * @brief A profile whose header layer says which profile it is, in its first Fetch header
         */

        inline auto namedProfile( SAA_in const std::string& id ) -> browser_profile_t
        {
            auto profile = sessionprofile::makeBrowserProfile( id );

            bl::httpclient::HeaderProfileForKind kind;

            kind.defaultHeaders.push_back( sessionprofile::profileHeader( "user-agent", id + "/1" ) );

            profile.headers = sessionprofile::fetchProfileOf( std::move( kind ) );

            return profile;
        }

    } // sessionbrowserprofile

} // utest

/**
 * @brief A browser profile's three layers land where the note puts them: the header layer in the
 * session's configuration, and the TLS and HTTP/2 layers in the registry, named by the session's
 * two ids (the note, 3.0, 3.3 and 3.6)
 */

UTF_AUTO_TEST_CASE( ClientSessionTls_BrowserProfileSetsItsLayersTests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::sessionbrowserprofile;

    const auto session = sessiontls::makeSession();

    BL_SCOPE_EXIT_WARN_ON_FAILURE(
        {
            session -> dispose();
        },
        "utest::sessionbrowserprofile::ClientSessionTls_BrowserProfileSetsItsLayersTests"
        );

    UTF_REQUIRE( ! session -> browserProfile() );

    const auto before = stateOf( session );

    UTF_REQUIRE_EQUAL( describe( before ), std::string( "tls= http2= browser=<none> header=<none> entries=0/0" ) );

    session -> profile( namedProfile( "p" ) );

    UTF_REQUIRE_EQUAL( describe( stateOf( session ) ), std::string( "tls=p#1 http2=p#1 browser=p header=user-agent: p/1 entries=1/1" ) );

    /*
     * What the factory will read for those names: a context of the TLS layer's own, the profile's
     * ALPN list as the session offers it, and the HTTP/2 layer
     */

    const auto tls = session -> profileRegistry().tlsEntry( "p#1" );

    UTF_REQUIRE( tls );
    UTF_REQUIRE( tls -> context );
    UTF_REQUIRE( tls -> alpnOffer == sessionprofile::listOf( "h2", "http/1.1" ) );

    const auto http2 = session -> profileRegistry().http2Entry( "p#1" );

    UTF_REQUIRE( http2 );
    UTF_REQUIRE_EQUAL( http2 -> connectionWindowUpdateIncrement.value(), 15663105U );

    /*
     * The same profile again changes nothing; one with the same TLS layer and another HTTP/2 layer
     * shares the TLS entry and adds an HTTP/2 one
     */

    session -> profile( namedProfile( "p" ) );

    UTF_REQUIRE_EQUAL( describe( stateOf( session ) ), std::string( "tls=p#1 http2=p#1 browser=p header=user-agent: p/1 entries=1/1" ) );

    auto other = namedProfile( "q" );

    other.http2.connectionWindowUpdateIncrement = 1000U;

    session -> profile( other );

    UTF_REQUIRE_EQUAL( describe( stateOf( session ) ), std::string( "tls=p#1 http2=q#2 browser=q header=user-agent: q/1 entries=1/2" ) );

    /*
     * profile( HeaderProfile ) afterwards replaces the header layer alone: the TLS and HTTP/2
     * layers stay in force, and browserProfile( ) still names the profile they came from (the
     * note, 3.6, its Q7)
     */

    httpclient::HeaderProfileForKind kind;

    kind.defaultHeaders.push_back( sessionprofile::profileHeader( "user-agent", "expert/1" ) );

    session -> profile( sessionprofile::fetchProfileOf( std::move( kind ) ) );

    UTF_REQUIRE_EQUAL( describe( stateOf( session ) ), std::string( "tls=p#1 http2=q#2 browser=q header=user-agent: expert/1 entries=1/2" ) );
}

/**
 * @brief Every refusal of profile( BrowserProfile ) comes before anything changes - the HTTP/2
 * engine's refusals of a client profile, the ALPN list's two refusals and
 * TlsProfileContext::create( )'s own (the note, 3.2, 3.4 and 3.6)
 */

UTF_AUTO_TEST_CASE( ClientSessionTls_BrowserProfileRefusalsChangeNothingTests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::sessionbrowserprofile;

    const auto session = sessiontls::makeSession();

    BL_SCOPE_EXIT_WARN_ON_FAILURE(
        {
            session -> dispose();
        },
        "utest::sessionbrowserprofile::ClientSessionTls_BrowserProfileRefusalsChangeNothingTests"
        );

    /*
     * A profile in force first, so that "as it was" is a state with something in it
     */

    session -> profile( namedProfile( "a" ) );

    const auto held = describe( stateOf( session ) );

    UTF_REQUIRE_EQUAL( held, std::string( "tls=a#1 http2=a#1 browser=a header=user-agent: a/1 entries=1/1" ) );

    /*
     * A stream identifier above http2::Globals::MAX_PROFILE_STREAM_ID, in an idle PRIORITY frame,
     * as a dependency, and in the HEADERS priority - a profile built in code, which no loader
     * bounded
     */

    {
        auto profile = namedProfile( "b" );

        http2::Http2PriorityFrame frame;

        frame.streamId = 257U;
        frame.weight = 200U;

        profile.http2.idleStreamPriorities.push_back( frame );

        UTF_REQUIRE_THROW_MESSAGE( session -> profile( profile ), ArgumentException, "names stream 257" );
        UTF_REQUIRE_EQUAL( describe( stateOf( session ) ), held );

        profile.http2.idleStreamPriorities[ 0 ].streamId = 3U;
        profile.http2.idleStreamPriorities[ 0 ].streamDependency = 256U;

        UTF_REQUIRE_THROW_MESSAGE( session -> profile( profile ), ArgumentException, "names stream 256" );
        UTF_REQUIRE_EQUAL( describe( stateOf( session ) ), held );

        profile.http2.idleStreamPriorities.clear();
        profile.http2.headersPriority.isSet = true;
        profile.http2.headersPriority.streamDependency = 300U;

        UTF_REQUIRE_THROW_MESSAGE( session -> profile( profile ), ArgumentException, "names stream 300" );
        UTF_REQUIRE_EQUAL( describe( stateOf( session ) ), held );

        /*
         * Two more of the engine's refusals of a client profile, made at the call as well: a
         * profile which advertises push, and one whose connection WINDOW_UPDATE would drive the
         * window past 2^31-1 (http2::Session::chkClientProfile( )). The others have their rows in
         * utf_baselib_h2core2's Session_AClientProfileIsCheckedWholeTests
         */

        {
            auto pushing = namedProfile( "b" );

            pushing.http2.settings[ 1 ] = sessionprofile::makeSetting( http2::Globals::SETTINGS_ENABLE_PUSH, 1U );

            UTF_REQUIRE_THROW_MESSAGE(
                session -> profile( pushing ),
                ArgumentException,
                "cannot advertise SETTINGS_ENABLE_PUSH"
                );
            UTF_REQUIRE_EQUAL( describe( stateOf( session ) ), held );

            auto overflowing = namedProfile( "b" );

            overflowing.http2.connectionWindowUpdateIncrement = 0x7FFFFFFFU;

            UTF_REQUIRE_THROW_MESSAGE( session -> profile( overflowing ), ArgumentException, "past 2^31-1" );
            UTF_REQUIRE_EQUAL( describe( stateOf( session ) ), held );
        }

        /*
         * At the bound itself it is accepted
         */

        profile.http2.headersPriority.streamDependency = 255U;

        session -> profile( profile );

        UTF_REQUIRE_EQUAL( session -> config().http2ProfileId, std::string( "b#2" ) );

        session -> profile( namedProfile( "a" ) );
    }

    const auto again = describe( stateOf( session ) );

    UTF_REQUIRE_EQUAL( again, std::string( "tls=a#1 http2=a#1 browser=a header=user-agent: a/1 entries=1/2" ) );

    /*
     * The profile's list, narrowed to the session's offer, has no h2 while the session's pool
     * rides each new connection's first request on HTTP/2, a bet it could not win
     */

    {
        auto profile = namedProfile( "c" );

        profile.tls.alpnProtocols = sessionprofile::listOf( "http/1.1" );

        UTF_REQUIRE_THROW_MESSAGE( session -> profile( profile ), NotSupportedException, "has no h2 while the session's pool rides" );
        UTF_REQUIRE_EQUAL( describe( stateOf( session ) ), again );

        /*
         * On a session whose caller turned the rider off there is no bet, and the same profile is
         * accepted - its connections offer http/1.1, and a streaming upload still takes the h2-only
         * key, whose offer is h2 alone (the note's 9 Q3 (B))
         */

        httpclient::ClientSessionConfig config;

        config.poolPolicy.ridePreface = false;

        const auto riderless = sessiontls::makeSession( config );

        BL_SCOPE_EXIT_WARN_ON_FAILURE(
            {
                riderless -> dispose();
            },
            "utest::sessionbrowserprofile::ClientSessionTls_BrowserProfileRefusalsChangeNothingTests"
            );

        riderless -> profile( profile );

        const auto entry = riderless -> profileRegistry().tlsEntry( riderless -> config().tlsProfileId );

        UTF_REQUIRE( entry );
        UTF_REQUIRE( entry -> alpnOffer == sessionprofile::listOf( "http/1.1" ) );
    }

    /*
     * A name the linked OpenSSL does not implement: TlsProfileContext::create( ) refuses it, and
     * the session is as it was - the context is built before the registry is asked
     */

    {
        auto profile = namedProfile( "d" );

        profile.tls.cipherSuitesTls13 = sessionprofile::listOf( "TLS_NOT_A_SUITE" );

        UTF_REQUIRE_THROW( session -> profile( profile ), SecurityException );
        UTF_REQUIRE_EQUAL( describe( stateOf( session ) ), again );
    }

    /*
     * Nothing in common with the session's offer: a session which offers h2 alone and a profile
     * which offers http/1.1 alone
     */

    const auto h2only = sessiontls::makeSession( sessionprofile::configOffering( sessionprofile::listOf( "h2" ) ) );

    BL_SCOPE_EXIT_WARN_ON_FAILURE(
        {
            h2only -> dispose();
        },
        "utest::sessionbrowserprofile::ClientSessionTls_BrowserProfileRefusalsChangeNothingTests"
        );

    {
        auto profile = namedProfile( "e" );

        profile.tls.alpnProtocols = sessionprofile::listOf( "http/1.1" );

        UTF_REQUIRE_THROW_MESSAGE( h2only -> profile( profile ), NotSupportedException, "names no protocol this session offers" );
        UTF_REQUIRE_EQUAL( describe( stateOf( h2only ) ), std::string( "tls= http2= browser=<none> header=<none> entries=0/0" ) );

        /*
         * The same profile with h2 in its list is narrowed to it, and accepted
         */

        profile.tls.alpnProtocols = sessionprofile::listOf( "http/1.1", "h2" );

        h2only -> profile( profile );

        const auto entry = h2only -> profileRegistry().tlsEntry( h2only -> config().tlsProfileId );

        UTF_REQUIRE( entry );
        UTF_REQUIRE( entry -> alpnOffer == sessionprofile::listOf( "h2" ) );
    }

    /*
     * A profile with no ALPN list keeps the session's own offer
     */

    {
        auto profile = namedProfile( "f" );

        profile.tls.alpnProtocols.clear();

        session -> profile( profile );

        const auto entry = session -> profileRegistry().tlsEntry( session -> config().tlsProfileId );

        UTF_REQUIRE( entry );
        UTF_REQUIRE( entry -> alpnOffer == session -> config().connectionConfig.alpnOffer );

        /*
         * Another TLS layer, so another context of its own beside the first profile's
         */

        const auto first = session -> profileRegistry().tlsEntry( "a#1" );

        UTF_REQUIRE( first );
        UTF_REQUIRE( entry -> context && first -> context && entry -> context != first -> context );
    }
}

/**
 * @brief The narrowing itself: the profile's list in the profile's order, less what the session
 * does not offer, and the session's offer for a profile with no list (the note, 3.4, its Q3 (B))
 */

UTF_AUTO_TEST_CASE( ClientSessionTls_AlpnOfferIsTheProfilesListNarrowedTests )
{
    using namespace bl;
    using namespace utest;

    typedef httpclient::ClientSessionT< sessiontls::tls_stream_t >          session_t;
    typedef std::vector< std::string >                                      list_t;

    const auto both = sessionprofile::listOf( "h2", "http/1.1" );

    UTF_REQUIRE( session_t::narrowedAlpnOffer( both, both ) == both );
    UTF_REQUIRE( session_t::narrowedAlpnOffer( sessionprofile::listOf( "http/1.1", "h2" ), both ) == sessionprofile::listOf( "http/1.1", "h2" ) );
    UTF_REQUIRE( session_t::narrowedAlpnOffer( both, sessionprofile::listOf( "h2" ) ) == sessionprofile::listOf( "h2" ) );
    UTF_REQUIRE( session_t::narrowedAlpnOffer( sessionprofile::listOf( "h3", "h2" ), both ) == sessionprofile::listOf( "h2" ) );
    UTF_REQUIRE( session_t::narrowedAlpnOffer( sessionprofile::listOf( "http/1.1" ), sessionprofile::listOf( "h2" ) ).empty() );
    UTF_REQUIRE( session_t::narrowedAlpnOffer( list_t(), both ) == both );
    UTF_REQUIRE( session_t::narrowedAlpnOffer( list_t(), list_t() ).empty() );
    UTF_REQUIRE( session_t::narrowedAlpnOffer( both, list_t() ).empty() );
}

/**
 * @brief The caller's languages: validated by the setter and by the constructor alike, a refused
 * one named by its position and never echoed (the note, 3.8)
 */

UTF_AUTO_TEST_CASE( ClientSessionTls_AcceptLanguagesAreValidatedTests )
{
    using namespace bl;
    using namespace utest;

    const auto session = sessiontls::makeSession();

    BL_SCOPE_EXIT_WARN_ON_FAILURE(
        {
            session -> dispose();
        },
        "utest::sessionbrowserprofile::ClientSessionTls_AcceptLanguagesAreValidatedTests"
        );

    UTF_REQUIRE( session -> acceptLanguages().empty() );

    std::vector< std::string > languages;

    languages.push_back( "en-US" );
    languages.push_back( "fr;q=1" );

    UTF_CHECK_EXCEPTION(
        session -> acceptLanguages( languages ),
        ArgumentException,
        []( SAA_in const ArgumentException& e ) -> bool
        {
            const std::string what( e.what() );

            return
                std::string::npos != what.find( "Accept-language language 1 is not a language range (RFC 4647 2.1)" ) &&
                std::string::npos == what.find( "fr;q=1" );
        }
        );

    UTF_REQUIRE( session -> acceptLanguages().empty() );

    std::vector< std::string > tooMany( static_cast< std::size_t >( httpclient::ClientSession::MAX_ACCEPT_LANGUAGES ) + 1U, "en" );

    UTF_REQUIRE_THROW_MESSAGE( session -> acceptLanguages( tooMany ), ArgumentException, "at most 32 accept-language languages" );

    UTF_REQUIRE( session -> acceptLanguages().empty() );

    tooMany.pop_back();

    session -> acceptLanguages( tooMany );

    UTF_REQUIRE_EQUAL( session -> acceptLanguages().size(), 32U );

    languages[ 1 ] = "fr";

    session -> acceptLanguages( languages );

    UTF_REQUIRE( session -> acceptLanguages() == languages );
    UTF_REQUIRE( session -> config().acceptLanguages == languages );

    /*
     * The constructor holds the configuration to the same rule
     */

    httpclient::ClientSessionConfig config;

    config.acceptLanguages.push_back( "en,fr" );

    UTF_REQUIRE_THROW_MESSAGE(
        sessiontls::makeSession( config ),
        ArgumentException,
        "Accept-language language 0 is not a language range (RFC 4647 2.1)"
        );
}

/**
 * @brief profile( BrowserProfile ) answers as TlsProfileContext::isSupported( ) does on this build
 * - the version numbers either side are TestTlsClientContext.h's, utf_baselib_h2profiles (the
 * note, 3.6, R1-17)
 */

UTF_AUTO_TEST_CASE( ClientSessionTls_BrowserProfileAnswersAsTheBuildSupportsTests )
{
    using namespace bl;
    using namespace utest;

    const auto session = sessiontls::makeSession();

    BL_SCOPE_EXIT_WARN_ON_FAILURE(
        {
            session -> dispose();
        },
        "utest::sessionbrowserprofile::ClientSessionTls_BrowserProfileAnswersAsTheBuildSupportsTests"
        );

    if( httpclient::impersonation::TlsProfileContext::isSupported() )
    {
        session -> profile( sessionprofile::makeBrowserProfile( "p" ) );

        UTF_REQUIRE( session -> browserProfile() );
    }
    else
    {
        UTF_REQUIRE_THROW_MESSAGE(
            session -> profile( sessionprofile::makeBrowserProfile( "p" ) ),
            NotSupportedException,
            "A browser profile requires OpenSSL 3.5 or later"
            );

        UTF_REQUIRE( ! session -> browserProfile() );
        UTF_REQUIRE_EQUAL( session -> profileRegistry().tlsEntries(), 0U );
    }
}

/**
 * @brief The cleartext session refuses a browser profile, chosen at compile time and changing
 * nothing - see the header comment for why it is asserted in two halves (the note, 3.6, its Q4)
 */

UTF_AUTO_TEST_CASE( ClientSession_CleartextRefusesABrowserProfileTests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::sessionbrowserprofile;

    /*
     * The dispatch: profile( BrowserProfile ) selects its overload by this constant of the
     * session's stream policy, so every cleartext session takes the refusing one
     */

    static_assert( ! tasks::TcpSocketAsyncStrandedBase::isProtocolHandshakeNeeded, "cleartext stranded policy" );
    static_assert( ! tasks::TcpSocketAsyncBase::isProtocolHandshakeNeeded, "cleartext policy" );
    static_assert( sessiontls::tls_stream_t::isProtocolHandshakeNeeded, "TLS stranded policy" );

    /*
     * The overload: it refuses and touches nothing
     */

    const auto probe = CleartextRefusalProbeImpl::createInstance();

    BL_SCOPE_EXIT_WARN_ON_FAILURE(
        {
            probe -> dispose();
        },
        "utest::sessionbrowserprofile::ClientSession_CleartextRefusesABrowserProfileTests"
        );

    UTF_REQUIRE_THROW_MESSAGE(
        probe -> applyAsCleartext( namedProfile( "p" ) ),
        NotSupportedException,
        "A cleartext session cannot carry a browser profile"
        );

    UTF_REQUIRE_EQUAL( describe( stateOf( probe ) ), std::string( "tls= http2= browser=<none> header=<none> entries=0/0" ) );
}

#endif /* __UTEST_TESTSESSIONBROWSERPROFILE_H_ */
