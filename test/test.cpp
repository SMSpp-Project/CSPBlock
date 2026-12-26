/*--------------------------------------------------------------------------*/
/*------------------------------ File test.cpp -----------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Tests for CSPBlock on hand-made cases: the factory, the loader from
 * vectors and from FlatZinc (and what each refuses), the check of each kind
 * of constraint at its limits, the feasibility of an assignment and its
 * objective, the round trips through netCDF and through the writer, the
 * physical changes and what each Modification says it changes [see
 * Modification::changes()], the CSPBlockChange with its undo, the
 * abstract representation against the physical one, and FlatZincCSPSolver
 * on the 4 queens, with and without a search [see BSPar.txt], and with the
 * backends that check how its process is run [see BSPar-process.txt], and
 * the lock that TableCSPSolver and FlatZincCSPSolver take of the CSPBlock
 * in compute().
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

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <latch>
#include <memory>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "AbstractChange.h"
#include "AbstractPath.h"
#include "BlockSolverConfig.h"
#include "ColVariableSolution.h"
#include "CSPBlock.h"
#include "FakeSolver.h"
#include "FlatZincCSPSolver.h"
#include "FRealObjective.h"
#include "LinearFunction.h"
#include "TableCSPSolver.h"
#include "UpdateSolver.h"

// the checks hold in every build type, Release included
#undef NDEBUG
#include <cassert>

/*--------------------------------------------------------------------------*/
/*-------------------------------- USING -----------------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

using v_int = CSPBlock::v_int;

/// a CSPBlock whose abstract rows are in view, for the tests that change
/// them from outside

struct ViewCSPBlock : public CSPBlock {
 using CSPBlock::abstract_domain;
 using CSPBlock::v_base;
 using CSPBlock::v_alldiff;
 using CSPBlock::v_lin;
 };

/*--------------------------------------------------------------------------*/
/*------------------------------ FUNCTIONS ---------------------------------*/
/*--------------------------------------------------------------------------*/
/// loads a CSPBlock out of a FlatZinc string

static void load_string( CSPBlock & b , const std::string & text )
{
 std::istringstream in( text );
 b.load( in , 'F' );
 }

/*--------------------------------------------------------------------------*/
/// true if the call throws std::invalid_argument

static bool throws( const std::function< void( void ) > & call )
{
 try {
  call();
  }
 catch( std::invalid_argument & ) {
  return( true );
  }
 return( false );
 }

/*--------------------------------------------------------------------------*/
/// true if the call throws std::logic_error, std::invalid_argument aside

static bool refuses( const std::function< void( void ) > & call )
{
 try {
  call();
  }
 catch( std::invalid_argument & ) {
  return( false );
  }
 catch( std::logic_error & ) {
  return( true );
  }
 return( false );
 }

/*--------------------------------------------------------------------------*/
/// applies to \p b the BlockConfig of the file \p file [see BPar-I.txt]

static void apply_config( Block & b , const char * file )
{
 std::unique_ptr< Configuration > c( Configuration::deserialize( file ) );
 const auto bc = dynamic_cast< BlockConfig * >( c.get() );
 assert( bc );
 bc->apply( & b );
 }

/*--------------------------------------------------------------------------*/
/// true if the two CSPBlock have the same physical representation

static bool same( const CSPBlock & a , const CSPBlock & b )
{
 return( ( a.get_universes() == b.get_universes() ) &&
	 ( a.get_domain_mask() == b.get_domain_mask() ) &&
	 ( a.get_costs() == b.get_costs() ) &&
	 ( a.get_variable_groups() == b.get_variable_groups() ) &&
	 ( a.get_kinds() == b.get_kinds() ) &&
	 ( a.get_scopes() == b.get_scopes() ) &&
	 ( a.get_parameters() == b.get_parameters() ) &&
	 ( a.get_weights() == b.get_weights() ) &&
	 ( a.get_active() == b.get_active() ) &&
	 ( a.get_search() == b.get_search() ) );
 }

/*--------------------------------------------------------------------------*/
/// the CSPBlock written and read back through netCDF and through FlatZinc

static void round_trips( const CSPBlock & b )
{
 const char * file = "CSPBlock_unit_test.nc4";
 {
  netCDF::NcFile f( file , netCDF::NcFile::replace );
  auto g = f.addGroup( "Block" );
  b.serialize( g );
  }
 {
  netCDF::NcFile f( file , netCDF::NcFile::read );
  auto d = Block::new_Block( f.getGroup( "Block" ) );
  auto c = dynamic_cast< CSPBlock * >( d );
  assert( c && same( *c , b ) );
  delete d;
  }
 std::remove( file );

 std::ostringstream full;
 b.print( full , 'C' );
 CSPBlock p;
 load_string( p , full.str() );
 assert( same( p , b ) );
 }

/*--------------------------------------------------------------------------*/

static void test_factory( void )
{
 auto block = Block::new_Block( "CSPBlock" );
 assert( block && dynamic_cast< CSPBlock * >( block ) );
 delete block;
 auto change = Change::new_Change( "CSPBlockChange" );
 assert( change && dynamic_cast< CSPBlockChange * >( change ) );
 delete change;
 }

/*--------------------------------------------------------------------------*/

static void test_load( void )
{
 CSPBlock b;

 // the universes are sorted and their repeated values kept once
 b.load( { { 3 , 1 , 3 } , { -2 } } , { CSPBlock::kAllDifferent } ,
	 { { 0 , 1 } } , { {} } , { 5 } );
 assert( ( b.get_number_variables() == 2 ) &&
	 ( b.get_number_values() == 3 ) );
 assert( ( v_int( b.get_universe( 0 ).begin() , b.get_universe( 0 ).end() )
	   == v_int{ 1 , 3 } ) );
 assert( ( b.get_domain( 0 ) == v_int{ 1 , 3 } ) && ( ! b.is_hard( 0 ) ) );
 assert( ( b.value_index( 0 , 3 ) == 1 ) && ( b.value_index( 1 , -2 ) == 2 ) &&
	 ( b.value_index( 0 , 2 ) == Inf< Block::Index >() ) &&
	 ( b.value_index( 2 , 1 ) == Inf< Block::Index >() ) );

 // whatever is wrong throws and leaves the CSPBlock as it was
 const CSPBlock::v_v_int u = { { 0 , 1 } , { 0 , 1 } };
 const auto bad = [ & ]( int kind , v_int scope , v_int param ,
			 double w = Inf< double >() ) {
  return( throws( [ & ]() {
   b.load( CSPBlock::v_v_int( u ) , { kind } , { scope } , { param } ,
	   { w } ); } ) );
  };
 assert( throws( [ & ]() { b.load( { { 1 } , {} } , {} , {} , {} ); } ) );
 assert( bad( CSPBlock::kAllDifferent , { 0 , 2 } , {} ) );
 assert( bad( CSPBlock::kAllDifferent , { -1 } , {} ) );
 assert( bad( CSPBlock::kAllDifferent , { 0 } , { 1 } ) );
 assert( bad( CSPBlock::kNumberKinds , { 0 } , {} ) );
 assert( bad( CSPBlock::kExtension , {} , {} ) );
 assert( bad( CSPBlock::kExtension , { 0 , 1 } , { 1 , 0 , 1 } ) );
 assert( bad( CSPBlock::kLinear , { 0 , 1 } , { 1 , 1 , CSPBlock::kLE } ) );
 assert( bad( CSPBlock::kLinear , { 0 } , { 1 , 7 , 0 } ) );
 assert( bad( CSPBlock::kElement , { 0 , 1 } , { 0 } ) );
 assert( bad( CSPBlock::kCumulative , { 0 } , { 1 , -1 , 1 } ) );
 assert( bad( CSPBlock::kCumulative , { 0 } , { 1 , 1 } ) );
 assert( bad( CSPBlock::kAllDifferent , { 0 } , {} , -1 ) );
 assert( bad( CSPBlock::kAllDifferent , { 0 } , {} ,
	      std::numeric_limits< double >::quiet_NaN() ) );
 assert( ( b.get_number_variables() == 2 ) && ( b.get_weights()[ 0 ] == 5 ) );

 // the empty scopes allowed: linear, alldifferent and cumulative
 b.load( CSPBlock::v_v_int( u ) ,
	 { CSPBlock::kLinear , CSPBlock::kAllDifferent ,
	   CSPBlock::kCumulative } , { {} , {} , {} } ,
	 { { CSPBlock::kLE , -1 } , {} , { 0 } } );
 const v_int a = { 0 , 0 };
 assert( ( ! b.is_satisfied( 0 , a ) ) && b.is_satisfied( 1 , a ) &&
	 b.is_satisfied( 2 , a ) && b.all_hard() );
 round_trips( b );

 // no variable at all
 b.load( {} , {} , {} , {} );
 assert( b.is_feasible( v_int{} ) );
 round_trips( b );
 }

/*--------------------------------------------------------------------------*/

static void test_flatzinc( void )
{
 CSPBlock b;
 load_string( b ,
  "% a comment\n"
  "predicate my_pred(array [int] of var int: x);\n"
  "int: n = 3;\n"
  "bool: t = true;\n"
  "array [1..3] of int: c = [2, -1, 1];\n"
  "set of int: S = {2, 4};\n"
  "var 1..3: a :: output_var;\n"
  "var {1, 5, 7}: b2 :: var_is_introduced;\n"
  "var bool: f;\n"
  "var 0..9: k = 4;\n"
  "var 1..2: al = a;\n"
  "array [1..3] of var int: xs :: output_array([1..3]) = [a, b2, 5];\n"
  "constraint int_lin_le(c, [a, b2, k], 10);\n"
  "constraint int_lin_eq([1, 1], [a, 3], n) :: domain;\n"
  "constraint int_lt(a, 2);\n"
  "constraint int_ge(a, b2);\n"
  "constraint bool2int(f, a);\n"
  "constraint fzn_all_different_int(xs) :: weight(2.5);\n"
  "constraint array_var_int_element(a, xs, b2) :: inactive;\n"
  "constraint array_int_element(a, [10, 20, 30], 20);\n"
  "constraint set_in(k, S);\n"
  "constraint table_int([a, f], [1, 0, 2, 1]);\n"
  "constraint fzn_cumulative([a, b2], [2, 1], [1, 1], 1);\n"
  "solve :: int_search(xs, input_order, indomain_min, complete) "
  "maximize b2;\n" );

 // a, b2, f, k, and the variables of the values 5 and 20 (al is a, and
 // the values in the linear constraints go in their right-hand sides)
 assert( b.get_number_variables() == 6 );
 assert( ( b.get_domain( 0 ) == v_int{ 1 , 2 } ) &&
	 ( b.get_universe( 0 ).size() == 3 ) );
 assert( ( b.get_domain( 3 ) == v_int{ 4 } ) &&
	 ( b.get_universe( 3 ).size() == 10 ) );
 assert( ( b.get_domain( 4 ) == v_int{ 5 } ) );
 assert( b.get_number_constraints() == 11 );

 const auto & k = b.get_kinds();
 assert( ( k == v_int{ CSPBlock::kLinear , CSPBlock::kLinear ,
		       CSPBlock::kLinear , CSPBlock::kLinear ,
		       CSPBlock::kLinear , CSPBlock::kAllDifferent ,
		       CSPBlock::kElement , CSPBlock::kExtension ,
		       CSPBlock::kExtension , CSPBlock::kExtension ,
		       CSPBlock::kCumulative } ) );
 // the value 3 among the terms goes in the right-hand side
 const auto p1 = b.get_parameters()[ 1 ];
 assert( ( b.get_scopes()[ 1 ].size() == 1 ) &&
	 ( v_int( p1.begin() , p1.end() ) ==
	   v_int{ 1 , CSPBlock::kEQ , 0 } ) );
 // a < 2 is a - 2 <= -1, i.e., a <= 1
 const auto p2 = b.get_parameters()[ 2 ];
 assert( ( v_int( p2.begin() , p2.end() ) ==
	   v_int{ 1 , CSPBlock::kLE , 1 } ) );
 assert( ( b.get_weights()[ 5 ] == 2.5 ) && ( ! b.is_active( 6 ) ) &&
	 b.is_active( 5 ) );

 // maximize b2: the value d costs - d
 assert( ( b.get_costs()[ b.value_index( 1 , 7 ) ] == -7 ) &&
	 ( b.get_costs()[ b.value_index( 0 , 1 ) ] == 0 ) );

 // a = 1, b2 = 1, f = 1: a + 3 = 3 fails, as do the alldifferent and
 // the table, the others hold
 v_int x = { 1 , 1 , 1 , 4 , 5 , 20 };
 assert( ( ! b.is_satisfied( 1 , x ) ) && b.is_satisfied( 0 , x ) &&
	 b.is_satisfied( 2 , x ) && b.is_satisfied( 3 , x ) &&
	 b.is_satisfied( 4 , x ) );
 assert( ( ! b.is_satisfied( 5 , x ) ) && b.is_satisfied( 8 , x ) &&
	 ( ! b.is_satisfied( 9 , x ) ) );
 assert( ! b.is_feasible( x ) );

 // the search, over the variables of the CSPBlock
 assert( b.get_search() ==
	 "int_search([x0,x1,5],input_order,indomain_min,complete)" );
 round_trips( b );

 // more annotations, bool_search over a variable of bool type and the
 // names of the parameters
 CSPBlock s;
 load_string( s ,
  "int: n = 2;\n"
  "var bool: f;\n"
  "var 1..3: a;\n"
  "array [1..2] of var int: xs = [a, n];\n"
  "constraint int_le(a, n);\n"
  "solve :: seq_search([bool_search([f], input_order, indomain_max, "
  "complete), int_search(xs, first_fail, indomain_split, complete)]) "
  ":: restart_luby(n) satisfy;\n" );
 assert( s.get_search() ==
	 "seq_search([int_search([x0],input_order,indomain_max,complete),"
	 "int_search([x1,2],first_fail,indomain_split,complete)]) :: "
	 "restart_luby(2)" );
 round_trips( s );
 s.set_search( {} );
 std::ostringstream o;
 s.print( o , 'C' );
 assert( o.str().find( "\nsolve satisfy;\n" ) != std::string::npos );
 round_trips( s );

 // what is not supported, or wrong
 const auto bad = [ & ]( const std::string & t ) {
  return( throws( [ & ]() { load_string( b , t ); } ) );
  };
 assert( bad( "var int: x;\nsolve satisfy;\n" ) );
 assert( bad( "var float: x;\nsolve satisfy;\n" ) );
 assert( bad( "var 1..2: x;\nconstraint int_times(x, x, x);\n" ) );
 assert( bad( "var 1..2: x;\nconstraint int_le(x, y);\n" ) );
 assert( bad( "var 1..2: x;\nvar 1..2: x;\n" ) );
 assert( bad( "var 1..2: x\n" ) );
 assert( bad( "var 1..2: x :: cost([1]);\n" ) );
 assert( bad( "var 1..2: x :: universe({1});\n" ) );
 assert( bad( "var 1..2: x;\nconstraint fzn_table_int([x, x], [1]);\n" ) );
 assert( bad( "var 1..2: x;\nconstraint int_le(x, 1) :: weight(-1);\n" ) );
 assert( bad( "var 1..2: x;\nconstraint int_le(x, 9999999999);\n" ) );
 assert( bad( "var 1..99999999: x;\n" ) );
 assert( bad( "var 1..2: x;\nsolve optimize x;\n" ) );
 assert( bad( "var 1..2: x @ 1;\n" ) );
 assert( b.get_number_variables() == 6 );  // left as it was
 assert( throws( [ & ]() {
  std::istringstream in( "" );
  b.load( in , 'D' ); } ) );
 }

/*--------------------------------------------------------------------------*/

static void test_constraints( void )
{
 CSPBlock b;
 // five variables over 0..9
 b.load( CSPBlock::v_v_int( 5 , { 0 , 1 , 2 , 3 , 4 , 5 , 6 , 7 , 8 , 9 } ) ,
	 { CSPBlock::kExtension , CSPBlock::kConflicts , CSPBlock::kLinear ,
	   CSPBlock::kLinear , CSPBlock::kLinear , CSPBlock::kAllDifferent ,
	   CSPBlock::kElement , CSPBlock::kElement , CSPBlock::kCumulative ,
	   CSPBlock::kCumulative , CSPBlock::kExtension } ,
	 { { 0 , 1 } , { 0 , 1 } , { 0 , 1 , 0 } , { 0 , 1 } , { 0 , 1 } ,
	   { 0 , 1 , 0 } , { 0 , 1 , 2 , 3 } , { 0 , 1 , 2 , 3 } ,
	   { 0 , 1 , 2 } , { 0 , 1 } , { 0 } } ,
	 { { 1 , 2 , 3 , 4 } , { 1 , 2 } ,
	   { 2 , -1 , 1 , CSPBlock::kLE , 6 } ,  // 3 a_0 - a_1 <= 6
	   { 1 , 1 , CSPBlock::kEQ , 5 } , { 1 , 1 , CSPBlock::kNE , 5 } ,
	   {} , { 1 } , { -2 } ,
	   { 2 , 2 , 0 , 1 , 1 , 5 , 1 } ,   // the third task uses nothing
	   { 0 , 3 , 3 , 3 , 3 } , {} } );    // an empty table
 // the values not given are 0
 const auto sat = [ & ]( Block::Index k , v_int a ) {
  a.resize( 5 , 0 );
  return( b.is_satisfied( k , a ) );
  };
 // the tables
 assert( sat( 0 , { 3 , 4 } ) && ( ! sat( 0 , { 3 , 2 } ) ) );
 assert( ( ! sat( 1 , { 1 , 2 } ) ) && sat( 1 , { 2 , 1 } ) );
 assert( ! sat( 10 , { 0 } ) );
 // linear, a variable appearing twice, at the limit and beyond
 assert( sat( 2 , { 2 } ) && ( ! sat( 2 , { 3 , 2 } ) ) );
 assert( sat( 3 , { 2 , 3 } ) && ( ! sat( 3 , { 2 , 2 } ) ) );
 assert( ( ! sat( 4 , { 2 , 3 } ) ) && sat( 4 , { 2 , 2 } ) );
 // alldifferent with a variable twice is never satisfied
 assert( ! sat( 5 , { 1 , 2 } ) );
 // element of offset 1: x_{i - 1} = z, i in 1..2
 assert( sat( 6 , { 1 , 7 , 7 , 3 } ) && sat( 6 , { 2 , 3 , 7 , 3 } ) );
 assert( ( ! sat( 6 , { 2 , 7 , 7 , 3 } ) ) &&
	 ( ! sat( 6 , { 0 , 7 , 7 , 3 } ) ) &&
	 ( ! sat( 6 , { 3 , 3 , 7 , 3 } ) ) );
 // element of offset -2: i - o is at least 2 for i in 0..9, out of range
 assert( ! sat( 7 , { 0 , 3 , 7 , 3 } ) );
 // cumulative: tasks of 2 units, usage 1 and 1, capacity 1; one task ends
 // where the next starts, which is allowed; the third uses nothing
 assert( sat( 8 , { 0 , 2 , 1 } ) && sat( 8 , { 2 } ) );
 assert( ! sat( 8 , { 0 , 1 } ) );
 // a task of duration 0 uses nothing, the other alone fits exactly
 assert( sat( 9 , { 4 , 4 } ) );
 // the assignment must have one value per variable
 assert( throws( [ & ]() { (void) b.is_satisfied( 0 , v_int{ 1 } ); } ) );
 assert( throws( [ & ]() { (void) b.is_satisfied( 11 , v_int( 5 , 0 ) ); } ) );
 }

