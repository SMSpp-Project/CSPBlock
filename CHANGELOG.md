# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added

- soft constraints in the abstract representation of `CSPBlock`: with the
  indicators, each soft constraint k has a binary `ColVariable` b_k (static
  group `b`, dynamic group `b+` for those that turn soft or are added
  later), the half reification b_k = 1 => T_k (the new
  `HalfReifiedConstraint`) and the term w_k (1 - b_k) of the Objective,
  whose coefficient of b_k is - w_k while the constraint is active and soft
  and 0 otherwise, the constant being the sum of those w_k;
  `chg_weights()`, `chg_active()` and `add_constraints()` keep them so, also
  once the Objective is there, and a relaxation or an enforcement of the
  half reification made from outside is the activity of its constraint;
  `get_soft_indicator()`, `get_half_reification()` and `has_soft()`

- `FlatZincCSPSolver` half reifies each active soft constraint, as
  `var bool: csp_b<k>` and `constraint csp_b<k> -> T_k`, with its weight
  scaled as the costs in the term `w_k * (1 - bool2int(csp_b<k>))` of the
  objective it minimizes, so that a solution is optimal for the weighted
  problem, `kInfeasible` means that the active hard constraints have no
  solution, and the bounds after `kOK` and `kStopTime` hold with soft
  constraints too

- the copy of a `CSPBlock`, its R3 Block: `get_R3_Block()` with no
  Configuration gives a `CSPBlock` with the same physical representation,
  the indicators if it has them and the same structure, the sub-Block with
  their own data; `map_back_solution()` and `map_forward_solution()` map
  the values of the abstract Variable and the duals of the rows by
  position, the copy generating each part of its abstract representation in
  the group and in the position it has in the original when the copy
  generates (the dynamic groups of the constraints turned soft or added
  after the generation included), and `map_forward_Modification()`
  replays each `CSPBlockMod` on the copy with the current data, each value
  found by its variable and itself also when the replay comes after an add
  of values, the copy then taking the dynamic b_k and half reifications of
  the original that it misses in their order (`adopt_order()`), and an
  `NBModification` of the copy, as `issuePMod` says, after a copy made
  again; this holds if the copy generates after the original and after
  the replay of all the changes of the original (or with neither changed
  since the copy), and a copy whose layout cannot match the one of the
  original is told by a `std::logic_error` of the replay and of the mapping of the solutions
  (`check_layout()`); the terms of the b_k of the abstract Objective come
  in the order of the groups "b" and "b+", so that `LagrangianDualSolver` with
  `int_LDSlv_iBCopy` 1 and the parallel `BranchAndXSolver` can use it

- the soft n queens in `test/battery.cpp`, a positive table of the
  permutations with soft diagonals and a soft row of the first queen,
  whose optimum is also computed without `CSPBlock`, solved by the
  `TableCSPSolver` and the `FlatZincCSPSolver` of the new
  `test/BSPar-soft.txt`; the battery takes its BlockSolverConfig as a
  fourth argument, and the ComputeConfig of its `FlatZincCSPSolver` are the
  fragments `test/FZCfg.txt`, `FZCfg-gecode.txt` and `FZCfg-chuffed.txt`

- `FlatZincCSPSolver` passes the parameters of `Solver` to the backend by
  the flags of FlatZinc: `intMaxThread` as `-p`, the new `intFZFreeSearch`
  as `-f`, `intMaxSol` as `-n` with no objective, and `-i` and `-s`, to the
  MiniZinc driver only those that its solver declares in the `stdFlags`
  listed by `--solvers-json`, and to a FlatZinc solver called directly
  only those that a parameter asks for; `dblUpCutOff` is the constraint
  `csp_obj <= ceil( s U + E ) - 1` of the model, whose refutation is
  `kCutOff` with `get_lb()` the cutoff, `dblLwCutOff` stops the backend at
  the first assignment within it, with `kCutOff`, the `objectiveBound` of
  the statistics, descaled, is `get_lb()` after `kStopTime`, the last
  assignment is kept across changes of the costs alone, returned after a
  refutation or an empty `kStopTime` and, with the new `intFZWarmStart`,
  written as the `warm_start` of the solve item, and
  `get_first_solution_time()` and `get_last_solution_time()` give when the
  backend printed its first and its last assignment, read as the output
  grows, each line once

- the stand-in for the backend of the unit test prints unsatisfiability,
  writes the arguments and the model it is given, stops at its time limit
  with a bound, improves its solution late and refutes the cutoff after a
  first solution, and `test/BSPar-process.txt` has a row for each, so that
  `kInfeasible` with `get_lb()` +INF, the flags, the cutoffs, the bound and
  the warm start are checked in CI with no MiniZinc

