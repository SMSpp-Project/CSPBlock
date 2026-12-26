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
#include <functional>

// Boost.Process 1 from its v1 directory [see the shim in CMakeLists.txt for
// a Boost older than 1.86], on the std::filesystem from Boost 1.80, where
// the build defines BOOST_PROCESS_USE_STD_FS, and on the compiled
// Boost.Filesystem before [see CMakeLists.txt]
#include <boost/process/v1/args.hpp>
#include <boost/process/v1/child.hpp>
#include <boost/process/v1/exe.hpp>
#include <boost/process/v1/group.hpp>
#include <boost/process/v1/io.hpp>
#include <boost/process/v1/search_path.hpp>

namespace bp = boost::process::v1;

#include "C05Function.h"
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
  try { exe = bp::search_path( file ).string(); }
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
/// output collected into \p out, which \p watch, if any, is shown each time
/// it grows with the seconds elapsed, the process being terminated if it
/// returns true; returns 0 if the process ended by itself, 1 if it was
/// terminated because it ran for \p maxtime seconds, 2 if \p watch
/// terminated it, and -1 if it could not be run; \p elapsed is the time
/// it ran

int run( const std::filesystem::path & exe ,
	 const std::vector< std::string > & args , double maxtime ,
	 std::string & out , double & elapsed ,
	 const std::function< bool( const std::string & , double ) > & watch =
	  {} )
{
 elapsed = 0;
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
 const auto start = std::chrono::steady_clock::now();
 try {
  backend = bp::child( bp::exe = exe.string() , bp::args = args ,
		       bp::std_out > ofile.string() , grp );
  }
 catch( ... ) {  // the process could not be started
  std::error_code ec;
  std::filesystem::remove( ofile , ec );
  return( -1 );
  }

 // what the process has written so far is read as it grows: the file is
 // opened anew each time from where the last read stopped, since a stream
 // kept open may not see what is written after it has met the end of the
 // file (the end of file of stdio is sticky on BSD and macOS)
 out.clear();
 const auto grow = [ & ]( void ) {
  std::ifstream read( ofile , std::ios::binary );
  if( ! read.is_open() )
   return( false );
  read.seekg( std::streamoff( out.size() ) );
  if( ! read )
   return( false );
  std::ostringstream buf;
  buf << read.rdbuf();
  const auto more = buf.str();
  out += more;
  return( ! more.empty() );
  };

 const bool finite = maxtime < Inf< double >();
 int terminated = 0;
 for( ; ; ) {
  std::error_code ec;
  const std::chrono::duration< double > el =
   std::chrono::steady_clock::now() - start;
  elapsed = el.count();
  if( watch && grow() && watch( out , elapsed ) ) {
   grp.terminate( ec );
   backend.wait( ec );
   terminated = 2;
   break;
   }
  if( ( ! backend.running( ec ) ) || ec )  // ended by itself, or no more
   break;                                  // to be waited for
  if( finite && ( elapsed >= maxtime ) ) {  // the time limit is reached
   grp.terminate( ec );
   backend.wait( ec );
   terminated = 1;
   break;
   }
  std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
  }

 // read the rest of the output of the process back
 grow();
 if( ( terminated != 2 ) && watch )
  watch( out , elapsed );
 std::error_code ec;
 std::filesystem::remove( ofile , ec );

 if( ( ! terminated ) && ( backend.exit_code() == 127 ) )
  return( -1 );  // the status of a command that could not be run

 return( terminated );
 }

/*--------------------------------------------------------------------------*/
/// the entry of the solver \p tag in the output \p json of "--solvers-json"
/// of the MiniZinc driver, as the text of its object, empty if the solver
/// is not there; the solver is the one whose "id" is \p tag, or else the
/// first one that has \p tag as a string