/*--------------------------------------------------------------------------*/

static void test_feasible( void )
{
 CSPBlock b;
 load_string( b ,
  "var 1..3: x :: universe(0..3) :: cost([0.5, 1, 2, 3]);\n"
  "var 1..3: y;\n"
  "constraint int_ne(x, y);\n"
  "constraint int_le(x, y) :: weight(4);\n"
  "constraint int_eq(x, 2) :: inactive;\n"
  "solve satisfy;\n" );
 assert( b.has_costs() && ( ! b.all_hard() ) );
 assert( b.is_feasible( v_int{ 3 , 1 } ) );
 assert( ( b.get_violated_weight( v_int{ 3 , 1 } ) == 4 ) &&
	 ( b.get_objective_value( v_int{ 3 , 1 } ) == 7 ) );
 assert( ( b.get_objective_value( v_int{ 1 , 3 } ) == 1 ) );
 assert( ! b.is_feasible( v_int{ 2 , 2 } ) );     // a hard one
 assert( ! b.is_feasible( v_int{ 0 , 1 } ) );     // 0 out of the domain
 assert( b.get_objective_value( v_int{ 0 , 1 } ) == 0.5 );
 assert( throws( [ & ]() {
  (void) b.get_objective_value( v_int{ 9 , 1 } ); } ) );
 assert( throws( [ & ]() { (void) b.is_feasible( v_int{ 1 } ); } ) );
 round_trips( b );
 }

/*--------------------------------------------------------------------------*/

static void test_round_trips( void )
{
 // every kind, both operators, an offset other than 1, groups, a domain
 // emptied, soft and inactive constraints, costs of no simple form
 CSPBlock b;
 b.load( { { -3 , 0 , 7 } , { 1 , 2 } , { 0 , 1 , 2 } , { 5 } } ,
	 { CSPBlock::kExtension , CSPBlock::kConflicts , CSPBlock::kLinear ,
	   CSPBlock::kLinear , CSPBlock::kAllDifferent , CSPBlock::kElement ,
	   CSPBlock::kElement , CSPBlock::kCumulative , CSPBlock::kLinear } ,
	 { { 0 , 1 } , { 1 , 2 } , { 0 , 1 , 1 } , {} , { 1 , 2 , 3 } ,
	   { 2 , 0 , 1 , 3 } , { 2 , 0 , 1 , 3 } , { 0 , 2 } , { 3 } } ,
	 { { -3 , 1 , 7 , 2 } , { 1 , 1 } ,
	   { 1 , -2 , 3 , CSPBlock::kEQ , 4 } ,
	   { CSPBlock::kLE , 0 } , {} , { 1 } , { 0 } , { 1 , 2 , 1 , 1 , 1 } ,
	   { 1 , CSPBlock::kNE , 5 } } ,
	 { Inf< double >() , 3 , 0 , Inf< double >() , 0.1 , Inf< double >() ,
	   7 , Inf< double >() , 1e-300 } );
 b.set_variable_groups( { 0 , 1 , 1 , 0 } );
 b.chg_domains( Block::Subset{ 0 , 3 } , { { 7 , -3 } , {} } );
 std::vector< double > c = { 1.5 , 0 , -1 , 0 , 0 , 0 , 0 , 0 , 1.0 / 3 };
 b.chg_costs( c , Block::Range( 0 , 9 ) );
 b.chg_active( false , Block::Subset{ 2 , 5 } );
 assert( ( b.get_domain( 3 ).empty() ) &&
	 ( b.get_domain( 0 ) == v_int{ -3 , 7 } ) );
 round_trips( b );

 // the costs of minimize and of maximize of a single variable are written
 // as the solve item, and read back the same
 for( double s : { 1.0 , -1.0 } ) {
  CSPBlock m;
  m.load( { { 1 , 2 } , { -4 , 0 , 6 } } , {} , {} , {} );
  std::vector< double > mc = { 0 , 0 , -4 * s , 0 , 6 * s };
  m.chg_costs( mc , Block::Range( 0 , 5 ) );
  std::ostringstream o;
  m.print( o , 'C' );
  assert( o.str().find( s > 0 ? "solve minimize x1;" : "solve maximize x1;" )
	  != std::string::npos );
  assert( o.str().find( "cost(" ) == std::string::npos );
  round_trips( m );
  }

 // the summary line
 std::ostringstream o;
 b.print( o );
 assert( o.str() == "CSPBlock with 4 variables and 9 constraints\n" );
 }

/*--------------------------------------------------------------------------*/

static void test_modifications( void )
{
 using M = Modification;
 const auto inf = Inf< double >();
 CSPBlock b;
 load_string( b ,
  "var 1..3: x;\n"
  "var 1..3: y;\n"
  "constraint int_ne(x, y);\n"
  "constraint int_le(x, y) :: weight(4);\n"
  "solve satisfy;\n" );
 FakeSolver fs;
 b.register_Solver( & fs );

 // the call issues exactly n CSPBlockMod, of type t, the first saying it
 // changes c, and none if n is 0
 const auto mods = [ & ]( const std::function< void( void ) > & call ,
			  unsigned n , int t = 0 , M::ModConcern c = 0 ) {
  {
   auto lck = fs.scoped_lock_Modification_list();
   fs.get_Modification_list().clear();
   }
  call();
  std::vector< std::shared_ptr< CSPBlockMod > > got;
  auto lck = fs.scoped_lock_Modification_list();
  for( auto & mod : fs.get_Modification_list() )
   if( auto sm = std::dynamic_pointer_cast< CSPBlockMod >( mod ) )
    got.push_back( sm );
  fs.get_Modification_list().clear();
  lck.unlock();
  assert( got.size() == n );
  if( n ) {
   assert( got.front()->type() == t );
   assert( got.front()->changes() == c );
   }
  return( got );
  };

 // domains: shrink, grow, both, nothing
 mods( [ & ]() { b.chg_domains( Block::Subset{ 1 } , { { 1 , 2 } } ); } , 1 ,
       CSPBlockMod::eChgDomain , M::eModPhys | M::eRegnShrink );
 mods( [ & ]() { b.chg_domains( CSPBlock::v_v_int{ { 1 , 2 , 3 } } ,
					 Block::Range( 1 , 2 ) ); } ,
       1 , CSPBlockMod::eChgDomain , M::eModPhys | M::eRegnGrow );
 auto got = mods( [ & ]() {
  b.chg_domains( Block::Subset{ 1 , 0 } , { { 3 } , { 1 , 2 , 3 } } ); } , 1 ,
  CSPBlockMod::eChgDomain , M::eModPhys | M::eRegnShrink );
 assert( ( std::static_pointer_cast< CSPBlockSbstMod >( got.front() )->nms()
	   == Block::Subset{ 1 } ) );
 mods( [ & ]() { b.chg_domains( Block::Subset{ 1 } , { { 3 , 3 } } ); } , 0 );
 mods( [ & ]() {
  b.chg_domains( Block::Subset{ 0 , 1 } , { { 1 } , { 1 , 2 , 3 } } ); } , 1 ,
  CSPBlockMod::eChgDomain , M::eModPhys | M::eRegnShrink | M::eRegnGrow );
 // wrong ones change nothing
 assert( throws( [ & ]() {
  b.chg_domains( Block::Subset{ 0 } , { { 4 } } ); } ) );
 assert( throws( [ & ]() {
  b.chg_domains( Block::Subset{ 0 , 0 } , { {} , {} } ); } ) );
 assert( throws( [ & ]() {
  b.chg_domains( Block::Subset{ 2 } , { {} } ); } ) );
 assert( b.get_domain( 0 ) == v_int{ 1 } );

 // values: new ones join the universe and the domain, and the slots after
 // them move with their costs
 std::vector< double > c = { 9 };
 b.chg_costs( c , Block::Subset{ 3 } );  // y = 1
 mods( [ & ]() { b.add_values( { 0 } , { { 0 , 2 , 5 } } ); } , 1 ,
       CSPBlockMod::eAddValues , M::eModPhys | M::eRegnGrow );
 assert( ( b.get_domain( 0 ) == v_int{ 0 , 1 , 5 } ) &&
	 ( b.get_universe( 0 ).size() == 5 ) &&
	 ( b.get_number_values() == 8 ) );
 assert( b.get_costs()[ b.value_index( 1 , 1 ) ] == 9 );
 mods( [ & ]() { b.add_values( { 0 } , { { 1 , 5 } } ); } , 0 );

 // costs, by Range and by Subset, and nothing if they do not change
 c = { 1 , 2 };
 mods( [ & ]() { b.chg_costs( c , Block::Range( 0 , 2 ) ); } , 1 ,
       CSPBlockMod::eChgCost , M::ePhysObj );
 mods( [ & ]() { b.chg_costs( c , Block::Range( 0 , 2 ) ); } , 0 );
 c = { 3 , 4 };
 mods( [ & ]() { b.chg_costs( c , Block::Subset{ 7 , 6 } ); } , 1 ,
       CSPBlockMod::eChgCost , M::ePhysObj );
 assert( ( b.get_costs()[ 6 ] == 4 ) && ( b.get_costs()[ 7 ] == 3 ) );
 c = { inf };
 assert( throws( [ & ]() { b.chg_costs( c , Block::Range( 0 , 1 ) ); } ) );

 // weights
 const auto obj = M::ePhysObj;
 std::vector< double > w = { 2 };
 mods( [ & ]() { b.chg_weights( w , Block::Range( 1 , 2 ) ); } , 1 ,
       CSPBlockMod::eChgWeight , obj );
 w = { inf };
 mods( [ & ]() { b.chg_weights( w , Block::Subset{ 1 } ); } , 1 ,
       CSPBlockMod::eChgWeight , obj | M::eModCnsSide | M::eRegnShrink );
 w = { 1 , inf };
 mods( [ & ]() { b.chg_weights( w , Block::Range( 0 , 2 ) ); } , 1 ,
       CSPBlockMod::eChgWeight , obj | M::eModCnsSide | M::eRegnGrow );
 w = { -1 };
 assert( throws( [ & ]() { b.chg_weights( w , Block::Subset{ 0 } ); } ) );

 // activity: constraint 0 soft, 1 hard
 mods( [ & ]() { b.chg_active( false , Block::Range( 0 , 2 ) ); } , 1 ,
       CSPBlockMod::eChgActive ,
       M::eModPhys | M::eModCnsSide | M::eRegnGrow | M::eObjDown );
 mods( [ & ]() { b.chg_active( false , Block::Subset{ 1 } ); } , 0 );
 mods( [ & ]() { b.chg_active( true , Block::Subset{ 1 } ); } , 1 ,
       CSPBlockMod::eChgActive ,
       M::eModPhys | M::eModCnsSide | M::eRegnShrink );

 // constraints and variables added
 mods( [ & ]() {
  b.add_constraints( { CSPBlock::kAllDifferent } , { { 0 , 1 } } , { {} } );
  } , 1 , CSPBlockMod::eAddConstraints ,
  M::eModPhys | M::eModCnsSet | M::eRegnShrink | M::eObjUp );
 assert( ( b.get_number_constraints() == 3 ) && b.is_active( 2 ) );
 assert( throws( [ & ]() {
  b.add_constraints( { CSPBlock::kAllDifferent } , { { 0 , 2 } } , { {} } );
  } ) );
 mods( [ & ]() { b.add_variables( { { 4 , 2 } } ); } , 1 ,
       CSPBlockMod::eAddVariables , M::eModPhys | M::eEffAny );
 assert( ( b.get_number_variables() == 3 ) &&
	 ( b.get_domain( 2 ) == v_int{ 2 , 4 } ) &&
	 ( b.get_costs().back() == 0 ) );
 assert( throws( [ & ]() { b.add_variables( { {} } ); } ) );
 assert( throws( [ & ]() { b.add_variables( { { 1 } } , { 0 } ); } ) );
 b.set_variable_groups( { 0 , 0 , 1 } );
 assert( throws( [ & ]() { b.add_variables( { { 1 } } ); } ) );
 b.add_variables( { { 1 } } , { 2 } );
 assert( b.get_variable_groups() == v_int( { 0 , 0 , 1 , 2 } ) );
 assert( throws( [ & ]() { b.set_variable_groups( { 0 } ); } ) );
 assert( throws( [ & ]() { b.set_variable_groups( { 0 , 0 , -1 , 0 } ); } ) );
 round_trips( b );

 b.unregister_Solver( & fs );
 }

/*--------------------------------------------------------------------------*/

static void test_changes( void )
{
 CSPBlock b;
 b.load( { { 1 , 2 , 3 , 4 } , { 1 , 2 , 3 , 4 } } , {} , {} , {} );

 // a change, then its undo, brings the domains back
 const auto check = [ & ]( CSPBlockChange & ch , v_int d0 , v_int d1 ) {
  const auto o0 = b.get_domain( 0 ) , o1 = b.get_domain( 1 );
  auto undo = ch.apply( & b , true );
  assert( ( b.get_domain( 0 ) == d0 ) && ( b.get_domain( 1 ) == d1 ) );
  assert( undo && static_cast< CSPBlockChange * >( undo )->type() ==
	  CSPBlockChange::eSetDomain );
  // the undo through netCDF
  const char * file = "CSPBlock_unit_test_change.nc4";
  {
   netCDF::NcFile f( file , netCDF::NcFile::replace );
   auto g = f.addGroup( "Change" );
   undo->serialize( g );
   }
  delete undo;
  {
   netCDF::NcFile f( file , netCDF::NcFile::read );
   std::unique_ptr< Change > u( Change::new_Change( f.getGroup( "Change" ) ) );
   assert( u );
   u->apply( & b );
   }
  std::remove( file );
  assert( ( b.get_domain( 0 ) == o0 ) && ( b.get_domain( 1 ) == o1 ) );
  ch.apply( & b );
  };

 CSPBlockChange a( CSPBlockChange::eSplitLE , { 0 , 1 } , { 3 , 1 } );
 check( a , { 1 , 2 , 3 } , { 1 } );
 CSPBlockChange r( CSPBlockChange::eRemove , { 0 , 1 } , { 2 , 3 } );
 check( r , { 1 , 3 } , { 1 } );
 CSPBlockChange s( CSPBlockChange::eSplitGT , { 0 } , { 1 } );
 check( s , { 3 } , { 1 } );
 CSPBlockChange e( CSPBlockChange::eAssign , { 1 } , { 4 } );  // not there
 check( e , { 3 } , {} );
 CSPBlockChange d( CSPBlockChange::eSetDomain , { 1 , 0 } , { 2 , 4 } ,
		   { 2 , 0 } );
 check( d , {} , { 2 , 4 } );

 // what is wrong throws, and changes nothing
 CSPBlockChange w1( CSPBlockChange::eAssign , { 0 , 0 } , { 1 , 1 } );
 CSPBlockChange w2( CSPBlockChange::eAssign , { 2 } , { 1 } );
 CSPBlockChange w3( CSPBlockChange::eSetDomain , { 0 } , { 1 } , { 2 } );
 CSPBlockChange w4;
 for( auto ch : { & w1 , & w2 , & w3 , & w4 } )
  assert( throws( [ & ]() { delete ch->apply( & b , true ); } ) );
 assert( ( b.get_domain( 0 ).empty() ) &&
	 ( b.get_domain( 1 ) == v_int{ 2 , 4 } ) );
 }

/*--------------------------------------------------------------------------*/
/// the box of the ColVariable \p x, nullptr if it has none

static const BoxConstraint * box_of( const ColVariable & x )
{
 for( Block::Index j = 0 ; j < x.get_num_active() ; ++j )
  if( auto bx = dynamic_cast< const BoxConstraint * >( x.get_active( j ) ) )
   return( bx );
 return( nullptr );
 }

/*--------------------------------------------------------------------------*/
/// the current domains of \p b against their abstract view [see the class
/// CSPBlock]: with the indicators each domain is the values within the box
/// whose indicator is not fixed to 0, the value of a fixed ColVariable or of
/// an indicator fixed to 1 alone; without them it is within that set

static void check_view( CSPBlock & b )
{
 auto & x = b.get_abstract_variables();
 const auto & y = b.get_indicators();
 const auto & start = b.get_universes().starts();
 const auto & val = b.get_universes().values();
 for( Block::Index i = 0 ; i < x.size() ; ++i ) {
  const auto bx = box_of( x[ i ] );
  assert( bx );
  v_int view;
  for( auto s = start[ i ] ; s < start[ i + 1 ] ; ++s ) {
   bool in = ( bx->get_lhs() <= val[ s ] ) && ( val[ s ] <= bx->get_rhs() );
   if( x[ i ].is_fixed() )
    in = in && ( std::lround( x[ i ].get_value() ) == val[ s ] );
   if( ! y.empty() ) {
    in = in && ! ( y[ s ].is_fixed() && ( y[ s ].get_value() < 0.5 ) );
    for( auto t = start[ i ] ; t < start[ i + 1 ] ; ++t )
     if( ( t != s ) && y[ t ].is_fixed() && ( y[ t ].get_value() > 0.5 ) )
      in = false;
    }
   if( in )
    view.push_back( val[ s ] );
   }
  const auto d = b.get_domain( i );
  if( y.empty() )
   assert( std::includes( view.begin() , view.end() , d.begin() ,
			  d.end() ) );
  else
   assert( d == view );
  }
 }

/*--------------------------------------------------------------------------*/
/// generates the abstract representation and checks it against the physical
/** Builds the abstract Variable and Constraint of \p b, then, for each
 * assignment in \p cases, sets the values of the ColVariable and checks that
 * the abstract feasibility is_feasible( true ) agrees with the physical
 * is_feasible( std::span ); the domains of \p b must be contiguous and free
 * of holes, so that the box of each variable is exactly its domain and the
 * two representations coincide. */

static void check_abstract( CSPBlock & b , const std::vector< v_int > & cases )
{
 b.generate_abstract_variables();
 b.generate_abstract_constraints();
 assert( b.get_abstract_variables().size() == b.get_number_variables() );
 check_view( b );

 auto & var = b.get_abstract_variables();
 for( const auto & a : cases ) {
  assert( a.size() == var.size() );
  for( std::size_t i = 0 ; i < a.size() ; ++i )
   var[ i ].set_value( a[ i ] );
  const bool phys = b.is_feasible( std::span< const int >( a ) );
  const bool abst = b.is_feasible( true );
  assert( phys == abst );
  }
 }

/*--------------------------------------------------------------------------*/