- `CSPBlock::is_sol_feasible()`, which reads the `ColVariableSolution` and
  checks its values, each within a tolerance of an integer, against the
  physical representation (holes, activity and weights included) without
  touching the Variable, and
  `is_sol_feasible_physical()`, true, so that `LagBFunction::check_Solution()`
  no longer writes into the Variable; `CSPBlock::is_satisfied_abstract()`,
  the check of one constraint at the ColVariable of its scope, which
  `CSPConstraint::compute()` calls, so that `is_feasible( true )` costs the
  sum of the scopes in place of n times the number of the constraints

- `FlatZincCSPSolver::driver_found()`, true if the executable of
  `strFlatZincSolver` is installed, and `FlatZincCSPSolver::backend_args()`,
  the arguments passed to the backend

- initial module skeleton generated from ModuleTemplate

- `CSPBlock`, the :Block of the constraint satisfaction problems of
  constraint programming (CP) and of their weighted version: its physical
  representation (universes and current domains of the variables, a
  catalogue of constraints with weights and activity, costs of the values,
  groups of the variables), the check of an assignment and its objective
  value, the reader and the writer of a subset of FlatZinc, netCDF,
  `CSPBlockMod` with `CSPBlockRngdMod` and `CSPBlockSbstMod`, and
  `CSPBlockChange` for the domains, with its undo

- the unit tests and a battery on the n queens, a map colouring, sudoku and
  the scheduling of tasks on a resource, whose solutions are enumerated and
  counted

- the instances in FlatZinc in the GitLab Package Registry of the project,
  which CMake downloads into data/fzn when the tests need them: 20 RCPSP of
  PSPLIB j30, 14 graphs of the DIMACS colouring benchmark, the Golomb rulers
  of 5 to 10 marks and 10 quasigroup completion problems, with their optima,
  written by the scripts in data/

- the abstract representation of `CSPBlock`: an integer ColVariable per
  variable, a box per variable on its current domain, an FRowConstraint per
  linear constraint, and the global constraints as `CSPConstraint`, which
  check an assignment through the physical representation and give a linear
  relaxation where a cheap one is valid

- `FlatZincCSPSolver`, the Solver that solves a CSPBlock by writing its
  FlatZinc as a MiniZinc model and running the MiniZinc driver on it as a
  process, its executable being the parameter `strFlatZincSolver` and its
  arguments (the backend) `vstrFlatZincArgs`, and reading the solution
  back; a Modification of the CSPBlock makes the next `compute()` write and
  solve the model again; the
  battery checks it against the enumeration of the solutions, and
  `tools/install_flatzinc_backends.sh` installs the MiniZinc bundle

- the indicators of a `CSPBlock`, asked by a `SimpleConfiguration< int >`
  of value 1 as the configuration of its static variables: a binary
  ColVariable per value of each universe, with the rows that make one of them
  1 per variable and tie it to the integer ColVariable, and the Objective
  of the costs of the values, whose changes (e.g., the Lagrangian term of a
  `LagBFunction`) become changes of the costs of the physical
  representation; `set_abstract_solution()` writes an assignment into them

- `set_structure()` of `CSPBlock`, whose `kDecomposition` builds one
  sub-`CSPBlock` per group of the variables, a constraint over more groups
  going to the one having most of its variables (the one of the first such
  variable of the scope in a tie) with copies of the others, and in the
  father the rows that equal the indicators of each copy to those of its
  original, which `LagrangianDualSolver` dualizes into the Lagrangian
  decomposition; the costs of the father go to the sub-Block, while the
  other changes of a `CSPBlock` with a structure throw exception

- `get_Solution()` of `CSPBlock`, a `ColVariableSolution` of the ColVariable
  of its abstract representation, which a `LagBFunction` asks the
  sub-`CSPBlock` for

- `TableCSPSolver`, the exact Solver of a `CSPBlock` one of whose tables
  covers all its variables, which goes through the tuples of that table and
  keeps the feasible one of least objective value, soft constraints and
  costs of the values included; it runs no process, and is the Solver of the
  sub-`CSPBlock` of a slot in the Lagrangian decomposition of a crossword

- `smspp_cwgen` (`tools/cwgen.cpp`), a generator of random crosswords with
  a planted fill, written as FlatZinc or netCDF, a table per slot from its
  index to its cells and the slots as the groups of the variables, which
  the battery `batch-structure` of `tests/CSPBlock` solves by the
  Lagrangian decomposition over the crossings

