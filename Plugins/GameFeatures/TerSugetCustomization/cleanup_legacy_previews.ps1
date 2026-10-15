# Run after closing this project's editor. Archive only the two replaced preview packages.
$ErrorActionPreference = 'Stop'
$projectRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../..'))
$archiveRoot = Join-Path $projectRoot 'Saved/Rollback/SugetGameFeature-20261014/AfterRename'
$names = @('SKM_SugetBodyPaintPreview.uasset', 'SM_SugetVisorPaintPreview.uasset')
foreach ($name in $names) {
    $source = [IO.Path]::GetFullPath((Join-Path $projectRoot ('Content/Ter/Character/Suget/Customization/' + $name)))
    $replacement = Join-Path $PSScriptRoot ('Content/Preview/' + $name)
    $baseline = Join-Path $projectRoot ('Saved/Rollback/SugetGameFeature-20261014/Content/Ter/Character/Suget/Customization/' + $name)
    $destination = [IO.Path]::GetFullPath((Join-Path $archiveRoot $name))
    if (!(Test-Path -LiteralPath $source)) { continue }
    if (!$source.StartsWith($projectRoot + '\Content\Ter\Character\Suget\Customization\') -or
        !$destination.StartsWith($projectRoot + '\Saved\Rollback\SugetGameFeature-20261014\')) {
        throw 'Archive path is outside the intended project scope.'
    }
    if (!(Test-Path -LiteralPath $replacement) -or !(Test-Path -LiteralPath $baseline)) {
        throw 'Replacement or migration backup is missing.'
    }
    if ((Get-FileHash -LiteralPath $source).Hash -ne (Get-FileHash -LiteralPath $baseline).Hash) {
        throw "Legacy preview changed after migration; preserving it: $source"
    }
    if (Test-Path -LiteralPath $destination) { throw "Archive destination already exists: $destination" }
    New-Item -ItemType Directory -Path $archiveRoot -Force | Out-Null
    Move-Item -LiteralPath $source -Destination $destination
    Write-Output "Archived $name"
}