static void test_abstract( void )
{
 // an alldifferent instance: 3 variables over 0..3, all pairwise different
 {
  CSPBlock b;
  b.load( CSPBlock::v_v_int( 3 , { 0 , 1 , 2 , 3 } ) ,
	  { CSPBlock::kAllDifferent } , { { 0 , 1 , 2 } } , { {} } );
  check_abstract( b , { { 0 , 1 , 2 } ,    // feasible
			{ 3 , 2 , 1 } ,    // feasible
			{ 0 , 0 , 1 } ,    // alldifferent violated
			{ 2 , 2 , 2 } ,    // alldifferent violated
			{ 0 , 1 , 3 } } ); // feasible
 }

 // a linear instance: 2 variables over 0..5, a <=, an == and a constraint
 // with a repeated variable (2 x - x = x <= 3), to exercise the aggregation
 {
  CSPBlock b;
  b.load( CSPBlock::v_v_int( 2 , { 0 , 1 , 2 , 3 , 4 , 5 } ) ,
	  { CSPBlock::kLinear , CSPBlock::kLinear , CSPBlock::kLinear } ,
	  { { 0 , 1 } , { 0 , 1 } , { 0 , 0 } } ,
	  { { 1 , 1 , CSPBlock::kLE , 5 } ,    // x + y <= 5
	    { 1 , -1 , CSPBlock::kEQ , 1 } ,   // x - y == 1
	    { 2 , -1 , CSPBlock::kLE , 3 } } );  // x <= 3
  check_abstract( b , { { 3 , 2 } ,    // feasible: 5<=5, 1==1, 3<=3
			{ 1 , 0 } ,    // feasible
			{ 4 , 2 } ,    // x + y = 6 > 5
			{ 2 , 2 } ,    // x - y = 0 != 1
			{ 4 , 3 } ,    // x + y = 7 > 5 and x = 4 > 3
			{ 5 , 4 } } ); // x + y = 9 > 5
 }

 // a not-equal linear constraint, which is not a single row: x != 3
 {
  CSPBlock b;
  b.load( { { 0 , 1 , 2 , 3 , 4 } } , { CSPBlock::kLinear } , { { 0 } } ,
	  { { 1 , CSPBlock::kNE , 3 } } );
  check_abstract( b , { { 0 } , { 2 } , { 3 } , { 4 } } );
 }

 // a positive table (kExtension): the pairs (0,1) and (2,3) over 0..3
 {
  CSPBlock b;
  b.load( CSPBlock::v_v_int( 2 , { 0 , 1 , 2 , 3 } ) ,
	  { CSPBlock::kExtension } , { { 0 , 1 } } , { { 0 , 1 , 2 , 3 } } );
  check_abstract( b , { { 0 , 1 } ,    // a tuple: feasible
			{ 2 , 3 } ,    // a tuple: feasible
			{ 1 , 1 } ,    // not a tuple
			{ 3 , 0 } } ); // not a tuple
 }

 // a negative table (kConflicts): the pairs (0,0) and (1,1) forbidden, 0..3
 {
  CSPBlock b;
  b.load( CSPBlock::v_v_int( 2 , { 0 , 1 , 2 , 3 } ) ,
	  { CSPBlock::kConflicts } , { { 0 , 1 } } , { { 0 , 0 , 1 , 1 } } );
  check_abstract( b , { { 0 , 1 } ,    // not forbidden: feasible
			{ 3 , 3 } ,    // not forbidden: feasible
			{ 0 , 0 } ,    // forbidden
			{ 1 , 1 } } ); // forbidden
 }

 // an element of offset 1: with the scope ( i , z , x_0 , x_1 ), i selects
 // x_{i - 1} and forces it equal to z; i over 1..2, the others over 0..3
 {
  CSPBlock b;
  b.load( { { 1 , 2 } , { 0 , 1 , 2 , 3 } , { 0 , 1 , 2 , 3 } ,
	    { 0 , 1 , 2 , 3 } } , { CSPBlock::kElement } ,
	  { { 0 , 1 , 2 , 3 } } , { { 1 } } );
  check_abstract( b , { { 1 , 2 , 2 , 0 } ,    // i=1: x_0=2=z: feasible
			{ 2 , 0 , 3 , 0 } ,    // i=2: x_1=0=z: feasible
			{ 1 , 2 , 0 , 3 } ,    // i=1: x_0=0 != z=2
			{ 2 , 1 , 3 , 2 } } ); // i=2: x_1=2 != z=1
 }

 // a cumulative: two tasks of duration 2 and usage 1, capacity 1, over 0..3;
 // feasible only when the two do not overlap in time
 {
  CSPBlock b;
  b.load( CSPBlock::v_v_int( 2 , { 0 , 1 , 2 , 3 } ) ,
	  { CSPBlock::kCumulative } , { { 0 , 1 } } ,
	  { { 2 , 2 , 1 , 1 , 1 } } );
  check_abstract( b , { { 0 , 2 } ,    // [0,2) and [2,4): feasible
			{ 2 , 0 } ,    // [2,4) and [0,2): feasible
			{ 0 , 1 } ,    // overlap on [1,2): usage 2 > 1
			{ 1 , 0 } } ); // overlap on [1,2)
 }

 // an inactive hard constraint and a soft one are not in the abstract
 // representation, so an assignment violating only them is abstract-feasible
 // while it is still physically feasible (is_feasible ignores both)
 {
  CSPBlock b;
  b.load( CSPBlock::v_v_int( 2 , { 0 , 1 , 2 , 3 } ) ,
	  { CSPBlock::kAllDifferent , CSPBlock::kLinear } ,
	  { { 0 , 1 } , { 0 , 1 } } ,
	  { {} , { 1 , 1 , CSPBlock::kLE , 2 } } ,
	  { Inf< double >() , 4 } );         // the linear one is soft
  b.chg_active( false , Block::Subset{ 0 } );  // the alldifferent is inactive
  check_abstract( b , { { 3 , 3 } , { 0 , 0 } , { 2 , 3 } } );
 }

 // the linear relaxation of alldifferent: the "sum" bound, built on its own
 {
  CSPBlock b;
  b.load( CSPBlock::v_v_int( 3 , { 0 , 1 , 2 , 3 } ) ,
	  { CSPBlock::kAllDifferent } , { { 0 , 1 , 2 } } , { {} } );
  b.generate_abstract_variables();
  b.generate_abstract_constraints();
  auto & var = b.get_abstract_variables();

  AllDifferentConstraint ad( & b );
  ad.set_data( & b , 0 , { & var[ 0 ] , & var[ 1 ] , & var[ 2 ] } );
  auto rel = ad.lin_relaxation();
  assert( rel.size() == 1 );
  auto * fr = rel.front();
  // 3 distinct values out of {0,1,2,3}: sum in [0+1+2, 3+2+1] = [3, 6]
  assert( ( fr->get_lhs() == 3 ) && ( fr->get_rhs() == 6 ) );
  // the relaxation is valid: an alldifferent-feasible point lies in it, and it
  // rejects a point whose sum is out of the bound
  var[ 0 ].set_value( 0 ); var[ 1 ].set_value( 1 ); var[ 2 ].set_value( 2 );
  fr->compute();
  assert( fr->feasible() );
  var[ 0 ].set_value( 0 ); var[ 1 ].set_value( 0 ); var[ 2 ].set_value( 1 );
  fr->compute();
  assert( ! fr->feasible() );  // sum 1 < 3
  delete fr;
 }

 // the linear relaxation of a positive table: one per-variable box bounding
 // each variable to the min..max of the values it takes across the tuples
 {
  CSPBlock b;
  // the tuples (0,1), (2,3) and (1,3): x_0 takes {0,2,1} and x_1 takes {1,3}
  b.load( CSPBlock::v_v_int( 2 , { 0 , 1 , 2 , 3 } ) ,
	  { CSPBlock::kExtension } , { { 0 , 1 } } ,
	  { { 0 , 1 , 2 , 3 , 1 , 3 } } );
  b.generate_abstract_variables();
  b.generate_abstract_constraints();
  auto & var = b.get_abstract_variables();

  TableConstraint tb( & b );
  tb.set_data( & b , 0 , { & var[ 0 ] , & var[ 1 ] } );
  auto rel = tb.lin_relaxation();
  assert( rel.size() == 2 );       // one box per distinct variable
  // valid: a tuple of the table, (2,3), lies in every returned box
  var[ 0 ].set_value( 2 ); var[ 1 ].set_value( 3 );
  for( auto * fr : rel ) {
   fr->compute();
   assert( fr->feasible() );
   }
  // and a point out of a bound is rejected: x_0 = 3 exceeds its max of 2
  var[ 0 ].set_value( 3 ); var[ 1 ].set_value( 3 );
  bool rejected = false;
  for( auto * fr : rel ) {
   fr->compute();
   rejected = rejected || ( ! fr->feasible() );
   }
  assert( rejected );
  for( auto * fr : rel )
   delete fr;
 }

 // the fixed relaxation of alldifferent: infeasible when the distinct values
 // are fewer than the variables (3 variables over the 2 values {0,1})
 {
  CSPBlock b;
  b.load( CSPBlock::v_v_int( 3 , { 0 , 1 } ) , { CSPBlock::kAllDifferent } ,
	  { { 0 , 1 , 2 } } , { {} } );
  b.generate_abstract_variables();
  b.generate_abstract_constraints();
  auto & var = b.get_abstract_variables();

  AllDifferentConstraint ad( & b );
  ad.set_data( & b , 0 , { & var[ 0 ] , & var[ 1 ] , & var[ 2 ] } );
  auto rel = ad.lin_relaxation();
  assert( rel.size() == 1 );
  auto * fr = rel.front();
  // 1 <= sum x_i <= 0: no assignment of the variables satisfies it
  var[ 0 ].set_value( 0 ); var[ 1 ].set_value( 1 ); var[ 2 ].set_value( 0 );
  fr->compute();
  assert( ! fr->feasible() );
  var[ 0 ].set_value( 1 ); var[ 1 ].set_value( 1 ); var[ 2 ].set_value( 1 );
  fr->compute();
  assert( ! fr->feasible() );
  delete fr;
 }

 // a negative table, an element and a cumulative give no linear view:
 // kConflicts is non-convex, the other two need auxiliary variables
 {
  CSPBlock b;
  b.load( CSPBlock::v_v_int( 3 , { 0 , 1 , 2 , 3 } ) ,
	  { CSPBlock::kConflicts } , { { 0 , 1 } } , { { 0 , 0 } } );
  b.generate_abstract_variables();
  b.generate_abstract_constraints();
  auto & var = b.get_abstract_variables();
  TableConstraint tb( & b );
  tb.set_data( & b , 0 , { & var[ 0 ] , & var[ 1 ] } );
  ElementConstraint el( & b );
  el.set_data( & b , 0 , { & var[ 0 ] , & var[ 1 ] , & var[ 2 ] } );
  CumulativeConstraint cu( & b );
  cu.set_data( & b , 0 , { & var[ 0 ] , & var[ 1 ] } );
  assert( tb.lin_relaxation().empty() && el.lin_relaxation().empty() &&
	  cu.lin_relaxation().empty() );
 }

 // a load() drops the abstract representation, which is then generated
 // anew for the new CSPBlock
 {
  CSPBlock b;
  b.load( CSPBlock::v_v_int( 3 , { 0 , 1 , 2 , 3 } ) ,
	  { CSPBlock::kAllDifferent } , { { 0 , 1 , 2 } } , { {} } );
  b.generate_abstract_variables();
  b.generate_abstract_constraints();
  b.load( CSPBlock::v_v_int( 5 , { 0 , 1 } ) , { CSPBlock::kAllDifferent } ,
	  { { 3 , 4 } } , { {} } );
  assert( b.get_abstract_variables().empty() );
  bool thrown = false;
  try { b.is_feasible( true ); }
  catch( std::logic_error & ) { thrown = true; }
  assert( thrown );
  check_abstract( b , { { 0 , 0 , 0 , 0 , 1 } , { 0 , 0 , 0 , 1 , 1 } } );
 }
 }

/*--------------------------------------------------------------------------*/
/// the Change \p ch applied to \p b, then its undo: the domains of the
/// first two variables are \p d0 and \p d1 after it, and those of before
/// after the undo, the view being checked each time

static void undone( CSPBlock & b , Change && ch , const v_int & d0 ,
		    const v_int & d1 )
{
 const auto o0 = b.get_domain( 0 ) , o1 = b.get_domain( 1 );
 // the abstract side is changed by someone else than the CSPBlock
 std::unique_ptr< Change > undo( ch.apply( & b , true , eNoBlck ,
					   eModBlck ) );
 assert( ( b.get_domain( 0 ) == d0 ) && ( b.get_domain( 1 ) == d1 ) );
 check_view( b );
 assert( undo );
 delete undo->apply( & b , false , eNoBlck , eModBlck );
 assert( ( b.get_domain( 0 ) == o0 ) && ( b.get_domain( 1 ) == o1 ) );
 check_view( b );
 }

/*--------------------------------------------------------------------------*/
/// the CSPBlockMod of the last change seen by \p fs, of type eChgDomain,
/// says \p c

static void last_domain_mod( FakeSolver & fs , Modification::ModConcern c )
{
 std::shared_ptr< CSPBlockMod > last;
 auto lck = fs.scoped_lock_Modification_list();
 for( auto & mod : fs.get_Modification_list() )
  if( auto cm = std::dynamic_pointer_cast< CSPBlockMod >( mod ) )
   last = cm;
 fs.get_Modification_list().clear();
 lck.unlock();
 assert( last && ( last->type() == CSPBlockMod::eChgDomain ) &&
	 ( last->changes() == c ) );
 }

/*--------------------------------------------------------------------------*/
/// the current domains and their abstract view, one source of truth in
/// both directions: the abstract changes of a branching reach the domains,
/// with their undo, and the changes of the domains reach the box and the
/// fixings; without and with the indicators, a hole in the first domain

static void test_domain_views( void )
{
 using M = Modification;
 const v_int u = { 1 , 2 , 3 , 4 };
 for( const bool ind : { false , true } ) {
  ViewCSPBlock b;
  b.load( { u , u } , { CSPBlock::kLinear } , { { 0 , 1 } } ,
	  { { 1 , 1 , CSPBlock::kLE , 6 } } );
  b.chg_domains( Block::Subset{ 0 } , { { 1 , 3 , 4 } } );
  FakeSolver fs;
  b.register_Solver( & fs );
  if( ind )
   apply_config( b , "BPar-I.txt" );
  b.generate_abstract_variables();
  b.generate_abstract_constraints();
  check_view( b );
  auto & x = b.get_abstract_variables();
  const AbstractPath px( & x[ 0 ] , & b );

  // a bound of the box, and the hole stays
  undone( b , AbstractChange( AbstractChange::eChgUB , { 3 } , { px } ) ,
	  { 1 , 3 } , u );
  // a fixing, its undo giving the holes back, and a fixing to a hole
  undone( b , AbstractChange( AbstractChange::eFixX , { 3 } , { px } ) ,
	  { 3 } , u );
  undone( b , AbstractChange( AbstractChange::eFixX , { 2 } , { px } ) ,
	  {} , u );
  // a branching on the domains: the box and the fixings follow
  undone( b , CSPBlockChange( CSPBlockChange::eRemove , { 1 } , { 1 } ) ,
	  { 1 , 3 , 4 } , { 2 , 3 , 4 } );
  undone( b , CSPBlockChange( CSPBlockChange::eAssign , { 1 } , { 3 } ) ,
	  { 1 , 3 , 4 } , { 3 } );

  if( ind ) {
   // the indicators: to 0 removes the value, to 1 assigns it, and the
   // change of the domain says exactly what it does
   auto & y = b.get_indicators();
   const AbstractPath p1( & y[ b.value_index( 0 , 1 ) ] , & b );
   const AbstractPath p4( & y[ b.value_index( 0 , 4 ) ] , & b );
   {
    auto lck = fs.scoped_lock_Modification_list();
    fs.get_Modification_list().clear();
    }
   std::unique_ptr< Change > undo(
    AbstractChange( AbstractChange::eFixX , { 0 } , { p1 } ).apply( & b ,
			      true , eNoBlck , eModBlck ) );
   assert( b.get_domain( 0 ) == v_int( { 3 , 4 } ) );
   last_domain_mod( fs , M::eModPhys | M::eRegnShrink );
   check_view( b );
   delete undo->apply( & b , false , eNoBlck , eModBlck );
   last_domain_mod( fs , M::eModPhys | M::eRegnGrow );
   undone( b , AbstractChange( AbstractChange::eFixX , { 1 } , { p4 } ) ,
	   { 4 } , u );
   // the hole is fixed to 0 from the generation on
   assert( y[ b.value_index( 0 , 2 ) ].is_fixed() );
   assert( refuses( [ & ]() { b.add_values( { 1 } , { { 5 } } ); } ) );
   }
  else {
   // new values join the domain and the box
   b.add_values( { 1 , 0 } , { { 5 } , { 0 } } );
   assert( ( b.get_domain( 0 ) == v_int( { 0 , 1 , 3 , 4 } ) ) &&
	   ( b.get_domain( 1 ) == v_int( { 1 , 2 , 3 , 4 , 5 } ) ) );
   check_view( b );
   assert( ( box_of( x[ 0 ] )->get_lhs() == 0 ) &&
	   ( box_of( x[ 1 ] )->get_rhs() == 5 ) );
   }

  // a domain written by the physical side moves the box, and unfixes
  b.chg_domains( Block::Subset{ 0 } , { { 3 , 4 } } );
  check_view( b );
  assert( ( box_of( x[ 0 ] )->get_lhs() == 3 ) &&
	  ( box_of( x[ 0 ] )->get_rhs() == 4 ) );

  // what the physical representation cannot follow throws, and so does a
  // variable that would have no ColVariable
  assert( refuses( [ & ]() { b.v_lin[ 0 ].set_rhs( 5 ); } ) );
  assert( refuses( [ & ]() { b.add_variables( { u } ); } ) );
  b.unregister_Solver( & fs );
  }
 }

/*--------------------------------------------------------------------------*/
/// the state of the two representations of \p b: the domains, the bounds of
/// the boxes, and the fixings and the values of the fixed ColVariable

static std::vector< double > state( CSPBlock & b )
{
 std::vector< double > st;
 for( Block::Index i = 0 ; i < b.get_number_variables() ; ++i ) {
  const auto d = b.get_domain( i );
  st.push_back( double( d.size() ) );
  st.insert( st.end() , d.begin() , d.end() );
  const auto bx = box_of( b.get_abstract_variables()[ i ] );
  st.push_back( bx->get_lhs() );
  st.push_back( bx->get_rhs() );
  }
 const auto fx = [ & ]( const ColVariable & v ) {
  st.push_back( v.is_fixed() ? 1 : 0 );
  st.push_back( v.is_fixed() ? v.get_value() : 0 );
  };
 for( const auto & x : b.get_abstract_variables() )
  fx( x );
 for( const auto & y : b.get_indicators() )
  fx( y );
 return( st );
 }

/*--------------------------------------------------------------------------*/
/// state(), and the domain beneath the view

static std::vector< double > state_view( CSPBlock & b )
{
 // the domain beneath the view of any CSPBlock, a sub-Block included,
 // through the member that ViewCSPBlock makes public
 const auto & base = b.*( & ViewCSPBlock::v_base );
 auto st = state( b );
 st.insert( st.end() , base.begin() , base.end() );
 return( st );
 }

/*--------------------------------------------------------------------------*/
/// the Change \p ch written into netCDF and read back

static std::unique_ptr< Change > round_trip( const Change & ch )
{
 const char * file = "CSPBlock_unit_test_state.nc4";
 {
  netCDF::NcFile f( file , netCDF::NcFile::replace );
  auto g = f.addGroup( "Change" );
  ch.serialize( g );
  }
 std::unique_ptr< Change > r;
 {
  netCDF::NcFile f( file , netCDF::NcFile::read );
  r.reset( Change::new_Change( f.getGroup( "Change" ) ) );
  }
 std::remove( file );
 assert( r );
 return( r );
 }