- the search of a `CSPBlock`, i.e., the annotations of the solve item of
  FlatZinc (e.g., `int_search`) over its variables, read by `load()`,
  written back by `print()` and kept in netCDF as the attribute `Search`,
  so that the backend of `FlatZincCSPSolver` explores the problem as the
  instance asks

### Changed

- the helpers of the toolchains of `tools/install_*.sh` (`.ps1`) read the
  columns `license` and `users` of `packages.tsv`, the same as in the
  installers of the other modules and in `INSTALL.sh` (`INSTALL.ps1`)

- `FlatZincCSPSolver` runs its backend by `SMSppRunner`, the runner of the
  core (`details/SMSppRunner.h` of SMS++), in place of its own function on
  Boost.Process 1: with no shell, the null device as its standard input,
  its standard output read as it comes and its standard error left as that
  of the program, in a group of processes of its own (a Job Object on
  Windows) ended at the time limit by `SIGTERM` and, one second later,
  `SIGKILL`; the module no longer needs Boost.Process, the compiled
  Boost.Filesystem below Boost 1.80 nor the shim of `boost/process/v1`,
  which are gone from CMake, the makefiles and the package configuration
  file, and `test/fake_backend.cpp` starts its copy by the shell

- `set_structure()` asked for the structure that the `CSPBlock` has already
  changes nothing, so that the sub-Block keep their data (e.g., a copy
  given the BlockConfig of its original by `BranchAndXSolver`); before, it
  built them anew, and threw after the generation

- `tools/install_flatzinc_backends.sh`, in a shell of MSYS2 (the toolchains
  `ucrt64` and `clang64` of the umbrella), runs
  `tools/install_flatzinc_backends.ps1` in its place, which installs the
  MiniZinc bundle of Windows, and writes the paths of its env-file in the
  mixed form of Windows (`C:/...`)

- the ComputeConfig of the backend of `FlatZincCSPSolver` is one file,
  `config/FlatZincCfg.txt`, with no time limit, installed in the data of
  the module; the unit test reads it from there (in place of its copy
  `test/FlatZincCfg.txt`), with its time limit as an override, and so do
  the suite `tests/CSPBlock` and the tool `cspblock_solver` of the umbrella

- `tools/install_flatzinc_backends.sh` and `.ps1` take `--toolchain`
  (`-Toolchain`), the toolchain of `toolchains.tsv` of the umbrella that
  `INSTALL.sh` and `INSTALL.ps1` give them (by default the one of the
  system), whose package manager installs the libraries of the bundle on
  Linux and the cask `minizincide` on macOS (the record `minizinc-bundle`
  of `packages.tsv` of the umbrella), in place of the calls to apt and
  Homebrew of the script; `.ps1` refuses an argument that is none of its
  parameters, which it took by position

- `tools/install_flatzinc_backends.sh` and `.ps1` take the latest MiniZinc at
  run time, and the fallback of its record of `deps.tsv` of the umbrella when
  the latest cannot be read, in place of the version 2.8.5 written in them,
  with the files of a release named by the target from 2.10.1 on

- the CP-SAT of OR-Tools is asked for as `cp-sat`, its name in the bundle
  of MiniZinc from 2.8.6 on, in `config/FlatZincCfg.txt`, the Doxygen and the
  installers, and `FlatZincCSPSolver` passes either `cp-sat` or
  `com.google.ortools.sat` to the driver as the name that the driver lists
  with `--solvers`, so that a configuration works with every MiniZinc

- the unit test and the battery fail, instead of leaving the backend out,
  when the driver of `FlatZincCSPSolver` is installed and the solver that
  it is asked for is not, as happened with `com.google.ortools.sat` and the
  MiniZinc of Homebrew

- the Doxygen of `FlatZincCSPSolver` writes in LaTeX the factor
  `cost_scale()` of the costs and the lower bound `get_lb()` that follows
  from their rounding, with the argument that makes it a bound and the
  gap from the value of the solution, at most the number of the variables
  over the factor, and cites MiniZinc (Nethercote et al., CP 2007)

- `FlatZincCSPSolver` minimizes the costs of the values that are not those
  of a linear objective in one variable, through an objective it adds to
  the model, instead of solving the satisfaction problem and returning
  `kLowPrecision`; fractional costs are scaled and rounded to integers, and
  `get_lb()` is then the rounded optimum less the rounding error, a bound
  that holds; `get_var_solution()` writes the indicators and the sub-Block
  of the `CSPBlock` too

