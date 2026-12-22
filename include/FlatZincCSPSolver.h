/*--------------------------------------------------------------------------*/
/*----------------------- File FlatZincCSPSolver.h -------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file for the *concrete* class FlatZincCSPSolver, which implements the
 * Solver concept [see Solver.h] for a CSPBlock [see CSPBlock.h] by writing its
 * FlatZinc and running the MiniZinc driver on it as a separate process,
 * reading the solution back from the output of the process. The executable
 * and its arguments are parameters, so that the same class drives OR-Tools
 * CP-SAT, Gecode, Chuffed or any other solver that MiniZinc knows.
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

#ifndef __FlatZincCSPSolver
 #define __FlatZincCSPSolver
                      /* self-identification: #endif at the end of the file */

/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include <filesystem>
#include <string>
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
/** @defgroup FlatZincCSPSolver_CLASSES Classes in FlatZincCSPSolver.h
 *  @{ */

/*--------------------------------------------------------------------------*/
/*------------------------- CLASS FlatZincCSPSolver ------------------------*/
/*--------------------------------------------------------------------------*/
/// a Solver of a CSPBlock through an external FlatZinc solver
/** The FlatZincCSPSolver class implements the Solver concept [see Solver.h]
 * for a CSPBlock [see CSPBlock.h] by delegating to an external FlatZinc
 * solver, run as a separate process: compute() writes the CSPBlock in
 * FlatZinc [see CSPBlock::print()], preceded by the few definitions that make
 * it a MiniZinc model (see below), to a temporary file, runs the MiniZinc
 * driver on it, and reads the values of the variables back from its output.
 * MiniZinc and FlatZinc are those of [N. Nethercote, P.J. Stuckey,
 * R. Becket, S. Brand, G.J. Duck, G. Tack, "MiniZinc: Towards a Standard CP
 * Modelling Language", Principles and Practice of Constraint Programming -
 * CP 2007, LNCS 4741, 529-543, 2007, doi:10.1007/978-3-540-74970-7_38].
 *
 * The backend is not fixed: the string parameter strFlatZincSolver is its
 * executable, i.e., "minizinc" (or a path to it), looked for on the PATH,
 * and the vector-of-string parameter vstrFlatZincArgs is its arguments, each
 * an entry (e.g., [ "--solver" , "cp-sat" ] for the CP-SAT of OR-Tools,
 * "org.gecode.gecode" for Gecode, "org.chuffed.chuffed" for Chuffed); the
 * command run is the executable, the arguments, and the path of the model
 * last. The CP-SAT of the bundle of MiniZinc is "cp-sat" from MiniZinc
 * 2.8.6 on, and "com.google.ortools.sat" before: either name is taken, and
 * passed to the driver as the one it lists [see backend_args()]. The
 * executable has no
 * default in the code, and it is given by a configuration file: compute()
 * throws if strFlatZincSolver is empty, and returns kError if it is not
 * found. The arguments are an entry each, rather than one string, because a
 * ComputeConfig reads a string parameter as a single token, while a
 * vector-of-string one is a count and then its entries.
 *
 * compute() writes every variable of the CSPBlock as an output_var, so that
 * the backend prints its value, and leaves the inactive constraints out; it
 * reads from the output the last complete assignment (for "solve
 * minimize" the backend prints the improving ones, the last being the best),
 * sets the status to kOK if a solution is found and proven optimal,
 * kLowPrecision if a solution is found but the backend could not prove it
 * optimal (a soft constraint, which the backend enforces as a hard one),
 * kStopTime if the time limit
 * dblMaxTime is reached first (the process is then terminated, with those
 * it started), kInfeasible if the backend reports =====UNSATISFIABLE=====
 * and all the constraints are hard, and kError if it fails for any other
 * reason or cannot be run. After kOK, kLowPrecision and kStopTime
 * get_solution() is the assignment found, if any, one value per variable,
 * which is_feasible() of the CSPBlock checks and get_objective_value()
 * evaluates; get_ub() is that value, and get_lb() is a lower bound after
 * kOK (that value with integer costs, see below), +INF after kInfeasible,
 * -INF otherwise.
 *
 * Costs of the values that are not those of a linear objective in one
 * variable [see CSPBlock::print()] are minimized through an objective that
 * compute() adds to the model, the cost of the value of each variable with
 * costs picked by the position of its value in its universe. Since the
 * backends minimize integers, the costs are multiplied by
 * \f$ s = \f$ cost_scale() and rounded: the backend minimizes
 * \f$ \sum_i \mathrm{rnd}( s\, c_{i,x_i} ) \f$, where \f$ c_{i,d} \f$ is
 * the cost of the value \f$ d \f$ of the variable \f$ x_i \f$. With
 * \f$ e_i = \max_d | s\, c_{i,d} - \mathrm{rnd}( s\, c_{i,d} ) | \leq 1/2
 * \f$ the largest rounding error of \f$ x_i \f$ and \f$ \bar{x} \f$ the
 * assignment returned with value \f$ \bar{z} \f$, after kOK
 * \f[
 *   \mathrm{get\_lb}() = \min\Bigl\{ \bar{z} \,,\,
 *     \frac{1}{s} \Bigl( \sum_i \mathrm{rnd}( s\, c_{i,\bar{x}_i} )
 *                       - \sum_i e_i \Bigr) \Bigr\} \;,
 * \f]
 * a bound whatever the rounding: \f$ \bar{x} \f$ minimizes the rounded
 * costs, hence for any feasible \f$ x \f$
 * \f$ s \sum_i c_{i,x_i} \geq \sum_i \mathrm{rnd}( s\, c_{i,x_i} ) -
 * \sum_i e_i \geq \sum_i \mathrm{rnd}( s\, c_{i,\bar{x}_i} ) - \sum_i e_i
 * \f$. By the same argument applied to \f$ \bar{x} \f$, the gap
 * \f$ \bar{z} - \f$ get_lb() is at most
 * \f$ 2 \sum_i e_i / s \leq n / s \f$, \f$ n \f$ being the number of the
 * variables, and it is 0 for integer costs, for which \f$ s = 1 \f$ and
 * \f$ e_i = 0 \f$.
 *
 * The solution is read through get_solution(), one value per variable, as
 * CSPBlock::is_feasible( std::span ) takes it; get_var_solution() also
 * writes it into the abstract representation of the CSPBlock, if this has
 * been generated [see CSPBlock::set_abstract_solution()].
 *
 * A FlatZincCSPSolver reads the Modification of the CSPBlock [see
 * add_Modification()], the CSPBlockMod of a change of the physical
 * representation and those a CSPBlockChange of a branching issues: the backend
 * is run on the FlatZinc of the whole CSPBlock, rewritten at each compute(),
 * so there is no incremental interface to it, and any Modification only marks
 * the cached solution stale, the next compute() rewriting the FlatZinc and
 * running the backend again; a compute() with no Modification since the last
 * one returns the cached result. A warm start of the backend is not possible
 * through the textual FlatZinc, so the reoptimization is "rewrite the
 * changed model and solve it again".
 *
 * The model is the FlatZinc of print() read as MiniZinc, which the driver
 * flattens for the backend with the library of the backend, so that each
 * global constraint is native or decomposed as the backend wants: it
 * includes globals.mzn, for all_different and cumulative, and defines the
 * positive table of FlatZinc (one array of tuples, while MiniZinc wants a 2D
 * one), the negative table and the element of an offset other than 1, which
 * print() writes as predicates that are not in FlatZinc. The annotations of
 * print() that MiniZinc does not know (universe, group, cost, weight) are
 * removed, the costs of the values being the objective added to the model
 * [see above]. The weight of a soft constraint is thus lost: the backend
 * enforces a soft constraint as a hard one. The hard problems, with their
 * costs, are what it solves exactly. */

