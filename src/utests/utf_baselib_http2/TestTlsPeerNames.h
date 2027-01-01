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

#ifndef __UTEST_TESTTLSPEERNAMES_H_
#define __UTEST_TESTTLSPEERNAMES_H_

#include <baselib/tasks/TcpSslBaseTasks.h>

#include <baselib/crypto/X509Cert.h>

#include <baselib/core/HostSpelling.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/ThreadPool.h>
#include <baselib/core/BaseIncludes.h>

#include <openssl/ssl.h>

#include <string>
#include <utility>
#include <vector>

#include <utests/baselib/Utf.h>

#include "TestTlsPeerVerification.h"

/************************************************************************
 * Which host a certificate is asked for, and which name the server is told - findings 16 and N28 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-29 of
 * notes/plans/http2-full-review-implementation-plan.md
 */

namespace utest
{
    namespace tlspeernames
    {
        /**
         * @brief A TLS task which connects to nothing, and says which server name its ClientHello would carry
         */

        template
        <
            typename E = void
        >
        class ServerNameProbeT : public bl::tasks::TcpSslSocketAsyncBase
        {
            BL_CTR_DEFAULT( ServerNameProbeT, protected )
            BL_DECLARE_OBJECT_IMPL( ServerNameProbeT )

        public:

            typedef bl::tasks::TcpSslSocketAsyncBase                            base_type;

            /**
             * @brief The name, or an empty text where none is sent
             */

            auto serverNameFor(
                SAA_in          const std::string&                              hostName,
                SAA_in          const bool                                      isNameSentAsWritten
                )
                -> std::string
            {
                auto& aioService = bl::ThreadPoolDefault::getDefault( base_type::getThreadPoolId() ) -> aioService();

                if( isNameSentAsWritten )
                {
                    base_type::attachStream(
                        base_type::stream_ref::attach(
                            new base_type::stream_t(
                                aioService,
                                hostName,
                                "443"                                           /* serviceName */,
                                nullptr                                         /* serverContext */
                                )
                            )
                        );

                    base_type::configureClientStream( hostName, isNameSentAsWritten );
                }
                else
                {
                    /*
                     * As every client does which copies no browser
                     */

                    base_type::createSocket( aioService, hostName, "443" /* serviceName */ );
                }

                const auto* const name = ::SSL_get_servername(
                    base_type::getStream().getStream().native_handle(),
                    TLSEXT_NAMETYPE_host_name
                    );

                return nullptr == name ? std::string() : std::string( name );
            }
        };

        typedef bl::om::ObjectImpl< ServerNameProbeT<> >                        ServerNameProbe;

    } // tlspeernames

} // utest

/**
 * @brief A host made of numbers alone is an IPv4 address in its usual spelling, or in an unusual one
 */

