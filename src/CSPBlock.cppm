/*--------------------------------------------------------------------------*/
/*--------------------------- File CSPBlock.cppm ---------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Interface of the C++20 module smspp.cspblock, which exports every name that
 * the headers of CSPBlock declare at namespace scope, together with the
 * modules it depends on; a translation unit can then write
 *
 *     import smspp.cspblock;
 *
 * in place of the #include of the headers. The macros (e.g., those of the
 * factory in SMSFactory.h) are not exported by a module, so a file that uses
 * them still includes the header that defines them.
 *
 * This file is written by SMS++/cmake/smspp_module_exports.py, which reads
 * the names from the AST of the headers: it is not to be edited by hand.
 *
 * \author Donato Meoli \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Donato Meoli
 */
/*--------------------------------------------------------------------------*/
/*------------------------- GLOBAL MODULE FRAGMENT -------------------------*/
/*--------------------------------------------------------------------------*/

module;

#include "FlatZincCSPSolver.h"
#include "TableCSPSolver.h"

/*--------------------------------------------------------------------------*/
/*----------------------------- MODULE PURVIEW -----------------------------*/
/*--------------------------------------------------------------------------*/

export module smspp.cspblock;

export import smspp;

export namespace SMSpp_di_unipi_it {

 // CSPBlock.h
 using SMSpp_di_unipi_it::CSPBlock;
 using SMSpp_di_unipi_it::CSPBlockChange;
 using SMSpp_di_unipi_it::CSPBlockMod;
 using SMSpp_di_unipi_it::CSPBlockRngdMod;
 using SMSpp_di_unipi_it::CSPBlockSbstMod;

 // CSPGlobalConstraints.h
 using SMSpp_di_unipi_it::AllDifferentConstraint;
 using SMSpp_di_unipi_it::CSPConstraint;
 using SMSpp_di_unipi_it::CumulativeConstraint;
 using SMSpp_di_unipi_it::ElementConstraint;
 using SMSpp_di_unipi_it::HalfReifiedConstraint;
 using SMSpp_di_unipi_it::NotEqualConstraint;
 using SMSpp_di_unipi_it::TableConstraint;

 // FlatZincCSPSolver.h
 using SMSpp_di_unipi_it::FlatZincCSPSolver;

 // TableCSPSolver.h
 using SMSpp_di_unipi_it::TableCSPSolver;
}

/*--------------------------------------------------------------------------*/
/*------------------------- End File CSPBlock.cppm -------------------------*/
/*--------------------------------------------------------------------------*/