/*--------------------------------------------------------------------------*/
/// two Changes, abstract or physical, applied to \p b one after the other
/// and undone in the reverse order: each undo gives back the state of
/// before the Change it undoes, the view being checked each time

static void nested( CSPBlock & b , Change && c1 , Change && c2 )
{
 const auto s0 = state( b );
 std::unique_ptr< Change > u1( c1.apply( & b , true , eNoBlck , eModBlck ) );
 check_view( b );
 const auto s1 = state( b );
 std::unique_ptr< Change > u2( c2.apply( & b , true , eNoBlck , eModBlck ) );
 check_view( b );
 delete u2->apply( & b , false , eNoBlck , eModBlck );
 check_view( b );
 assert( state( b ) == s1 );
 delete u1->apply( & b , false , eNoBlck , eModBlck );
 check_view( b );
 assert( state( b ) == s0 );
 }

/*--------------------------------------------------------------------------*/
/// nested Changes of both kinds undone in the reverse order, without and
/// with the indicators: a bound and a removal, a fixing and an emptying of
/// its domain, an indicator fixed to 1 and the removal of its value; and
/// the values that add_values() brings within a bound set before it

static void test_nested_undo( void )
{
 const v_int u = { 1 , 2 , 3 , 4 };
 for( const bool ind : { false , true } ) {
  CSPBlock b;
  b.load( { u , u } , {} , {} , {} );
  if( ind )
   apply_config( b , "BPar-I.txt" );
  b.generate_abstract_variables();
  b.generate_abstract_constraints();
  auto & x = b.get_abstract_variables();
  const AbstractPath px( & x[ 0 ] , & b );
  using AC = AbstractChange;
  using CC = CSPBlockChange;

  nested( b , AC( AC::eChgUB , { 3 } , { px } ) ,
	  CC( CC::eRemove , { 0 } , { 1 } ) );
  nested( b , CC( CC::eRemove , { 0 } , { 1 } ) ,
	  AC( AC::eChgUB , { 3 } , { px } ) );
  nested( b , AC( AC::eFixX , { 2 } , { px } ) ,
	  CC( CC::eSplitLE , { 0 } , { 1 } ) );
  nested( b , AC( AC::eFixX , { 2 } , { px } ) ,
	  CC( CC::eRemove , { 0 } , { 3 } ) );
  nested( b , CC( CC::eSplitGT , { 0 } , { 2 } ) ,
	  AC( AC::eFixX , { 4 } , { px } ) );
  // a value added while the ColVariable is fixed releases the fixing,
  // which the undo gives back
  nested( b , AC( AC::eFixX , { 2 } , { px } ) ,
	  CC( CC::eSetDomain , { 0 } , { 2 , 3 } , { 2 } ) );
  if( ind ) {
   const AbstractPath p2( & b.get_indicators()[ b.value_index( 0 , 2 ) ] ,
			  & b );
   nested( b , AC( AC::eFixX , { 1 } , { p2 } ) ,
	   CC( CC::eRemove , { 0 } , { 2 } ) );
   nested( b , AC( AC::eFixX , { 0 } , { p2 } ) ,
	   CC( CC::eRemove , { 0 } , { 1 } ) );
   // values that an indicator fixed to 1 hid, brought in by a domain that
   // has not its value: the view is the new domain, and the undos, in the
   // reverse order, give back the fixing and then the whole domain
   nested( b , AC( AC::eFixX , { 1 } , { p2 } ) ,
	   CC( CC::eSetDomain , { 0 } , { 1 , 3 } , { 2 } ) );
   // the same for an indicator fixed to 1 whose value stays
   nested( b , AC( AC::eFixX , { 1 } , { p2 } ) ,
	   CC( CC::eSetDomain , { 0 } , { 2 , 3 } , { 2 } ) );
   {
    std::unique_ptr< Change > u1( AC( AC::eFixX , { 1 } , { p2 } ).apply(
				    & b , true , eNoBlck , eModBlck ) );
    std::unique_ptr< Change > u2( CC( CC::eSetDomain , { 0 } , { 1 , 3 } ,
				      { 2 } ).apply( & b , true ) );
    assert( b.get_domain( 0 ) == v_int( { 1 , 3 } ) );
    check_view( b );
    delete u2->apply( & b );
    assert( b.get_domain( 0 ) == v_int( { 2 } ) );
    check_view( b );
    delete u1->apply( & b , false , eNoBlck , eModBlck );
    assert( b.get_domain( 0 ) == u );
    check_view( b );
    }
   }
  else {
   // a value added by add_values() under a bound set before it is in the
   // domain and the box, the values that the bound hid being no longer
   // beneath the view; the undo of the bound, which writes back the bound
   // that was there before, applies it to the new value too
   std::unique_ptr< Change > ub( AC( AC::eChgUB , { 3 } , { px } ).apply(
				   & b , true , eNoBlck , eModBlck ) );
   b.add_values( { 0 } , { { 5 } } );
   assert( ( b.get_domain( 0 ) == v_int( { 1 , 2 , 3 , 5 } ) ) &&
	   ( box_of( x[ 0 ] )->get_rhs() == 5 ) );
   check_view( b );
   delete ub->apply( & b , false , eNoBlck , eModBlck );
   assert( b.get_domain( 0 ) == v_int( { 1 , 2 , 3 } ) );
   check_view( b );
   }
  }
 }

/*--------------------------------------------------------------------------*/
/// the invariant of the class: each current domain of \p b is what its view
/// leaves of the domain beneath it, and, with \p view, what the view alone
/// leaves [see check_view()], which an unfixing from outside of a fixing
/// that the CSPBlock made does not keep

static void invariant( CSPBlock & b , bool view = true )
{
 const auto & st = b.get_universes().starts();
 const auto adom = & ViewCSPBlock::abstract_domain;
 for( Block::Index i = 0 ; i < b.get_number_variables() ; ++i ) {
  const auto f = ( b.*adom )( i );
  assert( std::equal( f.begin() , f.end() ,
		      b.get_domain_mask().begin() + st[ i ] ) );
  }
 if( view )
  check_view( b );
 }

/*--------------------------------------------------------------------------*/
/// the Changes \p chs applied to \p b one after the other, the domain of the
/// first variable being \p d0[ k ] after the k-th one, and undone in the
/// reverse order, each undo giving back the whole state of before the
/// Change it undoes; the invariant is checked after each step

static void sequence( ViewCSPBlock & b ,
		      std::vector< std::unique_ptr< Change > > && chs ,
		      const std::vector< v_int > & d0 )
{
 std::vector< std::vector< double > > st = { state_view( b ) };
 std::vector< std::unique_ptr< Change > > und;
 for( std::size_t k = 0 ; k < chs.size() ; ++k ) {
  und.emplace_back( chs[ k ]->apply( & b , true , eNoBlck , eModBlck ) );
  invariant( b );
  assert( b.get_domain( 0 ) == d0[ k ] );
  st.push_back( state_view( b ) );
  }
 for( std::size_t k = und.size() ; k-- > 0 ; ) {
  delete und[ k ]->apply( & b , false , eNoBlck , eModBlck );
  invariant( b );
  assert( state_view( b ) == st[ k ] );
  }
 }

/*--------------------------------------------------------------------------*/
/// a CSPBlock of one variable over \p u whose domain is \p d, with the
/// indicators if \p ind, its abstract representation generated

static void one_variable( ViewCSPBlock & b , const v_int & u ,
			  const v_int & d , bool ind )
{
 b.load( { u } , {} , {} , {} );
 b.chg_domains( Block::Subset{ 0 } , { d } );
 if( ind )
  apply_config( b , "BPar-I.txt" );
 b.generate_abstract_variables();
 b.generate_abstract_constraints();
 }

/*--------------------------------------------------------------------------*/
/// sequences of Changes of both kinds that once lost a value, a bound or a
/// fixing, without and with the indicators, and a fixing made before the
/// box is generated

static void test_sequences( void )
{
 using AC = AbstractChange;
 using CC = CSPBlockChange;
 using v_ch = std::vector< std::unique_ptr< Change > >;
 const auto ac = []( int t , double d , const AbstractPath & p ) {
  return( std::unique_ptr< Change >( new AC( t , { d } , { p } ) ) );
  };
 const auto cc = []( int t , std::vector< int > v ,
		     std::vector< unsigned int > sz = {} ) {
  return( std::unique_ptr< Change >( new CC( t , { 0 } , std::move( v ) ,
					     std::move( sz ) ) ) );
  };
 const v_int u4 = { 1 , 2 , 3 , 4 } , u5 = { 1 , 2 , 3 , 4 , 5 };
 for( const bool ind : { false , true } ) {
  {  // a bound, a domain with a value it hid, another bound
   ViewCSPBlock b;
   one_variable( b , u4 , u4 , ind );
   const AbstractPath px( & b.var( 0 ) , & b );
   v_ch chs;
   chs.push_back( ac( AC::eChgUB , 2 , px ) );
   chs.push_back( cc( CC::eSetDomain , { 1 , 2 , 4 } , { 3 } ) );
   chs.push_back( ac( AC::eChgLB , 2 , px ) );
   sequence( b , std::move( chs ) ,
	     { { 1 , 2 } , { 1 , 2 , 4 } , { 2 , 4 } } );
   }
  {  // a fixing, a domain with more values, a bound
   ViewCSPBlock b;
   one_variable( b , u5 , u5 , ind );
   const AbstractPath px( & b.var( 0 ) , & b );
   v_ch chs;
   chs.push_back( ac( AC::eFixX , 2 , px ) );
   chs.push_back( cc( CC::eSetDomain , { 2 , 4 } , { 2 } ) );
   chs.push_back( ac( AC::eChgUB , 4 , px ) );
   sequence( b , std::move( chs ) , { { 2 } , { 2 , 4 } , { 2 , 4 } } );
   }
  {  // a fixing, a domain with more values, another fixing
   ViewCSPBlock b;
   one_variable( b , u4 , u4 , ind );
   const AbstractPath px( & b.var( 0 ) , & b );
   v_ch chs;
   chs.push_back( ac( AC::eFixX , 1 , px ) );
   chs.push_back( cc( CC::eSetDomain , { 1 , 3 } , { 2 } ) );
   chs.push_back( ac( AC::eFixX , 3 , px ) );
   sequence( b , std::move( chs ) , { { 1 } , { 1 , 3 } , { 3 } } );
   }
  {  // bounds and domains in turn, on a domain within its universe
   ViewCSPBlock b;
   one_variable( b , { 0 , 1 , 2 , 3 , 4 , 5 , 6 } , u5 , ind );
   const AbstractPath px( & b.var( 0 ) , & b );
   v_ch chs;
   chs.push_back( ac( AC::eChgLB , 0 , px ) );
   chs.push_back( cc( CC::eSetDomain , { 1 , 2 , 3 , 4 , 5 , 6 } , { 6 } ) );
   chs.push_back( ac( AC::eChgLB , 3 , px ) );
   chs.push_back( cc( CC::eSetDomain , { 3 , 4 } , { 2 } ) );
   sequence( b , std::move( chs ) , { u5 , { 1 , 2 , 3 , 4 , 5 , 6 } ,
				      { 3 , 4 , 5 , 6 } , { 3 , 4 } } );
   }
  {  // a fixing and a domain with more values, then a removal
   ViewCSPBlock b;
   one_variable( b , u4 , u4 , ind );
   const AbstractPath px( & b.var( 0 ) , & b );
   v_ch chs;
   chs.push_back( ac( AC::eFixX , 2 , px ) );
   chs.push_back( cc( CC::eSetDomain , { 2 , 3 } , { 2 } ) );
   chs.push_back( cc( CC::eRemove , { 2 } ) );
   sequence( b , std::move( chs ) , { { 2 } , { 2 , 3 } , { 3 } } );
   }
  {  // a bound, a removal, a split
   ViewCSPBlock b;
   one_variable( b , u4 , u4 , ind );
   const AbstractPath px( & b.var( 0 ) , & b );
   v_ch chs;
   chs.push_back( ac( AC::eChgUB , 3 , px ) );
   chs.push_back( cc( CC::eRemove , { 1 } ) );
   chs.push_back( cc( CC::eSplitGT , { 2 } ) );
   sequence( b , std::move( chs ) , { { 1 , 2 , 3 } , { 2 , 3 } , { 3 } } );
   }
  if( ind ) {  // an indicator to 1, a domain without its value, an unfixing
   ViewCSPBlock b;
   one_variable( b , u4 , u4 , ind );
   const AbstractPath p2( & b.get_indicators()[ 1 ] , & b );
   v_ch chs;
   chs.push_back( ac( AC::eFixX , 1 , p2 ) );
   chs.push_back( cc( CC::eSetDomain , { 1 , 3 } , { 2 } ) );
   chs.push_back( cc( CC::eAssign , { 3 } ) );
   sequence( b , std::move( chs ) , { { 2 } , { 1 , 3 } , { 3 } } );
   }
  }

 // a fixing made before the box: the box is that of the domain beneath it,
 // and the unfixing gives the whole domain back
 ViewCSPBlock b;
 b.load( { u4 } , {} , {} , {} );
 b.generate_abstract_variables();
 const AbstractPath px( & b.var( 0 ) , & b );
 std::unique_ptr< Change > undo( AbstractChange( AbstractChange::eFixX ,
  { 2 } , { px } ).apply( & b , true , eNoBlck , eModBlck ) );
 assert( b.get_domain( 0 ) == v_int( { 2 } ) );
 b.generate_abstract_constraints();
 assert( ( box_of( b.var( 0 ) )->get_lhs() == 1 ) &&
	 ( box_of( b.var( 0 ) )->get_rhs() == 4 ) );
 invariant( b );
 delete undo->apply( & b , false , eNoBlck , eModBlck );
 assert( b.get_domain( 0 ) == u4 );
 invariant( b );

 // a Change, the generation, its undo: the view that the state has not is
 // written from the domain, with the Variable only and with the box too
 for( const bool ind : { false , true } )
  for( const bool cns : { false , true } ) {
   ViewCSPBlock c;
   c.load( { u4 } , {} , {} , {} );
   std::unique_ptr< Change > un( CC( CC::eRemove , { 0 } , { 4 } ).apply(
				   & c , true ) );
   if( ind )
    apply_config( c , "BPar-I.txt" );
   c.generate_abstract_variables();
   if( cns )
    c.generate_abstract_constraints();
   round_trip( *un )->apply( & c );
   assert( c.get_domain( 0 ) == u4 );
   if( cns )
    invariant( c );
   else {
    const auto f = c.abstract_domain( 0 );
    assert( std::all_of( f.begin() , f.end() , []( auto x ) {
     return( x != 0 ); } ) );
    }
   }

 // two indicators of a variable fixed to 1 leave nothing, and a state with
 // fixings and a box goes through netCDF
 {
  ViewCSPBlock c;
  one_variable( c , u4 , u4 , true );
  auto & y = c.get_indicators();
  const auto s0 = state_view( c );
  std::unique_ptr< Change > f1( AC( AC::eFixX , { 1 } ,
   { AbstractPath( & y[ 0 ] , & c ) } ).apply( & c , true , eNoBlck ,
					      eModBlck ) );
  std::unique_ptr< Change > f2( AC( AC::eFixX , { 1 } ,
   { AbstractPath( & y[ 1 ] , & c ) } ).apply( & c , true , eNoBlck ,
					      eModBlck ) );
  assert( c.get_domain( 0 ).empty() );
  invariant( c , false );
  delete f2->apply( & c , false , eNoBlck , eModBlck );
  const auto s1 = state_view( c );
  std::unique_ptr< Change > un( CC( CC::eSetDomain , { 0 } , { 1 , 3 } ,
				    { 2 } ).apply( & c , true , eNoBlck ,
						   eModBlck ) );
  invariant( c );
  round_trip( *un )->apply( & c , false , eNoBlck , eModBlck );
  assert( state_view( c ) == s1 );
  delete f1->apply( & c , false , eNoBlck , eModBlck );
  assert( state_view( c ) == s0 );
  invariant( c );
  }

 // a branching that leaves the domain as it is still makes it the domain
 // beneath the view, so that an unfixing from outside keeps it
 {
  ViewCSPBlock c;
  one_variable( c , u4 , u4 , false );
  const AbstractPath px( & c.var( 0 ) , & c );
  v_ch chs;
  chs.push_back( ac( AC::eFixX , 2 , px ) );
  chs.push_back( cc( CC::eAssign , { 2 } ) );
  chs.push_back( std::unique_ptr< Change >( new AC( AC::eUnfixX , {} ,
						    { px } ) ) );
  sequence( c , std::move( chs ) , { { 2 } , { 2 } , { 2 } } );
  }

 // a state saved with the Variable and without the box: the box generated
 // since is that of the domain beneath the view of the state
 {
  ViewCSPBlock c;
  c.load( { u4 } , {} , {} , {} );
  c.generate_abstract_variables();
  const AbstractPath px( & c.var( 0 ) , & c );
  std::unique_ptr< Change > f( AC( AC::eFixX , { 2 } , { px } ).apply(
				 & c , true , eNoBlck , eModBlck ) );
  std::unique_ptr< Change > un( CC( CC::eRemove , { 0 } , { 3 } ).apply(
				  & c , true , eNoBlck , eModBlck ) );
  c.generate_abstract_constraints();
  delete un->apply( & c , false , eNoBlck , eModBlck );
  assert( ( c.get_domain( 0 ) == v_int( { 2 } ) ) &&
	  ( box_of( c.var( 0 ) )->get_lhs() == 1 ) &&
	  ( box_of( c.var( 0 ) )->get_rhs() == 4 ) );
  invariant( c );
  delete f->apply( & c , false , eNoBlck , eModBlck );
  assert( c.get_domain( 0 ) == u4 );
  invariant( c );
  }

 // a state that does not match the CSPBlock it is applied to throws, and
 // changes nothing
 {
  ViewCSPBlock c , d;
  one_variable( c , u4 , u4 , true );
  one_variable( d , { 1 , 2 , 3 } , { 1 , 2 , 3 } , true );
  std::unique_ptr< Change > un( CC( CC::eRemove , { 0 } , { 1 } ).apply(
				  & c , true ) );
  const auto sd = state_view( d );
  assert( throws( [ & ]() { un->apply( & d ); } ) );
  assert( state_view( d ) == sd );
  }
 }

/*--------------------------------------------------------------------------*/
/// a random Change of the i-th variable of \p b, whose ColVariable is \p x
/// and whose indicators, if \p y, are those of \p b: a bound, a fixing or an
/// unfixing of \p x or of an indicator, or a CSPBlockChange of \p c, i.e.,
/// \p b or its father, on its variable \p ci; \p loose tells if it unfixes,
/// or fixes to 1, an indicator fixed to 0, which may leave the view looser
/// than the domain [see the class CSPBlock]

