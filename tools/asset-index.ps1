# An acceleration hint for unchanged artwork, never proof of ownership for writes.
# The receipt hash invalidates the whole index after an interrupted transaction.
function Initialize-AoAssetIndex {
    if ('AoVk.AssetIndexV1' -as [type]) { return }
    Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using Microsoft.Win32.SafeHandles;
namespace AoVk {
 public sealed class AssetStampV1 {
  public long Length, Written, Created;
  public bool Same(AssetStampV1 other) { return other!=null && Length==other.Length && Written==other.Written && Created==other.Created; }
 }
 public sealed class AssetEntryV1 {
  public string Hash;
  public AssetStampV1 Stamp;
  public long VerifiedUtc;
  public AssetEntryV1(string hash,AssetStampV1 stamp) { Hash=hash; Stamp=stamp; VerifiedUtc=DateTime.UtcNow.Ticks; }
  public bool Matches(string hash,AssetStampV1 stamp) { return Hash==hash && Stamp.Same(stamp) && VerifiedUtc<=DateTime.UtcNow.Ticks && DateTime.UtcNow.Ticks-VerifiedUtc<=TimeSpan.FromDays(30).Ticks; }
 }
 public sealed class AssetInventoryV1 {
  public readonly Dictionary<string,AssetStampV1> Files=new Dictionary<string,AssetStampV1>(StringComparer.Ordinal);
  public readonly HashSet<string> Missing=new HashSet<string>(StringComparer.Ordinal);
 }
 // A completed uninstall can discard the same backup handle that it checked
 // and renamed. The handle excludes writers until the commit becomes durable.
 // Recovery after interruption uses the journal's ordinary checksum checks.
 public sealed class VerifiedArtworkRemoval : IDisposable {
  const int MaxOpenFiles=16000;
  const uint ReadAndDelete=0x80010000, ShareRead=1, OpenExisting=3;
  const uint OpenReparsePoint=0x00200000, SequentialScan=0x08000000;
  const int RenameInfo=3, DispositionInfo=4;
  static readonly byte[] Empty=new byte[0], Delete=new byte[] {1};
  readonly HashSet<string> eligible;
  readonly Dictionary<string,SafeFileHandle> backups=new Dictionary<string,SafeFileHandle>(StringComparer.OrdinalIgnoreCase);
  readonly byte[] buffer=new byte[262144];
  readonly SHA256 digest=SHA256.Create();
  public int Deleted { get; private set; }

  [StructLayout(LayoutKind.Sequential)]
  struct FileInfoByHandle {
   public uint attributes;
   public System.Runtime.InteropServices.ComTypes.FILETIME created, accessed, written;
   public uint volume, sizeHigh, sizeLow, links, indexHigh, indexLow;
  }
  [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]
  static extern SafeFileHandle CreateFile(string name,uint access,uint share,IntPtr security,uint disposition,uint flags,IntPtr template);
  [DllImport("kernel32.dll",SetLastError=true)]
  static extern bool GetFileInformationByHandle(SafeFileHandle file,out FileInfoByHandle information);
  [DllImport("kernel32.dll",SetLastError=true)]
  static extern bool ReadFile(SafeFileHandle file,[Out] byte[] buffer,int count,out int read,IntPtr overlapped);
  [DllImport("kernel32.dll",SetLastError=true)]
  static extern bool SetFileInformationByHandle(SafeFileHandle file,int kind,byte[] information,int length);

  public VerifiedArtworkRemoval(string[] paths) {
   eligible=new HashSet<string>(paths,StringComparer.OrdinalIgnoreCase);
  }

  public bool Move(string target,string backup,string expected) {
   if(backups.Count>=MaxOpenFiles || !eligible.Contains(target))return false;
   var file=CreateFile(target,ReadAndDelete,ShareRead,IntPtr.Zero,OpenExisting,OpenReparsePoint|SequentialScan,IntPtr.Zero);
   bool retained=false;
   try {
    FileInfoByHandle info;
    if(file.IsInvalid || !GetFileInformationByHandle(file,out info) || info.links!=1 ||
       (info.attributes&(uint)(FileAttributes.Directory|FileAttributes.ReparsePoint))!=0)return false;
    digest.Initialize();
    for(;;) {
     int bytes;
     if(!ReadFile(file,buffer,buffer.Length,out bytes,IntPtr.Zero))return false;
     if(bytes==0)break;
     digest.TransformBlock(buffer,0,bytes,buffer,0);
    }
    digest.TransformFinalBlock(Empty,0,0);
    string actual=BitConverter.ToString(digest.Hash).Replace("-","").ToLowerInvariant();
    if(actual!=expected)throw new IOException("An installation file changed after preflight; the previous installation was preserved.");

    // FILE_RENAME_INFO, with a null RootDirectory and ReplaceIfExists=false.
    byte[] name=Encoding.Unicode.GetBytes(backup);
    int lengthOffset=2*IntPtr.Size, nameOffset=lengthOffset+sizeof(int);
    byte[] rename=new byte[nameOffset+name.Length+sizeof(char)];
    BitConverter.GetBytes(name.Length).CopyTo(rename,lengthOffset);
    name.CopyTo(rename,nameOffset);
    if(!SetFileInformationByHandle(file,RenameInfo,rename,rename.Length))return false;
    backups.Add(backup,file);
    retained=true;
    return true;
   } finally {
    if(!retained)file.Dispose();
   }
  }

  public bool DeleteBackup(string path) {
   SafeFileHandle file;
   if(!backups.TryGetValue(path,out file))return false;
   backups.Remove(path);
   using(file) {
    if(!SetFileInformationByHandle(file,DispositionInfo,Delete,Delete.Length))return false;
    Deleted++;
    return true;
   }
  }

  public void Dispose() {
   foreach(var file in backups.Values)file.Dispose();
   backups.Clear();
   digest.Dispose();
  }
 }
 public static class AssetIndexV1 {
  public const string FileName=".ao-vk-asset-index-v1.bin";
  static void SafeDirectory(string path) {
   for(var d=new DirectoryInfo(path); d!=null; d=d.Parent) {
    FileAttributes attributes;
    try { attributes=File.GetAttributes(d.FullName); }
    catch(FileNotFoundException) { continue; }
    catch(DirectoryNotFoundException) { continue; }
    if((attributes&FileAttributes.Directory)==0 || (attributes&FileAttributes.ReparsePoint)!=0)
     throw new IOException("Linked asset directory or a folder occupied by a file.");
   }
  }
  public static AssetStampV1 Stamp(string path) {
   var f=new FileInfo(path); f.Refresh();
   if(!f.Exists || (f.Attributes&(FileAttributes.ReparsePoint|FileAttributes.Directory))!=0) return null;
   return new AssetStampV1 { Length=f.Length, Written=f.LastWriteTimeUtc.Ticks, Created=f.CreationTimeUtc.Ticks };
  }
  public static Dictionary<string,AssetStampV1> Snapshot(string client,string[] relativePaths) {
   return Inspect(client,relativePaths,false).Files;
  }
  public static AssetInventoryV1 Inspect(string client,string[] relativePaths,bool trackMissing) {
   var result=new AssetInventoryV1();
   var folders=new Dictionary<string,Dictionary<string,string>>(StringComparer.OrdinalIgnoreCase);
   string root=Path.GetFullPath(client).TrimEnd(Path.DirectorySeparatorChar)+Path.DirectorySeparatorChar;
   foreach(string rel in relativePaths) {
    string local=rel.Replace('/',Path.DirectorySeparatorChar);
    string path=Path.GetFullPath(Path.Combine(root,local));
    if(!path.StartsWith(root,StringComparison.OrdinalIgnoreCase) || path!=root+local)
     throw new IOException("An asset inventory record leaves its client folder or is not a canonical relative path.");
    string dir=Path.GetDirectoryName(path);
    Dictionary<string,string> wanted;
    if(!folders.TryGetValue(dir,out wanted)) folders[dir]=wanted=new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
    wanted.Add(Path.GetFileName(path),rel);
   }
   foreach(var folder in folders) {
    SafeDirectory(folder.Key);
    var directory=new DirectoryInfo(folder.Key);
    if(directory.Exists) {
     foreach(var child in directory.EnumerateFileSystemInfos()) {
      string rel;
      if(!folder.Value.TryGetValue(child.Name,out rel))continue;
      if(trackMissing)folder.Value.Remove(child.Name);
      var f=child as FileInfo;
      if(f!=null && (f.Attributes&FileAttributes.ReparsePoint)==0)
       result.Files.Add(rel,new AssetStampV1 { Length=f.Length, Written=f.LastWriteTimeUtc.Ticks, Created=f.CreationTimeUtc.Ticks });
     }
    }
    if(trackMissing)result.Missing.UnionWith(folder.Value.Values);
   }
   return result;
  }
  public static Dictionary<string,string> ReadUninstallHashes(string client,string[] relativePaths,Dictionary<string,AssetStampV1> inventory,Action<int,int> progress) {
   var result=new Dictionary<string,string>(StringComparer.Ordinal);
   var existing=inventory??Snapshot(client,relativePaths);
   int checkedFiles=0;
   using(var hash=SHA256.Create()) {
    foreach(string relative in relativePaths) {
     AssetStampV1 stamp;
     if(!existing.TryGetValue(relative,out stamp))continue;
     string path=Path.Combine(client,relative.Replace('/',Path.DirectorySeparatorChar));
     try {
      if(stamp.Same(Stamp(path))) {
       using(var stream=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.Read,65536,FileOptions.SequentialScan)) {
        hash.Initialize();
        result.Add(relative,BitConverter.ToString(hash.ComputeHash(stream)).Replace("-","").ToLowerInvariant());
       }
      }
     } catch(IOException) { /* The installer's guarded per-file check handles this path. */ }
       catch(UnauthorizedAccessException) { }
     checkedFiles++;
     if(progress!=null && checkedFiles%250==0) progress(checkedFiles,relativePaths.Length);
    }
   }
   return result;
  }
  public static Dictionary<string,AssetEntryV1> Empty() { return new Dictionary<string,AssetEntryV1>(StringComparer.Ordinal); }
  public static Dictionary<string,AssetEntryV1> Load(string client,string receiptHash) {
   try {
    SafeDirectory(client); string path=Path.Combine(client,FileName); var info=new FileInfo(path);
    if(!info.Exists || info.Length<48 || info.Length>64*1024*1024 || (info.Attributes&FileAttributes.ReparsePoint)!=0) return null;
    byte[] data=File.ReadAllBytes(path); int payload=data.Length-32;
    using(var hash=SHA256.Create()) { byte[] sum=hash.ComputeHash(data,0,payload); for(int i=0;i<32;i++)if(sum[i]!=data[payload+i])return null; }
    using(var stream=new MemoryStream(data,0,payload))using(var r=new BinaryReader(stream,Encoding.UTF8)) {
     if(r.ReadString()!="AO-VK-ASSET-INDEX-1" || r.ReadString()!=receiptHash) return null;
     int count=r.ReadInt32(); if(count<0 || count>500000) return null;
     var result=Empty();
     for(int i=0;i<count;i++) {
      string rel=r.ReadString(), hash=r.ReadString();
      if(rel.Length>1024 || hash.Length!=64) return null;
      var stamp=new AssetStampV1 { Length=r.ReadInt64(), Written=r.ReadInt64(), Created=r.ReadInt64() };
      if(stamp.Length<0 || stamp.Written<=0 || stamp.Created<=0) return null;
      var entry=new AssetEntryV1(hash,stamp); entry.VerifiedUtc=r.ReadInt64();
      result.Add(rel,entry);
     }
     return stream.Position==payload ? result : null;
    }
   } catch { return null; }
  }
  public static void Save(string client,string receiptHash,Dictionary<string,AssetEntryV1> verified) {
   SafeDirectory(client); string path=Path.Combine(client,FileName);
   if((File.Exists(path)||Directory.Exists(path)) && (File.GetAttributes(path)&(FileAttributes.ReparsePoint|FileAttributes.Directory))!=0) throw new IOException("Linked or invalid asset index preserved.");
   string stage=Path.Combine(client,FileName+".writing-"+Guid.NewGuid().ToString("N"));
   try {
    byte[] data;
    using(var memory=new MemoryStream()) {
     using(var w=new BinaryWriter(memory,Encoding.UTF8,true)) {
      w.Write("AO-VK-ASSET-INDEX-1"); w.Write(receiptHash); w.Write(verified.Count);
      foreach(var p in verified) { w.Write(p.Key); w.Write(p.Value.Hash); w.Write(p.Value.Stamp.Length); w.Write(p.Value.Stamp.Written); w.Write(p.Value.Stamp.Created); w.Write(p.Value.VerifiedUtc); }
     }
     data=memory.ToArray();
    }
    using(var f=new FileStream(stage,FileMode.CreateNew,FileAccess.Write,FileShare.None))using(var hash=SHA256.Create()) {
     f.Write(data,0,data.Length); byte[] sum=hash.ComputeHash(data); f.Write(sum,0,sum.Length); f.Flush(true);
    }
    if(File.Exists(path))File.Replace(stage,path,null); else File.Move(stage,path);
   } finally { if(File.Exists(stage))File.Delete(stage); }
  }
 }
}
'@
}