- `tools/install_flatzinc_backends.sh` follows the contract of the
  installers of the modules of SMS++: it accepts `--prefix`, `--version`,
  `--jobs`, `--system`, `--env-file` and `--backend`, keeps the version in
  `.smspp-version` and sets the old installation aside until the new one is
  in place, installs with `--system` the libraries of the graphical
  interface of Gecode, takes on macOS the cask `minizincide` (which the
  umbrella did before), and exits with 3 where there is no bundle; the
  new `tools/install_flatzinc_backends.ps1` installs the bundle on Windows,
  in place of the code of `INSTALL.ps1` of the umbrella, and the CI uses
  `--system`
- the makefiles give the shared library of the module by default on Linux
  and on macOS, as CMake does, and its objects with `SMSppSTATIC` [see
  `lib/makefile-shared` of SMS++]

- `FlatZincCSPSolver` and the stand-in for its backend include Boost.Process
  1 only from `boost/process/v1`, where Boost has it from 1.86 on: on an
  older Boost, CMake and the makefiles write into the build tree, for each
  header at the top of `boost/process`, one in `boost/process/v1` that
  includes it and makes `boost::process::v1` a name of `boost::process`
  [see `shim/boost_process_v1.hpp.in`]

### Fixed

- `FlatZincCSPSolver` on Windows puts its backend in the Job Object before
  it starts (it is created suspended), so that a process that the backend
  starts at once is ended with it at the time limit, and under POSIX a
  file that is not a program leaves no zombie, both defects of the runner
  of Boost.Process 1 that it used

- `tools/install_flatzinc_backends.ps1` stops when `choco install` fails,
  in place of going on without the package

- the makefiles also look for the headers of Boost in the directories that
  the compiler searches by itself, where MSYS2 has them: not finding them,
  they took Boost for one older than 1.80 and linked `-lboost_filesystem`,
  which a Boost 1.80 or later does not need and MSYS2 does not have

- a change of the weights of the `CSPBlock` [see
  `Block::set_objective_weight()`] goes on as one that changes no data: its
  `BlockWeightMod` reached `add_Modification()` as a change of the abstract
  representation, which threw as one that the physical representation
  cannot follow; the unit test changes the weights of a `CSPBlock`

- the module builds with the Boost of SMS++ (1.72 or later), and not only
  with Boost 1.80 or later, which the use of Boost.Process by
  `FlatZincCSPSolver` required for the whole module: Boost.Process takes
  its paths from the `std::filesystem` (`BOOST_PROCESS_USE_STD_FS`) only
  from Boost 1.80 on, and from the compiled Boost.Filesystem before, which
  CMake and the makefiles now link below 1.80 to the library and to the
  stand-in for the backend (and the package configuration file finds), so
  that the module, `FlatZincCSPSolver` included, is built on Boost 1.74 of
  Debian 12 and Ubuntu 22.04 and 1.75 of RHEL 9 as well

- `FlatZincCSPSolver::compute()` and `TableCSPSolver::compute()` hold the
  mutex of the `Solver` by a `std::unique_lock`, rather than by `lock()`
  and `unlock()` by hand, which an exception of what they call in between
  (the writing of the FlatZinc, the run of the backend) skipped, leaving
  the `Solver` locked; they `read_lock()` the `CSPBlock` for the whole call
  by a `BlockLock`, unless their identity owns it already (as lent to
  them), as `Block.h` asks of a `Solver` that reads its `Block`, and return
  `kBlockLocked` if it cannot be locked

- `FlatZincCSPSolver` returned `kError` in place of `kInfeasible`, and
  `kLowPrecision` in place of `kOK`, with an active soft constraint, which
  the backend enforced as a hard one; it is now half reified [see Added]

- a constraint added after `generate_abstract_constraints()` has its
  abstract `Constraint`, in the dynamic group of its kind, so that the
  abstract and the physical representation still agree; before, it was not
  in the abstract one

- `generate_objective()`, `set_structure()`, `chg_weights()`,
  `chg_active()` and `add_constraints()` no longer refuse an active soft
  constraint, whose weight is now in the Objective

- `FlatZincCSPSolver` gives `dblMaxTime` to a solver that the MiniZinc
  driver runs as a process as its own `-t`, by `--fzn-flags`, when it
  declares `-t`, and otherwise leaves it to the grace period of the
  process, rather than as the `--time-limit` of the driver: at its time
  limit the driver stops such a solver by a Ctrl-C to the whole console on
  Windows, which ended `ctest` and the shell that ran it as well, as in
  `batch-rcpsp` of the tests on MSVC; `-i` goes to the driver also for a
  solver that declares only `-a` (as Gecode and Chuffed do), which the
  driver gives it in its place for a problem with an objective, so that a
  solver terminated at the end of the grace period has printed its
  improving assignments