static std::unique_ptr< Change > random_change(
 std::mt19937 & gen , CSPBlock & b , Block::Index i , bool y ,
 Block::Index ci , Block::Index ci2 , bool & loose )
{
 using AC = AbstractChange;
 using CC = CSPBlockChange;
 const auto pick = [ & ]( int lo , int hi ) {
  return( std::uniform_int_distribution< int >( lo , hi )( gen ) );
  };
 auto & x = b.get_abstract_variables()[ i ];
 const auto u = b.get_universe( i );
 loose = false;
 // a CSPBlockChange on ci, or on ci and ci2 too, the k-th value for the
 // k-th of them
 const bool two = pick( 0 , 2 ) == 0;
 const auto on = [ & ]( void ) {
  return( two ? Block::Subset{ ci , ci2 } : Block::Subset{ ci } );
  };
 const auto vals = [ & ]( int lo , int hi ) {
  std::vector< int > v = { pick( lo , hi ) };
  if( two )
   v.push_back( pick( lo , hi ) );
  return( v );
  };
 switch( pick( 0 , y ? 9 : 7 ) ) {
  case( 0 ):
   return( std::make_unique< AC >( AC::eChgLB ,
	    std::vector< double >{ double( pick( 0 , 5 ) ) } ,
	    std::vector< AbstractPath >{ AbstractPath( & x , & b ) } ) );
  case( 1 ):
   return( std::make_unique< AC >( AC::eChgUB ,
	    std::vector< double >{ double( pick( 0 , 5 ) ) } ,
	    std::vector< AbstractPath >{ AbstractPath( & x , & b ) } ) );
  case( 2 ):
   if( x.is_fixed() )
    return( std::make_unique< AC >( AC::eUnfixX , std::vector< double >{} ,
	     std::vector< AbstractPath >{ AbstractPath( & x , & b ) } ) );
   return( std::make_unique< AC >( AC::eFixX ,
	    std::vector< double >{ double( pick( 1 , 4 ) ) } ,
	    std::vector< AbstractPath >{ AbstractPath( & x , & b ) } ) );
  case( 3 ):
   return( std::make_unique< CC >( CC::eRemove , on() , vals( 1 , 4 ) ) );
  case( 4 ):
   return( std::make_unique< CC >( CC::eAssign , on() , vals( 1 , 4 ) ) );
  case( 5 ):
   return( std::make_unique< CC >( pick( 0 , 1 ) ? CC::eSplitLE
					         : CC::eSplitGT ,
				   on() , vals( 0 , 4 ) ) );
  case( 6 ):
  case( 7 ): {  // domains, subsets, supersets or disjoint, at random
   std::vector< int > d;
   std::vector< unsigned int > sz;
   for( int k = 0 ; k < ( two ? 2 : 1 ) ; ++k ) {
    const auto before = d.size();
    for( auto v : u )
     if( pick( 0 , 1 ) )
      d.push_back( v );
    sz.push_back( unsigned( d.size() - before ) );
    }
   return( std::make_unique< CC >( CC::eSetDomain , on() , std::move( d ) ,
				   std::move( sz ) ) );
   }
  default: {  // an indicator fixed, or unfixed if it is
   const auto s = b.get_universes().starts()[ i ] + pick( 0 , u.size() - 1 );
   auto & yv = b.get_indicators()[ s ];
   const bool zero = yv.is_fixed() && ( yv.get_value() < 0.5 );
   if( yv.is_fixed() ) {
    loose = zero;
    return( std::make_unique< AC >( AC::eUnfixX , std::vector< double >{} ,
	     std::vector< AbstractPath >{ AbstractPath( & yv , & b ) } ) );
    }
   const int v = pick( 0 , 1 );
   return( std::make_unique< AC >( AC::eFixX ,
	    std::vector< double >{ double( v ) } ,
	    std::vector< AbstractPath >{ AbstractPath( & yv , & b ) } ) );
   }
  }
 }

/*--------------------------------------------------------------------------*/
/// random sequences of up to 5 Changes of both kinds on two variables, with
/// a fixed seed, without and with the indicators, and on a father with a
/// structure: the invariant holds after each step (the view alone too,
/// unless an indicator fixed to 0 has been unfixed from outside), and the
/// undos in the reverse order give back each state

static void test_random_sequences( void )
{
 std::mt19937 gen( 20261223 );
 const auto pick = [ & ]( int lo , int hi ) {
  return( std::uniform_int_distribution< int >( lo , hi )( gen ) );
  };
 const v_int u = { 1 , 2 , 3 , 4 };
 for( int trial = 0 ; trial < 300 ; ++trial ) {
  const bool ind = trial % 2;
  ViewCSPBlock b;
  b.load( { u , u } , {} , {} , {} );
  if( ind )
   apply_config( b , "BPar-I.txt" );
  b.generate_abstract_variables();
  b.generate_abstract_constraints();
  std::vector< std::vector< double > > st = { state_view( b ) };
  std::vector< std::unique_ptr< Change > > und;
  std::vector< bool > loose = { false };  // looser before the k-th undo
  const int len = pick( 1 , 5 );
  for( int k = 0 ; k < len ; ++k ) {
   const Block::Index i = pick( 0 , 1 );
   bool l = false;
   auto ch = random_change( gen , b , i , ind , i , 1 - i , l );
   und.emplace_back( ch->apply( & b , true , eNoBlck , eModBlck ) );
   loose.push_back( loose.back() || l );
   invariant( b , ! loose.back() );
   st.push_back( state_view( b ) );
   }
  for( std::size_t k = und.size() ; k-- > 0 ; ) {
   delete und[ k ]->apply( & b , false , eNoBlck , eModBlck );
   invariant( b , ! loose[ k ] );
   assert( state_view( b ) == st[ k ] );
   }
  }

 // a father whose two sub-Block share a variable: the CSPBlockChange go to
 // the father, the AbstractChange to a sub-Block
 for( int trial = 0 ; trial < 200 ; ++trial ) {
  CSPBlock b;
  b.load( { u , u , u } , { CSPBlock::kLinear , CSPBlock::kLinear } ,
	  { { 0 , 1 } , { 1 , 2 } } ,
	  { { 1 , 1 , CSPBlock::kLE , 8 } , { 1 , 1 , CSPBlock::kLE , 8 } } );
  b.set_variable_groups( { 0 , 0 , 1 } );
  apply_config( b , "BPar-D.txt" );
  b.generate_abstract_variables();
  b.generate_abstract_constraints();
  auto & s0 = *static_cast< CSPBlock * >( b.get_nested_Block( 0 ) );
  auto & s1 = *static_cast< CSPBlock * >( b.get_nested_Block( 1 ) );
  assert( ( s0.get_number_variables() == 3 ) &&
	  ( s1.get_number_variables() == 1 ) );
  const auto whole = [ & ]( void ) {
   auto st = state_view( s0 );
   const auto st1 = state_view( s1 );
   st.insert( st.end() , st1.begin() , st1.end() );
   for( auto f : b.get_domain_mask() )
    st.push_back( f );
   return( st );
   };
  std::vector< std::vector< double > > st = { whole() };
  std::vector< std::unique_ptr< Change > > und;
  std::vector< bool > loose = { false };
  std::vector< CSPBlock * > on;  // the Block of each Change
  const int len = pick( 1 , 5 );
  for( int k = 0 ; k < len ; ++k ) {
   // a variable of the father, and where it is in a sub-Block holding it:
   // the constraint on x1 and x2 goes to the group of x1, with a copy of x2
   // as the third variable of s0
   const Block::Index v = pick( 0 , 2 );
   const bool copy = ( v == 2 ) && pick( 0 , 1 );
   auto & sub = ( ( v == 2 ) && ! copy ) ? s1 : s0;
   const Block::Index l = & sub == & s1 ? 0 : v;
   bool lk = false;
   auto ch = random_change( gen , sub , l , true , v , ( v + 1 ) % 3 ,
			    lk );
   CSPBlock & target = dynamic_cast< CSPBlockChange * >( ch.get() ) ? b
	                                                            : sub;
   und.emplace_back( ch->apply( & target , true , eNoBlck , eModBlck ) );
   on.push_back( & target );
   loose.push_back( loose.back() || lk );
   invariant( s0 , ! loose.back() );
   invariant( s1 , ! loose.back() );
   st.push_back( whole() );
   }
  for( std::size_t k = und.size() ; k-- > 0 ; ) {
   delete und[ k ]->apply( on[ k ] , false , eNoBlck , eModBlck );
   invariant( s0 , ! loose[ k ] );
   invariant( s1 , ! loose[ k ] );
   assert( whole() == st[ k ] );
   }
  }
 }

/*--------------------------------------------------------------------------*/
/// is_sol_feasible() reads the Solution and sees what the physical
/// representation sees, and the abstract Constraint follow the activity and
/// the weights of their constraints, both ways

static void test_sol_feasible( void )
{
 const auto inf = Inf< double >();
 const v_int u = { 1 , 2 , 3 };
 ViewCSPBlock b;
 b.load( { u , u } , { CSPBlock::kAllDifferent , CSPBlock::kLinear } ,
	 { { 0 , 1 } , { 0 , 1 } } , { {} , { 1 , 1 , CSPBlock::kLE , 4 } } );
 b.chg_active( false , Block::Subset{ 1 } );  // relaxed at the generation
 apply_config( b , "BPar-I.txt" );
 b.generate_abstract_variables();
 b.generate_abstract_constraints();
 assert( b.is_sol_feasible_physical() );

 b.set_abstract_solution( v_int{ 1 , 2 } );
 std::unique_ptr< Solution > s12( b.get_Solution( nullptr , false ) );
 b.set_abstract_solution( v_int{ 3 , 3 } );
 std::unique_ptr< Solution > s33( b.get_Solution( nullptr , false ) );
 assert( b.is_sol_feasible( s12.get() ) && ! b.is_sol_feasible( s33.get() ) );
 // the values of the Variable are left alone
 assert( b.var( 0 ).get_value() == 3 );
 // a value away from an integer is not one
 b.var( 0 ).set_value( 1.4 );
 std::unique_ptr< Solution > s14( b.get_Solution( nullptr , false ) );
 b.var( 0 ).set_value( 3 );
 assert( ! b.is_sol_feasible( s14.get() ) );
 assert( ! b.is_feasible( true ) );

 // a fixing that removes the value of the solution, and its undo
 auto & y = b.get_indicators();
 const AbstractPath p1( & y[ b.value_index( 0 , 1 ) ] , & b );
 {
  std::unique_ptr< Change > undo( AbstractChange( AbstractChange::eFixX ,
   { 0 } , { p1 } ).apply( & b , true , eNoBlck , eModBlck ) );
  assert( ! b.is_sol_feasible( s12.get() ) );
  delete undo->apply( & b , false , eNoBlck , eModBlck );
  assert( b.is_sol_feasible( s12.get() ) );
  }

 // the activity: the inactive alldifferent is relaxed, the activated
 // linear constraint is enforced, though it was inactive at the generation
 b.chg_active( false , Block::Subset{ 0 } );
 assert( b.is_sol_feasible( s33.get() ) && b.is_feasible( true ) );
 b.chg_active( true , Block::Range( 1 , 2 ) );
 assert( ! b.is_sol_feasible( s33.get() ) && ! b.is_feasible( true ) );
 b.chg_active( false , Block::Range( 1 , 2 ) );
 b.chg_active( true , Block::Subset{ 0 } );
 assert( ! b.is_feasible( true ) );

 // the weights: a soft constraint is relaxed, its half reification holding
 // with its new b_0 at 0, a hard one enforced
 std::vector< double > w = { 2 };
 b.chg_weights( w , Block::Subset{ 0 } );
 assert( b.is_sol_feasible( s33.get() ) && b.is_feasible( true ) );
 w = { inf };
 b.chg_weights( w , Block::Range( 0 , 1 ) );
 assert( ! b.is_sol_feasible( s33.get() ) && ! b.is_feasible( true ) );

 // the relaxation of the abstract Constraint made from outside is the
 // activity of its constraint
 b.v_alldiff[ 0 ].relax( true );
 assert( ( ! b.is_active( 0 ) ) && b.is_feasible( true ) );
 b.v_alldiff[ 0 ].relax( false );
 assert( b.is_active( 0 ) && ! b.is_feasible( true ) );
 }

/*--------------------------------------------------------------------------*/
/// a coefficient of the ColVariable of a variable in the Objective, as a
/// branching on it or a dual writes it, is a cost of each of its values

static void test_objective_x( void )
{
 const v_int let = { 1 , 2 , 3 };
 CSPBlock u;
 u.load( { { 1 , 2 } , let } , { CSPBlock::kExtension } , { { 0 , 1 } } ,
	 { { 1 , 3 , 2 , 1 } } );
 std::vector< double > c = { 2 , 7 };
 u.chg_costs( c , Block::Range( 0 , 2 ) );
 apply_config( u , "BPar-I.txt" );
 u.generate_abstract_variables();
 u.generate_abstract_constraints();
 u.generate_objective();
 auto lf = static_cast< LinearFunction * >(
	    static_cast< FRealObjective * >( u.get_objective() )
	     ->get_function() );
 const auto & val = u.get_universes().values();
 auto & y = u.get_indicators();

 // the ColVariable comes in with no coefficient, as LagBFunction adds it,
 // and its coefficient kappa then gives kappa d to each value
 lf->add_variable( & u.var( 1 ) , 0 , eNoBlck );
 const auto px = lf->is_active( & u.var( 1 ) );
 lf->modify_coefficient( px , 2 );
 for( Block::Index s = 2 ; s < 5 ; ++s )
  assert( u.get_costs()[ s ] == 2 * val[ s ] );
 assert( ( u.get_costs()[ 0 ] == 2 ) && ( u.get_costs()[ 1 ] == 7 ) );

 // a change of an indicator keeps the part of the ColVariable
 lf->modify_coefficient( lf->is_active( & y[ 2 ] ) , 5 );
 assert( u.get_costs()[ 2 ] == 5 + 2 * val[ 2 ] );

 // a cost written by the physical side leaves the part of the ColVariable
 // where it is, the indicator getting the rest
 c = { 10 };
 u.chg_costs( c , Block::Subset{ 3 } );
 assert( ( u.get_costs()[ 3 ] == 10 ) &&
	 ( lf->get_coefficient( lf->is_active( & y[ 3 ] ) ) ==
	   10 - 2 * val[ 3 ] ) );

 // the ColVariable going away takes its part with it
 lf->remove_variable( lf->is_active( & u.var( 1 ) ) );
 assert( ( u.get_costs()[ 2 ] == 5 ) &&
	 ( u.get_costs()[ 3 ] == 10 - 2 * val[ 3 ] ) &&
	 ( u.get_costs()[ 4 ] == 0 ) );
 }

/*--------------------------------------------------------------------------*/
/// the 4 queens in FlatZinc, as MiniZinc would flatten it [see battery.cpp]

static std::string queens4( void )
{
 std::ostringstream o;
 for( int i = 0 ; i < 4 ; ++i )
  o << "var 1..4: q" << i << " :: output_var;\n";
 o << "array [1..4] of var int: q = [q0, q1, q2, q3];\n";
 o << "constraint fzn_all_different_int(q);\n";
 for( int i = 0 ; i < 4 ; ++i )
  for( int j = i + 1 ; j < 4 ; ++j ) {
   o << "constraint int_lin_ne([1, -1], [q" << i << ", q" << j << "], "
     << j - i << ");\n";
   o << "constraint int_lin_ne([1, -1], [q" << i << ", q" << j << "], "
     << i - j << ");\n";
   }
 o << "solve satisfy;\n";
 return( o.str() );
 }

/*--------------------------------------------------------------------------*/
/// FlatZincCSPSolver on the 4 queens: the parameters of BSPar.txt bite, and
/// a Modification makes it solve again; the parts that run the backend are
/// left out if it is not installed, and the test fails if the driver is
/// there and the solver it is asked for is not

static void test_flatzinc_solver( void )
{
 CSPBlock b;
 std::istringstream in( queens4() );
 b.load( in );

 auto cfg = Configuration::deserialize( "BSPar.txt" );
 auto bsc = dynamic_cast< BlockSolverConfig * >( cfg );
 assert( bsc );
 bsc->apply( & b );
 assert( ! b.get_registered_solvers().empty() );
 auto solver = dynamic_cast< FlatZincCSPSolver * >(
				       b.get_registered_solvers().front() );
 assert( solver );

 // a malformed ComputeConfig is discarded whole and in silence, so the
 // parameters must be those of the file and not the defaults
 assert( solver->get_str_par( FlatZincCSPSolver::strFlatZincSolver ) ==
	 "minizinc" );
 const auto & args =
  solver->get_vstr_par( FlatZincCSPSolver::vstrFlatZincArgs );
 assert( ( args.size() == 2 ) && ( args[ 0 ] == "--solver" ) &&
	 ( args[ 1 ] == "cp-sat" ) );
 assert( solver->get_dbl_par( Solver::dblMaxTime ) == 60 );

 if( ! solver->driver_found() )
  std::cout << "FlatZincCSPSolver: the backend \""
	    << solver->get_str_par( FlatZincCSPSolver::strFlatZincSolver )
	    << "\" is not installed, the solve is left out" << std::endl;
 else {
  // the driver is there: the solver it is asked for must be too
  if( ! solver->backend_found() ) {
   std::cerr << "FlatZincCSPSolver: the driver \""
	     << solver->get_str_par( FlatZincCSPSolver::strFlatZincSolver )
	     << "\" lists no solver \"" << args[ 1 ] << "\"" << std::endl;
   assert( solver->backend_found() );
   }
  assert( solver->compute() == Solver::kOK );
  assert( solver->has_var_solution() );
  assert( b.is_feasible( solver->get_solution() ) );

  // the solution goes into the abstract representation too
  b.generate_abstract_variables();
  b.generate_abstract_constraints();
  solver->get_var_solution();
  assert( b.is_feasible( true ) );

  // restricting the first variable to its value issues a CSPBlockMod, and
  // the next compute() solves the changed CSPBlock
  const CSPBlock::v_int sol( solver->get_solution().begin() ,
			     solver->get_solution().end() );
  b.chg_domains( Block::Subset{ 0 } , CSPBlock::v_v_int{ { sol[ 0 ] } } );
  assert( solver->compute() == Solver::kOK );
  assert( b.is_feasible( solver->get_solution() ) &&
	  ( solver->get_solution()[ 0 ] == sol[ 0 ] ) );

  // a search in the solve item is handed to the backend, and a
  // satisfaction problem with a search is still solved exactly
  b.set_search( "int_search([x0,x1,x2,x3],input_order,indomain_min,"
		"complete)" );
  b.chg_domains( Block::Subset{ 0 } ,
		 CSPBlock::v_v_int{ { 1 , 2 , 3 , 4 } } );
  assert( solver->compute() == Solver::kOK );
  assert( b.is_feasible( solver->get_solution() ) );
  b.set_search( {} );

  // costs of the values are minimized, fractional ones too: of the two
  // solutions, ( 2 , 4 , 1 , 3 ) and ( 3 , 1 , 4 , 2 ), the cheaper wins
  std::vector< double > c = { 1.5 , 2.25 };
  b.chg_costs( c , Block::Subset{ b.value_index( 0 , 2 ) ,
				  b.value_index( 0 , 3 ) } );
  assert( solver->compute() == Solver::kOK );
  assert( ( solver->get_solution()[ 0 ] == 2 ) &&
	  ( solver->get_ub() == 1.5 ) && ( solver->get_lb() == 1.5 ) );
  c = { 0 , 0 };
  b.chg_costs( c , Block::Subset{ b.value_index( 0 , 2 ) ,
				  b.value_index( 0 , 3 ) } );
  }

 bsc->clear();
 bsc->apply( & b );
 delete cfg;
 }