function Get-AoIndexedAssetHash([string]$Target, [string]$Relative, $Verified) {
    $before = [AoVk.AssetIndexV1]::Stamp($Target)
    $hash = Get-AoSetupHash $Target
    $after = [AoVk.AssetIndexV1]::Stamp($Target)
    if ($hash -and $before -and $before.Same($after)) {
        $Verified[$Relative] = New-Object AoVk.AssetEntryV1($hash, $after)
    }
    return $hash
}

function Save-AoAssetIndex([string]$Client, [string]$ReceiptHash, $Assets, $Verified) {
    # Only entries verified before/after hashing (or trusted unchanged entries)
    # can be carried forward. Renaming a verified stage preserves its stamp.
    # A different dynamic PSCustomObject member name on every iteration makes
    # PowerShell compile thousands of member-access bindings on Full HD records.
    # Materialize the lookup once; dictionary access stays linear at this scale.
    $hashes = @{}
    if ($Assets -is [Collections.IDictionary]) {
        foreach ($relative in $Assets.Keys) { $hashes[$relative] = [string]$Assets[$relative] }
    } else {
        foreach ($property in $Assets.PSObject.Properties) { $hashes[$property.Name] = [string]$property.Value }
    }
    $paths = @($hashes.Keys)
    $current = [AoVk.AssetIndexV1]::Snapshot($Client, [string[]]$paths)
    $result = [AoVk.AssetIndexV1]::Empty()
    foreach ($relative in $paths) {
        $hash = $hashes[$relative]
        $entry = $Verified[$relative]
        if ($entry -and $entry.Matches($hash, $current[$relative])) { $result.Add($relative, $entry) }
    }
    [AoVk.AssetIndexV1]::Save($Client, $ReceiptHash, $result)
}
