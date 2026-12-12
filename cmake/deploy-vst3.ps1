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

# Remove backups left by earlier builds. A bundle that is still loaded by the
# DAW stays locked, so the removal fails and it is kept until the host releases
# it. This keeps the folder at "currently locked bundle + new build" instead of
# collecting old versions.
$parent = Split-Path -Parent $Dest
$leaf = Split-Path -Leaf $Dest
$staleBackups = @()

if (Test-Path -LiteralPath "$Dest.old") {
    $staleBackups += "$Dest.old"
}

$staleBackups += Get-ChildItem -LiteralPath $parent -Filter "$leaf.old.*" -Directory `
    -ErrorAction SilentlyContinue | Select-Object -ExpandProperty FullName

foreach ($stale in $staleBackups) {
    try { Remove-Item -LiteralPath $stale -Recurse -Force -ErrorAction Stop }
    catch { }
}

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