/*--------------------------------------------------------------------------*/
/// FlatZincCSPSolver on the 4 queens with the backends of BSPar-process.txt,
/// i.e., how its process is run: a backend that is not installed or is not
/// a program and one that ends with 127 give kError, the standard output is
/// read and the standard error is not, and the time limit terminates the
/// backend and the process it starts; fake_backend is found on the PATH
/// that ctest gives, and the parts that run it are left out if it is not

static void test_backend_process( void )
{
 CSPBlock b;
 std::istringstream in( queens4() );
 b.load( in );

 auto cfg = Configuration::deserialize( "BSPar-process.txt" );
 auto bsc = dynamic_cast< BlockSolverConfig * >( cfg );
 assert( bsc );
 bsc->apply( & b );
 const auto & solvers = b.get_registered_solvers();
 assert( solvers.size() == 10 );
 std::vector< FlatZincCSPSolver * > s;
 for( auto solver : solvers ) {
  s.push_back( dynamic_cast< FlatZincCSPSolver * >( solver ) );
  assert( s.back() );
  }

 assert( s[ 0 ]->get_str_par( FlatZincCSPSolver::strFlatZincSolver ) ==
	 "fzn-no-such-backend" );
 assert( ! s[ 0 ]->backend_found() );
 assert( s[ 0 ]->compute() == Solver::kError );
 assert( s[ 1 ]->compute() == Solver::kError );

 if( ! s[ 2 ]->backend_found() )
  std::cout << "FlatZincCSPSolver: \""
	    << s[ 2 ]->get_str_par( FlatZincCSPSolver::strFlatZincSolver )
	    << "\" is not on the PATH, its runs are left out" << std::endl;
 else {
  assert( s[ 2 ]->compute() == Solver::kOK );
  assert( s[ 2 ]->get_solution() ==
	  std::vector< int >( { 2 , 4 , 1 , 3 } ) );

  assert( s[ 3 ]->compute() == Solver::kError );

  const std::filesystem::path alive( "fake-backend-alive" );
  std::filesystem::remove( alive );
  assert( s[ 4 ]->get_dbl_par( Solver::dblMaxTime ) == 1 );
  const auto start = std::chrono::steady_clock::now();
  assert( s[ 4 ]->compute() == Solver::kStopTime );
  assert( std::chrono::steady_clock::now() - start <
	  std::chrono::seconds( 30 ) );
  assert( ! s[ 4 ]->has_var_solution() );
  // the process the backend started would write the file after 3 seconds
  std::this_thread::sleep_for( std::chrono::seconds( 4 ) );
  assert( ! std::filesystem::exists( alive ) );

  // unsatisfiable, with no cutoff: the bound is +INF
  assert( s[ 5 ]->compute() == Solver::kInfeasible );
  assert( s[ 5 ]->get_lb() == Inf< Solver::OFValue >() );

  // the flags of the parameters, and the cutoff in the model
  const std::filesystem::path echo( "fake-backend-echo" );
  std::filesystem::remove( echo );
  assert( s[ 6 ]->compute() == Solver::kOK );
  {
   std::ifstream f( echo );
   std::vector< std::string > lines;
   for( std::string l ; std::getline( f , l ) ; )
    lines.push_back( l );
   const auto after = [ & ]( const std::string & flag ,
			     const std::string & value ) {
    auto it = std::find( lines.begin() , lines.end() , flag );
    return( ( it != lines.end() ) && ( ++it != lines.end() ) &&
	    ( *it == value ) );
    };
   const auto has = [ & ]( const std::string & l ) {
    return( std::find( lines.begin() , lines.end() , l ) != lines.end() );
    };
   // a FlatZinc solver called directly is passed only what is asked
   assert( after( "-p" , "4" ) && after( "-n" , "3" ) &&
	   after( "-t" , "7000" ) && has( "-f" ) && ( ! has( "-i" ) ) &&
	   ( ! has( "-s" ) ) && has( "constraint csp_obj <= -1;" ) );
   }
  std::filesystem::remove( echo );

  // costs, 3 for x0 = 2 and 1 for x0 = 3; stopped by the time limit, the
  // bound of the backend is get_lb()
  std::vector< double > c = { 3 , 1 };
  b.chg_costs( c , Block::Subset{ b.value_index( 0 , 2 ) ,
				  b.value_index( 0 , 3 ) } );
  assert( s[ 7 ]->compute() == Solver::kStopTime );
  assert( s[ 7 ]->has_var_solution() && ( s[ 7 ]->get_ub() == 3 ) &&
	  ( s[ 7 ]->get_lb() == 1 ) );

  // stopped at the first solution, of value 1, well before the second
  const auto t0 = std::chrono::steady_clock::now();
  assert( s[ 8 ]->compute() == Solver::kCutOff );
  assert( std::chrono::steady_clock::now() - t0 <
	  std::chrono::seconds( 4 ) );
  assert( ( s[ 8 ]->get_solution() == std::vector< int >( { 3 , 1 , 4 , 2 } ) )
	  && ( s[ 8 ]->get_ub() == 1 ) &&
	  ( s[ 8 ]->get_first_solution_time() < 4 ) );

  // the cutoff refuted after a change of the costs alone: the solution of
  // before, at the new costs, which is the warm start of the model
  const std::filesystem::path first( "fake-backend-first" );
  std::filesystem::remove( first );
  assert( s[ 9 ]->compute() == Solver::kOK );
  assert( s[ 9 ]->get_ub() == 3 );
  c = { 4 };
  b.chg_costs( c , Block::Subset{ b.value_index( 0 , 2 ) } );
  assert( s[ 9 ]->compute() == Solver::kCutOff );
  assert( ( s[ 9 ]->get_lb() == 3 ) && s[ 9 ]->has_var_solution() &&
	  ( s[ 9 ]->get_solution() == std::vector< int >( { 2 , 4 , 1 , 3 } ) )
	  && ( s[ 9 ]->get_ub() == 4 ) );
  {
   std::ifstream f( first );
   std::ostringstream m;
   m << f.rdbuf();
   assert( ( m.str().find( "warm_start([x0,x1,x2,x3],[2,4,1,3])" ) !=
	     std::string::npos ) &&
	   ( m.str().find( "constraint csp_obj <= 2;" ) !=
	     std::string::npos ) );
   }
  std::filesystem::remove( first );
  c = { 0 , 0 };
  b.chg_costs( c , Block::Subset{ b.value_index( 0 , 2 ) ,
				  b.value_index( 0 , 3 ) } );

  // a soft constraint, x0 <= 1 of weight 2.5: unsatisfiability is that of
  // the hard ones, kInfeasible as for a hard problem
  const auto k = b.get_number_constraints();
  b.add_constraints( { CSPBlock::kLinear } , { { 0 } } ,
		     { { 1 , CSPBlock::kLE , 1 } } , { 2.5 } );
  assert( s[ 5 ]->compute() == Solver::kInfeasible );
  assert( s[ 5 ]->get_lb() == Inf< Solver::OFValue >() );
  // the model half reifies it, its weight scaled by 10^6 being paid if its
  // csp_b is false, and minimizes csp_obj; the solution, x0 = 2, violates
  // it, and is proven optimal
  std::filesystem::remove( echo );
  assert( s[ 6 ]->compute() == Solver::kOK );
  assert( s[ 6 ]->get_ub() == 2.5 );
  {
   std::ifstream f( echo );
   std::ostringstream m;
   m << f.rdbuf();
   const auto has = [ & ]( const std::string & t ) {
    return( m.str().find( t ) != std::string::npos );
    };
   const auto bk = "csp_b" + std::to_string( k );
   assert( has( "var bool: " + bk + ";" ) &&
	   has( "constraint " + bk + " -> ( 0 + 1 * x0 <= 1 );" ) &&
	   has( " + 2500000 * ( 1 - bool2int( " + bk + " ) )" ) &&
	   has( "minimize csp_obj;" ) && ( ! has( "weight(" ) ) );
   }
  std::filesystem::remove( echo );
  b.chg_active( false , Block::Subset{ k } );
  }

 bsc->clear();
 bsc->apply( & b );
 delete cfg;
 }

/*--------------------------------------------------------------------------*/

static void test_structure( void )
{
 // two words crossing on a cell: s0 picks (a, b) among (1, 2) and (2, 1),
 // s1 picks (b, c) among (1, 1) and (2, 3); s1 - a <= 5 ties a group 0 and
 // a group 1 variable, and goes to the group of s1, which comes first
 const v_int let = { 1 , 2 , 3 };
 CSPBlock b;
 b.load( { { 1 , 2 } , { 1 , 2 } , let , let , let } ,
	 { CSPBlock::kExtension , CSPBlock::kExtension , CSPBlock::kLinear } ,
	 { { 0 , 2 , 3 } , { 1 , 3 , 4 } , { 1 , 2 } } ,
	 { { 1 , 1 , 2 , 2 , 2 , 1 } , { 1 , 1 , 1 , 2 , 2 , 3 } ,
	   { 1 , -1 , CSPBlock::kLE , 5 } } );
 std::vector< double > c = { 0 , 5 , 0 , 4 };
 b.chg_costs( c , Block::Range( 0 , 4 ) );

 // the structure of BPar-D.txt needs the groups
 assert( refuses( [ & ]() { apply_config( b , "BPar-D.txt" ); } ) );
 b.set_variable_groups( { 0 , 1 , 0 , 0 , 1 } );
 assert( throws( [ & ]() { apply_config( b , "BPar-U.txt" ); } ) );
 assert( throws( [ & ]() { apply_config( b , "BPar-W.txt" ); } ) );
 b.set_BlockConfig();
 b.set_structure();  // nobody is choosing: nothing happens
 assert( b.get_structure_type() == CSPBlock::kNoStructure );

 apply_config( b , "BPar-D.txt" );
 assert( b.get_nested_Blocks().size() == 2 );
 auto & s0 = *static_cast< CSPBlock * >( b.get_nested_Block( 0 ) );
 auto & s1 = *static_cast< CSPBlock * >( b.get_nested_Block( 1 ) );
 using Copy = std::tuple< Block::Index , Block::Index , Block::Index >;
 assert( ( b.get_copies() == std::vector< Copy >{ { 1 , 3 , 2 } ,
						  { 1 , 2 , 3 } } ) );
 assert( ( s0.get_number_variables() == 3 ) &&
	 ( s0.get_number_constraints() == 1 ) &&
	 ( s1.get_number_variables() == 4 ) &&
	 ( s1.get_number_constraints() == 2 ) );
 const auto sc0 = s1.get_scopes()[ 0 ] , sc1 = s1.get_scopes()[ 1 ];
 assert( ( v_int( sc0.begin() , sc0.end() ) == v_int{ 0 , 2 , 1 } ) &&
	 ( v_int( sc1.begin() , sc1.end() ) == v_int{ 0 , 3 } ) );
 // the costs of the own variables, 0 for the copies
 assert( ( s0.get_costs()[ 1 ] == 5 ) && ( s1.get_costs()[ 1 ] == 4 ) &&
	 std::all_of( s1.get_costs().begin() + 2 , s1.get_costs().end() ,
		      []( double x ) { return( x == 0 ); } ) );
 // what would change the structure is refused
 assert( refuses( [ & ]() { b.set_variable_groups( { 0 , 0 , 0 , 0 , 0 } );
   } ) );
 assert( refuses( [ & ]() {
  b.chg_active( false , Block::Range( 0 , 1 ) ); } ) );

 // the generation with a Solver attached issues nothing that the CSPBlock
 // has to follow
 FakeSolver fb;
 b.register_Solver( & fb );
 b.generate_abstract_variables();
 b.generate_abstract_constraints();
 b.generate_objective();

 // a domain of the father goes to the sub-Block of its variable and to the
 // copy of it, and so do their views
 b.chg_domains( Block::Subset{ 2 } , { { 1 , 2 } } );
 assert( ( s0.get_domain( 1 ) == v_int( { 1 , 2 } ) ) &&
	 ( s1.get_domain( 3 ) == v_int( { 1 , 2 } ) ) );
 check_view( s0 );
 check_view( s1 );
 b.chg_domains( Block::Subset{ 2 } , { let } );
 assert( ( s0.get_domain( 1 ) == let ) && ( s1.get_domain( 3 ) == let ) );

 // a fixing of an indicator of a sub-Block, here of the copy of a
 // variable, is digested by it and stays in it: the father and the
 // sub-Block of the original keep their domains
 {
  const auto sl = s1.value_index( 3 , 3 );
  const AbstractPath py( & s1.get_indicators()[ sl ] , & s1 );
  std::unique_ptr< Change > undo( AbstractChange( AbstractChange::eFixX ,
   { 0 } , { py } ).apply( & s1 , true , eNoBlck , eModBlck ) );
  assert( ( s1.get_domain( 3 ) == v_int( { 1 , 2 } ) ) &&
	  ( b.get_domain( 2 ) == let ) && ( s0.get_domain( 1 ) == let ) );
  check_view( s1 );
  delete undo->apply( & s1 , false , eNoBlck , eModBlck );
  assert( s1.get_domain( 3 ) == let );
  check_view( s1 );
  }
 // a change of the father that reaches a sub-Block with a fixing of its
 // own: the values that join the domain release it, and the undo of the
 // change in the father gives it back
 {
  using CC = CSPBlockChange;
  std::unique_ptr< Change > u0( CC( CC::eRemove , { 2 } , { 3 } ).apply(
				  & b , true ) );
  const AbstractPath px( & s0.get_abstract_variables()[ 1 ] , & s0 );
  std::unique_ptr< Change > u1( AbstractChange( AbstractChange::eFixX ,
   { 1 } , { px } ).apply( & s0 , true , eNoBlck , eModBlck ) );
  assert( s0.get_domain( 1 ) == v_int( { 1 } ) );
  const auto st1 = state( s0 );
  std::unique_ptr< Change > u2( CC( CC::eSetDomain , { 2 } , { 1 , 2 , 3 } ,
				    { 3 } ).apply( & b , true ) );
  assert( ( s0.get_domain( 1 ) == v_int( { 1 , 3 } ) ) &&
	  ( s1.get_domain( 3 ) == let ) );
  check_view( s0 );
  round_trip( *u2 )->apply( & b );  // the state through netCDF
  assert( state( s0 ) == st1 );
  check_view( s0 );
  delete u1->apply( & s0 , false , eNoBlck , eModBlck );
  delete u0->apply( & b );
  assert( ( s0.get_domain( 1 ) == let ) && ( s1.get_domain( 3 ) == let ) );
  check_view( s0 );
  }
 b.unregister_Solver( & fb );
 assert( b.get_abstract_variables().empty() && b.get_indicators().empty() );
 assert( ( s0.get_indicators().size() == 2 + 3 + 3 ) &&
	 ( s1.get_indicators().size() == 2 + 3 + 3 + 3 ) );
 assert( b.get_linking_constraints().size() == 3 + 3 );
 assert( & b.var( 4 ) == & s1.get_abstract_variables()[ 1 ] );
 assert( & b.indicator( 3 ) == & s1.get_indicators()[ 1 ] );
 // the structure it has already, asked for again, changes nothing
 apply_config( b , "BPar-D.txt" );
 assert( ( b.get_nested_Block( 1 ) == & s1 ) &&
	 ( & b.indicator( 3 ) == & s1.get_indicators()[ 1 ] ) );

 // the two fills satisfy everything, a word not matching its cells does not
 for( const v_int & a : { v_int{ 1 , 2 , 1 , 2 , 3 } ,
			  v_int{ 2 , 1 , 2 , 1 , 1 } } ) {
  b.set_abstract_solution( a );
  assert( b.is_feasible( true ) &&
	  b.is_feasible( std::span< const int >( a ) ) );
  }
 const v_int bad = { 1 , 1 , 1 , 2 , 1 };
 b.set_abstract_solution( bad );
 assert( ! b.is_feasible( true ) );
 // a copy that differs from its original breaks the rows of the father
 // for the two values
 b.set_abstract_solution( v_int{ 1 , 2 , 1 , 2 , 3 } );
 auto & y1 = s1.get_indicators();
 const auto cb = s1.get_universes().starts()[ 2 ];  // the copy of b
 s1.get_abstract_variables()[ 2 ].set_value( 1 );
 y1[ cb + 1 ].set_value( 0 );
 y1[ cb ].set_value( 1 );
 assert( ! b.is_feasible( true ) );
 auto & link = const_cast< std::vector< FRowConstraint > & >(
					      b.get_linking_constraints() );
 assert( std::count_if( link.begin() , link.end() , []( auto & r ) {
  r.compute();
  return( ! r.feasible() ); } ) == 2 );

 // a change of the costs of the father goes to the sub-Block, its
 // Objective included
 FakeSolver fs;
 s1.register_Solver( & fs );
 const auto obj1 = static_cast< FRealObjective * >( s1.get_objective() );
 auto lf1 = static_cast< LinearFunction * >( obj1->get_function() );
 c = { 6 };
 b.chg_costs( c , Block::Subset{ 3 } );
 assert( ( b.get_costs()[ 3 ] == 6 ) && ( s1.get_costs()[ 1 ] == 6 ) &&
	 ( lf1->get_coefficient( 1 ) == 6 ) );
 // a change of the Objective of a sub-Block, as a LagBFunction does it,
 // is one of its costs only, the father keeping the original ones
 lf1->modify_coefficient( lf1->is_active( & y1[ cb + 2 ] ) , 1.5 );
 assert( ( s1.get_costs()[ cb + 2 ] == 1.5 ) &&
	 ( b.get_costs()[ b.value_index( 3 , 3 ) ] == 0 ) );
 s1.unregister_Solver( & fs );

 // the indicators of a CSPBlock without a structure, and its Objective
 CSPBlock u;
 u.load( { { 1 , 2 } , let } , { CSPBlock::kExtension } , { { 0 , 1 } } ,
	 { { 1 , 3 , 2 , 1 } } );
 c = { 2 , 7 };
 u.chg_costs( c , Block::Range( 0 , 2 ) );
 apply_config( u , "BPar-I.txt" );
 u.generate_abstract_variables();
 u.generate_abstract_constraints();
 u.generate_objective();
 assert( u.get_indicators().size() == 2 + 3 );
 u.set_abstract_solution( v_int{ 2 , 1 } );
 assert( u.is_feasible( true ) && ( u.get_indicators()[ 1 ].get_value() == 1 )
	 && ( u.get_indicators()[ 2 ].get_value() == 1 ) );
 u.get_abstract_variables()[ 1 ].set_value( 3 );  // x and y disagree
 assert( ! u.is_feasible( true ) );
 const auto obju = static_cast< FRealObjective * >( u.get_objective() );
 auto lfu = static_cast< LinearFunction * >( obju->get_function() );
 c = { 3 };
 u.chg_costs( c , Block::Range( 1 , 2 ) );
 assert( lfu->get_coefficient( 1 ) == 3 );
 assert( refuses( [ & ]() { u.add_variables( { let } ); } ) );

 // an active soft constraint, which the sub-Block of its group has with
 // its b_k, and whose weight is in its Objective
 CSPBlock w;
 w.load( { let , let , let } , { CSPBlock::kLinear , CSPBlock::kLinear } ,
	 { { 0 , 1 } , { 1 , 2 } } ,
	 { { 1 , -1 , CSPBlock::kNE , 0 } , { 1 , 1 , CSPBlock::kLE , 4 } } ,
	 { 2 , Inf< double >() } );
 w.set_variable_groups( { 0 , 0 , 1 } );
 apply_config( w , "BPar-D.txt" );
 w.generate_abstract_variables();
 w.generate_abstract_constraints();
 w.generate_objective();
 auto & w0 = *static_cast< CSPBlock * >( w.get_nested_Block( 0 ) );
 assert( w0.get_soft_indicator( 0 ) && ( ! w.get_soft_indicator( 0 ) ) );
 const auto lfw = static_cast< LinearFunction * >(
	   static_cast< FRealObjective * >( w0.get_objective() )
	    ->get_function() );
 assert( lfw->get_constant_term() == 2 );
 }

