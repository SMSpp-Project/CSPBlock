/*--------------------------------------------------------------------------*/
/*---------------------- File FlatZincCSPSolver.cpp ------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of the FlatZincCSPSolver class, the Solver of a CSPBlock
 * through an external FlatZinc solver run as a separate process.
 *
 * \author Donato Meoli \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Donato Meoli
 */
/*--------------------------------------------------------------------------*/
/*----------------------------- IMPLEMENTATION -----------------------------*/
/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <thread>

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>

// Boost.Process 1, header-only on the std::filesystem, from its v1
// directory [see the shim in CMakeLists.txt for a Boost older than 1.86]
#define BOOST_PROCESS_USE_STD_FS
#include <boost/process/v1/args.hpp>
#include <boost/process/v1/child.hpp>
#include <boost/process/v1/exe.hpp>
#include <boost/process/v1/group.hpp>
#include <boost/process/v1/io.hpp>
#include <boost/process/v1/search_path.hpp>

namespace bp = boost::process::v1;

#include "FlatZincCSPSolver.h"

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

/*--------------------------------------------------------------------------*/
/*----------------------------- STATIC MEMBERS -----------------------------*/
/*--------------------------------------------------------------------------*/

// register FlatZincCSPSolver in the Solver factory

SMSpp_insert_in_factory_cpp_0( FlatZincCSPSolver );

/*--------------------------------------------------------------------------*/
/*---------------------------- LOCAL FUNCTIONS -----------------------------*/
/*--------------------------------------------------------------------------*/

namespace {

/// the path of the executable \p file, looked for on the PATH if it has no
/// directory, empty if it is not found or not executable

std::filesystem::path resolve( const std::string & file )
{
 namespace fs = std::filesystem;
 fs::path exe( file );
 if( ! exe.has_parent_path() )
  try { exe = bp::search_path( file ); }
  catch( ... ) { return( std::filesystem::path() ); }
 if( exe.empty() )
  return( std::filesystem::path() );

 std::error_code ec;
 const auto st = fs::status( exe , ec );
 const auto x = fs::perms::owner_exec | fs::perms::group_exec |
                fs::perms::others_exec;
 if( ec || ( ! fs::is_regular_file( st ) ) ||
     ( ( st.permissions() & x ) == fs::perms::none ) )
  return( std::filesystem::path() );
 return( exe );
 }

/*--------------------------------------------------------------------------*/
/// a path in the temporary directory of the system where there is no file,
/// i.e., \p name with each X replaced by a random letter or digit, empty if
/// there is no such directory

std::filesystem::path temp_file( std::string name )
{
 namespace fs = std::filesystem;
 static const char chars[] = "0123456789abcdefghijklmnopqrstuvwxyz";
 static thread_local std::mt19937_64 gen( [] {
  const auto t = std::chrono::steady_clock::now().time_since_epoch();
  return( std::random_device{}() ^ std::uint64_t( t.count() ) );
  }() );
 std::uniform_int_distribution< std::size_t > pick( 0 , sizeof( chars ) - 2 );

 std::error_code ec;
 const auto dir = fs::temp_directory_path( ec );
 if( ec )
  return( std::filesystem::path() );
 for( int tries = 0 ; tries < 100 ; ++tries ) {
  std::string n = name;
  for( auto & c : n )
   if( c == 'X' )
    c = chars[ pick( gen ) ];
  const auto p = dir / n;
  if( ! fs::exists( p , ec ) && ! ec )
   return( p );
  }
 return( std::filesystem::path() );
 }

/*--------------------------------------------------------------------------*/
/// runs the executable \p exe with the arguments \p args, its standard
/// output collected into \p out; returns 0 if the process ended by itself,
/// 1 if it was terminated because it ran for \p maxtime seconds, and -1 if
/// it could not be run

int run( const std::filesystem::path & exe ,
	 const std::vector< std::string > & args , double maxtime ,
	 std::string & out )
{
 if( exe.empty() )
  return( -1 );

 // the standard output of the process goes to a temporary file
 const auto ofile = temp_file( "fzncsp_out_XXXXXX" );
 if( ofile.empty() )
  return( -1 );

 // the process in a group of its own, i.e., a process group or a job
 // object, so that the time limit terminates the whole tree of processes
 // it starts
 bp::group grp;
 bp::child backend;
 try {
  backend = bp::child( bp::exe = exe.string() , bp::args = args ,
		       bp::std_out > ofile.string() , grp );
  }
 catch( ... ) {  // the process could not be started
  std::error_code ec;
  std::filesystem::remove( ofile , ec );
  return( -1 );
  }

 const bool finite = maxtime < Inf< double >();
 const auto start = std::chrono::steady_clock::now();
 int terminated = 0;
 for( ; ; ) {
  std::error_code ec;
  if( ( ! backend.running( ec ) ) || ec )  // ended by itself, or no more
   break;                                  // to be waited for
  if( finite ) {
   const std::chrono::duration< double > el =
    std::chrono::steady_clock::now() - start;
   if( el.count() >= maxtime ) {  // the time limit is reached
    grp.terminate( ec );
    backend.wait( ec );
    terminated = 1;
    break;
    }
   }
  std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
  }

 // read the output of the process back
 {
  std::ifstream read( ofile );
  std::ostringstream buf;
  buf << read.rdbuf();
  out = buf.str();
  }
 std::error_code ec;
 std::filesystem::remove( ofile , ec );

 if( ( ! terminated ) && ( backend.exit_code() == 127 ) )
  return( -1 );  // the status of a command that could not be run

 return( terminated );
 }

}  // namespace

