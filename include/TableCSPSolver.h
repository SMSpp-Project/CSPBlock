/*--------------------------------------------------------------------------*/
/*------------------------- File TableCSPSolver.h --------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file for the *concrete* class TableCSPSolver, which implements the
 * Solver concept [see Solver.h] for a CSPBlock [see CSPBlock.h] one of whose
 * positive tables covers all its variables, by going through the tuples of
 * that table.
 *
 * \author Donato Meoli \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Donato Meoli
 */
/*--------------------------------------------------------------------------*/
/*----------------------------- DEFINITIONS --------------------------------*/
/*--------------------------------------------------------------------------*/

#ifndef __TableCSPSolver
 #define __TableCSPSolver
                      /* self-identification: #endif at the end of the file */

/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include <vector>

#include "CSPBlock.h"
#include "Solver.h"

/*--------------------------------------------------------------------------*/
/*------------------------------ NAMESPACE ---------------------------------*/
/*--------------------------------------------------------------------------*/

/// namespace for the Structured Modeling System++ (SMS++)
namespace SMSpp_di_unipi_it
{
/*--------------------------------------------------------------------------*/
/*-------------------------------- CLASSES ---------------------------------*/
/*--------------------------------------------------------------------------*/
/** @defgroup TableCSPSolver_CLASSES Classes in TableCSPSolver.h
 *  @{ */

/*--------------------------------------------------------------------------*/
/*-------------------------- CLASS TableCSPSolver --------------------------*/
/*--------------------------------------------------------------------------*/

/// a Solver of a CSPBlock going through the tuples of one of its tables
/** The TableCSPSolver solves a CSPBlock one of whose active hard positive
 * tables (kExtension) has all the variables in its scope, e.g., a
 * sub-CSPBlock of a structure [see CSPBlock::set_structure()] whose only
 * constraint is a table over its variables: every solution is then a
 * tuple of that table, and the TableCSPSolver goes through them all,
 * the table with the fewest tuples if there are more. A tuple that gives
 * two values to a variable repeated in the scope is skipped; for each of the
 * others, the assignment is checked against the current domains and the
 * other active hard constraints [see CSPBlock::is_feasible( std::span )],
 * and the feasible one of least objective value [see
 * CSPBlock::get_objective_value()], the costs of the values and the weights
 * of the violated soft constraints included, is the solution. The
 * TableCSPSolver is thus exact, with soft constraints too, and its time is
 * the number of tuples times the time to check one, with no process to
 * start, which suits a decomposition that solves many small sub-Block many
 * times.
 *
 * compute() returns kOK with the solution, kInfeasible if no tuple is
 * feasible, and kError if no table covers the variables; after kOK
 * get_ub() and get_lb() are the value of the solution (after kInfeasible
 * get_lb() is +INF), which get_solution()
 * gives, one value per variable, and get_var_solution() writes into the
 * abstract representation of the CSPBlock [see
 * CSPBlock::set_abstract_solution()]. The TableCSPSolver reads the
 * Modification of the CSPBlock, any of which marks the result stale, the
 * next compute() going through the tuples again with the changed data; a
 * compute() with no Modification since the last one returns the result
 * already there. */

class TableCSPSolver : public Solver
{
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/

 public:

/*------------------------------ CONSTRUCTOR -------------------------------*/
 /// constructor: it does nothing, the tuples are gone through by compute()

 TableCSPSolver( void ) : Solver() {}

/*------------------------------- DESTRUCTOR -------------------------------*/
 /// destructor, does nothing

 ~TableCSPSolver() override = default;

/*------------------------- OTHER INITIALIZATIONS --------------------------*/
 /// sets the CSPBlock to solve; throws if the Block is not a CSPBlock

 void set_Block( Block * block ) override;

/*--------------------- METHODS FOR SOLVING THE MODEL ----------------------*/
 /// goes through the tuples of the table, returning the status [see the class]
 /** The CSPBlock is read_lock()-ed for the whole call, unless the identity
  * of the Solver owns it already [see Block::is_owned_by()]: kBlockLocked
  * is returned if it cannot be, and the result of the previous call is
  * left as it was. */

 int compute( bool changedvars = true ) override;

/*---------------------- METHODS FOR READING RESULTS -----------------------*/
 /// the value of the solution after kOK, +INF after kInfeasible, -INF
 /// otherwise

 [[nodiscard]] OFValue get_lb( void ) override {
  if( f_status == kInfeasible )
   return( Inf< OFValue >() );
  return( f_has_sol ? OFValue( f_value ) : -Inf< OFValue >() );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// the value of the solution after kOK, +INF otherwise

 [[nodiscard]] OFValue get_ub( void ) override {
  return( f_has_sol ? OFValue( f_value ) : Inf< OFValue >() );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// true if the last compute() found a solution

 [[nodiscard]] bool has_var_solution( void ) override { return( f_has_sol ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// writes the solution into the abstract representation of the CSPBlock
 /** Writes the solution into the abstract representation of the CSPBlock
  * [see CSPBlock::set_abstract_solution()], if it has been generated;
  * throws if there is no solution [see has_var_solution()]. */

 void get_var_solution( Configuration * solc = nullptr ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// the solution found, one value per variable, empty if none

 [[nodiscard]] const std::vector< int > & get_solution( void ) const {
  return( v_sol );
  }

/*---------------------- PROTECTED PART OF THE CLASS -----------------------*/

 protected:

/*--------------------------- PROTECTED METHODS ----------------------------*/
 /// reads the Modification of the queue, marking the result stale

 void process_outstanding_Modification( void );

/*---------------------------- PROTECTED FIELDS ----------------------------*/

 CSPBlock * f_csp = nullptr;   ///< the CSPBlock being solved

 bool f_reload = true;         ///< if the tuples have to be gone through

 int f_status = kUnEval;       ///< status of the last compute()

 std::vector< int > v_sol;     ///< the solution, one value per variable

 bool f_has_sol = false;       ///< if the last compute() found a solution

 double f_value = Inf< double >();  ///< the objective value of the solution

/*----------------------- PRIVATE PART OF THE CLASS ------------------------*/

 private:

/*---------------------------- PRIVATE METHODS -----------------------------*/

 SMSpp_insert_in_factory_h;  // insert TableCSPSolver in the Solver factory

/*--------------------------------------------------------------------------*/

 };  // end( class( TableCSPSolver ) )

/** @} end( group( TableCSPSolver_CLASSES ) ) */

/*--------------------------------------------------------------------------*/

 }  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/

#endif  /* TableCSPSolver.h included */

/*--------------------------------------------------------------------------*/
/*------------------------ End File TableCSPSolver.h -----------------------*/
/*--------------------------------------------------------------------------*/