std::string solver_entry( const std::string & json , const std::string & tag )
{
 // the objects of the top-level array, braces in strings left out
 std::vector< std::string > obj;
 int depth = 0;
 bool str = false , esc = false;
 std::size_t first = 0;
 for( std::size_t i = 0 ; i < json.size() ; ++i ) {
  const char c = json[ i ];
  if( str ) {
   if( esc )
    esc = false;
   else
    if( c == '\\' )
     esc = true;
    else
     if( c == '"' )
      str = false;
   continue;
   }
  if( c == '"' )
   str = true;
  else
   if( c == '{' ) {
    if( depth++ == 0 )
     first = i;
    }
   else
    if( ( c == '}' ) && ( depth > 0 ) && ( --depth == 0 ) )
     obj.push_back( json.substr( first , i - first + 1 ) );
  }

 const std::string quoted = "\"" + tag + "\"";
 const auto id_is = [ & ]( const std::string & o ) {
  auto p = o.find( "\"id\"" );
  if( p == std::string::npos )
   return( false );
  p = o.find_first_not_of( " \t\r\n:" , p + 4 );
  return( ( p != std::string::npos ) && ( o.compare( p , quoted.size() ,
						     quoted ) == 0 ) );
  };
 for( const auto & o : obj )
  if( id_is( o ) )
   return( o );
 for( const auto & o : obj )
  if( o.find( quoted ) != std::string::npos )
   return( o );
 return( std::string() );
 }

/*--------------------------------------------------------------------------*/
/// the "stdFlags" that the entry \p o of a solver [see solver_entry()]
/// declares, as the text of their array, empty if it declares none

std::string std_flags( const std::string & o )
{
 auto p = o.find( "\"stdFlags\"" );
 if( p == std::string::npos )
  return( std::string() );
 p = o.find( '[' , p );
 const auto q = o.find( ']' , p );
 if( ( p == std::string::npos ) || ( q == std::string::npos ) )
  return( std::string() );
 return( o.substr( p , q - p + 1 ) );
 }

/*--------------------------------------------------------------------------*/
/// the last complete assignment of the n variables in the FlatZinc output
/// \p out, empty if there is none

std::vector< int > last_assignment( const std::string & out , std::size_t n )
{
 std::vector< int > latest , current( n , 0 );
 std::vector< unsigned char > set( n , 0 );
 std::istringstream in( out );
 std::string line;
 while( std::getline( in , line ) ) {
  if( line.rfind( "----------" , 0 ) == 0 ) {  // end of a solution
   bool whole = true;
   for( std::size_t i = 0 ; whole && ( i < n ) ; ++i )
    whole = set[ i ];
   if( whole )
    latest = current;
   std::fill( set.begin() , set.end() , 0 );
   continue;
   }
  // an assignment "x<i> = <value> ;"
  const auto eq = line.find( '=' );
  if( ( eq == std::string::npos ) || ( line.rfind( "x" , 0 ) != 0 ) )
   continue;
  std::string name = line.substr( 0 , eq );
  while( ( ! name.empty() ) && std::isspace( ( unsigned char ) name.back() ) )
   name.pop_back();
  if( name.size() < 2 )
   continue;
  std::size_t idx = 0;
  try { idx = std::stoul( name.substr( 1 ) ); }
  catch( ... ) { continue; }
  if( ( idx >= n ) || ( name.find_first_not_of( "0123456789" , 1 ) !=
			std::string::npos ) )
   continue;
  std::string val = line.substr( eq + 1 );
  const auto semi = val.find( ';' );
  if( semi != std::string::npos )
   val = val.substr( 0 , semi );
  try { current[ idx ] = std::stoi( val ); }
  catch( ... ) { continue; }
  set[ idx ] = 1;
  }
 return( latest );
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
 v_prev.clear();
 }

/*--------------------------------------------------------------------------*/
/*-------------------- METHODS FOR HANDLING PARAMETERS ---------------------*/
/*--------------------------------------------------------------------------*/

