/*--------------------------------------------------------------------------*/
/*--------------------------- File CSPBlock.cpp ----------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of the CSPBlock class, of its FlatZinc reader and writer,
 * and of the CSPBlockChange class.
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
#include <cassert>
#include <cctype>
#include <climits>
#include <cmath>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <numeric>
#include <sstream>
#include <type_traits>

#include "C05Function.h"
#include "ColVariableSolution.h"
#include "CSPBlock.h"

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

/*--------------------------------------------------------------------------*/
/*----------------------------- STATIC MEMBERS -----------------------------*/
/*--------------------------------------------------------------------------*/

// register CSPBlock in the Block factory

SMSpp_insert_in_factory_cpp_1( CSPBlock );

// register CSPBlockChange in the Change factory

SMSpp_insert_in_factory_cpp_1( CSPBlockChange );

/*--------------------------------------------------------------------------*/
/*---------------------------- LOCAL FUNCTIONS -----------------------------*/
/*--------------------------------------------------------------------------*/

namespace {

/// sorts the values and keeps each once

void sort_unique( CSPBlock::v_int & v )
{
 std::sort( v.begin() , v.end() );
 v.erase( std::unique( v.begin() , v.end() ) , v.end() );
 }

/*--------------------------------------------------------------------------*/
/// the ragged rows as a vector of entries and a vector of starts

std::pair< CSPBlock::v_int , std::vector< std::size_t > > flatten(
					      CSPBlock::v_v_int && rows )
{
 std::pair< CSPBlock::v_int , std::vector< std::size_t > > f;
 std::size_t tot = 0;
 for( const auto & r : rows )
  tot += r.size();
 f.first.reserve( tot );
 f.second.reserve( rows.size() + 1 );
 f.second.push_back( 0 );
 for( auto & r : rows ) {
  f.first.insert( f.first.end() , r.begin() , r.end() );
  f.second.push_back( f.first.size() );
  CSPBlock::v_int().swap( r );  // its memory goes at once
  }
 return( f );
 }

/*--------------------------------------------------------------------------*/
/// writes rows of int as entries over a dimension and starts over \p rows

void put_ragged( netCDF::NcGroup & group , const CSPBlock::RaggedArray & r ,
		 const std::string & name , const std::string & dim ,
		 const netCDF::NcDim & rows )
{
 if( r.values().empty() )  // all the rows are empty
  return;
 auto d = group.addDim( dim , r.values().size() );
 group.addVar( name , netCDF::NcInt() , d ).putVar( r.values().data() );
 std::vector< unsigned int > start( r.starts().begin() ,
				    r.starts().end() - 1 );
 group.addVar( name + "Start" , netCDF::NcUint() , rows ).putVar(
							     start.data() );
 }

/*--------------------------------------------------------------------------*/
/// reads \p n rows of int written by put_ragged()

void get_ragged( const netCDF::NcGroup & group , CSPBlock::RaggedArray & r ,
		 const std::string & name , std::size_t n )
{
 auto v = group.getVar( name );
 auto s = group.getVar( name + "Start" );
 if( v.isNull() != s.isNull() )
  throw( std::invalid_argument( "CSPBlock::deserialize: " + name + " and " +
				name + "Start must be both there or neither"
				) );
 if( v.isNull() ) {  // all the rows are empty
  r.assign( {} , std::vector< std::size_t >( n + 1 , 0 ) );
  return;
  }
 if( ( v.getDimCount() != 1 ) || ( s.getDimCount() != 1 ) ||
     ( s.getDim( 0 ).getSize() != n ) )
  throw( std::invalid_argument( "CSPBlock::deserialize: " + name +
				"Start must have one element per row" ) );
 CSPBlock::v_int val( v.getDim( 0 ).getSize() );
 if( ! val.empty() )
  v.getVar( val.data() );
 std::vector< unsigned int > st( n );
 if( n )
  s.getVar( st.data() );
 std::vector< std::size_t > start( st.begin() , st.end() );
 start.push_back( val.size() );
 r.assign( std::move( val ) , std::move( start ) );
 }

/*--------------------------------------------------------------------------*/
/// reads a 0/1 ubyte variable over a dimension of size \p n, all 1 if absent

void get_flags( const netCDF::NcGroup & group , CSPBlock::v_flag & f ,
		const std::string & name , std::size_t n )
{
 f.assign( n , 1 );
 auto v = group.getVar( name );
 if( v.isNull() || ( ! n ) )
  return;
 if( ( v.getDimCount() != 1 ) || ( v.getDim( 0 ).getSize() != n ) )
  throw( std::invalid_argument( "CSPBlock::deserialize: " + name +
				" has the wrong size" ) );
 v.getVar( f.data() );
 for( auto & x : f )
  x = ( x != 0 );
 }

/*--------------------------------------------------------------------------*/
/// reads a double variable over a dimension of size \p n, \p dflt if absent

void get_doubles( const netCDF::NcGroup & group , CSPBlock::v_dbl & f ,
		  const std::string & name , std::size_t n , double dflt )
{
 f.assign( n , dflt );
 auto v = group.getVar( name );
 if( v.isNull() || ( ! n ) )
  return;
 if( ( v.getDimCount() != 1 ) || ( v.getDim( 0 ).getSize() != n ) )
  throw( std::invalid_argument( "CSPBlock::deserialize: " + name +
				" has the wrong size" ) );
 v.getVar( f.data() );
 }

/*--------------------------------------------------------------------------*/
/// what a change of the weight from \p old to \p w does

Modification::ModConcern weight_changes( double old , double w )
{
 const double inf = Inf< double >();
 if( ( old == inf ) == ( w == inf ) )
  return( Modification::ePhysObj );
 return( Modification::ePhysObj | Modification::eModCnsSide |
	 ( w == inf ? Modification::eRegnShrink : Modification::eRegnGrow ) );
 }

/*--------------------------------------------------------------------------*/
/// sorts the Subset \p nms, and the elements of \p v along with it

template< class T >
void sort_along( Block::Subset & nms , std::vector< T > & v )
{
 std::vector< std::size_t > p( nms.size() );
 std::iota( p.begin() , p.end() , 0 );
 std::sort( p.begin() , p.end() , [ & ]( auto a , auto b ) {
  return( nms[ a ] < nms[ b ] ); } );
 Block::Subset sn( nms.size() );
 std::vector< T > sv;
 sv.reserve( nms.size() );
 for( std::size_t k = 0 ; k < p.size() ; ++k ) {
  sn[ k ] = nms[ p[ k ] ];
  sv.push_back( std::move( v[ p[ k ] ] ) );
  }
 nms = std::move( sn );
 v = std::move( sv );
 }

/*--------------------------------------------------------------------------*/
/// throws if the ordered Subset \p nms is repeated or is not below \p n

void check_subset( const Block::Subset & nms , std::size_t n ,
		   const std::string & who , const char * what )
{
 for( std::size_t k = 0 ; k < nms.size() ; ++k ) {
  if( nms[ k ] >= n )
   throw( std::invalid_argument( who + ": " + what + " " +
				 std::to_string( nms[ k ] ) +
				 " does not exist" ) );
  if( k && ( nms[ k ] == nms[ k - 1 ] ) )
   throw( std::invalid_argument( who + ": " + what + " " +
				 std::to_string( nms[ k ] ) + " repeated" ) );
  }
 }

/*--------------------------------------------------------------------------*/
/*----------------------------- FlatZinc reader ----------------------------*/
/*--------------------------------------------------------------------------*/
/// a token of FlatZinc: an int, a float, a name, a string or a symbol

struct Token {
 enum { kInt , kFloat , kName , kString , kSym } t;
 std::string s;     ///< the name, the string or the symbol
 long long i = 0;   ///< the int
 double d = 0;      ///< the float (also set for an int)
 };

/*--------------------------------------------------------------------------*/
/// an expression of FlatZinc

struct Expr {
 enum { kInt , kFloat , kName , kString , kArray , kSet , kRange , kCall } t;
 long long i = 0 , hi = 0;   ///< the int, or the range i .. hi
 double d = 0;               ///< the float (also set for an int)
 std::string s;              ///< the name, of a call too, or the string
 std::vector< Expr > e;      ///< the elements, or the arguments of a call
 };

/*--------------------------------------------------------------------------*/
/// the reader of the FlatZinc statements into a CSPBlock

class FznReader {
 public:
 using v_int = CSPBlock::v_int;
 using v_v_int = CSPBlock::v_v_int;

 /// reads the whole input
 explicit FznReader( std::istream & in ) {
  std::string text( ( std::istreambuf_iterator< char >( in ) ) ,
		    std::istreambuf_iterator< char >() );
  tokenize( text );
  while( f_p < f_tok.size() )
   statement();
  }

 v_v_int universes;   ///< the universe of each variable
 v_v_int domains;     ///< the current domain of each variable
 std::vector< CSPBlock::v_dbl > costs;  ///< the costs, empty if none
 v_int groups;        ///< the group of each variable, -1 if none
 v_int kinds;         ///< the kind of each constraint
 v_v_int scopes;      ///< the scope of each constraint
 v_v_int params;      ///< the parameters of each constraint
 CSPBlock::v_dbl weights;  ///< the weight of each constraint
 CSPBlock::v_flag active;  ///< the activity of each constraint
 int obj_var = -1;    ///< the variable of the solve item, if any
 int obj_sign = 0;    ///< 1 to minimize it, -1 to maximize it
 std::string search;  ///< the annotations of the solve item, if any

 private:
 static constexpr long long kMaxValues = 1 << 24;  ///< values of a range

 [[noreturn]] void fail( const std::string & what ) const {
  throw( std::invalid_argument( "CSPBlock::load: " + what ) );
  }

