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

#ifndef __BL_OWNFAILURE_H_
#define __BL_OWNFAILURE_H_

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <exception>

namespace bl
{
    /**
     * @brief class OwnFailureT - a failure which several have to be told, as an exception of its own for each of them
     *
     * A connection fails once, and everybody who was on it, or waited for it, fails with that. So do the observers of
     * an observable. They cannot share the exception. A task adds to the one it fails with, as the facade does
     * ( SimpleHttp2Task.h ), and eh::diagnostic_information( ) writes into every link of the chain which it prints; and
     * each of them does both on a thread of its own
     */

    template
    <
        typename E = void
    >
    class OwnFailureT
    {
        BL_DECLARE_STATIC( OwnFailureT )

    private:

        enum : std::size_t
        {
            /**
             * @brief No chain is so long. What is behind that many links stays shared. Nobody writes into it, since the
             * formatter stops there too
             */

            MAX_DEPTH                                   = 32U,
        };

        static os::mutex                                                    g_lock;

        /**
         * @brief What a copy needs behind its making: causes of its own, and for the log nothing which may not go there
         */

        static void finishCopy(
            SAA_in          const eh::exception&                            copy,
            SAA_in          const std::size_t                               depth,
            SAA_in          const bool                                      isForLog
            )
        {
            if( isForLog && eh::get_error_info< eh::errinfo_http2_debug_data >( copy ) )
            {
                copy << eh::errinfo_http2_debug_data( "[REDACTED]" );
            }

            const auto* const nested = eh::get_error_info< eh::errinfo_nested_exception_ptr >( copy );

            if( nested && *nested && depth < MAX_DEPTH )
            {
                copy << eh::errinfo_nested_exception_ptr( copyOfLink( *nested, depth + 1U, isForLog ) );
            }
        }

        /**
         * @brief A link which cannot be cloned, as a text. What stands behind it is copied as any other
         *
         * The text is what this one link says of itself. In the log what( ) has to do, since the whole text could have
         * what may not go there
         */

        static auto textOfLink(
            SAA_in          const eh::exception&                            exception,
            SAA_in          const std::size_t                               depth,
            SAA_in          const bool                                      isForLog
            )
            -> std::exception_ptr
        {
            const auto* const standard = dynamic_cast< const std::exception* >( &exception );

            const auto copy =
                BL_EXCEPTION(
                    UnexpectedException(),
                    ! isForLog ?
                        boost::diagnostic_information( exception ) :
                        std::string( standard ? standard -> what() : "An exception which cannot be copied" )
                    );

            const auto* const nested = eh::get_error_info< eh::errinfo_nested_exception_ptr >( exception );

            if( nested && *nested && depth < MAX_DEPTH )
            {
                copy << eh::errinfo_nested_exception_ptr( copyOfLink( *nested, depth + 1U, isForLog ) );
            }

            return std::make_exception_ptr( copy );
        }

        static auto copyOfLink(
            SAA_in          const std::exception_ptr&                       link,
            SAA_in          const std::size_t                               depth,
            SAA_in          const bool                                      isForLog
            )
            -> std::exception_ptr
        {
            typedef boost::exception_detail::clone_base                     clone_base_t;

            try
            {
                cpp::safeRethrowException( link );
            }
            catch( const clone_base_t& e )
            {
                /*
                 * What BL_THROW and BL_EXCEPTION make
                 */

                cpp::SafeUniquePtr< const clone_base_t > copy;

                copy.reset( e.clone() );

                if( const auto* const infos = dynamic_cast< const eh::exception* >( copy.get() ) )
                {
                    finishCopy( *infos, depth, isForLog );
                }

                try
                {
                    copy -> rethrow();
                }
                catch( const clone_base_t& )
                {
                    return std::current_exception();
                }
            }
            catch( SystemException& e )
            {
                /*
                 * What SystemException::create( ) makes
                 */

                const auto copy = eh::enable_current_exception( e );

                finishCopy( copy, depth, isForLog );

                return std::make_exception_ptr( copy );
            }
            catch( eh::exception& e )
            {
                /*
                 * There is no way to copy this one: it was not thrown by the macros of the library. So what it says
                 * goes on as a text
                 */

                return textOfLink( e, depth, isForLog );
            }
            catch( ... )
            {
                /*
                 * Nothing is ever written into one which is not boost's
                 */
            }

            return link;
        }

        /**
         * @brief One copy at a time: it takes a reference on the error infos of the original, and that count is not
         * atomic
         *
         * A copy which fails ends the process, for want of memory for instance, or since a program's own exception
         * cannot be copied. Nobody can be told of the failure then. Decided by the maintainer on 2027-01-01 (D13 of
         * notes/plans/http2-branch-review-implementation-plan.md)
         */

        static auto copyOfChain(
            SAA_in_opt      const std::exception_ptr&                       failure,
            SAA_in          const bool                                      isForLog
            ) NOEXCEPT
            -> std::exception_ptr
        {
            std::exception_ptr copy;

            BL_NOEXCEPT_BEGIN()

            if( failure )
            {
                BL_MUTEX_GUARD( g_lock );

                copy = copyOfLink( failure, 0U /* depth */, isForLog );
            }

            BL_NOEXCEPT_END()

            return copy;
        }

    public:

        /**
         * @brief A copy of the whole chain, or null for null. Each link keeps its type, its message and its infos. One
         * which cannot be cloned becomes an UnexpectedException with the text of it, and only that link
         */

        static auto copyOf( SAA_in_opt const std::exception_ptr& failure ) NOEXCEPT -> std::exception_ptr
        {
            return copyOfChain( failure, false /* isForLog */ );
        }

        /**
         * @brief The same copy for a line of the log, where the text which a server has sent with its GOAWAY is left
         * out. It can be sensitive (RFC 9113 6.8), and the library promises to log it nowhere (http2-design.md)
         */

        static auto copyForLog( SAA_in_opt const std::exception_ptr& failure ) NOEXCEPT -> std::exception_ptr
        {
            return copyOfChain( failure, true /* isForLog */ );
        }
    };

    BL_DEFINE_STATIC_MEMBER( OwnFailureT, os::mutex, g_lock );

    typedef OwnFailureT<> OwnFailure;

} // bl

#endif /* __BL_OWNFAILURE_H_ */