void FlatZincCSPSolver::set_par( idx_type par , double value )
{
 // the cached solution was found under another limit or cutoff
 switch( par ) {
  case( dblMaxTime ):  MaxTime = value;  break;
  case( dblUpCutOff ): UpCutOff = value; break;
  case( dblLwCutOff ): LwCutOff = value; break;
  default:
   Solver::set_par( par , value );
   return;
  }
 f_reload = true;
 }

/*--------------------------------------------------------------------------*/

double FlatZincCSPSolver::get_dbl_par( idx_type par ) const
{
 switch( par ) {
  case( dblMaxTime ):  return( MaxTime );
  case( dblUpCutOff ): return( UpCutOff );
  case( dblLwCutOff ): return( LwCutOff );
  default:             return( Solver::get_dbl_par( par ) );
  }
 }

/*--------------------------------------------------------------------------*/

void FlatZincCSPSolver::set_par( idx_type par , int value )
{
 // other flags of the backend may find another solution
 switch( par ) {
  case( intMaxThread ):    MaxThread = value;  break;
  case( intMaxSol ):       MaxSol = value;     break;
  case( intFZFreeSearch ): FreeSearch = value; break;
  case( intFZWarmStart ):  WarmStart = value;  break;
  default:
   Solver::set_par( par , value );
   return;
  }
 f_reload = true;
 }

/*--------------------------------------------------------------------------*/

int FlatZincCSPSolver::get_dflt_int_par( idx_type par ) const
{
 if( ( par == intFZFreeSearch ) || ( par == intFZWarmStart ) )
  return( 0 );
 return( Solver::get_dflt_int_par( par ) );
 }

/*--------------------------------------------------------------------------*/

int FlatZincCSPSolver::get_int_par( idx_type par ) const
{
 switch( par ) {
  case( intMaxThread ):    return( MaxThread );
  case( intMaxSol ):       return( MaxSol );
  case( intFZFreeSearch ): return( FreeSearch );
  case( intFZWarmStart ):  return( WarmStart );
  default:                 return( Solver::get_int_par( par ) );
  }
 }

/*--------------------------------------------------------------------------*/

Solver::idx_type FlatZincCSPSolver::int_par_str2idx( const std::string & name )
 const
{
 if( name == "intFZFreeSearch" )
  return( intFZFreeSearch );
 if( name == "intFZWarmStart" )
  return( intFZWarmStart );
 return( Solver::int_par_str2idx( name ) );
 }

/*--------------------------------------------------------------------------*/

