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
# One node of a version resource: lengths, a UTF-16 key, a value, then child nodes.
function New-VersionNode([string]$Key, [byte[]]$Value, [int]$Text, [byte[][]]$Children) {
    $node = [Collections.Generic.List[byte]]::new()
    $node.AddRange([byte[]]::new(6))
    $node.AddRange([Text.Encoding]::Unicode.GetBytes("$Key$([char]0)"))
    while ($node.Count % 4) { $node.Add(0) }
    if ($Value) { $node.AddRange($Value) }
    foreach ($child in $Children) {
        while ($node.Count % 4) { $node.Add(0) }
        $node.AddRange($child)
    }
    $units = if (!$Value) { 0 } elseif ($Text) { $Value.Length/2 } else { $Value.Length }
    $bytes = $node.ToArray()
    [BitConverter]::GetBytes([uint16]$bytes.Length).CopyTo($bytes, 0)
    [BitConverter]::GetBytes([uint16]$units).CopyTo($bytes, 2)
    [BitConverter]::GetBytes([uint16]$Text).CopyTo($bytes, 4)
    , $bytes
}
# The compiler stamps its own name and version, so describe the app instead.
function New-VersionResource([version]$Version) {
    $high = [uint32]($Version.Major*65536 + $Version.Minor)
    $low = [uint32]($Version.Build*65536)
    $fixed = [Collections.Generic.List[byte]]::new()
    foreach ($word in 4277077181, 65536, $high, $low, $high, $low, 63, 0, 262148, 1, 0, 0, 0) {
        $fixed.AddRange([BitConverter]::GetBytes([uint32]$word))
    }
    $values = [ordered]@{
        CompanyName='culuagrok'; FileDescription='Notepad Blood'; FileVersion="$Version"; InternalName='NotepadBlood'
        LegalCopyright='Copyright (c) 2026 culuagrok. MIT License.'; OriginalFilename='NotepadBlood.exe'
        ProductName='Notepad Blood'; ProductVersion="$Version"
    }
    $strings = foreach ($name in $values.Keys) {
        , (New-VersionNode $name ([Text.Encoding]::Unicode.GetBytes($values[$name]+[char]0)) 1 @())
    }
    $table = New-VersionNode '040904B0' $null 1 $strings
    $info = New-VersionNode 'StringFileInfo' $null 1 @(, $table)
    $translation = New-VersionNode 'Translation' ([byte[]](9,4,0xb0,4)) 0 @()
    $variables = New-VersionNode 'VarFileInfo' $null 1 @(, $translation)
    , (New-VersionNode 'VS_VERSION_INFO' $fixed.ToArray() 0 @($info, $variables))
}
if ((Get-Content "$PSScriptRoot\..\package.blood" -Raw) -notmatch 'version: "(\d+\.\d+\.\d+)"') { throw 'No version in package.blood.' }
$versionInfo = New-VersionResource $Matches[1]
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
    if (![NotepadResources]::UpdateResource($handle, 16, 1, 1033, $versionInfo, $versionInfo.Length)) { throw [ComponentModel.Win32Exception]::new() }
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
