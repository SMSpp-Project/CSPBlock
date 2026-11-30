/*--------------------------------------------------------------------------*/
/*-------------------------- File fake_backend.cpp -------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * A stand-in for the backend of FlatZincCSPSolver, by which the unit test
 * checks how the process is run on every system, MiniZinc being there or
 * not [see BSPar-fake.txt]. It ignores the FlatZinc file, its last
 * argument, and does what its first argument says:
 *
 * - "print": prints a solution of the 4 queens on the standard output, and
 *   on the standard error an assignment that is not one, which the Solver
 *   must not read;
 *
 * - "exit127": ends with 127, the status of a command that could not be run;
 *
 * - "tree": starts a copy of itself, which writes the file named by the
 *   second argument if it is still alive after 3 seconds, and waits for 120
 *   seconds, i.e., beyond any time limit of the test.
 *
 * \author Donato Meoli \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Donato Meoli
 */
/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include <chrono>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

// Boost.Process 1, as in FlatZincCSPSolver.cpp
#define BOOST_PROCESS_USE_STD_FS
#if __has_include( <boost/process/v1/child.hpp> )
 #include <boost/process/v1/child.hpp>
 #include <boost/process/v1/args.hpp>
 #include <boost/process/v1/exe.hpp>
 namespace bp = boost::process::v1;
#else
 #include <boost/process/child.hpp>
 #include <boost/process/args.hpp>
 #include <boost/process/exe.hpp>
 namespace bp = boost::process;
#endif

/*--------------------------------------------------------------------------*/
/*-------------------------------- MAIN ------------------------------------*/
/*--------------------------------------------------------------------------*/

int main( int argc , char ** argv )
{
 const std::string mode = argc > 1 ? argv[ 1 ] : "";

 if( mode == "print" ) {
  std::cout << "x0 = 2;\nx1 = 4;\nx2 = 1;\nx3 = 3;" << std::endl;
  std::cerr << "x0 = 1; (on the standard error, not read)" << std::endl;
  std::cout << "----------\n==========" << std::endl;
  return( 0 );
  }

 if( mode == "exit127" )
  return( 127 );

 if( ( mode == "tree" ) && ( argc > 2 ) ) {
  const std::vector< std::string > args = { "alive" , argv[ 2 ] };
  bp::child copy( bp::exe = std::string( argv[ 0 ] ) , bp::args = args );
  copy.detach();
  std::this_thread::sleep_for( std::chrono::seconds( 120 ) );
  return( 0 );
  }

 if( ( mode == "alive" ) && ( argc > 2 ) ) {
  std::this_thread::sleep_for( std::chrono::seconds( 3 ) );
  std::ofstream( argv[ 2 ] ) << "alive" << std::endl;
  return( 0 );
  }

 std::cerr << "fake_backend: unknown mode \"" << mode << "\"" << std::endl;
 return( 1 );
 }

/*--------------------------------------------------------------------------*/
/*------------------------ End File fake_backend.cpp -----------------------*/
/*--------------------------------------------------------------------------*/
