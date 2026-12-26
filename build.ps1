$ErrorActionPreference = "Stop"

$Command = "help"
$Configuration = "Debug"
$GeneratorInput = "visualstudio"
$Architecture = "x64"
$BuildDir = ""
$NoSetup = $false
$Reconfigure = $false
$Rebuild = $false
$CleanAll = $false
$CMakeArgs = @()
$ScriptArgs = @($args)

$RootDir = (Resolve-Path $PSScriptRoot).Path
$DefaultBuildRoot = Join-Path $RootDir "build"
$BuildMutex = $null
$BuildMutexAcquired = $false

function Show-Help {
    Write-Host @"
TerraForge3D build helper

Usage:
  .\build.ps1 setup
  .\build.ps1 configure --generator visualstudio --configuration Debug
  .\build.ps1 build --generator ninja --configuration Release
  .\build.ps1 format
  .\build.ps1 run --generator visualstudio --configuration Debug
  .\build.ps1 clean --generator ninja
  .\build.ps1 all --generator visualstudio --configuration Release

Commands:
  setup       Initialize and update all Git submodules.
  configure   Generate the selected CMake build tree.
  build       Configure when needed, then build terraforge3d.
  format      Run clang-format on TerraForge3D-owned C/C++, JSON and Shader files.
  run         Build when needed, then run terraforge3d.
  clean       Remove generated build/CMake files; use --all for every build tree.
  all         Run setup, configure, and build.

Options (defaults are shown in brackets):
  -g, --generator <name>       visualstudio, ninja, make, or xcode [visualstudio]
  -c, --configuration <name>   Debug, Release, RelWithDebInfo, or MinSizeRel [Debug]
  -a, --architecture <name>    x64 or win32; Visual Studio only [x64]
      --build-dir <path>       Custom directory inside build\ [build\windows.$($GeneratorInfo.Id).$Configuration]
      --no-setup                Skip automatic submodule setup
      --reconfigure             Force CMake regeneration
      --rebuild                 Clean and rebuild before running/building
      --all                     With clean, remove every build tree too
      --cmake-arg <arg>         Pass an additional argument to CMake

Windows Ninja:
  Automatically uses clang-cl, lld-link, llvm-lib, and Scoop OpenSSL when available.

Default build trees:
  build\windows.visualstudio.$Configuration\
  build\windows.ninja.$Configuration\

Other output:
  build\compile_commands.json  Root clangd database when supported
"@
}

function Read-OptionValue {
    param(
        [Parameter(Mandatory = $true)][string]$Option,
        [Parameter(Mandatory = $true)][ref]$Index
    )

    if ($Index.Value + 1 -ge $ScriptArgs.Count) {
        throw "$Option requires a value"
    }

    $Index.Value = $Index.Value + 1
    $Value = [string]$ScriptArgs[$Index.Value]
    $Index.Value = $Index.Value + 1
    return $Value
}

function Parse-Arguments {
    if ($ScriptArgs.Count -eq 0) {
        return
    }

    $Index = 0
    if ($ScriptArgs[0] -in @("-h", "--help")) {
        $Command = "help"
    }
    else {
        $Command = ([string]$ScriptArgs[0]).ToLowerInvariant()
    }
    $Index++

    while ($Index -lt $ScriptArgs.Count) {
        $Option = [string]$ScriptArgs[$Index]

        if ($Option -in @("-h", "--help")) {
            $Command = "help"
            $Index++
        }
        elseif ($Option -in @("-g", "--generator")) {
            $GeneratorInput = Read-OptionValue $Option ([ref]$Index)
        }
        elseif ($Option -in @("-c", "--configuration")) {
            $Configuration = Read-OptionValue $Option ([ref]$Index)
        }
        elseif ($Option -in @("-a", "--architecture")) {
            $Architecture = Read-OptionValue $Option ([ref]$Index)
        }
        elseif ($Option -eq "--build-dir") {
            $BuildDir = Read-OptionValue $Option ([ref]$Index)
        }
        elseif ($Option -eq "--no-setup") {
            $NoSetup = $true
            $Index++
        }
        elseif ($Option -eq "--reconfigure") {
            $Reconfigure = $true
            $Index++
        }
        elseif ($Option -eq "--rebuild") {
            $Rebuild = $true
            $Index++
        }
        elseif ($Option -eq "--all") {
            $CleanAll = $true
            $Index++
        }
        elseif ($Option -eq "--cmake-arg") {
            $CMakeArgs += Read-OptionValue $Option ([ref]$Index)
        }
        else {
            throw "Unknown argument: $Option"
        }
    }

    Set-Variable -Name Command -Value $Command -Scope 1
    Set-Variable -Name GeneratorInput -Value $GeneratorInput -Scope 1
    Set-Variable -Name Configuration -Value $Configuration -Scope 1
    Set-Variable -Name Architecture -Value $Architecture -Scope 1
    Set-Variable -Name BuildDir -Value $BuildDir -Scope 1
    Set-Variable -Name NoSetup -Value $NoSetup -Scope 1
    Set-Variable -Name Reconfigure -Value $Reconfigure -Scope 1
    Set-Variable -Name Rebuild -Value $Rebuild -Scope 1
    Set-Variable -Name CleanAll -Value $CleanAll -Scope 1
    Set-Variable -Name CMakeArgs -Value $CMakeArgs -Scope 1
}