/*--------------------------------------------------------------------------*/
/*------------------------- OTHER INITIALIZATIONS --------------------------*/
/*--------------------------------------------------------------------------*/

void FlatZincCSPSolver::set_Block( Block * block )
{
 if( block == f_Block )
  return;

 CSPBlock * csp = nullptr;
 if( block && ! ( csp = dynamic_cast< CSPBlock * >( block ) ) )
  throw( std::invalid_argument( "FlatZincCSPSolver::set_Block: the Block is "
				"not a CSPBlock" ) );

 Solver::set_Block( block );
 f_csp = csp;
 f_reload = true;
 f_status = kUnEval;
 }

/*--------------------------------------------------------------------------*/
/*-------------------- METHODS FOR HANDLING PARAMETERS ---------------------*/
/*--------------------------------------------------------------------------*/

void FlatZincCSPSolver::set_par( idx_type par , double value )
{
 if( par == dblMaxTime ) {
  MaxTime = value;
  f_reload = true;  // the cached solution was found under another time limit
  }
 else
  Solver::set_par( par , value );
 }

/*--------------------------------------------------------------------------*/

void FlatZincCSPSolver::set_par( idx_type par , std::string && value )
{
 if( par == strFlatZincSolver ) {
  FlatZincSolver = std::move( value );
  f_reload = true;  // another backend may find another solution
  }
 else
  Solver::set_par( par , std::move( value ) );
 }

/*--------------------------------------------------------------------------*/

const std::string & FlatZincCSPSolver::get_dflt_str_par( idx_type par ) const
{
 static const std::string empty;
 if( par == strFlatZincSolver )
  return( empty );
 return( Solver::get_dflt_str_par( par ) );
 }

/*--------------------------------------------------------------------------*/

const std::string & FlatZincCSPSolver::get_str_par( idx_type par ) const
{
 if( par == strFlatZincSolver )
  return( FlatZincSolver );
 return( Solver::get_str_par( par ) );
 }

/*--------------------------------------------------------------------------*/

Solver::idx_type FlatZincCSPSolver::str_par_str2idx( const std::string & name )
 const
{
 if( name == "strFlatZincSolver" )
  return( strFlatZincSolver );
 return( Solver::str_par_str2idx( name ) );
 }

/*--------------------------------------------------------------------------*/

const std::string & FlatZincCSPSolver::str_par_idx2str( idx_type idx ) const
{
 static const std::string name = "strFlatZincSolver";
 if( idx == strFlatZincSolver )
  return( name );
 return( Solver::str_par_idx2str( idx ) );
 }

/*--------------------------------------------------------------------------*/

void FlatZincCSPSolver::set_par( idx_type par ,
				 std::vector< std::string > && value )
{
 if( par == vstrFlatZincArgs ) {
  FlatZincArgs = std::move( value );
  f_reload = true;  // other arguments may find another solution
  }
 else
  Solver::set_par( par , std::move( value ) );
 }

/*--------------------------------------------------------------------------*/

