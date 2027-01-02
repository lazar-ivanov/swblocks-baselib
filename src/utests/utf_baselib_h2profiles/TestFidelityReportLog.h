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

#ifndef __UTEST_TESTFIDELITYREPORTLOG_H_
#define __UTEST_TESTFIDELITYREPORTLOG_H_

#include <baselib/httpclient/impersonation/FidelityReport.h>

#include <baselib/core/Logging.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/ErrorHandling.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>

#include <utests/baselib/LogCollector.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * The log of a browser profile's fidelity report, when the report cannot be computed: the response
 * goes on, and the log has the failure whole (notes/plans/issues/l7-g-fidelity-report-design.md, and
 * "Error Handling" in AGENTS.md)
 *
 * The report is a stub, because a real one fails only when OpenSSL does or when memory runs out. The
 * cases of real reports are in utf_baselib_h2profiles5
 */

namespace utest
{
    namespace fidelityreportlog
    {
        /**
         * @brief A report which can be computed, or cannot
         */

        template
        <
            typename E = void
        >
        class ReportStubT : public bl::httpclient::impersonation::FidelityReport
        {
            BL_DECLARE_OBJECT_IMPL_ONEIFACE( ReportStubT, bl::httpclient::impersonation::FidelityReport )

        protected:

            const bool                                                          m_isFailing;
            const bl::httpclient::impersonation::FidelityReportParts            m_parts;
            mutable bl::cpp::ScalarTypeIniter< std::size_t >                    m_renderings;

            ReportStubT( SAA_in const bool isFailing )
                :
                m_isFailing( isFailing )
            {
            }

        public:

            virtual auto parts() const -> const bl::httpclient::impersonation::FidelityReportParts& OVERRIDE
            {
                return m_parts;
            }

            std::size_t renderings() const NOEXCEPT
            {
                return m_renderings;
            }

            virtual auto render() const -> std::string OVERRIDE
            {
                ++m_renderings.lvalue();

                BL_CHK_T(
                    true,
                    m_isFailing,
                    bl::UnexpectedException()
                        << bl::eh::errinfo_string_value( "what the failure knows" ),
                    BL_MSG()
                        << "the stub's report cannot be computed"
                    );

                return "the stub's report";
            }
        };

        typedef bl::om::ObjectImpl< ReportStubT<> > ReportStub;

    } // fidelityreportlog

} // utest

UTF_AUTO_TEST_CASE( FidelityReport_AFailureIsLoggedWholeAndFailsNobodyTests )
{
    using namespace bl;
    using namespace utest::fidelityreportlog;

    /*
     * What the log has got of one report
     */

    const auto logOnce = []( SAA_in const bool isFailing ) -> std::string
    {
        std::string log;

        {
            const Logging::LineLoggerPusher pushLogger(
                [ &log ](
                    SAA_in      const std::string&                              /* prefix */,
                    SAA_in      const std::string&                              text,
                    SAA_in      const bool                                      /* enableTimestamp */,
                    SAA_in      const Logging::Level                            /* level */
                    )
                    -> void
                {
                    log += text + "\n";
                }
                );

            const Logging::LevelPusher pushLevel( Logging::LL_TRACE, true /* global */ );

            httpclient::impersonation::FidelityReports::logOnce(
                "fidelity-report-log-failure",
                om::qi< httpclient::impersonation::FidelityReport >( ReportStub::createInstance( isFailing ) )
                );
        }

        return log;
    };

    const auto has = []( SAA_in const std::string& text, SAA_in const std::string& part ) -> bool
    {
        return std::string::npos != text.find( part );
    };

    const auto failure = logOnce( true /* isFailing */ );

    UTF_CHECK( has( failure, "could not be computed for the log" ) );
    UTF_CHECK( has( failure, "the stub's report cannot be computed" ) );
    UTF_CHECK( has( failure, "UnexpectedException" ) );
    UTF_CHECK( has( failure, "what the failure knows" ) );

    /*
     * The pair stays unmarked, so the next report of it is logged, and then no other
     */

    UTF_CHECK( has( logOnce( false /* isFailing */ ), "the stub's report" ) );
    UTF_CHECK( ! has( logOnce( false /* isFailing */ ), "the stub's report" ) );
}

