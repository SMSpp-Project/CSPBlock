/*--------------------------------------------------------------------------*/
/*-------------------------- File fake_backend.cpp -------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * A stand-in for the backend of FlatZincCSPSolver, by which the unit test
 * checks how the process is run on every system, MiniZinc being there or
 * not [see BSPar-process.txt]. It is called as a FlatZinc solver, with
 * the flags of FlatZinc and the FlatZinc file last, and does what its
 * first argument says:
 *
 * - "print": prints a solution of the 4 queens on the standard output, and
 *   on the standard error an assignment that is not one, which the Solver
 *   must not read;
 *
 * - "exit127": ends with 127, the status of a command that could not be run;
 *
 * - "tree": starts a copy of itself, found on the PATH by the shell (the
 *   name of this program and the second argument have no blank), which
 *   writes the file named by the second argument if it is still alive
 *   after 3 seconds, and waits for 120 seconds, i.e., beyond any time
 *   limit of the test;
 *
 * - "unsat": prints =====UNSATISFIABLE=====;
 *
 * - "echo": writes its arguments, one per line, and then the FlatZinc file
 *   into the file named by the second argument, and prints the solution of
 *   "print";
 *
 * - "stopped": waits for the time limit that its flag -t gives, in
 *   milliseconds, and prints the solution of "print" with the statistic
 *   objectiveBound=1, but not the end of the search, as a backend that its
 *   time limit stops;
 *
 * - "improve": prints the solution ( 3 , 1 , 4 , 2 ) of the 4 queens,
 *   waits for 5 seconds and prints that of "print";
 *
 * - "first": prints the solution of "print" if the file named by the second
 *   argument is not there, writing it, and otherwise copies the FlatZinc
 *   file into it and prints =====UNSATISFIABLE=====.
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
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

/*--------------------------------------------------------------------------*/
/*-------------------------------- MAIN ------------------------------------*/
/*--------------------------------------------------------------------------*/

int main( int argc , char ** argv )
{
 const std::string mode = argc > 1 ? argv[ 1 ] : "";
 const std::string model = argc > 2 ? argv[ argc - 1 ] : "";
 const auto print = []( void ) {
  std::cout << "x0 = 2;\nx1 = 4;\nx2 = 1;\nx3 = 3;\n----------"
	    << std::endl;
  };

 if( mode == "print" ) {
  print();
  std::cerr << "x0 = 1; (on the standard error, not read)" << std::endl;
  std::cout << "==========" << std::endl;
  return( 0 );
  }

 if( mode == "unsat" ) {
  std::cout << "=====UNSATISFIABLE=====" << std::endl;
  return( 0 );
  }

 if( ( mode == "echo" ) && ( argc > 3 ) ) {
  std::ofstream f( argv[ 2 ] );
  for( int i = 0 ; i < argc ; ++i )
   f << argv[ i ] << "\n";
  std::ifstream m( model );
  f << m.rdbuf();
  print();
  std::cout << "==========" << std::endl;
  return( 0 );
  }

 if( mode == "stopped" ) {
  long ms = 0;
  for( int i = 1 ; i + 1 < argc ; ++i )
   if( std::string( argv[ i ] ) == "-t" )
    ms = std::stol( argv[ i + 1 ] );
  std::this_thread::sleep_for( std::chrono::milliseconds( ms ) );
  print();
  std::cout << "%%%mzn-stat: objectiveBound=1\n%%%mzn-stat-end" << std::endl;
  return( 0 );
  }

 if( mode == "improve" ) {
  std::cout << "x0 = 3;\nx1 = 1;\nx2 = 4;\nx3 = 2;\n----------"
	    << std::endl;
  std::this_thread::sleep_for( std::chrono::seconds( 5 ) );
  print();
  std::cout << "==========" << std::endl;
  return( 0 );
  }

 if( ( mode == "first" ) && ( argc > 3 ) ) {
  if( ! std::filesystem::exists( argv[ 2 ] ) ) {
   std::ofstream( argv[ 2 ] ) << "first" << std::endl;
   print();
   std::cout << "==========" << std::endl;
   }
  else {
   std::ofstream f( argv[ 2 ] );
   std::ifstream m( model );
   f << m.rdbuf();
   std::cout << "=====UNSATISFIABLE=====" << std::endl;
   }
  return( 0 );
  }

 if( mode == "exit127" )
  return( 127 );

 if( ( mode == "tree" ) && ( argc > 2 ) ) {
  // by the shell, which finds the copy on the PATH, from a thread that
  // waits for it, so that the copy is in the group of this process
  const auto copy = std::filesystem::path( argv[ 0 ] ).filename().string() +
                    " alive " + argv[ 2 ];
  std::thread( [ copy ]( void ) { (void) std::system( copy.c_str() ); }
	       ).detach();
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
