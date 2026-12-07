/*--------------------------------------------------------------------------*/
/*----------------------------- File cwgen.cpp -----------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Generator of random crosswords as weighted CSP. The grid is n x n, each
 * cell black with probability d; a slot is a run of at least 2 white cells,
 * across or down, and a white cell in no slot is left out. A letter, out of
 * an alphabet of a letters, is planted in each cell of a slot, and the
 * candidates of a slot are its planted word and w - 1 other distinct words
 * of its length, each with a cost uniform in 0 .. c - 1, so that the
 * crossword has a fill and its optimum is not known in advance.
 *
 * The CSPBlock has a variable per slot, the index of its candidate (from 1),
 * and one per cell of a slot, its letter (from 1), in this order; a positive
 * table per slot ties its index to its cells, the index first, and the
 * candidates have the costs of the values of its index. The groups of the
 * variables are the slots: the index of a slot is in its group, and a cell
 * in the group of the slot across it, or down it if there is none [see
 * CSPBlock::set_variable_groups()]. Hence, with the structure of
 * CSPBlock::set_structure(), each slot is a sub-CSPBlock and the rows of the
 * father are the crossings, one per letter.
 *
 * The instance is written in FlatZinc [see CSPBlock::print()], whose comment
 * lines record how it was generated, or as a CSPBlock in a netCDF file if
 * the name of the output file ends in .nc4, with the same record in the
 * attribute "cwgen" of the file. The random numbers come from
 * std::mt19937_64 with bounded draws done here, not by the std::
 * distributions, so that the same seed gives the same instance with any
 * compiler.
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
#include <cstdint>
#include <fstream>
#include <iostream>
#include <random>
#include <set>
#include <sstream>
#include <getopt.h>

#include <CSPBlock.h>

/*--------------------------------------------------------------------------*/
/*-------------------------------- USING -----------------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

using v_int = CSPBlock::v_int;

/*--------------------------------------------------------------------------*/
/*-------------------------------- TYPES -----------------------------------*/
/*--------------------------------------------------------------------------*/
/// the random numbers, the same with any compiler for the same seed

class Rng
{
 public:

 explicit Rng( std::uint64_t seed ) : f_gen( seed ) {}

 /// a uniform integer in [ 0 , m ), by rejection
 std::uint64_t below( std::uint64_t m ) {
  const std::uint64_t lim = std::mt19937_64::max() -
                            ( std::mt19937_64::max() % m + 1 ) % m;
  std::uint64_t r;
  do
   r = f_gen();
  while( r > lim );
  return( r % m );
  }

 /// a uniform real in [ 0 , 1 )
 double unit( void ) { return( double( f_gen() >> 11 ) * 0x1.0p-53 ); }

 private:

 std::mt19937_64 f_gen;
 };

/*--------------------------------------------------------------------------*/
/*------------------------------ FUNCTIONS ---------------------------------*/
/*--------------------------------------------------------------------------*/

static void usage( const char * name )
{
 std::cerr
  << "Usage: " << name << " [options] out_file" << std::endl
  << "  -n <int>    side of the grid [5]" << std::endl
  << "  -d <real>   probability of a black cell, in [ 0 , 1 ) [0.2]"
  << std::endl
  << "  -a <int>    letters of the alphabet, at least 2 [3]" << std::endl
  << "  -w <int>    candidates per slot, at most a^length [10]" << std::endl
  << "  -c <int>    costs uniform in 0 .. c - 1 [100]" << std::endl
  << "  -s <int>    seed [0]" << std::endl
  << "  out_file    FlatZinc, or a netCDF CSPBlock if it ends in .nc4"
  << std::endl;
 }

/*--------------------------------------------------------------------------*/
/*--------------------------------- Main -----------------------------------*/
/*--------------------------------------------------------------------------*/

