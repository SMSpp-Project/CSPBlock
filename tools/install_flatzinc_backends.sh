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
#    it is idempotent, and it never asks for root:                            #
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
# replaced, and the clone at a reference.                                     #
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

# Clone the repository $1 into $2, or bring the clone to the reference $3 (a
# tag or a commit, the version of deps.tsv or the one of --version),
# and say whether there is something new to build (0) or not (1)
git_at() {
  local url=$1 dir=$2 ref=$3 fresh=0 before after
  read_only "$dir" && return 1
  if [ ! -d "$dir/.git" ]; then
    SMSPP_NEW=$dir
    git clone -q "$url" "$dir"
    fresh=1
  fi
  before=$(git -C "$dir" rev-parse HEAD)
  if ! git -C "$dir" rev-parse -q --verify "${ref}^{commit}" > /dev/null
  then
    git -C "$dir" fetch -q --tags --force origin
  fi
  git -C "$dir" checkout -q --detach "${ref}^{commit}"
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

# ----- BEGIN smspp deps helpers -------------------------------------------- #
# The same in INSTALL.sh and in every tools/install_*.sh of the modules of    #
# SMS++, as the CI of the umbrella checks: the version and the file of a      #
# dependency, read from deps.tsv of the umbrella [see its head].              #
# --------------------------------------------------------------------------- #

# deps.tsv: $SMSPP_DEPS, the one of the checkout that this script is in, or
# the one of the develop of the umbrella, downloaded
if [ -z "${SMSPP_DEPS:-}" ] || [ ! -f "${SMSPP_DEPS:-}" ]; then
  SMSPP_DEPS=""
  smspp_here=$(cd "$(dirname "${BASH_SOURCE[0]:-.}")" 2> /dev/null && pwd)
  for smspp_f in "${smspp_here}/deps.tsv" "${smspp_here}/../../deps.tsv"; do
    if [ -f "$smspp_f" ]; then
      SMSPP_DEPS="$(cd "$(dirname "$smspp_f")" && pwd)/deps.tsv"
      break
    fi
  done
  if [ -z "$SMSPP_DEPS" ]; then
    SMSPP_DEPS=$(mktemp)
    curl -fsL -o "$SMSPP_DEPS" \
         https://gitlab.com/smspp/smspp-project/-/raw/develop/deps.tsv ||
      { rm -f "$SMSPP_DEPS"; SMSPP_DEPS=""; }
  fi
  export SMSPP_DEPS
fi

# The field $2 (name, kind, source, tag, cap, fallback, linux, macos or
# windows) of the record $1 of deps.tsv, nothing if it is "-"
dep_field() {
  local n
  case "$2" in
    name) n=1 ;; kind) n=2 ;; source) n=3 ;; tag) n=4 ;; cap) n=5 ;;
    fallback) n=6 ;; linux) n=7 ;; macos) n=8 ;; windows) n=9 ;;
    *) return 1 ;;
  esac
  [ -n "${SMSPP_DEPS:-}" ] || return 0
  awk -v d="$1" -v n="$n" '
    sub( /\\$/ , "" ) { line = line $0 " " ; next }
    { $0 = line $0 ; line = "" }
    $1 == d { if( $n != "-" ) print $n ; exit }' "$SMSPP_DEPS"
}

# The system: linux, macos or windows
dep_os() {
  case "$(uname -s)" in
    Darwin) echo macos ;;
    MINGW* | MSYS* | CYGWIN*) echo windows ;;
    *) echo linux ;;
  esac
}