const std::string & FlatZincCSPSolver::int_par_idx2str( idx_type idx ) const
{
 static const std::string name[] = { "intFZFreeSearch" , "intFZWarmStart" };
 if( idx == intFZFreeSearch )
  return( name[ 0 ] );
 if( idx == intFZWarmStart )
  return( name[ 1 ] );
 return( Solver::int_par_idx2str( idx ) );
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

 // the mutex is given back however this method is left, the exceptions
 // included, and so is the CSPBlock, which is only read here and hence
 // read_lock()-ed for the whole call, unless the identity of this Solver
 // owns it already: one that cannot be locked is reported by the return
 // value, and leaves the result of the previous call as it was
 std::unique_lock< Solver > self( *this );
 BlockLock lck( f_Block , f_id , true );
 if( ! lck )
  return( kBlockLocked );

 // read the Modification: with nothing changed since the last compute() and
 // a result already there, the cached one stands [see the class]
 process_outstanding_Modification();
 if( ( ! f_reload ) && ( f_status != kUnEval ) )
  return( f_status );

 f_status = kUnEval;
 f_has_sol = false;
 f_complete = false;
 f_refuted = false;
 f_value = Inf< double >();
 f_bound = Inf< double >();
 f_stop_lb = - Inf< double >();
 f_t_first = f_t_last = Inf< double >();
 v_sol.clear();

 if( resolve( FlatZincSolver ).empty() ) {  // the backend is not found
  f_status = kError;
  return( f_status );
  }

 // write the model of the CSPBlock to a temporary file
 const auto fzn = temp_file( "fzncsp_XXXXXX.mzn" );
 if( fzn.empty() ) {
  f_status = kError;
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
  return( f_status );
  }

 // the form of the objective, from the solve item, the last line
 {
  const auto ls = model.rfind( "\nsolve " );
  const std::string solve = ls == std::string::npos ? model
                                                    : model.substr( ls );
  f_form = solve.find( "minimize csp_obj;" ) != std::string::npos ? 1 :
           solve.find( " minimize x" ) != std::string::npos ? 2 :
           solve.find( " maximize x" ) != std::string::npos ? 3 : 0;
  }

 std::string out;
 double el = 0;  // the time the backend ran
 const int rc = run_backend( fzn.string() , f_form != 0 , out , el );
 std::filesystem::remove( fzn , ec );

 if( rc < 0 ) {  // the backend could not be run
  f_status = kError;
  return( f_status );
  }

 f_status = parse_output( out );

 // under the cutoff, unsatisfiability proves that no solution is below it
 if( ( f_status == kInfeasible ) && f_cutoff ) {
  f_status = kCutOff;
  f_refuted = true;
  }
 if( f_status == kOK ) {
  // the solve item is the last line, "solve [:: <search>] satisfy;" when
  // there is no objective
  f_complete = f_complete &&
               ( ( ( ! f_csp->has_costs() ) && ( ! f_csp->has_soft() ) ) ||
		 ( f_form != 0 ) );
  if( ! f_complete )
   f_status = kLowPrecision;
  }

 if( rc == 2 ) {  // stopped at an assignment within dblLwCutOff
  f_complete = false;
  f_status = kCutOff;
  }
 else
  // terminated at the time limit, or stopped by it: with a solution not
  // proven optimal, or with none and =====UNKNOWN=====, as a backend that
  // its time limit stops prints
  if( ( rc == 1 ) ||
      ( ( MaxTime < Inf< double >() ) && ( el >= 0.95 * MaxTime ) &&
	( ( f_status == kLowPrecision ) ||
	  ( ( f_status == kError ) &&
	    ( out.find( "=====UNKNOWN=====" ) != std::string::npos ) ) ) ) ) {
   f_complete = false;
   if( ( f_status != kInfeasible ) && ( ! f_refuted ) )
    f_status = kStopTime;
   }

 // the bound that the backend proves on the objective of the model
 if( ( ( f_status == kStopTime ) || ( f_status == kLowPrecision ) ) &&
     std::isfinite( f_bound ) && f_form ) {
  double lb = f_bound;
  if( f_form == 1 )
   lb = ( f_bound - rounding_error() ) / cost_scale();
  else
   if( f_form == 3 )
    lb = - f_bound;
  f_stop_lb = f_cutoff ? std::min( lb , UpCutOff ) : lb;
  }

 // the last assignment, still feasible after changes of the costs only,
 // when there is no other
 if( ( ! f_has_sol ) && ( ! v_prev.empty() ) &&
     ( f_refuted || ( f_status == kStopTime ) ) ) {
  v_sol = v_prev;
  f_value = f_csp->get_objective_value( v_sol );
  f_has_sol = true;
  }
 if( f_has_sol )
  v_prev = v_sol;

 f_reload = false;  // this result holds until the next Modification
 return( f_status );
 }

/*--------------------------------------------------------------------------*/