- `FlatZincCSPSolver` reads the output of the backend by opening the file
  anew at each read, from where the last one stopped: on macOS the stream
  kept open did not see what was written after it met the end of the
  file, so that no assignment was read and `compute()` returned `kError`

- `FlatZincCSPSolver` gives `dblMaxTime` to the backend, as the
  `--time-limit` of the MiniZinc driver or the `-t` of a FlatZinc solver,
  so that a stopped backend prints its last assignment and its statistics,
  and terminates the process group only a grace period after the limit,
  where it killed it at the limit, with no assignment in general; the
  `CSPBlockMod` by slot queued before an `eAddValues` one are read as made
  stale by it, as `CSPBlock::add_values()` now says

- a coefficient k of the ColVariable of a variable in the abstract
  Objective, as a branching with `eMaster` or a dual writes it, is the cost
  k d of each of its values d, which `CSPBlock::add_Modification()`
  brings into the costs (it threw), and so is an add or a removal of a
  Variable of the Objective; `chg_costs()` writes into the indicator the
  cost less that part

- `generate_abstract_constraints()` builds an abstract Constraint for every
  constraint, relaxed unless it is active and hard, and `chg_active()` and
  `chg_weights()` relax or enforce it, as their `issueAMod` says, while a
  relaxation or an enforcement of it made from outside is brought into the
  activity; `is_feasible( true )` leaves the relaxed ones out, so that the
  abstract check no longer goes stale after a change of the activity or of
  the weights, nor misses a constraint that was inactive at the generation

- the current domains of `CSPBlock` and their abstract view (the box, the
  fixings of the ColVariable and of the indicators) are one source of
  truth, under the invariant that each domain is what the view leaves of
  the domain beneath it, which every method keeps and asserts in a debug
  build: `add_Modification()` brings a fixing, an unfixing or a bound of a
  box made by someone else into the current domain from the state alone,
  by `chg_domains()` with an eDryRun `issueAMod`; `chg_domains()` and
  `add_values()` make the new domain the domain beneath the view and write
  the view so as to let it through (the box its min..max, the indicators
  out of it fixed to 0, a fixing kept only within its value);
  `generate_abstract_variables()` fixes to 0 the indicators of the holes,
  and `generate_abstract_constraints()` builds the box on the domain
  beneath the view; the undo of a `CSPBlockChange` carries the whole state
  of before of its variables, which it writes back as it is (a part of the
  view generated after it was saved being built as the generation does),
  so that changes of both kinds undone in the reverse order give back the
  domains, the boxes and the fixings of before; a `chg_domains()` that
  leaves a domain as it is makes it the domain beneath the view all the
  same; with a structure, `chg_domains()` of the father gives to the
  sub-Block of each variable and to its copies the values that leave and
  join its domain, while a fixing in a sub-Block stays in it; any other
  change of an abstract Variable, Constraint or
  Objective of the `CSPBlock` made by someone else throws, where it was
  lost in silence; `add_variables()` throws once the abstract Variable are
  generated, where `var()` and `set_abstract_solution()` went past them

- once the abstract Objective is generated, `CSPBlock::chg_active()`,
  `chg_weights()` and `add_constraints()` refuse, by `std::logic_error`
  and changing nothing, to make an active soft constraint, whose weight has
  no place in the Objective, so that the Objective and the costs of the
  physical representation do not part in silence

- `FlatZincCSPSolver` keeps in view the `get_*_par()` by name, which those
  by index it redefines hid when it is the static type of the call

- `FlatZincCSPSolver::get_lb()` and `TableCSPSolver::get_lb()` give +INF
  after `kInfeasible`, as `Solver::get_lb()` asks, in place of -INF

- `smspp_cwgen` has its DLLs copied next to it in the build tree, so that
  its test `cwgen_seed` and the battery `batch-structure` of
  `tests/CSPBlock`, which run it from there, start it on Windows

- `FlatZincCSPSolver` runs its backend by Boost.Process instead of
  `fork()`, `execvp()` and `waitpid()`, and writes its temporary files by
  the standard library, so that the module builds with MSVC: the backend is
  started in a group of its own (a process group, or a job object on
  Windows), and the time limit terminates it with the processes it started;
  the unit test runs a stand-in for the backend that checks the output read,
  the exit status 127, a file that is not a program and the time limit

- `FlatZincCSPSolver::backend_found()` is true only if the solver that
  `vstrFlatZincArgs` asks for by `--solver` is among those that the driver
  lists with `--solvers`, so that the unit test and the battery leave out a
  backend that is not installed (e.g., CP-SAT where MiniZinc has none)
  instead of failing; `compute()` still looks only for the executable
