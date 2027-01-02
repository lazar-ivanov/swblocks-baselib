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

#ifndef __BL_DETAIL_DIAGNOSTICINFORMATION_H_
#define __BL_DETAIL_DIAGNOSTICINFORMATION_H_

#include <baselib/core/CPP.h>

#include <baselib/core/detail/BoostIncludeGuardPush.h>
#include <boost/exception/all.hpp>
#include <baselib/core/detail/BoostIncludeGuardPop.h>

#include <cstddef>
#include <exception>
#include <string>

/*
 * What an exception says of itself and of its causes, as a part of core/ErrorHandling.h
 *
 * It is a header of its own since CPP.h ends with it: the last words of a process (BL_NOEXCEPT_END( )) are the whole
 * text of the exception. So it may include nothing but CPP.h and Boost. ErrorHandling.h itself cannot stand at the end
 * of CPP.h, since it includes MessageBuffer.h, which begins with CPP.h
 */

namespace bl
{
    namespace eh
    {
        using boost::exception;
        using boost::error_info;
        using boost::get_error_info;

        typedef error_info< struct errinfo_nested_exception_ptr_, std::exception_ptr >  errinfo_nested_exception_ptr;

        namespace detail
        {
            using boost::diagnostic_information;

            enum : std::size_t
            {
                /**
                 * @brief How many causes behind an exception are written out. A chain can come back to itself, and
                 * behind as many links OwnFailure leaves them shared with other threads
                 */

                MAX_NESTED_EXCEPTIONS = 32U,
            };

            /**
             * @brief What is said of an exception which is no std::exception. Nothing can be asked of it
             */

            inline const char* aboutForeignException() NOEXCEPT
            {
                return "An exception which is no std::exception, and says nothing of itself\n";
            }

            /**
             * @brief Writes out a chain of causes. Where a link is missing or cannot be read, or behind too many of
             * them, it ends with words of its own
             */

            inline void writeNestedExceptions(
                SAA_inout       std::ostream&                                   os,
                SAA_in_opt      const errinfo_nested_exception_ptr::value_type* nested
                )
            {
                for( std::size_t i = 0U; nested; ++i )
                {
                    os << "Nested exception:\n";

                    if( MAX_NESTED_EXCEPTIONS == i )
                    {
                        os << "This one and the causes behind it are left out\n";

                        return;
                    }

                    const std::exception_ptr link = *nested;

                    nested = nullptr;

                    if( ! link )
                    {
                        os << "None, though there is a place for one\n";

                        return;
                    }

                    try
                    {
                        cpp::safeRethrowException( link );
                    }
                    catch( std::exception& e )
                    {
                        os << detail::diagnostic_information( e );

                        nested = get_error_info< errinfo_nested_exception_ptr >( e );
                    }
                    catch( ... )
                    {
                        /*
                         * The last branch, and the chain still holds the exception
                         */

                        os << aboutForeignException();
                    }
                }
            }

        } // detail

        /**
         * @brief All that an exception says of itself, and the same of each of its causes
         */

        template
        <
            typename T
        >
        std::string diagnostic_information( SAA_in const T& exception )
        {
            cpp::SafeOutputStringStream os;

            os << detail::diagnostic_information( exception );

            detail::writeNestedExceptions( os, get_error_info< errinfo_nested_exception_ptr >( exception ) );

            return os.str();
        }

        inline std::string diagnostic_information( SAA_in const std::exception_ptr& eptr )
        {
            try
            {
                cpp::safeRethrowException( eptr );
            }
            catch( std::exception& e )
            {
                return diagnostic_information( e );
            }
            catch( ... )
            {
                /*
                 * The last branch, and the caller still holds the exception
                 */

                return detail::aboutForeignException();
            }

            return std::string();
        }

        /**
         * @brief The same for the last words of a process
         */

        inline std::string unrecoverableErrorText( SAA_in const std::exception& exception ) NOEXCEPT
        {
            try
            {
                return diagnostic_information( exception );
            }
            catch( std::exception& )
            {
                /*
                 * For want of memory, as a rule. The process ends in any case, and what( ) of the exception has been
                 * said
                 */

                return std::string();
            }
        }

        /**
         * @brief The same for an exception which is held, and nothing where there is none
         */

        inline std::string unrecoverableErrorText( SAA_in_opt const std::exception_ptr& eptr ) NOEXCEPT
        {
            try
            {
                return eptr ? diagnostic_information( eptr ) : std::string();
            }
            catch( std::exception& )
            {
                /*
                 * As above
                 */

                return std::string();
            }
        }

    } // eh

} // bl

#endif /* __BL_DETAIL_DIAGNOSTICINFORMATION_H_ */