Parse-Arguments

switch ($Configuration.ToLowerInvariant()) {
    "debug" { $Configuration = "Debug" }
    "release" { $Configuration = "Release" }
    "relwithdebinfo" { $Configuration = "RelWithDebInfo" }
    "minsizerel" { $Configuration = "MinSizeRel" }
    default { throw "Unsupported configuration: $Configuration" }
}

switch ($GeneratorInput.ToLowerInvariant()) {
    "visualstudio" { $Generator = "visualstudio" }
    "visual-studio" { $Generator = "visualstudio" }
    "ninja" { $Generator = "ninja" }
    "make" { $Generator = "make" }
    "xcode" { $Generator = "xcode" }
    default { throw "Unsupported generator: $GeneratorInput" }
}

switch ($Architecture.ToLowerInvariant()) {
    "x64" { $Architecture = "x64" }
    "win32" { $Architecture = "Win32" }
    default { throw "Unsupported architecture: $Architecture" }
}

function Invoke-Checked {
    param(
        [Parameter(Mandatory = $true)][string]$Tool,
        [Parameter(Mandatory = $true)][string[]]$Arguments
    )

    & $Tool @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "$Tool failed with exit code $LASTEXITCODE"
    }
}

function Get-BuildMutexName {
    $HashAlgorithm = [Security.Cryptography.SHA256]::Create()
    try {
        $Bytes = [Text.Encoding]::UTF8.GetBytes($RootDir.ToLowerInvariant())
        $Hash = $HashAlgorithm.ComputeHash($Bytes)
    }
    finally {
        $HashAlgorithm.Dispose()
    }

    return "Local\TerraForge3D.Build." + ([BitConverter]::ToString($Hash) -replace "-", "")
}

function Enter-BuildLock {
    $script:BuildMutex = New-Object Threading.Mutex($false, (Get-BuildMutexName))
    $WaitSeconds = 0
    $WaitLogged = $false
    try {
        try {
            while (-not $script:BuildMutex.WaitOne(1000)) {
                $WaitSeconds++
                if (-not $WaitLogged) {
                    Write-Host "Another TerraForge3D session is already running; waiting for it to finish..."
                    $WaitLogged = $true
                }
                elseif ($WaitSeconds % 5 -eq 0) {
                    Write-Host "Still waiting for the active TerraForge3D session to finish..."
                }
            }
        }
        catch [Threading.AbandonedMutexException] {
            Write-Warning "Recovered an abandoned TerraForge3D build session lock."
        }
        $script:BuildMutexAcquired = $true
        if ($WaitLogged) {
            Write-Host "Previous TerraForge3D session finished; continuing."
        }
    }
    catch {
        Exit-BuildLock
        throw
    }
}

function Exit-BuildLock {
    if ($script:BuildMutex -and $script:BuildMutexAcquired) {
        $script:BuildMutex.ReleaseMutex()
        $script:BuildMutexAcquired = $false
    }
    if ($script:BuildMutex) {
        $script:BuildMutex.Dispose()
        $script:BuildMutex = $null
    }
}

function Get-GeneratorInfo {
    if ($Generator -eq "visualstudio") {
        return @{
            Name = "Visual Studio 17 2022"
            Id = "visualstudio"
            MultiConfig = $true
        }
    }

    if ($Generator -eq "ninja") {
        return @{
            Name = "Ninja"
            Id = "ninja"
            MultiConfig = $false
            Toolchain = Join-Path $RootDir "cmake/WindowsClangCl.cmake"
        }
    }

    throw "Generator '$Generator' is not supported by build.ps1. Use visualstudio or ninja on Windows."
}

$GeneratorInfo = Get-GeneratorInfo

