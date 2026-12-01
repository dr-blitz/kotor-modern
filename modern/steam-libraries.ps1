#
# Copyright (c) 2026 dr-blitz
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.

function Get-SteamRoots {
    $roots = New-Object Collections.Generic.List[string]
    $addRoot = {
        param([string]$Path)
        if (-not $Path) { return }
        try {
            $Path = [IO.Path]::GetFullPath($Path).TrimEnd('\')
        } catch {
            Write-Warning ("Ignoring invalid Steam library path '{0}': {1}" -f $Path, $_.Exception.Message)
            return
        }
        if ((Test-Path -LiteralPath $Path -PathType Container) -and
            -not (@($roots | Where-Object { $_ -ieq $Path }).Count)) { $roots.Add($Path) }
    }

    foreach ($steam in @("${env:ProgramFiles(x86)}\Steam", "$env:ProgramFiles\Steam")) {
        & $addRoot $steam
    }
    foreach ($key in @('HKCU:\Software\Valve\Steam', 'HKLM:\SOFTWARE\Valve\Steam',
            'HKLM:\SOFTWARE\WOW6432Node\Valve\Steam')) {
        $properties = Get-ItemProperty -LiteralPath $key -ErrorAction SilentlyContinue
        foreach ($name in @('SteamPath', 'InstallPath')) {
            if ($properties -and $properties.$name) { & $addRoot $properties.$name }
        }
    }

    foreach ($root in @($roots.ToArray())) {
        $vdf = Join-Path $root 'steamapps\libraryfolders.vdf'
        if (-not (Test-Path -LiteralPath $vdf -PathType Leaf)) { continue }
        foreach ($match in [regex]::Matches((Get-Content -LiteralPath $vdf -Raw), '"path"\s+"([^"]+)"')) {
            & $addRoot ($match.Groups[1].Value -replace '\\\\', '\')
        }
    }
    $roots.ToArray()
}
