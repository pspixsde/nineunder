# Rewrites the *Current* column of BALANCE.md from assets/data/tuning.json.
#
#   .\scripts\sync_balance.ps1          # update BALANCE.md
#   .\scripts\sync_balance.ps1 -Check   # only report rows that differ (exit 1 if any)
#
# A row is synced when its Key cell holds a backticked tuning.json path, e.g. `player.maxHp`.
# Suggested and Notes are never touched.

[CmdletBinding()]
param([switch]$Check)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$TuningPath = Join-Path $Root "assets\data\tuning.json"
$BalancePath = Join-Path $Root "BALANCE.md"
$Invariant = [System.Globalization.CultureInfo]::InvariantCulture

$tuning = [IO.File]::ReadAllText($TuningPath) | ConvertFrom-Json

function Get-TuningValue([string]$key) {
    $node = $tuning
    foreach ($part in $key.Split('.')) {
        if ($null -eq $node -or -not ($node.PSObject.Properties.Name -contains $part)) {
            return $null
        }
        $node = $node.$part
    }
    return $node
}

$lines = [IO.File]::ReadAllText($BalancePath) -split "`n"
$changed = 0
$missing = @()
for ($i = 0; $i -lt $lines.Count; $i++) {
    # | Stat | `key` | Current | Suggested | Notes |
    if ($lines[$i] -notmatch '^\|([^|]*)\|\s*`([A-Za-z0-9_.]+)`\s*\|([^|]*)\|(.*)$') {
        continue
    }
    $key = $Matches[2]
    $value = Get-TuningValue $key
    if ($null -eq $value) {
        $missing += $key
        continue
    }
    $text = ([double]$value).ToString("0.######", $Invariant)
    if ($Matches[3].Trim() -ne $text) {
        $changed++
        Write-Host ("{0}: {1} -> {2}" -f $key, $Matches[3].Trim(), $text)
        $lines[$i] = "|{0}| ``{1}`` | {2} |{3}" -f $Matches[1], $key, $text, $Matches[4]
    }
}

if ($missing.Count -gt 0) {
    Write-Warning ("Keys in BALANCE.md not found in tuning.json: " + ($missing -join ", "))
}
if ($Check) {
    if ($changed -gt 0 -or $missing.Count -gt 0) { exit 1 }
    Write-Host "BALANCE.md matches tuning.json."
    exit 0
}
if ($changed -gt 0) {
    [IO.File]::WriteAllText($BalancePath, ($lines -join "`n"), (New-Object System.Text.UTF8Encoding($false)))
    Write-Host "BALANCE.md: $changed value(s) updated."
} else {
    Write-Host "BALANCE.md already matches tuning.json."
}