if ($CleanAll -and $Command -ne "clean") {
    throw "--all is only valid with the clean command."
}

if ([string]::IsNullOrWhiteSpace($BuildDir)) {
    $BuildDir = Join-Path $DefaultBuildRoot ("windows." + $GeneratorInfo.Id + "." + $Configuration)
}
elseif (-not [IO.Path]::IsPathRooted($BuildDir)) {
    $BuildDir = Join-Path $RootDir $BuildDir
}
$BuildDir = [IO.Path]::GetFullPath($BuildDir)

$BuildRootFull = [IO.Path]::GetFullPath($DefaultBuildRoot).TrimEnd([IO.Path]::DirectorySeparatorChar)
$BuildRootPrefix = $BuildRootFull + [IO.Path]::DirectorySeparatorChar
if (-not $BuildDir.StartsWith($BuildRootPrefix, [StringComparison]::OrdinalIgnoreCase)) {
    throw "BuildDir must be inside $BuildRootFull"
}

function Invoke-Setup {
    Invoke-Checked "git" @("-C", $RootDir, "submodule", "sync", "--recursive")
    Invoke-Checked "git" @("-C", $RootDir, "submodule", "update", "--init", "--recursive")
}

function Invoke-Configure {
    $Arguments = @(
        "-S", $RootDir,
        "-B", $BuildDir,
        "-G", $GeneratorInfo.Name,
        "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON",
        "-DTF3D_ENABLE_API=ON"
    )

    if ($GeneratorInfo.MultiConfig) {
        $Arguments += @("-A", $Architecture)
    }
    else {
        $Arguments += "-DCMAKE_BUILD_TYPE=$Configuration"
    }

    if ($GeneratorInfo.ContainsKey("Toolchain")) {
        $Arguments += @("--toolchain", $GeneratorInfo.Toolchain)

        $OpenSSLRoot = Get-OpenSSLRoot
        if ($OpenSSLRoot) {
            $Arguments += "-DOPENSSL_ROOT_DIR=$OpenSSLRoot"
            Write-Host "Using OpenSSL root: $OpenSSLRoot"
        }
        else {
            Write-Warning "Scoop OpenSSL was not found; CMake will use its normal OpenSSL search paths."
        }
    }

    if ($CMakeArgs.Count -gt 0) {
        $Arguments += $CMakeArgs
    }

    Invoke-Checked "cmake" $Arguments
    Sync-CompileCommands
}

function Get-OpenSSLRoot {
    $EnvironmentRoot = [Environment]::GetEnvironmentVariable("OPENSSL_ROOT_DIR")
    if (-not [string]::IsNullOrWhiteSpace($EnvironmentRoot) -and
        (Test-Path (Join-Path $EnvironmentRoot "include\openssl\opensslv.h"))) {
        return [IO.Path]::GetFullPath($EnvironmentRoot)
    }

    $Scoop = Get-Command scoop -ErrorAction SilentlyContinue
    if ($Scoop) {
        $ScoopRoot = (& $Scoop.Source prefix openssl 2>$null | Select-Object -First 1)
        if ($ScoopRoot) {
            $ScoopRoot = $ScoopRoot.ToString().Trim()
            if (Test-Path (Join-Path $ScoopRoot "include\openssl\opensslv.h")) {
                return [IO.Path]::GetFullPath($ScoopRoot)
            }
        }
    }

    return $null
}

function Sync-CompileCommands {
    $SourcePath = Join-Path $BuildDir "compile_commands.json"
    $DestinationPath = Join-Path $DefaultBuildRoot "compile_commands.json"

    if (Test-Path $SourcePath) {
        New-Item -ItemType Directory -Path $DefaultBuildRoot -Force | Out-Null
        Copy-Item -LiteralPath $SourcePath -Destination $DestinationPath -Force
        Write-Host "Copied compile_commands.json to $DestinationPath"
    }
    else {
        Write-Warning "This generator did not produce compile_commands.json; use Ninja for clangd support."
    }
}

function Test-ApiEnabled {
    $CachePath = Join-Path $BuildDir "CMakeCache.txt"
    return (Test-Path $CachePath) -and
        [bool](Select-String -Path $CachePath -Pattern "^TF3D_ENABLE_API:BOOL=ON$" -Quiet)
}

