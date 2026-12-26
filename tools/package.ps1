# Windows PowerShell 5.1 or PowerShell 7. No game directory access.
[CmdletBinding(DefaultParameterSetName='Package')]
param(
    [Parameter(ParameterSetName='Stage')][switch]$StageOnly,
    [Parameter(ParameterSetName='Verify')][switch]$VerifyOnly,
    [Parameter(ParameterSetName='Package')]
    [Parameter(ParameterSetName='Verify')][string]$OutputDirectory
)
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$root=Split-Path -LiteralPath $PSScriptRoot
$stage=Join-Path $root '发布'
$utf8=New-Object Text.UTF8Encoding($false)
function Read-SksText([string]$Path) { [IO.File]::ReadAllText($Path,$utf8) }
function Get-SksDigest([string]$Path) { Get-SksStreamDigest ([IO.File]::OpenRead($Path)) }
function Write-SksText([string]$Path,[string]$Content) { [IO.File]::WriteAllText($Path,$Content,$utf8) }
function Get-SksEntryDigest($Entry) { Get-SksStreamDigest ($Entry.Open()) }
function Get-SksStreamDigest([IO.Stream]$stream) {
    $h=[Security.Cryptography.SHA256]::Create()
    try { [BitConverter]::ToString($h.ComputeHash($stream)).Replace('-','').ToLowerInvariant() }
    finally { $stream.Dispose(); $h.Dispose() }
}
$header=Read-SksText (Join-Path $root 'src\版本.hpp')
if($header -cnotmatch '(?m)^#define SKS_VERSION "([0-9]+\.[0-9]+\.[0-9]+)"\s*$'){ throw 'Cannot read SKS_VERSION' }
$v=$Matches[1]
$branch='nativePC/plugins/WorldShapeKeys'
$dllKey=$branch+'.dll'
$files=[ordered]@{}
$files[$dllKey]='build/WorldShapeKeys.dll'
$files["$branch/LICENSE.txt"]='LICENSE'
$files["$branch/THIRD_PARTY_NOTICES.md"]='THIRD_PARTY_NOTICES.md'
$files["$branch/更新日志.md"]='CHANGELOG.md'
foreach($n in 'SafetyHook','WorldDiff','WorldPluginHub','Zycore-Zydis-embedded','Zydis'){
    $files["$branch/licenses/LICENSE.$n"]="licenses/LICENSE.$n"
}
$lock=Read-SksText (Join-Path $root 'third_party/SafetyHook/dependency-lock.json') | ConvertFrom-Json
foreach($row in $lock.files){
    if((Get-SksDigest (Join-Path $root ('third_party/SafetyHook/'+$row.name))) -cne $row.sha256){throw "Dependency changed: $($row.name)"}
}
if((Get-SksDigest (Join-Path $root 'third_party/WorldPluginHub/WorldPluginHub.h')) -cne '7c819316ed0870358ab4da1c88a91a82a7f52f14cbbcd48772d2ed3b542e9053'){throw 'Hub SDK mismatch'}
if((Get-SksDigest (Join-Path $root 'third_party/WorldPluginHub/WorldPluginHubLanguage.h')) -cne '1a3a9591892cb4844ad4728bb691893174dcfcf7a493e012048a59c8c2e18972'){throw 'Hub language SDK mismatch'}
foreach($n in 'SafetyHook','Zydis'){
    if((Get-SksDigest (Join-Path $root "licenses/LICENSE.$n")) -ne (Get-SksDigest (Join-Path $root "third_party/SafetyHook/LICENSE.$n"))){throw "License mismatch: $n"}
}
if(!$OutputDirectory){$OutputDirectory=Join-Path $root 'dist'}
if(![IO.Path]::IsPathRooted($OutputDirectory)){throw 'OutputDirectory must be absolute'}
$OutputDirectory=[IO.Path]::GetFullPath($OutputDirectory)
$name="ShapeKeySystem-World-v$v.zip"
$zip=Join-Path $OutputDirectory $name
$hashFile=Join-Path $OutputDirectory "SHA256SUMS-v$v.txt"
# Only the allowlist above may enter the ZIP. Never enumerate and copy a user's game tree.
$manifest=Join-Path $stage 'SHA256.txt'
$digests=@{}
foreach($key in $files.Keys){
    $to=Join-Path $stage $key
    if(!$VerifyOnly){
        $from=Join-Path $root $files[$key]
        if(!(Test-Path -LiteralPath $from -PathType Leaf)){throw "Build first. Missing $from"}
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($to))
        [IO.File]::Copy($from,$to,$true)
    }
    $digests[$key]=Get-SksDigest $to
    if($key -ne $dllKey -and $digests[$key] -ne (Get-SksDigest (Join-Path $root $files[$key]))){throw "Stale release file: $key"}
}
$dll=Join-Path $stage $dllKey
$fv=[Diagnostics.FileVersionInfo]::GetVersionInfo($dll)
if($fv.FileVersion -cne $v -or $fv.ProductVersion -cne $v -or $fv.OriginalFilename -ne 'WorldShapeKeys.dll'){throw 'DLL version mismatch'}
$binary=[IO.File]::ReadAllBytes($dll)
$pe=[BitConverter]::ToInt32($binary,60)
if([BitConverter]::ToUInt16($binary,$pe+4) -ne 0x8664 -or !([BitConverter]::ToUInt16($binary,$pe+22) -band 0x2000)){throw 'An x64 DLL is required'}
$text=[Text.Encoding]::ASCII.GetString($binary)
# Reject a local build path in source-file strings, including wide CRT assertions.
$sourcePath='(?i)[a-z]:[\\/][^\x00\r\n]{1,480}\.(?:cpp|c|h|hpp|inc|pdb)\x00'
if($text -match $sourcePath -or [Text.Encoding]::Unicode.GetString($binary) -match $sourcePath -or
   [Text.Encoding]::Unicode.GetString($binary,1,$binary.Length-1) -match $sourcePath){throw 'Absolute build path in DLL'}
