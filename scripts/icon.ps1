param([Parameter(Mandatory)][string]$Exe)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
if (!('NotepadResources' -as [type])) {
    Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class NotepadResources {
    [DllImport("kernel32", CharSet=CharSet.Unicode, SetLastError=true)]
    public static extern IntPtr BeginUpdateResource(string file, bool clear);
    [DllImport("kernel32", CharSet=CharSet.Unicode, SetLastError=true)]
    public static extern bool UpdateResource(IntPtr h, IntPtr type, IntPtr id, ushort lang, byte[] data, uint size);
    [DllImport("kernel32", CharSet=CharSet.Unicode, SetLastError=true)]
    public static extern bool EndUpdateResource(IntPtr h, bool discard);
}
"@
}
function Add-IconResource([int]$Type, [int]$Id, [byte[]]$Data) {
    if (![NotepadResources]::UpdateResource($handle, $Type, $Id, 0, $Data, $Data.Length)) {
        throw [ComponentModel.Win32Exception]::new()
    }
}
$source = [Drawing.Image]::FromFile("$PSScriptRoot\..\assets\icon.png")
$handle = [NotepadResources]::BeginUpdateResource($Exe, $false)
if ($handle -eq [IntPtr]::Zero) { $source.Dispose(); throw [ComponentModel.Win32Exception]::new() }
$discard = $true
$group = [IO.BinaryWriter]::new([IO.MemoryStream]::new())
try {
    $sizes = @(16, 24, 32, 48, 64, 128, 256)
    $group.Write([uint16]0)
    $group.Write([uint16]1)
    $group.Write([uint16]$sizes.Count)
    $id = 0
    foreach ($size in $sizes) {
        $id++
        $bitmap = [Drawing.Bitmap]::new($source, $size, $size)
        $stream = [IO.MemoryStream]::new()
        try {
            $bitmap.Save($stream, [Drawing.Imaging.ImageFormat]::Png)
            Add-IconResource 3 $id $stream.ToArray()
            $group.Write([byte]($size % 256))
            $group.Write([byte]($size % 256))
            $group.Write([uint16]0)
            $group.Write([uint16]1)
            $group.Write([uint16]32)
            $group.Write([uint32]$stream.Length)
            $group.Write([uint16]$id)
        } finally {
            $stream.Dispose()
            $bitmap.Dispose()
        }
    }
    Add-IconResource 14 1 $group.BaseStream.ToArray()
    # Version 6 common controls, needed for themed dialogs and tooltips.
    # Use the linker's language so this replaces its manifest instead of joining it.
    $manifest = [IO.File]::ReadAllBytes("$PSScriptRoot\..\assets\app.manifest")
    if (![NotepadResources]::UpdateResource($handle, 24, 1, 1033, $manifest, $manifest.Length)) { throw [ComponentModel.Win32Exception]::new() }
    Add-IconResource 10 201 ([IO.File]::ReadAllBytes("$PSScriptRoot\..\assets\render\mathjax\mathjax.global.js"))
    Add-IconResource 10 202 ([IO.File]::ReadAllBytes("$PSScriptRoot\..\assets\render\pele\pele.global.js"))
    Add-IconResource 10 203 ([IO.File]::ReadAllBytes("$PSScriptRoot\..\assets\render\preview.js"))
    Add-IconResource 10 204 ([BitConverter]::GetBytes([DateTime]::UtcNow.Ticks))
    $discard = $false
} finally {
    $source.Dispose()
    $group.Dispose()
    if (![NotepadResources]::EndUpdateResource($handle, $discard)) { throw [ComponentModel.Win32Exception]::new() }
}
