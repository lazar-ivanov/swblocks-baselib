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

#ifndef __UTEST_TESTSESSIONHEADERVALUES_H_
#define __UTEST_TESTSESSIONHEADERVALUES_H_

#include <baselib/httpclient/ClientSession.h>
#include <baselib/httpclient/HeaderProfile.h>

#include <baselib/http/HeaderList.h>

#include <baselib/core/Uri.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>
#include <vector>

#include <utests/baselib/Utf.h>

/************************************************************************
 * The values a session computes for a profile's marked names, and where they go - the L7-F note
 * (notes/plans/issues/l7-f-wiring-design.md), 3.5, 3.7 and 3.8
 *
 * Pure: SessionHeaders' functions, driven with the values a request task would hand them - the
 * sec-fetch-site walk's step among them, on hosts no certificate is needed for. Which hop gets
 * which value is the request task's, and the wire cases carry that (TestSessionFetchSite.h); here
 * is what the functions make of what they are given.
 *
 * The ladder's deviation for a family whose rule is not Chromium's - Firefox divides 1.0 by the
 * count, and the session repeats the ladder's last step - is the report's to list, which is
 * L7-G's (the note, 3.8); what is asserted here is the value the session sends.
 */

namespace utest
{
    namespace sessionheaders
    {
        typedef bl::httpclient::SessionHeaders                                  headers_t;

        /**
         * @brief A header list as "name: value" lines in order, one per field
         */

        inline auto linesOf( SAA_in const bl::http::HeaderList& headers ) -> std::string
        {
            std::string lines;

            for( std::size_t i = 0U; i < headers.size(); ++i )
            {
                lines += headers.at( i ).name();
                lines += ": ";
                lines += headers.at( i ).value();
                lines += "\n";
            }

            return lines;
        }

        inline auto makeHeader(
            SAA_in          const std::string&                                  name,
            SAA_in          const std::string&                                  value,
            SAA_in_opt      const bool                                          isComputed = false
            )
            -> bl::httpclient::ProfileHeader
        {
            bl::httpclient::ProfileHeader header;

            header.name = name;
            header.value = value;
            header.isComputed = isComputed;

            return header;
        }

        /**
         * @brief A kind profile with the four computed names and a literal between each, in the
         * order a browser's navigation sends them
         */

        inline auto computedKindProfile() -> bl::httpclient::HeaderProfileForKind
        {
            bl::httpclient::HeaderProfileForKind profile;

            profile.defaultHeaders.push_back( makeHeader( "host", "", true ) );
            profile.defaultHeaders.push_back( makeHeader( "user-agent", "UA/1" ) );
            profile.defaultHeaders.push_back( makeHeader( "accept-encoding", "", true ) );
            profile.defaultHeaders.push_back( makeHeader( "accept-language", "en-US,en;q=0.9", true ) );
            profile.defaultHeaders.push_back( makeHeader( "sec-fetch-site", "none", true ) );
            profile.defaultHeaders.push_back( makeHeader( "priority", "u=0, i" ) );

            return profile;
        }

        inline auto ladderOf( SAA_in const std::size_t steps ) -> std::vector< std::string >
        {
            /*
             * Chromium's rule, as L7-E derives it: 0.9 down to 0.1 in tenths
             */

            static const char* const g_steps[] =
            {
                "0.9", "0.8", "0.7", "0.6", "0.5", "0.4", "0.3", "0.2", "0.1",
            };

            std::vector< std::string > ladder;

            for( std::size_t i = 0U; i < steps && i < BL_ARRAY_SIZE( g_steps ); ++i )
            {
                ladder.push_back( g_steps[ i ] );
            }

            return ladder;
        }

    } // sessionheaders

} // utest

/**
 * @brief The caller's languages are basic language ranges of RFC 4647 2.1 - what Accept-Language
 * carries (RFC 9110 12.5.4)
 */

