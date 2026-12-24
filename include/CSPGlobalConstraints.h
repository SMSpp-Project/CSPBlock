/*--------------------------------------------------------------------------*/
/*----------------------- File CSPGlobalConstraints.h ----------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file for the *abstract* representation of the global constraints of
 * the CSPBlock [see CSPBlock.h]. The physical representation of the CSPBlock
 * is a compact catalogue of constraints, each a kind [see
 * CSPBlock::constraint_kind], a scope and some parameters; the abstract
 * representation of a global is a concrete :Constraint over the integer
 * ColVariable of the CSPBlock, giving two things: a verifier feasible(), by
 * which any Solver checks an assignment cheaply, and a linear relaxation, by
 * which a Solver that cannot digest the global natively still has a weak but
 * valid linear view of it.
 *
 * The verifier is the same one the physical representation already has: each
 * class here reuses CSPBlock::is_satisfied() for its constraint index, so the
 * abstract feasible() and the physical is_feasible() agree by construction.
 * The linear case of the catalogue (kLinear) is already an FRowConstraint and
 * is not here; the classes here are the global ones, i.e., AllDifferent,
 * Table (positive and negative), Element and Cumulative, plus NotEqual for a
 * kLinear with the kNE operator, which is not a single row, and
 * HalfReified, which ties a soft constraint to its binary ColVariable.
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

#ifndef __CSPGlobalConstraints
 #define __CSPGlobalConstraints
                      /* self-identification: #endif at the end of the file */

/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include <algorithm>
#include <list>
#include <stdexcept>
#include <vector>

#include "ColVariable.h"
#include "Constraint.h"
#include "FRowConstraint.h"
#include "LinearFunction.h"

/*--------------------------------------------------------------------------*/
/*------------------------------ NAMESPACE ---------------------------------*/
/*--------------------------------------------------------------------------*/

/// namespace for the Structured Modeling System++ (SMS++)
namespace SMSpp_di_unipi_it
{
/*--------------------------------------------------------------------------*/
/*-------------------------------- CLASSES ---------------------------------*/
/*--------------------------------------------------------------------------*/
/** @defgroup CSPGlobalConstraints_CLASSES Classes in CSPGlobalConstraints.h
 *  @{ */

class CSPBlock;  // forward declaration: the owner of the constraints

/*--------------------------------------------------------------------------*/
/*--------------------------- CLASS CSPConstraint --------------------------*/
/*--------------------------------------------------------------------------*/
/// base class of the abstract global constraints of a CSPBlock
/** The CSPConstraint class is the common base of the abstract global
 * constraints of a CSPBlock [see CSPBlock.h]. It is a concrete :Constraint
 * over a fixed set of integer ColVariable, the scope of the global, and it
 * implements the :Constraint interface by delegating to the physical
 * representation: compute() reads the values of the ColVariable of the
 * CSPBlock, hands them to CSPBlock::is_satisfied() for the constraint index
 * this stands for, and stores the answer, which feasible() returns. The
 * abstract verifier is thus the physical one, so the two never disagree.
 *
 * Each derived class differs only in its linear relaxation, lin_relaxation()
 * [see the derived classes]: a cheap, standard linearization where one is at
 * hand, an empty list otherwise.
 * The verifier is in the base, since is_satisfied() already dispatches on the
 * kind; a derived class exists so that a Solver can tell the globals apart
 * and so that each carries its own relaxation.
 *
 * The scope is given once, at set_data(), and is not meant to change: the
 * single pure virtual of ThinVarDepInterface that would change it,
 * remove_variable(), throws. */

class CSPConstraint : public Constraint
{
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/

 public:

/*------------------------------ PUBLIC TYPES ------------------------------*/
 /// the type of the vector of (pointers to) the ColVariable of the scope

 using v_var_ptr = std::vector< ColVariable * >;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// virtualized concrete iterator over the "active" ColVariable
 /** A concrete class deriving from ThinVarDepInterface::v_iterator for
  * sifting through the "active" ColVariable of the constraint, i.e., the
  * distinct variables of its scope, held as a vector of pointers. */