UTF_AUTO_TEST_CASE( HostSpelling_IPv4Tests )
{
    using namespace bl;

    typedef net::IPv4Spelling                                                   IPv4Spelling;

    const auto spellingOf = []( SAA_in const std::string& host ) -> IPv4Spelling
    {
        return net::ipv4SpellingOf( host.data(), host.data() + host.size() );
    };

    const auto chkAll = [ &spellingOf ](
        SAA_in          const std::vector< std::string >&                       hosts,
        SAA_in          const IPv4Spelling                                      expected
        ) -> void
    {
        for( const auto& host : hosts )
        {
            if( spellingOf( host ) != expected )
            {
                UTF_ERROR_MESSAGE( "The spelling of the host '" + host + "' is not what it should be" );
            }

            UTF_CHECK_EQUAL( net::isUnusualIPv4Spelling( host ), IPv4Spelling::Unusual == expected );
        }
    };

    chkAll(
        {
            "", ".", "..", "1..2", "1.2.3.4..", ".1", "node.1", "1e100.net", "example.com", "example.com.", "localhost",
            "0x", "0x.1", "0xg", "x1", "1.2.3.4a", "-1", "+1.2.3.4", "1.2.3.4 ", " 1.2.3.4", "1.2.3.4:80", "::1", "::", "1::2",
            "dead", "1.2.3.0x", std::string( "1.2.3.4\0", 8U ), std::string( "\0", 1U )
        },
        IPv4Spelling::None
        );

    chkAll( { "10.0.0.1", "127.0.0.1", "0.0.0.0", "255.255.255.255", "1.20.200.249" }, IPv4Spelling::Plain );

    chkAll(
        {
            "127.1", "0x7f000001", "0X7F000001", "010.0.0.1", "16909060", "1.2.3", "10.08.0.1", "127.0.0.1.", "256.1.1.1",
            "127.1.", "0", "0.", "1.2.3.4.5", "0x7f.0.0.1", "10.0.0.1000", "4294967296", "99999999999999999999.1.1.1"
        },
        IPv4Spelling::Unusual
        );

    /*
     * The edges of an octet, in each of the four places
     */

    for( std::size_t place = 0U; place < 4U; ++place )
    {
        const auto hostWith = [ place ]( SAA_in const std::string& octet ) -> std::string
        {
            std::string result;

            for( std::size_t i = 0U; i < 4U; ++i )
            {
                result += ( 0U == i ? "" : "." ) + ( i == place ? octet : std::string( "7" ) );
            }

            return result;
        };

        chkAll( { hostWith( "0" ), hostWith( "255" ) }, IPv4Spelling::Plain );
        chkAll( { hostWith( "00" ), hostWith( "256" ), hostWith( "07" ), hostWith( "0x7" ) }, IPv4Spelling::Unusual );
        chkAll( { hostWith( "a" ) }, IPv4Spelling::None );

        /*
         * Without its last number the text ends with a dot, and so it is an unusual spelling of three
         */

        chkAll( { hostWith( "" ) }, place < 3U ? IPv4Spelling::None : IPv4Spelling::Unusual );
    }

    /*
     * What can only be an address: made of numbers alone, however it is spelled, or with a colon
     */

    for( const auto* const host : { "10.0.0.1", "127.1", "10.0.0.1.", "::1", "::1.", "fe80::1%1" } )
    {
        UTF_CHECK( net::isAddressLiteral( host ) );
    }

    for( const auto* const host : { "", ".", "example.com", "node.1", "10.0.0.1.example.com" } )
    {
        UTF_CHECK( ! net::isAddressLiteral( host ) );
    }
}

/**
 * @brief What matches a certificate, and what does not although OpenSSL alone may say that it does
 */