UTF_AUTO_TEST_CASE( SessionHeaders_LanguagesAreBasicLanguageRangesTests )
{
    using namespace utest::sessionheaders;

    const char* const accepted[] =
    {
        "*", "en", "EN", "en-US", "zh-Hant-TW", "de-1996", "x-private", "sgn-BE-FR", "abcdefgh", "en-abcdefgh",
    };

    std::string wrong;

    for( std::size_t i = 0U; i < BL_ARRAY_SIZE( accepted ); ++i )
    {
        if( ! headers_t::isLanguageRange( accepted[ i ] ) )
        {
            wrong += std::string( "[" ) + accepted[ i ] + "] ";
        }
    }

    UTF_REQUIRE_EQUAL( wrong, std::string() );

    /*
     * Everything that would change the list's structure or is not a range at all: a list
     * separator, a q parameter, white space, an empty subtag at either end or in the middle, a
     * digit in the primary subtag, a subtag longer than eight, a wildcard which is not alone
     * (an extended range, which Accept-Language does not take), and anything not ASCII
     */

    const char* const refused[] =
    {
        "", "-", "en-", "-en", "en--US", "en,fr", "en;q=0.5", "en US", " en", "en\t", "e1", "1en",
        "abcdefghi", "en-abcdefghi", "*-US", "en-*", "**", "en_US", "en.US", "\xc3\xa9n",
    };

    for( std::size_t i = 0U; i < BL_ARRAY_SIZE( refused ); ++i )
    {
        if( headers_t::isLanguageRange( refused[ i ] ) )
        {
            wrong += std::string( "[" ) + refused[ i ] + "] ";
        }
    }

    UTF_REQUIRE_EQUAL( wrong, std::string() );
}

/**
 * @brief The caller's languages under a profile's ladder: the first bare, then the ladder's steps,
 * and past its end the last step again (the note, 3.8, its Q5 (ii))
 */

UTF_AUTO_TEST_CASE( SessionHeaders_AcceptLanguageFollowsTheLadderTests )
{
    using namespace utest::sessionheaders;

    typedef std::vector< std::string > list_t;

    /*
     * Nothing to render from: no languages, or more than one and no step to render the second
     * with - the profile's literal is sent then
     */

    UTF_REQUIRE_EQUAL( headers_t::acceptLanguageValue( list_t(), ladderOf( 9U ) ), std::string() );

    list_t two;

    two.push_back( "en-US" );
    two.push_back( "en" );

    UTF_REQUIRE_EQUAL( headers_t::acceptLanguageValue( two, list_t() ), std::string() );

    /*
     * One language needs no step
     */

    UTF_REQUIRE_EQUAL( headers_t::acceptLanguageValue( list_t( 1U, "fr-CH" ), list_t() ), std::string( "fr-CH" ) );

    /*
     * The two-language value every source recorded, byte for byte
     */

    UTF_REQUIRE_EQUAL( headers_t::acceptLanguageValue( two, ladderOf( 9U ) ), std::string( "en-US,en;q=0.9" ) );

    /*
     * Eleven languages under Chromium's nine steps: the tenth and eleventh get the last step,
     * 0.1, which is Chromium's own rule
     */

    list_t eleven;

    for( std::size_t i = 0U; i < 11U; ++i )
    {
        eleven.push_back( "l" + std::string( 1U, static_cast< char >( 'a' + i ) ) );
    }

    UTF_REQUIRE_EQUAL(
        headers_t::acceptLanguageValue( eleven, ladderOf( 9U ) ),
        std::string(
            "la,lb;q=0.9,lc;q=0.8,ld;q=0.7,le;q=0.6,lf;q=0.5,lg;q=0.4,lh;q=0.3,li;q=0.2,lj;q=0.1,lk;q=0.1"
            )
        );

    /*
     * Firefox's one captured step, 0.5, under three languages: the step repeats. Firefox itself
     * would send 0.7 and 0.3 - the deviation L7-G's report lists
     */

    list_t three( two );

    three.push_back( "de" );

    UTF_REQUIRE_EQUAL(
        headers_t::acceptLanguageValue( three, list_t( 1U, "0.5" ) ),
        std::string( "en-US,en;q=0.5,de;q=0.5" )
        );

    /*
     * The steps are tokens and go out as written
     */

    UTF_REQUIRE_EQUAL(
        headers_t::acceptLanguageValue( two, list_t( 1U, "0.900" ) ),
        std::string( "en-US,en;q=0.900" )
        );
}

/**
 * @brief The sec-fetch-site walk over a chain's URLs, on hosts no certificate is needed for: a
 * declaration of same-site speaks for its host alone, a same-origin hop leaves the value as it is,
 * and cross-site, once reached, stays (the note, 3.10; Fetch Metadata 2.3)
 */