const std::vector< std::string > &
 FlatZincCSPSolver::get_dflt_vstr_par( idx_type par ) const
{
 static const std::vector< std::string > empty;
 if( par == vstrFlatZincArgs )
  return( empty );
 return( Solver::get_dflt_vstr_par( par ) );
 }

/*--------------------------------------------------------------------------*/

const std::vector< std::string > &
 FlatZincCSPSolver::get_vstr_par( idx_type par ) const
{
 if( par == vstrFlatZincArgs )
  return( FlatZincArgs );
 return( Solver::get_vstr_par( par ) );
 }

/*--------------------------------------------------------------------------*/

Solver::idx_type
 FlatZincCSPSolver::vstr_par_str2idx( const std::string & name ) const
{
 if( name == "vstrFlatZincArgs" )
  return( vstrFlatZincArgs );
 return( Solver::vstr_par_str2idx( name ) );
 }

/*--------------------------------------------------------------------------*/

const std::string & FlatZincCSPSolver::vstr_par_idx2str( idx_type idx ) const
{
 static const std::string name = "vstrFlatZincArgs";
 if( idx == vstrFlatZincArgs )
  return( name );
 return( Solver::vstr_par_idx2str( idx ) );
 }

/*--------------------------------------------------------------------------*/
/*--------------------- METHODS FOR SOLVING THE MODEL ----------------------*/
/*--------------------------------------------------------------------------*/

int FlatZincCSPSolver::compute( bool changedvars )
{
 if( ! f_csp )
  throw( std::logic_error( "FlatZincCSPSolver::compute: no CSPBlock "
			   "attached" ) );

 // the backend is given by the configuration, with no default in the code:
 // an empty strFlatZincSolver is a misconfiguration, not a reason to invent
 // one
 if( FlatZincSolver.empty() )
  throw( std::invalid_argument( "FlatZincCSPSolver::compute: no backend; "
				"strFlatZincSolver is empty, set it in the "
				"ComputeConfig" ) );

 lock();

 // read the Modification: with nothing changed since the last compute() and
 // a result already there, the cached one stands [see the class]
 process_outstanding_Modification();
 if( ( ! f_reload ) && ( f_status != kUnEval ) ) {
  unlock();
  return( f_status );
  }

 f_status = kUnEval;
 f_has_sol = false;
 f_complete = false;
 f_value = Inf< double >();
 v_sol.clear();

 if( resolve( FlatZincSolver ).empty() ) {  // the backend is not found
  f_status = kError;
  unlock();
  return( f_status );
  }

 // write the model of the CSPBlock to a temporary file
 const auto fzn = temp_file( "fzncsp_XXXXXX.mzn" );
 if( fzn.empty() ) {
  f_status = kError;
  unlock();
  return( f_status );
  }
 const std::string model = flatzinc();
 bool written;
 {
  std::ofstream f( fzn , std::ios::binary );
  written = f.write( model.data() , std::streamsize( model.size() ) ) &&
            f.flush();
  }

 std::error_code ec;
 if( ! written ) {
  std::filesystem::remove( fzn , ec );
  f_status = kError;
  unlock();
  return( f_status );
  }

 std::string out;
 const int rc = run_backend( fzn.string() , out );
 std::filesystem::remove( fzn , ec );

 if( rc < 0 ) {  // the backend could not be run
  f_status = kError;
  unlock();
  return( f_status );
  }

 f_status = parse_output( out );

 // the backend enforces a soft constraint as a hard one, its weight being an
 // annotation, and ignores the costs of a "solve satisfy": unsatisfiability
 // then proves nothing, and a solution is not proven optimal
 if( ( f_status == kInfeasible ) && ( ! f_csp->all_hard() ) )
  f_status = kError;
 if( f_status == kOK ) {
  // the solve item is the last line, "solve [:: <search>] satisfy;" when
  // there is no objective
  static const std::string satisfy = " satisfy;\n";
  const bool sat = ( model.size() >= satisfy.size() ) &&
                   ( model.compare( model.size() - satisfy.size() ,
                                    satisfy.size() , satisfy ) == 0 );
  f_complete = f_complete && f_csp->all_hard() &&
               ( ( ! f_csp->has_costs() ) || ( ! sat ) );
  if( ! f_complete )
   f_status = kLowPrecision;
  }

 if( rc == 1 ) {  // terminated because the time limit was reached
  f_complete = false;
  if( f_status != kInfeasible )
   f_status = kStopTime;
  }

 f_reload = false;  // this result holds until the next Modification
 unlock();
 return( f_status );
 }

