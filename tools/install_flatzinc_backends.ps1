# --------------------------------------------------------------------------- #
#    Install the FlatZinc backends of FlatZincCSPSolver, on Windows           #
#                                                                             #
#    The counterpart of install_flatzinc_backends.sh: the official MiniZinc   #
#    bundle for Windows (the minizinc driver and the backends OR-Tools        #
#    CP-SAT, Gecode and Chuffed), which comes only as an Inno Setup           #
#    installer, run silently into the prefix (C:\minizinc by default); the    #
#    driver sits at the prefix, not in a bin subdirectory. The version is     #
#    the latest release of MiniZinc unless -Version says otherwise (the one   #
#    installed, or 2.11.1, when the latest cannot be read). It is idempotent: #
#                                                                             #
#        .\install_flatzinc_backends.ps1 [-Prefix <dir>] [-Version <ver>]     #
#                                        [-EnvFile <file>]                    #
#                                                                             #
#    It accepts the parameters common to the installers of the modules of     #
#    SMS++ (also -Jobs and -Backend, which it does not use), throws on        #
#    failure, writes the prefix (MINIZINC_ROOT) and the directory of          #
#    minizinc (BINDIR) into the -EnvFile, and does not change the PATH,       #
#    which INSTALL.ps1 does from the -EnvFile.                                #
#                                                                             #
#                                Donato Meoli                                 #
#                         Dipartimento di Informatica                         #
#                             Universita' di Pisa                             #
# --------------------------------------------------------------------------- #
param(
    [string]$Prefix = "C:\minizinc",
    [string]$Version = "",
    [int]$Jobs = 0,
    [string]$EnvFile = "",
    [string]$Backend = ""
)

# ----- BEGIN smspp installer helpers --------------------------------------- #
# The same in every tools/install_*.ps1 of the modules of SMS++, as the CI of #
# the umbrella checks: the version marker and the set-aside of an             #
# installation replaced. The common parameters are declared by param() at     #
# the top of each installer.                                                  #
# --------------------------------------------------------------------------- #

$ErrorActionPreference = "Stop"

# Whether the installation in $Root is not at the version $Version (or is not
# there at all): one made before this check has no .smspp-version, and it is
# taken as being at the version asked for
function Test-VersionDiffers
{
    param(
        [Parameter(Mandatory=$true)][string]$Root,
        [Parameter(Mandatory=$true)][string]$Version
    )

    if (-not (Test-Path $Root)) { return $true }
    $versionFile = Join-Path $Root ".smspp-version"
    if (-not (Test-Path $versionFile)) {
        Set-Content -Path $versionFile -Value $Version
        return $false
    }
    return ((Get-Content $versionFile -Raw).Trim() -ne $Version)
}

# Before an installation is made again, the old one is moved aside: it is
# removed once the new one is in place [see Set-InstalledVersion], and put
# back if the installation fails [see Restore-SetAside]
function Set-Aside
{
    param([Parameter(Mandatory=$true)][string]$Root)

    if (Test-Path $Root) {
        Remove-Item "$Root.old" -Recurse -Force -ErrorAction SilentlyContinue
        Move-Item -Path $Root -Destination "$Root.old"
    }
}

function Restore-SetAside
{
    param([Parameter(Mandatory=$true)][string]$Root)

    if (Test-Path "$Root.old") {
        Remove-Item $Root -Recurse -Force -ErrorAction SilentlyContinue
        Move-Item -Path "$Root.old" -Destination $Root
    }
}

# The version $Version of the installation just made in $Root, and the one
# it replaced removed
function Set-InstalledVersion
{
    param(
        [Parameter(Mandatory=$true)][string]$Root,
        [Parameter(Mandatory=$true)][string]$Version
    )

    if (Test-Path $Root) {
        Set-Content -Path (Join-Path $Root ".smspp-version") -Value $Version
    }
    Remove-Item "$Root.old" -Recurse -Force -ErrorAction SilentlyContinue
}

# Write KEY=VALUE into the env-file, if one is given: where the dependency
# is (<NAME>_ROOT), its libraries (LIBDIR) and its programs (BINDIR)
function Write-Env
{
    param([string]$Key, [string]$Value)

    if ($EnvFile) { Add-Content -Path $EnvFile -Value "$Key=$Value" }
}
# ----- END smspp installer helpers ----------------------------------------- #

$repo = "https://github.com/MiniZinc/MiniZincIDE/releases"

# The tag of the latest release of MiniZinc, the version, read from the
# page of the release that the page of the latest one redirects to (whose
# address Windows PowerShell and PowerShell keep in different places), or
# "" if it cannot be read
function Get-LatestRelease
{
    try {
        $r = Invoke-WebRequest -UseBasicParsing -Method Head `
            -Uri "$repo/latest"
        $uri = $r.BaseResponse.ResponseUri
        if (-not $uri) { $uri = $r.BaseResponse.RequestMessage.RequestUri }
        if ("$uri" -match '/tag/([0-9]+(\.[0-9]+)+)$') {
            return $Matches[1]
        }
    } catch {
    }
    return ""
}

if (-not $Version) {
    $Version = Get-LatestRelease
}
if (-not $Version) {
    $marker = Join-Path $Prefix ".smspp-version"
    $Version = if (Test-Path $marker) {
        (Get-Content $marker -Raw).Trim()
    } else {
        "2.11.1"
    }
}

if (Test-VersionDiffers -Root $Prefix -Version $Version) {
    Write-Host "Installing the MiniZinc $Version bundle in $Prefix..."
    Set-Aside -Root $Prefix
    try {
        $setup = Join-Path $env:TEMP "minizinc-setup.exe"
        # the installer is named by the target from 2.10.1 on, by the
        # platform before
        $got = $false
        foreach ($exe in "MiniZincIDE-$Version-x86_64-windows-setup.exe",
                         "MiniZincIDE-$Version-bundled-setup-win64.exe") {
            try {
                Invoke-WebRequest -UseBasicParsing -OutFile $setup `
                    -Uri "$repo/download/$Version/$exe"
                $got = $true
                break
            } catch {
            }
        }
        if (-not $got) { throw "no installer of MiniZinc $Version" }
        $p = Start-Process -FilePath $setup -Wait -PassThru -ArgumentList `
            "/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART", "/SP-",
            "/DIR=`"$Prefix`""
        Remove-Item $setup
        if ($p.ExitCode -ne 0) {
            throw "the MiniZinc installer exited with code $($p.ExitCode)"
        }
        if (-not (Test-Path "$Prefix\minizinc.exe")) {
            throw "minizinc.exe is not in $Prefix"
        }
        Set-InstalledVersion -Root $Prefix -Version $Version
    } catch {
        Restore-SetAside -Root $Prefix
        throw
    }
} else {
    Write-Host "MiniZinc $Version already installed in $Prefix."
}
Write-Env MINIZINC_ROOT $Prefix
Write-Env BINDIR $Prefix
Write-Host "The backends, for the FlatZincCSPSolver parameters, are:"
Write-Host "    strFlatZincSolver minizinc"
Write-Host "    vstrFlatZincArgs  2 --solver cp-sat"
Write-Host "    (or org.gecode.gecode, or org.chuffed.chuffed)"