function Ensure-Configured {
    $CachePath = Join-Path $BuildDir "CMakeCache.txt"

    $UserSelectedCompiler = $CMakeArgs | Where-Object {
        $_ -match "^-DCMAKE_(C|CXX)_COMPILER="
    }

    if ($GeneratorInfo.Id -eq "ninja" -and (Test-Path $CachePath) -and -not $UserSelectedCompiler) {
        $CompilerEntries = @(
            Select-String -Path $CachePath -Pattern "^CMAKE_C_COMPILER:.*=" -ErrorAction SilentlyContinue
            Select-String -Path $CachePath -Pattern "^CMAKE_CXX_COMPILER:.*=" -ErrorAction SilentlyContinue
        )
        $UsesClangCl = $CompilerEntries.Count -eq 2 -and ($CompilerEntries | Where-Object {
            $_.Line -notmatch "(?i)clang-cl(\.exe)?$"
        }).Count -eq 0

        if (-not $UsesClangCl) {
            if ($Reconfigure) {
                Remove-Item -LiteralPath $BuildDir -Recurse -Force
                Write-Host "Recreated Ninja build tree to switch to clang-cl: $BuildDir"
            }
            else {
                throw "This Ninja build tree uses a different compiler. Re-run with --reconfigure to recreate it with clang-cl."
            }
        }
    }

    if ($Reconfigure -or -not (Test-ApiEnabled)) {
        Invoke-Configure
    }
}

function Invoke-Build {
    Invoke-Format
    Ensure-Configured

    $Arguments = @(
        "--build", $BuildDir,
        "--target", "terraforge3d",
        "--parallel"
    )

    if ($Rebuild) {
        $Arguments += "--clean-first"
    }

    if ($GeneratorInfo.MultiConfig) {
        $Arguments += @("--config", $Configuration)
    }

    Invoke-Checked "cmake" $Arguments
    Sync-CompileCommands
}

function Get-FormatFiles {
    $Ripgrep = Get-Command rg -ErrorAction SilentlyContinue
    if (-not $Ripgrep) {
        throw "ripgrep (rg) was not found on PATH; it is required to discover files for formatting."
    }

    $Arguments = @(
        "--files",
        "--glob", "*.c",
        "--glob", "*.cc",
        "--glob", "*.cpp",
        "--glob", "*.cxx",
        "--glob", "*.h",
        "--glob", "*.hh",
        "--glob", "*.hpp",
        "--glob", "*.hxx",
        "--glob", "*.inl",
        "--glob", "*.json",
        "--glob", "*.glsl",
        "--glob", "!vendor/**",
        "--glob", "!**/vendor/**",
        "--glob", "!build/**",
        "--glob", "!**/build/**",
        "--glob", "!build-*/*",
        "--glob", "!**/build-*/*"
    )

    Push-Location -LiteralPath $RootDir
    try {
        $RelativeFiles = @(& $Ripgrep.Source @Arguments)
        $RipgrepExitCode = $LASTEXITCODE
    }
    finally {
        Pop-Location
    }

    if ($RipgrepExitCode -gt 1) {
        throw "rg failed while discovering files for formatting with exit code $RipgrepExitCode"
    }

    return @($RelativeFiles | ForEach-Object {
        Join-Path $RootDir ([string]$_)
    })
}

function Invoke-Format {
    $ClangFormat = Get-Command clang-format -ErrorAction SilentlyContinue
    if (-not $ClangFormat) {
        throw "clang-format was not found on PATH. Install LLVM or add clang-format to PATH."
    }

    $FormatConfig = Join-Path $RootDir ".clang-format"
    if (-not (Test-Path -LiteralPath $FormatConfig)) {
        throw "The clang-format configuration was not found at $FormatConfig"
    }

    $Files = @(Get-FormatFiles)
    if ($Files.Count -eq 0) {
        Write-Host "No project C/C++, JSON or GLSL files found to format."
        return
    }

    Write-Host "Formatting $($Files.Count) project C/C++, JSON and GLSL files with clang-format..."
    $Arguments = @(
        "-i",
        "--style=file",
        "--fallback-style=none",
        "--sort-includes=false"
    )

    # Windows limits the length of one command line, so pass the files in batches.
    $BatchSize = 100
    for ($Start = 0; $Start -lt $Files.Count; $Start += $BatchSize) {
        $Batch = @($Files | Select-Object -Skip $Start -First $BatchSize)
        Invoke-Checked $ClangFormat.Source ($Arguments + $Batch)
    }
}

function Get-ExecutablePath {
    if ($GeneratorInfo.MultiConfig) {
        return Join-Path $BuildDir (Join-Path $Configuration "terraforge3d.exe")
    }

    return Join-Path $BuildDir "terraforge3d.exe"
}

