/*--------------------------------------------------------------------------*/
/*------------------------ File TableCSPSolver.cpp -------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of the TableCSPSolver class, the Solver of a CSPBlock one of
 * whose positive tables covers all its variables, going through its tuples.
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
#include <stdexcept>

#include "TableCSPSolver.h"

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

/*--------------------------------------------------------------------------*/
/*----------------------------- STATIC MEMBERS -----------------------------*/
/*--------------------------------------------------------------------------*/

// register TableCSPSolver in the Solver factory

SMSpp_insert_in_factory_cpp_0( TableCSPSolver );

/*--------------------------------------------------------------------------*/
/*------------------------- OTHER INITIALIZATIONS --------------------------*/
/*--------------------------------------------------------------------------*/

void TableCSPSolver::set_Block( Block * block )
{
 if( block == f_Block )
  return;

 CSPBlock * csp = nullptr;
 if( block && ! ( csp = dynamic_cast< CSPBlock * >( block ) ) )
  throw( std::invalid_argument( "TableCSPSolver::set_Block: the Block is "
				"not a CSPBlock" ) );

 Solver::set_Block( block );
 f_csp = csp;
 f_reload = true;
 f_status = kUnEval;
 }

/*--------------------------------------------------------------------------*/
/*--------------------- METHODS FOR SOLVING THE MODEL ----------------------*/
/*--------------------------------------------------------------------------*/

int TableCSPSolver::compute( bool )
{
 if( ! f_csp )
  throw( std::logic_error( "TableCSPSolver::compute: no CSPBlock "
			   "attached" ) );

 // the mutex is given back however this method is left, the exceptions
 // included, and so is the CSPBlock, which is only read here and hence
 // read_lock()-ed for the whole call, unless the identity of this Solver
 // owns it already: one that cannot be locked is reported by the return
 // value, and leaves the result of the previous call as it was
 std::unique_lock< Solver > self( *this );
 BlockLock lck( f_Block , f_id , true );
 if( ! lck )
  return( kBlockLocked );

 // with nothing changed since the last compute() and a result already
 // there, that result stands
 process_outstanding_Modification();
 if( ( ! f_reload ) && ( f_status != kUnEval ) )
  return( f_status );

 f_has_sol = false;
 f_value = Inf< double >();
 v_sol.clear();
 f_reload = false;

 // the active hard positive table with all the variables in its scope and
 // the fewest tuples
 const auto n = f_csp->get_number_variables();
 const auto & kinds = f_csp->get_kinds();
 Block::Index best = Inf< Block::Index >();
 std::size_t fewest = 0;
 std::vector< unsigned char > in( n );
 for( Block::Index k = 0 ; k < kinds.size() ; ++k ) {
  if( ( kinds[ k ] != CSPBlock::kExtension ) || ( ! f_csp->is_active( k ) ) ||
      ( ! f_csp->is_hard( k ) ) )
   continue;
  const auto sc = f_csp->get_scopes()[ k ];
  std::fill( in.begin() , in.end() , 0 );
  for( auto v : sc )
   in[ v ] = 1;
  if( std::find( in.begin() , in.end() , 0 ) != in.end() )
   continue;
  const auto t = f_csp->get_parameters()[ k ].size() / sc.size();
  if( ( best == Inf< Block::Index >() ) || ( t < fewest ) ) {
   best = k;
   fewest = t;
   }
  }
 if( ( best == Inf< Block::Index >() ) || ( n == 0 ) ) {
  f_status = kError;
  return( f_status );
  }

 // each tuple is an assignment, unless it gives two values to a variable
 const auto sc = f_csp->get_scopes()[ best ];
 const auto tuples = f_csp->get_parameters()[ best ];
 const auto m = sc.size();
 std::vector< int > a( n );
 for( std::size_t r = 0 ; r + m <= tuples.size() ; r += m ) {
  std::fill( in.begin() , in.end() , 0 );
  bool same = true;
  for( std::size_t j = 0 ; same && ( j < m ) ; ++j ) {
   const auto v = sc[ j ];
   if( in[ v ] && ( a[ v ] != tuples[ r + j ] ) )
    same = false;
   a[ v ] = tuples[ r + j ];
   in[ v ] = 1;
   }
  if( ( ! same ) || ( ! f_csp->is_feasible( std::span< const int >( a ) ) ) )
   continue;
  const double val = f_csp->get_objective_value( a );
  if( val < f_value ) {
   f_value = val;
   v_sol = a;
   f_has_sol = true;
   }
  }

 f_status = f_has_sol ? int( kOK ) : int( kInfeasible );
 return( f_status );
 }

/*--------------------------------------------------------------------------*/

void TableCSPSolver::process_outstanding_Modification( void )
{
 // the tuples are gone through on the data of the CSPBlock as they are at
 // each compute(): any Modification only says that this has to be done
 while( pop() )
  f_reload = true;
 }

/*--------------------------------------------------------------------------*/
/*---------------------- METHODS FOR READING RESULTS -----------------------*/
/*--------------------------------------------------------------------------*/

void TableCSPSolver::get_var_solution( Configuration * )
{
 if( ! f_has_sol )
  throw( std::logic_error( "TableCSPSolver::get_var_solution: no "
			   "solution" ) );

 f_csp->set_abstract_solution( v_sol );
 }

/*--------------------------------------------------------------------------*/
/*---------------------- End File TableCSPSolver.cpp -----------------------*/
/*--------------------------------------------------------------------------*/