UTF_AUTO_TEST_CASE( SessionHeaders_FetchSiteWalksTheChainTests )
{
    using namespace bl;
    using namespace utest::sessionheaders;

    const auto initiator = net::Uri::parse( "https://a.example/" ).origin();

    /*
     * Walks a chain from the request's start, as the request task does - one step per hop
     */

    const auto walk = [ &initiator ](
        SAA_in          const std::vector< std::string >&                       urls,
        SAA_in          const std::string&                                      sameSiteHost,
        SAA_in          const bool                                              hasInitiator
        )
        -> std::string
    {
        std::string current = hasInitiator ? headers_t::fetchSiteSameOrigin() : std::string();
        std::string trail;

        for( std::size_t i = 0U; i < urls.size(); ++i )
        {
            current = headers_t::nextFetchSite(
                current,
                net::Uri::parse( urls[ i ] ),
                hasInitiator ? initiator : std::string(),
                sameSiteHost
                );

            trail += ( current.empty() ? std::string( "<literal>" ) : current ) + " ";
        }

        return trail;
    };

    std::vector< std::string > chain;

    chain.push_back( "https://a.example/start" );
    chain.push_back( "https://b.example/declared" );
    chain.push_back( "https://a.example/back-home" );
    chain.push_back( "https://c.example/third-host" );
    chain.push_back( "https://b.example/declared-again" );
    chain.push_back( "https://a.example/home-again" );

    /*
     * Declared same-site for b.example: same-site there, unmoved by the hop back to the
     * initiator's origin, cross-site on the third host and from then on - the declared host
     * included
     */

    UTF_REQUIRE_EQUAL(
        walk( chain, "b.example", true ),
        std::string( "same-origin same-site same-site cross-site cross-site cross-site " )
        );

    /*
     * Undeclared, the first other host is cross-site
     */

    UTF_REQUIRE_EQUAL(
        walk( chain, std::string(), true ),
        std::string( "same-origin cross-site cross-site cross-site cross-site cross-site " )
        );

    /*
     * No initiator: nothing to walk from, and every hop sends the profile's literal
     */

    UTF_REQUIRE_EQUAL(
        walk( chain, "b.example", false ),
        std::string( "<literal> <literal> <literal> <literal> <literal> <literal> " )
        );

    /*
     * The origin is scheme, host and effective port, so another port is another origin, and a
     * declaration for the initiator's own host makes it same-site; a default port spelled out is
     * the same origin
     */

    std::vector< std::string > ports;

    ports.push_back( "https://a.example:443/explicit-default-port" );
    ports.push_back( "https://a.example:8443/another-port" );

    UTF_REQUIRE_EQUAL( walk( ports, std::string(), true ), std::string( "same-origin cross-site " ) );
    UTF_REQUIRE_EQUAL( walk( ports, "a.example", true ), std::string( "same-origin same-site " ) );
}

/**
 * @brief Each computed name goes out with its computed value in the marker's position, and with
 * its literal when there is nothing to compute from - host is left out then (the note, 3.7)
 */

UTF_AUTO_TEST_CASE( SessionHeaders_ComputedNamesTakeTheMarkersPositionTests )
{
    using namespace bl;
    using namespace utest::sessionheaders;

    const auto profile = computedKindProfile();

    std::vector< std::string > codings;

    codings.push_back( "gzip" );
    codings.push_back( "br" );

    headers_t::ComputedValues computed;

    computed.host = "localhost:8443";
    computed.acceptLanguage = "fr-CH,fr;q=0.9";
    computed.secFetchSite = "cross-site";

    UTF_REQUIRE_EQUAL(
        linesOf(
            headers_t::buildRequestHeaders(
                http::HeaderList(),
                &profile,
                codings,
                codings,
                false /* isStrict */,
                std::string() /* jarCookieValue */,
                computed
                )
            ),
        std::string(
            "host: localhost:8443\n"
            "user-agent: UA/1\n"
            "accept-encoding: gzip, br\n"
            "accept-language: fr-CH,fr;q=0.9\n"
            "sec-fetch-site: cross-site\n"
            "priority: u=0, i\n"
            )
        );

    /*
     * Nothing computed: the two literals, and no host - the driver writes the hop's own Host
     */

    UTF_REQUIRE_EQUAL(
        linesOf(
            headers_t::buildRequestHeaders(
                http::HeaderList(),
                &profile,
                codings,
                codings,
                false /* isStrict */,
                std::string() /* jarCookieValue */
                )
            ),
        std::string(
            "user-agent: UA/1\n"
            "accept-encoding: gzip, br\n"
            "accept-language: en-US,en;q=0.9\n"
            "sec-fetch-site: none\n"
            "priority: u=0, i\n"
            )
        );
}

/**
 * @brief A caller's own value for a computed name wins, in the marker's position, except for
 * accept-encoding, which stays the session's (the note, 3.7, R1-9) - also when the session sends
 * none (CS-15)
 */

