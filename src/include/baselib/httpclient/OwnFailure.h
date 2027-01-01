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

#ifndef __BL_HTTPCLIENT_OWNFAILURE_H_
#define __BL_HTTPCLIENT_OWNFAILURE_H_

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <exception>

namespace bl
{
    namespace httpclient
    {
        /**
         * @brief class OwnFailureT - a failure which several requests have to be told, as an exception of its own for
         * each of them
         *
         * A connection fails once, and everybody who was on it, or waited for it, fails with that. They cannot share
         * the exception. A task adds to the one it fails with, as the facade does ( SimpleHttp2Task.h ), and
         * eh::diagnostic_information( ) writes into every link of the chain which it prints; and each request does
         * both on a thread of its own. reactive::InputConnector copies what it hands on for the same reason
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
                 * @brief No chain is so long. What is behind that many links stays shared
                 */

                MAX_DEPTH                                   = 32U,
            };

            static os::mutex                                                    g_lock;

            static void copyNested(
                SAA_in          const eh::exception&                            copy,
                SAA_in          const std::size_t                               depth
                )
            {
                const auto* const nested = eh::get_error_info< eh::errinfo_nested_exception_ptr >( copy );

                if( nested && *nested && depth < MAX_DEPTH )
                {
                    copy << eh::errinfo_nested_exception_ptr( copyOfLink( *nested, depth + 1U ) );
                }
            }

            static auto copyOfLink(
                SAA_in          const std::exception_ptr&                       link,
                SAA_in          const std::size_t                               depth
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
                        copyNested( *infos, depth );
                    }

                    try
                    {
                        copy -> rethrow();
                    }
                    catch( ... )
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

                    copyNested( copy, depth );

                    return std::make_exception_ptr( copy );
                }
                catch( eh::exception& e )
                {
                    /*
                     * There is no way to copy this one, so what it says goes on as a text
                     */

                    return BL_MAKE_EXCEPTION_PTR( UnexpectedException(), BL_MSG() << eh::diagnostic_information( e ) );
                }
                catch( ... )
                {
                    /*
                     * Nothing is ever written into one which is not boost's
                     */
                }

                return link;
            }

        public:

            /**
             * @brief A copy of the whole chain, or null for null. Each link keeps its type, its message and its infos
             *
             * One copy at a time: it takes a reference on the error infos of the original, and that count is not atomic
             */

            static auto copyOf( SAA_in_opt const std::exception_ptr& failure ) -> std::exception_ptr
            {
                if( ! failure )
                {
                    return nullptr;
                }

                BL_MUTEX_GUARD( g_lock );

                return copyOfLink( failure, 0U /* depth */ );
            }
        };

        BL_DEFINE_STATIC_MEMBER( OwnFailureT, os::mutex, g_lock );

        typedef OwnFailureT<> OwnFailure;

    } // httpclient

} // bl

#endif /* __BL_HTTPCLIENT_OWNFAILURE_H_ */
