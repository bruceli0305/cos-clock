param([switch]$Test, [switch]$Package, [switch]$Preview, [string]$MSBuildPath)
$ErrorActionPreference = 'Stop'

$build = Join-Path $PSScriptRoot 'build'
$sdkDir = Join-Path $build 'sdk'
New-Item -ItemType Directory -Path $sdkDir -Force | Out-Null
$sdk = Join-Path $sdkDir 'Nexus.h'
$license = Join-Path $sdkDir 'LICENSE'
$source = 'https://raw.githubusercontent.com/RaidcoreGG/Nexus-API/9b2c53df86c00db6495642bfcff2d0611bd957ef'
if (-not (Test-Path -LiteralPath $sdk)) {
    Invoke-WebRequest -Uri "$source/Nexus.h" -OutFile $sdk
}
if ((Get-FileHash -LiteralPath $sdk).Hash -ne 'E2F01E724309EA1E8F6F2B9D672E1EB801C5C582977A38152C87B9375B1FBEC3') {
    throw 'Nexus SDK hash mismatch.'
}
if (-not (Test-Path -LiteralPath $license)) {
    Invoke-WebRequest -Uri "$source/LICENSE" -OutFile $license
}
$imgui = Join-Path $PSScriptRoot 'vendor/imgui'
$manifest = Get-Content -LiteralPath (Join-Path $imgui 'manifest.json') -Raw | ConvertFrom-Json
if ($manifest.version -ne '1.80' -or $manifest.revision -ne '58075c4414b985b352d10718b02a8c43f25efd7c') {
    throw 'Unexpected ImGui ABI.'
}
foreach ($file in $manifest.files) {
    if ((Get-FileHash -LiteralPath (Join-Path $imgui $file.file)).Hash -ne $file.sha256) {
        throw "ImGui hash mismatch: $($file.file)"
    }
}

$msbuild = $MSBuildPath
if (-not $msbuild) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    $msbuild = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
}
if (-not $msbuild) { throw 'C++ MSBuild unavailable. Supply -MSBuildPath.' }
$project = Join-Path $PSScriptRoot 'Clock.vcxproj'
$properties = @('/p:Configuration=Release', '/p:Platform=x64', '/v:minimal', '/nologo')
& $msbuild $project @properties
if ($LASTEXITCODE -ne 0) { throw 'CoSClock build failed.' }

$dll = Join-Path $build 'CoSClock.dll'
if ($Test -or $Package -or $Preview) {
    & $msbuild $project @properties /p:TestHost=true
    if ($LASTEXITCODE -ne 0) { throw 'CoSClock test host build failed.' }
    $hostExe = Join-Path $build 'CoSClockTests.exe'
    if ($Test -or $Package) {
        & $hostExe $dll
        if ($LASTEXITCODE -ne 0) { throw 'CoSClock tests failed.' }
    }
}
if ($Preview) {
    Start-Process -FilePath $hostExe -WorkingDirectory $build -ArgumentList ('"{0}" --preview' -f $dll) -WindowStyle Hidden
}
if ($Package) {
    $tag = & $hostExe $dll --release-version
    if ($LASTEXITCODE -ne 0 -or $tag -cnotmatch '^v\d+\.\d+\.\d+(\.\d+)?$') {
        throw 'Cannot read the release tag from the Nexus DLL.'
    }
    $release = Join-Path $build "releases/$tag"
    New-Item -ItemType Directory -Path $release -Force | Out-Null
    $notices = Join-Path $build 'THIRD-PARTY-NOTICES.txt'
    @(
        'Nexus API'
        (Get-Content -LiteralPath $license -Raw).TrimEnd()
        ''
        'Dear ImGui'
        (Get-Content -LiteralPath (Join-Path $imgui 'LICENSE.txt') -Raw).TrimEnd()
        ''
        'Raidcore Real-Time API'
        (Get-Content -LiteralPath (Join-Path $PSScriptRoot 'vendor/rtapi/LICENSE.txt') -Raw).TrimEnd()
        ''
        'CoS Clock UI font (subset of Noto Sans SC)'
        (Get-Content -LiteralPath (Join-Path $PSScriptRoot 'assets/OFL.txt') -Raw).TrimEnd()
    ) | Set-Content -LiteralPath $notices -Encoding utf8
    $releaseDll = Join-Path $release 'CoSClock.dll'
    Copy-Item -LiteralPath $dll -Destination $releaseDll -Force
    $zip = Join-Path $release "CoSClock-$tag-win-x64.zip"
    Compress-Archive -LiteralPath $releaseDll,$notices -DestinationPath $zip -Force
    $checksums = foreach ($asset in $releaseDll, $zip) {
        $digest = (Get-FileHash -LiteralPath $asset -Algorithm SHA256).Hash.ToLowerInvariant()
        "$digest  $([IO.Path]::GetFileName($asset))"
    }
    $checksums | Set-Content -LiteralPath (Join-Path $release 'SHA256SUMS.txt') -Encoding ascii
    Copy-Item -LiteralPath $zip -Destination (Join-Path $build 'CoSClock-win-x64.zip') -Force
    Write-Output "GitHub release $tag assets: $release"
}