void FlatZincCSPSolver::process_outstanding_Modification( void )
{
 // the backend is run on the textual FlatZinc of the whole CSPBlock,
 // rewritten at each compute(): there is no incremental interface, so any
 // Modification (a change of the physical representation, a CSPBlockChange of
 // a branching) means the model is written and solved again; one that
 // changes more than the costs makes the last assignment no longer known to
 // be feasible
 const std::function< bool( const sp_Mod & ) > costs =
  [ & ]( const sp_Mod & mod ) -> bool {
  if( const auto cm = std::dynamic_pointer_cast< const CSPBlockMod >( mod ) )
   return( cm->type() == CSPBlockMod::eChgCost );
  if( const auto gm =
      std::dynamic_pointer_cast< const GroupModification >( mod ) ) {
   for( const auto & sub : gm->sub_Modifications() )
    if( ! costs( sub ) )
     return( false );
   return( true );
   }
  // the abstract Objective, which the CSPBlock brings into the costs
  return( ( std::dynamic_pointer_cast< const C05FunctionModLin >( mod ) ||
	    std::dynamic_pointer_cast< const FunctionModVars >( mod ) ) &&
	  ( mod->get_Block() == f_csp ) );
  };

 while( const auto mod = pop() ) {
  f_reload = true;
  if( ! costs( mod ) )
   v_prev.clear();
  }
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
	"   x[ min( index_set( x ) ) + j - 1 ] !=\n"
	"   t[ r * length( x ) + j ] ) );\n"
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
 std::size_t k = 0;  // the index of the next constraint
 while( std::getline( in , line ) ) {
  if( line.rfind( "constraint " , 0 ) == 0 ) {
   const auto c = k++;
   if( ( line.size() >= inactive.size() ) &&
       ( line.compare( line.size() - inactive.size() , inactive.size() ,
		       inactive ) == 0 ) )
    continue;
   // an active soft constraint is half reified by its csp_b<c>, true if it
   // holds, whose falsity costs its weight in the objective
   if( ! f_csp->is_hard( c ) ) {
    out << "var bool: csp_b" << c << ";\n"
	<< "constraint csp_b" << c << " -> " << soft_expression( c , line )
	<< ";\n";
    continue;
    }
   }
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
  // integer [see cost_scale()]; the cutoff of dblUpCutOff bounds that sum
  if( line.rfind( "solve " , 0 ) == 0 ) {
   static const std::string satisfy = "satisfy;";
   const bool sat = ( line.size() >= satisfy.size() ) &&
                    ( line.compare( line.size() - satisfy.size() ,
				    satisfy.size() , satisfy ) == 0 );
   const bool soft = f_csp->has_soft();
   const bool obj = ( f_csp->has_costs() && sat ) || soft;
   const bool cut = UpCutOff < Inf< double >();
   f_cutoff = false;
   if( obj || cut ) {
    const double scale = cost_scale();
    const auto & u = f_csp->get_universes();
    const auto & c = f_csp->get_costs();
    std::ostringstream terms;
    double lo = 0 , hi = 0;  // the extremes of the sum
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
     long long mn = 0 , mx = 0;
     for( auto sl = first ; sl < last ; ++sl ) {
      const auto r = std::llround( c[ sl ] * scale );
      mn = sl > first ? std::min( mn , r ) : r;
      mx = sl > first ? std::max( mx , r ) : r;
      out << ( sl > first ? "," : "" ) << r;
      }
     lo += double( mn );
     hi += double( mx );
     out << "];\nvar 1.." << k << ": csp_p" << i << ";\n"
	 << "constraint x" << i << " = csp_u" << i << "[csp_p" << i << "];\n";
     terms << " + csp_c" << i << "[csp_p" << i << "]";
     }
    // the weight of each active soft constraint, paid if it is violated
    const auto & w = f_csp->get_weights();
    for( std::size_t h = 0 ; h < f_csp->get_number_constraints() ; ++h )
     if( f_csp->is_active( h ) && ( ! f_csp->is_hard( h ) ) ) {
      const auto r = std::llround( w[ h ] * scale );
      if( r ) {
       terms << " + " << r << " * ( 1 - bool2int( csp_b" << h << " ) )";
       hi += double( r );
       }
      }
    out << "var int: csp_obj = 0" << terms.str() << ";\n";
    if( cut ) {
     // ceil( s U + E ) - 1, written only where it cuts something, and no
     // lower than what refutes everything
     double k = std::ceil( scale * UpCutOff + rounding_error() ) - 1;
     if( k < hi ) {
      k = std::max( k , lo - 1 );
      out << "constraint csp_obj <= " << std::llround( k ) << ";\n";
      f_cutoff = true;
      }
     }
    // the objective of a "minimize x<v>" or "maximize x<v>" is in the costs,
    // and so in csp_obj, which is what the weights need
    if( obj ) {
     auto pos = line.size() - satisfy.size();
     if( ! sat ) {
      const auto mn = line.rfind( " minimize " );
      const auto mx = line.rfind( " maximize " );
      pos = ( mn == std::string::npos ? mx :
	      mx == std::string::npos ? mn : std::max( mn , mx ) );
      pos = pos == std::string::npos ? line.size() : pos + 1;
      }
     line.replace( pos , line.size() - pos , "minimize csp_obj;" );
     }
    }

   // the last assignment, still feasible, as the warm start
   if( WarmStart && ( v_prev.size() == f_csp->get_number_variables() ) &&
       ( ! v_prev.empty() ) ) {
    std::ostringstream ws;
    ws << " :: warm_start([";
    for( std::size_t i = 0 ; i < v_prev.size() ; ++i )
     ws << ( i ? "," : "" ) << "x" << i;
    ws << "],[";
    for( std::size_t i = 0 ; i < v_prev.size() ; ++i )
     ws << ( i ? "," : "" ) << v_prev[ i ];
    ws << "])";
    line.insert( 5 , ws.str() );
    }
   }
  out << line << "\n";
  }
 return( out.str() );
 }

