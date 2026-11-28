$path = Join-Path $PSScriptRoot 'Generated Files/module.g.cpp'
if (Test-Path -LiteralPath $path) {
    $source = [IO.File]::ReadAllText($path)
    $old = '#include "winrt/base.h"'
    $replacement = '#include <unknwn.h>' + [Environment]::NewLine + $old
    [IO.File]::WriteAllText($path, $source.Replace($old, $replacement))
}
