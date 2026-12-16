<#
.SYNOPSIS
    Records the Recording Cases of input on Windows. docs/baselines.md explains the procedure.

.DESCRIPTION
    Starts tools/capture/input_driver.py in a task on the desktop of whoever is logged in at the machine, where
    SendInput reaches Chrome as a mouse and a keyboard do, also when this script runs over SSH, and waits for it. For
    each case, the driver starts Chrome from the user data directory with record.ps1's flags, in a window of the
    Baselines' size, plays the case's input and writes input\CASE.json in -Out. The typing cases need -UsLayout and are
    left out without it. After the last case, the driver checks that the session's keyboard layouts and the user's
    settings of them are as they were.

    Nothing else may use the desktop meanwhile: the driver's input goes to the window in front.

.PARAMETER Out
    Where the recordings go: the directory of the session that record.ps1 recorded. It must not hold Baselines of input
    yet.

.PARAMETER UserDataDir
    The user data directory of that session, which holds its variations seed. One that does not exist yet gets a seed
    first, from a start of Chrome on an empty page.

.PARAMETER Country
    The country Chrome evaluates its field trials for.

.PARAMETER Chrome
    The Chrome executable: the installed one, or one that tools/baselines/unpack.ps1 unpacked.

.PARAMETER Cases
    Only these cases, by name, with commas between them.

.PARAMETER UsLayout
    Records the typing cases too. The whole desktop has a US keyboard layout while they are recorded, and gets its
    earlier one back after the last, so decide that with whoever looks after the machine first.

.PARAMETER TaskName
    The name of the task that runs the driver while it runs.

.PARAMETER TimeoutMinutes
    How long the driver may take.
#>

[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Out,
    [Parameter(Mandatory)][string]$UserDataDir,
    [string]$Country = 'us',
    [string]$Chrome = (Join-Path $env:LOCALAPPDATA 'Google\Chrome\Application\chrome.exe'),
    [string[]]$Cases = @(),
    [switch]$UsLayout,
    [string]$TaskName = 'mitto-baselines-input',
    [int]$TimeoutMinutes = 60
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Write-Step([string]$Message) {
    Write-Output "$(Get-Date -Format 'HH:mm:ss') $Message"
}

$repository = Split-Path (Split-Path $PSScriptRoot)
# The driver starts in the repository, so a relative path would mean something else to it.
$Out = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Out)
$UserDataDir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($UserDataDir)
if (-not (Test-Path $Chrome)) { throw "No Chrome at $Chrome." }
$Chrome = (Resolve-Path $Chrome).Path
$mark = "--user-data-dir=`"$UserDataDir`""
$running = @(Get-CimInstance Win32_Process -Filter "Name='chrome.exe'" |
    Where-Object { $_.CommandLine -and ($_.CommandLine.Contains($mark) -or $_.CommandLine.Contains("--user-data-dir=$UserDataDir")) })
if ($running.Count -gt 0) { throw "A Chrome is still running from $UserDataDir." }
$recordings = Join-Path $Out 'input'
if ((Test-Path $recordings) -and @(Get-ChildItem $recordings -File -Filter '*.json').Count -gt 0) {
    throw "$recordings already holds a recording."
}
New-Item -ItemType Directory -Force -Path $recordings | Out-Null
Write-Step "$((Get-Item $Chrome).VersionInfo.ProductName) $((Get-Item $Chrome).VersionInfo.ProductVersion)"

# pythonw has no console, whose window would come to the front and take the input.
Push-Location $repository
try {
    $python = (& uv run python -c 'import sys; print(sys.executable)' | Select-Object -Last 1).Trim()
} finally {
    Pop-Location
}
if ($LASTEXITCODE -ne 0) { throw 'uv could not run the repository''s Python.' }
$pythonw = Join-Path (Split-Path $python) 'pythonw.exe'
$arguments = @('-m', 'tools.capture.input_driver', '--out', "`"$Out`"", '--user-data-dir', "`"$UserDataDir`"",
    '--chrome', "`"$Chrome`"", '--country', $Country)
# powershell -File hands over a list as one text.
foreach ($case in $Cases -split ',') { $arguments += @('--case', $case) }
if ($UsLayout) { $arguments += '--us-layout' }

$result = Join-Path $recordings 'result.json'
$log = Join-Path $recordings 'driver.log'
$action = New-ScheduledTaskAction -Execute $pythonw -Argument ($arguments -join ' ') -WorkingDirectory $repository
$principal = New-ScheduledTaskPrincipal -UserId $env:USERNAME -LogonType Interactive -RunLevel Limited
$settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries `
    -ExecutionTimeLimit (New-TimeSpan -Minutes $TimeoutMinutes)
Register-ScheduledTask -TaskName $TaskName -Action $action -Principal $principal -Settings $settings | Out-Null
try {
    Write-Step 'Recording the cases of input'
    Start-ScheduledTask -TaskName $TaskName
    $deadline = (Get-Date).AddMinutes($TimeoutMinutes)
    Start-Sleep -Seconds 2
    while (-not (Test-Path $result)) {
        if ((Get-ScheduledTask -TaskName $TaskName).State -ne 'Running') {
            Start-Sleep -Seconds 2
            if (Test-Path $result) { break }
            throw "The driver stopped without saying how it went. $(if (Test-Path $log) { Get-Content $log -Raw })"
        }
        if ((Get-Date) -gt $deadline) { throw "The driver did not finish within $TimeoutMinutes minutes." }
        Start-Sleep -Seconds 2
    }
} finally {
    Unregister-ScheduledTask -TaskName $TaskName -Confirm:$false
}

Get-Content $log
$outcome = [IO.File]::ReadAllText($result) | ConvertFrom-Json
$names = $outcome.PSObject.Properties.Name
if ($names -contains 'us_layout') { Write-Step "US layout: $($outcome.us_layout)" }
if (($names -contains 'us_layout') -and @('not loaded', 'unloaded') -notcontains $outcome.us_layout) {
    throw 'The driver did not unload the US layout it loaded. Change nothing, and have whoever looks after the machine check it.'
}
if (($names -contains 'layouts_as_before') -and -not $outcome.layouts_as_before) {
    throw 'The session''s keyboard layouts or the user''s settings of them are not as they were. Change nothing, and have whoever looks after the machine check them.'
}
if (-not $outcome.ok) { throw "The recording failed: $([IO.File]::ReadAllText($result))" }
Write-Step "Recorded in $recordings"