if(!$text.Contains("World ShapeKeySystem $v") -or !$text.Contains('world.shapekeys') -or !$text.Contains('WorldPluginHub_GetApi') -or !$text.Contains('WorldPluginHub_GetLanguageApi')){throw 'Runtime metadata missing'}
if($text.Contains("tick`tend`tlocal") -or $text.Contains("tick`tframe`tnpc") -or [Text.Encoding]::Unicode.GetString($binary).Contains('npc-test.tsv')){throw 'Non-release build'}
$lines=foreach($key in $files.Keys){"$($digests[$key])  $key"}
$summary=($lines -join "`n")+"`n"
if(!$VerifyOnly){Write-SksText $manifest $summary}
if((Read-SksText $manifest).Replace("`r`n","`n") -cne $summary){throw 'Stage checksum mismatch'}
Write-Output "WorldShapeKeys $v x64 $($digests[$dllKey])"
if($StageOnly){return}
function Test-SksZip([string]$Path) {
    $archive=[IO.Compression.ZipFile]::OpenRead($Path)
    try {
        if($archive.Entries.Count -ne $files.Count){throw 'Unexpected archive length'}
        $seen=@{}
        foreach($entry in $archive.Entries){
            $k=$entry.FullName
            if($files.Keys -cnotcontains $k -or $seen.ContainsKey($k) -or (Get-SksEntryDigest $entry) -ne $digests[$k]){throw "Invalid archive entry: $k"}
            $seen[$k]=$true
        }
    } finally { $archive.Dispose() }
}
if(!$VerifyOnly){
    [void][IO.Directory]::CreateDirectory($OutputDirectory)
    $tmp=$zip+'.'+[Guid]::NewGuid().ToString('N')+'.tmp'
    try {
        $target=[IO.Compression.ZipFile]::Open($tmp,[IO.Compression.ZipArchiveMode]::Create,[Text.Encoding]::UTF8)
        try {
            foreach($key in $files.Keys){
                $item=$target.CreateEntry($key,[IO.Compression.CompressionLevel]::Optimal)
                $item.LastWriteTime=[DateTimeOffset]::new(2000,1,1,0,0,0,[TimeSpan]::Zero)
                $file=[IO.File]::OpenRead((Join-Path $stage $key))
                try {
                    $stream=$item.Open()
                    try { $file.CopyTo($stream) } finally { $stream.Dispose() }
                } finally { $file.Dispose() }
            }
        }finally{$target.Dispose()}
        Test-SksZip $tmp
        [IO.File]::Copy($tmp,$zip,$true)
    }finally{if([IO.File]::Exists($tmp)){[IO.File]::Delete($tmp)}}
    Write-SksText $hashFile "$(Get-SksDigest $zip)  $name`n"
}
Test-SksZip $zip
$line="$(Get-SksDigest $zip)  $name"
if((Read-SksText $hashFile).TrimEnd() -cne $line){throw 'Release checksum mismatch'}
Write-Output "PASS $($files.Count) files, only nativePC/plugins"
Write-Output $line