int main( int argc , char ** argv )
{
 unsigned int n = 5 , a = 3 , w = 10 , c = 100;
 double d = 0.2;
 std::uint64_t seed = 0;

 int opt;
 while( ( opt = getopt( argc , argv , "n:d:a:w:c:s:h" ) ) != -1 )
  switch( opt ) {
   case( 'n' ): n = std::stoul( optarg ); break;
   case( 'd' ): d = std::stod( optarg ); break;
   case( 'a' ): a = std::stoul( optarg ); break;
   case( 'w' ): w = std::stoul( optarg ); break;
   case( 'c' ): c = std::stoul( optarg ); break;
   case( 's' ): seed = std::stoull( optarg ); break;
   default: usage( argv[ 0 ] ); return( 1 );
   }
 if( optind != argc - 1 ) {
  usage( argv[ 0 ] );
  return( 1 );
  }
 if( ( n < 2 ) || ( d < 0 ) || ( d >= 1 ) || ( a < 2 ) || ( w < 1 ) ||
     ( c < 1 ) ) {
  std::cerr << "Error: wrong parameters" << std::endl;
  usage( argv[ 0 ] );
  return( 1 );
  }

 Rng rng( seed );

 // the grid, and its slots as the cells r * n + c they cover; across[ x ]
 // and down[ x ] are the slots of the cell x, -1 if none
 std::vector< bool > black( n * n );
 for( unsigned int x = 0 ; x < n * n ; ++x )
  black[ x ] = rng.unit() < d;
 std::vector< v_int > slots;
 v_int across( n * n , -1 ) , down( n * n , -1 );
 for( int dir = 0 ; dir < 2 ; ++dir )
  for( unsigned int i = 0 ; i < n ; ++i ) {
   v_int run;
   for( unsigned int j = 0 ; j <= n ; ++j ) {
    const unsigned int x = dir ? j * n + i : i * n + j;
    if( ( j < n ) && ( ! black[ x ] ) ) {
     run.push_back( int( x ) );
     continue;
     }
    if( run.size() >= 2 ) {
     for( auto y : run )
      ( dir ? down : across )[ y ] = int( slots.size() );
     slots.push_back( run );
     }
    run.clear();
    }
   }
 if( slots.empty() ) {
  std::cerr << "Error: the grid has no slot" << std::endl;
  return( 1 );
  }

 // the variable of each cell of a slot, after those of the slots, with the
 // planted letter
 const auto S = unsigned( slots.size() );
 v_int var( n * n , -1 ) , letter( n * n , 0 );
 unsigned int nv = S;
 for( unsigned int x = 0 ; x < n * n ; ++x )
  if( ( across[ x ] >= 0 ) || ( down[ x ] >= 0 ) ) {
   var[ x ] = int( nv++ );
   letter[ x ] = int( 1 + rng.below( a ) );
   }

 CSPBlock::v_v_int universes( nv ) , scopes( S ) , params( S );
 v_int groups( nv );
 std::vector< double > costs;
 v_int lettersU( a );
 for( unsigned int l = 0 ; l < a ; ++l )
  lettersU[ l ] = int( l + 1 );

 for( unsigned int s = 0 ; s < S ; ++s ) {
  const auto & cells = slots[ s ];
  const auto len = cells.size();

  // the planted word and w - 1 others, distinct, in a random order
  double words = 1;
  for( std::size_t p = 0 ; p < len ; ++p )
   words *= a;
  const auto k = unsigned( std::min( double( w ) , words ) );
  std::vector< v_int > cand;
  std::set< v_int > seen;
  v_int word( len );
  for( std::size_t p = 0 ; p < len ; ++p )
   word[ p ] = letter[ cells[ p ] ];
  cand.push_back( word );
  seen.insert( word );
  while( cand.size() < k ) {
   for( auto & l : word )
    l = int( 1 + rng.below( a ) );
   if( seen.insert( word ).second )
    cand.push_back( word );
   }
  for( auto i = cand.size() ; i > 1 ; --i )
   std::swap( cand[ i - 1 ] , cand[ rng.below( i ) ] );

  // the index of the candidate, from 1, with the costs of the candidates
  universes[ s ].resize( k );
  for( unsigned int j = 0 ; j < k ; ++j ) {
   universes[ s ][ j ] = int( j + 1 );
   costs.push_back( double( rng.below( c ) ) );
   }
  groups[ s ] = int( s );

  // the table: the index first, then the cells
  scopes[ s ].push_back( int( s ) );
  for( auto x : cells )
   scopes[ s ].push_back( var[ x ] );
  for( unsigned int j = 0 ; j < k ; ++j ) {
   params[ s ].push_back( int( j + 1 ) );
   params[ s ].insert( params[ s ].end() , cand[ j ].begin() ,
		       cand[ j ].end() );
   }
  }

 for( unsigned int x = 0 ; x < n * n ; ++x )
  if( var[ x ] >= 0 ) {
   universes[ var[ x ] ] = lettersU;
   groups[ var[ x ] ] = across[ x ] >= 0 ? across[ x ] : down[ x ];
   }

 CSPBlock b;
 b.load( std::move( universes ) , v_int( S , CSPBlock::kExtension ) ,
	 std::move( scopes ) , std::move( params ) );
 b.chg_costs( costs , Block::Range( 0 , costs.size() ) );
 b.set_variable_groups( std::move( groups ) );

 std::ostringstream record;
 record << "cwgen -n " << n << " -d " << d << " -a " << a << " -w " << w
	<< " -c " << c << " -s " << seed;

 const std::string name( argv[ optind ] );
 if( ( name.size() > 4 ) && ( name.substr( name.size() - 4 ) == ".nc4" ) ) {
  netCDF::NcFile file( name , netCDF::NcFile::replace );
  file.putAtt( "SMS++_file_type" , netCDF::NcInt() , eBlockFile );
  file.putAtt( "cwgen" , record.str() );
  b.Block::serialize( file , eBlockFile );
  }
 else {
  std::ofstream out( name );
  if( ! out ) {
   std::cerr << "Error: cannot write " << name << std::endl;
   return( 1 );
   }
  out << "% " << record.str() << std::endl
      << "% " << S << " slots, the variables x0 .. x" << S - 1
      << ", then " << nv - S << " cells" << std::endl;
  b.print( out , 'C' );
  }

 return( 0 );
 }

/*--------------------------------------------------------------------------*/
/*--------------------------- End File cwgen.cpp ---------------------------*/
/*--------------------------------------------------------------------------*/
