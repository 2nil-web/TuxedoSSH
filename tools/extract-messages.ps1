# Extracts _('...') messages from the C++ sources into a GNU gettext POT file
# and seeds the en/fr/es PO catalogs. Run from the repository root.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$poDir = Join-Path $root 'po'
New-Item -ItemType Directory -Force -Path $poDir | Out-Null

$messages = [System.Collections.Generic.SortedSet[string]]::new([System.StringComparer]::Ordinal)
Get-ChildItem -Path (Join-Path $root 'src') -Recurse -File -Include '*.cpp','*.h' | ForEach-Object {
    $text = [System.IO.File]::ReadAllText($_.FullName)
    foreach ($m in [regex]::Matches($text, '_\(\s*"((?:\\.|[^"\\])*)"')) {
        [void]$messages.Add($m.Groups[1].Value)
    }
}

$header = @'
# TuxedoSSH message template.
msgid ""
msgstr ""
"Project-Id-Version: TuxedoSSH 1.0\n"
"Content-Type: text/plain; charset=UTF-8\n"
"Content-Transfer-Encoding: 8bit\n"
'@

$lines = [System.Collections.Generic.List[string]]::new()
$lines.Add($header)
$lines.Add('')
foreach ($msg in $messages) {
    $lines.Add("msgid `"$msg`"")
    $lines.Add('msgstr ""')
    $lines.Add('')
}
[System.IO.File]::WriteAllLines((Join-Path $poDir 'tuxssh.pot'), $lines, [System.Text.UTF8Encoding]::new($false))

foreach ($lang in @('en','fr','es')) {
    $path = Join-Path $poDir "$lang.po"
    if (Test-Path $path) {
        # Keep existing translations: only report the POT was refreshed.
        continue
    }
    $langLines = [System.Collections.Generic.List[string]]::new()
    $langLines.Add($header)
    $langLines.Add("`"Language: $lang\n`"")
    $langLines.Add('')
    foreach ($msg in $messages) {
        $langLines.Add("msgid `"$msg`"")
        $langLines.Add('msgstr ""')
        $langLines.Add('')
    }
    [System.IO.File]::WriteAllLines($path, $langLines, [System.Text.UTF8Encoding]::new($false))
}

Write-Host "Extracted $($messages.Count) messages to po/tuxssh.pot"
