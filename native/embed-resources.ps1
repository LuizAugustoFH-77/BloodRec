# Blood's linker flags do not accept .res files. Add the numeric ICON and
# VERSIONINFO resources to the finished executable using the Windows API.
param([string]$Executable, [string]$ResourceFile)
$ErrorActionPreference = 'Stop'
if (-not ('BloodRec.WinResources' -as [type])) {
    Add-Type -Namespace BloodRec -Name WinResources -MemberDefinition @"
[DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
public static extern IntPtr BeginUpdateResource(string file, bool deleteExisting);
[DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
public static extern bool UpdateResource(IntPtr update, IntPtr type, IntPtr name, ushort lang, byte[] data, uint size);
[DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
public static extern bool EndUpdateResource(IntPtr update, bool discard);
"@
}
$reader = [IO.BinaryReader]::new([IO.File]::OpenRead((Resolve-Path $ResourceFile).Path))
$handle = [IntPtr]::Zero
try {
    $handle = [BloodRec.WinResources]::BeginUpdateResource((Resolve-Path $Executable).Path, $false)
    if ($handle -eq [IntPtr]::Zero) { throw [ComponentModel.Win32Exception]::new() }
    while ($reader.BaseStream.Position -lt $reader.BaseStream.Length) {
        $size = $reader.ReadUInt32()
        # A 32-byte .res header with numeric resource type and ID.
        if ($reader.ReadUInt32() -ne 32 -or $reader.ReadUInt16() -ne 65535) { throw 'Invalid resource header' }
        $type = $reader.ReadUInt16()
        if ($reader.ReadUInt16() -ne 65535) { throw 'Expected numeric resource ID' }
        $id = $reader.ReadUInt16()
        $reader.BaseStream.Position += 6
        $lang = $reader.ReadUInt16()
        $reader.BaseStream.Position += 8
        if (!$size) { continue }
        $data = $reader.ReadBytes($size)
        if ($data.Length -ne $size) { throw 'Truncated Windows resource' }
        if (![BloodRec.WinResources]::UpdateResource($handle, [IntPtr][int]$type, [IntPtr][int]$id, $lang, $data, $size)) {
            throw [ComponentModel.Win32Exception]::new()
        }
        $reader.BaseStream.Position += (4 - $size % 4) % 4
    }
    $saved = [BloodRec.WinResources]::EndUpdateResource($handle, $false)
    $handle = [IntPtr]::Zero
    if (!$saved) { throw [ComponentModel.Win32Exception]::new() }
} finally {
    if ($handle -ne [IntPtr]::Zero) { [void][BloodRec.WinResources]::EndUpdateResource($handle, $true) }
    $reader.Dispose()
}
