/*--------------------------------------------------------------------------*/
/*---------------------------- File CSPBlock.h -----------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file for the *concrete* class CSPBlock, which implements the
 * Block concept [see Block.h] for the constraint satisfaction problems of
 * constraint programming (CP), i.e., finding values of a set of variables,
 * each with a finite set of integer values, satisfying a set of constraints
 * of a catalogue, and for their weighted version, where some constraints
 * are soft and the values have costs. Also the Modification and the Change
 * classes of the CSPBlock are here.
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

#ifndef __CSPBlock
 #define __CSPBlock
                      /* self-identification: #endif at the end of the file */

/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include <list>
#include <span>
#include <string>
#include <tuple>
#include <vector>

#include "Block.h"
#include "Change.h"
#include "CSPGlobalConstraints.h"
#include "FRealObjective.h"
#include "FRowConstraint.h"
#include "Objective.h"
#include "OneVarConstraint.h"

/*--------------------------------------------------------------------------*/
/*------------------------------ NAMESPACE ---------------------------------*/
/*--------------------------------------------------------------------------*/

/// namespace for the Structured Modeling System++ (SMS++)
namespace SMSpp_di_unipi_it
{
/*--------------------------------------------------------------------------*/
/*-------------------------------- CLASSES ---------------------------------*/
/*--------------------------------------------------------------------------*/
/** @defgroup CSPBlock_CLASSES Classes in CSPBlock.h
 *  @{ */

/*--------------------------------------------------------------------------*/
/*----------------------------- CLASS CSPBlock -----------------------------*/
/*--------------------------------------------------------------------------*/
/// implementation of the Block concept for constraint programming (CP)
/** The CSPBlock class implements the Block concept [see Block.h] for the
 * constraint satisfaction problems of constraint programming (CP): given n
 * variables v_0, ..., v_{n - 1}, each with a finite set of integer values,
 * and m constraints of the catalogue below, find a value of each variable
 * satisfying all the constraints.
 *
 * Each variable v has a *universe* U_v, the sorted set of the values it may
 * ever take, and a *current domain* D_v, the subset of U_v it may take now:
 * keeping both makes every later restriction of a domain (e.g., by a
 * branching) a change of D_v, with the indices of the values unchanged. The
 * values of all the universes are stored one variable after the other, so
 * that each value of each variable has a *slot*, its position there [see
 * value_index()], to which the current domain and the costs are aligned.
 *
 * Each constraint has a kind [see constraint_kind], a *scope*, i.e., the
 * indices of the variables it is on (a variable may appear more than once),
 * and integer *parameters*, whose meaning depends on the kind:
 *
 * - kExtension, the (positive) table: the parameters are tuples of as many
 *   values as the scope, one after the other, and the values of the scope
 *   must be one of them; the scope cannot be empty;
 *
 * - kConflicts, the negative table: as kExtension, but the values of the
 *   scope must be none of the tuples;
 *
 * - kLinear: with k variables in the scope, the parameters are k
 *   coefficients a_i, then an operator op [see linear_op], and then a
 *   right-hand side b, and \f$\sum_i a_i v_i \; op \; b\f$ must hold (with
 *   an empty scope, 0 op b);
 *
 * - kAllDifferent: no parameters, the variables of the scope must take
 *   pairwise different values;
 *
 * - kElement: the scope is ( i , z , x_0 , ... , x_{k - 1} ), with k at
 *   least 1, and the parameter is an offset o: \f$o \leq i < o + k\f$ and
 *   \f$x_{i - o} = z\f$ must hold;
 *
 * - kCumulative: the scope holds the start times s_0, ..., s_{k - 1} of k
 *   tasks, and the parameters are their durations d_0, ..., d_{k - 1}, their
 *   resource usages r_0, ..., r_{k - 1}, all non-negative, and the capacity
 *   b: at every time t, the sum of the r_j of the tasks with
 *   \f$s_j \leq t < s_j + d_j\f$ must be at most b.
 *
 * The scopes and the parameters of all the constraints are stored one
 * constraint after the other [see RaggedArray].
 *
 * Each constraint has a weight: one of infinite weight is *hard*, i.e., it
 * must be satisfied, while one of finite (non-negative) weight is *soft*,
 * i.e., it may be violated at the cost of its weight. A constraint may also
 * be *inactive*, in which case it is as if it were not there; it is not
 * removed, so that the indices of the others do not change. Each value d
 * of each variable v may have a *cost* c_{v,d}, of any sign, paid if v takes
 * d: this covers a linear objective \f$\sum_v c_v v\f$ as well as the unary
 * cost functions of the weighted CSP, and is where the Lagrangian terms of
 * a decomposition land. The problem is then to find values of the variables
 * in their current domains satisfying all the active hard constraints and
 * minimizing the costs of the values taken plus the weights of the active
 * soft constraints violated. A non-linear objective (e.g., a makespan) is
 * an auxiliary variable, with its constraints, and costs on its values.
 *
 * All this is the "physical representation" of the CSPBlock, together with
 * the groups the variables may be dealt out to [see set_variable_groups()],
 * which are what a structure of the CSPBlock is to be made of. Its
 * solutions are vectors of values, one per variable, which
 * is_feasible( std::span< const int > ) and get_objective_value() check
 * against the physical representation.
 *
 * The "abstract representation" [see generate_abstract_variables() and
 * generate_abstract_constraints()] is one integer ColVariable per variable,
 * a box OneVarConstraint per variable holding the min and the max of its
 * current domain, and one Constraint per constraint of the catalogue,
 * relaxed unless the constraint is active and hard: an FRowConstraint for
 * a linear one with the kLE or the kEQ operator, a :CSPConstraint [see
 * CSPGlobalConstraints.h] for the others. The costs of the values are in
 * it only with the *indicators* [see generate_abstract_variables()]: a
 * binary ColVariable \f$y_s\f$ per slot s, i.e., per value \f$d_s\f$ of
 * the universe of a variable v, the rows \f$\sum_{s \in v} y_s = 1\f$ and
 * \f$x_v = \sum_{s \in v} d_s y_s\f$, and the Objective
 * \f$\min \sum_s c_s y_s\f$; otherwise the CSPBlock has no abstract
 * Objective. With the indicators, a soft constraint \f$T_k\f$ of weight
 * \f$w_k\f$ has also a binary ColVariable \f$b_k\f$, the half
 * reification \f$b_k = 1 \Rightarrow T_k\f$ [see HalfReifiedConstraint]
 * and the term \f$w_k (1 - b_k)\f$ of the Objective, which is
 * \f[
 *   \min \sum_s c_s y_s + \sum_{k \in S} w_k (1 - b_k) \;,
 * \f]
 * S being the active soft constraints; the abstract Constraint of
 * \f$T_k\f$ is enforced if it is active and hard, the half reification
 * if it is active and soft, each being relaxed otherwise, and the
 * coefficient of \f$b_k\f$ is \f$-w_k\f$ if it is active and soft, 0
 * otherwise, the constant of the Objective being the sum of these
 * \f$w_k\f$. A constraint that has a \f$b_k\f$ keeps it whatever happens
 * to its weight and its activity, which change the coefficient and the
 * relaxations only.
 *
 * The current domains are the source of truth, and the box, the fixings of
 * the ColVariable and of the indicators are their *view*, which hides
 * values of a domain \f$B_v \supseteq D_v\f$ beneath it. The invariant,
 * which every method keeps when it returns (and asserts in a debug build),
 * is that \f$D_v\f$ is what the view leaves of \f$B_v\f$: with
 * \f$l_v \leq x_v \leq u_v\f$ the box of v,
 * \f[
 *   D_v = \{\, d_s \in B_v : l_v \leq d_s \leq u_v ,\;
 *           y_s \text{ not fixed to } 0 \,\} \;,
 * \f]
 * intersected with \f$\{ d \}\f$ if \f$x_v\f$ is fixed to d or the
 * indicator of d is fixed to 1. A change of the view made by someone else,
 * such as the AbstractChange of a branching, is brought into the domain
 * from the state alone [see add_Modification()], so that its undo gives
 * back the domain of before; a change of the domains makes the new domain
 * \f$B_v\f$ and writes the view so as to let it through [see
 * chg_domains()], and the undo of a CSPBlockChange writes back the whole
 * state of before [see CSPBlockChange::apply()]. Hence changes of both
 * kinds undone in the reverse order give back the domains, the boxes and
 * the fixings of before, while undos in another order give back a domain
 * that is what the view leaves of the domain beneath it, though not in
 * general that of before. The view lets through the domain and nothing
 * else, with the indicators, as long as only the CSPBlock unfixes the
 * indicators it has fixed to 0: an unfixing of one of them, or a fixing to
 * 1, made by someone else (forward, not as the undo of a fixing of its
 * own), or an undo out of order, can leave the view looser than the
 * domain, which stays right. Without the indicators a hole of a domain has no
 * view, the box covering it, and a soft constraint is never enforced in
 * the abstract representation, which has no Objective.
 *
 * The variables may be dealt out to groups [see set_variable_groups()],
 * which are what the structure of the CSPBlock is made of [see
 * set_structure()]: one sub-CSPBlock per group and, in the father, the rows
 * that tie them, which a Lagrangian decomposition dualizes. The physical
 * representation of the father is still the whole instance, so that a
 * Solver of constraint programming reads it as it is.
 *
 * A CSPBlock can be load()-ed from a subset of the FlatZinc format, and
 * deserialize()-d and serialize()-d out of and into a netCDF group [see
 * serialize()]. FlatZinc is chosen as the text format because it is what
 * MiniZinc produces for a solver once it has flattened a model, keeping
 * native the global constraints the solver declares, and because it is read
 * one statement at a time with no further library, whereas XCSP3 is XML. */

class CSPBlock : public Block
{
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/

 public:

/*------------------------------ PUBLIC TYPES ------------------------------*/

 using v_int = std::vector< int >;        ///< a vector of int

 using v_v_int = std::vector< v_int >;    ///< a vector of vectors of int

 using v_dbl = std::vector< double >;     ///< a vector of double

 using c_v_dbl = const v_dbl;             ///< a const vector of double

 using v_flag = std::vector< unsigned char >;  ///< a vector of 0/1 flags

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// rows of ints of different length, one after the other
 /** Rows of int of different length, stored as a single vector of the
  * entries of all of them, one row after the other, and the index where
  * each one starts in it, which takes a fraction of the memory of a
  * std::vector per row; the i-th row is a std::span of its entries. This
  * holds the universes of the variables, the scopes and the parameters of
  * the constraints. */

