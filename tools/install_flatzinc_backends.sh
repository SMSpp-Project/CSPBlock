#!/bin/bash
# --------------------------------------------------------------------------- #
#    Install the FlatZinc backends of FlatZincCSPSolver                       #
#                                                                             #
#    FlatZincCSPSolver runs an external FlatZinc solver on the FlatZinc of a  #
#    CSPBlock [see include/FlatZincCSPSolver.h]. This script installs the     #
#    MiniZinc bundle, which carries the `minizinc` driver and the backends    #
#    OR-Tools CP-SAT, Gecode and Chuffed: on Linux x86_64 the official        #
#    bundle under a prefix, and on macOS the cask minizincide of Homebrew     #
#    (the formula minizinc has no CP-SAT and no Chuffed, and it is removed);  #
#    the bundle is that of the latest release of MiniZinc unless --version    #
#    says otherwise (the one installed, or 2.11.1, when the latest cannot be  #
#    read), and the cask is the latest; it is idempotent, and it never asks   #
#    for root:                                                                #
#                                                                             #
#        ./install_flatzinc_backends.sh [--prefix=<dir>] [--version=<ver>]    #
#                                       [--system] [--env-file=<file>]        #
#                                                                             #
#    With --system (when run as root) it also installs, by apt, the           #
#    libraries of the graphical interface that the Gecode of the bundle is    #
#    linked with, which a system with no graphics does not have. It accepts   #
#    the arguments common to the installers of the modules of SMS++ (also     #
#    --jobs and --backend, which it does not use) and exits with 0 when the   #
#    bundle is there, 1 on failure, 2 on a wrong argument, and 3 where there  #
#    is no bundle (Linux on a processor other than x86_64). It writes the     #
#    prefix (MINIZINC_ROOT) and the directory of minizinc (BINDIR) into the   #
#    --env-file, and prints how to put minizinc on the PATH.                  #
#                                                                             #
#                                Donato Meoli                                 #
#                         Dipartimento di Informatica                         #
#                             Universita' di Pisa                             #
# --------------------------------------------------------------------------- #
set -Eeuo pipefail

# ----- BEGIN smspp installer helpers --------------------------------------- #
# The same in every tools/install_*.sh of the modules of SMS++, as the CI of  #
# the umbrella checks: the version marker, the set-aside of an installation   #
# replaced, and the clone that follows a repository.                          #
# --------------------------------------------------------------------------- #

# the installation that an error puts back [see set_aside], and the one that
# it removes, if new
SMSPP_OLD=""
SMSPP_NEW=""
smspp_restore() {
  if [ -n "$SMSPP_NEW" ]; then
    rm -rf "$SMSPP_NEW"
  fi
  if [ -n "$SMSPP_OLD" ] && [ -d "${SMSPP_OLD}.old" ]; then
    rm -rf "$SMSPP_OLD"
    mv "${SMSPP_OLD}.old" "$SMSPP_OLD"
  fi
}
trap 'smspp_restore' ERR

# Whether the installation in $1 cannot be changed by this run (e.g., one
# made by root under /opt): it is then used as it is
read_only() {
  if [ -d "$1" ] && [ ! -w "$1" ]; then
    echo "$1 is not writable, so it is used as it is."
    return 0
  fi
  return 1
}

# Whether the installation in $1 is not at the version $2, i.e., whether to
# install it (again): the version is kept in its file .smspp-version, and an
# installation made before that file existed is taken to be at $2
version_differs() {
  [ -d "$1" ] || return 0
  read_only "$1" && return 1
  if [ ! -f "$1/.smspp-version" ]; then
    echo "$2" > "$1/.smspp-version"
    return 1
  fi
  [ "$(cat "$1/.smspp-version")" != "$2" ]
}

# Before an installation is made again, the old one is moved aside: it is
# removed once the new one is in place [see mark_version], and put back if
# the installation fails
set_aside() {
  SMSPP_NEW=$1
  if [ -d "$1" ]; then
    rm -rf "$1.old"
    mv "$1" "$1.old"
    SMSPP_OLD=$1
  fi
}

# The version $2 of the installation just made in $1, and the one it
# replaced removed
mark_version() {
  mkdir -p "$1"
  echo "$2" > "$1/.smspp-version"
  rm -rf "$1.old"
  SMSPP_OLD=""
  SMSPP_NEW=""
}

# Clone the repository $1 into $2, or bring the clone up to date, and say
# whether there is something new to build (0) or not (1): with a pattern $3
# (an extended regular expression) the clone goes to the latest tag that
# matches it, otherwise it follows its branch
git_latest() {
  local url=$1 dir=$2 pattern=${3:-} fresh=0 before after tag
  read_only "$dir" && return 1
  if [ ! -d "$dir/.git" ]; then
    SMSPP_NEW=$dir
    git clone -q "$url" "$dir"
    fresh=1
  fi
  before=$(git -C "$dir" rev-parse HEAD)
  if [ -n "$pattern" ]; then
    git -C "$dir" fetch -q --tags --force origin
    tag=$(git -C "$dir" tag --sort=-v:refname | grep -E "$pattern" | head -1)
    [ -n "$tag" ] && git -C "$dir" checkout -q "$tag"
  elif [ "$fresh" -eq 0 ]; then
    git -C "$dir" pull -q --ff-only
  fi
  git -C "$dir" submodule update -q --init --recursive
  after=$(git -C "$dir" rev-parse HEAD)
  SMSPP_NEW=""
  [ "$fresh" -eq 1 ] || [ "$before" != "$after" ]
}