/*--------------------------------------------------------------------------*/

std::string FlatZincCSPSolver::soft_expression( std::size_t k ,
						const std::string & line )
 const
{
 // a linear constraint is written as a sum, which MiniZinc reifies as it
 // is; the others are the call of print(), the globals with the names of
 // globals.mzn and the element of offset 1 as that of an offset, all of
 // which have a reified form
 const auto s = f_csp->get_scopes()[ k ];
 const auto p = f_csp->get_parameters()[ k ];
 std::ostringstream e;
 switch( f_csp->get_kinds()[ k ] ) {
  case( CSPBlock::kLinear ): {
   static const char * const op[] = { " <= " , " = " , " != " };
   e << "( 0";
   for( std::size_t j = 0 ; j < s.size() ; ++j )
    e << ( p[ j ] < 0 ? " - " : " + " ) << std::llabs( p[ j ] ) << " * x"
      << s[ j ];
   e << op[ p[ s.size() ] ] << p[ s.size() + 1 ] << " )";
   return( e.str() );
   }
  default: break;
  }
 static const std::string head = "constraint ";
 const auto end = line.find( ") :: " );
 std::string call = line.substr( head.size() , end + 1 - head.size() );
 static const std::pair< std::string , std::string > names[] = {
  { "fzn_all_different_int(" , "all_different(" } ,
  { "fzn_cumulative(" , "cumulative(" } };
 for( const auto & [ fzn , mzn ] : names )
  if( call.rfind( fzn , 0 ) == 0 )
   call.replace( 0 , fzn.size() , mzn );
 static const std::string element = "array_var_int_element(";
 if( call.rfind( element , 0 ) == 0 ) {
  const auto comma = call.find( ',' );
  call = "csp_element_offset(" +
         call.substr( element.size() , comma - element.size() ) + ",1" +
         call.substr( comma );
  }
 return( call );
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
 // and the weights of the active soft constraints
 const auto & w = f_csp->get_weights();
 for( std::size_t k = 0 ; k < f_csp->get_number_constraints() ; ++k )
  if( f_csp->is_active( k ) && ( ! f_csp->is_hard( k ) ) ) {
   sum += w[ k ];
   integral = integral && ( w[ k ] == std::round( w[ k ] ) );
   }
 if( integral && ( sum <= limit ) )
  return( 1 );
 return( sum > 0 ? std::min( 1e6 , limit / sum ) : 1 );
 }

/*--------------------------------------------------------------------------*/

