param(
    [Parameter(Mandatory = $true)] [ValidateSet('Debug', 'Release')] [string] $Configuration,
    [Parameter(Mandatory = $true)] [ValidateSet('v143', 'v145')] [string] $Toolset,
    [Parameter(Mandatory = $true)] [ValidateSet('17', '18')] [string] $VisualStudio,
    [Parameter(Mandatory = $true)] [string] $Destination,
    [string] $CMake = 'cmake'
)

$ErrorActionPreference = 'Stop'
$repository = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$generator = if ($VisualStudio -eq '17') { 'Visual Studio 17 2022' } else { 'Visual Studio 18 2026' }

function Invoke-CMake([string[]] $Arguments) {
    if ($Arguments[0] -eq '--fresh') {
        if (!(Get-Command $CMake -CommandType Application -ErrorAction SilentlyContinue)) {
            throw 'CMake is missing. Add C++ CMake tools for Windows to your Visual Studio installation.'
        }
        $capabilities = & $CMake -E capabilities
        if ($LASTEXITCODE -ne 0) { throw "Could not read CMake capabilities from '$CMake'." }
        $capabilities = ($capabilities -join "`n") | ConvertFrom-Json
        $version = [Version]::new($capabilities.version.major, $capabilities.version.minor)
        if ($version -lt [Version]'3.24' -or $generator -notin $capabilities.generators.name) {
            throw "CMake $version at '$CMake' cannot build with '$generator'. Add or update C++ CMake tools for Windows in that Visual Studio installation."
        }
    }
    & $CMake @Arguments
    if ($LASTEXITCODE -ne 0) { throw "CMake failed with exit code $LASTEXITCODE." }
}