 class v_iterator : public ThinVarDepInterface::v_iterator {
  public:

  explicit v_iterator( v_var_ptr::iterator itr ) : itr_( itr ) {}
  v_iterator * clone( void ) override { return( new v_iterator( itr_ ) ); }
  void operator++( void ) final { ++itr_; }
  reference operator*( void ) const final { return( **itr_ ); }
  pointer operator->( void ) const final { return( *itr_ ); }
  bool operator==( const ThinVarDepInterface::v_iterator & rhs ) const final {
   const auto * tmp =
   #ifdef NDEBUG
    static_cast< const CSPConstraint::v_iterator * >( & rhs );
    return( itr_ == tmp->itr_ );
   #else
    dynamic_cast< const CSPConstraint::v_iterator * >( & rhs );
    return( tmp ? itr_ == tmp->itr_ : false );
   #endif
   }
  bool operator!=( const ThinVarDepInterface::v_iterator & rhs ) const final {
   const auto * tmp =
   #ifdef NDEBUG
    static_cast< const CSPConstraint::v_iterator * >( & rhs );
    return( itr_ != tmp->itr_ );
   #else
    dynamic_cast< const CSPConstraint::v_iterator * >( & rhs );
    return( tmp ? itr_ != tmp->itr_ : true );
   #endif
   }

  private:

  v_var_ptr::iterator itr_;
  };

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// virtualized concrete const_iterator over the "active" ColVariable

 class v_const_iterator : public ThinVarDepInterface::v_const_iterator {
  public:

  explicit v_const_iterator( v_var_ptr::const_iterator itr ) : itr_( itr ) {}
  v_const_iterator * clone( void ) override {
   return( new v_const_iterator( itr_ ) );
   }
  void operator++( void ) final { ++itr_; }
  reference operator*( void ) const final { return( **itr_ ); }
  pointer operator->( void ) const final { return( *itr_ ); }
  bool operator==( const ThinVarDepInterface::v_const_iterator & rhs )
   const final {
   const auto * tmp =
   #ifdef NDEBUG
    static_cast< const CSPConstraint::v_const_iterator * >( & rhs );
    return( itr_ == tmp->itr_ );
   #else
    dynamic_cast< const CSPConstraint::v_const_iterator * >( & rhs );
    return( tmp ? itr_ == tmp->itr_ : false );
   #endif
   }
  bool operator!=( const ThinVarDepInterface::v_const_iterator & rhs )
   const final {
   const auto * tmp =
   #ifdef NDEBUG
    static_cast< const CSPConstraint::v_const_iterator * >( & rhs );
    return( itr_ != tmp->itr_ );
   #else
    dynamic_cast< const CSPConstraint::v_const_iterator * >( & rhs );
    return( tmp ? itr_ != tmp->itr_ : true );
   #endif
   }

  private:

  v_var_ptr::const_iterator itr_;
  };

/*------------------------ CONSTRUCTOR & DESTRUCTOR ------------------------*/
 /// constructor: takes the Block the constraint belongs to

 explicit CSPConstraint( Block * fblock = nullptr ) : Constraint( fblock ) {}

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// destructor: unregisters from the ColVariable of the scope