/*--------------------------------------------------------------------------*/

void FlatZincCSPSolver::process_outstanding_Modification( void )
{
 // the backend is run on the textual FlatZinc of the whole CSPBlock,
 // rewritten at each compute(): there is no incremental interface, so any
 // Modification (a change of the physical representation, a CSPBlockChange of
 // a branching) means the model is written and solved again
 while( pop() )
  f_reload = true;
 }

/*--------------------------------------------------------------------------*/

std::string FlatZincCSPSolver::flatzinc( void ) const
{
 std::ostringstream full;
 f_csp->print( full , 'C' );

 // the model is read by the MiniZinc driver, which flattens it for the
 // backend with the library of the backend: the global constraints come from
 // globals.mzn, fzn_table_int (whose table is one array in FlatZinc but a 2D
 // one in MiniZinc) and the two predicates of print() that are not in
 // FlatZinc are defined here
 std::ostringstream out;
 out << "include \"globals.mzn\";\n"
	"predicate fzn_table_int( array[ int ] of var int : x ,\n"
	"                         array[ int ] of int : t ) =\n"
	" table( x , array2d( 1..length( t ) div length( x ) ,\n"
	"                     1..length( x ) , t ) );\n"
	"predicate csp_table_int_neg( array[ int ] of var int : x ,\n"
	"                             array[ int ] of int : t ) =\n"
	" forall( r in 0..length( t ) div length( x ) - 1 )(\n"
	"  exists( j in 1..length( x ) )(\n"
	"   x[ min( index_set( x ) ) + j - 1 ] != t[ r * length( x ) + j ] ) );\n"
	"predicate csp_element_offset( var int : i , int : o ,\n"
	"                              array[ int ] of var int : x ,\n"
	"                              var int : z ) =\n"
	" z = x[ i - o + min( index_set( x ) ) ];\n";

 // every variable is marked as an output_var, so that the backend prints its
 // value, and the annotations of print() that MiniZinc does not know
 // (universe, group, cost, weight) are removed; an inactive constraint,
 // which the backend would not know to be so from its annotation, is left
 // out
 static const std::string inactive = " :: inactive;";
 static const char * const own[] = { " :: universe(" , " :: group(" ,
				     " :: cost(" , " :: weight(" };
 std::istringstream in( full.str() );
 std::string line;
 while( std::getline( in , line ) ) {
  if( ( line.rfind( "constraint " , 0 ) == 0 ) &&
      ( line.size() >= inactive.size() ) &&
      ( line.compare( line.size() - inactive.size() , inactive.size() ,
		      inactive ) == 0 ) )
   continue;
  for( const char * a : own )
   for( auto pos = line.find( a ) ; pos != std::string::npos ;
	pos = line.find( a , pos ) ) {
    // the annotation ends at the parenthesis that closes its own
    auto end = pos + std::strlen( a );
    for( int depth = 1 ; ( end < line.size() ) && depth ; ++end )
     depth += ( line[ end ] == '(' ) - ( line[ end ] == ')' );
    line.erase( pos , end - pos );
    }
  if( ( line.rfind( "var " , 0 ) == 0 ) && ( line.back() == ';' ) )
   line.insert( line.size() - 1 , " :: output_var" );

  // costs that are not those of "minimize x<v>" are minimized here: the
  // position of the value of x<i> in its universe picks its cost, an
  // integer [see cost_scale()]
  static const std::string satisfy = "satisfy;";
  if( ( line.rfind( "solve " , 0 ) == 0 ) && f_csp->has_costs() &&
      ( line.size() >= satisfy.size() ) &&
      ( line.compare( line.size() - satisfy.size() , satisfy.size() ,
		      satisfy ) == 0 ) ) {
   const double scale = cost_scale();
   const auto & u = f_csp->get_universes();
   const auto & c = f_csp->get_costs();
   std::ostringstream terms;
   for( std::size_t i = 0 ; i < f_csp->get_number_variables() ; ++i ) {
    const auto first = u.starts()[ i ] , last = u.starts()[ i + 1 ];
    if( std::all_of( c.begin() + first , c.begin() + last ,
		     []( double x ) { return( x == 0 ); } ) )
     continue;
    const auto k = last - first;
    out << "array[1.." << k << "] of int: csp_u" << i << " = [";
    for( auto sl = first ; sl < last ; ++sl )
     out << ( sl > first ? "," : "" ) << u.values()[ sl ];
    out << "];\narray[1.." << k << "] of int: csp_c" << i << " = [";
    for( auto sl = first ; sl < last ; ++sl )
     out << ( sl > first ? "," : "" ) << std::llround( c[ sl ] * scale );
    out << "];\nvar 1.." << k << ": csp_p" << i << ";\n"
	<< "constraint x" << i << " = csp_u" << i << "[csp_p" << i << "];\n";
    terms << " + csp_c" << i << "[csp_p" << i << "]";
    }
   out << "var int: csp_obj = 0" << terms.str() << ";\n";
   line.replace( line.size() - satisfy.size() , satisfy.size() ,
		 "minimize csp_obj;" );
   }
  out << line << "\n";
  }
 return( out.str() );
 }

