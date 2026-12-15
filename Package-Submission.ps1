param(
	[string] $OutputPath,
	[switch] $IncludeBlenderEditor
)

$ErrorActionPreference = 'Stop'
$repository = $PSScriptRoot
$project = Join-Path $repository 'PlymBattle\Battle For Plymouth\Battle_For_Plymouth'
$release = Join-Path $repository 'build\x64\Release'

if ([string]::IsNullOrWhiteSpace($OutputPath)) {
	$OutputPath = Join-Path $repository 'build\Plymouth-Release-Source.zip'
} elseif (![IO.Path]::IsPathRooted($OutputPath)) {
	$OutputPath = Join-Path $repository $OutputPath
}
$OutputPath = [IO.Path]::GetFullPath($OutputPath)

$requiredFiles = @(
	'Battle_For_Plymouth.exe',
	'assimp-plymouth.dll',
	'SDL3.dll',
	'SDL-LICENSE.txt'
)
foreach ($file in $requiredFiles) {
	if (!(Test-Path -LiteralPath (Join-Path $release $file) -PathType Leaf)) {
		throw "Release output is missing '$file'. Build Release | x64 before packaging."
	}
}
if (!(Test-Path -LiteralPath (Join-Path $release 'assets') -PathType Container)) {
	throw 'Release output is missing its assets folder. Build Release | x64 before packaging.'
}

$excludedDirectories = @(
	(Join-Path $repository '.git'),
	(Join-Path $repository 'build'),
	(Join-Path $repository 'session-state'),
	(Join-Path $repository 'Battle_For_Plymouth'),
	(Join-Path $repository 'Plymouth_Editor\export'),
	(Join-Path $repository 'assets\people\fbx'),
	(Join-Path $repository 'assets\people\texture'),
	(Join-Path $repository 'PlymBattle\Battle For Plymouth\assimp-local'),
	(Join-Path $repository 'PlymBattle\Battle For Plymouth\build-assimp'),
	(Join-Path $repository 'PlymBattle\Battle For Plymouth\build-physx'),
	(Join-Path $repository 'PlymBattle\Battle For Plymouth\x64'),
	(Join-Path $repository 'PlymBattle\Battle For Plymouth\third_party\SDL'),
	(Join-Path $project 'x64'),
	(Join-Path $project 'vcpkg_installed'),
	'__pycache__',
	'.vs',
	'.pytest_cache',
	'node_modules'
)
if (!$IncludeBlenderEditor) {
	$excludedDirectories += Join-Path $repository 'Plymouth_Editor'
}
$excludedDirectories += Get-ChildItem -LiteralPath (Join-Path $repository 'assets') -Directory -Filter '.world-export-*' |
	ForEach-Object { $_.FullName }
$excludedFiles = @('*.user', '*.suo', '*.blend1', '*.blend2', '.DS_Store', '*~')
$staging = Join-Path ([IO.Path]::GetTempPath()) ('P-' + [guid]::NewGuid().ToString('N'))
$temporaryZip = "$OutputPath.$([guid]::NewGuid().ToString('N')).tmp"

try {
	[IO.Directory]::CreateDirectory($staging) | Out-Null
	$robocopyArguments = @(
		$repository, $staging, '/E', '/COPY:DAT', '/DCOPY:DAT', '/XJ',
		'/R:1', '/W:1', '/NFL', '/NDL', '/NJH', '/NJS',
		'/XD'
	) + $excludedDirectories + @('/XF') + $excludedFiles
	& robocopy.exe @robocopyArguments | Out-Null
	if ($LASTEXITCODE -ge 8) {
		throw "Could not stage source files (robocopy exit code $LASTEXITCODE)."
	}

	foreach ($file in $requiredFiles) {
		Copy-Item -LiteralPath (Join-Path $release $file) -Destination $staging
	}

	# A previous incremental build may still contain retired artwork.
	# Package the source set and verify the actual bytes used by Release.
	foreach ($asset in Get-ChildItem -LiteralPath (Join-Path $staging 'assets') -File -Recurse) {
		$relative = $asset.FullName.Substring($staging.Length + 1)
		$built = Join-Path $release $relative
		if (!(Test-Path -LiteralPath $built -PathType Leaf) -or
			(Get-FileHash -LiteralPath $built).Hash -ne (Get-FileHash -LiteralPath $asset.FullName).Hash) {
			throw "Missing or outdated Release asset '$relative'. Rebuild before packaging."
		}
	}

	$webpNotice = Join-Path $repository 'build/dependencies/vcpkg_installed/x64-windows-static-md/share/libwebp/copyright'
	Copy-Item -LiteralPath $webpNotice -Destination (Join-Path $staging 'libwebp-LICENSE.txt')
	$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
	$crt = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'VC\Redist\MSVC\*\x64\Microsoft.VC*.CRT\msvcp140.dll' |
		Sort-Object -Descending | Select-Object -First 1
	if (!$crt) { throw 'Install the Visual Studio x64 C++ redistributable files before packaging.' }
	Get-ChildItem -LiteralPath (Split-Path $crt) -Filter '*.dll' -File | Copy-Item -Destination $staging
	$outputDirectory = Split-Path -Parent $OutputPath
	[IO.Directory]::CreateDirectory($outputDirectory) | Out-Null
	Add-Type -AssemblyName System.IO.Compression
	$archiveStream = [IO.File]::Open($temporaryZip, [IO.FileMode]::CreateNew, [IO.FileAccess]::ReadWrite, [IO.FileShare]::None)
	$archive = [IO.Compression.ZipArchive]::new($archiveStream, [IO.Compression.ZipArchiveMode]::Create, $false)
	try {
		foreach ($file in Get-ChildItem -LiteralPath $staging -File -Recurse -Force) {
			$entryName = $file.FullName.Substring($staging.Length + 1).Replace('\', '/')
			$entry = $archive.CreateEntry($entryName, [IO.Compression.CompressionLevel]::Optimal)
			$sourceStream = [IO.File]::OpenRead('\\?\' + $file.FullName)
			try {
				$entryStream = $entry.Open()
				try { $sourceStream.CopyTo($entryStream) }
				finally { $entryStream.Dispose() }
			} finally { $sourceStream.Dispose() }
		}
	} finally {
		$archive.Dispose()
		$archiveStream.Dispose()
	}
	Move-Item -LiteralPath $temporaryZip -Destination $OutputPath -Force
	$archiveFile = Get-Item -LiteralPath $OutputPath
	Write-Output "Created $($archiveFile.FullName) ($([math]::Round($archiveFile.Length / 1MB, 2)) MiB)."
	Write-Output 'The ZIP contains the Release executable and DLLs at the source root, sharing its assets folder.'
} finally {
	if (Test-Path -LiteralPath $staging) {
		[IO.Directory]::Delete('\\?\' + $staging, $true)
	}
	if (Test-Path -LiteralPath $temporaryZip) {
		Remove-Item -LiteralPath $temporaryZip -Force
	}
}