double FlatZincCSPSolver::rounding_error( void ) const
{
 const double scale = cost_scale();
 const auto & u = f_csp->get_universes();
 const auto & c = f_csp->get_costs();
 double slack = 0;
 for( std::size_t i = 0 ; i < f_csp->get_number_variables() ; ++i ) {
  double err = 0;
  for( auto sl = u.starts()[ i ] ; sl < u.starts()[ i + 1 ] ; ++sl ) {
   const double sc = c[ sl ] * scale;
   err = std::max( err , std::abs( sc - double( std::llround( sc ) ) ) );
   }
  slack += err;
  }
 const auto & w = f_csp->get_weights();
 for( std::size_t k = 0 ; k < f_csp->get_number_constraints() ; ++k )
  if( f_csp->is_active( k ) && ( ! f_csp->is_hard( k ) ) ) {
   const double sw = w[ k ] * scale;
   slack += std::abs( sw - double( std::llround( sw ) ) );
   }
 return( slack );
 }

/*--------------------------------------------------------------------------*/

std::vector< std::string > FlatZincCSPSolver::backend_flags( bool objective )
 const
{
 std::vector< std::string > flags;
 const auto args = backend_args();
 auto it = std::find( args.begin() , args.end() , "--solver" );
 const bool driver = ( it != args.end() ) && ( ++it != args.end() );

 // the MiniZinc driver passes a flag only to a solver that declares it, and
 // what they declare is read once per executable; a FlatZinc solver called
 // directly, whose flags are not known, gets only those that a parameter
 // asks for, none of them being one that every solver takes
 std::string declared;
 bool process = false;  // the solver is an executable that the driver runs
 if( driver ) {
  const auto exe = resolve( FlatZincSolver );
  if( ( ! exe.empty() ) && ( exe != f_json_by ) ) {
   std::string out;
   double el = 0;
   f_json = ( run( exe , { "--solvers-json" } , 60 , out , el ) == 0 ) ?
            out : "";
   f_json_by = exe;
   }
  const auto entry = solver_entry( f_json , *it );
  declared = std_flags( entry );
  process = entry.find( "\"executable\"" ) != std::string::npos;
  }
 const auto has = [ & ]( const char * f ) {
  return( ( ! driver ) ||
	  ( declared.find( std::string( "\"" ) + f + "\"" ) !=
	    std::string::npos ) );
  };

 if( has( "-p" ) && ( driver || ( MaxThread != 1 ) ) ) {
  int p = MaxThread;
  if( p <= 0 )  // as many as the cores
   p = int( std::max( 1u , std::thread::hardware_concurrency() ) );
  flags.insert( flags.end() , { "-p" , std::to_string( p ) } );
  }
 if( FreeSearch && has( "-f" ) )
  flags.push_back( "-f" );
 if( ( ! objective ) && ( MaxSol > 1 ) && has( "-n" ) )
  flags.insert( flags.end() , { "-n" , std::to_string( MaxSol ) } );
 // the driver takes -i also for a solver that declares only -a, which it
 // gives for a problem with an objective
 if( driver && ( has( "-i" ) || has( "-a" ) ) )
  flags.push_back( "-i" );
 if( driver && has( "-s" ) )
  flags.push_back( "-s" );
 if( MaxTime < Inf< double >() ) {
  const auto ms = std::to_string( std::max( 1LL , std::llround( MaxTime *
								 1000 ) ) );
  // the driver stops a solver that it runs as a process at its own time
  // limit by a Ctrl-C to the whole console on Windows, which also stops
  // the programs that run this one: such a solver gets -t from the driver
  // as a flag of its own, which starts no timer of the driver, or else no
  // limit but that of run_backend()
  if( ! driver ) {
   if( has( "-t" ) )
    flags.insert( flags.end() , { "-t" , ms } );
   }
  else
   if( ! process )
    flags.insert( flags.end() , { "--time-limit" , ms } );
   else
    if( has( "-t" ) )
     flags.insert( flags.end() , { "--fzn-flags" , "-t " + ms } );
  }
 return( flags );
 }

/*--------------------------------------------------------------------------*/