/*--------------------------------------------------------------------------*/

double FlatZincCSPSolver::cost_scale( void ) const
{
 // the sum over the variables of the largest absolute cost, which bounds
 // the objective; integer costs are kept as they are if it fits in 30 bits,
 // the width of the integers of every backend, otherwise they are scaled to
 // fit, and to 6 decimal digits at most
 static constexpr double limit = 1073741824.0;  // 2^30
 const auto & u = f_csp->get_universes();
 const auto & c = f_csp->get_costs();
 double sum = 0;
 bool integral = true;
 for( std::size_t i = 0 ; i < f_csp->get_number_variables() ; ++i ) {
  double mx = 0;
  for( auto sl = u.starts()[ i ] ; sl < u.starts()[ i + 1 ] ; ++sl ) {
   mx = std::max( mx , std::abs( c[ sl ] ) );
   integral = integral && ( c[ sl ] == std::round( c[ sl ] ) );
   }
  sum += mx;
  }
 if( integral && ( sum <= limit ) )
  return( 1 );
 return( sum > 0 ? std::min( 1e6 , limit / sum ) : 1 );
 }

/*--------------------------------------------------------------------------*/

int FlatZincCSPSolver::run_backend( const std::string & fzn ,
				    std::string & out ) const
{
 if( FlatZincSolver.empty() )
  return( -1 );

 // the arguments: those of the backend, and the FlatZinc file last
 auto args = backend_args();
 args.push_back( fzn );
 return( run( resolve( FlatZincSolver ) , args , MaxTime , out ) );
 }

/*--------------------------------------------------------------------------*/

int FlatZincCSPSolver::parse_output( const std::string & out )
{
 const auto n = f_csp->get_number_variables();
 std::vector< int > latest;      // the last complete assignment
 std::vector< int > current( n , 0 );
 std::vector< unsigned char > set( n , 0 );
 bool infeasible = false;
 bool optimal = false;

 std::istringstream in( out );
 std::string line;
 while( std::getline( in , line ) ) {
  if( line.find( "UNSATISFIABLE" ) != std::string::npos ) {
   infeasible = true;
   continue;
   }
  if( ( line.find( "UNKNOWN" ) != std::string::npos ) ||
      ( line.find( "UNBOUNDED" ) != std::string::npos ) ||
      ( line.rfind( "=====ERROR" , 0 ) != std::string::npos ) )
   continue;
  if( line.rfind( "----------" , 0 ) == 0 ) {  // end of a solution
   bool whole = true;
   for( std::size_t i = 0 ; whole && ( i < n ) ; ++i )
    whole = set[ i ];
   if( whole )
    latest = current;
   std::fill( set.begin() , set.end() , 0 );
   continue;
   }
  if( line.rfind( "==========" , 0 ) == 0 ) {  // search complete
   optimal = true;
   continue;
   }

  // an assignment "x<i> = <value> ;"
  const auto eq = line.find( '=' );
  if( eq == std::string::npos )
   continue;
  std::string name = line.substr( 0 , eq );
  while( ( ! name.empty() ) && std::isspace( ( unsigned char ) name.back() ) )
   name.pop_back();
  if( ( name.size() < 2 ) || ( name[ 0 ] != 'x' ) )
   continue;
  std::size_t idx = 0;
  try { idx = std::stoul( name.substr( 1 ) ); }
  catch( ... ) { continue; }
  if( idx >= n )
   continue;
  std::string val = line.substr( eq + 1 );
  const auto semi = val.find( ';' );
  if( semi != std::string::npos )
   val = val.substr( 0 , semi );
  try { current[ idx ] = std::stoi( val ); }
  catch( ... ) { continue; }
  set[ idx ] = 1;
  }

 if( infeasible && latest.empty() )
  return( kInfeasible );
 if( latest.empty() )
  return( kError );

 v_sol = std::move( latest );
 f_has_sol = true;
 try { f_value = f_csp->get_objective_value( v_sol ); }
 catch( ... ) {  // a value outside its universe: the solution is not usable
  f_has_sol = false;
  v_sol.clear();
  f_value = Inf< double >();
  return( kError );
  }
 // the lower bound an optimal solution gives: the costs the backend
 // minimized are the rounded scaled ones [see cost_scale()], each of which
 // is at most the rounding error of its variable away from the true one
 const double scale = cost_scale();
 const auto & u = f_csp->get_universes();
 const auto & c = f_csp->get_costs();
 double rounded = 0 , slack = 0;
 for( std::size_t i = 0 ; i < n ; ++i ) {
  double err = 0;
  for( auto sl = u.starts()[ i ] ; sl < u.starts()[ i + 1 ] ; ++sl ) {
   const double sc = c[ sl ] * scale;
   err = std::max( err , std::abs( sc - double( std::llround( sc ) ) ) );
   }
  slack += err;
  rounded += double( std::llround(
		       c[ f_csp->value_index( i , v_sol[ i ] ) ] * scale ) );
  }
 f_lb = std::min( f_value , ( rounded - slack ) / scale );

 // a solution of a problem with no costs and only hard constraints is
 // optimal, whether the backend proves the search complete or not
 f_complete = optimal || ( ( ! f_csp->has_costs() ) && f_csp->all_hard() );
 return( kOK );
 }