# The template $2 of the record $1 for the version $3, with the other
# {<key>} given as key=value by the arguments after it [see deps.tsv]
dep_expand() {
  local d=$1 s=$2 v=${3:-} re cap tag kv key
  shift 2
  [ $# -gt 0 ] && shift
  re=$(dep_field "$d" tag)
  cap=$(dep_field "$d" cap)
  tag=$v
  if [ -n "$re" ] && [ -n "$v" ]; then
    tag=${re#^}
    tag=${tag%\$}
    tag="${tag%%(*}${v}${tag#*)}"
    tag=${tag//\\/}
  fi
  s=${s//\{v\}/$v}
  s=${s//\{tag\}/$tag}
  s=${s//\{cap\}/$cap}
  s=${s//\{vnodot\}/${v//./}}
  for kv in "$@"; do
    s=${s//\{${kv%%=*}\}/${kv#*=}}
  done
  re='\{([a-z0-9-]+)\}'
  while [[ $s =~ $re ]]; do
    key=${BASH_REMATCH[1]}
    s=${s//\{$key\}/$(dep_field "$key" source)}
  done
  echo "$s"
}

# The repository or the address of the record $1
dep_source() {
  dep_expand "$1" "$(dep_field "$1" source)" ""
}

# The address of the file of the record $1 at the version $2 for this
# system, with the {<key>} given as key=value by the arguments after it
dep_url() {
  local d=$1 v=$2 t
  shift 2
  t=$(dep_field "$d" "$(dep_os)")
  [ -n "$t" ] || return 0
  dep_expand "$d" "$t" "$v" "$@"
}

# Whether the address $1 answers
dep_answers() {
  curl -fsIL --max-time 60 -o /dev/null "$1" 2> /dev/null
}

# The version of the record $1 to install: the latest [see deps.tsv], or
# its fallback if the latest cannot be read or has no file for this system;
# the arguments after $1 are the {<key>} of its file, as key=value, and
# $DEP_CAP, if set, is the cap in place of that of the record
dep_version() {
  local d=$1 kind src re cap fb v="" t n
  shift
  kind=$(dep_field "$d" kind)
  src=$(dep_source "$d")
  re=$(dep_field "$d" tag)
  cap=${DEP_CAP:-$(dep_field "$d" cap)}
  fb=$(dep_field "$d" fallback)
  case "$kind" in
    release)
      t=$(curl -fsSIL --max-time 60 -o /dev/null -w '%{url_effective}' \
               "https://github.com/${src}/releases/latest" 2> /dev/null ||
          true)
      t=${t##*/tag/}
      if [[ $t =~ $re ]]; then
        v=${BASH_REMATCH[1]:-$t}
      fi
      ;;
    tag)
      for t in $(git ls-remote --tags --refs --sort=-v:refname "$src" \
                   2> /dev/null | sed 's|^.*refs/tags/||' |
                   grep -E "$re" || true); do
        [[ $t =~ $re ]] || continue
        t=${BASH_REMATCH[1]:-$t}
        if [ -z "$cap" ] || [ "${t#"$cap".}" != "$t" ]; then
          v=$t
          break
        fi
      done
      ;;
    probe)
      v=$fb
      n=0
      if [ "${fb%.*}" = "$cap" ]; then
        n=${fb##*.}
      fi
      while dep_answers "$(dep_url "$d" "${cap}.$((n + 1))" "$@")"; do
        n=$((n + 1))
        v="${cap}.${n}"
      done
      ;;
    text)
      t=$(curl -fsSL --max-time 60 "$src" 2> /dev/null | tr -d '[:space:]' ||
          true)
      if [ "${t%.*}" = "$cap" ]; then
        v=$t
      fi
      ;;
    commit) v=$fb ;;
  esac
  # a version whose file for this system is not there is not taken
  if [ -n "$v" ] && [ "$v" != "$fb" ] && [ "$kind" != probe ]; then
    t=$(dep_url "$d" "$v" "$@")
    if [ -n "$t" ] && ! dep_answers "$t"; then
      v=""
    fi
  fi
  echo "${v:-$fb}"
}
# ----- END smspp deps helpers ---------------------------------------------- #

if [ "${#rest[@]}" -gt 0 ]; then
  echo "unknown argument: ${rest[0]}" >&2
  exit 2
fi
version=${version:-$(dep_version minizinc)}
prefix=${prefix:-$HOME/.local/minizinc}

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
    base="https://github.com/MiniZinc/MiniZincIDE/releases/download"
    tmp="$(mktemp -d)"
    # the bundle is named by the target from 2.10.1 on, by the platform
    # before
    for bundle in "MiniZincIDE-${version}-x86_64-linux-gnu" \
                  "MiniZincIDE-${version}-bundle-linux-x86_64" ""; do
      if [ -z "$bundle" ]; then
        echo "No bundle of MiniZinc ${version}." >&2
        exit 1
      fi
      if curl -fsSL "${base}/${version}/${bundle}.tgz" \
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