 ~CSPConstraint() override { unregister_vars(); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// "rough destructor": does not unregister from the ColVariable
 /** As in the other :Constraint, clear() empties the scope without taking
  * the constraint out of the active list of its ColVariable, which is what
  * is wanted when the ColVariable are being destroyed anyway. */

 void clear( void ) override { f_var.clear(); }

/*-------------------------- OTHER INITIALIZATIONS -------------------------*/
 /// sets the CSPBlock, the constraint index and the scope, and registers
 /** Sets the CSPBlock \p csp this constraint stands for, the index \p k of
  * the constraint in its physical catalogue and the distinct ColVariable of
  * its scope, in \p vars, registering the constraint as active on each of
  * them. It is meant to be called once, by the CSPBlock that builds the
  * abstract representation. */

 void set_data( CSPBlock * csp , Index k , v_var_ptr && vars ) {
  unregister_vars();
  f_csp = csp;
  f_k = k;
  f_var = std::move( vars );
  for( auto v : f_var )
   v->add_active( this );
  }

/*------------ METHODS DESCRIBING THE BEHAVIOR OF THE Constraint -----------*/
 /// evaluates the constraint through the physical verifier of the CSPBlock
 /** Reads the values of all the ColVariable of the CSPBlock, rounds them to
  * integers, and stores whether CSPBlock::is_satisfied() holds for the
  * constraint index this stands for; feasible() then returns it. Defined in
  * CSPBlock.cpp, where the CSPBlock is a complete type. */

 int compute( bool changedvars = true ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns true if the constraint was satisfied at the last compute()

 [[nodiscard]] bool feasible( void ) const override { return( f_feasible ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the linear relaxation of the constraint, as FRowConstraint
 /** Returns the linear relaxation of the constraint as a list of newly
  * allocated FRowConstraint over the ColVariable of the scope, which become
  * property of the caller, i.e., the caller deletes them. The base returns
  * an empty list, i.e., no linear view; the derived classes override it
  * where a cheap, valid linearization is at hand [see them]. */

 [[nodiscard]] virtual std::list< FRowConstraint * > lin_relaxation( void )
  const { return( std::list< FRowConstraint * >() ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// returns the index of the constraint in the physical catalogue

 [[nodiscard]] Index get_constraint_index( void ) const { return( f_k ); }

/*------- METHODS FOR HANDLING THE "ACTIVE" Variable IN THE Constraint -----*/

 [[nodiscard]] Index get_num_active_var( void ) const override {
  return( f_var.size() );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

 Index is_active( const Variable * var ) const override {
  const auto it = std::find( f_var.begin() , f_var.end() , var );
  return( it != f_var.end() ? Index( it - f_var.begin() ) : Inf< Index >() );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

 [[nodiscard]] Variable * get_active_var( Index i ) const override {
  return( i < f_var.size() ? f_var[ i ] : nullptr );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

 v_iterator * v_begin( void ) override {
  return( new CSPConstraint::v_iterator( f_var.begin() ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

 [[nodiscard]] v_const_iterator * v_begin( void ) const override {
  return( new CSPConstraint::v_const_iterator( f_var.begin() ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

 v_iterator * v_end( void ) override {
  return( new CSPConstraint::v_iterator( f_var.end() ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

 [[nodiscard]] v_const_iterator * v_end( void ) const override {
  return( new CSPConstraint::v_const_iterator( f_var.end() ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// the scope is fixed: removing a variable is not supported, it throws

 void remove_variable( Index i , ModParam issueMod = eModBlck ) override {
  throw( std::logic_error( "CSPConstraint::remove_variable: the scope of an "
			   "abstract global constraint is fixed" ) );
  }

/*---------------------- PROTECTED PART OF THE CLASS -----------------------*/

 protected:

/*--------------------------- PROTECTED METHODS ----------------------------*/
 /// takes the constraint out of the active list of each of its ColVariable

 void unregister_vars( void ) {
  for( auto v : f_var )
   v->remove_active( this );
  f_var.clear();
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// prints the constraint

 void print( std::ostream & output ) const override {
  output << "CSPConstraint [" << this << "] of Block [" << get_Block()
	 << "], index " << f_k << ", " << f_var.size() << " active variables"
	 << std::endl;
  }

/*---------------------------- PROTECTED FIELDS ----------------------------*/

 CSPBlock * f_csp = nullptr;  ///< the CSPBlock this constraint stands for

 Index f_k = 0;               ///< the index of the constraint in the block

 v_var_ptr f_var;             ///< the distinct ColVariable of the scope

 bool f_feasible = false;     ///< the answer of the last compute()

/*--------------------------------------------------------------------------*/

 };  // end( class( CSPConstraint ) )

/*--------------------------------------------------------------------------*/
/*----------------------- CLASS AllDifferentConstraint ---------------------*/
/*--------------------------------------------------------------------------*/
/// the abstract form of a kAllDifferent constraint
/** The variables of the scope must take pairwise different values. The
 * verifier is the base one; the linear relaxation is the "sum" bound. Let
 * \f$x_1, \ldots, x_k\f$ be the distinct variables of the scope and
 * \f$v_1 < v_2 < \ldots < v_p\f$ the distinct values of the union of their
 * current domains: if \f$p \geq k\f$, the relaxation is the single
 * FRowConstraint
 * \f[
 *   \sum_{j = 1}^k v_j \;\leq\; \sum_{i = 1}^k x_i \;\leq\;
 *   \sum_{j = 1}^k v_{p - j + 1} \;,
 * \f]
 * which is weak but valid, and far cheaper than the pairwise big-M or the
 * clique inequalities [see H.P. Williams, H. Yan, "Representations of the
 * all_different predicate of constraint satisfaction in integer
 * programming", INFORMS Journal on Computing 13(2), 96-103, 2001,
 * doi:10.1287/ijoc.13.2.96.10515]. If \f$p < k\f$ the constraint is
 * infeasible by the pigeonhole principle, and the relaxation is the single
 * row \f$1 \leq \sum_{i = 1}^k x_i \leq 0\f$, which no point satisfies,
 * so that it witnesses the infeasibility rather than dropping it. */

class AllDifferentConstraint : public CSPConstraint
{
 public:

 explicit AllDifferentConstraint( Block * fblock = nullptr )
  : CSPConstraint( fblock ) {}

 ~AllDifferentConstraint() override = default;

 [[nodiscard]] std::list< FRowConstraint * > lin_relaxation( void )
  const override;

 };  // end( class( AllDifferentConstraint ) )

/*--------------------------------------------------------------------------*/
/*-------------------------- CLASS TableConstraint -------------------------*/
/*--------------------------------------------------------------------------*/
/// the abstract form of a kExtension or kConflicts constraint
/** The values of the scope must be one of the tuples (kExtension) or none of
 * them (kConflicts). The verifier is the base one. For a positive table
 * (kExtension) with the tuples \f$t^1, \ldots, t^q\f$ the linear relaxation
 * is the per-variable box: for each distinct variable \f$x\f$ of the scope,
 * at the positions \f$J_x\f$ of the scope, the FRowConstraint
 * \f[
 *   \min_{h , j \in J_x} t^h_j \;\leq\; x \;\leq\;
 *   \max_{h , j \in J_x} t^h_j \;.
 * \f]
 * It is a necessary condition (every tuple lies in it), weak but valid and
 * with no auxiliary variable, far cheaper than the convex hull of the table.
 * For a negative table (kConflicts) the feasible region is not convex and
 * the box would not be valid, so the relaxation is empty. */

class TableConstraint : public CSPConstraint
{
 public:

 explicit TableConstraint( Block * fblock = nullptr )
  : CSPConstraint( fblock ) {}

 ~TableConstraint() override = default;

 [[nodiscard]] std::list< FRowConstraint * > lin_relaxation( void )
  const override;

 };  // end( class( TableConstraint ) )

/*--------------------------------------------------------------------------*/
/*------------------------- CLASS ElementConstraint ------------------------*/
/*--------------------------------------------------------------------------*/
/// the abstract form of a kElement constraint
/** With the scope \f$( i , z , x_0 , \ldots , x_{k - 1} )\f$ and offset
 * \f$o\f$, the index variable \f$i\f$ selects \f$x_{i - o}\f$ and forces
 * it equal to \f$z\f$. The verifier is the base one. A valid linear
 * relaxation needs an indicator or a big-M per entry (\f$z - x_j = 0\f$ when
 * \f$i = o + j\f$), i.e., auxiliary variables, so the relaxation is
 * empty. */

class ElementConstraint : public CSPConstraint
{
 public:

 explicit ElementConstraint( Block * fblock = nullptr )
  : CSPConstraint( fblock ) {}

 ~ElementConstraint() override = default;

 };  // end( class( ElementConstraint ) )

/*--------------------------------------------------------------------------*/
/*------------------------ CLASS CumulativeConstraint ----------------------*/
/*--------------------------------------------------------------------------*/
/// the abstract form of a kCumulative constraint
/** At every time t the resource used by the tasks running at t is at most the
 * capacity. The verifier is the base one. A valid linear relaxation is the
 * time-indexed or the energetic-reasoning formulation, neither of which is
 * cheap and both of which need auxiliary variables, so the relaxation is
 * empty. */

class CumulativeConstraint : public CSPConstraint
{
 public:

 explicit CumulativeConstraint( Block * fblock = nullptr )
  : CSPConstraint( fblock ) {}

 ~CumulativeConstraint() override = default;

 };  // end( class( CumulativeConstraint ) )

/*--------------------------------------------------------------------------*/
/*------------------------- CLASS NotEqualConstraint -----------------------*/
/*--------------------------------------------------------------------------*/
/// the abstract form of a kLinear constraint with the kNE operator
/** A kLinear constraint with the kLE or the kEQ operator is a single
 * FRowConstraint and is built directly by the CSPBlock, without a class here;
 * one with the kNE operator, \f$\sum_i a_i v_i \neq b\f$, is not a single row
 * (its feasible region is not convex), so it is kept as an abstract verifier
 * here. The verifier is the base one; a linear view is the disjunction
 * \f$\sum_i a_i v_i \leq b - 1 \vee \sum_i a_i v_i \geq b + 1\f$, which
 * needs an auxiliary binary variable, so the relaxation is empty. */

class NotEqualConstraint : public CSPConstraint
{
 public:

 explicit NotEqualConstraint( Block * fblock = nullptr )
  : CSPConstraint( fblock ) {}

 ~NotEqualConstraint() override = default;

 };  // end( class( NotEqualConstraint ) )

/*--------------------------------------------------------------------------*/
/*----------------------- CLASS HalfReifiedConstraint ----------------------*/
/*--------------------------------------------------------------------------*/
/// the half reification of a soft constraint by its binary ColVariable
/** A soft constraint \f$T_k\f$ of weight \f$w_k\f$ has in the abstract
 * representation a binary ColVariable \f$b_k\f$, worth \f$w_k (1 - b_k)\f$
 * in the Objective, and this :Constraint, the half reification
 * \f$b_k = 1 \Rightarrow T_k\f$ [see CSPBlock]. Its ColVariable are the
 * distinct ones of the scope of \f$T_k\f$, followed by \f$b_k\f$, the last
 * one; it is satisfied if \f$b_k\f$ is 0, rounded to the nearest integer,
 * or if \f$T_k\f$ holds at the values of the scope. As for the kinds of
 * \f$T_k\f$ without a linear relaxation, there is none. */

class HalfReifiedConstraint : public CSPConstraint
{
 public:

 explicit HalfReifiedConstraint( Block * fblock = nullptr )
  : CSPConstraint( fblock ) {}

 ~HalfReifiedConstraint() override = default;

 /// evaluates \f$b_k = 1 \Rightarrow T_k\f$ [see CSPConstraint::compute()]

 int compute( bool changedvars = true ) override;

 /// returns the binary ColVariable \f$b_k\f$, the last one

 [[nodiscard]] ColVariable * indicator( void ) const {
  return( f_var.empty() ? nullptr : f_var.back() );
  }

 };  // end( class( HalfReifiedConstraint ) )

/** @} end( group( CSPGlobalConstraints_CLASSES ) ) */

/*--------------------------------------------------------------------------*/

 }  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/

#endif  /* CSPGlobalConstraints.h included */

/*--------------------------------------------------------------------------*/
/*--------------------- End File CSPGlobalConstraints.h --------------------*/
/*--------------------------------------------------------------------------*/