/*--------------------------------------------------------------------------*/
/*---------------------- METHODS FOR READING RESULTS -----------------------*/
/*--------------------------------------------------------------------------*/

void FlatZincCSPSolver::get_var_solution( Configuration * )
{
 if( ! f_has_sol )
  throw( std::logic_error( "FlatZincCSPSolver::get_var_solution: no "
			   "solution" ) );

 // the CSPBlock writes it into its ColVariable, if they are there, its
 // indicators and its sub-Block included
 f_csp->set_abstract_solution( v_sol );
 }

/*--------------------------------------------------------------------------*/

bool FlatZincCSPSolver::driver_found( void ) const
{
 return( ! resolve( FlatZincSolver ).empty() );
 }

/*--------------------------------------------------------------------------*/

bool FlatZincCSPSolver::backend_found( void ) const
{
 if( ! driver_found() )
  return( false );

 // the solver that "--solver" asks for must be one the driver lists
 const auto args = backend_args();
 auto it = std::find( args.begin() , args.end() , "--solver" );
 if( ( it == args.end() ) || ( ++it == args.end() ) )
  return( true );
 return( f_listed.find( *it ) != std::string::npos );
 }

/*--------------------------------------------------------------------------*/

std::vector< std::string > FlatZincCSPSolver::backend_args( void ) const
{
 std::vector< std::string > args( FlatZincArgs );
 auto it = std::find( args.begin() , args.end() , "--solver" );
 if( ( it == args.end() ) || ( ++it == args.end() ) )
  return( args );

 // what the driver lists, read once per executable
 const auto exe = resolve( FlatZincSolver );
 if( exe.empty() )
  return( args );
 if( exe != f_listed_by ) {
  std::string out;
  f_listed = ( run( exe , { "--solvers" } , 60 , out ) == 0 ) ? out : "";
  f_listed_by = exe;
  }

 // the two names of CP-SAT, the one of MiniZinc 2.8.6 and later first
 static const std::string cpsat[ 2 ] = { "cp-sat" , "com.google.ortools.sat" };
 for( int i = 0 ; i < 2 ; ++i )
  if( ( *it == cpsat[ i ] ) &&
      ( f_listed.find( cpsat[ i ] ) == std::string::npos ) &&
      ( f_listed.find( cpsat[ 1 - i ] ) != std::string::npos ) ) {
   *it = cpsat[ 1 - i ];
   break;
   }
 return( args );
 }

/*--------------------------------------------------------------------------*/
/*------------------- End File FlatZincCSPSolver.cpp -----------------------*/
/*--------------------------------------------------------------------------*/
