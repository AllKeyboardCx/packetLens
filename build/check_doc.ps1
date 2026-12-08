$ErrorActionPreference = 'Stop'
$docDir = Join-Path $PWD 'docs'
$docFile = Get-ChildItem -LiteralPath $docDir -Filter '*.md' | Select-Object -First 1
$raw = Get-Content -LiteralPath $docFile.FullName -Raw -Encoding UTF8
Write-Output ('FILE=' + $docFile.Name)
Write-Output ('LINES=' + ($raw.Split([char]10)).Count)
Write-Output ('H1=' + ([regex]::Matches($raw, '(?m)^# ')).Count)
Write-Output ('H2=' + ([regex]::Matches($raw, '(?m)^## ')).Count)
Write-Output ('H3=' + ([regex]::Matches($raw, '(?m)^### ')).Count)
$fence = [string]([char]96) * 3
Write-Output ('FENCES=' + ([regex]::Matches($raw, [regex]::Escape($fence))).Count)
$links = [regex]::Matches($raw, '\]\(([^)\s]+)\)') | ForEach-Object { $_.Groups[1].Value }
$bad = 0
foreach ($l in $links) {
  if ($l -match '^(http|#)') { continue }
  $target = Join-Path $docFile.DirectoryName $l
  if (Test-Path -LiteralPath $target) { Write-Output ('LINK OK   ' + $l) } else { Write-Output ('LINK MISS ' + $l); $bad++ }
}
Write-Output ('BADLINKS=' + $bad)
$readme = Get-Content -LiteralPath (Join-Path $PWD 'README.md') -Raw -Encoding UTF8
Write-Output ('README_LINKS_TO_DOC=' + ($readme -match 'docs/'))
foreach ($k in @('200000','50000','65536','400 ms','780','760','1000','1220','434')) {
  Write-Output ('CLAIM ' + $k + ' doc_count=' + ([regex]::Matches($raw, [regex]::Escape($k))).Count)
}
Write-Output ('CHAPTERS=' + ([regex]::Matches($raw, '(?m)^## \d+\. ')).Count)
Write-Output ('CANDIDATES=' + ([regex]::Matches($raw, '(?m)^- \*\*[A-G]\. ')).Count)