class FlatZincCSPSolver : public Solver
{
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/

 public:

/*------------------------------ CONSTRUCTOR -------------------------------*/
 /// constructor: it does nothing, the backend is run by compute()

 FlatZincCSPSolver( void ) : Solver() {}

/*------------------------------- DESTRUCTOR -------------------------------*/
 /// destructor, does nothing

 ~FlatZincCSPSolver() override = default;

/*------------------------- OTHER INITIALIZATIONS --------------------------*/
 /// sets the CSPBlock to solve; throws if the Block is not a CSPBlock

 void set_Block( Block * block ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// sets the double parameters; dblMaxTime is the time limit of compute()

 void set_par( idx_type par , double value ) override;

 using Solver::set_par;  // keep the other set_par() visible
 using Solver::get_dbl_par;
 using Solver::get_str_par;
 using Solver::get_vstr_par;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the double parameters, dblMaxTime included

 [[nodiscard]] double get_dbl_par( idx_type par ) const override {
  return( par == dblMaxTime ? MaxTime : Solver::get_dbl_par( par ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// the string parameters of FlatZincCSPSolver, on top of those of Solver

 enum str_par_type_FZCSP {
  strFlatZincSolver = strLastAlgPar ,  ///< the executable of the backend
                               /**< The executable of the FlatZinc backend
				* (i.e., "minizinc" or a path), looked for
				* on the PATH; empty (the default) makes
				* compute() throw. */
  strLastAlgParFZCSP           ///< first new string parameter of derived
                               ///< classes
  };

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// sets the string parameters, strFlatZincSolver included

 void set_par( idx_type par , std::string && value ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the number of string parameters

 [[nodiscard]] idx_type get_num_str_par( void ) const override {
  return( idx_type( strLastAlgParFZCSP ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the default of the string parameters

 [[nodiscard]] const std::string & get_dflt_str_par( idx_type par )
  const override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the string parameters

 [[nodiscard]] const std::string & get_str_par( idx_type par )
  const override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the index of the string parameter with the given name

 [[nodiscard]] idx_type str_par_str2idx( const std::string & name )
  const override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the name of the string parameter with the given index

 [[nodiscard]] const std::string & str_par_idx2str( idx_type idx )
  const override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// the vector-of-string parameters, on top of those of Solver

 enum vstr_par_type_FZCSP {
  vstrFlatZincArgs = vstrLastAlgPar ,  ///< the arguments of the backend
                               /**< The arguments passed to the executable of
				* strFlatZincSolver, one per entry (e.g.,
				* [ "--solver" , "org.gecode.gecode" ]); empty by
				* default. */
  vstrLastAlgParFZCSP          ///< first new vector-of-string parameter of
                               ///< derived classes
  };

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// sets the vector-of-string parameters, vstrFlatZincArgs included

 void set_par( idx_type par , std::vector< std::string > && value ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the number of vector-of-string parameters

 [[nodiscard]] idx_type get_num_vstr_par( void ) const override {
  return( idx_type( vstrLastAlgParFZCSP ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the default of the vector-of-string parameters

 [[nodiscard]] const std::vector< std::string > &
  get_dflt_vstr_par( idx_type par ) const override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the vector-of-string parameters

 [[nodiscard]] const std::vector< std::string > &
  get_vstr_par( idx_type par ) const override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the index of the vector-of-string parameter with the given name

 [[nodiscard]] idx_type vstr_par_str2idx( const std::string & name )
  const override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the name of the vector-of-string parameter with the given index

 [[nodiscard]] const std::string & vstr_par_idx2str( idx_type idx )
  const override;

/*--------------------- METHODS FOR SOLVING THE MODEL ----------------------*/
 /// solves the CSPBlock by running the backend on its FlatZinc
 /** Writes the CSPBlock in FlatZinc, runs the backend on it and reads the
  * solution back; the returned status is described in the comments to the
  * class. */

 int compute( bool changedvars = true ) override;

/*---------------------- METHODS FOR READING RESULTS -----------------------*/
 /// the lower bound: +INF after kInfeasible, the value of the solution if
 /// complete, -INF otherwise

 [[nodiscard]] OFValue get_lb( void ) override {
  if( f_status == kInfeasible )
   return( Inf< OFValue >() );
  return( f_complete && f_has_sol ? OFValue( f_lb ) : -Inf< OFValue >() );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// the value of the solution found, +INF if none

 [[nodiscard]] OFValue get_ub( void ) override {
  return( f_has_sol ? OFValue( f_value ) : Inf< OFValue >() );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// true if the last compute() has found a solution

 [[nodiscard]] bool has_var_solution( void ) override { return( f_has_sol ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// writes the solution into the abstract ColVariable of the CSPBlock
 /** Writes the solution found into the abstract representation of the
  * CSPBlock [see CSPBlock::set_abstract_solution()], i.e., its integer
  * ColVariable, its indicators and those of its sub-Block, if it has been
  * generated, and does nothing otherwise, the solution being read by
  * get_solution(); throws if there is no solution [see
  * has_var_solution()]. */

 void get_var_solution( Configuration * solc = nullptr ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// the solution found, one value per variable, empty if none

 [[nodiscard]] const std::vector< int > & get_solution( void ) const {
  return( v_sol );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// true if the executable of strFlatZincSolver is installed
 /** Returns true if strFlatZincSolver is not empty and is found and
  * executable, on the PATH if it has no directory and as a path otherwise;
  * a test checks it to skip a backend that is not installed. */

 [[nodiscard]] bool driver_found( void ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// true if the backend of strFlatZincSolver is installed
 /** Returns true if driver_found() and if the solver that vstrFlatZincArgs
  * asks for by "--solver <tag>", if any, is among those that the driver
  * lists with "--solvers" (by either name of CP-SAT [see backend_args()]);
  * a test checks it to fail when the driver is there and the solver is not.
  * compute() looks only for the executable, since the driver reports a
  * missing solver itself. */

 [[nodiscard]] bool backend_found( void ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// the arguments passed to the backend
 /** Returns vstrFlatZincArgs, with the solver that "--solver <tag>" asks
  * for, if it is "cp-sat" or "com.google.ortools.sat", replaced by the
  * other name when the driver lists only that one with "--solvers", as the
  * CP-SAT of the bundle of MiniZinc changed its name in MiniZinc 2.8.6; the
  * list is read once per executable. */

 [[nodiscard]] std::vector< std::string > backend_args( void ) const;

/*---------------------- PROTECTED PART OF THE CLASS -----------------------*/

 protected:

/*--------------------------- PROTECTED METHODS ----------------------------*/
 /// reads the Modification of the queue, marking the cached solution stale
 /** Drains the Modification queue [see add_Modification()]: since the backend
  * has no incremental interface [see the class], any Modification sets
  * f_reload, so that the next compute() rewrites the FlatZinc and runs the
  * backend again. */

 void process_outstanding_Modification( void );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// the FlatZinc of the CSPBlock, every variable an output_var, the
 /// inactive constraints left out

 [[nodiscard]] std::string flatzinc( void ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// runs the backend on the file \p fzn, its output into \p out
 /** Runs the command of strFlatZincSolver on the FlatZinc file \p fzn, the
  * standard output of the process collected into \p out; returns 0 if the
  * process ended by itself, 1 if it was terminated because the time limit
  * dblMaxTime was reached, and -1 if it could not be run. */

 int run_backend( const std::string & fzn , std::string & out ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// reads the FlatZinc output \p out into the solution, returning the status
 /** Reads the values of the variables from the FlatZinc output \p out, the
  * last complete assignment, into v_sol, setting f_has_sol, f_complete and
  * f_value; returns kOK if a complete solution is there, kInfeasible if \p
  * out reports unsatisfiability, and kError otherwise [see the class]. */

 int parse_output( const std::string & out );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// the factor the costs are multiplied by before being rounded
 /** Returns the factor \f$ s \f$ the costs of the values are multiplied by,
  * and then rounded to integers, when flatzinc() writes them as the
  * objective. With \f$ M = \sum_i \max_d | c_{i,d} | \f$, the sum over the
  * variables of their largest absolute cost, which bounds the objective,
  * \f$ s = 1 \f$ if the costs are integers and \f$ M \leq 2^{30} \f$ (the
  * width of the integers of the backends), otherwise
  * \f$ s = \min\{ 10^6 , 2^{30} / M \} \f$ (and \f$ s = 1 \f$ if
  * \f$ M = 0 \f$), so that the scaled objective fits in 30 bits and keeps
  * at most 6 decimal digits of the costs [see the class]. */

 [[nodiscard]] double cost_scale( void ) const;

/*---------------------------- PROTECTED FIELDS ----------------------------*/

 CSPBlock * f_csp = nullptr;   ///< the CSPBlock being solved

 std::string FlatZincSolver;   ///< the parameter strFlatZincSolver

 std::vector< std::string > FlatZincArgs;  ///< the parameter vstrFlatZincArgs

 mutable std::filesystem::path f_listed_by;  ///< the driver of f_listed

 mutable std::string f_listed;  ///< what f_listed_by lists with "--solvers"

 double MaxTime = Inf< double >();  ///< the time limit of compute() (s)

 bool f_reload = true;         ///< if the model has to be rewritten and solved

 int f_status = kUnEval;       ///< status of the last compute()

 std::vector< int > v_sol;     ///< the solution, one value per variable

 bool f_has_sol = false;       ///< if the last compute() found a solution

 bool f_complete = false;      ///< if the backend ended the search

 double f_value = Inf< double >();  ///< the objective value of the solution

 double f_lb = - Inf< double >();  ///< the lower bound it gives if optimal

/*----------------------- PRIVATE PART OF THE CLASS ------------------------*/

 private:

/*---------------------------- PRIVATE METHODS -----------------------------*/

 SMSpp_insert_in_factory_h;  // insert FlatZincCSPSolver in the Solver factory

/*--------------------------------------------------------------------------*/

 };  // end( class( FlatZincCSPSolver ) )

/** @} end( group( FlatZincCSPSolver_CLASSES ) ) */

/*--------------------------------------------------------------------------*/

 }  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/

#endif  /* FlatZincCSPSolver.h included */

/*--------------------------------------------------------------------------*/
/*--------------------- End File FlatZincCSPSolver.h -----------------------*/
/*--------------------------------------------------------------------------*/
