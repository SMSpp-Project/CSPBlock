# CSPBlock

[![Pipeline](https://gitlab.com/smspp/cspblock/badges/develop/pipeline.svg)](https://gitlab.com/smspp/cspblock/-/pipelines?ref=develop)
[![Release](https://gitlab.com/smspp/cspblock/-/badges/release.svg)](https://gitlab.com/smspp/cspblock/-/releases)
[![Doxygen](https://img.shields.io/badge/docs-Doxygen-blue)](https://smspp.gitlab.io/smspp-project/)
[![Sphinx](https://img.shields.io/badge/docs-Sphinx-blue)](https://smspp.gitlab.io/smspp-project/sphinx/api/CSPBlock/index.html)
[![Manual](https://img.shields.io/badge/docs-Manual-blue)](https://smspp.gitlab.io/smspp-project/manual/)
[![C++ Standard](https://img.shields.io/badge/C%2B%2B-20-blue.svg)](https://en.cppreference.com/w/cpp/20)
[![License: LGPL v3](https://img.shields.io/badge/License-LGPL_v3-blue.svg)](https://www.gnu.org/licenses/lgpl-3.0)
[![Platforms](https://img.shields.io/badge/platform-Linux%20%7C%20macOS%20%7C%20Windows-lightgrey)](https://github.com/SMSpp-Project/smspp-project/actions/workflows/platforms.yml)

`CSPBlock` is a SMS++ :Block for the constraint satisfaction problems of
constraint programming (CP), i.e., finding values of a set of variables, each
with a finite set of integer values, that satisfy a set of constraints of a
catalogue (positive and negative tables, linear equalities and inequalities,
alldifferent, element and cumulative), and for their weighted version, where
the soft constraints may be violated at the cost of their weight and each
value of each variable may have a cost. Its physical representation is the
universe of each variable, the sorted values it may ever take, and its
current domain within it, so that a restriction of a domain (e.g., by a
branching) keeps the indices of all the values; the constraints, each with
its kind, its scope and its integer parameters, stored one after the other;
their weights and whether each is active; the costs of the values; and the
groups the variables may be dealt out to. Its solutions are vectors of
values, one per variable, which it checks against the constraints and whose
objective value it computes. Its abstract representation is one integer
variable per variable, bounded by its current domain, and one constraint per
constraint, relaxed unless it is active and hard, the global ones carrying a
check of an assignment and, where a cheap one is valid, a linear
relaxation; on request, it also has a binary indicator per value, fixed to
0 for the values out of the domain, with the Objective of the costs of the
values, and a binary variable per soft constraint, which implies the
constraint and whose falsity costs its weight in the Objective. The current
domains are the source of truth: a change of them moves the bounds and the
fixings, and a bound, a fixing or a term of the Objective set by someone
else (e.g., a branching or a Lagrangian dual) is brought into the domains
and the costs. Out of the groups of the variables,
`set_structure()` builds one sub-`CSPBlock` per group, with copies of the
variables a constraint shares with another group, and the rows that tie the
copies to their originals in the father, which a `LagrangianDualSolver`
dualizes into a Lagrangian decomposition. The tool `smspp_cwgen` writes
random crosswords with a planted fill whose groups are the slots, on which
the battery `batch-structure` of `tests/CSPBlock` compares that
decomposition with the optimum. The copy of a `CSPBlock` is its R3 Block,
on which its changes are replayed, so that a `LagrangianDualSolver` can
work on copies of the sub-`CSPBlock` and a `BranchAndXSolver` can explore
in parallel.

A `CSPBlock` is read from a subset of FlatZinc, the language into which
MiniZinc flattens a model for a solver (the documentation of `load()` lists
the constraints and the annotations it reads), and written back into it,
the annotations of the search in its solve item included; it is serialized
into and deserialized out of netCDF like any other :Block. Its domains,
universes, costs, weights and constraints can be changed or
extended, with the `CSPBlockMod` that tell the Solver what changed, and the
`CSPBlockChange` restricts the domains as a branching does (assigning,
removing or splitting a value) and brings them back.

A `CSPBlock` is solved by `FlatZincCSPSolver`, which writes its FlatZinc as
a MiniZinc model, runs the MiniZinc driver on it as a separate process with
the backend chosen by its parameters (e.g., OR-Tools CP-SAT, Gecode or
Chuffed) and reads the solution back; the costs of the values and the
weights of the soft constraints, each half reified, are the objective it
minimizes, and its time limit, its threads and its cutoffs are
the flags of the backend and a constraint of the model. Its configuration
is `config/FlatZincCfg.txt`, installed with the module, which every user
reads and changes by an override (e.g., of the time limit). A `CSPBlock` one of whose tables covers all its
variables, as the sub-`CSPBlock` of a slot of a crossword, is solved exactly
also by `TableCSPSolver`, which goes through the tuples of that table and
runs no process, so that a decomposition can call it at each iteration.


## Getting started

These instructions will let you build the `CSPBlock` module on
your system.

The channels that distribute SMS++ are listed in its [installation
guide](https://gitlab.com/smspp/smspp-project/-/wikis/Installing-SMS++); what
follows is about building the module yourself.

### Requirements

- The [SMS++ core library](https://gitlab.com/smspp/smspp) and its
  requirements.

- Boost, from 1.72 as SMS++, whose Process library runs the backend of
  `FlatZincCSPSolver` on every system; with vcpkg it is the port
  `boost-process`. It is header-only from Boost 1.80, while an older Boost
  needs its compiled Filesystem library as well (e.g., the package
  `libboost-filesystem-dev`), which the build then links; on a Boost older
  than 1.86 the build writes a shim of its own for `boost/process/v1`.

- To solve a `CSPBlock` with `FlatZincCSPSolver`, a FlatZinc backend on the
  `PATH`: `tools/install_flatzinc_backends.sh` installs the MiniZinc bundle
  (the `minizinc` driver and the backends OR-Tools CP-SAT, Gecode and
  Chuffed), on Linux x86_64 the official bundle under a prefix and with no
  root, and on macOS the cask `minizincide` of Homebrew (the formula
  `minizinc` has no CP-SAT and no Chuffed), and
  `tools/install_flatzinc_backends.ps1` the bundle on Windows, which the
  first runs in a shell of MSYS2 (since SMS++ 0.9.0); the
  installation scripts of the umbrella call them. The Gecode of the bundle
  is linked with its graphical interface, and on a system with no graphics
  it needs the libraries of OpenGL, EGL and X11 (on Ubuntu, `libgl1 libegl1
  libxkbcommon0 libfontconfig1 libx11-6 libglib2.0-0 libdbus-1-3`), which
  the script installs with `--system`, by the package manager of the
  toolchain of `--toolchain` (a record of `toolchains.tsv` of the umbrella)
  and as the record `minizinc-bundle` of `packages.tsv` of the umbrella
  says.

### Build and install with CMake

Configure and build the library with:

```sh
mkdir build
cd build
cmake ..
cmake --build .
```

The library has the same configuration options of
[SMS++](https://gitlab.com/smspp/smspp-project/-/wikis/Customize-the-configuration).

Optionally, install the library in the system with:

```sh
cmake --install .
```

### Usage with CMake

After the library is built, you can use it in your CMake project with:

```cmake
find_package(CSPBlock)
target_link_libraries(<my_target> SMS++::CSPBlock)
```

### Build and install with makefiles

Carefully hand-crafted makefiles have also been developed for those unwilling
to use CMake. Makefiles build the executable in-source (in the same directory
tree where the code is) as opposed to out-of-source (in the copy of the
directory tree constructed in the build/ folder) and therefore it is more
convenient when having to recompile often, such as when developing/debugging
a new module, as opposed to the compile-and-forget usage envisioned by CMake.

Each executable using `CSPBlock` has to include a "main makefile" of
the module, which typically is either [makefile-c](makefile-c) including all
necessary libraries comprised the "core SMS++" one, or
[makefile-s](makefile-s) including all necessary libraries but not the "core
SMS++" one (for the common case in which this is used together with other
modules that already include them). These in turn recursively include all the
required other makefiles, hence one should only need to edit the "main
makefile" for compilation type (C++ compiler and its options) and it all
should be good to go. In case some of the external libraries are not at their
default location, it should only be necessary to create the
`../extlib/makefile-paths` out of the `extlib/makefile-default-paths-*` for
your OS `*` and edit the relevant bits (commenting out all the rest).

Check the [SMS++ installation wiki](https://gitlab.com/smspp/smspp-project/-/wikis/Customize-the-configuration#location-of-external-libraries)
for further details.


## Getting help

If you need support, you want to submit bugs or propose a new feature, you
can [open a new issue](https://gitlab.com/smspp/cspblock/-/issues/new).


## Contributing

Please read [CONTRIBUTING.md](CONTRIBUTING.md) for details on our code of
conduct, and the process for submitting merge requests to us.


## Authors

### Current Lead Authors

- **Donato Meoli**  
  Dipartimento di Informatica  
  Università di Pisa

### Contributors


## License

This code is provided free of charge under the [GNU Lesser General Public
License version 3.0](https://opensource.org/licenses/lgpl-3.0.html) -
see the [LICENSE](LICENSE) file for details.


## Disclaimer

The code is currently provided free of charge under an open-source license.
As such, it is provided "*as is*", without any explicit or implicit warranty
that it will properly behave or it will suit your needs. The Authors of
the code cannot be considered liable, either directly or indirectly, for
any damage or loss that anybody could suffer for having used it. More
details about the non-warranty attached to this code are available in the
license description file.