UTF_AUTO_TEST_CASE( TlsPeerVerification_NamesWhichMatchNothingTests )
{
    using namespace bl;
    using namespace bl::crypto;
    using namespace bl::crypto::detail;

    const auto key = X509Cert::createPrivateKey();

    const auto certificateFor = [ &key ]( SAA_in const std::string& subjectAltName ) -> x509cert_ptr_t
    {
        auto certificate = X509Cert::createSelfSignedX509Cert(
            key,
            "US"                    /* country */,
            "My Company Ltd"        /* organization */,
            "unrelated.test"        /* commonName */,
            4                       /* serial */,
            1                       /* daysValid */
            );

        utest::tlspeer::addSubjectAltName( certificate, key, subjectAltName );

        return certificate;
    };

    const auto name = certificateFor( "DNS:example.com" );
    const auto address = certificateFor( "IP:10.0.0.1" );

    const auto withZero = []( SAA_in const std::string& before, SAA_in const std::string& behind ) -> std::string
    {
        return before + std::string( 1U, '\0' ) + behind;
    };

    UTF_CHECK( utest::tlspeer::matches( name, "example.com" ) );
    UTF_CHECK( utest::tlspeer::matches( name, "example.com." ) );
    UTF_CHECK( utest::tlspeer::matches( name, "EXAMPLE.com." ) );
    UTF_CHECK( utest::tlspeer::matches( address, "10.0.0.1" ) );

    /*
     * OpenSSL takes a zero octet at the end of a name for its end, and reads an address up to the first one
     */

    UTF_CHECK( ! utest::tlspeer::matches( name, withZero( "example.com", "" ) ) );
    UTF_CHECK( ! utest::tlspeer::matches( name, withZero( "example.com", "x" ) ) );
    UTF_CHECK( ! utest::tlspeer::matches( name, withZero( "example.com", "." ) ) );
    UTF_CHECK( ! utest::tlspeer::matches( address, withZero( "10.0.0.1", "" ) ) );
    UTF_CHECK( ! utest::tlspeer::matches( address, withZero( "10.0.0.1", "x" ) ) );

    /*
     * The resolver takes the first of these for 8.0.0.1. OpenSSL 3.0 and older take it for 10.0.0.1, so
     * only there did it match. The third one matched up to 1.1.1l, which reads no further than the fourth
     * number. Where they did not match they are controls, as the other two are with every version
     */

    UTF_CHECK( ! utest::tlspeer::matches( address, "010.0.0.1" ) );
    UTF_CHECK( ! utest::tlspeer::matches( address, "10.1" ) );
    UTF_CHECK( ! utest::tlspeer::matches( address, "10.0.0.1." ) );
    UTF_CHECK( ! utest::tlspeer::matches( address, "127.1." ) );

    /*
     * Nor does such a spelling match a certificate which has the same text for the name of a host. An address is
     * no name (RFC 6125 6.4), and the ones with a dot at the end are not to lose it and match either
     */

    UTF_CHECK( ! utest::tlspeer::matches( certificateFor( "DNS:127.1" ), "127.1" ) );
    UTF_CHECK( ! utest::tlspeer::matches( certificateFor( "DNS:10.0.0.1" ), "10.0.0.1." ) );
    UTF_CHECK( ! utest::tlspeer::matches( certificateFor( "DNS:::1" ), "::1." ) );

    /*
     * A name which begins with an address is a name. Up to 1.1.1l OpenSSL takes it for the address, so there the
     * first of these did match and the second did not. With a later one both are controls
     */

    UTF_CHECK( ! utest::tlspeer::matches( address, "10.0.0.1.example.com" ) );
    UTF_CHECK( utest::tlspeer::matches( certificateFor( "DNS:10.0.0.1.example.com" ), "10.0.0.1.example.com" ) );

    /*
     * OpenSSL takes a name which begins with a dot for a pattern, which every name below it fits
     */

    const auto www = certificateFor( "DNS:www.example.com" );

    UTF_CHECK( ! utest::tlspeer::matches( www, ".example.com" ) );
    UTF_CHECK( ! utest::tlspeer::matches( www, ".com" ) );
    UTF_CHECK( ! utest::tlspeer::matches( www, ".com." ) );

    UTF_CHECK( ! utest::tlspeer::matches( name, "." ) );
    UTF_CHECK( ! utest::tlspeer::matches( name, "example.com.." ) );
}

/**
 * @brief The server name is that of the host without a dot at the end, or as it was written where a browser is
 * copied, and an address has none, however it is spelled
 */

UTF_AUTO_TEST_CASE( TcpSslTask_WhichServerNameIsSentTests )
{
    using namespace utest::tlspeernames;

    struct Row
    {
        std::string                                                             hostName;
        std::string                                                             expected;
        std::string                                                             expectedAsWritten;
    };

    const Row rows[] =
    {
        { "example.com", "example.com", "example.com" },
        { "example.com.", "example.com", "example.com." },
        { "node.1", "node.1", "node.1" },
        { ".", "", "" },
        { "10.0.0.1", "", "" },
        { "10.0.0.1.", "", "" },
        { "127.1", "", "" },
        { "::1", "", "" },
        { "::1.", "", "" },
    };

    for( const auto& row : rows )
    {
        UTF_MESSAGE( "The host is '" + row.hostName + "'" );

        const auto probe = ServerNameProbe::createInstance();

        UTF_CHECK_EQUAL( probe -> serverNameFor( row.hostName, false /* isNameSentAsWritten */ ), row.expected );
        UTF_CHECK_EQUAL( probe -> serverNameFor( row.hostName, true /* isNameSentAsWritten */ ), row.expectedAsWritten );
    }

    /*
     * A connection without a host is refused. The resolver takes an empty one for this machine
     */

    for( const auto isNameSentAsWritten : { false, true } )
    {
        const auto probe = ServerNameProbe::createInstance();

        UTF_CHECK_THROW( probe -> serverNameFor( std::string(), isNameSentAsWritten ), bl::SystemException );
    }
}

#endif /* __UTEST_TESTTLSPEERNAMES_H_ */