/*--------------------------------------------------------------------------*/
/// the value of the abstract Objective at the values of its Variable

static double objective_value( CSPBlock & b )
{
 auto lf = static_cast< LinearFunction * >(
	    static_cast< FRealObjective * >( b.get_objective() )
	     ->get_function() );
 lf->compute( true );
 return( lf->get_value() );
 }

/*--------------------------------------------------------------------------*/
/// a soft constraint in the abstract representation: its b_k, its half
/// reification and its term of the Objective follow the five setters that
/// change a weight or an activity, also once the Objective is there, and
/// what is added after the generation is there too, so that the abstract
/// and the physical representation agree

static void test_soft_abstract( void )
{
 const auto inf = Inf< double >();
 const v_int let = { 1 , 2 , 3 };
 ViewCSPBlock b;
 b.load( { let , let } , { CSPBlock::kLinear , CSPBlock::kLinear } ,
	 { { 0 , 1 } , { 0 , 1 } } ,
	 { { 1 , -1 , CSPBlock::kNE , 0 } , { 1 , 1 , CSPBlock::kLE , 5 } } ,
	 { 2 , inf } );
 b.chg_active( false , Block::Subset{ 0 } );
 apply_config( b , "BPar-I.txt" );
 b.generate_abstract_variables();
 b.generate_abstract_constraints();
 b.generate_objective();
 auto lf = static_cast< LinearFunction * >(
	    static_cast< FRealObjective * >( b.get_objective() )
	     ->get_function() );

 // b_0 is there, soft though inactive, after the 6 indicators, with
 // coefficient 0; the hard constraint has none
 const auto b0 = b.get_soft_indicator( 0 );
 const auto h0 = b.get_half_reification( 0 );
 assert( b0 && h0 && ( ! b.get_soft_indicator( 1 ) ) &&
	 ( lf->get_num_active_var() == 6 + 1 ) &&
	 ( lf->is_active( b0 ) == 6 ) && ( lf->get_coefficient( 6 ) == 0 ) &&
	 ( lf->get_constant_term() == 0 ) && h0->is_relaxed() );
 const auto term = [ & ]( const ColVariable * v , double c , double ct ) {
  const auto p = lf->is_active( v );
  return( ( p < lf->get_num_active_var() ) &&
	  ( lf->get_coefficient( p ) == c ) &&
	  ( lf->get_constant_term() == ct ) );
  };

 // the five setters, each accepted with the Objective there
 b.chg_active( true , Block::Range( 0 , 1 ) );
 assert( term( b0 , -2 , 2 ) && ( ! h0->is_relaxed() ) );
 // the Objective is the violated weight: 2 at ( 1 , 1 ), 0 at ( 1 , 2 ),
 // and b_0 = 1 at ( 1 , 1 ) violates the half reification only
 b.set_abstract_solution( v_int{ 1 , 1 } );
 assert( ( objective_value( b ) == 2 ) &&
	 ( b.get_objective_value( v_int{ 1 , 1 } ) == 2 ) &&
	 b.is_feasible( true ) );
 b0->set_value( 1 );
 assert( ( ! b.is_feasible( true ) ) &&
	 b.is_feasible( std::span< const int >( v_int{ 1 , 1 } ) ) );
 b.set_abstract_solution( v_int{ 1 , 2 } );
 assert( ( b0->get_value() == 1 ) && ( objective_value( b ) == 0 ) );
 b.chg_active( false , Block::Subset{ 0 } );
 assert( term( b0 , 0 , 0 ) && h0->is_relaxed() );
 b.chg_active( true , Block::Subset{ 0 } );
 assert( term( b0 , -2 , 2 ) );
 std::vector< double > w = { 3 };
 b.chg_weights( w , Block::Range( 0 , 1 ) );
 assert( term( b0 , -3 , 3 ) );
 // the hard constraint turns soft: its b_1 and its half reification come
 // in the dynamic groups, its row is relaxed
 b.chg_weights( w , Block::Subset{ 1 } );
 const auto b1 = b.get_soft_indicator( 1 );
 const auto h1 = b.get_half_reification( 1 );
 assert( b1 && h1 && term( b1 , -3 , 6 ) && ( ! h1->is_relaxed() ) &&
	 b.v_lin[ 0 ].is_relaxed() );
 b.set_abstract_solution( v_int{ 3 , 3 } );  // both violated
 assert( ( b1->get_value() == 0 ) && ( objective_value( b ) == 6 ) &&
	 ( b.get_objective_value( v_int{ 3 , 3 } ) == 6 ) );
 w = { inf };
 b.chg_weights( w , Block::Range( 1 , 2 ) );  // hard again, b_1 stays
 assert( term( b1 , 0 , 3 ) && h1->is_relaxed() &&
	 ( ! b.v_lin[ 0 ].is_relaxed() ) );

 // a soft alldifferent added after the generation: its Constraint, b_2,
 // its half reification and its term; at ( 2 , 2 ) it is violated, as the
 // first one, for 3 + 4
 b.add_constraints( { CSPBlock::kAllDifferent } , { { 0 , 1 } } , { {} } ,
		    { 4 } );
 const auto b2 = b.get_soft_indicator( 2 );
 assert( b2 && b.get_half_reification( 2 ) && term( b2 , -4 , 7 ) );
 b.set_abstract_solution( v_int{ 2 , 2 } );
 assert( ( objective_value( b ) == 7 ) &&
	 ( b.get_objective_value( v_int{ 2 , 2 } ) == 7 ) &&
	 b.is_feasible( true ) );

 // a hard constraint added after the generation is in the abstract
 // representation, which agrees with the physical one
 b.add_constraints( { CSPBlock::kLinear } , { { 0 } } ,
		    { { 1 , CSPBlock::kLE , 1 } } );
 assert( ( ! b.get_soft_indicator( 3 ) ) && ( ! b.is_feasible( true ) ) &&
	 ( ! b.is_feasible( std::span< const int >( v_int{ 2 , 2 } ) ) ) );
 b.set_abstract_solution( v_int{ 1 , 2 } );
 assert( b.is_feasible( true ) &&
	 b.is_feasible( std::span< const int >( v_int{ 1 , 2 } ) ) );
 b.chg_active( false , Block::Subset{ 3 } );
 b.set_abstract_solution( v_int{ 2 , 2 } );
 assert( b.is_feasible( true ) &&
	 b.is_feasible( std::span< const int >( v_int{ 2 , 2 } ) ) );

 // the relaxation of the half reification made from outside is the
 // activity of its constraint, whose term follows, and so its enforcement
 h0->relax( true );
 assert( ( ! b.is_active( 0 ) ) && term( b0 , 0 , 4 ) );
 h0->relax( false );
 assert( b.is_active( 0 ) && term( b0 , -3 , 7 ) );

 // the coefficient of b_0 written again with its value changes nothing,
 // with another value it has no physical view, nor a fixing of b_0
 const auto p0 = lf->is_active( b0 );
 lf->modify_coefficients( LinearFunction::Vec_FunctionValue{ -3 } ,
			  Block::Range( p0 , p0 + 1 ) );
 assert( refuses( [ & ]() {
  lf->modify_coefficients( LinearFunction::Vec_FunctionValue{ -5 } ,
			   Block::Range( p0 , p0 + 1 ) ); } ) );
 lf->modify_coefficient( p0 , -3 , eNoMod );
 assert( refuses( [ & ]() { b0->is_fixed( true ); } ) );
 b0->is_fixed( false , eNoMod );
 assert( term( b0 , -3 , 7 ) );
 }

/*--------------------------------------------------------------------------*/
/// the copy, the R3 Block of a CSPBlock: the same physical representation
/// and structure, the same optimum, the changes of the original replayed on
/// it, the solution mapped back

static void test_copy( void )
{
 // the CSPBlock of test_table_solver(): optimum 5 at ( 1 , 1 , 2 )
 const v_int let = { 1 , 2 , 3 };
 CSPBlock b;
 b.load( { { 1 , 2 , 3 } , let , let } ,
	 { CSPBlock::kExtension , CSPBlock::kLinear , CSPBlock::kLinear } ,
	 { { 0 , 1 , 2 } , { 1 , 2 } , { 1 , 2 } } ,
	 { { 1 , 1 , 2 , 2 , 2 , 1 , 3 , 3 , 3 } ,
	   { 1 , -1 , CSPBlock::kLE , 0 } , { 1 , -1 , CSPBlock::kLE , -1 } } ,
	 { Inf< double >() , Inf< double >() , 4 } );
 std::vector< double > c = { 5 , 0 , 2 };
 b.chg_costs( c , Block::Range( 0 , 3 ) );
 b.set_search( "int_search([x0],input_order,indomain_min,complete)" );
 // any Configuration is refused, the only R3 Block being the copy
 assert( throws( [ & ]() {
  std::unique_ptr< Configuration > r3bc(
				 Configuration::deserialize( "BPar-I.txt" ) );
  delete b.get_R3_Block( r3bc.get() ); } ) );

 std::unique_ptr< CSPBlock > cp( static_cast< CSPBlock * >(
						 b.get_R3_Block() ) );
 assert( cp && same( *cp , b ) );
 const auto solve = []( CSPBlock & blk ) {
  auto t = static_cast< TableCSPSolver * >(
				 Solver::new_Solver( "TableCSPSolver" ) );
  blk.register_Solver( t );
  const auto st = t->compute();
  const auto r = std::make_tuple( st , t->get_ub() ,
				  st == Solver::kOK ? t->get_solution()
						    : v_int() );
  blk.unregister_Solver( t , true );
  return( r );
  };
 assert( solve( *cp ) == solve( b ) );
 assert( std::get< 1 >( solve( *cp ) ) == 5 );

 // the changes of the original replayed on the copy, with the current data
 // of the original, through an UpdateSolver
 UpdateSolver us( cp.get() );
 b.register_Solver( & us );
 c = { 0.5 };
 b.chg_costs( c , Block::Range( 2 , 3 ) );          // now 4.5 at ( 3 , 3 , 3 )
 assert( same( *cp , b ) && ( std::get< 1 >( solve( *cp ) ) == 4.5 ) );
 std::vector< double > w = { 1 };
 b.chg_weights( w , Block::Subset{ 2 } );          // now 1.5
 b.chg_active( false , Block::Subset{ 1 } );
 b.chg_domains( Block::Subset{ 0 } , { { 1 , 3 } } );
 b.add_constraints( { CSPBlock::kLinear } , { { 0 } } ,
		    { { 1 , CSPBlock::kLE , 2 } } , { 6 } );
 assert( same( *cp , b ) && ( solve( *cp ) == solve( b ) ) );
 {
  using CC = CSPBlockChange;
  std::unique_ptr< Change > undo( CC( CC::eRemove , { 0 } , { 1 } ).apply(
							   & b , true ) );
  assert( same( *cp , b ) && ( cp->get_domain( 0 ) == v_int{ 3 } ) );
  delete undo->apply( & b );
  assert( same( *cp , b ) );
  }
 b.unregister_Solver( & us );

 // the abstract representation of both, with the indicators: the solution
 // of the copy mapped back, the b_k included, and forward
 apply_config( b , "BPar-I.txt" );
 apply_config( *cp , "BPar-I.txt" );
 for( CSPBlock * blk : { & b , cp.get() } ) {
  blk->generate_abstract_variables();
  blk->generate_abstract_constraints();
  blk->generate_objective();
  }
 cp->set_abstract_solution( v_int{ 3 , 3 , 3 } );
 b.set_abstract_solution( v_int{ 1 , 1 , 2 } );
 b.map_back_solution( cp.get() );
 assert( ( b.var( 0 ).get_value() == 3 ) &&
	 ( b.get_soft_indicator( 2 )->get_value() == 0 ) &&
	 ( b.indicator( b.value_index( 2 , 3 ) ).get_value() == 1 ) );
 b.set_abstract_solution( v_int{ 1 , 1 , 2 } );
 b.map_forward_solution( cp.get() );
 assert( ( cp->var( 0 ).get_value() == 1 ) &&
	 ( cp->get_soft_indicator( 2 )->get_value() == 1 ) );

 // a constraint turned soft and one added soft after the generation have
 // their b_k, abstract Constraint and half reification in the dynamic
 // groups of the original, and in the same ones of a copy made then, so
 // that a Solution of the copy is one of the original, position by position
 w = { 3 };
 b.chg_weights( w , Block::Subset{ 1 } );
 b.add_constraints( { CSPBlock::kLinear } , { { 1 } } ,
		    { { 1 , CSPBlock::kLE , 2 } } , { 2 } );
 std::unique_ptr< CSPBlock > c2( static_cast< CSPBlock * >(
						 b.get_R3_Block() ) );
 apply_config( *c2 , "BPar-I.txt" );
 c2->generate_abstract_variables();
 c2->generate_abstract_constraints();
 c2->generate_objective();
 c2->set_abstract_solution( v_int{ 3 , 3 , 3 } );
 b.set_abstract_solution( v_int{ 1 , 1 , 2 } );
 {
  std::unique_ptr< Solution > sol( c2->get_Solution( nullptr , false ) );
  sol->write( & b );
  }
 assert( b.var( 0 ).get_value() == 3 );
 for( Block::Index k = 0 ; k < b.get_number_constraints() ; ++k ) {
  const auto bk = b.get_soft_indicator( k );
  const auto ck = c2->get_soft_indicator( k );
  assert( ( ! bk ) == ( ! ck ) );
  assert( ( ! bk ) || ( bk->get_value() == ck->get_value() ) );
  assert( ( ! b.get_half_reification( k ) ) ==
	  ( ! c2->get_half_reification( k ) ) );
  }
 assert( b.get_soft_indicator( 1 ) && b.get_soft_indicator( 4 ) &&
	 ( b.get_soft_indicator( 4 )->get_value() == 0 ) );

 // a change of the universes cannot be replayed on a copy with the
 // indicators: the original, which has none, has changed, the copy has not
 CSPBlock o;
 o.load( { let } , {} , {} , {} );
 std::unique_ptr< CSPBlock > oc( static_cast< CSPBlock * >(
						 o.get_R3_Block() ) );
 apply_config( *oc , "BPar-I.txt" );
 oc->generate_abstract_variables();
 UpdateSolver uo( oc.get() );
 o.register_Solver( & uo );
 assert( refuses( [ & ]() {
  o.add_values( Block::Subset{ 0 } , { { 4 } } ); } ) );
 assert( ( o.get_universe( 0 ).size() == 4 ) &&
	 ( oc->get_universe( 0 ).size() == 3 ) );
 o.unregister_Solver( & uo );

 // a late replay, as an R3BSolver makes at its compute(): the Modification
 // queued while the universes grow, some in a GroupModification, map each
 // value by its variable and itself, those of a cost changed before an
 // add of values whose slots it shifts included
 CSPBlock q;
 q.load( { let , let , let } , {} , {} , {} );
 std::unique_ptr< CSPBlock > qc( static_cast< CSPBlock * >(
						 q.get_R3_Block() ) );
 FakeSolver fq;
 q.register_Solver( & fq );
 const auto cost = [ & ]( Block::Index i , int d , double v ,
			  ModParam par = eModBlck ) {
  std::vector< double > nc = { v };
  q.chg_costs( nc , Block::Subset{ q.value_index( i , d ) } , true , par );
  };
 cost( 2 , 1 , 9 );                                  // slot 6, then 7
 q.add_values( Block::Subset{ 0 } , { { 4 } } );
 cost( 2 , 3 , 7 );
 {
  const auto ch = q.open_channel();
  const auto par = Observer::make_par( eModBlck , ch );
  q.add_values( Block::Subset{ 2 } , { { 5 } } , par );
  cost( 1 , 2 , 8 , par );
  cost( 2 , 5 , 3 , par );
  q.close_channel( ch );
  }
 {
  auto lck = fq.scoped_lock_Modification_list();
  for( auto & mod : fq.get_Modification_list() )
   q.map_forward_Modification( qc.get() , mod.get() );
  fq.get_Modification_list().clear();
  }
 q.unregister_Solver( & fq );
 assert( same( *qc , q ) &&
	 ( qc->get_costs()[ qc->value_index( 2 , 1 ) ] == 9 ) &&
	 ( qc->get_costs()[ qc->value_index( 2 , 5 ) ] == 3 ) );

 // the b_k and the half reifications of a late replay: those of the
 // constraints that have been soft, in the order they turned soft, also when
 // the current weights say otherwise; a Solution of the copy written into the
 // original gives each b_k its own value, position by position
 const auto lin = []( int a0 , int a1 , int b ) {
  return( v_int{ a0 , a1 , CSPBlock::kLE , b } ); };
 const auto twins = [ & ]( CSPBlock & o , CSPBlock & c , const v_int & ao ,
			   const v_int & ac ) {
  for( Block::Index k = 0 ; k < o.get_number_constraints() ; ++k ) {
   assert( ( ! o.get_soft_indicator( k ) ) ==
	   ( ! c.get_soft_indicator( k ) ) );
   assert( ( ! o.get_half_reification( k ) ) ==
	   ( ! c.get_half_reification( k ) ) );
   }
  c.set_abstract_solution( ac );
  o.set_abstract_solution( ao );
  std::unique_ptr< Solution > sol( c.get_Solution( nullptr , false ) );
  sol->write( & o );
  for( Block::Index k = 0 ; k < o.get_number_constraints() ; ++k )
   if( auto bk = o.get_soft_indicator( k ) )
    assert( bk->get_value() == c.get_soft_indicator( k )->get_value() );
  o.map_back_solution( & c );  // the same sizes, or it throws
  };
 const auto generate = []( CSPBlock & blk ) {
  apply_config( blk , "BPar-I.txt" );
  blk.generate_abstract_variables();
  blk.generate_abstract_constraints();
  blk.generate_objective();
  };
 const auto replay = []( CSPBlock & o , CSPBlock & c , FakeSolver & f ) {
  auto lck = f.scoped_lock_Modification_list();
  for( auto & mod : f.get_Modification_list() )
   o.map_forward_Modification( & c , mod.get() );
  f.get_Modification_list().clear();
  };
 const double inf = Inf< double >();
 {
  // (A) constraint 0 soft and then hard again; (B) constraint 3 added
  // hard, then 1 and 3 made soft, the last two in a GroupModification: the
  // dynamic b_k are b_0, b_1, b_3 in the original, and in the copy
  CSPBlock r;
  r.load( { let , let , let } , { CSPBlock::kLinear , CSPBlock::kLinear ,
				  CSPBlock::kLinear } ,
	  { { 0 , 1 } , { 1 , 2 } , { 0 , 2 } } ,
	  { lin( 1 , -1 , 0 ) , lin( 1 , -1 , 0 ) , lin( 1 , -1 , 1 ) } );
  generate( r );
  std::unique_ptr< CSPBlock > rc( static_cast< CSPBlock * >(
						 r.get_R3_Block() ) );
  generate( *rc );
  FakeSolver fr;
  r.register_Solver( & fr );
  std::vector< double > w = { 5 };
  r.chg_weights( w , Block::Subset{ 0 } );
  w = { inf };
  r.chg_weights( w , Block::Subset{ 0 } );
  r.add_constraints( { CSPBlock::kLinear } , { { 0 , 1 } } ,
		     { lin( 1 , 1 , 4 ) } , { inf } );
  {
   const auto ch = r.open_channel();
   const auto par = Observer::make_par( eModBlck , ch );
   w = { 2 };
   r.chg_weights( w , Block::Subset{ 1 } , true , par );
   w = { 3 };
   r.chg_weights( w , Block::Subset{ 3 } , true , par );
   r.close_channel( ch );
   }
  replay( r , *rc , fr );
  r.unregister_Solver( & fr );
  assert( r.get_soft_indicator( 0 ) && r.is_hard( 0 ) );
  // b_1 = 0 and b_3 = 1 in the copy at ( 1 , 3 , 2 ), both 1 in the
  // original at ( 3 , 1 , 3 ): swapped positions would give them swapped
  twins( r , *rc , v_int{ 3 , 1 , 3 } , v_int{ 1 , 3 , 2 } );
  assert( ( r.get_soft_indicator( 1 )->get_value() == 0 ) &&
	  ( r.get_soft_indicator( 3 )->get_value() == 1 ) );
  }
 {
  // a copy that generates after the replay, as the original is then: the
  // constraints 2 and then 0 made soft, 1 made soft and hard again
  CSPBlock r;
  r.load( { let , let , let } , { CSPBlock::kLinear , CSPBlock::kLinear ,
				  CSPBlock::kLinear } ,
	  { { 0 , 1 } , { 1 , 2 } , { 0 , 2 } } ,
	  { lin( 1 , -1 , 0 ) , lin( 1 , -1 , 0 ) , lin( 1 , -1 , 1 ) } );
  generate( r );
  std::unique_ptr< CSPBlock > rc( static_cast< CSPBlock * >(
						 r.get_R3_Block() ) );
  FakeSolver fr;
  r.register_Solver( & fr );
  std::vector< double > w = { 2 };
  r.chg_weights( w , Block::Subset{ 2 } );
  r.chg_weights( w , Block::Subset{ 0 } );
  r.chg_weights( w , Block::Subset{ 1 } );
  w = { inf };
  r.chg_weights( w , Block::Subset{ 1 } );
  replay( r , *rc , fr );
  r.unregister_Solver( & fr );
  generate( *rc );
  // b+ is b_2, b_0, b_1 in both: at ( 3 , 3 , 1 ) b_2 = 0, b_0 = 1 and
  // b_1 = 0 in the copy, at ( 1 , 2 , 3 ) all 1 in the original
  twins( r , *rc , v_int{ 1 , 2 , 3 } , v_int{ 3 , 3 , 1 } );
  assert( ( r.get_soft_indicator( 2 )->get_value() == 0 ) &&
	  ( r.get_soft_indicator( 0 )->get_value() == 1 ) &&
	  ( r.get_soft_indicator( 1 )->get_value() == 0 ) );
  // and the terms of the Objective in the same order, that of "b+"
  const auto terms = []( CSPBlock & blk ) {
   auto lf = static_cast< LinearFunction * >( static_cast< FRealObjective * >(
				    blk.get_objective() )->get_function() );
   std::vector< std::pair< long , double > > t;
   for( Block::Index p = 0 ; p < lf->get_num_active_var() ; ++p ) {
    const auto v = lf->get_active_var( p );
    long id = -1;
    for( Block::Index k = 0 ; k < blk.get_number_constraints() ; ++k )
     if( blk.get_soft_indicator( k ) == v )
      id = - 1 - long( k );
    for( Block::Index sl = 0 ; sl < blk.get_costs().size() ; ++sl )
     if( & blk.indicator( sl ) == v )
      id = long( sl );
    t.emplace_back( id , lf->get_coefficient( p ) );
    }
   return( t );
   };
  const auto tr = terms( r );
  const auto ns = r.get_costs().size();
  assert( ( terms( *rc ) == tr ) && ( tr.size() == ns + 3 ) &&
	  ( tr[ ns ].first == -3 ) && ( tr[ ns + 1 ].first == -1 ) &&
	  ( tr[ ns + 2 ].first == -2 ) );
  }
 {
  // a late replay whose first Modification comes before the constraint 3
  // that the original adds soft, and then the constraint 0 turned soft:
  // "b+" is b_3, b_0 in the original, and so in the copy, which has not the
  // constraint 3 yet when it replays the change of a cost
  CSPBlock r;
  r.load( { let , let , let } , { CSPBlock::kLinear , CSPBlock::kLinear ,
				  CSPBlock::kLinear } ,
	  { { 0 , 1 } , { 1 , 2 } , { 0 , 2 } } ,
	  { lin( 1 , -1 , 0 ) , lin( 1 , -1 , 0 ) , lin( 1 , -1 , 1 ) } );
  generate( r );
  std::unique_ptr< CSPBlock > rc( static_cast< CSPBlock * >(
						 r.get_R3_Block() ) );
  generate( *rc );
  FakeSolver fr;
  r.register_Solver( & fr );
  std::vector< double > w = { 2 };
  r.chg_costs( w , Block::Subset{ r.value_index( 0 , 1 ) } );
  r.add_constraints( { CSPBlock::kLinear } , { { 0 , 1 } } ,
		     { lin( 1 , 1 , 4 ) } , { 3 } );
  w = { 5 };
  r.chg_weights( w , Block::Subset{ 0 } );
  replay( r , *rc , fr );
  r.unregister_Solver( & fr );
  assert( same( *rc , r ) );
  // at ( 3 , 3 , 2 ) b_0 = 1 and b_3 = 0 in the copy, the other way round
  // at ( 3 , 1 , 3 ) in the original: swapped positions would swap them
  twins( r , *rc , v_int{ 3 , 1 , 3 } , v_int{ 3 , 3 , 2 } );
  assert( ( r.get_soft_indicator( 0 )->get_value() == 1 ) &&
	  ( r.get_soft_indicator( 3 )->get_value() == 0 ) );
  }
 // a copy that generates out of a state that its original did not have
 // when it generated is told at the first replay: the constraint 0 made
 // soft, or a constraint added, before the original generates and before
 // the replay on the copy, which then generates
 for( int added = 0 ; added < 2 ; ++added ) {
  CSPBlock r;
  r.load( { let , let , let } , { CSPBlock::kLinear , CSPBlock::kLinear ,
				  CSPBlock::kLinear } ,
	  { { 0 , 1 } , { 1 , 2 } , { 0 , 2 } } ,
	  { lin( 1 , -1 , 0 ) , lin( 1 , -1 , 0 ) , lin( 1 , -1 , 1 ) } );
  std::unique_ptr< CSPBlock > rc( static_cast< CSPBlock * >(
						 r.get_R3_Block() ) );
  FakeSolver fr;
  r.register_Solver( & fr );
  if( added )
   r.add_constraints( { CSPBlock::kLinear } , { { 0 , 1 } } ,
		      { lin( 1 , 1 , 4 ) } , { inf } );
  else {
   std::vector< double > w = { 5 };
   r.chg_weights( w , Block::Subset{ 0 } );
   }
  generate( r );
  generate( *rc );
  const auto mods = [ & ]() {
   auto lck = fr.scoped_lock_Modification_list();
   auto l = std::move( fr.get_Modification_list() );
   fr.get_Modification_list().clear();
   return( l );
   }();
  r.unregister_Solver( & fr );
  assert( refuses( [ & ]() {
   for( auto & mod : mods )
    r.map_forward_Modification( rc.get() , mod.get() ); } ) );
  }
 }