function Invoke-Run {
    $Executable = Get-ExecutablePath
    if ($Rebuild -or -not (Test-Path $Executable) -or -not (Test-ApiEnabled)) {
        Invoke-Build
    }

    if (-not (Test-Path $Executable)) {
        throw "Build completed without producing $Executable"
    }

    & $Executable
    if ($LASTEXITCODE -ne 0) {
        throw "terraforge3d exited with code $LASTEXITCODE"
    }
}

function Test-RootPathTracked {
    param([Parameter(Mandatory = $true)][string]$RelativePath)

    & git -C $RootDir ls-files --error-unmatch -- $RelativePath *> $null
    return $LASTEXITCODE -eq 0
}

function Remove-GeneratedRootPath {
    param([Parameter(Mandatory = $true)][string]$RelativePath)

    $Path = Join-Path $RootDir $RelativePath
    if (-not (Test-Path -LiteralPath $Path)) {
        return
    }

    if (Test-RootPathTracked $RelativePath) {
        Write-Host "Preserved tracked path: $RelativePath"
        return
    }

    Remove-Item -LiteralPath $Path -Recurse -Force
    Write-Host "Removed generated path: $RelativePath"
}

function Remove-GeneratedRootFiles {
    $GeneratedPaths = @(
        "CMakeCache.txt",
        "CMakeFiles",
        "CMakeScripts",
        "cmake_install.cmake",
        "CTestTestfile.cmake",
        "install_manifest.txt",
        "Makefile",
        "Debug",
        "Release",
        "gladsources",
        "x64",
        ".vs",
        "build\compile_commands.json"
    )

    foreach ($RelativePath in $GeneratedPaths) {
        Remove-GeneratedRootPath $RelativePath
    }

    $GeneratedFilePatterns = @("*.sln", "*.vcxproj", "*.vcxproj.filters", "*.vcxproj.user", "*.aps", "*.make")
    foreach ($Pattern in $GeneratedFilePatterns) {
        Get-ChildItem -LiteralPath $RootDir -File -Force -Filter $Pattern | ForEach-Object {
            Remove-GeneratedRootPath $_.Name
        }
    }

    Get-ChildItem -LiteralPath $RootDir -Directory -Force |
        Where-Object { $_.Name -like "*.dir" } |
        ForEach-Object { Remove-GeneratedRootPath $_.Name }
}

function Invoke-Clean {
    $BuildRoot = [IO.Path]::GetFullPath($DefaultBuildRoot).TrimEnd([IO.Path]::DirectorySeparatorChar)
    $AllowedPrefix = $BuildRoot + [IO.Path]::DirectorySeparatorChar

    if ($CleanAll) {
        Remove-GeneratedRootPath "build"
    }
    else {
        if (-not $BuildDir.StartsWith($AllowedPrefix, [StringComparison]::OrdinalIgnoreCase)) {
            throw "Refusing to clean a directory outside $BuildRoot"
        }

        if (Test-Path $BuildDir) {
            Remove-Item -LiteralPath $BuildDir -Recurse -Force
            Write-Host "Removed $BuildDir"
        }
    }

    Remove-GeneratedRootFiles
}

if ($Command -eq "help") {
    Show-Help
    exit 0
}

try {
    Enter-BuildLock

    if ($Command -eq "setup") {
        Invoke-Setup
        return
    }

    if ($Command -in @("configure", "build", "run", "all")) {
        if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
            throw "CMake was not found on PATH."
        }

        if ($GeneratorInfo.Id -eq "ninja" -and -not (Get-Command ninja -ErrorAction SilentlyContinue)) {
            throw "Ninja was selected but was not found on PATH. Install Ninja or use --generator visualstudio."
        }

        if ($GeneratorInfo.Id -eq "ninja") {
            foreach ($Tool in @("clang-cl", "lld-link", "llvm-lib")) {
                if (-not (Get-Command $Tool -ErrorAction SilentlyContinue)) {
                    throw "Ninja requires $Tool for the Windows Clang toolchain. Install LLVM or use --generator visualstudio."
                }
            }
        }
    }

    if (-not $NoSetup -and $Command -in @("configure", "build", "run", "all")) {
        Invoke-Setup
    }

    switch ($Command) {
        "configure" { Invoke-Configure }
        "build" { Invoke-Build }
        "format" { Invoke-Format }
        "run" { Invoke-Run }
        "clean" { Invoke-Clean }
        "all" {
            Invoke-Configure
            Invoke-Build
        }
    }
}
finally {
    Exit-BuildLock
}