UTF_AUTO_TEST_CASE( SessionHeaders_CallerValueWinsExceptAcceptEncodingTests )
{
    using namespace bl;
    using namespace utest::sessionheaders;

    const auto profile = computedKindProfile();

    std::vector< std::string > codings;

    codings.push_back( "gzip" );

    headers_t::ComputedValues computed;

    computed.host = "localhost:8443";
    computed.acceptLanguage = "fr-CH";
    computed.secFetchSite = "cross-site";

    http::HeaderList caller;

    caller.append( std::string( "Sec-Fetch-Site" ), std::string( "same-origin" ) );
    caller.append( std::string( "Host" ), std::string( "example.com" ) );
    caller.append( std::string( "Accept-Language" ), std::string( "de" ) );
    caller.append( std::string( "Accept-Encoding" ), std::string( "identity" ) );
    caller.append( std::string( "Priority" ), std::string( "u=3" ) );

    UTF_REQUIRE_EQUAL(
        linesOf(
            headers_t::buildRequestHeaders(
                caller,
                &profile,
                codings,
                codings,
                false /* isStrict */,
                std::string() /* jarCookieValue */,
                computed
                )
            ),
        std::string(
            "host: example.com\n"
            "user-agent: UA/1\n"
            "accept-encoding: gzip\n"
            "accept-language: de\n"
            "sec-fetch-site: same-origin\n"
            "priority: u=3\n"
            )
        );

    /*
     * With no coding registered and the session not strict, the session sends no accept-encoding,
     * and the caller's does not go out in its place (CS-15); strict, the profile's list goes out
     * exactly, whatever is registered, and the caller's is dropped as before
     */

    const std::vector< std::string > none;

    UTF_REQUIRE_EQUAL(
        linesOf(
            headers_t::buildRequestHeaders(
                caller,
                &profile,
                codings,
                none,
                false /* isStrict */,
                std::string() /* jarCookieValue */,
                computed
                )
            ),
        std::string(
            "host: example.com\n"
            "user-agent: UA/1\n"
            "accept-language: de\n"
            "sec-fetch-site: same-origin\n"
            "priority: u=3\n"
            )
        );

    UTF_REQUIRE_EQUAL(
        linesOf(
            headers_t::buildRequestHeaders(
                caller,
                &profile,
                codings,
                none,
                true /* isStrict */,
                std::string() /* jarCookieValue */,
                computed
                )
            ),
        std::string(
            "host: example.com\n"
            "user-agent: UA/1\n"
            "accept-encoding: gzip\n"
            "accept-language: de\n"
            "sec-fetch-site: same-origin\n"
            "priority: u=3\n"
            )
        );
}

/**
 * @brief Every name goes out as the kind's http1CaseMap spells it - the profile's, the caller's
 * own and the Cookie - and a name the map does not hold as written (the note, 3.5)
 */

UTF_AUTO_TEST_CASE( SessionHeaders_NamesAreRenderedThroughTheCaseMapTests )
{
    using namespace bl;
    using namespace utest::sessionheaders;

    auto profile = computedKindProfile();

    profile.http1CaseMap[ "host" ] = "Host";
    profile.http1CaseMap[ "user-agent" ] = "User-Agent";
    profile.http1CaseMap[ "accept-language" ] = "Accept-Language";
    profile.http1CaseMap[ "sec-fetch-site" ] = "Sec-Fetch-Site";
    profile.http1CaseMap[ "x-caller" ] = "X-Caller";
    profile.http1CaseMap[ "cookie" ] = "Cookie";

    headers_t::ComputedValues computed;

    computed.host = "localhost:8443";

    http::HeaderList caller;

    caller.append( std::string( "x-caller" ), std::string( "1" ) );
    caller.append( std::string( "x-unmapped" ), std::string( "2" ) );

    UTF_REQUIRE_EQUAL(
        linesOf(
            headers_t::buildRequestHeaders(
                caller,
                &profile,
                std::vector< std::string >(),
                std::vector< std::string >(),
                false /* isStrict */,
                std::string( "sid=1" ) /* jarCookieValue */,
                computed
                )
            ),
        std::string(
            "Host: localhost:8443\n"
            "User-Agent: UA/1\n"
            "Accept-Language: en-US,en;q=0.9\n"
            "Sec-Fetch-Site: none\n"
            "priority: u=0, i\n"
            "X-Caller: 1\n"
            "x-unmapped: 2\n"
            "Cookie: sid=1\n"
            )
        );

    /*
     * No profile: every name as the caller wrote it, and the session's Cookie as it always was
     */

    UTF_REQUIRE_EQUAL(
        linesOf(
            headers_t::buildRequestHeaders(
                caller,
                nullptr,
                std::vector< std::string >(),
                std::vector< std::string >(),
                false /* isStrict */,
                std::string( "sid=1" ) /* jarCookieValue */,
                computed
                )
            ),
        std::string(
            "x-caller: 1\n"
            "x-unmapped: 2\n"
            "cookie: sid=1\n"
            )
        );
}

#endif /* __UTEST_TESTSESSIONHEADERVALUES_H_ */
