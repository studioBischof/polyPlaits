# Deploys a freshly built VST3 bundle to the DAW scan folder.
#
# Windows keeps a loaded DLL locked while the DAW is running, so the destination
# bundle usually cannot be deleted. In that case the old bundle is renamed aside
# (the running plugin keeps working via the renamed path) and the new bundle is
# copied to the original path, so a build can deploy even while Bitwig is open.
param(
    [Parameter(Mandatory = $true)][string]$Source,
    [Parameter(Mandatory = $true)][string]$Dest
)

if (Test-Path -LiteralPath $Dest) {
    try {
        Remove-Item -LiteralPath $Dest -Recurse -Force -ErrorAction Stop
    }
    catch {
        # Locked by the DAW: move it aside. Reuse ".old" when possible so the
        # backup does not pile up; fall back to a timestamp if that is locked too.
        $backup = "$Dest.old"
        if (Test-Path -LiteralPath $backup) {
            try { Remove-Item -LiteralPath $backup -Recurse -Force -ErrorAction Stop }
            catch { $backup = "$Dest.old." + (Get-Date -Format 'yyyyMMddHHmmss') }
        }

        Rename-Item -LiteralPath $Dest -NewName (Split-Path -Leaf $backup) -ErrorAction Stop
        Write-Host "Destination locked; moved previous bundle to $(Split-Path -Leaf $backup)"
    }
}

Copy-Item -LiteralPath $Source -Destination $Dest -Recurse -Force