int FlatZincCSPSolver::run_backend( const std::string & fzn , bool objective ,
				    std::string & out , double & elapsed )
{
 if( FlatZincSolver.empty() )
  return( -1 );

 // the arguments: those of the backend, the flags, and the FlatZinc file
 // last; the process is terminated a grace period after the time limit
 // that the backend is given, if it is still running then
 auto args = backend_args();
 const auto flags = backend_flags( objective );
 args.insert( args.end() , flags.begin() , flags.end() );
 args.push_back( fzn );
 const double limit = MaxTime < Inf< double >() ?
                      MaxTime + std::max( 1.0 , MaxTime / 10 ) : MaxTime;

 // the times of the first and of the last assignment, and the stop at the
 // first of value at most dblLwCutOff
 const auto n = f_csp->get_number_variables();
 std::size_t scanned = 0;  // what has been read of the output
 std::size_t block = 0;    // where the assignment being printed starts
 const auto watch = [ & ]( const std::string & sofar , double el ) {
  // the lines ending a solution in what has been added, read once each:
  // only complete lines, the last one being read again when it grows
  static const std::string sep = "----------";
  bool any = false;
  std::size_t last = 0 , from = scanned;
  for( auto eol = sofar.find( '\n' , from ) ; eol != std::string::npos ;
       eol = sofar.find( '\n' , from ) ) {
   if( sofar.compare( from , sep.size() , sep ) == 0 ) {
    any = true;
    last = block;
    block = eol + 1;
    }
   from = eol + 1;
   }
  scanned = from;
  if( ! any )
   return( false );
  if( f_t_first == Inf< double >() )
   f_t_first = el;
  f_t_last = el;
  if( LwCutOff == - Inf< double >() )
   return( false );
  const auto a = last_assignment( sofar.substr( last , block - last ) , n );
  if( a.empty() )
   return( false );
  try { return( f_csp->get_objective_value( a ) <= LwCutOff ); }
  catch( ... ) { return( false ); }
  };

 return( run( resolve( FlatZincSolver ) , args , limit , out , elapsed ,
	      watch ) );
 }

/*--------------------------------------------------------------------------*/

int FlatZincCSPSolver::parse_output( const std::string & out )
{
 const auto n = f_csp->get_number_variables();
 bool infeasible = false;
 bool optimal = false;

 std::istringstream in( out );
 std::string line;
 static const std::string bound = "%%%mzn-stat: objectiveBound=";
 while( std::getline( in , line ) ) {
  if( line.find( "UNSATISFIABLE" ) != std::string::npos )
   infeasible = true;
  else
   if( line.rfind( "==========" , 0 ) == 0 )  // search complete
    optimal = true;
   else
    if( line.rfind( bound , 0 ) == 0 )  // the bound the backend proves
     try { f_bound = std::stod( line.substr( bound.size() ) ); }
     catch( ... ) {}
  }
 auto latest = last_assignment( out , n );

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
 const auto & c = f_csp->get_costs();
 double rounded = 0;
 for( std::size_t i = 0 ; i < n ; ++i )
  rounded += double( std::llround(
		       c[ f_csp->value_index( i , v_sol[ i ] ) ] * scale ) );
 const auto & w = f_csp->get_weights();
 for( std::size_t k = 0 ; k < f_csp->get_number_constraints() ; ++k )
  if( f_csp->is_active( k ) && ( ! f_csp->is_hard( k ) ) &&
      ( ! f_csp->is_satisfied( k , v_sol ) ) )
   rounded += double( std::llround( w[ k ] * scale ) );
 f_lb = std::min( f_value , ( rounded - rounding_error() ) / scale );

 // a solution of a problem with no costs and no active soft constraint is
 // optimal, whether the backend proves the search complete or not
 f_complete = optimal ||
              ( ( ! f_csp->has_costs() ) && ( ! f_csp->has_soft() ) );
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
  double el = 0;
  f_listed = ( run( exe , { "--solvers" } , 60 , out , el ) == 0 ) ? out
                                                                   : "";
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
