param([Parameter(Mandatory,Position=0)][ValidateSet('install','list','rollback','recover','remove')][string]$Action,
      [Parameter(Position=1)][string]$Source,[Parameter(Position=2)][string]$Prefix,
      [string]$Manifest,[string]$ExpectedCommit,[string]$LegacyZip)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/install-state.ps1"
if ($Action -ne 'install' -and !$Prefix) {$Prefix = $Source}
$Prefix = Resolve-AuroraPrefix $Prefix
switch ($Action) {
    install {Invoke-AuroraInstall -Prefix $Prefix -Zip $Source -Manifest $Manifest -ExpectedCommit $ExpectedCommit -LegacyZip $LegacyZip -Force}
    rollback {Invoke-AuroraInstall -Prefix $Prefix -Rollback -Force}
    recover {Restore-AuroraState $Prefix $LegacyZip}
    remove {Remove-AuroraFiles $Prefix $LegacyZip}
    list {
        Assert-AuroraIdle $Prefix
        (Get-AuroraState $Prefix $Prefix $LegacyZip).record | ConvertTo-Json -Depth 6
    }
}