/*--------------------------------------------------------------------------*/
/// the copy of a CSPBlock with a structure: the sub-Block built anew with
/// the data of these, the changes of the costs replayed into them

static void test_copy_structure( void )
{
 // the crossing words of test_structure()
 const v_int let = { 1 , 2 , 3 };
 CSPBlock b;
 b.load( { { 1 , 2 } , { 1 , 2 } , let , let , let } ,
	 { CSPBlock::kExtension , CSPBlock::kExtension , CSPBlock::kLinear } ,
	 { { 0 , 2 , 3 } , { 1 , 3 , 4 } , { 1 , 2 } } ,
	 { { 1 , 1 , 2 , 2 , 2 , 1 } , { 1 , 1 , 1 , 2 , 2 , 3 } ,
	   { 1 , -1 , CSPBlock::kLE , 5 } } );
 std::vector< double > c = { 0 , 5 , 0 , 4 };
 b.chg_costs( c , Block::Range( 0 , 4 ) );
 b.set_variable_groups( { 0 , 1 , 0 , 0 , 1 } );
 apply_config( b , "BPar-D.txt" );

 std::unique_ptr< CSPBlock > cp( static_cast< CSPBlock * >(
						 b.get_R3_Block() ) );
 assert( same( *cp , b ) &&
	 ( cp->get_structure_type() == CSPBlock::kDecomposition ) &&
	 ( cp->get_nested_Blocks().size() == 2 ) &&
	 ( cp->get_copies() == b.get_copies() ) );
 for( Block::Index g = 0 ; g < 2 ; ++g )
  assert( same( *static_cast< CSPBlock * >( cp->get_nested_Block( g ) ) ,
		*static_cast< CSPBlock * >( b.get_nested_Block( g ) ) ) );

 // a change of the costs of the father goes into the sub-Block of the copy
 UpdateSolver us( cp.get() );
 b.register_Solver( & us );
 c = { 6 };
 b.chg_costs( c , Block::Subset{ 3 } );
 auto & s1 = *static_cast< CSPBlock * >( b.get_nested_Block( 1 ) );
 auto & t1 = *static_cast< CSPBlock * >( cp->get_nested_Block( 1 ) );
 assert( same( *cp , b ) && same( t1 , s1 ) && ( t1.get_costs()[ 1 ] == 6 ) );
 b.unregister_Solver( & us );

 // the BlockConfig of the original, which a BranchAndXSolver gives its
 // copies, keeps the structure and the data of the sub-Block of the copy
 apply_config( *cp , "BPar-D.txt" );
 assert( ( cp->get_nested_Block( 1 ) == & t1 ) && same( t1 , s1 ) );

 // the abstract representation of both: the values of the sub-Block of the
 // copy mapped back into those of the original
 for( CSPBlock * blk : { & b , cp.get() } ) {
  blk->generate_abstract_variables();
  blk->generate_abstract_constraints();
  blk->generate_objective();
  }
 const v_int fill = { 2 , 1 , 2 , 1 , 1 };
 cp->set_abstract_solution( fill );
 b.set_abstract_solution( v_int{ 1 , 2 , 1 , 2 , 3 } );
 b.map_back_solution( cp.get() );
 for( Block::Index i = 0 ; i < fill.size() ; ++i )
  assert( b.var( i ).get_value() == fill[ i ] );
 assert( b.is_feasible( true ) );
 }

/*--------------------------------------------------------------------------*/

static void test_table_solver( void )
{
 // a slot s of 3 words (a, b): (1, 2), (2, 1) and (3, 3), with costs 5, 0
 // and 2; a - b <= 0 is hard, and rules out the second, while a - b <= -1
 // is soft of weight 4, and is violated by the third, which costs 6 then
 const v_int let = { 1 , 2 , 3 };
 CSPBlock b;
 b.load( { { 1 , 2 , 3 } , let , let } ,
	 { CSPBlock::kExtension , CSPBlock::kLinear , CSPBlock::kLinear } ,
	 { { 0 , 1 , 2 } , { 1 , 2 } , { 1 , 2 } } ,
	 { { 1 , 1 , 2 , 2 , 2 , 1 , 3 , 3 , 3 } ,
	   { 1 , -1 , CSPBlock::kLE , 0 } , { 1 , -1 , CSPBlock::kLE , -1 } } ,
	 { Inf< double >() , Inf< double >() , 4 } );
 std::vector< double > c = { 5 , 0 , 2 };
 b.chg_costs( c , Block::Range( 0 , 3 ) );

 auto solver = Solver::new_Solver( "TableCSPSolver" );
 assert( dynamic_cast< TableCSPSolver * >( solver ) );
 auto & t = *static_cast< TableCSPSolver * >( solver );
 b.register_Solver( solver );
 assert( ( t.compute() == Solver::kOK ) && ( t.get_ub() == 5 ) &&
	 ( t.get_lb() == 5 ) && ( t.get_solution() == v_int{ 1 , 1 , 2 } ) );

 // a cheaper third word: a change of the costs is read, and the soft
 // constraint is then worth violating
 c = { 0.5 };
 b.chg_costs( c , Block::Range( 2 , 3 ) );
 assert( ( t.compute() == Solver::kOK ) && ( t.get_ub() == 4.5 ) &&
	 ( t.get_solution() == v_int{ 3 , 3 , 3 } ) );

 // the abstract representation gets the solution, which a Solution of the
 // CSPBlock reads and writes back
 b.generate_abstract_variables();
 t.get_var_solution();
 assert( b.var( 0 ).get_value() == 3 );
 std::unique_ptr< Solution > sol( b.get_Solution( nullptr , false ) );
 assert( sol );
 b.set_abstract_solution( v_int{ 1 , 1 , 2 } );
 assert( b.var( 0 ).get_value() == 1 );
 sol->write( & b );
 assert( ( b.var( 0 ).get_value() == 3 ) && ( b.var( 2 ).get_value() == 3 ) );

 // no word fits once s can only take the second, which a - b <= 0 rules out
 b.chg_domains( Block::Subset{ 0 } , { { 2 } } );
 assert( ( t.compute() == Solver::kInfeasible ) && ( ! t.has_var_solution() )
	 && ( t.get_lb() == Inf< Solver::OFValue >() )
	 && refuses( [ & ]() { t.get_var_solution(); } ) );
 b.unregister_Solver( solver , true );

 // a tuple giving two values to a repeated variable is not an assignment,
 // and a CSPBlock with no table over all its variables is an error
 CSPBlock r;
 r.load( { let , let } , { CSPBlock::kExtension , CSPBlock::kLinear } ,
	 { { 0 , 1 , 1 } , { 0 , 1 } } ,
	 { { 1 , 2 , 3 , 2 , 3 , 3 } , { 1 , 1 , CSPBlock::kLE , 6 } } );
 auto tr = static_cast< TableCSPSolver * >(
				 Solver::new_Solver( "TableCSPSolver" ) );
 r.register_Solver( tr );
 assert( ( tr->compute() == Solver::kOK ) &&
	 ( tr->get_solution() == v_int{ 2 , 3 } ) );
 r.unregister_Solver( tr , true );
 CSPBlock e;
 e.load( { let , let } , { CSPBlock::kLinear } , { { 0 , 1 } } ,
	 { { 1 , 1 , CSPBlock::kLE , 6 } } );
 auto te = Solver::new_Solver( "TableCSPSolver" );
 e.register_Solver( te );
 assert( te->compute() == Solver::kError );
 e.unregister_Solver( te , true );
 }

/*--------------------------------------------------------------------------*/
/// the lock of the CSPBlock in compute(): a write lock of another thread
/// makes TableCSPSolver wait, one of another owner in this thread makes it
/// and FlatZincCSPSolver return kBlockLocked, one of the identity of the
/// Solver (as lent to it) lets it go, and the CSPBlock is given back at the
/// end, also on the way out of a backend that is not found

static void test_solver_lock( void )
{
 const v_int let = { 1 , 2 , 3 };
 CSPBlock b;
 b.load( { { 1 , 2 , 3 } , let , let } ,
	 { CSPBlock::kExtension , CSPBlock::kLinear } ,
	 { { 0 , 1 , 2 } , { 1 , 2 } } ,
	 { { 1 , 1 , 2 , 2 , 2 , 1 , 3 , 3 , 3 } ,
	   { 1 , -1 , CSPBlock::kLE , 0 } } );
 auto t = Solver::new_Solver( "TableCSPSolver" );
 b.register_Solver( t );

 int other = 0;  // the identity of another owner

 // a write lock of another thread: compute() waits until it is given back
 {
  std::latch held( 1 );
  std::latch release( 1 );
  std::atomic< bool > done = false;
  int status = Solver::kUnEval;
  std::thread holder( [ & ]() {
   assert( b.lock( & other ) );
   held.count_down();
   release.wait();
   b.unlock( & other );
   } );
  held.wait();
  std::thread solver( [ & ]() {
   status = t->compute();
   done = true;
   } );
  std::this_thread::sleep_for( std::chrono::milliseconds( 100 ) );
  assert( ! done );
  release.count_down();
  holder.join();
  solver.join();
  assert( done && ( status == Solver::kOK ) );
  }

 // a write lock of another owner in this thread
 assert( b.lock( & other ) );
 assert( t->compute() == Solver::kBlockLocked );
 b.unlock( & other );

 // a write lock of the identity of the Solver, as lent to it
 assert( b.lock( t->id() ) );
 assert( t->compute() == Solver::kOK );
 assert( b.is_owned_by( t->id() ) );
 b.unlock( t->id() );

 // FlatZincCSPSolver, with a backend that is not found
 auto f = Solver::new_Solver( "FlatZincCSPSolver" );
 f->set_par( FlatZincCSPSolver::strFlatZincSolver ,
	     std::string( "no-such-flatzinc-backend" ) );
 b.register_Solver( f );
 assert( b.lock( & other ) );
 assert( f->compute() == Solver::kBlockLocked );
 b.unlock( & other );
 assert( f->compute() == Solver::kError );

 // the CSPBlock is free after compute()
 assert( b.lock( & other ) );
 b.unlock( & other );

 b.unregister_Solvers( true );
 }

/*--------------------------------------------------------------------------*/
/// a change of the weights [see Block::set_objective_weight()] changes no
/// data of the CSPBlock, and goes on rather than being refused as a change
/// of the abstract representation that the physical one cannot follow

static void test_weights( void )
{
 CSPBlock b;
 b.load( CSPBlock::v_v_int( 3 , { 0 , 1 , 2 , 3 } ) ,
	 { CSPBlock::kAllDifferent } , { { 0 , 1 , 2 } } , { {} } );
 b.generate_abstract_variables();
 b.generate_abstract_constraints();
 b.generate_objective();

 b.set_objective_weight( 0.5 );
 b.set_constraints_weight( 2 );
 b.set_weight( 3 );
 assert( ( b.get_objective_weight() == 3 ) &&
	 ( b.get_constraints_weight() == 3 ) );
 assert( b.is_feasible( std::span< const int >( v_int{ 0 , 1 , 2 } ) ) );
 }

/*--------------------------------------------------------------------------*/

int main( void )
{
 test_factory();
 test_load();
 test_flatzinc();
 test_constraints();
 test_feasible();
 test_round_trips();
 test_modifications();
 test_changes();
 test_abstract();
 test_domain_views();
 test_nested_undo();
 test_sequences();
 test_random_sequences();
 test_sol_feasible();
 test_objective_x();
 test_structure();
 test_soft_abstract();
 test_copy();
 test_copy_structure();
 test_table_solver();
 test_solver_lock();
 test_flatzinc_solver();
 test_backend_process();
 test_weights();

 std::cout << "CSPBlock: all tests passed" << std::endl;
 return( 0 );
 }

/*--------------------------------------------------------------------------*/
/*---------------------------- End File test.cpp ---------------------------*/
/*--------------------------------------------------------------------------*/