 class RaggedArray {
  public:
  /// a row: the span of its entries
  using value_type = std::span< const int >;

  /// returns the number of rows
  [[nodiscard]] std::size_t size( void ) const {
   return( v_start.size() - 1 );
   }

  /// returns true if there is no row
  [[nodiscard]] bool empty( void ) const { return( size() == 0 ); }

  /// returns the i-th row, the span of its entries
  [[nodiscard]] value_type operator[]( std::size_t i ) const {
   return( value_type( v_val.data() + v_start[ i ] ,
		       v_start[ i + 1 ] - v_start[ i ] ) );
   }

  /// returns true if the rows are the same, in the same order
  [[nodiscard]] bool operator==( const RaggedArray & o ) const {
   return( ( v_val == o.v_val ) && ( v_start == o.v_start ) );
   }

  /// returns the entries of all the rows, one row after the other
  [[nodiscard]] const v_int & values( void ) const { return( v_val ); }

  /// returns where each row starts in values(), and then its size
  [[nodiscard]] const std::vector< std::size_t > & starts( void ) const {
   return( v_start );
   }

  /// adds a row after the existing ones
  void push_back( std::span< const int > r ) {
   v_val.insert( v_val.end() , r.begin() , r.end() );
   v_start.push_back( v_val.size() );
   }

  /// replaces the rows with those given by their entries and starts
  /** Replaces the rows with those whose entries are \p val and where the
   * i-th starts at \p start[ i ], \p start having one more element than
   * the rows, the last being the size of \p val; an exception is thrown if
   * \p start is not so. */
  void assign( v_int && val , std::vector< std::size_t > && start );

  /// removes all the rows, and frees their memory
  void clear( void ) {
   v_int().swap( v_val );
   std::vector< std::size_t >( 1 , 0 ).swap( v_start );
   }

  private:
  v_int v_val;                                ///< the entries
  std::vector< std::size_t > v_start = { 0 }; ///< where each row starts
  };

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// the kinds of the constraints [see the class]

 enum constraint_kind {
  kExtension = 0 ,  ///< positive table
  kConflicts ,      ///< negative table
  kLinear ,         ///< linear (in)equality
  kAllDifferent ,   ///< all different
  kElement ,        ///< x_{i - o} = z
  kCumulative ,     ///< tasks sharing a resource of given capacity
  kNumberKinds      ///< the number of kinds
  };

 /// the operators of a kLinear constraint

 enum linear_op {
  kLE = 0 ,  ///< \f$\sum_i a_i v_i \leq b\f$
  kEQ ,      ///< \f$\sum_i a_i v_i = b\f$
  kNE        ///< \f$\sum_i a_i v_i \neq b\f$
  };

 /// the structures the CSPBlock can be given out of its groups
 /** The structures the CSPBlock can be given out of the groups of its
  * variables [see set_structure()], numbered as those of SATBlock; the
  * relaxation of SATBlock, whose linking constraints are rows of the
  * father, has no counterpart here, a global constraint not being a row. */

 enum structure_type {
  kNoStructure = 0 ,   ///< no sub-Block, the default
  kDecomposition = 2   ///< copies of the shared variables, tied in the father
  };

/*------------------------------ CONSTRUCTOR -------------------------------*/
 /// constructor of CSPBlock, taking a pointer to the father Block
 /** Constructor of CSPBlock. It accepts a pointer to the father Block
  * (defaulting to nullptr, both because the root Block has no father and so
  * that this can also be used as the void constructor required by the Block
  * factory). The CSPBlock is empty: no variable and no constraint. */

 explicit CSPBlock( Block * father = nullptr ) : Block( father ) {}

/*------------------------------- DESTRUCTOR -------------------------------*/
 /// destructor of CSPBlock

 ~CSPBlock() override { guts_of_destructor(); }

/*------------------------- OTHER INITIALIZATIONS --------------------------*/
 /// loads the CSPBlock out of the given universes and constraints
 /** Loads the CSPBlock out of the universes of the variables in \p
  * universes, one per variable, and of the constraints whose kinds,
  * scopes and parameters are in \p kinds, \p scopes and \p params, with
  * the weights in \p weights, replacing whatever the CSPBlock held. The
  * values of a universe are sorted, repeated ones being kept once, and a
  * universe cannot be empty; the current domains are the universes, the
  * costs are 0 and all the constraints are active. If \p weights is empty
  * all the constraints are hard, otherwise it must have one weight per
  * constraint, +INF for a hard one and a finite non-negative value for a
  * soft one. An exception is thrown, and nothing changes, if anything is
  * wrong [see the class]. */

 void load( v_v_int && universes , v_int && kinds , v_v_int && scopes ,
	    v_v_int && params , v_dbl && weights = {} );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// loads the CSPBlock out of an istream in the FlatZinc format
 /** Loads the CSPBlock out of an istream in a subset of the FlatZinc
  * format, \p frmt being 'F' or 0. The statements read are the parameter
  * declarations of int and arrays of int, the declarations of the
  * variables of int (with a range or a set of values) and bool (the
  * values 0 and 1) type and of the arrays of them, the constraints below
  * and the solve item; the predicate declarations are skipped, and anything
  * else (e.g., a variable of type int with no range) throws exception. A
  * variable declared equal to another is the same variable, one declared
  * equal to a value has that value only in its current domain; a value in
  * an array of variables, where a variable is expected, is a variable of
  * that value only, made once per value.
  *
  * The constraints are int_lin_le, int_lin_eq and int_lin_ne (kLinear);
  * int_le, int_lt, int_eq, int_ne, int_ge, int_gt and bool2int (kLinear
  * over two variables); fzn_all_different_int and all_different_int
  * (kAllDifferent); array_var_int_element (kElement of offset 1);
  * array_int_element and set_in (kExtension over the index and the value,
  * and over the variable); fzn_table_int and table_int (kExtension); and
  * fzn_cumulative and cumulative, with durations, usages and capacity that
  * are parameters (kCumulative). Moreover, three constraints are read that
  * are not in FlatZinc but are what print() writes: csp_table_int_neg( x ,
  * t ) (kConflicts), csp_element_offset( i , o , x , z ) (kElement of
  * offset o) and csp_lin_le/csp_lin_eq/csp_lin_ne, as the int_lin_* ones.
  *
  * The solve item "minimize v" ("maximize v") gives each value d of the
  * variable v the cost d (- d). The following annotations, which print()
  * writes, are also read: universe( S ) on a variable, its universe being
  * the set S and its current domain the declared one; cost( [ c ... ] ) on
  * a variable, the costs of the values of its universe; group( g ) on a
  * variable, its group [see set_variable_groups()]; weight( w ) on a
  * constraint, which is soft with weight w; and inactive on a constraint.
  * The annotations of the solve item are the search of the CSPBlock [see
  * set_search()], with the variables and the parameters they name replaced
  * by those of the CSPBlock and bool_search by int_search, the variables
  * of bool type being variables of int type of values 0 and 1. The other
  * annotations are skipped. */

 void load( std::istream & input , char frmt = 0 ) override;

 using Block::load;  ///< the load() from a file name

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// extends Block::deserialize( netCDF::NcGroup )
 /** Extends Block::deserialize( netCDF::NcGroup ) to the format of
  * CSPBlock [see serialize()]. */

