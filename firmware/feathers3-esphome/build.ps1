[CmdletBinding()]
param(
    [ValidateSet('Config', 'Compile', 'Upload', 'Logs')]
    [string]$Action = 'Compile',
    [string]$WorkRoot = 'C:\Users\balde\tmp\baldsense-esphome',
    [string]$Device,
    [switch]$TestSecrets
)

$ErrorActionPreference = 'Stop'
if ($TestSecrets -and $Action -notin @('Config', 'Compile')) {
    throw 'TestSecrets is only for validation/compilation, never uploading.'
}
$WorkRoot = [IO.Path]::GetFullPath($WorkRoot)
$sourceRoot = [IO.Path]::GetFullPath($PSScriptRoot)
if ($WorkRoot.StartsWith($sourceRoot, [StringComparison]::OrdinalIgnoreCase) -or
    $WorkRoot -match '(?i)[\\/]Dropbox([\\/]|$)') {
    throw 'WorkRoot must be outside Dropbox and outside the source directory.'
}
$stage = Join-Path $WorkRoot 'stage'
$python = Join-Path $WorkRoot 'venv/Scripts/python.exe'
$environment = @{
    ESPHOME_DATA_DIR = (Join-Path $WorkRoot 'data')
    ESPHOME_BUILD_PATH = (Join-Path $WorkRoot 'build')
    PLATFORMIO_CORE_DIR = (Join-Path $WorkRoot 'platformio')
    PLATFORMIO_BUILD_CACHE_DIR = (Join-Path $WorkRoot 'platformio-cache')
    IDF_TOOLS_PATH = (Join-Path $WorkRoot 'idf-tools')
    IDF_COMPONENT_CACHE_PATH = (Join-Path $WorkRoot 'idf-component-cache')
    UV_CACHE_DIR = (Join-Path $WorkRoot 'uv-cache')
    UV_PYTHON_INSTALL_DIR = (Join-Path $WorkRoot 'uv-python')
    PIP_CACHE_DIR = (Join-Path $WorkRoot 'pip-cache')
    PYTHONDONTWRITEBYTECODE = '1'
    TEMP = (Join-Path $WorkRoot 'temp')
    TMP = (Join-Path $WorkRoot 'temp')
}
$savedEnvironment = @{}
try {
    foreach ($key in $environment.Keys) {
        $savedEnvironment[$key] = [Environment]::GetEnvironmentVariable($key, 'Process')
        [Environment]::SetEnvironmentVariable($key, $environment[$key], 'Process')
    }
    New-Item -ItemType Directory -Force -Path $stage, $env:TEMP | Out-Null
    if (-not (Test-Path -LiteralPath $python)) {
        & python -m venv (Join-Path $WorkRoot 'venv')
        if ($LASTEXITCODE -ne 0) { throw 'Python virtual environment creation failed.' }
    }
    $requiredVersion = (Get-Content (Join-Path $sourceRoot 'requirements.txt')).Trim().Split('=')[-1]
    $installedVersion = & $python -c "import importlib.metadata as m, importlib.util as u; print(m.version('esphome') if u.find_spec('esphome') else '')"
    if ($LASTEXITCODE -ne 0 -or $installedVersion -ne $requiredVersion) {
        & $python -m ensurepip --upgrade
        if ($LASTEXITCODE -ne 0) { throw 'Could not initialize pip in the build environment.' }
        & $python -m pip install -r (Join-Path $sourceRoot 'requirements.txt')
        if ($LASTEXITCODE -ne 0) { throw 'ESPHome installation failed.' }
    }
    # Copy only firmware sources; never walk .esphome, secrets or build caches.
    foreach ($name in @('baldsense.yaml', 'color_math.h')) {
        Copy-Item -LiteralPath (Join-Path $sourceRoot $name) -Destination $stage -Force
    }
    $componentRoot = Join-Path $sourceRoot 'components'
    Get-ChildItem -LiteralPath $componentRoot -Recurse -File |
        Where-Object { $_.Extension -in @('.py', '.h', '.cpp') } |
        ForEach-Object {
            $relative = $_.FullName.Substring($sourceRoot.Length + 1)
            $target = Join-Path $stage $relative
            New-Item -ItemType Directory -Force -Path (Split-Path $target) | Out-Null
            Copy-Item -LiteralPath $_.FullName -Destination $target -Force
        }
    $secretSource = Join-Path $sourceRoot 'secrets.yaml'
    $secretTarget = Join-Path $stage 'secrets.yaml'
    if ($TestSecrets) {
        @'
wifi_ssid: "compile-test-only"
wifi_password: "compile-test-only"
api_encryption_key: "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA="
ota_password: "compile-test-only"
'@ | Set-Content -LiteralPath $secretTarget -Encoding ascii
        Write-Warning 'Building with dummy credentials. This image is NOT for deployment.'
    } else {
        if (-not (Test-Path -LiteralPath $secretSource)) {
            throw 'Create secrets.yaml from secrets.yaml.example, or use -TestSecrets to check the build.'
        }
        Copy-Item -LiteralPath $secretSource -Destination $secretTarget -Force
    }
    $config = Join-Path $stage 'baldsense.yaml'
    # Upload recompiles first, so a prior test image can never be uploaded by accident.
    if ($Action -eq 'Upload') {
        if (-not $Device) { throw 'Specify -Device COMx or the node IP address for Upload.' }
        & $python -m esphome compile $config
        if ($LASTEXITCODE -ne 0) { throw 'Compilation failed; upload cancelled.' }
    }
    $arguments = @('-m', 'esphome', $Action.ToLowerInvariant(), $config)
    if ($Device -and $Action -in @('Upload', 'Logs')) { $arguments += @('--device', $Device) }
    & $python @arguments
    if ($LASTEXITCODE -ne 0) { throw "ESPHome $Action failed with exit code $LASTEXITCODE." }
    Write-Host "ESPHome $Action completed. Build output: $(Join-Path $WorkRoot 'build')"
} finally {
    foreach ($key in $savedEnvironment.Keys) {
        [Environment]::SetEnvironmentVariable($key, $savedEnvironment[$key], 'Process')
    }
}