 /*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// splits the text into tokens, the comments left out
 void tokenize( const std::string & s ) {
  std::size_t i = 0;
  while( i < s.size() ) {
   const char c = s[ i ];
   if( std::isspace( static_cast< unsigned char >( c ) ) ) { ++i; continue; }
   if( c == '%' ) {
    while( ( i < s.size() ) && ( s[ i ] != '\n' ) )
     ++i;
    continue;
    }
   Token t;
   if( c == '"' ) {
    std::size_t j = i + 1;
    while( ( j < s.size() ) && ( s[ j ] != '"' ) )
     j += ( s[ j ] == '\\' ) ? 2 : 1;
    if( j >= s.size() )
     fail( "unterminated string" );
    t.t = Token::kString;
    t.s = s.substr( i + 1 , j - i - 1 );
    i = j + 1;
    }
   else
    if( std::isdigit( static_cast< unsigned char >( c ) ) ||
	( ( c == '-' ) && ( i + 1 < s.size() ) &&
	  std::isdigit( static_cast< unsigned char >( s[ i + 1 ] ) ) ) ) {
     std::size_t j = i + 1;
     while( ( j < s.size() ) &&
	    std::isdigit( static_cast< unsigned char >( s[ j ] ) ) )
      ++j;
     bool flt = false;
     if( ( j + 1 < s.size() ) && ( s[ j ] == '.' ) &&
	 std::isdigit( static_cast< unsigned char >( s[ j + 1 ] ) ) ) {
      flt = true;  // a fraction, not the .. of a range
      for( ++j ; ( j < s.size() ) &&
	     std::isdigit( static_cast< unsigned char >( s[ j ] ) ) ; )
       ++j;
      }
     if( ( j < s.size() ) && ( ( s[ j ] == 'e' ) || ( s[ j ] == 'E' ) ) ) {
      std::size_t k = j + 1;
      if( ( k < s.size() ) && ( ( s[ k ] == '+' ) || ( s[ k ] == '-' ) ) )
       ++k;
      if( ( k < s.size() ) &&
	  std::isdigit( static_cast< unsigned char >( s[ k ] ) ) ) {
       flt = true;
       for( j = k ; ( j < s.size() ) &&
	      std::isdigit( static_cast< unsigned char >( s[ j ] ) ) ; )
	++j;
       }
      }
     const std::string num = s.substr( i , j - i );
     try {
      if( flt ) {
       t.t = Token::kFloat;
       t.d = std::stod( num );
       }
      else {
       t.t = Token::kInt;
       t.i = std::stoll( num );
       t.d = double( t.i );
       }
      }
     catch( std::exception & ) {
      fail( "number " + num + " out of range" );
      }
     i = j;
     }
    else
     if( std::isalpha( static_cast< unsigned char >( c ) ) || ( c == '_' ) ) {
      std::size_t j = i + 1;
      while( ( j < s.size() ) &&
	     ( std::isalnum( static_cast< unsigned char >( s[ j ] ) ) ||
	       ( s[ j ] == '_' ) ) )
       ++j;
      t.t = Token::kName;
      t.s = s.substr( i , j - i );
      i = j;
      }
     else {
      t.t = Token::kSym;
      if( ( ( c == ':' ) || ( c == '.' ) ) && ( i + 1 < s.size() ) &&
	  ( s[ i + 1 ] == c ) ) {
       t.s = std::string( 2 , c );
       i += 2;
       }
      else {
       if( std::string( "[](){},:=;" ).find( c ) == std::string::npos )
	fail( std::string( "unexpected character '" ) + c + "'" );
       t.s = std::string( 1 , c );
       ++i;
       }
      }
   f_tok.push_back( std::move( t ) );
   }
  }

 /*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// true if the current token is the symbol \p sym
 bool is_sym( const char * sym ) const {
  return( ( f_p < f_tok.size() ) && ( f_tok[ f_p ].t == Token::kSym ) &&
	  ( f_tok[ f_p ].s == sym ) );
  }

 /// true if the current token is the name \p nm
 bool is_name( const char * nm ) const {
  return( ( f_p < f_tok.size() ) && ( f_tok[ f_p ].t == Token::kName ) &&
	  ( f_tok[ f_p ].s == nm ) );
  }

 /// consumes the symbol \p sym, which must be there
 void expect( const char * sym ) {
  if( ! is_sym( sym ) )
   fail( std::string( "'" ) + sym + "' expected" +
	 ( f_p < f_tok.size() ? " before '" + f_tok[ f_p ].s + "'" : "" ) );
  ++f_p;
  }

 /// consumes a name, which must be there, and returns it
 std::string name( void ) {
  if( ( f_p >= f_tok.size() ) || ( f_tok[ f_p ].t != Token::kName ) )
   fail( "a name expected" );
  return( f_tok[ f_p++ ].s );
  }

 /*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// reads an expression
 Expr expr( void ) {
  if( f_p >= f_tok.size() )
   fail( "unexpected end of the input" );
  Expr x;
  const Token & t = f_tok[ f_p++ ];
  switch( t.t ) {
   case( Token::kInt ):
    x.t = Expr::kInt;
    x.i = t.i;
    x.d = t.d;
    if( is_sym( ".." ) ) {
     ++f_p;
     if( ( f_p >= f_tok.size() ) || ( f_tok[ f_p ].t != Token::kInt ) )
      fail( "an int expected after '..'" );
     x.t = Expr::kRange;
     x.hi = f_tok[ f_p++ ].i;
     }
    return( x );
   case( Token::kFloat ):
    x.t = Expr::kFloat;
    x.d = t.d;
    return( x );
   case( Token::kString ):
    x.t = Expr::kString;
    x.s = t.s;
    return( x );
   case( Token::kName ):
    if( ( t.s == "true" ) || ( t.s == "false" ) ) {
     x.t = Expr::kInt;
     x.i = ( t.s == "true" );
     x.d = double( x.i );
     return( x );
     }
    x.s = t.s;
    if( is_sym( "(" ) ) {
     x.t = Expr::kCall;
     ++f_p;
     x.e = list( ")" );
     }
    else
     x.t = Expr::kName;
    return( x );
   default:
    if( t.s == "[" ) {
     x.t = Expr::kArray;
     x.e = list( "]" );
     return( x );
     }
    if( t.s == "{" ) {
     x.t = Expr::kSet;
     x.e = list( "}" );
     return( x );
     }
    fail( "unexpected '" + t.s + "'" );
   }
  }

 /// reads the expressions separated by commas up to the symbol \p close
 std::vector< Expr > list( const char * close ) {
  std::vector< Expr > v;
  if( is_sym( close ) ) {
   ++f_p;
   return( v );
   }
  for( ; ; ) {
   v.push_back( expr() );
   if( is_sym( close ) ) {
    ++f_p;
    return( v );
    }
   expect( "," );
   }
  }

 /// reads the annotations, if any
 std::vector< Expr > annotations( void ) {
  std::vector< Expr > v;
  while( is_sym( "::" ) ) {
   ++f_p;
   v.push_back( expr() );
   }
  return( v );
  }

 /*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// the int of an expression: an int or a parameter
 long long int1( const Expr & x ) const {
  if( x.t == Expr::kInt )
   return( x.i );
  if( x.t == Expr::kName ) {
   auto it = m_par.find( x.s );
   if( it != m_par.end() )
    return( it->second );
   }
  fail( "an int expected" );
  }

 /// an int that fits an int
 int to_int( long long v ) const {
  if( ( v < INT_MIN ) || ( v > INT_MAX ) )
   fail( "value " + std::to_string( v ) + " out of the range of int" );
  return( int( v ) );
  }

 /// the ints of an expression: an array of ints or of parameters, or an
 /// array parameter
 v_int ints( const Expr & x ) const {
  if( x.t == Expr::kName ) {
   auto it = m_par_array.find( x.s );
   if( it == m_par_array.end() )
    fail( "array of int " + x.s + " not declared" );
   return( it->second );
   }
  if( x.t != Expr::kArray )
   fail( "an array of int expected" );
  v_int v;
  v.reserve( x.e.size() );
  for( const auto & y : x.e )
   v.push_back( to_int( int1( y ) ) );
  return( v );
  }

 /// the values of a set: a range or a set of ints
 v_int set( const Expr & x ) const {
  v_int v;
  if( x.t == Expr::kRange ) {
   if( x.hi - x.i >= kMaxValues )
    fail( "range " + std::to_string( x.i ) + ".." + std::to_string( x.hi ) +
	  " too large" );
   for( long long d = x.i ; d <= x.hi ; ++d )
    v.push_back( to_int( d ) );
   return( v );
   }
  if( x.t == Expr::kSet )
   for( const auto & y : x.e )
    if( y.t == Expr::kRange ) {
     auto r = set( y );
     v.insert( v.end() , r.begin() , r.end() );
     }
    else
     v.push_back( to_int( int1( y ) ) );
  else
   if( x.t == Expr::kName ) {
    auto it = m_par_set.find( x.s );
    if( it == m_par_set.end() )
     fail( "set " + x.s + " not declared" );
    return( it->second );
    }
   else
    fail( "a set of int expected" );
  sort_unique( v );
  return( v );
  }

 /// a term of an array of variables: a variable (>= 0), or a value
 struct Term { int var; long long val; };

 /// the term of an expression where a variable is expected
 Term term( const Expr & x ) const {
  if( x.t == Expr::kName ) {
   auto it = m_var.find( x.s );
   if( it != m_var.end() )
    return( Term{ it->second , 0 } );
   auto p = m_par.find( x.s );
   if( p != m_par.end() )
    return( Term{ -1 , p->second } );
   fail( "variable " + x.s + " not declared" );
   }
  return( Term{ -1 , int1( x ) } );
  }

 /// the terms of an array of variables, or of an array variable
 std::vector< Term > terms( const Expr & x ) const {
  if( x.t == Expr::kName ) {
   auto it = m_var_array.find( x.s );
   if( it != m_var_array.end() )
    return( it->second );
   auto p = m_par_array.find( x.s );
   if( p != m_par_array.end() ) {
    std::vector< Term > v;
    for( auto d : p->second )
     v.push_back( { -1 , d } );
    return( v );
    }
   fail( "array " + x.s + " not declared" );
   }
  if( x.t != Expr::kArray )
   fail( "an array of variables expected" );
  std::vector< Term > v;
  v.reserve( x.e.size() );
  for( const auto & y : x.e )
   v.push_back( term( y ) );
  return( v );
  }

 /// the variable of a term, a value being the variable of that value only
 int var( const Term & t ) {
  if( t.var >= 0 )
   return( t.var );
  const int d = to_int( t.val );
  auto it = m_fixed.find( d );
  if( it != m_fixed.end() )
   return( it->second );
  const int v = new_var( { d } );
  m_fixed[ d ] = v;
  return( v );
  }

 /// the variables of the terms
 v_int vars( const std::vector< Term > & t ) {
  v_int v;
  v.reserve( t.size() );
  for( const auto & x : t )
   v.push_back( var( x ) );
  return( v );
  }

 /// adds a variable with the given universe
 int new_var( v_int && u ) {
  universes.push_back( u );
  domains.push_back( std::move( u ) );
  costs.emplace_back();
  groups.push_back( -1 );
  return( int( universes.size() - 1 ) );
  }

 /*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
 /// reads a statement, up to its ';'
 void statement( void ) {
  if( is_name( "predicate" ) )
   while( ( f_p < f_tok.size() ) && ( ! is_sym( ";" ) ) )
    ++f_p;
  else
   if( is_name( "var" ) )
    var_decl();
   else
    if( is_name( "array" ) )
     array_decl();
    else
     if( is_name( "constraint" ) )
      constraint();
     else
      if( is_name( "solve" ) )
       solve();
      else
       par_decl();
  expect( ";" );
  }

 /// reads the type of a variable after "var": its values
 v_int var_type( void ) {
  if( is_name( "bool" ) ) {
   ++f_p;
   return( v_int{ 0 , 1 } );
   }
  if( is_name( "int" ) || is_name( "float" ) )
   fail( "variable of type " + f_tok[ f_p ].s + " without a finite set of "
	 "values" );
  if( is_name( "set" ) )
   fail( "set variables are not supported" );
  return( set( expr() ) );
  }

 /// reads the declaration of a variable
 void var_decl( void ) {
  ++f_p;  // "var"
  auto dom = var_type();
  expect( ":" );
  const auto nm = name();
  const auto ann = annotations();
  if( m_var.count( nm ) || m_par.count( nm ) )
   fail( nm + " declared twice" );
  if( is_sym( "=" ) ) {
   ++f_p;
   const auto t = term( expr() );
   if( t.var >= 0 ) {  // the same variable
    m_var[ nm ] = t.var;
    auto & d = domains[ t.var ];
    v_int both;
    std::set_intersection( d.begin() , d.end() , dom.begin() , dom.end() ,
			   std::back_inserter( both ) );
    d = std::move( both );
    return;
    }
   const int v = new_var( std::move( dom ) );
   const int d = to_int( t.val );
   auto & cd = domains[ v ];
   const bool in = std::binary_search( cd.begin() , cd.end() , d );
   cd.clear();
   if( in )
    cd.push_back( d );
   m_var[ nm ] = v;
   var_annotations( v , ann );
   return;
   }
  const int v = new_var( std::move( dom ) );
  m_var[ nm ] = v;
  var_annotations( v , ann );
  }

 /// applies the annotations universe(), cost() and group() of a variable
 void var_annotations( int v , const std::vector< Expr > & ann ) {
  for( const auto & a : ann ) {
   if( ( a.t != Expr::kCall ) || ( a.e.size() != 1 ) )
    continue;
   if( a.s == "universe" ) {
    auto u = set( a.e[ 0 ] );
    if( ! std::includes( u.begin() , u.end() , domains[ v ].begin() ,
			 domains[ v ].end() ) )
     fail( "the universe of a variable must hold its domain" );
    universes[ v ] = std::move( u );
    }
   }
  for( const auto & a : ann ) {
   if( ( a.t != Expr::kCall ) || ( a.e.size() != 1 ) )
    continue;
   if( a.s == "cost" ) {
    if( a.e[ 0 ].t != Expr::kArray )
     fail( "cost() wants an array" );
    CSPBlock::v_dbl c;
    for( const auto & y : a.e[ 0 ].e ) {
     if( ( y.t != Expr::kInt ) && ( y.t != Expr::kFloat ) )
      fail( "cost() wants numbers" );
     c.push_back( y.d );
     }
    if( c.size() != universes[ v ].size() )
     fail( "cost() wants one cost per value of the universe" );
    costs[ v ] = std::move( c );
    }
   else
    if( a.s == "group" ) {
     const auto g = int1( a.e[ 0 ] );
     if( g < 0 )
      fail( "a group cannot be negative" );
     groups[ v ] = to_int( g );
     }
   }
  }

 /// reads the declaration of an array
 void array_decl( void ) {
  ++f_p;  // "array"
  expect( "[" );
  const auto ix = expr();
  if( ix.t != Expr::kRange )
   fail( "the index set of an array must be a range" );
  expect( "]" );
  if( ! is_name( "of" ) )
   fail( "'of' expected" );
  ++f_p;
  if( is_name( "var" ) ) {
   ++f_p;
   if( is_name( "int" ) || is_name( "bool" ) )
    ++f_p;  // the values are those of the variables in the array
   else
    var_type();
   expect( ":" );
   const auto nm = name();
   annotations();
   expect( "=" );
   m_var_array[ nm ] = terms( expr() );
   return;
   }
  if( is_name( "set" ) ) {  // arrays of sets are not used
   while( ! is_sym( ";" ) && ( f_p < f_tok.size() ) )
    ++f_p;
   return;
   }
  name();  // int or bool
  expect( ":" );
  const auto nm = name();
  annotations();
  expect( "=" );
  m_par_array[ nm ] = ints( expr() );
  }

 /// reads the declaration of a parameter
 void par_decl( void ) {
  if( is_name( "set" ) ) {
   ++f_p;
   if( ! is_name( "of" ) )
    fail( "'of' expected" );
   ++f_p;
   name();
   expect( ":" );
   const auto nm = name();
   annotations();
   expect( "=" );
   m_par_set[ nm ] = set( expr() );
   return;
   }
  const auto ty = name();
  if( ( ty != "int" ) && ( ty != "bool" ) )
   fail( "unsupported statement beginning with " + ty );
  expect( ":" );
  const auto nm = name();
  annotations();
  expect( "=" );
  m_par[ nm ] = int1( expr() );
  }

 /// adds a constraint
 void add( int kind , v_int && scope , v_int && param ) {
  kinds.push_back( kind );
  scopes.push_back( std::move( scope ) );
  params.push_back( std::move( param ) );
  weights.push_back( Inf< double >() );
  active.push_back( 1 );
  }

 /// adds a linear constraint, the values among the terms in the right-hand
 /// side
 void linear( const v_int & a , const std::vector< Term > & x , int op ,
	      long long b ) {
  if( a.size() != x.size() )
   fail( "a linear constraint wants as many coefficients as variables" );
  v_int scope , param;
  for( std::size_t i = 0 ; i < a.size() ; ++i )
   if( x[ i ].var >= 0 ) {
    scope.push_back( x[ i ].var );
    param.push_back( a[ i ] );
    }
   else
    b -= ( long long ) a[ i ] * x[ i ].val;
  param.push_back( op );
  param.push_back( to_int( b ) );
  add( CSPBlock::kLinear , std::move( scope ) , std::move( param ) );
  }

 /// reads a constraint
 void constraint( void ) {
  ++f_p;  // "constraint"
  const auto c = expr();
  if( c.t != Expr::kCall )
   fail( "a constraint expected" );
  const auto ann = annotations();
  const auto & a = c.e;
  const auto & n = c.s;
  const auto argc = [ & ]( std::size_t k ) {
   if( a.size() != k )
    fail( n + " wants " + std::to_string( k ) + " arguments" );
   };

  int op = -1;
  if( ( n == "int_lin_le" ) || ( n == "csp_lin_le" ) ) op = CSPBlock::kLE;
  if( ( n == "int_lin_eq" ) || ( n == "csp_lin_eq" ) ) op = CSPBlock::kEQ;
  if( ( n == "int_lin_ne" ) || ( n == "csp_lin_ne" ) ) op = CSPBlock::kNE;
  if( op >= 0 ) {
   argc( 3 );
   linear( ints( a[ 0 ] ) , terms( a[ 1 ] ) , op , int1( a[ 2 ] ) );
   }
  else {
   // the binary ones: a op b, as a - b op 0 or b - a op 0
   static const std::map< std::string , std::pair< int , int > > bin = {
    { "int_le" , { CSPBlock::kLE , 0 } } ,
    { "int_lt" , { CSPBlock::kLE , 1 } } ,
    { "int_ge" , { CSPBlock::kLE , 2 } } ,
    { "int_gt" , { CSPBlock::kLE , 3 } } ,
    { "int_eq" , { CSPBlock::kEQ , 0 } } ,
    { "int_ne" , { CSPBlock::kNE , 0 } } ,
    { "bool2int" , { CSPBlock::kEQ , 0 } } };
   auto it = bin.find( n );
   if( it != bin.end() ) {
    argc( 2 );
    const int s = it->second.second;
    // a - b <= 0, a - b <= -1, b - a <= 0, b - a <= -1
    const v_int coef = ( s < 2 ) ? v_int{ 1 , -1 } : v_int{ -1 , 1 };
    linear( coef , { term( a[ 0 ] ) , term( a[ 1 ] ) } , it->second.first ,
	    ( s % 2 ) ? -1 : 0 );
    }
   else
    if( ( n == "fzn_all_different_int" ) || ( n == "all_different_int" ) ) {
     argc( 1 );
     add( CSPBlock::kAllDifferent , vars( terms( a[ 0 ] ) ) , {} );
     }
    else
     if( ( n == "fzn_table_int" ) || ( n == "table_int" ) ||
	 ( n == "csp_table_int_neg" ) ) {
      argc( 2 );
      auto x = vars( terms( a[ 0 ] ) );
      auto t = ints( a[ 1 ] );
      if( x.empty() || ( t.size() % x.size() ) )
       fail( n + " wants tuples of as many values as the variables" );
      add( n == "csp_table_int_neg" ? CSPBlock::kConflicts
				    : CSPBlock::kExtension ,
	   std::move( x ) , std::move( t ) );
      }
     else
      if( n == "array_var_int_element" ) {
       argc( 3 );
       v_int s = { var( term( a[ 0 ] ) ) , var( term( a[ 2 ] ) ) };
       auto x = vars( terms( a[ 1 ] ) );
       s.insert( s.end() , x.begin() , x.end() );
       add( CSPBlock::kElement , std::move( s ) , { 1 } );
       }
      else
       if( n == "csp_element_offset" ) {
	argc( 4 );
	v_int s = { var( term( a[ 0 ] ) ) , var( term( a[ 3 ] ) ) };
	auto x = vars( terms( a[ 2 ] ) );
	s.insert( s.end() , x.begin() , x.end() );
	add( CSPBlock::kElement , std::move( s ) ,
	     { to_int( int1( a[ 1 ] ) ) } );
	}
       else
	if( n == "array_int_element" ) {
	 argc( 3 );
	 auto as = ints( a[ 1 ] );
	 v_int t;
	 for( std::size_t j = 0 ; j < as.size() ; ++j ) {
	  t.push_back( int( j + 1 ) );
	  t.push_back( as[ j ] );
	  }
	 add( CSPBlock::kExtension ,
	      { var( term( a[ 0 ] ) ) , var( term( a[ 2 ] ) ) } ,
	      std::move( t ) );
	 }
	else
	 if( n == "set_in" ) {
	  argc( 2 );
	  add( CSPBlock::kExtension , { var( term( a[ 0 ] ) ) } ,
	       set( a[ 1 ] ) );
	  }
	 else
	  if( ( n == "fzn_cumulative" ) || ( n == "cumulative" ) ) {
	   argc( 4 );
	   auto s = vars( terms( a[ 0 ] ) );
	   auto d = ints( a[ 1 ] );
	   auto r = ints( a[ 2 ] );
	   if( ( d.size() != s.size() ) || ( r.size() != s.size() ) )
	    fail( n + " wants one duration and one usage per task" );
	   d.insert( d.end() , r.begin() , r.end() );
	   d.push_back( to_int( int1( a[ 3 ] ) ) );
	   add( CSPBlock::kCumulative , std::move( s ) , std::move( d ) );
	   }
	  else
	   fail( "constraint " + n + " is not supported" );
   }

  for( const auto & x : ann )
   if( ( x.t == Expr::kName ) && ( x.s == "inactive" ) )
    active.back() = 0;
   else
    if( ( x.t == Expr::kCall ) && ( x.s == "weight" ) &&
	( x.e.size() == 1 ) ) {
     if( ( x.e[ 0 ].t != Expr::kInt ) && ( x.e[ 0 ].t != Expr::kFloat ) )
      fail( "weight() wants a number" );
     weights.back() = x.e[ 0 ].d;
     }
  }

 /// an annotation over the variables of the CSPBlock: the names of the
 /// variables, of the arrays of them and of the parameters are replaced by
 /// what they stand for, and bool_search is int_search
 Expr rename( const Expr & x ) const {
  Expr y = x;
  if( x.t == Expr::kName ) {
   if( auto it = m_var.find( x.s ) ; it != m_var.end() )
    y.s = "x" + std::to_string( it->second );
   else
    if( auto a = m_var_array.find( x.s ) ; a != m_var_array.end() ) {
     y.t = Expr::kArray;
     for( const auto & t : a->second )
      y.e.push_back( rename( term_expr( t ) ) );
     }
    else
     if( auto p = m_par.find( x.s ) ; p != m_par.end() ) {
      y.t = Expr::kInt;
      y.i = p->second;
      }
     else
      if( auto q = m_par_array.find( x.s ) ; q != m_par_array.end() ) {
       y.t = Expr::kArray;
       for( auto d : q->second ) {
	Expr z;
	z.t = Expr::kInt;
	z.i = d;
	y.e.push_back( z );
	}
       }
   return( y );
   }
  if( ( x.t == Expr::kCall ) && ( x.s == "bool_search" ) )
   y.s = "int_search";
  for( auto & z : y.e )
   z = rename( z );
  return( y );
  }

 /// the expression of a term: the name of its variable, or its value
 static Expr term_expr( const Term & t ) {
  Expr x;
  if( t.var >= 0 ) {
   x.t = Expr::kName;
   x.s = "x" + std::to_string( t.var );
   }
  else {
   x.t = Expr::kInt;
   x.i = t.val;
   }
  return( x );
  }

 /// appends the FlatZinc text of an expression to \p out
 static void print_expr( std::string & out , const Expr & x ) {
  const auto list = [ & ]( const char * open , const char * close ) {
   out += open;
   for( std::size_t i = 0 ; i < x.e.size() ; ++i ) {
    if( i )
     out += ",";
    print_expr( out , x.e[ i ] );
    }
   out += close;
   };
  switch( x.t ) {
   case( Expr::kInt ): out += std::to_string( x.i ); break;
   case( Expr::kFloat ): {
    std::ostringstream o;
    o.precision( std::numeric_limits< double >::max_digits10 );
    o << x.d;
    out += o.str();
    break;
    }
   case( Expr::kName ): out += x.s; break;
   case( Expr::kString ): out += "\"" + x.s + "\""; break;
   case( Expr::kArray ): list( "[" , "]" ); break;
   case( Expr::kSet ): list( "{" , "}" ); break;
   case( Expr::kRange ):
    out += std::to_string( x.i ) + ".." + std::to_string( x.hi );
    break;
   case( Expr::kCall ): out += x.s; list( "(" , ")" ); break;
   }
  }

 /// reads the solve item
 void solve( void ) {
  ++f_p;  // "solve"
  for( const auto & x : annotations() ) {
   if( ! search.empty() )
    search += " :: ";
   print_expr( search , rename( x ) );
   }
  if( is_name( "satisfy" ) ) {
   ++f_p;
   return;
   }
  if( ! ( is_name( "minimize" ) || is_name( "maximize" ) ) )
   fail( "satisfy, minimize or maximize expected" );
  obj_sign = is_name( "minimize" ) ? 1 : -1;
  ++f_p;
  const auto t = term( expr() );
  if( t.var < 0 )  // a constant: no cost
   obj_sign = 0;
  else
   obj_var = t.var;
  }

 std::vector< Token > f_tok;  ///< the tokens
 std::size_t f_p = 0;         ///< the current one

 std::map< std::string , int > m_var;               ///< the variables
 std::map< std::string , std::vector< Term > > m_var_array;  ///< arrays
 std::map< std::string , long long > m_par;         ///< the int parameters
 std::map< std::string , v_int > m_par_array;       ///< the int arrays
 std::map< std::string , v_int > m_par_set;         ///< the set parameters
 std::map< int , int > m_fixed;  ///< the variable of each value
 };

/*--------------------------------------------------------------------------*/
/// writes the values as a FlatZinc set, a range if they are contiguous

void print_set( std::ostream & out , std::span< const int > v )
{
 if( ( v.size() > 1 ) &&
     ( ( long long ) v.back() - v.front() + 1 == ( long long ) v.size() ) ) {
  out << v.front() << ".." << v.back();
  return;
  }
 out << "{";
 for( std::size_t i = 0 ; i < v.size() ; ++i )
  out << ( i ? "," : "" ) << v[ i ];
 out << "}";
 }

/*--------------------------------------------------------------------------*/
/// writes the ints as a FlatZinc array, each with the given prefix

void print_array( std::ostream & out , std::span< const int > v ,
		  const char * prefix = "" )
{
 out << "[";
 for( std::size_t i = 0 ; i < v.size() ; ++i )
  out << ( i ? "," : "" ) << prefix << v[ i ];
 out << "]";
 }

/*--------------------------------------------------------------------------*/

 }  // end( anonymous namespace )

/*--------------------------------------------------------------------------*/
/*------------------------ METHODS OF RaggedArray --------------------------*/
/*--------------------------------------------------------------------------*/

void CSPBlock::RaggedArray::assign( v_int && val ,
				    std::vector< std::size_t > && start )
{
 if( start.empty() || start.front() || ( start.back() != val.size() ) ||
     ( ! std::is_sorted( start.begin() , start.end() ) ) )
  throw( std::invalid_argument( "CSPBlock::RaggedArray::assign: wrong "
				"starts of the rows" ) );
 v_val = std::move( val );
 v_start = std::move( start );
 }

/*--------------------------------------------------------------------------*/
/*------------------------- OTHER INITIALIZATIONS --------------------------*/
/*--------------------------------------------------------------------------*/

void CSPBlock::check_constraint( int kind , std::span< const int > scope ,
				 std::span< const int > param ) const
{
 const auto n = get_number_variables();
 const auto k = scope.size();
 const auto fail = [ & ]( const std::string & what ) {
  throw( std::invalid_argument( "CSPBlock::check_constraint: " + what ) );
  };

 for( auto v : scope )
  if( ( v < 0 ) || ( unsigned( v ) >= n ) )
   fail( "variable " + std::to_string( v ) + " out of range" );

 switch( kind ) {
  case( kExtension ):
  case( kConflicts ):
   if( ( ! k ) || ( param.size() % k ) )
    fail( "a table wants a nonempty scope and tuples of its size" );
   break;
  case( kLinear ):
   if( param.size() != k + 2 )
    fail( "a linear constraint wants k coefficients, op and b" );
   if( ( param[ k ] < kLE ) || ( param[ k ] > kNE ) )
    fail( "wrong operator " + std::to_string( param[ k ] ) );
   break;
  case( kAllDifferent ):
   if( ! param.empty() )
    fail( "an alldifferent constraint has no parameters" );
   break;
  case( kElement ):
   if( ( k < 3 ) || ( param.size() != 1 ) )
    fail( "an element constraint wants a scope i, z, x_0, ... and an "
	  "offset" );
   break;
  case( kCumulative ):
   if( param.size() != 2 * k + 1 )
    fail( "a cumulative constraint wants k durations, k usages and the "
	  "capacity" );
   if( std::any_of( param.begin() , param.end() ,
		    []( int x ) { return( x < 0 ); } ) )
    fail( "durations, usages and capacity cannot be negative" );
   break;
  default:
   fail( "wrong kind " + std::to_string( kind ) );
  }
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::check_weights( const v_dbl & weights , Index first ) const
{
 for( Index i = first ; i < weights.size() ; ++i )
  if( std::isnan( weights[ i ] ) || ( weights[ i ] < 0 ) )
   throw( std::invalid_argument( "CSPBlock::check_weights: weight " +
				 std::to_string( weights[ i ] ) +
				 " of constraint " + std::to_string( i ) ) );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::check_no_structure( const char * method ) const
{
 if( f_structure != kNoStructure )
  throw( std::logic_error( std::string( method ) + ": not available for a "
			   "CSPBlock with a structure" ) );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::guts_of_destructor( void )
{
 // the Constraint go before the ColVariable they are active in, and are told
 // not to bother with them, both going away together
 Constraint::clear( v_box );
 Constraint::clear( v_lin );
 Constraint::clear( v_alldiff );
 Constraint::clear( v_table );
 Constraint::clear( v_element );
 Constraint::clear( v_cumul );
 Constraint::clear( v_ne );
 Constraint::clear( v_onehot );
 Constraint::clear( v_channel );
 Constraint::clear( v_link_c );
 Constraint::clear( v_half );
 Constraint::clear( l_lin );
 Constraint::clear( l_ne );
 Constraint::clear( l_alldiff );
 Constraint::clear( l_table );
 Constraint::clear( l_element );
 Constraint::clear( l_cumul );
 Constraint::clear( l_half );
 f_obj.clear();
 std::vector< Constraint * >().swap( v_cns );
 std::vector< ColVariable * >().swap( v_bk );
 std::vector< HalfReifiedConstraint * >().swap( v_hk );
 reset_objective();
 reset_dynamic_constraints();
 reset_dynamic_variables();
 reset_static_constraints();
 reset_static_variables();
 l_b.clear();
 v_b.clear();
 v_y.clear();
 v_var.clear();
 AR = 0;
 f_indicators = false;
 f_m_static = 0;
 f_plan = ARPlan();
 guts_of_reset_structure();

 v_universe.clear();
 v_flag().swap( v_domain );
 v_flag().swap( v_base );
 v_dbl().swap( v_costs );
 v_int().swap( v_group );
 v_int().swap( v_kind );
 v_scope.clear();
 v_param.clear();
 v_dbl().swap( v_weights );
 v_flag().swap( v_active );
 std::string().swap( f_search );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::load( v_v_int && universes , v_int && kinds ,
		     v_v_int && scopes , v_v_int && params , v_dbl && weights )
{
 for( auto & u : universes ) {
  sort_unique( u );
  if( u.empty() )
   throw( std::invalid_argument( "CSPBlock::load: empty universe" ) );
  }
 if( ( scopes.size() != kinds.size() ) || ( params.size() != kinds.size() ) )
  throw( std::invalid_argument( "CSPBlock::load: kinds, scopes and "
				"parameters must have the same size" ) );
 if( weights.empty() )
  weights.assign( kinds.size() , Inf< double >() );
 if( weights.size() != kinds.size() )
  throw( std::invalid_argument( "CSPBlock::load: one weight per constraint "
				"is needed" ) );

 // the variables first, which the constraints are checked against
 CSPBlock nb;
 auto u = flatten( std::move( universes ) );
 nb.v_universe.assign( std::move( u.first ) , std::move( u.second ) );
 for( Index c = 0 ; c < kinds.size() ; ++c )
  nb.check_constraint( kinds[ c ] , scopes[ c ] , params[ c ] );
 check_weights( weights );

 guts_of_destructor();
 v_universe = std::move( nb.v_universe );
 v_domain.assign( get_number_values() , 1 );
 v_costs.assign( get_number_values() , 0 );
 v_kind = std::move( kinds );
 auto s = flatten( std::move( scopes ) );
 v_scope.assign( std::move( s.first ) , std::move( s.second ) );
 auto p = flatten( std::move( params ) );
 v_param.assign( std::move( p.first ) , std::move( p.second ) );
 v_weights = std::move( weights );
 v_active.assign( v_kind.size() , 1 );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::load( std::istream & input , char frmt )
{
 if( frmt && ( frmt != 'F' ) )
  throw( std::invalid_argument( std::string( "CSPBlock::load: unknown "
					     "format " ) + frmt ) );

 FznReader r( input );

 const auto dom = std::move( r.domains );
 auto costs = std::move( r.costs );
 auto groups = std::move( r.groups );
 auto active = std::move( r.active );
 const int ov = r.obj_var;
 const int os = r.obj_sign;
 auto search = std::move( r.search );

 load( std::move( r.universes ) , std::move( r.kinds ) ,
       std::move( r.scopes ) , std::move( r.params ) ,
       std::move( r.weights ) );

 // the current domains, the costs, the activity and the groups
 for( Index i = 0 ; i < dom.size() ; ++i ) {
  const auto u = get_universe( i );
  const auto first = v_universe.starts()[ i ];
  for( Index j = 0 ; j < u.size() ; ++j )
   v_domain[ first + j ] = std::binary_search( dom[ i ].begin() ,
					       dom[ i ].end() , u[ j ] );
  if( ! costs[ i ].empty() )
   std::copy( costs[ i ].begin() , costs[ i ].end() ,
	      v_costs.begin() + first );
  if( int( i ) == ov )
   for( Index j = 0 ; j < u.size() ; ++j )
    v_costs[ first + j ] += os * double( u[ j ] );
  }
 if( ! std::all_of( v_costs.begin() , v_costs.end() ,
		    []( double c ) { return( std::isfinite( c ) ); } ) )
  throw( std::invalid_argument( "CSPBlock::load: a cost is not finite" ) );
 v_active = std::move( active );
 if( std::any_of( groups.begin() , groups.end() ,
		  []( int g ) { return( g >= 0 ); } ) ) {
  if( std::any_of( groups.begin() , groups.end() ,
		   []( int g ) { return( g < 0 ); } ) )
   throw( std::invalid_argument( "CSPBlock::load: either all the variables "
				 "have a group or none has" ) );
  set_variable_groups( std::move( groups ) );
  }
 f_search = std::move( search );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::deserialize( const netCDF::NcGroup & group )
{
 auto nv = group.getDim( "NumberVariables" );
 if( nv.isNull() )
  throw( std::invalid_argument( "CSPBlock::deserialize: dimension "
				"NumberVariables is required" ) );
 const auto n = nv.getSize();

 CSPBlock nb;
 get_ragged( group , nb.v_universe , "Universe" , n );
 for( Index i = 0 ; i < n ; ++i ) {
  const auto u = nb.get_universe( i );
  if( u.empty() || ( std::adjacent_find( u.begin() , u.end() ,
					 std::greater_equal< int >() ) !=
		     u.end() ) )
   throw( std::invalid_argument( "CSPBlock::deserialize: the universe of "
				 "variable " + std::to_string( i ) +
				 " is empty or not sorted" ) );
  }
 const auto nval = nb.get_number_values();
 get_flags( group , nb.v_domain , "Domain" , nval );
 get_doubles( group , nb.v_costs , "Costs" , nval , 0 );
 if( ! std::all_of( nb.v_costs.begin() , nb.v_costs.end() ,
		    []( double c ) { return( std::isfinite( c ) ); } ) )
  throw( std::invalid_argument( "CSPBlock::deserialize: a cost is not "
				"finite" ) );

 auto g = group.getVar( "VariableGroups" );
 if( ( ! g.isNull() ) && n ) {
  if( ( g.getDimCount() != 1 ) || ( g.getDim( 0 ).getSize() != n ) )
   throw( std::invalid_argument( "CSPBlock::deserialize: VariableGroups "
				 "must have one element per variable" ) );
  v_int groups( n );
  g.getVar( groups.data() );
  nb.set_variable_groups( std::move( groups ) );
  }

 auto nc = group.getDim( "NumberConstraints" );
 const std::size_t m = nc.isNull() ? 0 : nc.getSize();
 if( m ) {
  nb.v_kind.resize( m );
  auto k = group.getVar( "ConstraintKind" );
  if( k.isNull() || ( k.getDimCount() != 1 ) ||
      ( k.getDim( 0 ).getSize() != m ) )
   throw( std::invalid_argument( "CSPBlock::deserialize: ConstraintKind "
				 "must have one element per constraint" ) );
  k.getVar( nb.v_kind.data() );
  }
 get_ragged( group , nb.v_scope , "Scope" , m );
 get_ragged( group , nb.v_param , "Parameters" , m );
 for( Index c = 0 ; c < m ; ++c )
  nb.check_constraint( nb.v_kind[ c ] , nb.v_scope[ c ] , nb.v_param[ c ] );
 get_doubles( group , nb.v_weights , "Weights" , m , Inf< double >() );
 check_weights( nb.v_weights );
 get_flags( group , nb.v_active , "Active" , m );

 guts_of_destructor();
 v_universe = std::move( nb.v_universe );
 v_domain = std::move( nb.v_domain );
 v_costs = std::move( nb.v_costs );
 v_group = std::move( nb.v_group );
 v_kind = std::move( nb.v_kind );
 v_scope = std::move( nb.v_scope );
 v_param = std::move( nb.v_param );
 v_weights = std::move( nb.v_weights );
 v_active = std::move( nb.v_active );
 if( auto a = group.getAtt( "Search" ) ; ! a.isNull() )
  a.getValues( f_search );

 Block::deserialize( group );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::set_variable_groups( v_int && groups )
{
 if( f_structure != kNoStructure )
  throw( std::logic_error( "CSPBlock::set_variable_groups: the groups of a "
			   "CSPBlock with a structure cannot change" ) );
 if( ( ! groups.empty() ) && ( groups.size() != get_number_variables() ) )
  throw( std::invalid_argument( "CSPBlock::set_variable_groups: one group "
				"per variable is needed" ) );
 if( std::any_of( groups.begin() , groups.end() ,
		  []( int g ) { return( g < 0 ); } ) )
  throw( std::invalid_argument( "CSPBlock::set_variable_groups: a group "
				"cannot be negative" ) );
 v_group = std::move( groups );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::set_structure( Configuration * strc )
{
 if( ( ! strc ) && f_BlockConfig )
  strc = f_BlockConfig->f_structure_Configuration;

 if( ! strc )  // nobody is choosing: the structure is left as it is
  return;

 auto ci = dynamic_cast< SimpleConfiguration< int > * >( strc );
 if( ! ci )
  throw( std::invalid_argument( "CSPBlock::set_structure: the structure "
				"is a SimpleConfiguration< int >" ) );

 const int type = ci->value();
 if( ( type != kNoStructure ) && ( type != kDecomposition ) )
  throw( std::invalid_argument( "CSPBlock::set_structure: unknown "
				"structure " + std::to_string( type ) ) );

 // the structure it has already, e.g., that of a copy given the BlockConfig
 // of its original, is kept with the data of its sub-Block
 if( type == f_structure )
  return;

 guts_of_set_structure( type );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::guts_of_reset_structure( void )
{
 for( auto sub : v_Block )
  delete sub;
 v_Block.clear();

 std::vector< Index >().swap( v_local );
 v_copies.clear();
 f_structure = kNoStructure;
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::guts_of_set_structure( int type )
{
 static const std::string _prfx = "CSPBlock::set_structure: ";

 if( AR )
  throw( std::logic_error( _prfx + "the abstract representation has been "
			   "generated" ) );

 guts_of_reset_structure();
 if( type == kNoStructure )
  return;

 const auto n = get_number_variables();
 const auto m = get_number_constraints();
 if( v_group.empty() && n )
  throw( std::logic_error( _prfx + "the variables have no groups" ) );
 const Index P = n ? Index( *std::max_element( v_group.begin() ,
					       v_group.end() ) ) + 1 : 1;
 const auto & start = v_universe.starts();

 // the variables of each group, the own ones first and in their order, the
 // copies after them; orig[ g ][ l ] is the original of the l-th one
 std::vector< v_v_int > univ( P );
 std::vector< std::vector< Index > > orig( P );
 v_local.resize( n );
 for( Index i = 0 ; i < n ; ++i ) {
  const auto g = v_group[ i ];
  v_local[ i ] = orig[ g ].size();
  orig[ g ].push_back( i );
  const auto u = v_universe[ i ];
  univ[ g ].emplace_back( u.begin() , u.end() );
  }
 std::vector< Index > n_own( P );
 for( Index g = 0 ; g < P ; ++g )
  n_own[ g ] = orig[ g ].size();

 std::vector< v_int > kinds( P );
 std::vector< v_v_int > scopes( P ) , params( P );
 std::vector< v_dbl > weights( P );
 std::vector< v_flag > active( P );
 std::map< std::pair< Index , Index > , Index > copy;

 for( Index k = 0 ; k < m ; ++k ) {
  const auto sc = v_scope[ k ];

  // the group having most of the variables of the scope, the one of the
  // first such variable in a tie, group 0 for an empty scope
  Index g = 0;
  if( ! sc.empty() ) {
   std::map< Index , Index > count;
   for( auto v : sc )
    ++count[ v_group[ v ] ];
   Index best = 0;
   for( const auto & gc : count )
    best = std::max( best , gc.second );
   for( auto v : sc )
    if( count[ v_group[ v ] ] == best ) {
     g = v_group[ v ];
     break;
     }
   }

  v_int lsc;
  lsc.reserve( sc.size() );
  for( auto v : sc ) {
   if( Index( v_group[ v ] ) == g ) {
    lsc.push_back( int( v_local[ v ] ) );
    continue;
    }
   auto it = copy.find( { g , Index( v ) } );
   if( it == copy.end() ) {
    it = copy.emplace( std::make_pair( g , Index( v ) ) ,
		       orig[ g ].size() ).first;
    orig[ g ].push_back( v );
    const auto u = v_universe[ v ];
    univ[ g ].emplace_back( u.begin() , u.end() );
    v_copies.emplace_back( g , Index( v ) , it->second );
    }
   lsc.push_back( int( it->second ) );
   }

  const auto pr = v_param[ k ];
  kinds[ g ].push_back( v_kind[ k ] );
  scopes[ g ].push_back( std::move( lsc ) );
  params[ g ].emplace_back( pr.begin() , pr.end() );
  weights[ g ].push_back( v_weights[ k ] );
  active[ g ].push_back( v_active[ k ] );
  }

 for( Index g = 0 ; g < P ; ++g ) {
  auto sub = new CSPBlock( this );
  sub->load( std::move( univ[ g ] ) , std::move( kinds[ g ] ) ,
	     std::move( scopes[ g ] ) , std::move( params[ g ] ) ,
	     std::move( weights[ g ] ) );
  sub->v_active = std::move( active[ g ] );

  // the current domains of all, the costs of the own variables only
  const auto & lstart = sub->v_universe.starts();
  for( Index l = 0 ; l < orig[ g ].size() ; ++l ) {
   const auto i = orig[ g ][ l ];
   std::copy( v_domain.begin() + start[ i ] ,
	      v_domain.begin() + start[ i + 1 ] ,
	      sub->v_domain.begin() + lstart[ l ] );
   if( l < n_own[ g ] )
    std::copy( v_costs.begin() + start[ i ] ,
	       v_costs.begin() + start[ i + 1 ] ,
	       sub->v_costs.begin() + lstart[ l ] );
   }

  sub->f_indicators = true;
  add_nested_Block( sub );
  }

 f_structure = type;
 }

/*--------------------------------------------------------------------------*/
/*-------------- Methods for handling Variable and Constraint --------------*/
/*--------------------------------------------------------------------------*/

void CSPBlock::generate_abstract_variables( Configuration * stvv )
{
 if( AR & HasVar )  // the variables are there already
  return;             // nothing to do

 if( ( ! stvv ) && f_BlockConfig )
  stvv = f_BlockConfig->f_static_variables_Configuration;
 if( const auto sc = dynamic_cast< SimpleConfiguration< int > * >( stvv ) )
  f_indicators = f_indicators || ( sc->value() == 1 );

 if( f_structure != kNoStructure ) {  // all of them are in the sub-Block
  for( auto sub : v_Block )
   sub->generate_abstract_variables();
  AR |= HasVar;
  return;
  }

 const auto n = get_number_variables();
 v_var.resize( n );   // resized once, so the ColVariable do not move
 for( Index i = 0 ; i < n ; ++i )
  v_var[ i ].is_integer( true , eNoBlck );  // integer; bounds are the box

 add_static_variable( v_var , "x" );
 v_base = v_domain;  // the abstract view starts with no restriction

 if( f_indicators ) {  // one binary per slot
  v_y.resize( get_number_values() );
  for( auto & y : v_y )
   y.set_type( ColVariable::kBinary , eNoBlck );
  add_static_variable( v_y , "y" );
  // the indicator of a value out of the current domain is fixed to 0
  for( Index s = 0 ; s < v_y.size() ; ++s )
   if( ! v_domain[ s ] ) {
    v_y[ s ].set_value( 0 );
    v_y[ s ].is_fixed( true , eNoMod );
    }
  }

 // the b_k of the soft constraints, those that come later in the dynamic
 // group; a copy has them where its original has them [see get_R3_Block()]
 const auto m = get_number_constraints();
 v_bk.assign( m , nullptr );
 if( f_indicators ) {
  Subset sb;
  if( f_plan.set )
   std::copy_if( f_plan.b.begin() , f_plan.b.end() ,
		 std::back_inserter( sb ) , [ m ]( auto k ) { return( k < m ); } );
  else
   for( Index k = 0 ; k < m ; ++k )
    if( ! is_hard( k ) )
     sb.push_back( k );
  v_b.resize( sb.size() );
  for( Index j = 0 ; j < sb.size() ; ++j ) {
   v_b[ j ].set_type( ColVariable::kBinary , eNoBlck );
   v_bk[ sb[ j ] ] = & v_b[ j ];
   }
  if( ! v_b.empty() )
   add_static_variable( v_b , "b" );
  // those of the copy that its original has in the dynamic group, in the
  // same order, then those of the soft constraints that have none yet
  Subset db;
  if( f_plan.set )
   std::copy_if( f_plan.b_dyn.begin() , f_plan.b_dyn.end() ,
		 std::back_inserter( db ) , [ m ]( auto k ) { return( k < m ); } );
  for( Index k = 0 ; k < m ; ++k )
   if( ( ! is_hard( k ) ) && ( ! v_bk[ k ] ) &&
       ( std::find( db.begin() , db.end() , k ) == db.end() ) )
    db.push_back( k );
  for( auto k : db )
   if( ! v_bk[ k ] ) {
    l_b.emplace_back();
    l_b.back().set_type( ColVariable::kBinary , eNoBlck );
    v_bk[ k ] = & l_b.back();
    }
  add_dynamic_variable( l_b , "b+" );
  }

 AR |= HasVar;

 }  // end( CSPBlock::generate_abstract_variables )

/*--------------------------------------------------------------------------*/

void CSPBlock::generate_abstract_constraints( Configuration * stcc )
{
 if( ! ( AR & HasVar ) )  // the Variable are built first, as the protocol
  generate_abstract_variables();  // asks [see Block.h]

 if( AR & HasCns )  // the constraints are there already
  return;             // nothing to do

 if( f_structure != kNoStructure ) {  // the rows that tie the sub-Block
  for( auto sub : v_Block )
   sub->generate_abstract_constraints();
  Index nr = 0;
  for( const auto & cp : v_copies )
   nr += v_universe[ std::get< 1 >( cp ) ].size();
  v_link_c.resize( nr );
  nr = 0;
  for( const auto & [ g , v , l ] : v_copies ) {
   auto & cs = group_Block( g );
   auto & os = group_Block( v_group[ v ] );
   const auto fc = cs.v_universe.starts()[ l ];
   const auto fo = os.v_universe.starts()[ v_local[ v ] ];
   for( Index j = 0 ; j < v_universe[ v ].size() ; ++j ) {
    LinearFunction::v_coeff_pair coeffs;
    coeffs.emplace_back( & cs.v_y[ fc + j ] , 1 );
    coeffs.emplace_back( & os.v_y[ fo + j ] , -1 );
    auto & r = v_link_c[ nr++ ];
    r.set_both( 0 , eNoBlck );
    r.set_function( new LinearFunction( std::move( coeffs ) ) , eNoBlck );
    }
   }
  add_static_constraint( v_link_c , "linking" );
  AR |= HasCns;
  return;
  }

 const auto n = get_number_variables();
 const auto m = get_number_constraints();

 // the box of each variable, i.e., the min..max of the domain beneath the
 // view, which is the current domain unless a fixing made before hides it;
 // a domain with holes gives the same box, its missing values being left
 // to the indicators or to the physical current domain, and an empty
 // domain gives an infeasible box
 v_box.resize( n );
 for( Index i = 0 ; i < n ; ++i ) {
  // the domain beneath the view, which a fixing already made may hide
  v_int d;
  const auto u = get_universe( i );
  for( Index j = 0 ; j < u.size() ; ++j )
   if( v_base[ v_universe.starts()[ i ] + j ] )
    d.push_back( u[ j ] );
  v_box[ i ].set_variable( & v_var[ i ] , eNoBlck );
  if( d.empty() ) {           // no value is left: an infeasible box
   v_box[ i ].set_lhs( 1 , eNoBlck );
   v_box[ i ].set_rhs( 0 , eNoBlck );
   }
  else {
   v_box[ i ].set_lhs( d.front() , eNoBlck );
   v_box[ i ].set_rhs( d.back() , eNoBlck );
   }
  }
 add_static_constraint( v_box , "bnd" );
 check_invariant();

 // each constraint is in exactly one of the groups below, by its kind,
 // and, for a kLinear, by its operator; a soft or inactive one is relaxed
 // [see the class comment]. Count first, so each vector is resized once and
 // its :Constraint never move
 // the constraints of a copy that its original has in the dynamic groups
 // come after, in the same order [see get_R3_Block()]
 const bool pc = f_plan.set && f_plan.cns;
 const Index ms = pc ? std::min( f_plan.m_static , Index( m ) ) : m;
 f_m_static = ms;
 Index n_lin = 0 , n_ne = 0 , n_ad = 0 , n_tb = 0 , n_el = 0 , n_cu = 0;
 for( Index k = 0 ; k < ms ; ++k ) {
  switch( v_kind[ k ] ) {
   case( kLinear ): {
    const auto p = get_parameters()[ k ];
    ( p[ p.size() - 2 ] == kNE ? n_ne : n_lin )++;
    break;
    }
   case( kAllDifferent ): ++n_ad; break;
   case( kExtension ):
   case( kConflicts ):    ++n_tb; break;
   case( kElement ):      ++n_el; break;
   case( kCumulative ):   ++n_cu; break;
   default: break;
   }
  }

 v_lin.resize( n_lin );
 v_ne.resize( n_ne );
 v_alldiff.resize( n_ad );
 v_table.resize( n_tb );
 v_element.resize( n_el );
 v_cumul.resize( n_cu );

 // fill the groups; the counters now index into the resized vectors
 Index i_lin = 0 , i_ne = 0 , i_ad = 0 , i_tb = 0 , i_el = 0 , i_cu = 0;
 v_cns.assign( m , nullptr );
 for( Index k = 0 ; k < ms ; ++k ) {
  switch( v_kind[ k ] ) {
   case( kLinear ): {
    const auto p = get_parameters()[ k ];
    if( p[ p.size() - 2 ] == kNE ) {  // not a single row: a verifier only
     v_ne[ i_ne ].set_data( this , k , distinct_scope( k ) );
     v_cns[ k ] = & v_ne[ i_ne++ ];
     break;
     }
    fill_row( v_lin[ i_lin ] , k );
    v_cns[ k ] = & v_lin[ i_lin++ ];
    break;
    }
   case( kAllDifferent ):
    v_alldiff[ i_ad ].set_data( this , k , distinct_scope( k ) );
    v_cns[ k ] = & v_alldiff[ i_ad++ ];
    break;
   case( kExtension ):
   case( kConflicts ):
    v_table[ i_tb ].set_data( this , k , distinct_scope( k ) );
    v_cns[ k ] = & v_table[ i_tb++ ];
    break;
   case( kElement ):
    v_element[ i_el ].set_data( this , k , distinct_scope( k ) );
    v_cns[ k ] = & v_element[ i_el++ ];
    break;
   case( kCumulative ):
    v_cumul[ i_cu ].set_data( this , k , distinct_scope( k ) );
    v_cns[ k ] = & v_cumul[ i_cu++ ];
    break;
   default: break;
   }
  if( v_cns[ k ] && ! ( v_active[ k ] && is_hard( k ) ) )
   v_cns[ k ]->relax( true , eNoMod );
  }

 if( ! v_lin.empty() )     add_static_constraint( v_lin , "lin" );
 if( ! v_ne.empty() )      add_static_constraint( v_ne , "ne" );
 if( ! v_alldiff.empty() ) add_static_constraint( v_alldiff , "alldiff" );
 if( ! v_table.empty() )   add_static_constraint( v_table , "table" );
 if( ! v_element.empty() ) add_static_constraint( v_element , "element" );
 if( ! v_cumul.empty() )   add_static_constraint( v_cumul , "cumulative" );

 // the half reification of each constraint having a b_k, enforced if it is
 // active and soft
 v_hk.assign( m , nullptr );
 Subset sh;
 if( pc ) {
  for( auto k : f_plan.h )
   if( ( k < m ) && v_bk[ k ] )
    sh.push_back( k );
  }
 else
  for( Index k = 0 ; k < m ; ++k )
   if( v_bk[ k ] )
    sh.push_back( k );
 v_half.resize( sh.size() );
 for( Index h = 0 ; h < sh.size() ; ++h ) {
  const auto k = sh[ h ];
  auto vars = distinct_scope( k );
  vars.push_back( v_bk[ k ] );
  v_half[ h ].set_data( this , k , std::move( vars ) );
  if( ! ( v_active[ k ] && ( ! is_hard( k ) ) ) )
   v_half[ h ].relax( true , eNoMod );
  v_hk[ k ] = & v_half[ h ];
  }
 if( ! v_half.empty() )    add_static_constraint( v_half , "half" );

 // the constraints added later on
 add_dynamic_constraint( l_lin , "lin+" );
 add_dynamic_constraint( l_ne , "ne+" );
 add_dynamic_constraint( l_alldiff , "alldiff+" );
 add_dynamic_constraint( l_table , "table+" );
 add_dynamic_constraint( l_element , "element+" );
 add_dynamic_constraint( l_cumul , "cumulative+" );
 add_dynamic_constraint( l_half , "half+" );

 // those of a copy that its original has there, in the same order, and
 // the half reifications of the b_k that have none yet
 for( Index k = ms ; k < m ; ++k )
  add_abstract_constraint( k , eNoMod );
 if( pc )
  for( auto k : f_plan.h_dyn )
   if( ( k < m ) && v_bk[ k ] && ( ! v_hk[ k ] ) )
    add_half( k , eNoMod );
 for( Index k = 0 ; k < m ; ++k )
  if( v_bk[ k ] && ( ! v_hk[ k ] ) )
   add_half( k , eNoMod );

 if( f_indicators ) {  // one value per variable, and x is that value
  const auto & start = v_universe.starts();
  const auto & val = v_universe.values();
  v_onehot.resize( n );
  v_channel.resize( n );
  for( Index i = 0 ; i < n ; ++i ) {
   LinearFunction::v_coeff_pair oh , ch;
   oh.reserve( start[ i + 1 ] - start[ i ] );
   ch.reserve( start[ i + 1 ] - start[ i ] + 1 );
   ch.emplace_back( & v_var[ i ] , 1 );
   for( auto sl = start[ i ] ; sl < start[ i + 1 ] ; ++sl ) {
    oh.emplace_back( & v_y[ sl ] , 1 );
    if( val[ sl ] )
     ch.emplace_back( & v_y[ sl ] , - double( val[ sl ] ) );
    }
   v_onehot[ i ].set_both( 1 , eNoBlck );
   v_onehot[ i ].set_function( new LinearFunction( std::move( oh ) ) ,
			       eNoBlck );
   v_channel[ i ].set_both( 0 , eNoBlck );
   v_channel[ i ].set_function( new LinearFunction( std::move( ch ) ) ,
				eNoBlck );
   }
  add_static_constraint( v_onehot , "onehot" );
  add_static_constraint( v_channel , "channel" );
  }

 AR |= HasCns;

 }  // end( CSPBlock::generate_abstract_constraints )

/*--------------------------------------------------------------------------*/

void CSPBlock::generate_objective( Configuration * objc )
{
 if( AR & HasObj )  // the Objective is there already
  return;           // nothing to do

 generate_abstract_variables();

 if( f_structure != kNoStructure ) {  // all the terms are in the sub-Block
  for( auto sub : v_Block )
   sub->generate_objective();
  f_obj.set_function( new LinearFunction( LinearFunction::v_coeff_pair() ,
					  0 ) , eNoMod );
  f_obj.set_sense( Objective::eMin , eNoMod );
  set_objective( & f_obj , eNoMod );
  AR |= HasObj;
  return;
  }

 if( ! f_indicators )  // the costs are only in the physical representation
  return;

 // the s-th term is the indicator of the s-th slot, then the b_k in the
 // order of the groups "b" and "b+", each worth - w_k if the constraint is
 // active and soft and 0 otherwise, with the sum of these w_k as the
 // constant
 LinearFunction::v_coeff_pair coeffs;
 coeffs.reserve( v_y.size() + v_bk.size() );
 for( Index s = 0 ; s < v_y.size() ; ++s )
  coeffs.emplace_back( & v_y[ s ] , v_costs[ s ] );
 std::map< const ColVariable * , Index > who;
 for( Index k = 0 ; k < v_bk.size() ; ++k )
  if( v_bk[ k ] )
   who[ v_bk[ k ] ] = k;
 double ct = 0;
 const auto term = [ & ]( const ColVariable & b ) {
  const auto k = who.at( & b );
  const bool on = v_active[ k ] && ( ! is_hard( k ) );
  coeffs.emplace_back( v_bk[ k ] , on ? - v_weights[ k ] : 0 );
  if( on )
   ct += v_weights[ k ];
  };
 for( const auto & b : v_b )
  term( b );
 for( const auto & b : l_b )
  term( b );

 f_obj.set_function( new LinearFunction( std::move( coeffs ) , ct ) ,
		     eNoMod );
 f_obj.set_sense( Objective::eMin , eNoMod );
 set_objective( & f_obj , eNoMod );

 AR |= HasObj;
 }

/*--------------------------------------------------------------------------*/

Block::Index CSPBlock::slot_variable( Index s ) const
{
 const auto & start = v_universe.starts();
 return( Index( std::upper_bound( start.begin() , start.end() , s ) -
		start.begin() ) - 1 );
 }

/*--------------------------------------------------------------------------*/

ColVariable & CSPBlock::var( Index i )
{
 if( ( ! ( AR & HasVar ) ) || ( i >= get_number_variables() ) )
  throw( std::logic_error( "CSPBlock::var: the ColVariable have not been "
			   "generated" ) );
 if( f_structure == kNoStructure )
  return( v_var[ i ] );
 return( group_Block( v_group[ i ] ).var( v_local[ i ] ) );
 }

/*--------------------------------------------------------------------------*/

ColVariable & CSPBlock::indicator( Index s )
{
 if( ( ! ( AR & HasVar ) ) || ( s >= get_number_values() ) )
  throw( std::logic_error( "CSPBlock::indicator: the ColVariable have not "
			   "been generated" ) );
 if( f_structure == kNoStructure ) {
  if( v_y.empty() )
   throw( std::logic_error( "CSPBlock::indicator: there are no "
			    "indicators" ) );
  return( v_y[ s ] );
  }
 const auto i = slot_variable( s );
 auto & sub = group_Block( v_group[ i ] );
 return( sub.indicator( sub.v_universe.starts()[ v_local[ i ] ] +
			( s - v_universe.starts()[ i ] ) ) );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::set_abstract_solution( std::span< const int > a )
{
 check_assignment( a , "CSPBlock::set_abstract_solution" );
 if( ! ( AR & HasVar ) )  // nothing to write into
  return;

 if( f_structure != kNoStructure ) {  // to the sub-Block, copies included
  std::vector< v_int > la( v_Block.size() );
  for( Index g = 0 ; g < v_Block.size() ; ++g )
   la[ g ].resize( group_Block( g ).get_number_variables() );
  for( Index i = 0 ; i < a.size() ; ++i )
   la[ v_group[ i ] ][ v_local[ i ] ] = a[ i ];
  for( const auto & [ g , v , l ] : v_copies )
   la[ g ][ l ] = a[ v ];
  for( Index g = 0 ; g < v_Block.size() ; ++g )
   group_Block( g ).set_abstract_solution( la[ g ] );
  return;
  }

 for( Index i = 0 ; i < a.size() ; ++i )
  v_var[ i ].set_value( a[ i ] );
 for( Index k = 0 ; k < v_bk.size() ; ++k )
  if( v_bk[ k ] )
   v_bk[ k ]->set_value( is_satisfied( k , a ) ? 1 : 0 );
 if( v_y.empty() )
  return;
 const auto & start = v_universe.starts();
 const auto & val = v_universe.values();
 for( Index i = 0 ; i < a.size() ; ++i )
  for( auto sl = start[ i ] ; sl < start[ i + 1 ] ; ++sl )
   v_y[ sl ].set_value( val[ sl ] == a[ i ] ? 1 : 0 );
 }

/*--------------------------------------------------------------------------*/
/*----------------- Methods for reading the data of the CSPBlock -----------*/
/*--------------------------------------------------------------------------*/

Block::Index CSPBlock::value_index( Index i , int d ) const
{
 if( i >= get_number_variables() )
  return( Inf< Index >() );
 const auto u = get_universe( i );
 auto it = std::lower_bound( u.begin() , u.end() , d );
 if( ( it == u.end() ) || ( *it != d ) )
  return( Inf< Index >() );
 return( v_universe.starts()[ i ] + Index( it - u.begin() ) );
 }

/*--------------------------------------------------------------------------*/

CSPBlock::v_int CSPBlock::get_domain( Index i ) const
{
 v_int d;
 const auto u = get_universe( i );
 const auto first = v_universe.starts()[ i ];
 for( Index j = 0 ; j < u.size() ; ++j )
  if( v_domain[ first + j ] )
   d.push_back( u[ j ] );
 return( d );
 }

/*--------------------------------------------------------------------------*/

bool CSPBlock::has_costs( void ) const
{
 return( std::any_of( v_costs.begin() , v_costs.end() ,
		      []( double c ) { return( c != 0 ); } ) );
 }

/*--------------------------------------------------------------------------*/

bool CSPBlock::all_hard( void ) const
{
 return( std::all_of( v_weights.begin() , v_weights.end() ,
		      []( double w ) { return( w == Inf< double >() ); } ) );
 }

/*--------------------------------------------------------------------------*/

bool CSPBlock::has_soft( void ) const
{
 for( Index k = 0 ; k < get_number_constraints() ; ++k )
  if( v_active[ k ] && ( ! is_hard( k ) ) )
   return( true );
 return( false );
 }

/*--------------------------------------------------------------------------*/
/*------------- Methods for checking the state of the CSPBlock -------------*/
/*--------------------------------------------------------------------------*/

void CSPBlock::check_assignment( std::span< const int > a ,
				 const char * method ) const
{
 if( a.size() != get_number_variables() )
  throw( std::invalid_argument( std::string( "CSPBlock::" ) + method +
				": one value per variable is needed" ) );
 }

/*--------------------------------------------------------------------------*/

template< class Val >
bool CSPBlock::satisfied( Index k , Val && val ) const
{
 const auto s = v_scope[ k ];
 const auto p = v_param[ k ];
 const auto n = s.size();

 switch( v_kind[ k ] ) {
  case( kExtension ):
  case( kConflicts ): {
   bool found = false;
   for( std::size_t t = 0 ; ( ! found ) && ( t < p.size() ) ; t += n ) {
    std::size_t i = 0;
    while( ( i < n ) && ( val( i ) == p[ t + i ] ) )
     ++i;
    found = ( i == n );
    }
   return( found == ( v_kind[ k ] == kExtension ) );
   }
  case( kLinear ): {
   long long lhs = 0;
   for( std::size_t i = 0 ; i < n ; ++i )
    lhs += ( long long ) p[ i ] * val( i );
   const long long b = p[ n + 1 ];
   switch( p[ n ] ) {
    case( kLE ): return( lhs <= b );
    case( kEQ ): return( lhs == b );
    default:     return( lhs != b );
    }
   }
  case( kAllDifferent ): {
   v_int v;
   v.reserve( n );
   for( std::size_t i = 0 ; i < n ; ++i )
    v.push_back( val( i ) );
   std::sort( v.begin() , v.end() );
   return( std::adjacent_find( v.begin() , v.end() ) == v.end() );
   }
  case( kElement ): {
   const long long idx = ( long long ) val( 0 ) - p[ 0 ];
   if( ( idx < 0 ) || ( idx >= ( long long ) n - 2 ) )
    return( false );
   return( val( 2 + idx ) == val( 1 ) );
   }
  case( kCumulative ): {
   // the usage changes at the starts and at the ends of the tasks, the
   // ends coming first at the same time, as a task is over at s_j + d_j
   std::vector< std::pair< long long , long long > > ev;
   for( std::size_t j = 0 ; j < n ; ++j )
    if( p[ j ] && p[ n + j ] ) {
     ev.emplace_back( val( j ) , p[ n + j ] );
     ev.emplace_back( ( long long ) val( j ) + p[ j ] , - p[ n + j ] );
     }
   std::sort( ev.begin() , ev.end() );
   long long use = 0;
   for( const auto & e : ev )
    if( ( use += e.second ) > p[ 2 * n ] )
     return( false );
   return( true );
   }
  default:
   return( false );
  }
 }

/*--------------------------------------------------------------------------*/

bool CSPBlock::is_satisfied( Index k , std::span< const int > a ) const
{
 check_assignment( a , "is_satisfied" );
 if( k >= get_number_constraints() )
  throw( std::invalid_argument( "CSPBlock::is_satisfied: constraint " +
				std::to_string( k ) + " does not exist" ) );
 const auto s = v_scope[ k ];
 return( satisfied( k , [ & ]( std::size_t j ) { return( a[ s[ j ] ] ); } ) );
 }

/*--------------------------------------------------------------------------*/

bool CSPBlock::is_satisfied_abstract( Index k ) const
{
 if( k >= get_number_constraints() )
  throw( std::invalid_argument( "CSPBlock::is_satisfied_abstract: "
				"constraint " + std::to_string( k ) +
				" does not exist" ) );
 const auto s = v_scope[ k ];
 return( satisfied( k , [ & ]( std::size_t j ) {
  return( int( std::lround( v_var[ s[ j ] ].get_value() ) ) ); } ) );
 }

/*--------------------------------------------------------------------------*/

bool CSPBlock::is_feasible( std::span< const int > a ) const
{
 check_assignment( a , "is_feasible" );
 for( Index i = 0 ; i < a.size() ; ++i )
  if( ! in_domain( i , a[ i ] ) )
   return( false );
 for( Index k = 0 ; k < get_number_constraints() ; ++k )
  if( v_active[ k ] && is_hard( k ) && ( ! is_satisfied( k , a ) ) )
   return( false );
 return( true );
 }

/*--------------------------------------------------------------------------*/

double CSPBlock::get_violated_weight( std::span< const int > a ) const
{
 check_assignment( a , "get_violated_weight" );
 double w = 0;
 for( Index k = 0 ; k < get_number_constraints() ; ++k )
  if( v_active[ k ] && ( ! is_hard( k ) ) && ( ! is_satisfied( k , a ) ) )
   w += v_weights[ k ];
 return( w );
 }

/*--------------------------------------------------------------------------*/

double CSPBlock::get_objective_value( std::span< const int > a ) const
{
 double c = get_violated_weight( a );
 for( Index i = 0 ; i < a.size() ; ++i ) {
  const auto s = value_index( i , a[ i ] );
  if( s == Inf< Index >() )
   throw( std::invalid_argument( "CSPBlock::get_objective_value: value " +
				 std::to_string( a[ i ] ) + " not in the "
				 "universe of variable " +
				 std::to_string( i ) ) );
  c += v_costs[ s ];
  }
 return( c );
 }

/*--------------------------------------------------------------------------*/

bool CSPBlock::is_feasible( bool useabstract , Configuration * fsbc )
{
 if( ! useabstract )
  return( Block::is_feasible( false , fsbc ) );

 if( ! ( AR & HasCns ) )
  throw( std::logic_error( "CSPBlock::is_feasible: the abstract constraints "
			   "are not generated" ) );

 if( f_structure != kNoStructure ) {  // the sub-Block, and what ties them
  for( auto sub : v_Block )
   if( ! sub->is_feasible( true , fsbc ) )
    return( false );
  for( auto & r : v_link_c ) {
   r.compute();
   if( ! r.feasible() )
    return( false );
   }
  return( true );
  }

 const auto chk = []( auto & vec ) {
  for( auto & c : vec ) {
   if( c.is_relaxed() )
    continue;
   c.compute();
   if( ! c.feasible() )
    return( false );
   }
  return( true );
  };

 return( chk( v_box ) && chk( v_lin ) && chk( v_ne ) && chk( v_alldiff ) &&
	 chk( v_table ) && chk( v_element ) && chk( v_cumul ) &&
	 chk( v_half ) && chk( l_lin ) && chk( l_ne ) && chk( l_alldiff ) &&
	 chk( l_table ) && chk( l_element ) && chk( l_cumul ) &&
	 chk( l_half ) && chk( v_onehot ) && chk( v_channel ) );
 }

/*--------------------------------------------------------------------------*/
/*------------------------ Methods for the Solution ------------------------*/
/*--------------------------------------------------------------------------*/

Solution * CSPBlock::get_Solution( Configuration * , bool emptys )
{
 auto sol = new ColVariableSolution();
 if( ! emptys )
  sol->read( this );
 return( sol );
 }

/*--------------------------------------------------------------------------*/

bool CSPBlock::is_sol_feasible( Solution * sol , Configuration * fsbc )
{
 const auto cs = dynamic_cast< const ColVariableSolution * >( sol );
 if( ( ! cs ) || sol->is_direction() )
  return( false );

 // the tolerance of a value on the nearest integer, a SimpleConfiguration<
 // double > given or in the BlockConfig, DefaultFeasTol otherwise
 if( ( ! fsbc ) && f_BlockConfig )
  fsbc = f_BlockConfig->f_is_feasible_Configuration;
 double tol = DefaultFeasTol;
 if( const auto tc = dynamic_cast< SimpleConfiguration< double > * >( fsbc ) )
  tol = tc->value();

 // the values of the group "x", the first of each Block, each within the
 // tolerance of an integer
 const auto n = get_number_variables();
 const auto x_of = [ tol ]( const ColVariableSolution & c , Index l ,
			    int & v ) {
  const auto & sv = c.get_static_variable_values();
  if( sv.empty() || ( l >= sv.front().size() ) )
   return( false );
  const double x = sv.front()[ l ];
  v = int( std::lround( x ) );
  return( std::abs( x - v ) <= tol * std::max( 1.0 , std::abs( x ) ) );
  };
 v_int a( n );
 if( f_structure == kNoStructure ) {
  for( Index i = 0 ; i < n ; ++i )
   if( ! x_of( *cs , i , a[ i ] ) )
    return( false );
  }
 else {  // the sub-Block, a copy having the value of its original
  const auto & ns = cs->get_nested_solutions();
  if( ns.size() != v_Block.size() )
   return( false );
  for( Index i = 0 ; i < n ; ++i )
   if( ! x_of( ns[ v_group[ i ] ] , v_local[ i ] , a[ i ] ) )
    return( false );
  for( const auto & [ g , v , l ] : v_copies ) {
   int c = 0;
   if( ( ! x_of( ns[ g ] , l , c ) ) || ( c != a[ v ] ) )
    return( false );
   }
  }
 return( is_feasible( std::span< const int >( a ) ) );
 }

/*--------------------------------------------------------------------------*/
/*------------------------- Methods for serializing ------------------------*/
/*--------------------------------------------------------------------------*/

void CSPBlock::serialize( netCDF::NcGroup & group ) const
{
 Block::serialize( group );

 if( ! f_search.empty() )
  group.putAtt( "Search" , f_search );
 auto nv = group.addDim( "NumberVariables" , get_number_variables() );
 if( ! get_number_variables() )
  return;
 auto nval = group.addDim( "NumberValues" , get_number_values() );
 group.addVar( "Universe" , netCDF::NcInt() , nval ).putVar(
					     v_universe.values().data() );
 std::vector< unsigned int > start( v_universe.starts().begin() ,
				    v_universe.starts().end() - 1 );
 group.addVar( "UniverseStart" , netCDF::NcUint() , nv ).putVar(
							     start.data() );
 if( std::find( v_domain.begin() , v_domain.end() , 0 ) != v_domain.end() )
  group.addVar( "Domain" , netCDF::NcUbyte() , nval ).putVar(
							   v_domain.data() );
 if( has_costs() )
  group.addVar( "Costs" , netCDF::NcDouble() , nval ).putVar(
							   v_costs.data() );
 if( ! v_group.empty() )
  group.addVar( "VariableGroups" , netCDF::NcInt() , nv ).putVar(
							    v_group.data() );

 if( v_kind.empty() )
  return;
 auto nc = group.addDim( "NumberConstraints" , v_kind.size() );
 group.addVar( "ConstraintKind" , netCDF::NcInt() , nc ).putVar(
							     v_kind.data() );
 put_ragged( group , v_scope , "Scope" , "NumberScopeEntries" , nc );
 put_ragged( group , v_param , "Parameters" , "NumberParameterEntries" , nc );
 if( ! all_hard() )
  group.addVar( "Weights" , netCDF::NcDouble() , nc ).putVar(
							  v_weights.data() );
 if( std::find( v_active.begin() , v_active.end() , 0 ) != v_active.end() )
  group.addVar( "Active" , netCDF::NcUbyte() , nc ).putVar(
							   v_active.data() );
 }

/*--------------------------------------------------------------------------*/
/*-------------------------- Methods for printing --------------------------*/
/*--------------------------------------------------------------------------*/

void CSPBlock::print( std::ostream & output , char vlvl ) const
{
 const auto n = get_number_variables();
 if( vlvl != 'C' ) {
  output << "CSPBlock with " << n << " variables and "
	 << get_number_constraints() << " constraints" << std::endl;
  return;
  }

 // the costs are those of "minimize x_v" (sign 1) or "maximize x_v" (sign
 // -1) if they are 0 but for the variable v, whose value d costs sign * d
 int ov = -1 , os = 0;
 bool annotate = false;
 for( Index i = 0 ; ( ! annotate ) && ( i < n ) ; ++i ) {
  const auto u = get_universe( i );
  const auto first = v_universe.starts()[ i ];
  if( std::all_of( v_costs.begin() + first ,
		   v_costs.begin() + first + u.size() ,
		   []( double c ) { return( c == 0 ); } ) )
   continue;
  int sign = 0;
  for( int s : { 1 , -1 } ) {
   Index j = 0;
   while( ( j < u.size() ) &&
	  ( v_costs[ first + j ] == s * double( u[ j ] ) ) )
    ++j;
   if( j == u.size() )
    sign = s;
   }
  if( ( ov >= 0 ) || ( ! sign ) )
   annotate = true;  // more than one variable, or not a linear cost
  else {
   ov = int( i );
   os = sign;
   }
  }

 const auto prec = output.precision(
			     std::numeric_limits< double >::max_digits10 );
 output << "% CSPBlock: " << n << " variables, " << get_number_constraints()
	<< " constraints" << std::endl;
 for( Index i = 0 ; i < n ; ++i ) {
  const auto u = get_universe( i );
  const auto d = get_domain( i );
  output << "var ";
  print_set( output , d );
  output << ": x" << i;
  if( d.size() != u.size() ) {
   output << " :: universe(";
   print_set( output , u );
   output << ")";
   }
  if( ! v_group.empty() )
   output << " :: group(" << v_group[ i ] << ")";
  const auto first = v_universe.starts()[ i ];
  if( annotate &&
      std::any_of( v_costs.begin() + first ,
		   v_costs.begin() + first + u.size() ,
		   []( double c ) { return( c != 0 ); } ) ) {
   output << " :: cost([";
   for( Index j = 0 ; j < u.size() ; ++j )
    output << ( j ? "," : "" ) << v_costs[ first + j ];
   output << "])";
   }
  output << ";" << std::endl;
  }

 static const char * lin[] = { "int_lin_le" , "int_lin_eq" , "int_lin_ne" };
 for( Index k = 0 ; k < get_number_constraints() ; ++k ) {
  const auto s = v_scope[ k ];
  const auto p = v_param[ k ];
  const auto m = s.size();
  output << "constraint ";
  switch( v_kind[ k ] ) {
   case( kExtension ):
   case( kConflicts ):
    output << ( v_kind[ k ] == kExtension ? "fzn_table_int("
					  : "csp_table_int_neg(" );
    print_array( output , s , "x" );
    output << ",";
    print_array( output , p );
    break;
   case( kLinear ):
    output << lin[ p[ m ] ] << "(";
    print_array( output , p.first( m ) );
    output << ",";
    print_array( output , s , "x" );
    output << "," << p[ m + 1 ];
    break;
   case( kAllDifferent ):
    output << "fzn_all_different_int(";
    print_array( output , s , "x" );
    break;
   case( kElement ):
    if( p[ 0 ] == 1 )
     output << "array_var_int_element(x" << s[ 0 ] << ",";
    else
     output << "csp_element_offset(x" << s[ 0 ] << "," << p[ 0 ] << ",";
    print_array( output , s.subspan( 2 ) , "x" );
    output << ",x" << s[ 1 ];
    break;
   case( kCumulative ):
    output << "fzn_cumulative(";
    print_array( output , s , "x" );
    output << ",";
    print_array( output , p.first( m ) );
    output << ",";
    print_array( output , p.subspan( m , m ) );
    output << "," << p[ 2 * m ];
    break;
   }
  output << ")";
  if( ! is_hard( k ) )
   output << " :: weight(" << v_weights[ k ] << ")";
  if( ! v_active[ k ] )
   output << " :: inactive";
  output << ";" << std::endl;
  }

 output << "solve ";
 if( ! f_search.empty() )
  output << ":: " << f_search << " ";
 if( ( ov >= 0 ) && ( ! annotate ) )
  output << ( os > 0 ? "minimize" : "maximize" ) << " x" << ov << ";"
	 << std::endl;
 else
  output << "satisfy;" << std::endl;
 output.precision( prec );
 }

/*--------------------------------------------------------------------------*/
/*----------- METHODS FOR MODIFYING THE PHYSICAL REPRESENTATION ------------*/
/*--------------------------------------------------------------------------*/

void CSPBlock::chg_domains( Subset && nms , v_v_int && domains , bool ordered ,
			    ModParam issueMod , ModParam issueAMod )
{
 if( nms.empty() )  // nothing to change
  return;
 if( domains.size() < nms.size() )
  throw( std::invalid_argument( "CSPBlock::chg_domains: fewer domains than "
				"variables" ) );
 domains.resize( nms.size() );
 if( ! ordered )
  sort_along( nms , domains );
 check_subset( nms , get_number_variables() , "CSPBlock::chg_domains" ,
	       "variable" );

 // the new flags of each variable, all checked before anything changes;
 // in a dry run they have been changed already, and the type says all
 // that may have happened to all the variables
 const bool dry = ! not_dry_run( issueMod );
 // the abstract view is written, and the domain beneath it with it, unless
 // the abstract representation has made the change itself
 const bool view = ( ! dry ) && ( f_structure == kNoStructure ) &&
                   ( AR & HasVar ) && not_dry_run( issueAMod );
 Modification::ModConcern c = 0;
 Subset changed , synced;
 std::vector< v_flag > nf;
 for( Index k = 0 ; k < nms.size() ; ++k ) {
  const auto i = nms[ k ];
  const auto first = v_universe.starts()[ i ];
  v_flag f( get_universe( i ).size() , 0 );
  for( auto d : domains[ k ] ) {
   const auto s = value_index( i , d );
   if( s == Inf< Index >() )
    throw( std::invalid_argument( "CSPBlock::chg_domains: value " +
				  std::to_string( d ) + " not in the "
				  "universe of variable " +
				  std::to_string( i ) ) );
   f[ s - first ] = 1;
   }
  bool any = false;
  for( Index j = 0 ; j < f.size() ; ++j )
   if( f[ j ] != v_domain[ first + j ] ) {
    any = true;
    c |= f[ j ] ? Modification::eRegnGrow : Modification::eRegnShrink;
    }
  if( any || dry ) {
   changed.push_back( i );
   nf.push_back( std::move( f ) );
   }
  else  // the domain stays, but it is the new one beneath the view
   if( view && ( ! std::equal( f.begin() , f.end() ,
			       v_base.begin() + first ) ) )
    synced.push_back( i );
  }

 for( auto i : synced )  // no Modification of the domain, which is as it was
  sync_abstract( i , issueAMod );
 if( changed.empty() ) {
  check_invariant();
  return;  // nothing changes, avoid issuing the Modification
  }

 // with a structure, what changes goes to the sub-Block of the group of
 // each variable and to each one holding a copy of it, as the values that
 // leave and join their domains, so that a restriction of their own
 // stays, and they change their own representations; their universes are
 // those of the father, so that all is checked here, before anything
 // changes
 std::map< Index , std::pair< Subset , v_v_int > > sd;
 if( ( ! dry ) && ( f_structure != kNoStructure ) )
  for( Index k = 0 ; k < changed.size() ; ++k ) {
   const auto i = changed[ k ];
   const auto u = get_universe( i );
   const auto first = v_universe.starts()[ i ];
   const auto to = [ & ]( Index g , Index l ) {
    const auto & sub = group_Block( g );
    const auto sf = sub.v_universe.starts()[ l ];
    v_int d;
    for( Index j = 0 ; j < u.size() ; ++j ) {
     const bool o = v_domain[ first + j ] , n = nf[ k ][ j ];
     if( o == n ? bool( sub.v_domain[ sf + j ] ) : n )
      d.push_back( u[ j ] );
     }
    auto & [ loc , dom ] = sd[ g ];
    loc.push_back( l );
    dom.push_back( std::move( d ) );
    };
   to( v_group[ i ] , v_local[ i ] );
   for( const auto & [ g , v , l ] : v_copies )
    if( v == i )
     to( g , l );
   }

 if( dry )
  c = CSPBlockMod::changes_of( CSPBlockMod::eChgDomain );
 else {
  for( Index k = 0 ; k < changed.size() ; ++k )
   std::copy( nf[ k ].begin() , nf[ k ].end() ,
	      v_domain.begin() + v_universe.starts()[ changed[ k ] ] );

  if( f_structure != kNoStructure )
   for( auto & [ g , ld ] : sd )
    group_Block( g ).chg_domains( std::move( ld.first ) ,
				  std::move( ld.second ) , false , issueMod ,
				  issueAMod );
  else
   if( view )
    for( auto i : changed )
     sync_abstract( i , issueAMod );
  }

 c |= Modification::eModPhys;
 if( issue_pmod( issueMod , c ) ) {
  auto mod = std::make_shared< CSPBlockSbstMod >( this ,
			     CSPBlockMod::eChgDomain , std::move( changed ) );
  mod->set_changes( c );
  add_Modification( mod , Observer::par2chnl( issueMod ) );
  }
 check_invariant();
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::chg_domains( v_v_int && domains , Range rng ,
			    ModParam issueMod , ModParam issueAMod )
{
 rng.second = std::min( rng.second , Index( get_number_variables() ) );
 if( rng.second <= rng.first )  // nothing to change
  return;
 Subset nms( rng.second - rng.first );
 std::iota( nms.begin() , nms.end() , rng.first );
 chg_domains( std::move( nms ) , std::move( domains ) , true , issueMod ,
	      issueAMod );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::sync_abstract( Index i , ModParam issueAMod )
{
 // the domain written by the physical side is what is beneath the view,
 // and the view is written so as to let it through, and nothing else: the
 // box is its min..max (an empty box if it is empty), a fixing of the
 // ColVariable or of an indicator to 1 stays only if the domain is within
 // its value, and the indicators out of it are fixed to 0, those in it not
 // [see the invariant in the class]
 const auto first = v_universe.starts()[ i ];
 const auto last = v_universe.starts()[ i + 1 ];
 const auto & val = v_universe.values();
 const auto par = un_ModBlock( issueAMod );
 std::copy( v_domain.begin() + first , v_domain.begin() + last ,
	    v_base.begin() + first );
 bool any = false;
 long lo = 0 , hi = 0;
 for( auto s = first ; s < last ; ++s )
  if( v_domain[ s ] ) {
   lo = any ? std::min< long >( lo , val[ s ] ) : val[ s ];
   hi = any ? std::max< long >( hi , val[ s ] ) : val[ s ];
   any = true;
   }
 const auto alone = [ & ]( long d ) {  // the domain is within { d }
  for( auto s = first ; s < last ; ++s )
   if( v_domain[ s ] && ( val[ s ] != d ) )
    return( false );
  return( true );
  };

 if( AR & HasCns )
  set_box( i , any ? lo : 1 , any ? hi : 0 , par );

 auto & x = v_var[ i ];
 if( x.is_fixed() && ( ! alone( std::lround( x.get_value() ) ) ) )
  x.is_fixed( false , par );

 for( auto s = first ; s < v_y.size() && s < last ; ++s ) {
  auto & y = v_y[ s ];
  const bool fixed = y.is_fixed() , one = fixed && ( y.get_value() > 0.5 );
  if( ! v_domain[ s ] ) {
   if( fixed && ! one )
    continue;
   if( fixed )
    y.is_fixed( false , par );
   y.set_value( 0 );
   y.is_fixed( true , par );
   }
  else
   if( fixed && ( ( ! one ) || ( ! alone( val[ s ] ) ) ) )
    y.is_fixed( false , par );
  }
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::set_box( Index i , double lo , double hi , ModParam par )
{
 // the side that widens first, so that the box is never empty in between
 // unless it is so at the end
 auto & bx = v_box[ i ];
 if( lo > bx.get_rhs() ) {
  if( bx.get_rhs() != hi )
   bx.set_rhs( hi , par );
  if( bx.get_lhs() != lo )
   bx.set_lhs( lo , par );
  }
 else {
  if( bx.get_lhs() != lo )
   bx.set_lhs( lo , par );
  if( bx.get_rhs() != hi )
   bx.set_rhs( hi , par );
  }
 }

/*--------------------------------------------------------------------------*/

CSPBlock::v_flag CSPBlock::abstract_domain( Index i ) const
{
 const auto first = v_universe.starts()[ i ];
 const auto last = v_universe.starts()[ i + 1 ];
 const auto & val = v_universe.values();

 // a value is there if it is beneath the view, within the box, and not
 // excluded by a fixing: of the ColVariable to another value, of its
 // indicator to 0, of the indicator of another value to 1
 const bool box = AR & HasCns;
 const double lo = box ? v_box[ i ].get_lhs() : 0;
 const double hi = box ? v_box[ i ].get_rhs() : 0;
 const bool fx = v_var[ i ].is_fixed();
 const long dx = fx ? std::lround( v_var[ i ].get_value() ) : 0;
 auto one = Inf< Index >();
 bool ones = false;  // more than one fixed to 1: nothing is left
 if( ! v_y.empty() )
  for( auto s = first ; s < last ; ++s )
   if( v_y[ s ].is_fixed() && ( v_y[ s ].get_value() > 0.5 ) ) {
    ones = ones || ( one != Inf< Index >() );
    one = s;
    }

 v_flag f( last - first , 0 );
 for( auto s = first ; s < last ; ++s ) {
  bool keep = v_base[ s ];
  if( box )
   keep = keep && ( lo <= val[ s ] ) && ( val[ s ] <= hi );
  if( fx )
   keep = keep && ( val[ s ] == dx );
  if( ! v_y.empty() ) {
   if( v_y[ s ].is_fixed() && ( v_y[ s ].get_value() < 0.5 ) )
    keep = false;
   if( ( ( one != Inf< Index >() ) && ( one != s ) ) || ones )
    keep = false;
   }
  f[ s - first ] = keep;
  }
 return( f );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::check_invariant( void ) const
{
#ifndef NDEBUG
 // the current domain is what the view leaves of the domain beneath it
 if( ( f_structure != kNoStructure ) || ( ! ( AR & HasVar ) ) )
  return;
 for( Index i = 0 ; i < get_number_variables() ; ++i ) {
  const auto f = abstract_domain( i );
  assert( std::equal( f.begin() , f.end() ,
		      v_domain.begin() + v_universe.starts()[ i ] ) );
  }
#endif
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::save_state( Index i , std::vector< double > & st ) const
{
 // the size of the universe, the domain, then, each after a 0/1 saying
 // whether it is there, what is beneath the view, the box, the fixing of
 // the ColVariable and those of the indicators
 const auto first = v_universe.starts()[ i ];
 const auto last = v_universe.starts()[ i + 1 ];
 const bool own = f_structure == kNoStructure;
 const auto fix = [ & ]( const ColVariable & v ) {
  st.push_back( v.is_fixed() ? 1 : 0 );
  st.push_back( v.get_value() );
  };
 st.push_back( double( last - first ) );
 st.insert( st.end() , v_domain.begin() + first , v_domain.begin() + last );
 const bool base = own && ( AR & HasVar );
 st.push_back( base ? 1 : 0 );
 if( base )
  st.insert( st.end() , v_base.begin() + first , v_base.begin() + last );
 const bool box = own && ( AR & HasCns );
 st.push_back( box ? 1 : 0 );
 if( box ) {
  st.push_back( v_box[ i ].get_lhs() );
  st.push_back( v_box[ i ].get_rhs() );
  }
 st.push_back( base ? 1 : 0 );
 if( base )
  fix( v_var[ i ] );
 const bool ind = base && ( ! v_y.empty() );
 st.push_back( ind ? 1 : 0 );
 if( ind )
  for( auto s = first ; s < last ; ++s )
   fix( v_y[ s ] );

 // with a structure, then the state of each sub-Block holding the variable
 if( ! own ) {
  group_Block( v_group[ i ] ).save_state( v_local[ i ] , st );
  for( const auto & [ g , v , l ] : v_copies )
   if( v == i )
    group_Block( g ).save_state( l , st );
  }
 }

/*--------------------------------------------------------------------------*/

bool CSPBlock::state_fits( Index i , const double * & p ,
			   const double * end ) const
{
 const auto n = v_universe.starts()[ i + 1 ] - v_universe.starts()[ i ];
 const auto take = [ & ]( std::size_t k ) {
  if( std::size_t( end - p ) < k )
   return( false );
  p += k;
  return( true );
  };
 if( ( p == end ) || ( *p != double( n ) ) )
  return( false );
 ++p;
 if( ! take( n ) )
  return( false );
 for( const std::size_t k : { n , std::size_t( 2 ) , std::size_t( 2 ) ,
			     2 * n } ) {
  if( p == end )
   return( false );
  if( *( p++ ) != 0 )
   if( ! take( k ) )
    return( false );
  }
 if( f_structure != kNoStructure ) {
  if( ! group_Block( v_group[ i ] ).state_fits( v_local[ i ] , p , end ) )
   return( false );
  for( const auto & [ g , v , l ] : v_copies )
   if( ( v == i ) && ( ! group_Block( g ).state_fits( l , p , end ) ) )
    return( false );
  }
 return( true );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::load_state( Index i , const double * & p , ModParam issueMod ,
			   ModParam issueAMod )
{
 const auto first = v_universe.starts()[ i ];
 const auto n = Index( *( p++ ) );
 const bool own = f_structure == kNoStructure;
 const auto par = un_ModBlock( issueAMod );

 // the domain, what it changes being said exactly
 Modification::ModConcern c = 0;
 for( Index j = 0 ; j < n ; ++j , ++p ) {
  const unsigned char f = ( *p != 0 );
  if( f != v_domain[ first + j ] )
   c |= f ? Modification::eRegnGrow : Modification::eRegnShrink;
  v_domain[ first + j ] = f;
  }

 // the abstract view, where the state and the CSPBlock both have it
 const auto fix = [ & ]( ColVariable & v , double fixed , double value ) {
  if( v.is_fixed() && ( ( ! fixed ) || ( v.get_value() != value ) ) )
   v.is_fixed( false , par );
  if( fixed && ( ! v.is_fixed() ) ) {
   v.set_value( value );
   v.is_fixed( true , par );
   }
  };
 const bool view = own && ( AR & HasVar ) && not_dry_run( issueAMod );
 // a part of the view that the state has not, generated after it was
 // saved, is built as the generation does: on the domain beneath the view
 // for the box and for the indicators, and on the domain as chg_domains()
 // does if that is what is missing [see sync_abstract()]
 const bool base = *( p++ ) != 0;
 if( base )
  for( Index j = 0 ; j < n ; ++j , ++p )
   if( view )
    v_base[ first + j ] = ( *p != 0 );
 const bool box = *( p++ ) != 0;
 if( box ) {
  if( view && ( AR & HasCns ) )
   set_box( i , p[ 0 ] , p[ 1 ] , par );
  p += 2;
  }
 if( *( p++ ) != 0 ) {  // the fixing of the ColVariable
  if( view )
   fix( v_var[ i ] , p[ 0 ] , p[ 1 ] );
  p += 2;
  }
 const bool ind = *( p++ ) != 0;
 if( ind ) {
  for( Index j = 0 ; j < n ; ++j , p += 2 )
   if( view && ( ! v_y.empty() ) )
    fix( v_y[ first + j ] , p[ 0 ] , p[ 1 ] );
  }
 if( view ) {
  if( ! base )
   sync_abstract( i , issueAMod );
  else {
   const auto & val = v_universe.values();
   if( ( ! box ) && ( AR & HasCns ) ) {  // the min..max of the base
    bool any = false;
    double lo = 1 , hi = 0;
    for( Index j = 0 ; j < n ; ++j )
     if( v_base[ first + j ] ) {
      lo = any ? std::min( lo , double( val[ first + j ] ) )
	       : val[ first + j ];
      hi = any ? std::max( hi , double( val[ first + j ] ) )
	       : val[ first + j ];
      any = true;
      }
    set_box( i , lo , hi , par );
    }
   if( ( ! ind ) && ( ! v_y.empty() ) )  // those out of the base fixed
    for( Index j = 0 ; j < n ; ++j ) {
     auto & y = v_y[ first + j ];
     if( v_base[ first + j ] ) {
      if( y.is_fixed() )
       y.is_fixed( false , par );
      }
     else
      fix( y , 1 , 0 );
     }
   }
  }

 if( c && issue_pmod( issueMod , c | Modification::eModPhys ) ) {
  auto mod = std::make_shared< CSPBlockSbstMod >( this ,
				    CSPBlockMod::eChgDomain , Subset{ i } );
  mod->set_changes( c | Modification::eModPhys );
  add_Modification( mod , Observer::par2chnl( issueMod ) );
  }

 if( ! own ) {  // the sub-Block holding the variable
  group_Block( v_group[ i ] ).load_state( v_local[ i ] , p , issueMod ,
					  issueAMod );
  for( const auto & [ g , v , l ] : v_copies )
   if( v == i )
    group_Block( g ).load_state( l , p , issueMod , issueAMod );
  }
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::add_values( Subset && nms , v_v_int && values ,
			   ModParam issueMod , ModParam issueAMod )
{
 check_no_structure( "CSPBlock::add_values" );
 if( ! v_y.empty() )
  throw( std::logic_error( "CSPBlock::add_values: the indicators "
			   "cannot follow the change" ) );
 if( nms.empty() )  // nothing to change
  return;
 if( values.size() < nms.size() )
  throw( std::invalid_argument( "CSPBlock::add_values: fewer sets of values "
				"than variables" ) );
 values.resize( nms.size() );
 sort_along( nms , values );
 check_subset( nms , get_number_variables() , "CSPBlock::add_values" ,
	       "variable" );

 // the values really new of each variable; in a dry run they have been
 // added already, and all the variables are said to have changed
 const bool dry = ! not_dry_run( issueMod );
 Subset changed;
 std::vector< v_int > nv( get_number_variables() );
 for( Index k = 0 ; k < nms.size() ; ++k ) {
  const auto i = nms[ k ];
  auto & v = values[ k ];
  sort_unique( v );
  const auto u = get_universe( i );
  std::set_difference( v.begin() , v.end() , u.begin() , u.end() ,
		       std::back_inserter( nv[ i ] ) );
  if( dry || ( ! nv[ i ].empty() ) )
   changed.push_back( i );
  }
 if( changed.empty() )
  return;  // nothing changes, avoid issuing the Modification

 if( ! dry ) {
  // the universes merged, and the domains and the costs along with them
  v_int val;
  std::vector< std::size_t > start = { 0 };
  v_flag dom , base;
  v_dbl cost;
  const bool view = ! v_base.empty();
  const bool sync = view && not_dry_run( issueAMod );
  for( Index i = 0 ; i < get_number_variables() ; ++i ) {
   const auto u = get_universe( i );
   auto first = v_universe.starts()[ i ];
   std::size_t a = 0 , b = 0;
   while( ( a < u.size() ) || ( b < nv[ i ].size() ) )
    if( ( b == nv[ i ].size() ) ||
	( ( a < u.size() ) && ( u[ a ] < nv[ i ][ b ] ) ) ) {
     val.push_back( u[ a ] );
     dom.push_back( v_domain[ first + a ] );
     if( view )
      base.push_back( v_base[ first + a ] );
     cost.push_back( v_costs[ first + a ] );
     ++a;
     }
    else {  // a new value
     val.push_back( nv[ i ][ b++ ] );
     dom.push_back( 1 );
     if( view )
      base.push_back( 1 );
     cost.push_back( 0 );
     }
   start.push_back( val.size() );
   }
  v_universe.assign( std::move( val ) , std::move( start ) );
  v_domain = std::move( dom );
  v_base = std::move( base );
  v_costs = std::move( cost );

  // the view of each variable whose domain grows is written anew
  if( sync )
   for( auto i : changed )
    sync_abstract( i , issueAMod );
  check_invariant();
  }

 if( issue_pmod( issueMod , CSPBlockMod::changes_of(
				  CSPBlockMod::eAddValues ) ) )
  add_Modification( std::make_shared< CSPBlockSbstMod >( this ,
			     CSPBlockMod::eAddValues , std::move( changed ) ) ,
		    Observer::par2chnl( issueMod ) );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::add_Modification( sp_Mod mod , ChnlName chnl )
{
 // a change of the abstract representation made by someone else is brought
 // into the physical one; what this CSPBlock issues itself, what a
 // sub-Block has digested already, and a change of the weights [see
 // Block::set_objective_weight()], which changes no data, go on untouched
 if( mod->concerns_Block() && ( mod->get_Block() == this ) &&
     ( ! std::dynamic_pointer_cast< const GroupModification >( mod ) ) &&
     ( ! std::dynamic_pointer_cast< const BlockWeightMod >( mod ) ) &&
     ( ! digest_domain_Modification( mod , chnl ) ) &&
     ( ! digest_cost_Modification( mod , chnl ) ) )
  throw( std::logic_error( "CSPBlock::add_Modification: a change of the "
			   "abstract representation that the physical one "
			   "cannot follow" ) );

 Block::add_Modification( mod , chnl );
 }

/*--------------------------------------------------------------------------*/

bool CSPBlock::digest_domain_Modification( const sp_Mod & mod ,
					   ChnlName chnl )
{
 if( ( f_structure != kNoStructure ) || ( ! ( AR & HasVar ) ) )
  return( false );

 auto i = Inf< Index >();
 if( const auto vm = dynamic_cast< const VariableMod * >( mod.get() ) ) {
  const auto v = dynamic_cast< const ColVariable * >( vm->variable() );
  if( ( v >= v_var.data() ) && ( v < v_var.data() + v_var.size() ) )
   i = Index( v - v_var.data() );
  else
   if( ( v >= v_y.data() ) && ( v < v_y.data() + v_y.size() ) )
    i = slot_variable( Index( v - v_y.data() ) );
   else
    return( false );
  // only the fixing, the first bit of the state, has a physical view
  if( ( vm->old_state() ^ vm->new_state() ) != 1 )
   return( false );
  }
 else
  if( const auto cm = dynamic_cast< const ConstraintMod * >( mod.get() ) ) {
   const auto bx = dynamic_cast< const BoxConstraint * >( cm->constraint() );
   if( ( ! bx ) || ( bx < v_box.data() ) ||
       ( bx >= v_box.data() + v_box.size() ) ) {
    // the relaxation of the Constraint of a hard constraint, or of the
    // half reification of a soft one, is its activity, the enforcement of
    // the other one having no physical view; the coefficient of its b_k
    // and the constant of the Objective follow
    auto it = std::find( v_cns.begin() , v_cns.end() , cm->constraint() );
    bool half = false;
    if( it == v_cns.end() ) {
     const auto ih = std::find( v_hk.begin() , v_hk.end() ,
				cm->constraint() );
     if( ih == v_hk.end() )
      return( false );
     it = v_cns.begin() + ( ih - v_hk.begin() );
     half = true;
     }
    const Index k = Index( it - v_cns.begin() );
    const bool enf = ( cm->type() == ConstraintMod::eEnforceConst );
    if( ( ( ! enf ) && ( cm->type() != ConstraintMod::eRelaxConst ) ) ||
	( enf && ( half == is_hard( k ) ) ) )
     return( false );
    chg_active( enf , Subset{ k } , true , make_par( eNoBlck , chnl ) ,
		make_par( eNoBlck , chnl ) );
    return( true );
    }
   const auto t = cm->type();
   if( ( t != RowConstraintMod::eChgLHS ) &&
       ( t != RowConstraintMod::eChgRHS ) &&
       ( t != RowConstraintMod::eChgBTS ) )
    return( false );
   i = Index( bx - v_box.data() );
   }
  else
   return( false );

 // the current domain is what the abstract view leaves of the one beneath
 // it; only the physical representation changes, the abstract one having
 // changed already
 const auto f = abstract_domain( i );
 const auto u = get_universe( i );
 v_int d;
 for( Index j = 0 ; j < f.size() ; ++j )
  if( f[ j ] )
   d.push_back( u[ j ] );
 chg_domains( Subset{ i } , v_v_int{ std::move( d ) } , true ,
	      make_par( eNoBlck , chnl ) , eDryRun );
 return( true );
 }

/*--------------------------------------------------------------------------*/

bool CSPBlock::digest_cost_Modification( const sp_Mod & mod , ChnlName chnl )
{
 // a change of the coefficients of the Objective, e.g., a Lagrangian term
 // written there, or of its Variable, is a change of the costs of the
 // values, which the physical representation follows
 if( ( ! ( AR & HasObj ) ) || ( f_structure != kNoStructure ) ||
     v_y.empty() )
  return( false );

 auto lf = static_cast< LinearFunction * >( f_obj.get_function() );
 std::vector< const Variable * > vars;
 if( auto rm =
     std::dynamic_pointer_cast< const C05FunctionModLinRngd >( mod ) ) {
  if( rm->function() != lf )
   return( false );
  for( auto k = rm->range().first ; k < rm->range().second ; ++k )
   vars.push_back( lf->get_active_var( k ) );
  }
 else
  if( auto sm =
      std::dynamic_pointer_cast< const C05FunctionModLinSbst >( mod ) ) {
   if( sm->function() != lf )
    return( false );
   for( auto k : sm->subset() )
    vars.push_back( lf->get_active_var( k ) );
   }
  else
   if( auto vm = std::dynamic_pointer_cast< const FunctionModVars >( mod ) ) {
    if( vm->function() != lf )
     return( false );
    vars.assign( vm->vars().begin() , vm->vars().end() );
    }
   else
    return( false );

 // the slots whose cost changes: that of an indicator, all those of the
 // variable of a ColVariable; a b_k may only be written with its own
 // coefficient
 const bool coeffs = ! std::dynamic_pointer_cast< const FunctionModVars >(
									mod );
 const auto & start = v_universe.starts();
 Subset slots;
 for( auto v : vars ) {
  const auto cv = static_cast< const ColVariable * >( v );
  if( ( cv >= v_y.data() ) && ( cv < v_y.data() + v_y.size() ) )
   slots.push_back( Index( cv - v_y.data() ) );
  else
   if( const auto ib = std::find( v_bk.begin() , v_bk.end() , cv );
       ib != v_bk.end() ) {
    const auto k = Index( ib - v_bk.begin() );
    const auto p = lf->is_active( cv );
    const double e = v_active[ k ] && ( ! is_hard( k ) ) ? - v_weights[ k ]
	                                                 : 0;
    if( ( ! coeffs ) || ( p >= lf->get_num_active_var() ) ||
	( lf->get_coefficient( p ) != e ) )
     throw( std::logic_error( "CSPBlock::add_Modification: the "
			      "coefficient of b_" + std::to_string( k ) +
			      " is not minus its weight" ) );
    }
  else
   if( ( cv >= v_var.data() ) && ( cv < v_var.data() + v_var.size() ) ) {
    const auto i = Index( cv - v_var.data() );
    for( auto sl = start[ i ] ; sl < start[ i + 1 ] ; ++sl )
     slots.push_back( sl );
    }
   else
    throw( std::logic_error( "CSPBlock::add_Modification: a variable of "
			     "the Objective is not of the CSPBlock" ) );
  }
 if( slots.empty() )
  return( true );
 std::sort( slots.begin() , slots.end() );
 slots.erase( std::unique( slots.begin() , slots.end() ) , slots.end() );

 // c_s = a_s + kappa_v d_s
 const auto kappa = objective_kappa();
 const auto & val = v_universe.values();
 v_dbl nc;
 nc.reserve( slots.size() );
 for( auto sl : slots ) {
  const auto p = objective_position( sl );
  const double a = p < lf->get_num_active_var() ? lf->get_coefficient( p )
	                                        : 0;
  nc.push_back( a + kappa[ slot_variable( sl ) ] * val[ sl ] );
  }
 // the physical representation only, the abstract one being changed
 chg_costs( nc , std::move( slots ) , true , make_par( eNoBlck , chnl ) ,
	    eDryRun );
 return( true );
 }

/*--------------------------------------------------------------------------*/

CSPBlock::v_dbl CSPBlock::objective_kappa( void ) const
{
 v_dbl kappa( get_number_variables() , 0 );
 const auto lf =
  static_cast< const LinearFunction * >( f_obj.get_function() );
 if( ! lf )
  return( kappa );
 for( Index p = 0 ; p < lf->get_num_active_var() ; ++p ) {
  const auto cv =
   static_cast< const ColVariable * >( lf->get_active_var( p ) );
  if( ( cv >= v_var.data() ) && ( cv < v_var.data() + v_var.size() ) )
   kappa[ cv - v_var.data() ] += lf->get_coefficient( p );
  }
 return( kappa );
 }

/*--------------------------------------------------------------------------*/

Block::Index CSPBlock::objective_position( Index s ) const
{
 const auto lf =
  static_cast< const LinearFunction * >( f_obj.get_function() );
 if( ! lf )
  return( Inf< Index >() );
 // the s-th term is the indicator of the s-th slot, unless some term has
 // been removed in the meantime
 if( ( s < lf->get_num_active_var() ) &&
     ( lf->get_active_var( s ) == & v_y[ s ] ) )
  return( s );
 return( lf->is_active( & v_y[ s ] ) );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::chg_costs( MF_dbl_sp NCost , Range rng , ModParam issueMod ,
			  ModParam issueAMod )
{
 rng.second = std::min( rng.second , Index( get_number_values() ) );
 if( rng.second <= rng.first )  // nothing to change
  return;
 if( NCost.size() < rng.second - rng.first )
  throw( std::invalid_argument( "CSPBlock::chg_costs: the span is shorter "
				"than the Range" ) );

 if( ( f_structure != kNoStructure ) || ( AR & HasObj ) ) {
  // the costs go somewhere else too, which the Subset version does
  Subset nms( rng.second - rng.first );
  std::iota( nms.begin() , nms.end() , rng.first );
  chg_costs( NCost , std::move( nms ) , true , issueMod , issueAMod );
  return;
  }
 for( Index i = rng.first ; i < rng.second ; ++i )
  if( ! std::isfinite( NCost[ i - rng.first ] ) )
   throw( std::invalid_argument( "CSPBlock::chg_costs: cost " +
				 std::to_string( NCost[ i - rng.first ] ) +
				 " of slot " + std::to_string( i ) ) );
 if( not_dry_run( issueMod ) ) {
  if( std::equal( NCost.begin() , NCost.begin() + ( rng.second - rng.first ) ,
		  v_costs.begin() + rng.first ) )
   return;  // nothing changes, avoid issuing the Modification
  std::copy( NCost.begin() , NCost.begin() + ( rng.second - rng.first ) ,
	     v_costs.begin() + rng.first );
  }

 if( issue_pmod( issueMod , CSPBlockMod::changes_of(
				  CSPBlockMod::eChgCost ) ) )
  add_Modification( std::make_shared< CSPBlockRngdMod >( this ,
					   CSPBlockMod::eChgCost , rng ) ,
		    Observer::par2chnl( issueMod ) );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::chg_costs( MF_dbl_sp NCost , Subset && nms , bool ordered ,
			  ModParam issueMod , ModParam issueAMod )
{
 if( nms.empty() )  // nothing to change
  return;
 if( NCost.size() < nms.size() )
  throw( std::invalid_argument( "CSPBlock::chg_costs: the span is shorter "
				"than the Subset" ) );
 v_dbl nc( NCost.begin() , NCost.begin() + nms.size() );
 if( ! ordered )
  sort_along( nms , nc );
 check_subset( nms , get_number_values() , "CSPBlock::chg_costs" , "slot" );
 for( Index k = 0 ; k < nms.size() ; ++k )
  if( ! std::isfinite( nc[ k ] ) )
   throw( std::invalid_argument( "CSPBlock::chg_costs: cost " +
				 std::to_string( nc[ k ] ) + " of slot " +
				 std::to_string( nms[ k ] ) ) );

 // the terms of the Objective that follow, all found before anything
 // changes
 const bool obj = ( f_structure == kNoStructure ) && ( AR & HasObj ) &&
                  not_dry_run( issueMod ) && not_dry_run( issueAMod );
 Subset pos;
 if( obj ) {
  pos.reserve( nms.size() );
  for( auto sl : nms ) {
   pos.push_back( objective_position( sl ) );
   if( pos.back() == Inf< Index >() )
    throw( std::logic_error( "CSPBlock::chg_costs: the indicator of slot "
			     + std::to_string( sl ) + " is not in the "
			     "Objective" ) );
   }
  }

 if( not_dry_run( issueMod ) ) {
  bool any = false;
  for( Index k = 0 ; k < nms.size() ; ++k )
   if( v_costs[ nms[ k ] ] != nc[ k ] ) {
    v_costs[ nms[ k ] ] = nc[ k ];
    any = true;
    }
  if( ! any )
   return;  // nothing changes, avoid issuing the Modification

  if( f_structure != kNoStructure ) {
   // each cost to the slot of the sub-Block of the group of its variable,
   // which changes its own representations; the slots of a sub-Block come
   // in the order of the ones of the father
   std::map< Index , std::pair< Subset , v_dbl > > sc;
   for( Index k = 0 ; k < nms.size() ; ++k ) {
    const auto i = slot_variable( nms[ k ] );
    const auto g = Index( v_group[ i ] );
    auto & [ loc , val ] = sc[ g ];
    loc.push_back( group_Block( g ).v_universe.starts()[ v_local[ i ] ] +
		   ( nms[ k ] - v_universe.starts()[ i ] ) );
    val.push_back( nc[ k ] );
    }
   for( auto & [ g , lv ] : sc )
    group_Block( g ).chg_costs( lv.second , std::move( lv.first ) , true ,
				issueMod , issueAMod );
   }
  else
   if( obj ) {
    // the coefficient of the indicator is the cost less what the
    // ColVariable of its variable has of it [see add_Modification()]
    auto lf = static_cast< LinearFunction * >( f_obj.get_function() );
    const auto kappa = objective_kappa();
    const auto & val = v_universe.values();
    LinearFunction::Vec_FunctionValue ac;
    ac.reserve( nms.size() );
    for( Index k = 0 ; k < nms.size() ; ++k )
     ac.push_back( nc[ k ] - kappa[ slot_variable( nms[ k ] ) ] *
		   val[ nms[ k ] ] );
    lf->modify_coefficients( std::move( ac ) , std::move( pos ) , false ,
			     un_ModBlock( issueAMod ) );
    }
  }

 if( issue_pmod( issueMod , CSPBlockMod::changes_of(
				  CSPBlockMod::eChgCost ) ) )
  add_Modification( std::make_shared< CSPBlockSbstMod >( this ,
				   CSPBlockMod::eChgCost , std::move( nms ) ) ,
		    Observer::par2chnl( issueMod ) );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::chg_weights( MF_dbl_sp NWeight , Range rng ,
			    ModParam issueMod , ModParam issueAMod )
{
 check_no_structure( "CSPBlock::chg_weights" );
 rng.second = std::min( rng.second , Index( get_number_constraints() ) );
 if( rng.second <= rng.first )  // nothing to change
  return;
 Subset nms( rng.second - rng.first );
 std::iota( nms.begin() , nms.end() , rng.first );
 if( NWeight.size() < nms.size() )
  throw( std::invalid_argument( "CSPBlock::chg_weights: the span is "
				"shorter than the Range" ) );
 v_dbl nw( NWeight.begin() , NWeight.begin() + nms.size() );
 check_weights( nw );

 auto c = CSPBlockMod::changes_of( CSPBlockMod::eChgWeight );
 if( not_dry_run( issueMod ) ) {
  if( std::equal( nw.begin() , nw.end() , v_weights.begin() + rng.first ) )
   return;  // nothing changes, avoid issuing the Modification
  c = 0;
  for( Index k = 0 ; k < nms.size() ; ++k ) {
   c |= weight_changes( v_weights[ nms[ k ] ] , nw[ k ] );
   v_weights[ nms[ k ] ] = nw[ k ];
   sync_constraint( nms[ k ] , issueAMod );
   }
  sync_constant( issueAMod );
  }

 if( issue_pmod( issueMod , c ) ) {
  auto mod = std::make_shared< CSPBlockRngdMod >( this ,
					   CSPBlockMod::eChgWeight , rng );
  mod->set_changes( c );
  add_Modification( mod , Observer::par2chnl( issueMod ) );
  }
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::chg_weights( MF_dbl_sp NWeight , Subset && nms , bool ordered ,
			    ModParam issueMod , ModParam issueAMod )
{
 check_no_structure( "CSPBlock::chg_weights" );
 if( nms.empty() )  // nothing to change
  return;
 if( NWeight.size() < nms.size() )
  throw( std::invalid_argument( "CSPBlock::chg_weights: the span is "
				"shorter than the Subset" ) );
 v_dbl nw( NWeight.begin() , NWeight.begin() + nms.size() );
 if( ! ordered )
  sort_along( nms , nw );
 check_subset( nms , get_number_constraints() , "CSPBlock::chg_weights" ,
	       "constraint" );
 check_weights( nw );

 auto c = CSPBlockMod::changes_of( CSPBlockMod::eChgWeight );
 if( not_dry_run( issueMod ) ) {
  c = 0;
  bool any = false;
  for( Index k = 0 ; k < nms.size() ; ++k )
   if( v_weights[ nms[ k ] ] != nw[ k ] ) {
    c |= weight_changes( v_weights[ nms[ k ] ] , nw[ k ] );
    v_weights[ nms[ k ] ] = nw[ k ];
    sync_constraint( nms[ k ] , issueAMod );
    any = true;
    }
  if( ! any )
   return;  // nothing changes, avoid issuing the Modification
  sync_constant( issueAMod );
  }

 if( issue_pmod( issueMod , c ) ) {
  auto mod = std::make_shared< CSPBlockSbstMod >( this ,
				  CSPBlockMod::eChgWeight , std::move( nms ) );
  mod->set_changes( c );
  add_Modification( mod , Observer::par2chnl( issueMod ) );
  }
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::sync_constraint( Index k , ModParam issueAMod )
{
 if( ( f_structure != kNoStructure ) || ( ! ( AR & HasVar ) ) ||
     ( ! not_dry_run( issueAMod ) ) )
  return;
 const auto par = un_ModBlock( issueAMod );
 const bool soft = ! is_hard( k );
 const bool on = v_active[ k ];

 // b_k, which the constraint keeps once it has it, unless a replay on a
 // copy gives them in the order of its original [see adopt_order()]
 if( f_indicators && soft && ( ! v_bk[ k ] ) && ( ! f_no_new_b ) ) {
  std::list< ColVariable > nb( 1 );
  nb.front().set_type( ColVariable::kBinary , eNoBlck );
  v_bk[ k ] = & nb.front();
  add_dynamic_variables( l_b , nb , par );
  }

 if( AR & HasCns ) {
  if( ! v_cns[ k ] )  // a constraint added after the generation
   add_abstract_constraint( k , par );
  if( v_bk[ k ] && ( ! v_hk[ k ] ) && ( ! f_no_new_b ) )
   add_half( k , par );
  // the Constraint enforced if active and hard, the half reification if
  // active and soft
  if( v_cns[ k ]->is_relaxed() != ( ! ( on && ( ! soft ) ) ) )
   v_cns[ k ]->relax( ! ( on && ( ! soft ) ) , par );
  if( v_hk[ k ] && ( v_hk[ k ]->is_relaxed() != ( ! ( on && soft ) ) ) )
   v_hk[ k ]->relax( ! ( on && soft ) , par );
  }

 // the term of b_k: - w_k if active and soft, 0 otherwise
 if( ( AR & HasObj ) && v_bk[ k ] ) {
  auto lf = static_cast< LinearFunction * >( f_obj.get_function() );
  const double e = on && soft ? - v_weights[ k ] : 0;
  const auto p = lf->is_active( v_bk[ k ] );
  if( p >= lf->get_num_active_var() )
   lf->add_variable( v_bk[ k ] , e , par );
  else
   if( lf->get_coefficient( p ) != e )
    lf->modify_coefficient( p , e , par );
  }
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::sync_constant( ModParam issueAMod )
{
 if( ( f_structure != kNoStructure ) || ( ! ( AR & HasObj ) ) ||
     ( ! f_obj.get_function() ) || ( ! not_dry_run( issueAMod ) ) )
  return;
 auto lf = static_cast< LinearFunction * >( f_obj.get_function() );
 double ct = 0;
 for( Index k = 0 ; k < v_bk.size() ; ++k )
  if( v_bk[ k ] && v_active[ k ] && ( ! is_hard( k ) ) )
   ct += v_weights[ k ];
 if( lf->get_constant_term() != ct )
  lf->set_constant_term( ct , un_ModBlock( issueAMod ) );
 }

/*--------------------------------------------------------------------------*/

CSPConstraint::v_var_ptr CSPBlock::distinct_scope( Index k )
{
 CSPConstraint::v_var_ptr vars;
 for( auto s : v_scope[ k ] )
  if( std::find( vars.begin() , vars.end() , & v_var[ s ] ) == vars.end() )
   vars.push_back( & v_var[ s ] );
 return( vars );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::fill_row( FRowConstraint & fr , Index k )
{
 const auto s = v_scope[ k ];
 const auto p = v_param[ k ];
 const int op = p[ p.size() - 2 ];
 const long long b = p[ p.size() - 1 ];

 // an FRowConstraint over a LinearFunction, the coefficients of a repeated
 // variable summed so that each variable appears once
 std::map< Index , double > agg;
 for( Index j = 0 ; j < s.size() ; ++j )
  agg[ s[ j ] ] += double( p[ j ] );
 LinearFunction::v_coeff_pair pairs;
 pairs.reserve( agg.size() );
 for( const auto & [ idx , coef ] : agg )
  if( coef != 0 )
   pairs.emplace_back( & v_var[ idx ] , coef );

 if( op == kEQ )
  fr.set_both( double( b ) , eNoBlck );
 else {                  // kLE: - INF <= sum <= b
  fr.set_lhs( - RowConstraint::RHSINF , eNoBlck );
  fr.set_rhs( double( b ) , eNoBlck );
  }
 fr.set_function( new LinearFunction( std::move( pairs ) ) , eNoBlck );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::add_half( Index k , ModParam issueAMod )
{
 std::list< HalfReifiedConstraint > nh( 1 );
 auto vars = distinct_scope( k );
 vars.push_back( v_bk[ k ] );
 nh.front().set_data( this , k , std::move( vars ) );
 if( ! ( v_active[ k ] && ( ! is_hard( k ) ) ) )
  nh.front().relax( true , eNoMod );
 v_hk[ k ] = & nh.front();
 add_dynamic_constraints( l_half , nh , issueAMod );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::add_abstract_constraint( Index k , ModParam issueAMod )
{
 // built out of the Block and relaxed as it has to be, then added, so that
 // a Solver finds it as it is
 const bool relax = ! ( v_active[ k ] && is_hard( k ) );
 const auto add = [ & ]( auto & list ) {
  using C = typename std::remove_reference_t< decltype( list ) >::value_type;
  std::list< C > nc( 1 );
  auto & c = nc.front();
  if constexpr( std::is_same_v< C , FRowConstraint > )
   fill_row( c , k );
  else
   c.set_data( this , k , distinct_scope( k ) );
  if( relax )
   c.relax( true , eNoMod );
  v_cns[ k ] = & c;
  add_dynamic_constraints( list , nc , issueAMod );
  };

 switch( v_kind[ k ] ) {
  case( kLinear ): {
   const auto p = v_param[ k ];
   if( p[ p.size() - 2 ] == kNE )
    add( l_ne );
   else
    add( l_lin );
   break;
   }
  case( kAllDifferent ): add( l_alldiff ); break;
  case( kExtension ):
  case( kConflicts ):    add( l_table ); break;
  case( kElement ):      add( l_element ); break;
  case( kCumulative ):   add( l_cumul ); break;
  default:
   throw( std::logic_error( "CSPBlock::add_abstract_constraint: unknown "
			    "kind " + std::to_string( v_kind[ k ] ) ) );
  }
 }

/*--------------------------------------------------------------------------*/

Modification::ModConcern CSPBlock::set_active( Index k , bool active )
{
 if( bool( v_active[ k ] ) == active )
  return( 0 );
 v_active[ k ] = active;
 if( is_hard( k ) )
  return( Modification::eModPhys | Modification::eModCnsSide |
	  ( active ? Modification::eRegnShrink : Modification::eRegnGrow ) );
 return( Modification::eModPhys | Modification::eModCnsSide |
	 ( active ? Modification::eObjUp : Modification::eObjDown ) );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::chg_active( bool active , Range rng , ModParam issueMod ,
			   ModParam issueAMod )
{
 check_no_structure( "CSPBlock::chg_active" );
 rng.second = std::min( rng.second , Index( get_number_constraints() ) );
 if( rng.second <= rng.first )  // nothing to change
  return;

 auto c = CSPBlockMod::changes_of( CSPBlockMod::eChgActive );
 if( not_dry_run( issueMod ) ) {
  c = 0;
  for( Index k = rng.first ; k < rng.second ; ++k ) {
   c |= set_active( k , active );
   sync_constraint( k , issueAMod );
   }
  if( ! c )
   return;  // nothing changes, avoid issuing the Modification
  sync_constant( issueAMod );
  }

 if( issue_pmod( issueMod , c ) ) {
  auto mod = std::make_shared< CSPBlockRngdMod >( this ,
					   CSPBlockMod::eChgActive , rng );
  mod->set_changes( c );
  add_Modification( mod , Observer::par2chnl( issueMod ) );
  }
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::chg_active( bool active , Subset && nms , bool ordered ,
			   ModParam issueMod , ModParam issueAMod )
{
 check_no_structure( "CSPBlock::chg_active" );
 if( nms.empty() )  // nothing to change
  return;
 if( ! ordered )
  std::sort( nms.begin() , nms.end() );
 check_subset( nms , get_number_constraints() , "CSPBlock::chg_active" ,
	       "constraint" );

 auto c = CSPBlockMod::changes_of( CSPBlockMod::eChgActive );
 if( not_dry_run( issueMod ) ) {
  c = 0;
  for( auto k : nms ) {
   c |= set_active( k , active );
   sync_constraint( k , issueAMod );
   }
  if( ! c )
   return;  // nothing changes, avoid issuing the Modification
  sync_constant( issueAMod );
  }

 if( issue_pmod( issueMod , c ) ) {
  auto mod = std::make_shared< CSPBlockSbstMod >( this ,
				  CSPBlockMod::eChgActive , std::move( nms ) );
  mod->set_changes( c );
  add_Modification( mod , Observer::par2chnl( issueMod ) );
  }
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::add_constraints( v_int && kinds , v_v_int && scopes ,
				v_v_int && params , v_dbl && weights ,
				ModParam issueMod , ModParam issueAMod )
{
 check_no_structure( "CSPBlock::add_constraints" );
 if( kinds.empty() )  // nothing to add
  return;
 if( ( scopes.size() != kinds.size() ) || ( params.size() != kinds.size() ) )
  throw( std::invalid_argument( "CSPBlock::add_constraints: kinds, scopes "
				"and parameters must have the same size" ) );
 if( weights.empty() )
  weights.assign( kinds.size() , Inf< double >() );
 if( weights.size() != kinds.size() )
  throw( std::invalid_argument( "CSPBlock::add_constraints: one weight per "
				"constraint is needed" ) );
 for( Index c = 0 ; c < kinds.size() ; ++c )
  check_constraint( kinds[ c ] , scopes[ c ] , params[ c ] );
 check_weights( weights );

 const Range rng( get_number_constraints() ,
		  get_number_constraints() + kinds.size() );
 if( not_dry_run( issueMod ) ) {
  for( Index c = 0 ; c < kinds.size() ; ++c ) {
   v_scope.push_back( scopes[ c ] );
   v_param.push_back( params[ c ] );
   }
  v_kind.insert( v_kind.end() , kinds.begin() , kinds.end() );
  v_weights.insert( v_weights.end() , weights.begin() , weights.end() );
  v_active.resize( v_kind.size() , 1 );

  // the abstract representation of the new ones, if any is there
  if( AR & HasVar )
   v_bk.resize( v_kind.size() , nullptr );
  if( AR & HasCns ) {
   v_cns.resize( v_kind.size() , nullptr );
   v_hk.resize( v_kind.size() , nullptr );
   }
  for( Index k = rng.first ; k < rng.second ; ++k )
   sync_constraint( k , issueAMod );
  sync_constant( issueAMod );
  }

 if( issue_pmod( issueMod , CSPBlockMod::changes_of(
				  CSPBlockMod::eAddConstraints ) ) )
  add_Modification( std::make_shared< CSPBlockRngdMod >( this ,
				   CSPBlockMod::eAddConstraints , rng ) ,
		    Observer::par2chnl( issueMod ) );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::add_variables( v_v_int && universes , v_int && groups ,
			      ModParam issueMod )
{
 check_no_structure( "CSPBlock::add_variables" );
 if( AR & HasVar )
  throw( std::logic_error( "CSPBlock::add_variables: the abstract Variable "
			   "have been generated, and cannot follow the "
			   "change" ) );
 if( universes.empty() )  // nothing to add
  return;
 for( auto & u : universes ) {
  sort_unique( u );
  if( u.empty() )
   throw( std::invalid_argument( "CSPBlock::add_variables: empty "
				 "universe" ) );
  }
 if( v_group.empty() != groups.empty() )
  throw( std::invalid_argument( "CSPBlock::add_variables: groups are "
				"needed if and only if the variables have "
				"them" ) );
 if( ( ! groups.empty() ) &&
     ( ( groups.size() != universes.size() ) ||
       std::any_of( groups.begin() , groups.end() ,
		    []( int g ) { return( g < 0 ); } ) ) )
  throw( std::invalid_argument( "CSPBlock::add_variables: one non-negative "
				"group per variable is needed" ) );

 const Range rng( get_number_variables() ,
		  get_number_variables() + universes.size() );
 if( not_dry_run( issueMod ) ) {
  for( const auto & u : universes ) {
   v_universe.push_back( u );
   v_domain.resize( v_domain.size() + u.size() , 1 );
   v_costs.resize( v_costs.size() + u.size() , 0 );
   }
  v_group.insert( v_group.end() , groups.begin() , groups.end() );
  }

 if( issue_pmod( issueMod , CSPBlockMod::changes_of(
				  CSPBlockMod::eAddVariables ) ) )
  add_Modification( std::make_shared< CSPBlockRngdMod >( this ,
				    CSPBlockMod::eAddVariables , rng ) ,
		    Observer::par2chnl( issueMod ) );
 }

/*--------------------------------------------------------------------------*/
/*------------------------- METHODS FOR R3 BLOCKS --------------------------*/
/*--------------------------------------------------------------------------*/

void CSPBlock::copy_physical( const CSPBlock & from )
{
 v_universe = from.v_universe;
 v_domain = from.v_domain;
 v_costs = from.v_costs;
 v_group = from.v_group;
 v_kind = from.v_kind;
 v_scope = from.v_scope;
 v_param = from.v_param;
 v_weights = from.v_weights;
 v_active = from.v_active;
 f_search = from.f_search;
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::copy_into( CSPBlock & pb ) const
{
 pb.guts_of_destructor();
 pb.copy_physical( *this );
 pb.f_indicators = f_indicators;
 pb.f_plan = plan();
 if( f_structure == kNoStructure )
  return;

 // the structure built anew, the sub-Block taking the data of these, which
 // their own changes may have made differ from those of the father
 pb.guts_of_set_structure( f_structure );
 for( Index g = 0 ; g < v_Block.size() ; ++g ) {
  pb.group_Block( g ).copy_physical( group_Block( g ) );
  pb.group_Block( g ).f_plan = group_Block( g ).plan();
  }
 }

/*--------------------------------------------------------------------------*/

CSPBlock::ARPlan CSPBlock::plan( void ) const
{
 ARPlan p;
 if( ( ! ( AR & HasVar ) ) || ( f_structure != kNoStructure ) )
  return( p );
 p.set = true;
 std::map< const ColVariable * , Index > who;
 for( Index k = 0 ; k < v_bk.size() ; ++k )
  if( v_bk[ k ] )
   who[ v_bk[ k ] ] = k;
 for( const auto & b : v_b )
  p.b.push_back( who.at( & b ) );
 for( const auto & b : l_b )
  p.b_dyn.push_back( who.at( & b ) );
 if( ! ( AR & HasCns ) )
  return( p );
 p.cns = true;
 p.m_static = f_m_static;
 for( const auto & h : v_half )
  p.h.push_back( h.get_constraint_index() );
 for( const auto & h : l_half )
  p.h_dyn.push_back( h.get_constraint_index() );
 return( p );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::refresh_plan( const CSPBlock & orig )
{
 if( ! ( AR & HasVar ) )
  f_plan = orig.plan();
 else
  if( ! ( AR & HasCns ) ) {  // only the part of the abstract Constraint
   auto p = orig.plan();
   f_plan.set = f_plan.set || p.set;  // the part of the Variable is spent
   f_plan.cns = p.cns;
   f_plan.m_static = p.m_static;
   f_plan.h = std::move( p.h );
   f_plan.h_dyn = std::move( p.h_dyn );
   }
 if( v_Block.size() == orig.v_Block.size() )
  for( Index g = 0 ; g < v_Block.size() ; ++g )
   group_Block( g ).refresh_plan( orig.group_Block( g ) );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::adopt_order( const CSPBlock & orig , ModParam issueAMod )
{
 if( ( f_structure != kNoStructure ) || ( ! ( AR & HasVar ) ) ||
     ( ! f_indicators ) || ( ! not_dry_run( issueAMod ) ) )
  return;
 const auto par = un_ModBlock( issueAMod );
 const Index m = get_number_constraints();

 std::map< const ColVariable * , Index > who;
 for( Index k = 0 ; k < orig.v_bk.size() ; ++k )
  if( orig.v_bk[ k ] )
   who[ orig.v_bk[ k ] ] = k;

 // the b_k it misses, in the order of the dynamic group of the original
 Subset touched;
 for( const auto & b : orig.l_b ) {
  // a constraint that the copy has not yet stops it, so that what comes
  // after it does not come before it
  const auto k = who.at( & b );
  if( k >= m )
   break;
  if( v_bk[ k ] )
   continue;
  std::list< ColVariable > nb( 1 );
  nb.front().set_type( ColVariable::kBinary , eNoBlck );
  v_bk[ k ] = & nb.front();
  add_dynamic_variables( l_b , nb , par );
  touched.push_back( k );
  }

 // then the half reifications, in the same way
 if( AR & HasCns )
  for( const auto & h : orig.l_half ) {
   const auto k = h.get_constraint_index();
   if( ( k >= m ) || ( ! v_bk[ k ] ) )
    break;
   if( v_hk[ k ] )
    continue;
   add_half( k , par );
   touched.push_back( k );
   }

 // their relaxation and their term as the constraints are now
 for( auto k : touched )
  sync_constraint( k , issueAMod );
 if( ! touched.empty() )
  sync_constant( issueAMod );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::check_layout( const CSPBlock & copy , bool dyn ,
			     const char * method ) const
{
 if( ( f_structure != kNoStructure ) ||
     ( copy.f_structure != kNoStructure ) ||
     ( ! ( AR & HasVar ) ) || ( ! ( copy.AR & HasVar ) ) )
  return;
 const auto ks = []( const CSPBlock & blk , const auto & grp ) {
  std::map< const ColVariable * , Index > who;
  for( Index k = 0 ; k < blk.v_bk.size() ; ++k )
   if( blk.v_bk[ k ] )
    who[ blk.v_bk[ k ] ] = k;
  Subset r;
  for( const auto & b : grp )
   r.push_back( who.at( & b ) );
  return( r );
  };
 const auto hs = []( const auto & grp ) {
  Subset r;
  for( const auto & h : grp )
   r.push_back( h.get_constraint_index() );
  return( r );
  };
 bool same = ( ks( *this , v_b ) == ks( copy , copy.v_b ) );
 if( dyn )
  same = same && ( ks( *this , l_b ) == ks( copy , copy.l_b ) );
 if( same && ( AR & HasCns ) && ( copy.AR & HasCns ) ) {
  same = ( f_m_static == copy.f_m_static ) &&
         ( hs( v_half ) == hs( copy.v_half ) );
  if( dyn )
   same = same && ( hs( l_half ) == hs( copy.l_half ) );
  }
 if( ! same )
  throw( std::logic_error( std::string( "CSPBlock::" ) + method +
			   ": the copy has not generated its abstract "
			   "representation as the original has it; it has to "
			   "generate after the original, and after the replay "
			   "of all the Modification of the original" ) );
 }

/*--------------------------------------------------------------------------*/

Block * CSPBlock::get_R3_Block( Configuration * r3bc , Block * base ,
				Block * father )
{
 if( r3bc )
  throw( std::invalid_argument( "CSPBlock::get_R3_Block: the only R3 Block "
				"is the copy, with no Configuration" ) );

 CSPBlock * pb;
 if( base ) {
  pb = dynamic_cast< CSPBlock * >( base );
  if( ! pb )
   throw( std::invalid_argument( "CSPBlock::get_R3_Block: base is not a "
				 "CSPBlock" ) );
  }
 else
  pb = new CSPBlock( father );

 copy_into( *pb );
 return( pb );
 }

/*--------------------------------------------------------------------------*/

namespace {

/// what of the solution is mapped: 1 the primal alone, 2 the dual alone,
/// 3 both [see CSPBlock::map_back_solution()]

int what_to_map( Configuration * solc , const BlockConfig * bc )
{
 auto c = dynamic_cast< SimpleConfiguration< int > * >( solc );
 if( ( ! c ) && bc )
  c = dynamic_cast< SimpleConfiguration< int > * >(
					     bc->f_solution_Configuration );
 const int w = c ? c->value() : 0;
 return( ( w == 1 ) || ( w == 2 ) ? w : 3 );
 }

}  // end( namespace )

/*--------------------------------------------------------------------------*/

void CSPBlock::copy_solution( const CSPBlock & from , int w ,
			      const char * method )
{
 const std::string _prfx = std::string( "CSPBlock::" ) + method + ": ";
 if( ( from.v_Block.size() != v_Block.size() ) ||
     ( from.v_var.size() != v_var.size() ) ||
     ( from.v_y.size() != v_y.size() ) ||
     ( from.v_bk.size() != v_bk.size() ) ||
     ( from.v_cns.size() != v_cns.size() ) ||
     ( from.v_box.size() != v_box.size() ) ||
     ( from.v_onehot.size() != v_onehot.size() ) ||
     ( from.v_channel.size() != v_channel.size() ) ||
     ( from.v_link_c.size() != v_link_c.size() ) )
  throw( std::logic_error( _prfx + "the two CSPBlock do not have the same "
			   "abstract representation" ) );
 for( Index k = 0 ; k < v_bk.size() ; ++k )
  if( ( ! from.v_bk[ k ] ) != ( ! v_bk[ k ] ) )
   throw( std::logic_error( _prfx + "the two CSPBlock do not have the "
			    "same abstract representation" ) );
 from.check_layout( *this , true , method );

 // the sub-Block copy their own, the same part
 for( Index g = 0 ; g < v_Block.size() ; ++g )
  group_Block( g ).copy_solution( from.group_Block( g ) , w , method );

 if( w & 1 ) {
  for( Index i = 0 ; i < v_var.size() ; ++i )
   v_var[ i ].set_value( from.v_var[ i ].get_value() );
  for( Index s = 0 ; s < v_y.size() ; ++s )
   v_y[ s ].set_value( from.v_y[ s ].get_value() );
  for( Index k = 0 ; k < v_bk.size() ; ++k )
   if( v_bk[ k ] )
    v_bk[ k ]->set_value( from.v_bk[ k ]->get_value() );
  }

 if( w & 2 ) {
  const auto dual = []( auto & to , const auto & src ) {
   for( Index r = 0 ; r < to.size() ; ++r )
    to[ r ].set_dual( src[ r ].get_dual() );
   };
  dual( v_box , from.v_box );
  dual( v_onehot , from.v_onehot );
  dual( v_channel , from.v_channel );
  dual( v_link_c , from.v_link_c );
  for( Index k = 0 ; k < v_cns.size() ; ++k ) {
   const auto r = dynamic_cast< RowConstraint * >( v_cns[ k ] );
   const auto o = dynamic_cast< const RowConstraint * >( from.v_cns[ k ] );
   if( r && o )
    r->set_dual( o->get_dual() );
   }
  }
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::map_back_solution( Block * R3B , Configuration * r3bc ,
				  Configuration * solc )
{
 auto pb = dynamic_cast< CSPBlock * >( R3B );
 if( ( ! pb ) || r3bc )
  throw( std::invalid_argument( "CSPBlock::map_back_solution: R3B is not "
				"the copy" ) );
 copy_solution( *pb , what_to_map( solc , f_BlockConfig ) ,
		"map_back_solution" );
 }

/*--------------------------------------------------------------------------*/

void CSPBlock::map_forward_solution( Block * R3B , Configuration * r3bc ,
				     Configuration * solc )
{
 auto pb = dynamic_cast< CSPBlock * >( R3B );
 if( ( ! pb ) || r3bc )
  throw( std::invalid_argument( "CSPBlock::map_forward_solution: R3B is "
				"not the copy" ) );
 // what to map is read here, out of the BlockConfig of this CSPBlock if
 // solc is nullptr, as in map_back_solution()
 pb->copy_solution( *this , what_to_map( solc , f_BlockConfig ) ,
		    "map_forward_solution" );
 }

/*--------------------------------------------------------------------------*/

bool CSPBlock::map_forward_Modification( Block * R3B , c_p_Mod mod ,
					 Configuration * r3bc ,
					 ModParam issuePMod ,
					 ModParam issueAMod )
{
 static const std::string _prfx = "CSPBlock::map_forward_Modification: ";

 auto pb = dynamic_cast< CSPBlock * >( R3B );
 if( ( ! pb ) || r3bc )
  throw( std::invalid_argument( _prfx + "R3B is not the copy" ) );

 // a copy that has not generated its abstract representation yet will
 // generate it as this CSPBlock has it now
 pb->refresh_plan( *this );
 check_layout( *pb , false , "map_forward_Modification" );

 // a GroupModification, whose sub-Modification are mapped one by one in
 // the channels nested into those given
 if( auto gmod = dynamic_cast< const GroupModification * >( mod ) ) {
  // each channel is closed also if what follows its opening throws, else
  // the later Modification of the copy would stay in it
  struct Close {
   CSPBlock * b; ModParam p;
   ~Close() { b->close_channel( par2chnl( p ) ); }
   };
  const auto iPM = make_par( par2mod( issuePMod ) ,
			     pb->open_channel( par2chnl( issuePMod ) ) );
  Close cpm{ pb , iPM };
  const auto iPA = make_par( par2mod( issueAMod ) ,
			     pb->open_channel( par2chnl( issueAMod ) ) );
  Close cpa{ pb , iPA };
  bool ok = true;
  for( const auto & sub : gmod->sub_Modifications() )
   if( ! map_forward_Modification( pb , sub.get() , nullptr , iPM , iPA ) )
    ok = false;
  return( ok );
  }

 if( mod->get_Block() != this )  // a Modification of a sub-Block
  return( Block::map_forward_Modification( R3B , mod , r3bc , issuePMod ,
					   issueAMod ) );

 if( dynamic_cast< const NBModification * >( mod ) ) {  // everything again
  // the abstract representation of the copy is gone, and its Solver are
  // told by an NBModification of it, as issuePMod says
  copy_into( *pb );
  if( pb->issue_pmod( issuePMod ) )
   pb->add_Modification( std::make_shared< NBModification >( pb ) ,
			 par2chnl( issuePMod ) );
  return( true );
  }

 // every change issues a CSPBlockMod, which is what is mapped
 if( dynamic_cast< const AModification * >( mod ) )
  return( false );

 auto cmod = dynamic_cast< const CSPBlockMod * >( mod );
 if( ! cmod )
  throw( std::invalid_argument( _prfx + "a Modification that is not of a "
				"CSPBlock" ) );

 // the indices that have changed, out of the Range or the Subset
 Subset nms;
 if( auto rmod = dynamic_cast< const CSPBlockRngdMod * >( cmod ) ) {
  nms.resize( rmod->rng().second - rmod->rng().first );
  std::iota( nms.begin() , nms.end() , rmod->rng().first );
  }
 else
  if( auto smod = dynamic_cast< const CSPBlockSbstMod * >( cmod ) )
   nms = smod->nms();
  else
   throw( std::invalid_argument( _prfx + "a CSPBlockMod with no indices" ) );

 // the current data of this CSPBlock for them, which the copy takes; a
 // replay may come late, after later changes (e.g., an R3BSolver maps the
 // Modification at its compute()), hence a value is found in the copy by
 // its variable and itself, never by its slot, which an eAddValues of this
 // CSPBlock not yet replayed shifts, and a value that the copy has not yet
 // is left to the replay of that eAddValues
 const auto aPM = issuePMod;
 const auto aAM = un_ModBlock( issueAMod );
 const auto domains = [ this , pb ]( const Subset & vars ) {
  v_v_int d;
  d.reserve( vars.size() );
  for( auto i : vars ) {
   d.emplace_back();
   for( auto v : get_domain( i ) )
    if( pb->value_index( i , v ) != Inf< Index >() )
     d.back().push_back( v );
   }
  return( d );
  };
 const auto costs = [ this , pb , aPM , aAM ]( const Subset & slots ) {
  const auto & val = v_universe.values();
  Subset ps;
  v_dbl c;
  for( auto sl : slots ) {
   if( sl >= v_costs.size() )
    continue;
   const auto pc = pb->value_index( slot_variable( sl ) , val[ sl ] );
   if( pc == Inf< Index >() )
    continue;
   ps.push_back( pc );
   c.push_back( v_costs[ sl ] );
   }
  if( ! ps.empty() )
   pb->chg_costs( c , std::move( ps ) , false , aPM , aAM );
  };
 const auto activity = [ & ]( const Subset & cns ) {
  Subset on , off;
  for( auto k : cns )
   ( v_active[ k ] ? on : off ).push_back( k );
  pb->chg_active( true , std::move( on ) , true , aPM , aAM );
  pb->chg_active( false , std::move( off ) , true , aPM , aAM );
  };

 // the b_k and the half reifications that this CSPBlock has in the dynamic
 // groups are those of the constraints that have ever been soft, in the
 // order they turned soft, which the current weights of a late replay do
 // not tell: the copy makes none of them during the replay, and takes
 // those it misses afterwards, in the order of this CSPBlock
 struct NoNewB {
  CSPBlock * b;
  ~NoNewB() { b->f_no_new_b = false; }
  } guard{ pb };
 pb->f_no_new_b = bool( AR & HasVar );

 switch( cmod->type() ) {
  case( CSPBlockMod::eChgDomain ):
   pb->chg_domains( Subset( nms ) , domains( nms ) , true , aPM , aAM );
   break;
  case( CSPBlockMod::eAddValues ): {
   // the values that the copy misses, then the domains and the costs of
   // all the values of these variables
   v_v_int nv( nms.size() );
   Subset slots;
   for( Index j = 0 ; j < nms.size() ; ++j ) {
    const auto u = get_universe( nms[ j ] );
    const auto pu = pb->get_universe( nms[ j ] );
    std::set_difference( u.begin() , u.end() , pu.begin() , pu.end() ,
			 std::back_inserter( nv[ j ] ) );
    }
   pb->add_values( Subset( nms ) , std::move( nv ) , aPM , aAM );
   pb->chg_domains( Subset( nms ) , domains( nms ) , true , aPM , aAM );
   // the costs of all the values: a CSPBlockMod by slot queued before this
   // one has been read with the slots shifted [see add_values()]
   slots.resize( v_costs.size() );
   std::iota( slots.begin() , slots.end() , Index( 0 ) );
   costs( slots );
   break;
   }
  case( CSPBlockMod::eChgCost ):
   costs( nms );
   break;
  case( CSPBlockMod::eChgWeight ): {
   v_dbl w( nms.size() );
   for( Index j = 0 ; j < nms.size() ; ++j )
    w[ j ] = v_weights[ nms[ j ] ];
   pb->chg_weights( w , std::move( nms ) , true , aPM , aAM );
   break;
   }
  case( CSPBlockMod::eAddConstraints ): {
   v_int kinds;
   v_v_int scopes , params;
   v_dbl weights;
   for( auto k : nms ) {
    kinds.push_back( v_kind[ k ] );
    scopes.emplace_back( v_scope[ k ].begin() , v_scope[ k ].end() );
    params.emplace_back( v_param[ k ].begin() , v_param[ k ].end() );
    weights.push_back( v_weights[ k ] );
    }
   pb->add_constraints( std::move( kinds ) , std::move( scopes ) ,
			std::move( params ) , std::move( weights ) , aPM ,
			aAM );
   activity( nms );
   break;
   }
  case( CSPBlockMod::eChgActive ):
   activity( nms );
   break;
  case( CSPBlockMod::eAddVariables ): {
   v_v_int universes;
   v_int groups;
   for( auto i : nms ) {
    const auto u = get_universe( i );
    universes.emplace_back( u.begin() , u.end() );
    if( ! v_group.empty() )
     groups.push_back( v_group[ i ] );
    }
   pb->add_variables( std::move( universes ) , std::move( groups ) , aPM );
   break;
   }
  default:
   throw( std::invalid_argument( _prfx + "unknown CSPBlockMod type " +
				 std::to_string( cmod->type() ) ) );
  }

 pb->f_no_new_b = false;
 if( AR & HasVar )
  pb->adopt_order( *this , aAM );
 return( true );
 }

/*--------------------------------------------------------------------------*/
/*----------------------- METHODS OF CSPBlockChange ------------------------*/
/*--------------------------------------------------------------------------*/

Change * CSPBlockChange::apply( Block * block , bool doUndo ,
				ModParam issueMod , ModParam issueAMod )
{
 auto csp = dynamic_cast< CSPBlock * >( block );
 if( ! csp )
  throw( std::invalid_argument( "CSPBlockChange::apply: the Block is not a "
				"CSPBlock" ) );
 if( ( f_type < eAssign ) || ( f_type >= eEmpty ) )
  throw( std::invalid_argument( "CSPBlockChange::apply: empty "
				"CSPBlockChange" ) );
 const bool set = ( f_type == eSetDomain );
 if( set ? ( ( f_sizes.size() != f_nms.size() ) ||
	     ( std::accumulate( f_sizes.begin() , f_sizes.end() ,
				std::size_t( 0 ) ) != f_values.size() ) )
	 : ( f_values.size() != f_nms.size() ) )
  throw( std::invalid_argument( "CSPBlockChange::apply: the values do not "
				"match the variables" ) );
 for( auto i : f_nms )
  if( i >= csp->get_number_variables() )
   throw( std::invalid_argument( "CSPBlockChange::apply: variable " +
				 std::to_string( i ) + " out of range" ) );

 // the state of before of each variable, which the undo writes back as it
 // is, so that changes undone in the reverse order give it back exactly
 std::vector< double > state;
 if( doUndo )
  for( auto i : f_nms )
   csp->save_state( i , state );
 const auto undo_of = [ & ]( void ) -> Change * {
  if( ! doUndo )
   return( nullptr );
  std::vector< int > val;
  std::vector< unsigned int > sz;
  for( auto i : f_nms ) {
   const auto d = csp->get_domain( i );
   val.insert( val.end() , d.begin() , d.end() );
   sz.push_back( d.size() );
   }
  auto u = new CSPBlockChange( eSetDomain , Block::Subset( f_nms ) ,
			       std::move( val ) , std::move( sz ) );
  u->f_state = std::move( state );
  return( u );
  };

 // an undo that carries the state writes it back, checked first whole
 if( set && ( ! f_state.empty() ) ) {
  Block::Subset sorted( f_nms );
  std::sort( sorted.begin() , sorted.end() );
  if( std::adjacent_find( sorted.begin() , sorted.end() ) != sorted.end() )
   throw( std::invalid_argument( "CSPBlockChange::apply: a variable is "
				 "repeated" ) );
  const double * p = f_state.data();
  const double * const end = p + f_state.size();
  for( auto i : f_nms )
   if( ! csp->state_fits( i , p , end ) )
    throw( std::invalid_argument( "CSPBlockChange::apply: the state does "
				  "not match the CSPBlock" ) );
  if( p != end )
   throw( std::invalid_argument( "CSPBlockChange::apply: the state does "
				 "not match the CSPBlock" ) );
  auto undo = undo_of();
  p = f_state.data();
  for( auto i : f_nms )
   csp->load_state( i , p , issueMod , issueAMod );
  csp->check_invariant();
  return( undo );
  }

 // the new domains
 CSPBlock::v_v_int nd;
 std::size_t pos = 0;
 for( std::size_t k = 0 ; k < f_nms.size() ; ++k ) {
  auto d = csp->get_domain( f_nms[ k ] );
  CSPBlock::v_int n;
  if( set ) {
   n.assign( f_values.begin() + pos , f_values.begin() + pos + f_sizes[ k ] );
   pos += f_sizes[ k ];
   }
  else {
   const int v = f_values[ k ];
   for( auto x : d )
    if( ( f_type == eAssign ) ? ( x == v ) :
	( f_type == eRemove ) ? ( x != v ) :
	( f_type == eSplitLE ) ? ( x <= v ) : ( x > v ) )
     n.push_back( x );
   }
  nd.push_back( std::move( n ) );
  }

 Change * undo = undo_of();

 try {
  csp->chg_domains( Block::Subset( f_nms ) , std::move( nd ) , false ,
		    issueMod , issueAMod );
  }
 catch( ... ) {
  delete undo;
  throw;
  }
 return( undo );
 }

/*--------------------------------------------------------------------------*/

void CSPBlockChange::deserialize( const netCDF::NcGroup & group )
{
 auto ftype = group.getAtt( "CSPBlockChange_type" );
 if( ftype.isNull() )
  throw( std::invalid_argument( "CSPBlockChange::deserialize: no type" ) );
 ftype.getValues( & f_type );

 f_nms.clear();
 f_values.clear();
 f_sizes.clear();
 f_state.clear();
 const auto nv = group.getDim( "NumVar" );
 if( nv.isNull() || ( ! nv.getSize() ) )
  return;
 f_nms.resize( nv.getSize() );
 group.getVar( "Index" ).getVar( f_nms.data() );
 const auto val = group.getVar( "Value" );
 if( ! val.isNull() ) {
  f_values.resize( val.getDim( 0 ).getSize() );
  if( ! f_values.empty() )
   val.getVar( f_values.data() );
  }
 const auto stv = group.getVar( "State" );
 if( ! stv.isNull() ) {
  f_state.resize( stv.getDim( 0 ).getSize() );
  if( ! f_state.empty() )
   stv.getVar( f_state.data() );
  }
 if( f_type == eSetDomain ) {
  std::vector< unsigned int > start( f_nms.size() , 0 );
  const auto st = group.getVar( "ValueStart" );
  if( ! st.isNull() )
   st.getVar( start.data() );
  f_sizes.resize( f_nms.size() );
  for( std::size_t k = 0 ; k < f_nms.size() ; ++k ) {
   const auto end = ( k + 1 < f_nms.size() ) ? start[ k + 1 ]
					      : f_values.size();
   if( ( end < start[ k ] ) || ( end > f_values.size() ) )
    throw( std::invalid_argument( "CSPBlockChange::deserialize: wrong "
				  "ValueStart" ) );
   f_sizes[ k ] = end - start[ k ];
   }
  }
 }

/*--------------------------------------------------------------------------*/

void CSPBlockChange::serialize( netCDF::NcGroup & group ) const
{
 Change::serialize( group );
 group.putAtt( "CSPBlockChange_type" , netCDF::NcInt() , f_type );
 if( f_nms.empty() )
  return;
 const auto nv = group.addDim( "NumVar" , f_nms.size() );
 group.addVar( "Index" , netCDF::NcUint() , nv ).putVar( f_nms.data() );
 if( ! f_values.empty() ) {
  const auto nval = group.addDim( "NumValues" , f_values.size() );
  group.addVar( "Value" , netCDF::NcInt() , nval ).putVar( f_values.data() );
  }
 if( f_type == eSetDomain ) {
  std::vector< unsigned int > start( f_nms.size() , 0 );
  for( std::size_t k = 1 ; k < f_nms.size() ; ++k )
   start[ k ] = start[ k - 1 ] + f_sizes[ k - 1 ];
  group.addVar( "ValueStart" , netCDF::NcUint() , nv ).putVar(
							     start.data() );
  }
 if( ! f_state.empty() ) {
  const auto ns = group.addDim( "NumState" , f_state.size() );
  group.addVar( "State" , netCDF::NcDouble() , ns ).putVar(
							   f_state.data() );
  }
 }

/*--------------------------------------------------------------------------*/
/*---------- METHODS OF CSPConstraint AND OF ITS DERIVED CLASSES -----------*/
/*--------------------------------------------------------------------------*/

int CSPConstraint::compute( bool changedvars )
{
 // the values of the scope only
 f_feasible = f_csp->is_satisfied_abstract( f_k );
 return( kOK );
 }

/*--------------------------------------------------------------------------*/

int HalfReifiedConstraint::compute( bool changedvars )
{
 // b_k = 1 => T_k
 f_feasible = ( std::lround( f_var.back()->get_value() ) == 0 ) ||
              f_csp->is_satisfied_abstract( f_k );
 return( kOK );
 }

/*--------------------------------------------------------------------------*/

std::list< FRowConstraint * > AllDifferentConstraint::lin_relaxation( void )
 const
{
 const auto k = f_var.size();
 if( k == 0 )
  return( std::list< FRowConstraint * >() );

 // the valid "sum" bound (Williams and Yan): the k distinct variables take
 // distinct values, so their sum is at least the sum of the k smallest and
 // at most the sum of the k largest distinct values any of them may take,
 // read off the union of the current domains of the scope
 CSPBlock::v_int vals;
 CSPBlock::v_int seen;
 for( auto s : f_csp->get_scopes()[ f_k ] ) {
  if( std::find( seen.begin() , seen.end() , s ) != seen.end() )
   continue;
  seen.push_back( s );
  const auto d = f_csp->get_domain( s );
  vals.insert( vals.end() , d.begin() , d.end() );
  }
 std::sort( vals.begin() , vals.end() );
 vals.erase( std::unique( vals.begin() , vals.end() ) , vals.end() );
 if( vals.size() < k ) {
  // fewer distinct values than variables: by the pigeonhole principle no
  // assignment of pairwise distinct values exists, so the constraint, and
  // thus its relaxation, is infeasible; witness it with a row that no point
  // satisfies (1 <= sum x_i <= 0) rather than dropping the infeasibility
  LinearFunction::v_coeff_pair pairs;
  pairs.reserve( k );
  for( auto v : f_var )
   pairs.emplace_back( v , double( 1 ) );
  auto * fr = new FRowConstraint();
  fr->set_lhs( double( 1 ) , eNoBlck );
  fr->set_rhs( double( 0 ) , eNoBlck );
  fr->set_function( new LinearFunction( std::move( pairs ) ) , eNoBlck );
  return( std::list< FRowConstraint * >{ fr } );
  }

 long long lo = 0 , hi = 0;
 for( std::size_t j = 0 ; j < k ; ++j ) {
  lo += vals[ j ];
  hi += vals[ vals.size() - 1 - j ];
  }

 LinearFunction::v_coeff_pair pairs;
 pairs.reserve( k );
 for( auto v : f_var )
  pairs.emplace_back( v , double( 1 ) );

 auto * fr = new FRowConstraint();
 fr->set_lhs( double( lo ) , eNoBlck );
 fr->set_rhs( double( hi ) , eNoBlck );
 fr->set_function( new LinearFunction( std::move( pairs ) ) , eNoBlck );
 return( std::list< FRowConstraint * >{ fr } );
 }

/*--------------------------------------------------------------------------*/

std::list< FRowConstraint * > TableConstraint::lin_relaxation( void ) const
{
 std::list< FRowConstraint * > rel;

 // only a positive table (kExtension) admits the cheap per-variable box; a
 // negative one (kConflicts) has a non-convex feasible region [see header].
 // The kind is read from the CSPBlock, since the stored index alone does not
 // tell the two apart
 if( ( f_k >= f_csp->get_number_constraints() ) ||
     ( f_csp->get_kinds()[ f_k ] != CSPBlock::kExtension ) )
  return( rel );

 const auto s = f_csp->get_scopes()[ f_k ];
 const auto p = f_csp->get_parameters()[ f_k ];
 const auto n = s.size();
 if( ( n == 0 ) || p.empty() )  // no column or no tuple: nothing to bound
  return( rel );

 // for each distinct variable of the scope, the min and the max of the values
 // it takes across the tuples, which are p read n values at a time [see
 // CSPBlock.h]; a variable at more than one position is bounded by the
 // min..max over all of them, which is a valid necessary condition
 auto & var = f_csp->get_abstract_variables();
 CSPBlock::v_int seen;
 for( std::size_t j = 0 ; j < n ; ++j ) {
  if( std::find( seen.begin() , seen.end() , s[ j ] ) != seen.end() )
   continue;
  seen.push_back( s[ j ] );
  long long lo = p[ j ] , hi = p[ j ];
  for( std::size_t jj = j ; jj < n ; ++jj )
   if( s[ jj ] == s[ j ] )
    for( std::size_t t = 0 ; t < p.size() ; t += n ) {
     lo = std::min< long long >( lo , p[ t + jj ] );
     hi = std::max< long long >( hi , p[ t + jj ] );
     }
  LinearFunction::v_coeff_pair pairs;
  pairs.emplace_back( & var[ s[ j ] ] , double( 1 ) );
  auto * fr = new FRowConstraint();
  fr->set_lhs( double( lo ) , eNoBlck );
  fr->set_rhs( double( hi ) , eNoBlck );
  fr->set_function( new LinearFunction( std::move( pairs ) ) , eNoBlck );
  rel.push_back( fr );
  }
 return( rel );
 }

/*--------------------------------------------------------------------------*/
/*------------------------- End File CSPBlock.cpp --------------------------*/
/*--------------------------------------------------------------------------*/