 void deserialize( const netCDF::NcGroup & group ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// sets the groups of the variables, part of the physical representation
 /** Sets the group of each variable, \p groups having one non-negative
  * entry per variable, or none to say that there are no groups; the groups
  * are numbered from 0 to the largest entry, and a group may be empty. The
  * groups are what set_structure() builds the sub-Block out of, hence they
  * can only be changed as long as the CSPBlock has no structure. */

 void set_variable_groups( v_int && groups );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// sets the structure of the CSPBlock out of the groups of its variables
 /** Sets the structure of the CSPBlock, given by the int value of \p strc if
  * it is a SimpleConfiguration< int >, or, if \p strc is nullptr, of the
  * f_structure_Configuration of the BlockConfig; if neither is there, the
  * structure is left as it is. The values are those of structure_type, and
  * kDecomposition needs the groups of the variables [see
  * set_variable_groups()]. With kDecomposition there
  * is one sub-CSPBlock per group, holding the variables of the group, with
  * their current domains and their costs, and the constraints whose scope
  * is in the group, with their weights and activity (the weight of a soft
  * one being thus in the Objective of its sub-Block); a constraint whose
  * scope is in more than one group goes to the group having most of its
  * variables, the one of the first such variable of the scope in a tie,
  * whose sub-Block gets a copy of each variable of another group in it,
  * with the same universe and current domain and costs 0. The sub-Block
  * have the indicators [see generate_abstract_variables()], and the rows of
  * the father are \f$y'_s - y_s = 0\f$ for each copy and each value of its
  * universe, y' being the indicator of the copy and y that of the original.
  * A Lagrangian relaxation of these is the Lagrangian decomposition, whose
  * bound is the optimum over the intersection of the convex hulls of the
  * sub-Block. The father has no Variable and an Objective with no terms.
  *
  * Since a sub-Block is chosen by the scope order in a tie, the order is a
  * way to say which group a constraint belongs to: a table whose first
  * variable is in a group goes to that group whenever no other group has
  * more variables of its scope.
  *
  * The structure can be changed as long as the abstract representation has
  * not been generated, the sub-Block being thrown away and built anew; after
  * that it throws exception. Asking for the structure that the CSPBlock has
  * already changes nothing, so that the sub-Block keep their data (e.g., a
  * copy given the BlockConfig of its original [see get_R3_Block()]). With a
  * structure, the costs of the values can be changed [see chg_costs()],
  * which is brought into the sub-Block, while the other changes of the
  * physical representation throw exception. */

 void set_structure( Configuration * strc = nullptr ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// sets the search of the CSPBlock, part of the physical representation
 /** Sets the search of the CSPBlock: the annotations of the solve item of
  * FlatZinc, separated by " :: " and written over the variables x0, x1,
  * ... of print(), e.g., "int_search([x0,x1,x2],input_order,indomain_min,
  * complete)"; an empty \p search says that there is none. The search is
  * not checked, and it does not change the problem: it is how a backend of
  * constraint programming is asked to explore it, and print() writes it in
  * the solve item [see FlatZincCSPSolver]. Hence, no Modification is
  * issued, and a Solver that has already solved the CSPBlock does not
  * solve it again because its search has changed. */

 void set_search( std::string && search ) { f_search = std::move( search ); }

/*--------------------- Methods for handling Variable ----------------------*/
 /// builds the abstract Variable: one integer ColVariable per variable
 /** Builds the abstract representation of the variables [see
  * generate_abstract_constraints() for the constraints], one integer
  * ColVariable per variable of the CSPBlock, and registers them with
  * add_static_variable() as the group "x". Each ColVariable is made integer;
  * its numeric bounds, i.e., the min and the max of its current domain, are
  * a box OneVarConstraint built by generate_abstract_constraints(), since a
  * ColVariable carries only sign and unit bounds in its type, not an
  * arbitrary min..max [see ColVariable.h]. With \p stvv (or, if it is
  * nullptr, the f_static_variables_Configuration of the BlockConfig, if
  * any) a SimpleConfiguration< int > of value 1, the indicators are built
  * too, one binary ColVariable per slot in the static group "y" [see the
  * class], and one binary ColVariable \f$b_k\f$ per soft constraint, in the
  * static group "b", those of the constraints that turn soft later on (or
  * that are added soft) joining the dynamic group "b+"; the sub-Block of
  * a structure always have them, and a CSPBlock with a structure has no
  * Variable of its own, all of them being in the sub-Block. The method
  * guards against being called twice, as the Block protocol asks. */

 void generate_abstract_variables( Configuration * stvv = nullptr ) override;

/*-------------------- Methods for handling Constraint ---------------------*/
 /// builds the abstract Constraint: the bounds and one per active hard one
 /** Builds the abstract representation of the constraints, calling
  * generate_abstract_variables() first if it has not been called. It builds
  * (i) a box OneVarConstraint per variable, holding the min..max of its
  * current domain, and (ii) one abstract Constraint per constraint of the
  * physical catalogue, relaxed unless it is active and hard: a kLinear with
  * the kLE or the kEQ operator is an FRowConstraint over a LinearFunction,
  * the globals and a kLinear with the kNE operator are the module-local
  * :CSPConstraint [see CSPGlobalConstraints.h], each reusing is_satisfied()
  * as its verifier. Each constraint having a \f$b_k\f$ [see
  * generate_abstract_variables()] has also its HalfReifiedConstraint, in the
  * static group "half", relaxed unless it is active and soft. The
  * constraints added later on [see add_constraints()] have theirs in the
  * dynamic groups "lin+", "ne+", "alldiff+", "table+", "element+",
  * "cumulative+" and "half+", by kind, where the dynamic ones have no
  * linear relaxation. With the indicators, the rows \f$\sum_{s \in
  * v} y_s = 1\f$ and \f$x_v - \sum_{s \in v} d_s y_s = 0\f$ of each
  * variable v are the static groups "onehot" and "channel". With a
  * structure, the sub-Block generate theirs and the father has the rows that
  * tie them [see set_structure()], the static group "linking". */

 void generate_abstract_constraints( Configuration * stcc = nullptr )
  override;

/*--------------------- Methods for handling Objective ---------------------*/
 /// builds the abstract Objective, if the CSPBlock has the indicators
 /** Without the indicators [see generate_abstract_variables()] this does
  * nothing, the costs of the values and the weights of the soft constraints
  * being only in the physical representation [see get_objective_value()].
  * With them, it builds the FRealObjective \f$\min \sum_s c_s y_s +
  * \sum_{k \in S} w_k (1 - b_k)\f$ of the class, the s-th term being the
  * indicator of the s-th slot and the terms of the \f$b_k\f$ coming after
  * those of all the slots, in the order of the groups "b" and "b+" (that
  * of a copy as that of its original); a change of a weight or of an
  * activity changes their coefficients and the constant [see chg_weights()
  * and chg_active()], and a soft constraint added later on [see
  * add_constraints()] adds its term. With a structure the
  * terms are those of the sub-Block, and the Objective of the father has
  * none. */

 void generate_objective( Configuration * objc = nullptr ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the abstract integer ColVariable, one per variable
 /** Returns the integer ColVariable of the abstract representation, one per
  * variable of the CSPBlock, which generate_abstract_variables() builds; it
  * is empty until then. It is not const, so that a Solver, or a test, can set
  * their values before checking the abstract representation [see
  * is_feasible( bool )]. */

 [[nodiscard]] std::vector< ColVariable > & get_abstract_variables( void ) {
  return( v_var );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the indicators, one binary ColVariable per slot
 /** Returns the indicators of the abstract representation, one per slot
  * [see generate_abstract_variables()]; it is empty if there are none, and
  * always for a CSPBlock with a structure, whose indicators are those of the
  * sub-Block [see indicator()]. */

 [[nodiscard]] std::vector< ColVariable > & get_indicators( void ) {
  return( v_y );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the ColVariable of the i-th variable, wherever it is
 /** Returns the integer ColVariable of the i-th variable, the one of the
  * CSPBlock without a structure and the one of the sub-Block of its group
  * with a structure [see set_structure()]; an exception is thrown if the
  * abstract Variable have not been generated. */

 [[nodiscard]] ColVariable & var( Index i );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the indicator of the s-th slot, wherever it is
 /** As var(), for the indicator of the s-th slot; an exception is thrown if
  * there are no indicators. */

 [[nodiscard]] ColVariable & indicator( Index s );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the binary ColVariable b_k of the k-th constraint, if any
 /** Returns the binary ColVariable \f$b_k\f$ of the k-th constraint [see
  * the class], nullptr if it has none (e.g., it has always been hard, or
  * there are no indicators, or the CSPBlock has a structure, its
  * \f$b_k\f$ being then in a sub-Block). */

 [[nodiscard]] ColVariable * get_soft_indicator( Index k ) const {
  return( k < v_bk.size() ? v_bk[ k ] : nullptr );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the HalfReifiedConstraint of the k-th constraint, if any
 /** Returns the HalfReifiedConstraint \f$b_k = 1 \Rightarrow T_k\f$ of the
  * k-th constraint [see the class], nullptr if it has none. */

 [[nodiscard]] HalfReifiedConstraint * get_half_reification( Index k )
  const { return( k < v_hk.size() ? v_hk[ k ] : nullptr ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// writes the values in \p a into the abstract Variable
 /** Writes the values in \p a, one per variable, into the abstract
  * representation: the ColVariable of each variable takes its value, and,
  * with the indicators, the indicator of a slot is 1 if its value is the
  * one of its variable and 0 otherwise, and \f$b_k\f$ is 1 if the k-th
  * constraint is satisfied and 0 otherwise. With a structure the values go to
  * the sub-Block, a copy taking the value of its original. Nothing is done
  * if the abstract Variable have not been generated; an exception is thrown
  * if \p a does not have one value per variable. This is what a Solver
  * that reads the physical representation calls to give its solution. */

 void set_abstract_solution( std::span< const int > a );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the rows of the father that tie the sub-Block
 /** Returns the rows of the father that tie the sub-Block of a structure
  * [see set_structure()], one per copy and value of its universe, in the
  * order of the copies; it is empty without a structure or until
  * generate_abstract_constraints() is called. */

 [[nodiscard]] const std::vector< FRowConstraint > &
  get_linking_constraints( void ) const { return( v_link_c ); }

/*------------------ Methods for reading the data of the CSPBlock ----------*/
 /// the sense of the objective, which is minimization

 [[nodiscard]] int get_objective_sense( void ) const override {
  return( Objective::eMin );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the structure of the CSPBlock, a structure_type value

 [[nodiscard]] int get_structure_type( void ) const { return( f_structure ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the copies of a structure: group, original, index in the group
 /** Returns the copies of the structure [see set_structure()], each as the
  * group whose sub-Block has it, the original variable and the index of the
  * copy among the variables of that sub-Block; it is empty without a
  * structure. */

 [[nodiscard]] const std::vector< std::tuple< Index , Index , Index > > &
  get_copies( void ) const { return( v_copies ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the number of variables

 [[nodiscard]] unsigned int get_number_variables( void ) const {
  return( v_universe.size() );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the number of values of all the universes, i.e., of slots

 [[nodiscard]] unsigned int get_number_values( void ) const {
  return( v_universe.values().size() );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the number of constraints, the inactive ones included

 [[nodiscard]] unsigned int get_number_constraints( void ) const {
  return( v_kind.size() );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the universes of the variables, sorted

 [[nodiscard]] const RaggedArray & get_universes( void ) const {
  return( v_universe );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the universe of the i-th variable, sorted

 [[nodiscard]] std::span< const int > get_universe( Index i ) const {
  return( v_universe[ i ] );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the slot of the value d of the i-th variable
 /** Returns the slot of the value d of the i-th variable, i.e., its position
  * in get_universes().values(), or Inf< Index >() if d is not in its
  * universe. */

 [[nodiscard]] Index value_index( Index i , int d ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the current domains: 1 for each slot whose value is there

 [[nodiscard]] const v_flag & get_domain_mask( void ) const {
  return( v_domain );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the current domain of the i-th variable, sorted

 [[nodiscard]] v_int get_domain( Index i ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns true if d is in the current domain of the i-th variable

 [[nodiscard]] bool in_domain( Index i , int d ) const {
  const auto s = value_index( i , d );
  return( ( s != Inf< Index >() ) && v_domain[ s ] );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the costs of the values, one per slot

 [[nodiscard]] c_v_dbl & get_costs( void ) const { return( v_costs ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns true if some value has a nonzero cost

 [[nodiscard]] bool has_costs( void ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the kinds of the constraints, constraint_kind values

 [[nodiscard]] const v_int & get_kinds( void ) const { return( v_kind ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the scopes of the constraints

 [[nodiscard]] const RaggedArray & get_scopes( void ) const {
  return( v_scope );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the parameters of the constraints

 [[nodiscard]] const RaggedArray & get_parameters( void ) const {
  return( v_param );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the weights of the constraints, +INF for the hard ones

 [[nodiscard]] c_v_dbl & get_weights( void ) const { return( v_weights ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns true if the k-th constraint is hard

 [[nodiscard]] bool is_hard( Index k ) const {
  return( v_weights[ k ] == Inf< double >() );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns true if all the constraints are hard

 [[nodiscard]] bool all_hard( void ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns true if some soft constraint is active

 [[nodiscard]] bool has_soft( void ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns 1 for each active constraint and 0 for each inactive one

 [[nodiscard]] const v_flag & get_active( void ) const { return( v_active ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns true if the k-th constraint is active

 [[nodiscard]] bool is_active( Index k ) const { return( v_active[ k ] ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the groups of the variables, empty if there are none

 [[nodiscard]] const v_int & get_variable_groups( void ) const {
  return( v_group );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the search, empty if there is none [see set_search()]

 [[nodiscard]] const std::string & get_search( void ) const {
  return( f_search );
  }

/*--------------------------------------------------------------------------*/
/*------------- Methods for checking the state of the CSPBlock -------------*/
 /// returns true if the values in \p a satisfy the k-th constraint
 /** Returns true if the values in \p a, one per variable of the CSPBlock,
  * satisfy the k-th constraint, whatever its weight and whether it is
  * active or not, the current domains being left out [see the class]; an
  * exception is thrown if \p a does not have one value per variable. */

 [[nodiscard]] bool is_satisfied( Index k , std::span< const int > a ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns true if the abstract ColVariable satisfy the k-th constraint
 /** As is_satisfied(), for the current values of the ColVariable of the
  * scope of the k-th constraint, rounded to the nearest integers, which is
  * all it reads, so that it costs the size of the scope; the abstract
  * Variable must be there [see generate_abstract_variables()]. */

 [[nodiscard]] bool is_satisfied_abstract( Index k ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns true if the values in \p a are a feasible solution
 /** Returns true if each value in \p a, one per variable of the CSPBlock,
  * is in the current domain of its variable and the values satisfy every
  * active hard constraint; an exception is thrown if \p a does not have
  * one value per variable. */

 [[nodiscard]] bool is_feasible( std::span< const int > a ) const;

 using Block::is_feasible;  ///< the one of the abstract representation

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns true if the abstract representation is feasible at its values
 /** With \p useabstract false this is the inherited Block check, i.e., the
  * sub-Blocks, of which the CSPBlock has none. With \p useabstract true it
  * checks the abstract representation [see generate_abstract_constraints()]
  * at the current values of its ColVariable: it compute()s and feasible()s
  * the box of each variable and each generated abstract Constraint, and
  * returns their conjunction, the relaxed ones left out; an exception is
  * thrown if the abstract constraints are not generated yet. The two differ
  * from is_feasible( std::span ) only where the physical representation is
  * richer than the abstract one [see the class], i.e., a current domain
  * with holes without the indicators, which the box widens to its
  * min..max, and a soft constraint, whose HalfReifiedConstraint holds if
  * its \f$b_k\f$ is 0 whatever the values. */

 bool is_feasible( bool useabstract = false ,
		   Configuration * fsbc = nullptr ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the sum of the weights of the active soft constraints violated
 /** Returns the sum of the weights of the active soft constraints that the
  * values in \p a, one per variable, violate, the hard ones being left
  * out whether they are satisfied or not [see is_feasible()]. */

 [[nodiscard]] double get_violated_weight( std::span< const int > a ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the value of the objective at the values in \p a
 /** Returns the value of the objective at the values in \p a, one per
  * variable, i.e., the sum of the costs of the values taken plus
  * get_violated_weight( a ); an exception is thrown if a value is not in
  * the universe of its variable, which has no cost for it. */

 [[nodiscard]] double get_objective_value( std::span< const int > a ) const;

/*------------------------ Methods for the Solution ------------------------*/
 /// returns a ColVariableSolution of the CSPBlock
 /** Returns a ColVariableSolution [see ColVariableSolution.h] of the
  * CSPBlock, which has read() the current values of the ColVariable of its
  * abstract representation, those of its sub-Block included, unless \p
  * emptys is true. */

 Solution * get_Solution( Configuration * solc = nullptr ,
			  bool emptys = true ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns true if the solution in the Solution is feasible
 /** Returns true if \p sol is a ColVariableSolution [see get_Solution()]
  * whose values of the ColVariable of the variables, each within a
  * relative tolerance of an integer (a SimpleConfiguration< double > in \p
  * fsbc or in the f_is_feasible_Configuration of the BlockConfig, otherwise
  * DefaultFeasTol), are a feasible solution of the physical
  * representation [see is_feasible( std::span )], which sees the holes of
  * the current domains, the activity and the weights; a value farther from
  * its integer is not feasible. With a structure the values are those of
  * the sub-Block, and a copy must have the value of its original. The
  * Variable of the CSPBlock are neither needed nor touched [see
  * Block::is_sol_feasible()]; a Solution that holds a direction, or no
  * value of the variables, is not feasible. */

 bool is_sol_feasible( Solution * sol ,
		       Configuration * fsbc = nullptr ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// is_sol_feasible() reads the Solution, the Variable are left alone

 [[nodiscard]] bool is_sol_feasible_physical( void ) const override {
  return( true );
  }

/*-------------------------- Methods for printing --------------------------*/
 /// prints the CSPBlock on an ostream with the given verbosity
 /** Prints the CSPBlock: the number of variables and of constraints, and,
  * with \p vlvl == 'C', the whole instance in the FlatZinc format, which is
  * what load() reads back. The i-th variable is named x<i>, its current
  * domain is declared and its universe, if larger, is the annotation
  * universe(); if the only costs are those of a linear objective in a
  * single variable, with coefficient 1 or - 1, the solve item minimizes or
  * maximizes that variable, otherwise the costs are the annotations cost()
  * of the variables and the solve item is satisfy. A kExtension and a
  * kAllDifferent constraint are written as fzn_table_int and
  * fzn_all_different_int, a kElement of offset 1 as array_var_int_element,
  * a kCumulative as fzn_cumulative, a kLinear as int_lin_le, int_lin_eq or
  * int_lin_ne; a kConflicts and a kElement of another offset as the
  * constraints of CSPBlock that load() reads [see load()]. */

 void print( std::ostream & output , char vlvl = 0 ) const override;

/*----------- METHODS FOR MODIFYING THE PHYSICAL REPRESENTATION ------------*/
/** @name Methods for modifying the physical representation
 *
 * These methods change the physical representation of the CSPBlock,
 * issuing the CSPBlockMod [see below] as \p issueMod says [see
 * Observer::make_par()], and, where it has a view of the change [see the
 * class], the abstract representation, if generated, as \p issueAMod says,
 * an eDryRun one meaning that it has been changed already [see
 * add_Modification()]: that is what the CSPBlock does when it brings an
 * abstract change into the physical side, and the new domains must then be
 * what the view leaves of the domains beneath it [see the class], which a
 * debug build asserts; for any other change it breaks the invariant.
 * Nothing is ever removed, so that the indices of the variables, of the
 * slots and of the constraints never change for those that are there, and
 * a Modification can be read after other ones have been issued.
 *  @{ */

 /// changes the current domains of the variables in the Subset
 /** Changes the current domains of the variables in the Subset \p nms, the
  * new one of the variable nms[ k ] being the values in \p domains[ k ],
  * which must be in its universe (repeated ones being kept once); \p ordered
  * tells if \p nms is ordered increasingly, which it is made to be
  * otherwise, together with \p domains. The CSPBlockSbstMod issued has
  * type eChgDomain and the variables whose domains do change, and it says
  * that the feasible region shrinks if a value has been removed and that
  * it grows if one has been added. The abstract representation follows
  * [see the class]: the new domain is the domain beneath the view, the box
  * gets its min and its max, the indicators of the values out of it are
  * fixed to 0 and those of the values in it unfixed, and a fixing of the
  * ColVariable or of an indicator to 1 stays only if the domain is within
  * its value, so that the view lets through the new domain and nothing
  * else. A restriction set by someone else, or a value it hid, is thus not
  * kept: the undo of a CSPBlockChange gives them back by writing back the
  * whole state of before [see CSPBlockChange::apply()]. With an eDryRun \p
  * issueAMod only the current domains change, the abstract representation
  * having made the change itself. With a structure, the values that leave
  * and join the domain of a variable go to the sub-Block of its group and
  * to each copy of it, which change their own representations as above, a
  * restriction of their own staying for the other values; the Solver of
  * the father are thus told twice, by the CSPBlockMod of the father and by
  * that of each sub-Block, which the Block passes up. A change made in a
  * sub-Block does not come back to the father [see add_Modification()].
  * An exception is thrown, and nothing changes, if a variable is not there,
  * is repeated, or a value is not in its universe. */

 void chg_domains( Subset && nms , v_v_int && domains , bool ordered = false ,
		   ModParam issueMod = eNoBlck ,
		   ModParam issueAMod = eNoBlck );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// changes the current domains of the variables in the Range
 /** Same as chg_domains( Subset ), for the variables in the Range \p rng,
  * the new domain of the variable i being \p domains[ i - rng.first ]. */

 void chg_domains( v_v_int && domains , Range rng = INFRange ,
		   ModParam issueMod = eNoBlck ,
		   ModParam issueAMod = eNoBlck );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// adds values to the universes of the variables in the Subset
 /** Adds the values in \p values[ k ] to the universe of the variable
  * nms[ k ] of the Subset \p nms, and to its current domain, with cost 0;
  * the values already in the universe are left as they are. The slots of
  * the values after them move, the slot of a value being its position in
  * the universes [see value_index()]; hence a CSPBlockMod by slot queued
  * before the eAddValues one refers to the slots as they were, and whoever
  * reads them takes the eAddValues one as making them stale. The
  * CSPBlockSbstMod issued has type eAddValues and the variables whose
  * universes do grow, whose views are written as by chg_domains(); since
  * add_values() is not undone, a bound set before it by someone else,
  * which its undo writes back as it was, applies then to the new values
  * too. An exception is thrown, and nothing changes, if a
  * variable is not there or is repeated, or if \p values is shorter than
  * \p nms, and std::logic_error if there are indicators, which cannot
  * follow the change. */

 void add_values( Subset && nms , v_v_int && values ,
		  ModParam issueMod = eNoBlck ,
		  ModParam issueAMod = eNoBlck );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// brings a change of the abstract representation into the physical one
 /** Extends Block::add_Modification(): a change of the abstract
  * representation of the CSPBlock that it has not made itself, i.e., whose
  * concerns_Block() is true, is brought into the physical representation,
  * the Solver attached to the CSPBlock being told of it by the CSPBlockMod
  * that the setter issues, with an eDryRun issueAMod; then the
  * Modification goes on as usual. These are:
  *
  * - the fixing and the unfixing of the ColVariable of a variable or of an
  *   indicator, and a change of the bounds of a box, which give the current
  *   domain of its variable as the view of the class says, by chg_domains()
  *   [see the class]: e.g., the fixing of an indicator to 0 removes its
  *   value, to 1 assigns it, and the unfixing gives the domain back;
  *
  * - a change of the coefficients of the abstract Objective [see
  *   generate_objective()], e.g., a Lagrangian term written there, or of
  *   its Variable, which is a change of the costs of the values, by
  *   chg_costs(): with \f$a_s\f$ the coefficient of the indicator of the
  *   slot s and \f$\kappa_v\f$ that of the ColVariable of its variable v,
  *   which a branching or a dual may write there, the cost of the slot is
  *   \f$c_s = a_s + \kappa_v d_s\f$, exact since
  *   \f$x_v = \sum_{s \in v} d_s y_s\f$ and
  *   \f$\sum_{s \in v} y_s = 1\f$; a rewriting of the coefficient of a
  *   \f$b_k\f$ with the value it has already [see the class], as a
  *   LagBFunction does when it writes the whole Objective back, changes
  *   nothing;
  *
  * - the relaxation of the abstract Constraint of an active hard
  *   constraint or of the HalfReifiedConstraint of an active soft one,
  *   which makes it inactive by chg_active(), and their enforcement, which
  *   makes it active; the coefficient of its \f$b_k\f$ and the constant
  *   of the Objective follow [see the class], by a Modification whose
  *   concerns_Block() is false.
  *
  * Any other change of an abstract Variable, Constraint or Objective of the
  * CSPBlock, e.g., of the side of a row, of a coefficient of a \f$b_k\f$
  * other than its own or a fixing of a \f$b_k\f$, throws std::logic_error,
  * since the physical representation would lose it; the abstract change
  * has been made by then, and stays. A Modification issued by the CSPBlock
  * itself, or by a sub-Block, which has digested it already, goes
  * on untouched, and so does a BlockWeightMod [see
  * Block::set_objective_weight()], which changes no data. With a structure, a fixing of an indicator of a
  * sub-Block, which the sub-Block digests, stays in it: it changes neither
  * the domain of the father nor those of the other sub-Block holding the
  * same variable, the sub-Block of a decomposition being solved apart. */

 void add_Modification( sp_Mod mod , ChnlName chnl = 0 ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// changes the costs of the values of the slots in the Range
 /** Changes the costs of the values of the slots in the Range \p rng [see
  * value_index()], the new ones being in \p NCost. The CSPBlockRngdMod
  * issued has type eChgCost and the Range of the slots. If the abstract
  * Objective is there [see generate_objective()], its coefficients follow,
  * as \p issueAMod says, the one of an indicator being the cost less the
  * part of it that the ColVariable of its variable has [see
  * add_Modification()]; with a structure, the costs of the sub-Block
  * follow as well. An exception is thrown if \p NCost is shorter than \p
  * rng or a cost is not finite. */

 void chg_costs( MF_dbl_sp NCost , Range rng = INFRange ,
		 ModParam issueMod = eNoBlck , ModParam issueAMod = eNoBlck );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// changes the costs of the values of the slots in the Subset
 /** Same as chg_costs( Range ), for the slots in the Subset \p nms; \p
  * ordered tells if \p nms is ordered increasingly, which it is made to be
  * otherwise, together with \p NCost. */

 void chg_costs( MF_dbl_sp NCost , Subset && nms , bool ordered = false ,
		 ModParam issueMod = eNoBlck , ModParam issueAMod = eNoBlck );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// changes the weights of the constraints in the Range
 /** Changes the weights of the constraints in the Range \p rng, the new
  * ones being in \p NWeight, +INF making a constraint hard. The
  * CSPBlockRngdMod issued has type eChgWeight and the Range of the
  * constraints, and it says that the feasible region shrinks if a
  * constraint turns hard and that it grows if one turns soft. An exception
  * is thrown if \p NWeight is shorter than \p rng or a weight is wrong
  * [see load()]. The abstract representation of each of them follows, as
  * \p issueAMod says [see the class]: its abstract Constraint is relaxed if
  * it turns soft and enforced if it turns hard and is active, a constraint
  * turning soft gets its \f$b_k\f$ and its HalfReifiedConstraint if it has
  * none, and the coefficient of \f$b_k\f$ and the constant of the
  * Objective take the new weight. */

 void chg_weights( MF_dbl_sp NWeight , Range rng = INFRange ,
		   ModParam issueMod = eNoBlck ,
		   ModParam issueAMod = eNoBlck );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// changes the weights of the constraints in the Subset
 /** Same as chg_weights( Range ), for the constraints in the Subset \p
  * nms; \p ordered tells if \p nms is ordered increasingly, which it is
  * made to be otherwise, together with \p NWeight. */

 void chg_weights( MF_dbl_sp NWeight , Subset && nms , bool ordered = false ,
		   ModParam issueMod = eNoBlck ,
		   ModParam issueAMod = eNoBlck );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// makes the constraints in the Range active or inactive
 /** Makes the constraints in the Range \p rng active if \p active is true
  * and inactive otherwise. The CSPBlockRngdMod issued has type eChgActive
  * and the Range of the constraints, and it says what does change: the
  * feasible region shrinks (grows) if a hard constraint turns active
  * (inactive), the objective may go up (down) if a soft one does. The
  * abstract representation of each of them follows, as \p issueAMod says
  * [see the class]: its abstract Constraint is relaxed if it turns inactive
  * and enforced if it turns active and is hard, and for a soft one so is
  * its HalfReifiedConstraint, the coefficient of \f$b_k\f$ and the
  * constant of the Objective counting its weight only while it is
  * active. */

 void chg_active( bool active , Range rng = INFRange ,
		  ModParam issueMod = eNoBlck ,
		  ModParam issueAMod = eNoBlck );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// makes the constraints in the Subset active or inactive
 /** Same as chg_active( Range ), for the constraints in the Subset \p nms;
  * \p ordered tells if \p nms is ordered increasingly, which it is made to
  * be otherwise. */

 void chg_active( bool active , Subset && nms , bool ordered = false ,
		  ModParam issueMod = eNoBlck ,
		  ModParam issueAMod = eNoBlck );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// adds the given constraints after the existing ones
 /** Adds the constraints whose kinds, scopes and parameters are in \p
  * kinds, \p scopes and \p params after the existing ones, active and with
  * the weights in \p weights, all hard if it is empty [see load()]. The
  * CSPBlockRngdMod issued has type eAddConstraints and the Range of the
  * indices of the new constraints. An exception is thrown, and nothing is
  * added, if any of them is wrong. The abstract representation follows, as
  * \p issueAMod says: once the abstract Constraint are there, each new
  * constraint gets its own, in the dynamic group of its kind [see
  * generate_abstract_constraints()], and a soft one gets also its
  * \f$b_k\f$ (with the indicators), its HalfReifiedConstraint and its term
  * of the Objective [see the class]. */

 void add_constraints( v_int && kinds , v_v_int && scopes ,
		       v_v_int && params , v_dbl && weights = {} ,
		       ModParam issueMod = eNoBlck ,
		       ModParam issueAMod = eNoBlck );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// adds variables after the existing ones
 /** Adds one variable after the existing ones per element of \p universes,
  * its universe, which is also its current domain, with costs 0 and in no
  * constraint, which the constraints added after can then use [see
  * add_constraints()]. If the variables have groups, \p groups must give
  * the group of each new one, otherwise it must be empty. The
  * CSPBlockRngdMod issued has type eAddVariables and the Range of the
  * indices of the new variables. An exception is thrown, and nothing is
  * added, if a universe is empty or the groups are wrong, and
  * std::logic_error once the abstract Variable are generated, which have
  * no ColVariable for a new variable [see generate_abstract_variables()]. */

 void add_variables( v_v_int && universes , v_int && groups = {} ,
		     ModParam issueMod = eNoBlck );

/** @} ---------------------------------------------------------------------*/

/*--------------------------------------------------------------------------*/
/*------------------------- Methods for R3 Blocks --------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Methods for R3 Blocks
 *
 * The only R3 Block of a CSPBlock is its copy (\p r3bc == nullptr, anything
 * else throws): a CSPBlock with the same physical representation (the
 * universes and the current domains, the costs, the groups, the
 * constraints with their weights and activity, the search) and the same
 * structure, built anew with the sub-Block having the current domains and
 * costs of those of this CSPBlock, which may differ from those of the
 * father [see add_Modification()]. The copy is made before any abstract
 * representation, and it has the indicators if this CSPBlock has them.
 * The copy generates its abstract representation as this CSPBlock has it
 * when the copy generates (the plan of the copy is taken again at each
 * mapped Modification until then), with each part in the same group and
 * in the same position: the \f$b_k\f$ and the HalfReifiedConstraint of
 * the constraints that have turned soft, or have been added, after the
 * generation, which stay in the dynamic groups "b+" and "half+" in the
 * order they came even when the constraint is hard again, and the abstract
 * Constraint of the constraints added after it, in the dynamic group of
 * their kind; the replay of the changes keeps it so [see
 * map_forward_Modification()]. Hence the abstract Variable and Constraint
 * of the two correspond by group and by position, and a Solution of one is
 * one of the other [see map_back_solution()], provided that the copy
 * generates after this CSPBlock has generated and after all the
 * Modification of this CSPBlock have been replayed on it (or with neither
 * changed since the copy was made); a copy whose layout cannot match the
 * one of the original is told by a std::logic_error of
 * map_forward_Modification(), map_back_solution() or
 * map_forward_solution() [see check_layout()]. What the abstract view of
 * this CSPBlock hides beneath it [see the class] is not copied, the domain
 * beneath the view of the copy being its current domain.
 *  @{ */

 /// returns the copy of the CSPBlock, possibly into \p base
 /** Returns the copy of this CSPBlock, a new one whose father is \p father
  * or \p base, which must be a CSPBlock and is emptied first, as load()
  * does; an exception is thrown if \p r3bc is not nullptr or \p base is
  * not a CSPBlock. */

 Block * get_R3_Block( Configuration * r3bc = nullptr ,
		       Block * base = nullptr , Block * father = nullptr )
  override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// maps back the solution from a copy to this CSPBlock
 /** Maps back from the copy \p R3B the values of the abstract Variable,
  * i.e., the ColVariable of the variables, the indicators and the
  * \f$b_k\f$, each to the one of the same index, and the duals of the
  * rows, i.e., the boxes, the FRowConstraint of the linear constraints,
  * the rows of the indicators and, with a structure, those of the father,
  * the sub-Block mapping theirs. A SimpleConfiguration< int > \p solc (or,
  * if it is nullptr, the f_solution_Configuration of the BlockConfig) of
  * value 1 maps the primal solution alone, of value 2 the dual one alone,
  * and anything else both. An exception is thrown if \p R3B is not a
  * CSPBlock or \p r3bc is not nullptr, and std::logic_error if the two do
  * not have the same abstract representation. */

 void map_back_solution( Block * R3B , Configuration * r3bc = nullptr ,
			 Configuration * solc = nullptr ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// maps the solution of this CSPBlock to a copy
 /** The converse of map_back_solution(). */

 void map_forward_solution( Block * R3B , Configuration * r3bc = nullptr ,
			    Configuration * solc = nullptr ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// maps a Modification of this CSPBlock to a copy
 /** Maps to the copy \p R3B a CSPBlockMod of this CSPBlock by calling on
  * the copy the method that issues it, with the current data of this
  * CSPBlock (e.g., the current domains of the variables of an eChgDomain,
  * the current activity of the constraints of an eChgActive), each value
  * found in the copy by its variable and itself, since the replay may come
  * after later changes (e.g., an R3BSolver maps the Modification at its
  * compute()) and an eAddValues not yet replayed shifts the slots; a value
  * that the copy has not yet is left to the replay of that eAddValues, which
  * also gives the copy the costs of all the values, those of a CSPBlockMod
  * by slot queued before it [see add_values()] included; and with \p
  * issuePMod and un_ModBlock( \p issueAMod ) [see
  * Block::map_forward_Modification()], inside a GroupModification as well; a
  * Modification of a sub-Block is passed to it as Block does, and an
  * NBModification copies everything again, issuing an NBModification of the
  * copy, whose abstract representation has gone, as \p issuePMod says. The
  * replay makes no new \f$b_k\f$ nor HalfReifiedConstraint out of the
  * current weights, which do not tell which constraints have been soft and
  * in which order: after it, the copy takes those that this CSPBlock has and
  * it has not, in their order [see adopt_order()]. Every change of the
  * CSPBlock issues a CSPBlockMod, so that the abstract Modification,
  * whatever concerns_Block() says, are not mapped: false is returned for
  * them. Any other Modification throws std::invalid_argument. The replay of
  * an eAddValues throws if the copy has the indicators [see add_values()],
  * and that of an eAddVariables if it has the abstract Variable [see
  * add_variables()]; this CSPBlock has changed by then, and the two then
  * differ. */

 bool map_forward_Modification( Block * R3B , c_p_Mod mod ,
				Configuration * r3bc = nullptr ,
				ModParam issuePMod = eNoBlck ,
				ModParam issueAMod = eModBlck ) override;

/** @} ---------------------------------------------------------------------*/

/*------------------------- Methods for serializing ------------------------*/
 /// serializes the CSPBlock into a netCDF group
 /** Serializes the CSPBlock into a netCDF group, besides the "type"
  * attribute written by Block::serialize(), as:
  *
  * - the dimension "NumberVariables", the number n of the variables, and
  *   the dimension "NumberValues", the number of the slots;
  *
  * - the int variable "Universe", over "NumberValues", the values of the
  *   universes one variable after the other, and the uint variable
  *   "UniverseStart", over "NumberVariables", the slot of the first value
  *   of each variable;
  *
  * - the ubyte variable "Domain", over "NumberValues", 1 for the values in
  *   the current domains and 0 for the others; it is absent if each current
  *   domain is the universe;
  *
  * - the double variable "Costs", over "NumberValues", the costs of the
  *   values; it is absent if they are all 0;
  *
  * - the int variable "VariableGroups", over "NumberVariables", the groups
  *   of the variables [see set_variable_groups()]; it is absent if there are
  *   none;
  *
  * - the dimension "NumberConstraints", the number m of the constraints,
  *   and the int variable "ConstraintKind" over it, the constraint_kind of
  *   each one;
  *
  * - the int variable "Scope", over the dimension "NumberScopeEntries", the
  *   scopes one constraint after the other, and the uint variable
  *   "ScopeStart", over "NumberConstraints", where each one starts; both
  *   are absent if all the scopes are empty;
  *
  * - the int variable "Parameters", over the dimension
  *   "NumberParameterEntries", and the uint variable "ParametersStart", the
  *   same for the parameters;
  *
  * - the double variable "Weights", over "NumberConstraints", the weights
  *   of the constraints, +INF for the hard ones; it is absent if all the
  *   constraints are hard;
  *
  * - the ubyte variable "Active", over "NumberConstraints", 1 for the
  *   active constraints and 0 for the inactive ones; it is absent if all
  *   the constraints are active;
  *
  * - the string attribute "Search", the search of the CSPBlock [see
  *   set_search()]; it is absent if there is none.
  *
  * Everything about the constraints is absent if there are none. */

 void serialize( netCDF::NcGroup & group ) const override;

/*---------------------- PROTECTED PART OF THE CLASS -----------------------*/

 protected:

/*--------------------------- PROTECTED METHODS ----------------------------*/
 /// checks a constraint against the variables, throwing if it is wrong

 void check_constraint( int kind , std::span< const int > scope ,
			std::span< const int > param ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// checks the weights from the first-th on, throwing if one is wrong

 void check_weights( const v_dbl & weights , Index first = 0 ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// checks that \p a has one value per variable, throwing otherwise

 void check_assignment( std::span< const int > a ,
			const char * method ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// changes the activity of the k-th constraint, returning what changes

 Modification::ModConcern set_active( Index k , bool active );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// makes the abstract representation of the k-th constraint what its
 /// weight and its activity say [see the class], as \p issueAMod says: it
 /// builds what is missing (\f$b_k\f$, the abstract Constraint, the
 /// HalfReifiedConstraint, the term of the Objective), relaxes or enforces
 /// them and writes the coefficient of \f$b_k\f$; the constant of the
 /// Objective is left to sync_constant()

 void sync_constraint( Index k , ModParam issueAMod );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// writes in the abstract Objective, if any, the sum of the weights of
 /// the active soft constraints having a \f$b_k\f$ as its constant, as
 /// \p issueAMod says

 void sync_constant( ModParam issueAMod );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// the distinct ColVariable of the scope of the k-th constraint, in the
 /// order of their first appearance

 [[nodiscard]] CSPConstraint::v_var_ptr distinct_scope( Index k );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// makes \p fr the FRowConstraint of the k-th constraint, a kLinear with
 /// the kLE or the kEQ operator

 void fill_row( FRowConstraint & fr , Index k );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// builds the abstract Constraint of the k-th constraint, added after the
 /// generation, in the dynamic group of its kind, as \p issueAMod says

 void add_abstract_constraint( Index k , ModParam issueAMod );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// true if the values that \p val gives, the j-th one to the j-th entry
 /// of the scope, satisfy the k-th constraint

 template< class Val >
 [[nodiscard]] bool satisfied( Index k , Val && val ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// makes the current domain of the i-th variable the domain beneath the
 /// view, and writes the view so as to let it through, as \p issueAMod
 /// says [see chg_domains()]

 void sync_abstract( Index i , ModParam issueAMod );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// gives the box of the i-th variable the bounds \p lo and \p hi, the
 /// side that widens first, as \p par says

 void set_box( Index i , double lo , double hi , ModParam par );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// asserts, in a debug build, that each current domain is what its view
 /// leaves of the domain beneath it [see the class]

 void check_invariant( void ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// appends to \p st the whole state of the i-th variable: its domain,
 /// what is beneath its view, its box, the fixings of its ColVariable and
 /// of its indicators, and those of its holders with a structure

 void save_state( Index i , std::vector< double > & st ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// true if a state of the i-th variable starts at \p p and ends by \p
 /// end, \p p moving past it

 [[nodiscard]] bool state_fits( Index i , const double * & p ,
				const double * end ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// writes back the state of the i-th variable at \p p [see save_state()],
 /// \p p moving past it, issuing the CSPBlockMod as \p issueMod says and
 /// changing the abstract representation as \p issueAMod says

 void load_state( Index i , const double * & p , ModParam issueMod ,
		  ModParam issueAMod );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// the current domain of the i-th variable that the abstract view gives
 /// to the domain beneath it, one flag per value of its universe

 [[nodiscard]] v_flag abstract_domain( Index i ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// brings a change of the abstract Variable and Constraint into the
 /// current domains, returning false if \p mod is not one of them

 bool digest_domain_Modification( const sp_Mod & mod , ChnlName chnl );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// brings a change of the abstract Objective into the costs, returning
 /// false if \p mod is not one of it

 bool digest_cost_Modification( const sp_Mod & mod , ChnlName chnl );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// the coefficient in the abstract Objective of the ColVariable of each
 /// variable, 0 for one that is not in it

 [[nodiscard]] v_dbl objective_kappa( void ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// the position in the abstract Objective of the indicator of the s-th
 /// slot, Inf< Index >() if it is not in it

 [[nodiscard]] Index objective_position( Index s ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// throws exception, from \p method, if the CSPBlock has a structure

 void check_no_structure( const char * method ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the variable whose universe the s-th slot is in

 [[nodiscard]] Index slot_variable( Index s ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// throws away the sub-Block, and whatever tells how they are made

 void guts_of_reset_structure( void );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// builds the sub-Block of the structure \p type [see set_structure()]

 void guts_of_set_structure( int type );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the sub-CSPBlock of the group g

 [[nodiscard]] CSPBlock & group_Block( Index g ) const {
  return( *static_cast< CSPBlock * >( v_Block[ g ] ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// empties the CSPBlock, its abstract representation included

 void guts_of_destructor( void );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// gives this CSPBlock the physical representation of \p from, but the
 /// structure

 void copy_physical( const CSPBlock & from );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// makes \p pb a copy of this CSPBlock [see get_R3_Block()]

 void copy_into( CSPBlock & pb ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// writes the solution of the copy \p from in this CSPBlock
 /** Writes in this CSPBlock the solution of \p from, its copy or its
  * original, by the index of each abstract Variable and Constraint, and in
  * each sub-Block that of the sub-Block of \p from: the primal values if
  * w & 1, the duals of the rows if w & 2. Throws std::logic_error, with
  * the name of \p method, if the two abstract representations differ in
  * size. */

 void copy_solution( const CSPBlock & from , int w , const char * method );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// where the generated abstract representation has its parts
 /** Which constraints have their \f$b_k\f$ in the static group "b" and
  * which, in order, in the dynamic group "b+"; how many constraints have
  * their abstract Constraint in the static groups, the others being in the
  * dynamic ones; which have their HalfReifiedConstraint in the static group
  * "half" and which, in order, in the dynamic group "half+". A copy
  * generates its abstract representation as the plan of its original says
  * [see get_R3_Block()]. */

 struct ARPlan {
  bool set = false;  ///< whether there is a plan at all
  bool cns = false;  ///< whether it has the part of the abstract Constraint
  Subset b;          ///< the constraints with a static b_k
  Subset b_dyn;      ///< those with a dynamic b_k, in order
  Index m_static = 0;  ///< the constraints with a static Constraint
  Subset h;          ///< the constraints with a static half reification
  Subset h_dyn;      ///< those with a dynamic one, in order
  };

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the plan of the abstract representation of this CSPBlock
 /** Returns where the abstract representation of this CSPBlock, which has
  * no structure, has its parts [see ARPlan]; an empty plan if the abstract
  * Variable have not been generated. */

 [[nodiscard]] ARPlan plan( void ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// takes the plan of \p orig, its original, for what it has not generated
 /** Takes the plan of \p orig, its original, if this copy has not generated
  * its abstract Variable yet, and only the part of the abstract Constraint
  * if it has generated them and not its abstract Constraint; so do the
  * sub-Block. A part of the plan that \p orig has not generated is empty,
  * and the copy generates that part as if it had no plan. */

 void refresh_plan( const CSPBlock & orig );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// gives this copy the dynamic \f$b_k\f$ and half reifications of \p orig
 /** Gives this copy, as \p issueAMod says, the \f$b_k\f$ and the
  * HalfReifiedConstraint that \p orig, its original, has in the dynamic
  * groups "b+" and "half+" and this one does not, in the order of \p orig,
  * those of the constraints that are hard now included, each relaxed and
  * with its term in the Objective as its constraint is now. The replay of a
  * Modification on the copy makes none of them [see f_no_new_b], since the
  * current weights it reads do not tell which constraints have been soft
  * and in which order [see map_forward_Modification()]. */

 void adopt_order( const CSPBlock & orig , ModParam issueAMod );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// throws std::logic_error if \p copy is not laid out as this CSPBlock
 /** Throws std::logic_error, naming \p method, if \p copy and this
  * CSPBlock, both generated, have not the same \f$b_k\f$ in the group
  * "b", or, when both have generated their abstract Constraint, not the
  * same number of static abstract Constraint or not the same half
  * reifications in the group "half"; with \p dyn, the order of the groups
  * "b+" and "half+" too. The static groups never change after the
  * generation, so that a difference there means that the copy has
  * generated out of a state that the original did not have when it
  * generated [see get_R3_Block()]. */

 void check_layout( const CSPBlock & copy , bool dyn ,
		    const char * method ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// builds the HalfReifiedConstraint of the k-th constraint, which has its
 /// \f$b_k\f$, in the dynamic group "half+", as \p issueAMod says

 void add_half( Index k , ModParam issueAMod );

/*---------------------------- PROTECTED FIELDS ----------------------------*/

 RaggedArray v_universe;  ///< the universes of the variables, sorted

 v_flag v_domain;         ///< 1 for each slot in the current domain

 /// 1 for each slot in the domain beneath the abstract view [see the
 /// class], empty until the abstract Variable are generated
 v_flag v_base;

 v_dbl v_costs;           ///< the cost of each slot

 v_int v_group;           ///< the group of each variable, if any

 v_int v_kind;            ///< the kind of each constraint

 RaggedArray v_scope;     ///< the scopes of the constraints

 RaggedArray v_param;     ///< the parameters of the constraints

 v_dbl v_weights;         ///< the weights of the constraints, +INF if hard

 v_flag v_active;         ///< 1 for each active constraint

 std::string f_search;    ///< the annotations of the solve item, if any

 int f_structure = kNoStructure;  ///< the structure_type of the CSPBlock

 /// with a structure, the index of each variable in the sub-Block of its group
 std::vector< Index > v_local;

 /// with a structure, the copies: group, original, index in the group
 std::vector< std::tuple< Index , Index , Index > > v_copies;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 // the abstract representation [see generate_abstract_variables() and
 // generate_abstract_constraints()]; v_var is declared before the
 // constraints so that, on destruction, the constraints (destroyed first,
 // in reverse order of declaration) unregister from ColVariable still alive

 unsigned char AR = 0;  ///< bit-wise coded: what abstract is there

 static constexpr unsigned char HasVar = 1;
 ///< first bit of AR == 1 if the Variable have been constructed
 static constexpr unsigned char HasCns = 2;
 ///< second bit of AR == 1 if the Constraint have been constructed
 static constexpr unsigned char HasObj = 4;
 ///< third bit of AR == 1 if the Objective has been constructed

 bool f_indicators = false;  ///< true if the indicators are (to be) built

 std::vector< ColVariable > v_var;  ///< one integer ColVariable per variable

 std::vector< ColVariable > v_y;  ///< the indicators, one binary per slot

 std::vector< ColVariable > v_b;  ///< the b_k of the first soft constraints

 std::list< ColVariable > l_b;  ///< the b_k of the later soft constraints

 std::vector< BoxConstraint > v_box;  ///< the min..max bound of each variable

 std::vector< FRowConstraint > v_lin;  ///< the kLinear kLE/kEQ constraints

 std::vector< AllDifferentConstraint > v_alldiff;  ///< the kAllDifferent ones

 std::vector< TableConstraint > v_table;  ///< the kExtension/kConflicts ones

 std::vector< ElementConstraint > v_element;  ///< the kElement ones

 std::vector< CumulativeConstraint > v_cumul;  ///< the kCumulative ones

 std::vector< NotEqualConstraint > v_ne;  ///< the kLinear kNE constraints

 std::vector< FRowConstraint > v_onehot;  ///< sum of the indicators = 1

 std::vector< FRowConstraint > v_channel;  ///< x - sum of d y = 0

 std::vector< FRowConstraint > v_link_c;  ///< the rows tying the sub-Block

 /// the half reifications of the constraints having a b_k at the generation
 std::vector< HalfReifiedConstraint > v_half;

 // the abstract Constraint of the constraints added after the generation

 std::list< FRowConstraint > l_lin;             ///< kLinear kLE/kEQ ones
 std::list< NotEqualConstraint > l_ne;          ///< kLinear kNE ones
 std::list< AllDifferentConstraint > l_alldiff; ///< kAllDifferent ones
 std::list< TableConstraint > l_table;          ///< kExtension/kConflicts
 std::list< ElementConstraint > l_element;      ///< kElement ones
 std::list< CumulativeConstraint > l_cumul;     ///< kCumulative ones
 std::list< HalfReifiedConstraint > l_half;     ///< half reifications

 FRealObjective f_obj;  ///< the costs of the values, with the indicators

 /// the abstract Constraint of each constraint, nullptr if it has none
 std::vector< Constraint * > v_cns;

 /// the b_k of each constraint, nullptr if it has none
 std::vector< ColVariable * > v_bk;

 /// the HalfReifiedConstraint of each constraint, nullptr if it has none
 std::vector< HalfReifiedConstraint * > v_hk;

 /// the number of constraints with a static abstract Constraint
 Index f_m_static = 0;

 /// the plan that a copy generates its abstract representation by
 ARPlan f_plan;

 /// true while a replay on a copy is under way, which makes no new b_k nor
 /// half reification [see adopt_order()]
 bool f_no_new_b = false;

/*----------------------- PRIVATE PART OF THE CLASS ------------------------*/

 private:

/*---------------------------- PRIVATE METHODS -----------------------------*/

 SMSpp_insert_in_factory_h;  // insert CSPBlock in the Block factory

 friend class CSPBlockChange;  // which saves and writes back the states

/*--------------------------------------------------------------------------*/

 };  // end( class( CSPBlock ) )

/*--------------------------------------------------------------------------*/
/*--------------------------- CLASS CSPBlockMod ----------------------------*/
/*--------------------------------------------------------------------------*/
/// derived class from Modification for the changes of a CSPBlock
/** Derived class from Modification for the changes of the physical
 * representation of a CSPBlock: its type says what has changed, and the
 * derived classes CSPBlockRngdMod and CSPBlockSbstMod which variables (for
 * eChgDomain, eAddValues and eAddVariables), slots (for eChgCost) or
 * constraints (for the others). */

class CSPBlockMod : public Modification
{
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/

 public:

/*------------------------------ PUBLIC TYPES ------------------------------*/
 /// the types of CSPBlockMod

 enum CSPBlock_mod_type {
  eChgDomain = 0 ,   ///< the current domains of some variables have changed
  eAddValues ,       ///< values have been added to some universes
  eChgCost ,         ///< the costs of some values have changed
  eChgWeight ,       ///< the weights of some constraints have changed
  eAddConstraints ,  ///< some constraints have been added
  eChgActive ,       ///< some constraints have turned (in)active
  eAddVariables      ///< some variables have been added
  };

 /// what a Modification of the given type changes
 /** What a Modification of the given type changes of the model [see
  * Modification::ModConcern], which is what changes() says and what the
  * methods that issue it ask before issuing it [see Observer::issue_pmod()];
  * the types whose effect depends on the change say all that may happen,
  * and the methods that issue them say which does: a change of the domains
  * makes the feasible region shrink and/or grow, adding values makes it
  * grow, the costs are the objective, the weights are the objective but a
  * constraint turning hard (soft) makes the region shrink (grow), adding
  * constraints makes it shrink, a constraint turning active or inactive may
  * do anything, and so may adding variables. */

 static ModConcern changes_of( int type ) {
  switch( type ) {
   case( eChgDomain ):
    return( eModPhys | eRegnShrink | eRegnGrow );
   case( eAddValues ):
    return( eModPhys | eRegnGrow );
   case( eChgCost ):
    return( ePhysObj );
   case( eChgWeight ):
    return( ePhysObj | eModCnsSide | eRegnShrink | eRegnGrow );
   case( eAddConstraints ):
    return( eModPhys | eModCnsSet | eRegnShrink | eObjUp );
   case( eChgActive ):
    return( eModPhys | eModCnsSide | eEffAny );
   default:
    return( eModPhys | eEffAny );
   }
  }

/*------------------------ CONSTRUCTOR & DESTRUCTOR ------------------------*/
 /// constructor: takes the CSPBlock and the type

 CSPBlockMod( CSPBlock * const fblock , int type )
  : Modification( changes_of( type ) ) , f_Block( fblock ) , f_type( type )
 {}

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// destructor, does nothing

 ~CSPBlockMod() override = default;

/*----------------------- PUBLIC METHODS OF THE CLASS ----------------------*/
 /// returns the CSPBlock the CSPBlockMod refers to

 Block * get_Block( void ) const override { return( f_Block ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the type of the CSPBlockMod

 [[nodiscard]] int type( void ) const { return( f_type ); }

/*---------------------- PROTECTED PART OF THE CLASS -----------------------*/

 protected:

/*--------------------------- PROTECTED METHODS ----------------------------*/
 /// prints the CSPBlockMod

 void print( std::ostream & output ) const override {
  output << "CSPBlockMod[" << this << "]: ";
  switch( f_type ) {
   case( eChgDomain ):      output << "change domains "; break;
   case( eAddValues ):      output << "add values "; break;
   case( eChgCost ):        output << "change costs "; break;
   case( eChgWeight ):      output << "change weights "; break;
   case( eAddConstraints ): output << "add constraints "; break;
   case( eChgActive ):      output << "change activity "; break;
   case( eAddVariables ):   output << "add variables "; break;
   default:                 output << "type " << f_type << " ";
   }
  }

/*---------------------------- PROTECTED FIELDS ----------------------------*/

 CSPBlock * f_Block;  ///< the CSPBlock the CSPBlockMod refers to

 int f_type;          ///< the type of the CSPBlockMod

/*--------------------------------------------------------------------------*/

 };  // end( class( CSPBlockMod ) )

/*--------------------------------------------------------------------------*/
/*------------------------- CLASS CSPBlockRngdMod --------------------------*/
/*--------------------------------------------------------------------------*/
/// derived from CSPBlockMod for the changes of a Range

class CSPBlockRngdMod : public CSPBlockMod
{
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/

 public:

/*------------------------ CONSTRUCTOR & DESTRUCTOR ------------------------*/
 /// constructor: takes the CSPBlock, the type and the Range

 CSPBlockRngdMod( CSPBlock * const fblock , int type , Block::Range rng )
  : CSPBlockMod( fblock , type ) , f_rng( rng ) {}

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// destructor, does nothing

 ~CSPBlockRngdMod() override = default;

/*----------------------- PUBLIC METHODS OF THE CLASS ----------------------*/
 /// returns the Range

 [[nodiscard]] Block::c_Range & rng( void ) const { return( f_rng ); }

/*---------------------- PROTECTED PART OF THE CLASS -----------------------*/

 protected:

/*--------------------------- PROTECTED METHODS ----------------------------*/
 /// prints the CSPBlockRngdMod

 void print( std::ostream & output ) const override {
  CSPBlockMod::print( output );
  output << "[ " << f_rng.first << ", " << f_rng.second << " )" << std::endl;
  }

/*---------------------------- PROTECTED FIELDS ----------------------------*/

 Block::Range f_rng;  ///< the Range

/*--------------------------------------------------------------------------*/

 };  // end( class( CSPBlockRngdMod ) )

/*--------------------------------------------------------------------------*/
/*------------------------- CLASS CSPBlockSbstMod --------------------------*/
/*--------------------------------------------------------------------------*/
/// derived from CSPBlockMod for the changes of a Subset

class CSPBlockSbstMod : public CSPBlockMod
{
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/

 public:

/*------------------------ CONSTRUCTOR & DESTRUCTOR ------------------------*/
 /// constructor: takes the CSPBlock, the type and the Subset, "consumed"

 CSPBlockSbstMod( CSPBlock * const fblock , int type , Block::Subset && nms )
  : CSPBlockMod( fblock , type ) , f_nms( std::move( nms ) ) {}

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// destructor, does nothing

 ~CSPBlockSbstMod() override = default;

/*----------------------- PUBLIC METHODS OF THE CLASS ----------------------*/
 /// returns the Subset, ordered increasingly

 [[nodiscard]] Block::c_Subset & nms( void ) const { return( f_nms ); }

/*---------------------- PROTECTED PART OF THE CLASS -----------------------*/

 protected:

/*--------------------------- PROTECTED METHODS ----------------------------*/
 /// prints the CSPBlockSbstMod

 void print( std::ostream & output ) const override {
  CSPBlockMod::print( output );
  output << "(# " << f_nms.size() << ")" << std::endl;
  }

/*---------------------------- PROTECTED FIELDS ----------------------------*/

 Block::Subset f_nms;  ///< the Subset

/*--------------------------------------------------------------------------*/

 };  // end( class( CSPBlockSbstMod ) )

/*--------------------------------------------------------------------------*/
/*-------------------------- CLASS CSPBlockChange --------------------------*/
/*--------------------------------------------------------------------------*/
/// a Change restricting or restoring the current domains of a CSPBlock
/** A CSPBlockChange changes the current domains of some variables of a
 * CSPBlock [see CSPBlock::chg_domains()], as a branching does: with the
 * value d_k given for the k-th variable v_k, the type eAssign makes the
 * domain of v_k the value d_k only (v_k = d_k), eRemove takes d_k out of it
 * (v_k != d_k), eSplitLE keeps only its values not larger than d_k
 * (v_k <= d_k) and eSplitGT only those larger than d_k (v_k > d_k); a
 * value d_k that is not in the domain leaves it empty under eAssign and
 * unchanged under eRemove. The type eSetDomain makes the domain of each v_k
 * the values given for it, which is what the undo of the others is.
 *
 * With doUndo, apply() returns the CSPBlockChange of type eSetDomain that
 * brings the domains back, which carries the whole state of before of each
 * variable: its domain, the domain beneath its view, its box, the fixings
 * of its ColVariable and of its indicators, and with a structure those of
 * the sub-Block holding it [see the class CSPBlock]. Applied, it writes
 * that state back as it is, rather than deriving it from the domains, so
 * that a sequence of CSPBlockChange and AbstractChange undone in the
 * reverse order gives back exactly the state of before; a part of the view
 * that the state has not, e.g., the box generated after it was saved, is
 * written from the domain as chg_domains() does. An exception is thrown,
 * and nothing changes, if the state does not match the CSPBlock. A
 * variable cannot be repeated.
 *
 * In netCDF a CSPBlockChange is a group with, besides the "type" of every
 * Change, the attribute "CSPBlockChange_type", the uint variable "Index"
 * along the dimension "NumVar", the variables, and the int variable "Value"
 * along the dimension "NumValues", the values: one per variable, or for
 * eSetDomain the domains one after the other, with the uint variable
 * "ValueStart" along "NumVar" saying where each starts; "Value" is absent
 * if there are no values. The state of an undo, if any, is the double
 * variable "State" along the dimension "NumState". */

class CSPBlockChange : public Change
{
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/

 public:

/*------------------------------ PUBLIC TYPES ------------------------------*/
 /// the types of CSPBlockChange

 enum CSPBlock_chg_type {
  eAssign = 0 ,  ///< v_k = d_k
  eRemove ,      ///< v_k != d_k
  eSplitLE ,     ///< v_k <= d_k
  eSplitGT ,     ///< v_k > d_k
  eSetDomain ,   ///< the domain of v_k is the values given
  eEmpty         ///< nothing, for the factory
  };

/*------------------------ CONSTRUCTOR & DESTRUCTOR ------------------------*/
 /// constructor: takes the type, the variables and the values, "consumed"
 /** Constructor: takes the type, the variables in \p nms and the values in
  * \p values, one per variable except for eSetDomain, whose values are the
  * domains one after the other, the k-th having \p sizes[ k ] values. */

 explicit CSPBlockChange( int type = eEmpty , Block::Subset && nms = {} ,
			  std::vector< int > && values = {} ,
			  std::vector< unsigned int > && sizes = {} )
  : f_type( type ) , f_nms( std::move( nms ) ) ,
    f_values( std::move( values ) ) , f_sizes( std::move( sizes ) ) {}

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// destructor, does nothing

 ~CSPBlockChange() override = default;

/*----------------------- PUBLIC METHODS OF THE CLASS ----------------------*/
 /// applies the CSPBlockChange to a CSPBlock, returning the undo if asked

 Change * apply( Block * block , bool doUndo = false ,
		 ModParam issueMod = eNoBlck ,
		 ModParam issueAMod = eNoBlck ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// reads the CSPBlockChange out of a netCDF group

 void deserialize( const netCDF::NcGroup & group ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// writes the CSPBlockChange into a netCDF group

 void serialize( netCDF::NcGroup & group ) const override;

 using Change::serialize;  // keep the other serialize() visible

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the type of the CSPBlockChange

 [[nodiscard]] int type( void ) const { return( f_type ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the variables

 [[nodiscard]] Block::c_Subset & nms( void ) const { return( f_nms ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the values

 [[nodiscard]] const std::vector< int > & values( void ) const {
  return( f_values );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the sizes of the domains (for eSetDomain)

 [[nodiscard]] const std::vector< unsigned int > & sizes( void ) const {
  return( f_sizes );
  }

/*---------------------- PROTECTED PART OF THE CLASS -----------------------*/

 protected:

/*--------------------------- PROTECTED METHODS ----------------------------*/
 /// prints the CSPBlockChange

 void print( std::ostream & output ) const override {
  static const char * name[] = { "assign " , "remove " , "split <= " ,
				 "split > " , "set domain " , "empty " };
  output << "CSPBlockChange[" << this << "]: "
	 << name[ ( f_type >= eAssign ) && ( f_type <= eEmpty ) ? f_type
				                                : eEmpty ]
	 << f_nms.size() << " variables" << std::endl;
  }

/*---------------------------- PROTECTED FIELDS ----------------------------*/

 int f_type;                         ///< the type

 Block::Subset f_nms;                ///< the variables

 std::vector< int > f_values;        ///< the values

 std::vector< unsigned int > f_sizes;  ///< the sizes of the domains

 /// the states of the variables that an undo writes back, if any [see
 /// apply()]
 std::vector< double > f_state;

/*------------------------ PRIVATE PART OF THE CLASS -----------------------*/

 private:

/*---------------------------- PRIVATE FIELDS ------------------------------*/

 SMSpp_insert_in_factory_h;

/*--------------------------------------------------------------------------*/

 };  // end( class( CSPBlockChange ) )

/** @} end( group( CSPBlock_CLASSES ) ) */

/*--------------------------------------------------------------------------*/

 }  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/

#endif  /* CSPBlock.h included */

/*--------------------------------------------------------------------------*/
/*-------------------------- End File CSPBlock.h ---------------------------*/
/*--------------------------------------------------------------------------*/