# The common arguments of every installer, in $prefix, $version, $jobs,
# $system, $env_file and $backend, the others left in the array rest; an
# unknown one is left to the installer, which exits with 2
prefix="" version="" jobs="" system=0 env_file="" backend=""
rest=()
for arg in "$@"; do
  case "$arg" in
    --prefix=*) prefix="${arg#*=}" ;;
    --version=*) version="${arg#*=}" ;;
    --jobs=*) jobs="${arg#*=}" ;;
    --system) system=1 ;;
    --env-file=*) env_file="${arg#*=}" ;;
    --backend=*) backend="${arg#*=}" ;;
    *) rest+=( "$arg" ) ;;
  esac
done
if [ -z "$jobs" ]; then
  jobs=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 1)
fi

# Write KEY=VALUE into the env-file, if one is given: where the dependency
# is (<NAME>_ROOT), its libraries (LIBDIR) and its programs (BINDIR)
env_out() {
  if [ -n "$env_file" ]; then
    echo "$1=$2" >> "$env_file"
  fi
}
# ----- END smspp installer helpers ----------------------------------------- #

if [ "${#rest[@]}" -gt 0 ]; then
  echo "unknown argument: ${rest[0]}" >&2
  exit 2
fi
prefix=${prefix:-$HOME/.local/minizinc}
base="https://github.com/MiniZinc/MiniZincIDE/releases"
# the latest release, the tag of the page that its page redirects to
if [ -z "$version" ]; then
  version=$(curl -fsSIL -o /dev/null -w '%{url_effective}' "${base}/latest" \
              || true)
  version=${version##*/tag/}
  if ! [[ "$version" =~ ^[0-9]+(\.[0-9]+)+$ ]]; then
    version=""
    if [ -f "${prefix}/.smspp-version" ]; then
      version=$(cat "${prefix}/.smspp-version")
    fi
    version=${version:-2.11.1}
  fi
fi

case "$(uname)" in
"Darwin")
  # the cask links its minizinc into the bin of Homebrew, which the formula
  # minizinc would take as well
  if brew list --formula minizinc > /dev/null 2>&1; then
    brew uninstall --formula minizinc
  fi
  brew install --cask minizincide
  bindir="$(brew --prefix)/bin"
  env_out MINIZINC_ROOT "/Applications/MiniZincIDE.app/Contents/Resources"
  ;;
"Linux")
  if [ "$(uname -m)" != "x86_64" ]; then
    echo "There is no MiniZinc bundle for Linux on $(uname -m)." >&2
    exit 3
  fi
  if [ "$system" -eq 1 ]; then
    apt-get install -y -q --no-install-recommends libgl1 libegl1 \
      libxkbcommon0 libfontconfig1 libx11-6 libglib2.0-0 libdbus-1-3
  fi
  if version_differs "$prefix" "$version"; then
    echo "Installing the MiniZinc ${version} bundle in ${prefix}..."
    tmp="$(mktemp -d)"
    # the bundle is named by the target from 2.10.1 on, by the platform
    # before
    for bundle in "MiniZincIDE-${version}-x86_64-linux-gnu" \
                  "MiniZincIDE-${version}-bundle-linux-x86_64" ""; do
      if [ -z "$bundle" ]; then
        echo "No bundle of MiniZinc ${version}." >&2
        exit 1
      fi
      if curl -fsSL "${base}/download/${version}/${bundle}.tgz" \
              -o "${tmp}/bundle.tgz"; then
        break
      fi
    done
    set_aside "$prefix"
    mkdir -p "$prefix"
    tar -xzf "${tmp}/bundle.tgz" -C "$prefix" --strip-components=1
    rm -rf "$tmp"
    mark_version "$prefix" "$version"
  else
    echo "MiniZinc ${version} already installed in ${prefix}."
  fi
  bindir="${prefix}/bin"
  env_out MINIZINC_ROOT "$prefix"
  ;;
*)
  echo "No MiniZinc bundle is installed on $(uname)." >&2
  exit 3
  ;;
esac
env_out BINDIR "$bindir"

echo
echo "Put the driver on the PATH with:"
echo "    export PATH=\"${bindir}:\$PATH\""
echo
echo "The backends, for the FlatZincCSPSolver parameters, are:"
echo "    strFlatZincSolver minizinc"
echo "    vstrFlatZincArgs  2 --solver cp-sat"
echo "    (or org.gecode.gecode, or org.chuffed.chuffed)"