/**
 * @brief The level of the report's log is a setting of the process, and nothing is computed while that level is off
 * (ISSUE-2 of notes/plans/issues/README.md)
 */

UTF_AUTO_TEST_CASE( FidelityReport_WhereItsLogGoesTests )
{
    using namespace bl;
    using namespace utest::fidelityreportlog;
    using bl::httpclient::impersonation::FidelityReport;
    using bl::httpclient::impersonation::FidelityReports;

    const std::string line( "The first fidelity report of a browser profile on this TLS backend:\nthe stub's report" );
    const std::string failure( "could not be computed for the log" );

    const auto before = FidelityReports::logLevel();

    UTF_CHECK_EQUAL( before, Logging::Level( Logging::LL_TRACE ) );

    BL_SCOPE_EXIT( { FidelityReports::logLevel( before ); } );

    const auto good = ReportStub::createInstance( false /* isFailing */ );
    const auto bad = ReportStub::createInstance( true /* isFailing */ );

    const auto logOnce = []( SAA_in const std::string& id, SAA_in const om::ObjPtr< ReportStub >& report ) -> void
    {
        FidelityReports::logOnce( id, om::qi< FidelityReport >( report ) );
    };

    /*
     * By default a log at debug level has nothing of it, and one at trace level has it once
     */

    {
        const utest::LogCollector log( Logging::LL_DEBUG );

        logOnce( "fidelity-report-log-where-a", good );

        UTF_CHECK_EQUAL( log.text(), std::string() );
        UTF_CHECK_EQUAL( good -> renderings(), 0U );
    }

    {
        const utest::LogCollector log( Logging::LL_TRACE );

        logOnce( "fidelity-report-log-where-a", good );
        logOnce( "fidelity-report-log-where-a", good );

        UTF_CHECK_EQUAL( log.levelOf( line ), Logging::Level( Logging::LL_TRACE ) );
        UTF_CHECK_EQUAL( log.count( line ), 1U );
        UTF_CHECK_EQUAL( good -> renderings(), 1U );
    }

    /*
     * At another level, both lines
     */

    FidelityReports::logLevel( Logging::LL_INFO );

    {
        const utest::LogCollector log( Logging::LL_INFO );

        logOnce( "fidelity-report-log-where-b", bad );
        logOnce( "fidelity-report-log-where-b", good );

        UTF_CHECK_EQUAL( log.levelOf( failure ), Logging::Level( Logging::LL_INFO ) );
        UTF_CHECK_EQUAL( log.levelOf( line ), Logging::Level( Logging::LL_INFO ) );
    }

    /*
     * Not at all. Nothing is marked either, so a later setting still gets it
     */

    FidelityReports::logLevel( Logging::LL_NONE );

    const auto rendered = good -> renderings();

    {
        const utest::LogCollector log( Logging::LL_TRACE );

        logOnce( "fidelity-report-log-where-c", good );

        UTF_CHECK_EQUAL( log.text(), std::string() );
        UTF_CHECK_EQUAL( good -> renderings(), rendered );
    }

    FidelityReports::logLevel( Logging::LL_DEBUG );

    {
        const utest::LogCollector log( Logging::LL_DEBUG );

        logOnce( "fidelity-report-log-where-c", good );

        UTF_CHECK_EQUAL( log.levelOf( line ), Logging::Level( Logging::LL_DEBUG ) );
    }

    /*
     * What is no level is refused, and changes nothing
     */

    UTF_CHECK_THROW( FidelityReports::logLevel( Logging::LL_LAST ), ArgumentException );
    UTF_CHECK_EQUAL( FidelityReports::logLevel(), Logging::Level( Logging::LL_DEBUG ) );
}

#endif /* __UTEST_TESTFIDELITYREPORTLOG_H_ */