function Get-Sha256([string] $Path) {
    $stream = [IO.File]::OpenRead($Path)
    $sha = [Security.Cryptography.SHA256]::Create()
    try { [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-', '') }
    finally { $sha.Dispose(); $stream.Dispose() }
}

$sdlName = 'SDL3-devel-3.4.16-VC.zip'
$downloads = Join-Path $repository 'build/dependencies/downloads'
$archive = Join-Path $downloads $sdlName
$expectedHash = '1A784CB2A5C64D56FE7A62090FE9D242D9865F235E4EA9678F1A6BA4E693E7DE'
$vcpkgInstallRoot = Join-Path $repository 'build/dependencies/vcpkg_installed'
$vcpkgBuildtrees = Join-Path $repository 'build/dependencies/vcpkg-buildtrees'
$vcpkgPackages = Join-Path $repository 'build/dependencies/vcpkg-packages'
$manifestRoot = Join-Path $PSScriptRoot 'Battle_For_Plymouth'
$vcpkgExe = $null
$vswhere = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio/Installer/vswhere.exe'
if (Test-Path -LiteralPath $vswhere) {
    $versionRange = "[$VisualStudio.0,$([int]$VisualStudio + 1).0)"
    $installation = & $vswhere -version $versionRange -products '*' -property installationPath | Select-Object -First 1
    if ($LASTEXITCODE -ne 0) { throw "Could not locate Visual Studio $VisualStudio with vswhere." }
    if ($installation) { $vcpkgExe = Join-Path $installation 'VC/vcpkg/vcpkg.exe' }
}
if (!$vcpkgExe) {
    $vcpkgExe = (Get-Command 'vcpkg.exe' -CommandType Application -ErrorAction SilentlyContinue).Source
}
if (!$vcpkgExe -or !(Test-Path -LiteralPath $vcpkgExe -PathType Leaf)) {
    throw 'vcpkg.exe is missing. Install the Visual Studio C++ vcpkg tools and build again.'
}
Push-Location $manifestRoot
try {
    & $vcpkgExe install '--triplet=x64-windows-static-md' "--x-install-root=$vcpkgInstallRoot" "--downloads-root=$downloads" "--x-buildtrees-root=$vcpkgBuildtrees" "--x-packages-root=$vcpkgPackages" '--no-print-usage'
    if ($LASTEXITCODE -ne 0) { throw "vcpkg install failed with exit code $LASTEXITCODE." }
} finally { Pop-Location }
$sdl = Join-Path $Destination 'SDL3-3.4.16'
if (!(Test-Path -LiteralPath "$sdl/include/SDL3/SDL.h") -or
    !(Test-Path -LiteralPath "$sdl/lib/x64/SDL3.lib") -or !(Test-Path -LiteralPath "$sdl/lib/x64/SDL3.dll") -or
    !(Test-Path -LiteralPath "$sdl/LICENSE.txt")) {
    if (!(Test-Path -LiteralPath $archive)) {
        New-Item -ItemType Directory -Path $downloads -Force | Out-Null
        $download = Join-Path $downloads "$sdlName.$PID.tmp"
        try {
            Add-Type -AssemblyName System.Net.Http
            $client = [Net.Http.HttpClient]::new()
            try {
                $client.Timeout = [TimeSpan]::FromSeconds(90)
                $url = "https://github.com/libsdl-org/SDL/releases/download/release-3.4.16/$sdlName"
                [IO.File]::WriteAllBytes($download, $client.GetByteArrayAsync($url).GetAwaiter().GetResult())
            } finally { $client.Dispose() }
            if ((Get-Sha256 $download) -ne $expectedHash) { throw 'Unexpected SDL3 checksum.' }
            Move-Item -LiteralPath $download -Destination $archive -Force
        } catch {
            throw "Could not download the SDL3 SDK. Put the official $sdlName in '$downloads' and build again. $($_.Exception.Message)"
        } finally {
            if (Test-Path -LiteralPath $download) { Remove-Item -LiteralPath $download -Force }
        }
    }
    if ((Get-Sha256 $archive) -ne $expectedHash) {
        throw "The SDL3 SDK archive checksum does not match. Replace '$archive' with the official $sdlName."
    }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zip = [IO.Compression.ZipFile]::OpenRead($archive)
    try {
        foreach ($entry in $zip.Entries) {
            if ($entry.FullName -notmatch '^SDL3-3\.4\.16/(include/SDL3/[\w.]+\.h|lib/x64/SDL3\.(lib|dll)|LICENSE\.txt)$') { continue }
            $output = Join-Path $Destination $entry.FullName
            [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($output)) | Out-Null
            [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $output, $true)
        }
    } finally { $zip.Dispose() }
}

$assimp = Join-Path $Destination 'assimp'
$assimpBuild = Join-Path $Destination 'assimp-build'
$assimpName = if ($Configuration -eq 'Debug') { 'assimp-plymouthd' } else { 'assimp-plymouth' }
if (!(Test-Path -LiteralPath "$assimpBuild/install_manifest.txt") -or
    !(Test-Path -LiteralPath "$assimp/include/assimp/config.h") -or
    !(Test-Path -LiteralPath "$assimp/lib/$assimpName.lib") -or !(Test-Path -LiteralPath "$assimp/bin/$assimpName.dll")) {
    Invoke-CMake @('--fresh', '-S', "$PSScriptRoot/third_party/assimp-5.4.3", '-B', $assimpBuild, '-G', $generator, '-A', 'x64', '-T', $Toolset,
        '-DBUILD_SHARED_LIBS=ON', '-DASSIMP_BUILD_ZLIB=ON', '-DASSIMP_BUILD_TESTS=OFF', '-DASSIMP_BUILD_ASSIMP_TOOLS=OFF',
        '-DLIBRARY_SUFFIX=-plymouth')
    Invoke-CMake @('--build', $assimpBuild, '--config', $Configuration, '--target', 'assimp', '--parallel', '4')
    Invoke-CMake @('--install', $assimpBuild, '--config', $Configuration, '--prefix', $assimp)
}

$physx = Join-Path $Destination 'physx'
$physxBuild = Join-Path $Destination 'physx-build'
$physxLibraries = 'PhysX', 'PhysXCommon', 'PhysXFoundation', 'PhysXCooking', 'PhysXExtensions', 'PhysXCharacterKinematic', 'PhysXPvdSDK'
$missing = $physxLibraries | Where-Object { !(Test-Path -LiteralPath "$physx/lib/${_}_static.lib") }
if ($missing) {
    Invoke-CMake @('--fresh', '-S', "$PSScriptRoot/physics", '-B', $physxBuild, '-G', $generator, '-A', 'x64', '-T', $Toolset)
    Invoke-CMake @('--build', $physxBuild, '--config', $Configuration, '--target', 'build_physx', '--parallel', '4')
    Invoke-CMake @('--install', $physxBuild, '--config', $Configuration, '--prefix', $physx, '--component', 'plymouth-libraries')
}
